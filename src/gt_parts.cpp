// SPDX-License-Identifier: MPL-2.0
#include "gt_parts.hpp"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace supra {

namespace {
const float kDegree = 57.29578f;
const int kW = 1280, kH = 480;

float clamp(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

/* A grey pixel, or one of the few coloured ones, while it is mixed. */
struct Mix {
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
/* The same for a box from `x0`, `y0`. */
float inside(float x, float y, float x0, float y0, float w, float h) {
  return clamp(x - x0 + 0.5f) * clamp(x0 + w - x + 0.5f) * clamp(y - y0 + 0.5f) * clamp(y0 + h - y + 0.5f);
}
float bar_x(int i) { return Gt::kPanelLeft + 6 + static_cast<float>(i) * (Gt::kPanelRight - Gt::kPanelLeft - 12) / (Gt::kBars - 1); }

const uint32_t kGroove = 0x47494c, kRedZone = 0xbe1e24;

/* A dial: disc, ring, lines. `red`: the part where its red zone begins. */
void lay_dial(Mix* p, float dx, float dy, int steps, int small, float red) {
  const float r = sqrtf(dx * dx + dy * dy);
  if (r > Gt::kDial + 1) return;
  p->lay(0x000000, clamp(Gt::kDial - r + 0.5f) * 0.38f);
  if (r < 140) return;
  float turn = atan2f(dy, dx) * kDegree - Gt::kStart;
  if (turn < -1) turn += 360;
  if (turn > Gt::kSweep + 1) return;
  const float part = turn / Gt::kSweep;
  const float ends = clamp((turn + 0.2f) * 3) * clamp((Gt::kSweep + 0.2f - turn) * 3);
  p->lay(part >= red ? kRedZone : kGroove, cover(r - (Gt::kDial - Gt::kRing / 2.0f), Gt::kRing) * ends);
  // The lines: long ones with a number.
  const float step = static_cast<float>(Gt::kSweep) / static_cast<float>(steps * small);
  const float place = floorf(turn / step + 0.5f);
  const bool numbered = static_cast<int>(place) % small == 0;
  const float off = (turn - place * step) / kDegree * r;
  p->lay(numbered ? 0xf5f5f5 : 0x96989b, cover(off, numbered ? 2.2f : 1.2f) *
                                             clamp(r - (numbered ? 147 : 153)) * clamp(159 - r));
}

lv_obj_t* make_canvas(lv_obj_t* parent, int x, int y, int w, int h, lv_event_cb_t draw, void* self) {
  lv_obj_t* object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, w, h);
  lv_obj_set_scrollable(object, false);
  lv_obj_add_event_cb(object, draw, LV_EVENT_DRAW_MAIN, self);
  return object;
}

/* Draws in pixels from an object's corner. */
class Pen {
 public:
  Pen(lv_layer_t* layer, lv_obj_t* object, uint32_t color) : layer_(layer), color_(lv_color_hex(color)) {
    lv_obj_get_coords(object, &area_);
  }
  void line(float x1, float y1, float x2, float y2, int width) {
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color_;
    dsc.width = width;
    dsc.round_start = dsc.round_end = 1;
    dsc.p1 = at(x1, y1), dsc.p2 = at(x2, y2);
    lv_draw_line(layer_, &dsc);
  }
  void triangle(float x1, float y1, float x2, float y2, float x3, float y3) {
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.color = color_;
    dsc.opa = LV_OPA_COVER;
    dsc.p[0] = at(x1, y1), dsc.p[1] = at(x2, y2), dsc.p[2] = at(x3, y3);
    lv_draw_triangle(layer_, &dsc);
  }
  void box(int x, int y, int w, int h, int radius) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color_;
    dsc.radius = radius;
    const lv_area_t where = {area_.x1 + x, area_.y1 + y, area_.x1 + x + w - 1, area_.y1 + y + h - 1};
    lv_draw_rect(layer_, &dsc, &where);
  }
  void arc(int x, int y, int radius, int width, int from, int to) {
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.color = color_;
    dsc.width = width;
    dsc.center.x = area_.x1 + x, dsc.center.y = area_.y1 + y;
    dsc.radius = static_cast<uint16_t>(radius);
    dsc.start_angle = from, dsc.end_angle = to;
    lv_draw_arc(layer_, &dsc);
  }
  /* The track of a sliding tyre. */
  void skid(float x, float y, int waves) {
    static const float kSway[] = {0, 2, 0, -2};
    for (int i = 0; i < waves; ++i)
      line(x + kSway[i % 4], y + 2.5f * static_cast<float>(i), x + kSway[(i + 1) % 4], y + 2.5f * static_cast<float>(i + 1), 2);
  }

 private:
  lv_point_precise_t at(float x, float y) const {
    lv_point_precise_t p;
    p.x = static_cast<lv_value_precise_t>(static_cast<float>(area_.x1) + x);
    p.y = static_cast<lv_value_precise_t>(static_cast<float>(area_.y1) + y);
    return p;
  }
  lv_layer_t* layer_;
  lv_color_t color_;
  lv_area_t area_;
};
}  // namespace

