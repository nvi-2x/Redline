// SPDX-License-Identifier: MPL-2.0
#include "guidance.hpp"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "nbt/app/log.hpp"

namespace supra {

namespace {
const uint16_t kService = 0xb006;
const size_t kHeader = 16;  // SOME/IP's
// The models of the guidance service this reads; an id's first byte is its kind.
enum { kText = 3, kStep = 15, kDestination = 17, kDistance = 29, kList = 32, kState = 33, kNameKind = 39 };

uint16_t half(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
uint32_t word(const uint8_t* p) { return static_cast<uint32_t>(half(p)) << 16 | half(p + 2); }
double real(const uint8_t* p) {
  const uint64_t bits = static_cast<uint64_t>(word(p)) << 32 | word(p + 4);
  double value;
  memcpy(&value, &bits, sizeof(value));
  return value;
}

/* Latin letters without their accents, else '?': the type has ASCII only. */
char plain(uint16_t c) {
  static const char kLatin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";  // from U+00C0
  if (c >= 0x20 && c < 0x7f) return static_cast<char>(c);
  if (c >= 0xc0 && c <= 0xff) return kLatin[c - 0xc0];
  return '?';
}

/* The text at `at`: its length in bytes, a byte order mark, UTF-16, a zero.
 * The place after it, 0 when there is none. */
size_t text_at(const uint8_t* body, size_t size, size_t at, char* out, size_t room) {
  out[0] = '\0';
  if (at + 6 > size) return 0;
  const size_t bytes = word(body + at), end = at + 4 + bytes;
  if (bytes < 4 || bytes > size || end > size || bytes % 2 || half(body + at + 4) != 0xfeff) return 0;
  size_t n = 0;
  for (size_t i = at + 6; i + 2 <= end && half(body + i); i += 2)
    if (n + 1 < room) out[n++] = plain(half(body + i));
  out[n] = '\0';
  return end;
}
}  // namespace

Bend bend_of(int code) {
  switch (code) {
    case 1: return kStraight;
    case 2: case 25: case 28: case 32: case 37: return kSlightLeft;   // also ramps, lane changes, forks
    case 3: case 26: case 29: case 33: case 38: return kSlightRight;
    case 4: return kSharpLeft;
    case 5: return kSharpRight;
    case 6: return kLeftTurn;
    case 7: return kRightTurn;
    case 8: return kUTurnLeft;
    case 9: return kUTurnRight;
    case 10: return kArrive;
    case 14: case 15: return kRoundabout;
    default: return kNoBend;
  }
}

TurnReader::TurnReader() : ages_(0), messages_(0) {
  memset(streams_, 0, sizeof(streams_));
  forget();
}

void TurnReader::forget() {
  memset(roads_, 0, sizeof(roads_));
  memset(names_, 0, sizeof(names_));
  memset(ways_, 0, sizeof(ways_));
  memset(steps_, 0, sizeof(steps_));
  memset(turns_, 0, sizeof(turns_));
  first_ = current_ = 0;
  active_ = false;
  km_ = 0;
}

template <class T> const T* TurnReader::find(const T* all, uint32_t id) {
  for (int i = 0; id && i < kSlots; ++i)
    if (all[i].id == id) return &all[i];
  return NULL;
}
template <class T> T* TurnReader::slot(T* all, uint32_t id, unsigned* turn) {
  T* known = const_cast<T*>(find(all, id));
  if (known) return known;
  T* given = &all[(*turn)++ % kSlots];
  memset(given, 0, sizeof(*given));
  given->id = id;
  return given;
}

void TurnReader::frame(const uint8_t* data, size_t size) {
  size_t at = 14;
  if (size < at) return;
  uint16_t type = half(data + 12);
  if (type == 0x8100 && size >= 18) type = half(data + 16), at = 18;
  if (type != 0x0800 || size < at + 20 || data[at] >> 4 != 4 || data[at + 9] != 6 || half(data + at + 6) & 0x1fff) return;
  const size_t head = static_cast<size_t>(data[at] & 15) * 4, total = half(data + at + 2);
  if (head < 20 || total < head + 20 || at + total > size) return;
  const uint8_t* tcp = data + at + head;
  const size_t skip = static_cast<size_t>(tcp[12] >> 4) * 4;
  if (skip < 20 || head + skip > total || half(tcp + 2) != 30502) return;
  const uint16_t port = half(tcp);
  uint32_t sequence = word(tcp + 4);
  const bool opens = tcp[13] & 2;
  const uint8_t* bytes = tcp + skip;
  size_t count = total - head - skip;

  Stream* stream = &streams_[0];
  for (int i = 0; i < kStreams; ++i) {
    if (streams_[i].port == port) { stream = &streams_[i]; break; }
    if (streams_[i].age < stream->age) stream = &streams_[i];
  }
  stream->age = ++ages_;
  if (stream->port != port || opens) {
    stream->port = port;
    stream->used = 0;
    stream->next = opens ? sequence + 1 : sequence;
    if (opens) return;
  }
  const int32_t ahead = static_cast<int32_t>(sequence - stream->next);
  if (ahead > 0) stream->used = 0;  // some were missed: begin again at a message
  if (ahead < 0) {                  // sent twice
    const size_t known = static_cast<size_t>(-static_cast<int64_t>(ahead));
    if (known >= count) return;
    bytes += known, count -= known, sequence = stream->next;
  }
  stream->next = sequence + static_cast<uint32_t>(count);
  while (count) {
    size_t part = kRoom - stream->used;
    if (part > count) part = count;
    memcpy(stream->data + stream->used, bytes, part);
    stream->used += part, bytes += part, count -= part;
    take(stream);
    if (stream->used == kRoom) stream->used = 0;
  }
}

void TurnReader::take(Stream* stream) {
  size_t at = 0;
  while (stream->used - at >= kHeader) {
    const uint8_t* p = stream->data + at;
    const uint32_t length = word(p + 4);
    // The cluster's services or SOME/IP's own cookie, protocol 1, a length that fits; else on to the next byte.
    const bool sane = (p[0] == 0xb0 || half(p) == 0xffff) && p[12] == 1 && length >= 8 && length + 8 <= kRoom && (p[14] & 0x7f) <= 2 && p[15] == 0;
    if (!sane) {
      ++at;
      continue;
    }
    if (stream->used - at < length + 8) break;
    if (half(p) == kService && p[14] <= 1) message(p + kHeader, length - 8);
    at += length + 8;
  }
  memmove(stream->data, stream->data + at, stream->used - at);
  stream->used -= at;
}

/* handle (4), id (4), kind (1), length (4), tag (4), id (4), kind (1), then the model's own. */
void TurnReader::message(const uint8_t* body, size_t size) {
  ++messages_;
  if (size < 22) return;
  const uint32_t id = word(body + 4);
  if (word(body + 9) != size - 17 || word(body + 17) != id || body[8] != body[21]) return;
  const int kind = body[4];
  if (kind == kText && size > 28) {  // two letters of the language, the text
    (void)text_at(body, size, 24, slot(roads_, id, &turns_[0])->text, sizeof(roads_[0].text));
  } else if (kind == kNameKind && size >= 36) {  // which texts make a name
    slot(names_, id, &turns_[1])->road = word(body + 28) >= 4 ? word(body + 32) : 0;
  } else if (kind == kDistance && size >= 35) {
    Way* way = slot(ways_, id, &turns_[2]);
    way->unit = 0xff;
    const size_t skip = word(body + 31), end = skip < 64 ? text_at(body, size, 35 + skip, way->text, sizeof(way->text)) : 0;
    if (end && end < size) way->unit = body[end];
    active_ = true;
  } else if (kind == kStep && size >= 50) {
    Step* step = slot(steps_, id, &turns_[3]);
    step->code = body[33];
    step->name = word(body + 34);
    step->way = word(body + 46);
    active_ = true;
  } else if (kind == kList && size >= 32) {
    first_ = word(body + 28) >= 4 && size >= 36 ? word(body + 32) : 0;
  } else if (kind == kDestination && size >= 30) {
    const double metres = real(body + 22);
    km_ = metres > 0 && metres < 2e7 ? static_cast<float>(metres / 1000) : 0;
  } else if (kind == kState && size > 30) {  // the step in force, and what the guidance does
    const uint8_t state = body[30];
    if (state == 1 || state == 2) {
      active_ = true;
      current_ = body[22] == kStep ? word(body + 22) : 0;
    } else {
      forget();
    }
  }
}

void TurnReader::read(Turn* out) const {
  static const char* const kUnits[] = {"km", "mi", "", "m", "yd", "ft"};
  memset(out, 0, sizeof(*out));
  out->unit = "";
  if (!active_) return;
  out->ok = true;
  out->km_left = km_;
  const Step* step = find(steps_, current_);
  if (!step) step = find(steps_, first_);
  // Joined on the way: no step told yet, but the distance to the first.
  const Way* way = find(ways_, step ? step->way : static_cast<uint32_t>(kDistance) << 24);
  if (way && way->unit < sizeof(kUnits) / sizeof(kUnits[0])) {
    memcpy(out->distance, way->text, sizeof(out->distance));
    out->unit = kUnits[way->unit];
  }
  if (!step) return;
  out->bend = bend_of(step->code);
  const Name* name = find(names_, step->name);
  const Road* road = name ? find(roads_, name->road) : NULL;
  if (road) memcpy(out->road, road->text, sizeof(out->road));
}

Guidance::Guidance() : started_(false) { pthread_mutex_init(&lock_, NULL); }
Guidance::~Guidance() {
#ifndef REDLINE_NO_TAP
  tap_.stop();
#endif
  pthread_mutex_destroy(&lock_);
}

bool Guidance::start() {
#ifndef REDLINE_NO_TAP
  if (started_) return true;
  const nbt::app::Tap::Handlers handlers = {&Guidance::on_state, NULL, &Guidance::on_frame, this};
  started_ = tap_.init(handlers);
#endif
  return started_;
}

void Guidance::on_state(unsigned, bool on, void*) {
  nbt::app::log_info("turns: the cluster's network is %s", on ? "watched" : "not there");
}

void Guidance::on_frame(unsigned, const uint8_t* data, size_t size, void* user) {
  Guidance* self = static_cast<Guidance*>(user);
  pthread_mutex_lock(&self->lock_);
  self->reader_.frame(data, size);
  pthread_mutex_unlock(&self->lock_);
}

void Guidance::read(Turn* out) {
  pthread_mutex_lock(&lock_);
  reader_.read(out);
  pthread_mutex_unlock(&lock_);
}

unsigned Guidance::messages() {
  pthread_mutex_lock(&lock_);
  const unsigned count = reader_.messages();
  pthread_mutex_unlock(&lock_);
  return count;
}

void demo_turn(uint64_t now_ms, bool metric, Turn* out) {
  static const struct { Bend bend; const char* road; } kWay[] = {
      {kRightTurn, "Main Street"}, {kSlightLeft, "Harbor Drive"}, {kLeftTurn, "Second Avenue"},
      {kRoundabout, "Park Road"}, {kStraight, "Coast Highway"}};
  const unsigned step = static_cast<unsigned>(now_ms / 12000 % 5);
  const int left = 600 - static_cast<int>(now_ms % 12000 / 1000) * 50;
  memset(out, 0, sizeof(*out));
  out->ok = true;
  out->bend = kWay[step].bend;
  snprintf(out->road, sizeof(out->road), "%s", kWay[step].road);
  snprintf(out->distance, sizeof(out->distance), "%d", metric ? left / 2 : left);
  out->unit = metric ? "m" : "ft";
}

}  // namespace supra
