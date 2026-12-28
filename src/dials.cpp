// SPDX-License-Identifier: MPL-2.0
#include "dials.hpp"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace supra {

namespace {
const float kDegree = 57.29578f;
const float kRim = Dial::kHalf - 5.0f;      // the rim's middle
const float kNeedleIn = 118, kNeedleOut = Dial::kHalf - 14.0f;
const int kFootFrom = 54, kFootTo = 126;    // the open foot's arc, degrees from the right

float clamp(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

/* `over` laid on `under` with `alpha`. */
struct Light {
  float r, g, b;
  void lay(uint32_t color, float alpha) {
    alpha = clamp(alpha);
    r += (static_cast<float>(color >> 16 & 0xff) - r) * alpha;
    g += (static_cast<float>(color >> 8 & 0xff) - g) * alpha;
    b += (static_cast<float>(color & 0xff) - b) * alpha;
  }
  uint32_t pixel() const {
    return 0xff000000u | static_cast<uint32_t>(r + 0.5f) << 16 | static_cast<uint32_t>(g + 0.5f) << 8 |
           static_cast<uint32_t>(b + 0.5f);
  }
};
/* How much of a pixel a line `wide` covers whose middle is `away`. */
float cover(float away, float wide) { return clamp(wide / 2 + 0.5f - fabsf(away)); }

lv_obj_t* make_canvas(lv_obj_t* parent, int x, int y, int size, lv_event_cb_t draw, void* self) {
  lv_obj_t* object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, size, size);
  lv_obj_set_scrollable(object, false);
  lv_obj_add_event_cb(object, draw, LV_EVENT_DRAW_MAIN, self);
  return object;
}
lv_value_precise_t whole(float x) { return static_cast<lv_value_precise_t>(lroundf(x)); }
}  // namespace

// --- Dial ---

Dial::Dial()
    : pixels_(NULL), needle_(NULL), rim_(NULL), shown_(-1), rim_to_(-1), rim_color_(0), seen_(0), moving_(false) {
  memset(&image_, 0, sizeof(image_));
  memset(&painted_, 0, sizeof(painted_));
}

void Dial::release() {
  free(pixels_);
  pixels_ = NULL;
}

void Dial::paint(const Scale& scale) {
  const float step = static_cast<float>(kSweep) / static_cast<float>(scale.steps * scale.small);
  for (int y = 0; y < kSize; ++y) {
    for (int x = 0; x < kSize; ++x) {
      const float dx = static_cast<float>(x) + 0.5f - kHalf, dy = static_cast<float>(y) + 0.5f - kHalf;
      const float r = sqrtf(dx * dx + dy * dy);
      Light light = {0, 0, 0};
      light.lay(kPage, 1);
      if (r < kHalf) {
        float turn = atan2f(dy, dx) * kDegree - kStart;
        if (turn < 0) turn += 360;
        // Deep blue, brightest low at the sides, black towards the middle and the top.
        const float out = clamp((r - 70) / 120), side = 0.35f + 0.65f * clamp(fabsf(dx) / kHalf + 0.25f * dy / kHalf);
        light.lay(0x050a14, clamp(kHalf - r));
        light.lay(0x0c3f96, clamp(kRim - r) * out * out * side * 0.75f);
        if (turn <= kSweep + 0.6f || turn >= 359.4f) {
          const float at = turn > 300 ? 0 : turn;
          // Fine rays.
          const float ray = fabsf(fmodf(at + 1.5f, 3) - 1.5f) / kDegree * r;
          light.lay(0x9cc4ff, cover(ray, 1) * clamp((r - 116) / 60) * clamp((184 - r) / 14) * 0.30f);
          const bool red = at / kSweep >= scale.red - 0.001f;
          if (red) light.lay(kNeedle, cover(r - (kHalf - 17.0f), 7) * 0.9f);
          // The lines: long ones with a number.
          const float place = at / step, off = fabsf(place - floorf(place + 0.5f)) * step / kDegree * r;
          const bool numbered = static_cast<int>(floorf(place + 0.5f)) % scale.small == 0;
          const float inner = numbered ? 180 : 188;
          light.lay(numbered ? 0xffffff : 0xb9c6d8, cover(off, numbered ? 3.2f : 1.8f) * clamp(r - inner) * clamp(kHalf - 11 - r));
          if (scale.mark >= 0)
            light.lay(kYellow, cover(fabsf(at - scale.mark * kSweep) / kDegree * r, 4) * clamp(r - 176) * clamp(kHalf - 11 - r));
          light.lay(red ? kNeedle : 0xdfe9f7, cover(r - kRim, 3));
        }
      }
      pixels_[y * kSize + x] = light.pixel();
    }
  }
}