float Gt::panel_top(float x) { return 30 + 22 * (x - 640) * (x - 640) / (230.0f * 230.0f); }

// --- GtFace ---

void GtFace::release() {
  free(pixels_);
  pixels_ = NULL;
}

void GtFace::paint(const Marks& marks) {
  for (int row = 0; row < kH; ++row) {
    const float y = static_cast<float>(row) + 0.5f;
    const float ground = 20 + 22 * sinf(3.14159265f * clamp(y / kH * 1.1f));
    for (int column = 0; column < kW; ++column) {
      const float x = static_cast<float>(column) + 0.5f;
      Mix p = {ground, ground, ground + 2};
      if (x < 400) {
        lay_dial(&p, x - Gt::kSpeedX, y - Gt::kDialY, marks.speed_steps, marks.speed_small, 2);
        // The fuel's half ring, and the frame of the range.
        const float fx = x - Gt::kSpeedX, fy = y - Gt::kFuelY, r = sqrtf(fx * fx + fy * fy);
        p.lay(kGroove, cover(r - (Gt::kFuelR - Gt::kSmallRing / 2.0f), Gt::kSmallRing) * clamp(0.5f - fy));
        p.lay(0x000000, inside(x, y, 152, Gt::kDialY + 62, 106, 28) * 0.35f);
      } else if (x > 880) {
        lay_dial(&p, x - Gt::kRevsX, y - Gt::kDialY, 8, 5, marks.red);
        const float bx = x - Gt::kRevsX, by = y - Gt::kBoostY, r = sqrtf(bx * bx + by * by);
        if (r < Gt::kBoostR + 1) {
          float turn = atan2f(by, bx) * kDegree - Gt::kStart;
          if (turn < 0) turn += 360;
          p.lay(kGroove, cover(r - (Gt::kBoostR - Gt::kSmallRing / 2.0f), Gt::kSmallRing) * clamp((Gt::kSweep - turn) * 0.8f + 0.5f));
        }
      }
      if (y < 152 && x > Gt::kPanelLeft - 1 && x < Gt::kPanelRight + 1) {
        const float top = Gt::panel_top(x), in = y < 96 ? 0 : (y - 96) * 58 / 54;
        p.lay(0x000000, clamp(y - top + 0.5f) * clamp(150.5f - y) * clamp(x - (Gt::kPanelLeft + in) + 0.5f) *
                            clamp(Gt::kPanelRight - in - x + 0.5f) * 0.35f);
        const int near = static_cast<int>(lroundf((x - bar_x(0)) / (bar_x(1) - bar_x(0))));
        if (near >= 0 && near < Gt::kBars)
          p.lay(0x55575b,
                cover(x - bar_x(near), 3) * clamp(y - top - 2.5f) * clamp(top + 24.5f - y));
        p.lay(0x9a9c9f, cover(x - 640, 1.2f) * clamp(y - 68) * clamp(142 - y));
      }
      if (y > 190 && y < 350 && x > 405 && x < 868) {
        const int left[2] = {Gt::kBrakeX, Gt::kGasX};
        for (int i = 0; i < 2; ++i) {
          const float x0 = static_cast<float>(left[i]);
          p.lay(0x787a7d, inside(x, y, x0, Gt::kPedalY, Gt::kPedalW, Gt::kPedalH));
          p.lay(0x101113, inside(x, y, x0 + 1, Gt::kPedalY + 1, Gt::kPedalW - 2, Gt::kPedalH - 2));
          for (int k = 1; k < 4; ++k)
            p.lay(0x96989b, inside(x, y, x0 - 7, Gt::kPedalY + Gt::kPedalH * static_cast<float>(k) / 4 - 0.6f, 5, 1.2f));
        }
      }
      pixels_[row * kW + column] = p.pixel();
    }
  }
}

