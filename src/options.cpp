// SPDX-License-Identifier: MPL-2.0
#include "options.hpp"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

namespace supra {

namespace {

/* Keys and defaults as in release/package.args. Either the choices, or a
 * range of whole numbers (finer than NBT Manager's six choices). */
struct Entry {
  const char* key;  // the car's two and the power are only here: the package has no room for more
  const char* label;
  const char* standard;
  enum { kMost = 20 };
  const char* values[kMost];
  const char* names[kMost];
  int low, high, by;  // 0: `values`
};
const Entry kEntries[kOptions] = {
    {"shift_rpm", "Shift light RPM", "6500", {}, {}, 4000, 7900, 50},
    {"redline", "Redline RPM", "7000", {}, {}, 5000, 7900, 50},
    {"shift_light", "Shift warning", "strobe", {"strobe", "steady"}, {"Flashing", "Steady"}, 0, 0, 0},
    {"tune", "Tune profile", "stock", {"stock", "stage1", "stage2", "stage3", "big_turbo"},
     {"Stock", "Stage 1", "Stage 2", "Stage 3 hybrid", "Big turbo"}, 0, 0, 0},
    {"power_hp", "Peak power (hp)", "auto", {"auto"}, {"By tune"}, 200, 1500, 25},
    {"boost_alert", "Boost alert (psi)", "off", {"off"}, {"Off"}, 15, 40, 1},
    {"tire_psi", "Tire target (cold psi)", "38", {}, {}, 28, 46, 1},
    {"speed", "Speed in", "mph", {"mph", "kmh"}, {"mph", "km/h"}, 0, 0, 0},
    {"speed2", "Other speed unit too", "on", {"on", "off"}, {"On", "Off"}, 0, 0, 0},
    {"units", "Other units", "imperial", {"imperial", "metric"}, {"Imperial", "Metric"}, 0, 0, 0},
    {"screen", "Opening screen", "daily", {"daily", "daily2", "sport", "sportplus", "track", "gt"},
     {"Daily", "Daily V2", "Sport", "Sport+", "Track", "GT"}, 0, 0, 0},
    {"car", "Car", "auto",
     {"auto", "supra", "1series", "2series", "m2", "3series", "3wagon", "4series", "m4", "5series", "m550i", "m5", "7series",
      "x1", "x3", "x5", "mini"},
     {"Auto", "GR Supra", "1 Series", "2 Series", "M2", "3 Series", "3 Series wagon", "4 Series", "M4", "5 Series",
      "M550i", "M5", "7 Series", "X1", "X3", "X5", "MINI"}, 0, 0, 0},
    {"drive", "Driven wheels", "auto", {"auto", "rear", "all"}, {"Auto", "Rear", "All (xDrive)"}, 0, 0, 0},
    {"source", "Data source", "car", {"car", "demo"}, {"Car", "Demo"}, 0, 0, 0},
    {"debug_log", "Debug log", "off", {"off", "on"}, {"Off", "On"}, 0, 0, 0},
    {"center", "Middle of Daily V2", "nav", {"nav", "speed", "tires", "temps", "power", "blank"},
     {"Navigation", "Speed", "Tires", "Temperatures", "Power", "Blank"}, 0, 0, 0},
    {"gt_center", "Middle of GT", "tires", {"tires", "wheels", "temps", "gforce", "nav"},
     {"Tires", "Wheels", "Temperatures", "G-force", "Navigation"}, 0, 0, 0},
    {"hidden", "Hidden screens", "0", {}, {}, 0, (1 << kScreens) - 2, 1},  // never all of them
};
const Option kProfile[] = {kShiftRpm, kRedline, kPeakPower, kBoostAlert};
const char kHeader[] = "SUPRADASH1\n", kFile[] = "dash-options";

int listed(const Entry& e) {
  int n = 0;
  while (n < Entry::kMost && e.values[n]) ++n;
  return n;
}
int count(const Entry& e) { return listed(e) + (e.by ? (e.high - e.low) / e.by + 1 : 0); }

/* The value's place among the choices (a number between two: the lower), or -1. */
int place(const Entry& e, const char* value) {
  const int words = listed(e);
  for (int i = 0; i < words; ++i)
    if (!strcmp(e.values[i], value)) return i;
  if (!e.by || strspn(value, "0123456789") != strlen(value) || !*value) return -1;
  const int number = atoi(value);
  return number < e.low || number > e.high ? -1 : words + (number - e.low) / e.by;
}

void copy(char out[Options::kValueMax + 1], const char* value) {
  size_t size = strlen(value);
  if (size > Options::kValueMax) size = Options::kValueMax;
  memmove(out, value, size);
  out[size] = '\0';
}

bool path_of(char* out, size_t size, const char* folder, const char* end) {
  if (!folder || !*folder) return false;
  const int n = snprintf(out, size, "%s/%s%s", folder, kFile, end);
  return n > 0 && static_cast<size_t>(n) < size;
}

}  // namespace

Options::Options() {
  memset(ours_, 0, sizeof(ours_));
  memset(over_, 0, sizeof(over_));
  memset(car_, 0, sizeof(car_));
  memset(kept_, 0, sizeof(kept_));
  tune_ = 0;
  last_found_[0] = '\0';
  car_found("");
  for (int i = 0; i < kOptions; ++i) copy(manager_[i], kEntries[i].standard);
}

const char* Options::label(Option option) { return kEntries[option].label; }

const char* Options::name(Option option, const char* value) {
  const Entry& e = kEntries[option];
  const int at = place(e, value);
  return at >= 0 && at < listed(e) ? e.names[at] : value;
}

bool Options::valid(Option option, const char* value) { return place(kEntries[option], value) >= 0; }

void Options::step(Option option, const char* value, int by, char out[kValueMax + 1]) {
  const Entry& e = kEntries[option];
  const int words = listed(e), last = count(e) - 1;
  int at = place(e, value) + by;
  at = at < 0 ? 0 : at > last ? last : at;
  if (at < words) {
    copy(out, e.values[at]);
  } else {
    snprintf(out, kValueMax + 1, "%d", e.low + (at - words) * e.by);
  }
}

void Options::drop_old() {
  for (int i = 0; i < kOptions; ++i)
    if (strcmp(over_[i], manager_[i]) != 0) ours_[i][0] = '\0';
}

void Options::follow_tune() {
  const int now = place(kEntries[kTune], get(kTune));
  if (now == tune_) return;
  for (int i = 0; i < kKept; ++i) {
    const Option option = kProfile[i];
    copy(kept_[tune_][i], ours_[option]);
    copy(ours_[option], kept_[now][i]);
    copy(over_[option], manager_[option]);
  }
  tune_ = now;
}

void Options::manager(const nbt::app::Settings& settings) {
  for (int i = 0; i < kOptions; ++i) {
    const char* value = settings.get(kEntries[i].key, kEntries[i].standard);
    copy(manager_[i], valid(static_cast<Option>(i), value) ? value : kEntries[i].standard);
  }
  drop_old();
  follow_tune();
}

void Options::car_standard(Option option, int value) {
  char text[kValueMax + 1];
  snprintf(text, sizeof(text), "%d", value);
  if (valid(option, text)) copy(car_[option], text);
}

void Options::car_found(const char* name) { snprintf(found_, sizeof(found_), "Auto (%.8s)", *name ? name : "unknown"); }

const char* Options::base(int i) const {
  return car_[i][0] && !strcmp(manager_[i], kEntries[i].standard) ? car_[i] : manager_[i];
}

const char* Options::get(Option option) const { return ours_[option][0] ? ours_[option] : base(option); }

void Options::set(Option option, const char* value) {
  if (!valid(option, value)) return;
  char kept[kValueMax + 1];  // `value` may be our own
  copy(kept, value);
  copy(ours_[option], strcmp(kept, base(option)) ? kept : "");
  copy(over_[option], manager_[option]);
  if (option == kTune) follow_tune();
}

bool Options::remember_found(const char* key) {
  if (!key || !strcmp(key, last_found_)) return false;
  copy(last_found_, key);
  return true;
}

bool Options::chosen(Option option) const { return ours_[option][0] || strcmp(manager_[option], kEntries[option].standard); }

bool Options::shown(int screen) const { return !(atoi(get(kHidden)) >> screen & 1); }

int Options::shown_count() const {
  int n = 0;
  for (int i = 0; i < kScreens; ++i) n += shown(i);
  return n;
}

bool Options::toggle(int screen) {
  if (screen < 0 || screen >= kScreens || (shown(screen) && shown_count() == 1)) return false;
  char text[kValueMax + 1];
  snprintf(text, sizeof(text), "%d", atoi(get(kHidden)) ^ 1 << screen);
  set(kHidden, text);
  return true;
}

int Options::next_shown(int from, int by) const {
  int at = from;
  do at = (at + by + kScreens) % kScreens;
  while (!shown(at) && at != from);
  return at;
}

int Options::opening() const {
  const int at = place(kEntries[kFirstScreen], get(kFirstScreen));
  return shown(at) ? at : next_shown(at, 1);
}

void Options::step_opening(const char* value, int by, char out[kValueMax + 1]) const {
  const Entry& e = kEntries[kFirstScreen];
  int at = place(e, value);
  if (at < 0 || !shown(at)) at = opening();
  for (int to = at + by; to >= 0 && to < kScreens; to += by < 0 ? -1 : 1)
    if (shown(to)) {
      at = to;
      break;
    }
  copy(out, e.values[at]);
}

int Options::screens_named() { return listed(kEntries[kFirstScreen]); }

const char* Options::screen_name(int screen) { return kEntries[kFirstScreen].names[screen]; }

size_t Options::write(char* out, size_t size) const {
  size_t at = static_cast<size_t>(snprintf(out, size, "%s", kHeader));
  for (int i = 0; i < kOptions && at < size; ++i)
    if (ours_[i][0])
      at += static_cast<size_t>(snprintf(out + at, size - at, "%s %s %s\n", kEntries[i].key, ours_[i], over_[i]));
  if (at < size && last_found_[0]) at += static_cast<size_t>(snprintf(out + at, size - at, "found %s car\n", last_found_));
  // The tune the values above belong to, and what the others keep.
  if (at < size && tune_) at += static_cast<size_t>(snprintf(out + at, size - at, "profile %s now\n", kEntries[kTune].values[tune_]));
  for (int t = 0; t < kProfiles; ++t)
    for (int i = 0; i < kKept && at < size; ++i)
      if (t != tune_ && kept_[t][i][0])
        at += static_cast<size_t>(snprintf(out + at, size - at, "%s_%d %s kept\n", kEntries[kTune].values[t], i, kept_[t][i]));
  return at < size ? at : 0;
}

void Options::parse(const char* text) {
  if (strncmp(text, kHeader, sizeof(kHeader) - 1) != 0) return;
  for (const char* line = strchr(text, '\n'); line && line[1]; line = strchr(line + 1, '\n')) {
    char key[17], value[kValueMax + 1], over[kValueMax + 1];
    if (sscanf(line + 1, "%16s %12s %12s", key, value, over) != 3) continue;
    if (!strcmp(key, "found") && valid(kCarIs, value) && strcmp(value, "auto") != 0) copy(last_found_, value);
    if (!strcmp(key, "profile") && valid(kTune, value)) tune_ = place(kEntries[kTune], value);
    for (int t = 0; t < kProfiles; ++t) {
      const size_t name = strlen(kEntries[kTune].values[t]);
      const int i = !strncmp(key, kEntries[kTune].values[t], name) && key[name] == '_' && !key[name + 2] ? key[name + 1] - '0' : -1;
      if (i >= 0 && i < kKept && !strcmp(over, "kept") && valid(kProfile[i], value)) copy(kept_[t][i], value);
    }
    for (int i = 0; i < kOptions; ++i) {
      if (strcmp(key, kEntries[i].key) != 0 || !valid(static_cast<Option>(i), value)) continue;
      copy(ours_[i], value);
      copy(over_[i], over);
    }
  }
  drop_old();
  follow_tune();
}

bool Options::save(const char* folder) const {
  char path[256], fresh[256], text[kFileMax];
  if (!path_of(path, sizeof(path), folder, "") || !path_of(fresh, sizeof(fresh), folder, ".new")) return false;
  const size_t size = write(text, sizeof(text));
  const int fd = size ? open(fresh, O_WRONLY | O_CREAT | O_TRUNC, 0600) : -1;
  if (fd < 0) return false;
  // Whole or not at all: a new file takes the old one's name.
  const bool written = ::write(fd, text, size) == static_cast<ssize_t>(size) && fsync(fd) == 0;
  const bool closed = close(fd) == 0;
  if (written && closed && rename(fresh, path) == 0) return true;
  unlink(fresh);
  return false;
}

void Options::load(const char* folder) {
  char path[256], text[kFileMax + 1];
  if (!path_of(path, sizeof(path), folder, "")) return;
  const int fd = open(path, O_RDONLY);
  if (fd < 0) return;
  const ssize_t size = ::read(fd, text, kFileMax);
  close(fd);
  if (size <= 0) return;
  text[size] = '\0';
  parse(text);
}

}  // namespace supra