bool Dial::build(lv_obj_t* parent, int x, int y, const Scale& scale) {
  const bool fresh = !pixels_;
  if (fresh) pixels_ = static_cast<uint32_t*>(malloc(sizeof(uint32_t) * kSize * kSize));
  if (!pixels_) return false;
  if (fresh || memcmp(&scale, &painted_, sizeof(scale)) != 0) paint(scale);
  painted_ = scale;
  image_.header.magic = LV_IMAGE_HEADER_MAGIC;
  image_.header.cf = LV_COLOR_FORMAT_XRGB8888;
  image_.header.w = image_.header.h = kSize;
  image_.header.stride = kSize * 4;
  image_.data_size = sizeof(uint32_t) * kSize * kSize;
  image_.data = reinterpret_cast<const uint8_t*>(pixels_);
  lv_obj_t* face = lv_image_create(parent);
  lv_image_set_src(face, &image_);
  lv_obj_set_pos(face, x, y);

  lv_obj_t* box = make_box(parent, x, y, kSize, kSize, 0, 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
  for (int i = 0; i <= scale.steps; ++i) {
    char text[8];
    snprintf(text, sizeof(text), "%d", i * scale.first_label);
    const float part = static_cast<float>(i) / static_cast<float>(scale.steps);
    const float angle = (kStart + kSweep * part) / kDegree;
    put(box, kMedium, part >= scale.red - 0.001f ? kNeedle : kText, text, kMiddle,
        kHalf + static_cast<int>(lroundf(cosf(angle) * 149)),
        kHalf + static_cast<int>(lroundf(sinf(angle) * 155)) - kMedium->cap_height / 2);
  }
  rim_ = make_arc(box, kSize - 4, 6, kBlue, kStart, 0, 0, false);
  lv_obj_set_style_arc_opa(rim_, LV_OPA_TRANSP, LV_PART_INDICATOR);
  rim_to_ = -1;
  rim_color_ = kBlue;
  needle_ = make_canvas(box, 0, 0, kSize, &Dial::on_draw, this);
  shown_ = -1;
  seen_ = 0;
  moving_ = false;
  return true;
}

void Dial::needle_area(float part, lv_area_t* out) const {
  lv_area_t box;
  lv_obj_get_coords(needle_, &box);
  const float angle = (kStart + kSweep * part) / kDegree;
  const float x1 = cosf(angle) * kNeedleIn, y1 = sinf(angle) * kNeedleIn, x2 = cosf(angle) * kNeedleOut,
              y2 = sinf(angle) * kNeedleOut;
  const int room = 9;
  out->x1 = box.x1 + kHalf + static_cast<int>(fminf(x1, x2)) - room;
  out->x2 = box.x1 + kHalf + static_cast<int>(fmaxf(x1, x2)) + room;
  out->y1 = box.y1 + kHalf + static_cast<int>(fminf(y1, y2)) - room;
  out->y2 = box.y1 + kHalf + static_cast<int>(fmaxf(y1, y2)) + room;
}

void Dial::update(float part, uint32_t rim, uint64_t now_ms) {
  part = part > 1 ? 1 : part;
  // Readings come ten times a second: the needle glides between them.
  float next = part;
  const uint64_t passed = now_ms - seen_;
  if (part >= 0 && shown_ >= 0 && passed < 500) {
    next = shown_ + (part - shown_) * (1 - expf(-static_cast<float>(passed) / 90));
    if (fabsf(part - next) < 0.0008f) next = part;
  }
  seen_ = now_ms;
  moving_ = part >= 0 && fabsf(part - next) > 0.0008f;
  if (fabsf(next - shown_) > 0.00001f) {
    lv_area_t area;
    if (shown_ >= 0) {
      needle_area(shown_, &area);
      lv_obj_invalidate_area(needle_, &area);
    }
    shown_ = next;
    if (shown_ >= 0) {
      needle_area(shown_, &area);
      lv_obj_invalidate_area(needle_, &area);
    }
  }
  const int to = shown_ > 0 ? static_cast<int>(lroundf(shown_ * kSweep)) : 0;
  if (to != rim_to_) {
    lv_arc_set_angles(rim_, 0, to);
    lv_obj_set_style_arc_opa(rim_, to ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_INDICATOR);
    rim_to_ = to;
  }
  if (rim != rim_color_) lv_obj_set_style_arc_color(rim_, lv_color_hex(rim), LV_PART_INDICATOR);
  rim_color_ = rim;
}

void Dial::on_draw(lv_event_t* event) {
  static_cast<const Dial*>(lv_event_get_user_data(event))->draw(lv_event_get_layer(event));
}

void Dial::draw(lv_layer_t* layer) const {
  if (shown_ < 0) return;
  lv_area_t area;
  lv_obj_get_coords(needle_, &area);
  const float angle = (kStart + kSweep * shown_) / kDegree, c = cosf(angle), s = sinf(angle);
  const float x = static_cast<float>(area.x1 + kHalf), y = static_cast<float>(area.y1 + kHalf);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.round_start = line.round_end = 1;
  line.p1.x = whole(x + c * kNeedleIn), line.p1.y = whole(y + s * kNeedleIn);
  line.p2.x = whole(x + c * kNeedleOut), line.p2.y = whole(y + s * kNeedleOut);
  // Its glow, then itself.
  static const struct {
    int width;
    lv_opa_t opa;
    uint32_t color;
  } kLines[] = {{13, LV_OPA_10, kNeedle}, {8, LV_OPA_30, kNeedle}, {4, LV_OPA_COVER, kNeedle}};
  for (int i = 0; i < 3; ++i) {
    line.width = kLines[i].width;
    line.opa = kLines[i].opa;
    line.color = lv_color_hex(kLines[i].color);
    lv_draw_line(layer, &line);
  }
}

// --- FootArc ---

void FootArc::build(lv_obj_t* parent, int x, int y) {
  lv_obj_t* box = make_box(parent, x, y, Dial::kSize, Dial::kSize, 0, 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
  make_arc(box, Dial::kSize - 4, 6, kTrack, 0, kFootFrom, kFootTo, false);
  arc_ = make_arc(box, Dial::kSize - 4, 6, kBlue, 0, kFootTo, kFootTo, false);
  lv_obj_set_style_arc_opa(arc_, LV_OPA_TRANSP, LV_PART_INDICATOR);
  from_ = kFootTo;
  color_ = kBlue;
}

void FootArc::update(float part, uint32_t color) {
  const int from = kFootTo - static_cast<int>(lroundf(clamp(part) * (kFootTo - kFootFrom)));
  if (from != from_) {
    lv_arc_set_angles(arc_, from, kFootTo);
    lv_obj_set_style_arc_opa(arc_, from < kFootTo ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_INDICATOR);
    from_ = from;
  }
  if (color != color_) lv_obj_set_style_arc_color(arc_, lv_color_hex(color), LV_PART_INDICATOR);
  color_ = color;
}

// --- TurnArrow ---

void TurnArrow::build(lv_obj_t* parent, int x, int y, int size) {
  size_ = size, bend_ = kNoBend;
  object_ = make_canvas(parent, x, y, size, &TurnArrow::on_draw, this);
}

void TurnArrow::update(Bend bend) {
  if (bend == bend_) return;
  bend_ = bend;
  lv_obj_invalidate(object_);
}

void TurnArrow::on_draw(lv_event_t* event) {
  static_cast<const TurnArrow*>(lv_event_get_user_data(event))->draw(lv_event_get_layer(event));
}

void TurnArrow::draw(lv_layer_t* layer) const {
  if (bend_ == kNoBend) return;
  // The left-hand ways in a square of 100; the right-hand ones mirrored.
  static const float kUp[] = {50, 92, 50, 34}, kSlight[] = {62, 92, 62, 62, 38, 36}, kSharp[] = {66, 92, 66, 26, 36, 54},
                     kSide[] = {68, 92, 68, 44, 36, 44}, kBack[] = {72, 92, 72, 32, 62, 22, 44, 22, 34, 32, 34, 62},
                     kRing[] = {50, 96, 50, 76};
  const float* way = kUp;
  int points = 2;
  const bool right = bend_ == kSlightRight || bend_ == kSharpRight || bend_ == kRightTurn || bend_ == kUTurnRight;
  switch (bend_) {
    case kSlightLeft: case kSlightRight: way = kSlight, points = 3; break;
    case kSharpLeft: case kSharpRight: way = kSharp, points = 3; break;
    case kLeftTurn: case kRightTurn: way = kSide, points = 3; break;
    case kUTurnLeft: case kUTurnRight: way = kBack, points = 6; break;
    case kRoundabout: way = kRing; break;
    default: break;
  }
  lv_area_t area;
  lv_obj_get_coords(object_, &area);
  const float left = static_cast<float>(area.x1), top = static_cast<float>(area.y1), scale = static_cast<float>(size_) / 100;
  const int thick = whole(13 * scale);
  if (bend_ == kArrive || bend_ == kRoundabout) {  // a ring: the destination with its dot, the roundabout with its road
    lv_draw_arc_dsc_t ring;
    lv_draw_arc_dsc_init(&ring);
    const bool arrive = bend_ == kArrive;
    ring.color = lv_color_hex(arrive ? kGreen : kBlue);
    ring.width = thick;
    ring.center.x = whole(left + 50 * scale), ring.center.y = whole(top + (arrive ? 50 : 46) * scale);
    ring.radius = static_cast<uint16_t>(whole((arrive ? 40 : 32) * scale));
    ring.start_angle = 0, ring.end_angle = 360;
    lv_draw_arc(layer, &ring);
    if (arrive) {
      ring.radius = static_cast<uint16_t>(whole(14 * scale));
      ring.width = ring.radius;
      lv_draw_arc(layer, &ring);
      return;
    }
  }
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = lv_color_hex(kBlue);
  line.width = thick;
  line.round_start = line.round_end = 1;
  float x[6], y[6];
  for (int i = 0; i < points; ++i) {
    x[i] = left + (right ? 100 - way[2 * i] : way[2 * i]) * scale;
    y[i] = top + way[2 * i + 1] * scale;
  }
  for (int i = 0; i + 1 < points; ++i) {
    line.p1.x = whole(x[i]), line.p1.y = whole(y[i]);
    line.p2.x = whole(x[i + 1]), line.p2.y = whole(y[i + 1]);
    lv_draw_line(layer, &line);
  }
  if (bend_ == kRoundabout) return;  // iDrive's code does not name the exit
  const float dx = x[points - 1] - x[points - 2], dy = y[points - 1] - y[points - 2], length = sqrtf(dx * dx + dy * dy);
  const float c = dx / length * scale, s = dy / length * scale, ex = x[points - 1], ey = y[points - 1];
  lv_draw_triangle_dsc_t head;
  lv_draw_triangle_dsc_init(&head);
  head.color = lv_color_hex(kBlue);
  head.opa = LV_OPA_COVER;
  head.p[0].x = whole(ex + c * 28), head.p[0].y = whole(ey + s * 28);
  head.p[1].x = whole(ex - c * 2 - s * 21), head.p[1].y = whole(ey - s * 2 + c * 21);
  head.p[2].x = whole(ex - c * 2 + s * 21), head.p[2].y = whole(ey - s * 2 - c * 21);
  lv_draw_triangle(layer, &head);
}

}  // namespace supra