bool GtFace::build(lv_obj_t* parent, const Marks& marks) {
  const bool fresh = !pixels_;
  if (fresh) pixels_ = static_cast<uint32_t*>(malloc(sizeof(uint32_t) * kW * kH));
  if (!pixels_) return false;
  if (fresh || memcmp(&marks, &painted_, sizeof(marks)) != 0) paint(marks);
  painted_ = marks;
  memset(&image_, 0, sizeof(image_));
  image_.header.magic = LV_IMAGE_HEADER_MAGIC;
  image_.header.cf = LV_COLOR_FORMAT_XRGB8888;
  image_.header.w = kW, image_.header.h = kH;
  image_.header.stride = kW * 4;
  image_.data_size = sizeof(uint32_t) * kW * kH;
  image_.data = reinterpret_cast<const uint8_t*>(pixels_);
  lv_obj_t* face = lv_image_create(parent);
  lv_image_set_src(face, &image_);
  lv_obj_set_pos(face, 0, 0);
  return true;
}

// --- GtRing ---

void GtRing::build(lv_obj_t* parent, int x, int y, int radius, int thick, int start, int sweep, uint32_t color) {
  lv_obj_t* box = make_box(parent, x - radius, y - radius, 2 * radius, 2 * radius, 0, 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
  arc_ = make_arc(box, 2 * radius, thick, color, start, 0, 0, false);
  lv_obj_set_style_arc_opa(arc_, LV_OPA_TRANSP, LV_PART_INDICATOR);
  sweep_ = sweep;
  shown_from_ = shown_to_ = 0;
  color_ = color;
  at_ = 0;
  seen_ = 0;
  moving_ = false;
}

void GtRing::update(float from, float to, uint32_t color, uint64_t now_ms) {
  to = clamp(to);
  const uint64_t passed = now_ms - seen_;
  float next = to;
  if (seen_ && passed < 500) {
    next = at_ + (to - at_) * (1 - expf(-static_cast<float>(passed) / 90));
    if (fabsf(to - next) < 0.002f) next = to;
  }
  seen_ = now_ms;
  at_ = next;
  moving_ = fabsf(to - next) > 0.002f;
  int a = static_cast<int>(lroundf(clamp(from) * static_cast<float>(sweep_)));
  int b = static_cast<int>(lroundf(next * static_cast<float>(sweep_)));
  if (a > b) {
    const int swap = a;
    a = b, b = swap;
  }
  if (a != shown_from_ || b != shown_to_) {
    lv_arc_set_angles(arc_, a, b);
    lv_obj_set_style_arc_opa(arc_, a == b ? LV_OPA_TRANSP : LV_OPA_COVER, LV_PART_INDICATOR);
    shown_from_ = a, shown_to_ = b;
  }
  if (color != color_) lv_obj_set_style_arc_color(arc_, lv_color_hex(color), LV_PART_INDICATOR);
  color_ = color;
}

// --- GtBars ---

void GtBars::build(lv_obj_t* parent) {
  object_ = make_canvas(parent, Gt::kPanelLeft, 30, Gt::kPanelRight - Gt::kPanelLeft, 50, &GtBars::on_draw, this);
  lit_ = 0;
  color_ = 0;
}

void GtBars::update(int lit, uint32_t color) {
  lit = lit < 0 ? 0 : lit > Gt::kBars ? Gt::kBars : lit;
  if (lit == lit_ && color == color_) return;
  if (color != color_) {
    lv_obj_invalidate(object_);
  } else {
    lv_area_t area;
    lv_obj_get_coords(object_, &area);
    const int low = lit < lit_ ? lit : lit_, high = lit < lit_ ? lit_ : lit;
    const int left = area.x1 - Gt::kPanelLeft;
    area.x1 = left + static_cast<int>(bar_x(low)) - 3;
    area.x2 = left + static_cast<int>(bar_x(high - 1)) + 4;
    lv_obj_invalidate_area(object_, &area);
  }
  lit_ = lit;
  color_ = color;
}

void GtBars::on_draw(lv_event_t* event) {
  static_cast<const GtBars*>(lv_event_get_user_data(event))->draw(lv_event_get_layer(event));
}

void GtBars::draw(lv_layer_t* layer) const {
  Pen pen(layer, object_, color_);
  for (int i = 0; i < lit_; ++i) {
    const float x = bar_x(i);
    pen.box(static_cast<int>(lroundf(x - 1.5f)) - Gt::kPanelLeft, static_cast<int>(lroundf(Gt::panel_top(x))) + 3 - 30, 3, 21, 0);
  }
}

// --- GtLamp ---

void GtLamp::build(lv_obj_t* parent, Kind kind, int x, int y) {
  kind_ = kind;
  color_ = 0;
  object_ = make_canvas(parent, x - kSize / 2, y - kSize / 2, kSize, kSize, &GtLamp::on_draw, this);
  word_.label = NULL;
  if (kind == kAbs) word_ = put(object_, kTiny, 0x696b6e, "ABS", kMiddle, kSize / 2, kSize / 2 - kTiny->cap_height / 2);
}

void GtLamp::update(uint32_t color) {
  if (color == color_) return;
  color_ = color;
  if (word_.label) set_color(word_, !color ? 0x696b6e : kind_ == kParked ? 0xffffff : 0x101113);
  lv_obj_invalidate(object_);
}

void GtLamp::become(Kind kind) {
  if (kind == kind_) return;
  kind_ = kind;
  color_ = 0;
  set_text(word_, kind == kParked ? "P" : "ABS");
  set_color(word_, 0x696b6e);
  lv_obj_invalidate(object_);
}

void GtLamp::on_draw(lv_event_t* event) {
  static_cast<const GtLamp*>(lv_event_get_user_data(event))->draw(lv_event_get_layer(event));
}

void GtLamp::draw(lv_layer_t* layer) const {
  const uint32_t dim = 0x696b6e;
  if (kind_ == kLeft || kind_ == kRight) {
    Pen pen(layer, object_, color_ ? color_ : 0x5a5c5f);
    const float m = kSize / 2, way = kind_ == kLeft ? -1 : 1;
    pen.triangle(m + 16 * way, m, m, m - 15, m, m + 15);
    pen.box(kind_ == kLeft ? kSize / 2 : kSize / 2 - 15, kSize / 2 - 6, 15, 12, 0);
    return;
  }
  // A lit lamp is a full disc with a dark sign, an unlit one a ring.
  const int half = kSize / 2;
  if (color_) {
    Pen(layer, object_, color_).box(0, 0, kSize, kSize, half);
  } else {
    Pen(layer, object_, 0x0e0f11).box(0, 0, kSize, kSize, half);
    Pen(layer, object_, dim).arc(half, half, half, 1, 0, 360);
  }
  Pen pen(layer, object_, !color_ ? dim : kind_ == kParked ? 0xffffff : 0x101113);
  switch (kind_) {
    case kTraction:  // a car from behind, its tyres' tracks winding
      pen.line(16, 11, 28, 11, 2);
      pen.line(16, 11, 13, 18, 2);
      pen.line(28, 11, 31, 18, 2);
      pen.box(11, 18, 22, 6, 2);
      pen.box(12, 24, 4, 3, 0);
      pen.box(28, 24, 4, 3, 0);
      pen.skid(14, 29, 3);
      pen.skid(30, 29, 3);
      break;
    case kSlip:  // one tyre alone, and its track
      pen.box(16, 8, 12, 17, 4);
      pen.skid(18, 28, 4);
      pen.skid(26, 28, 4);
      break;
    case kLight:
      pen.arc(22, 22, 12, 12, 270, 450);  // half a disc
      for (int i = 0; i < 4; ++i)  // level rays: the high beam's sign, also for the low one
        pen.line(8, 14 + 5.3f * static_cast<float>(i), 18, 14 + 5.3f * static_cast<float>(i), 2);
      break;
    case kParked:  // P in a ring, between two brake shoes
      pen.arc(half, half, 12, 2, 0, 360);
      pen.arc(half, half, 17, 2, 135, 225);
      pen.arc(half, half, 17, 2, 315, 405);
      break;
    default: break;  // ABS: its word
  }
}

}  // namespace supra
