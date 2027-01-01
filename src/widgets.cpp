// SPDX-License-Identifier: MPL-2.0
#include "widgets.hpp"

#include "car_shape.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "nbt/ui/motion.hpp"


namespace supra {

namespace {
const uint32_t kOrange = 0xff8a2b, kFlash = 0xdfeeff;
const uint32_t kZoneColors[4] = {kBlue, kGreen, kYellow, kRed};

/* `color` at a fifth of its light: a segment or zone that is off. */
uint32_t dark(uint32_t color) {
  return ((color >> 16 & 0xff) / 5 + 8) << 16 | ((color >> 8 & 0xff) / 5 + 10) << 8 | ((color & 0xff) / 5 + 13);
}
}  // namespace

uint32_t level_color(Level level, uint32_t normal) {
  return level == kDanger ? kRed : level == kCaution ? kYellow : level == kCold ? kBlue : normal;
}

Text make_text(lv_obj_t* parent, const lv_font_t* font, uint32_t color, const char* value) {
  Text text;
  memset(&text, 0, sizeof(text));
  text.color = color;
  text.label = lv_label_create(parent);
  lv_obj_remove_style_all(text.label);
  lv_obj_set_style_text_font(text.label, font, 0);
  lv_obj_set_style_text_color(text.label, lv_color_hex(color), 0);
  lv_obj_set_style_text_opa(text.label, LV_OPA_COVER, 0);
  lv_label_set_text(text.label, "");
  set_text(text, value);
  return text;
}

void set_text(Text& text, const char* value) {
  if (!strcmp(text.shown, value)) return;
  snprintf(text.shown, sizeof(text.shown), "%s", value);
  lv_label_set_text(text.label, text.shown);
}

void set_color(Text& text, uint32_t color) {
  if (text.color == color) return;
  text.color = color;
  lv_obj_set_style_text_color(text.label, lv_color_hex(color), 0);
}

lv_obj_t* make_box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, int radius) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_pos(box, x, y);
  lv_obj_set_size(box, w, h);
  lv_obj_set_style_bg_color(box, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(box, radius, 0);
  lv_obj_set_scrollable(box, false);
  return box;
}

lv_obj_t* make_card(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* card = make_box(parent, x, y, w, h, kCard, 20);
  // An outline, not a border: what is inside keeps the card's own corner as 0, 0.
  lv_obj_set_style_outline_width(card, 1, 0);
  lv_obj_set_style_outline_color(card, lv_color_hex(kEdge), 0);
  lv_obj_set_style_outline_opa(card, LV_OPA_COVER, 0);
  return card;
}

lv_obj_t* make_arc(lv_obj_t* box, int size, int thick, uint32_t color, int start, int from, int to,
                   bool rounded) {
  lv_obj_t* arc = lv_arc_create(box);
  lv_obj_remove_style_all(arc);
  lv_obj_set_size(arc, size, size);
  lv_obj_center(arc);
  lv_arc_set_rotation(arc, start);
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_angles(arc, from, to);
  lv_obj_set_style_arc_width(arc, 0, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, thick, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, rounded, LV_PART_INDICATOR);
  return arc;
}

namespace {
void put_at(lv_obj_t* label, const lv_font_t* font, Side side, int x, int y) {
  const int wide = lv_obj_get_style_width(lv_obj_get_parent(label), LV_PART_MAIN);
  const int top = y - cap_offset(font);
  if (side == kLeft) lv_obj_align(label, LV_ALIGN_TOP_LEFT, x, top);
  if (side == kMiddle) lv_obj_align(label, LV_ALIGN_TOP_MID, x - wide / 2, top);
  if (side == kRight) lv_obj_align(label, LV_ALIGN_TOP_RIGHT, x - wide, top);
}
}  // namespace

Text put(lv_obj_t* parent, const lv_font_t* font, uint32_t color, const char* value, Side side, int x, int y) {
  Text text = make_text(parent, font, color, value);
  // Figures of one width stand apart when large: closer together.
  const int space = font == kGiant ? -6 : font == kFigures ? -3 : font == kHuge ? -2 : font == kLarge ? -1 : 0;
  if (space) lv_obj_set_style_text_letter_space(text.label, space, 0);
  put_at(text.label, font, side, x, y);
  return text;
}

Text caption(lv_obj_t* parent, const char* value, Side side, int x, int y) {
  Text text = put(parent, kTiny, kMuted, value, side, x, y);
  lv_obj_set_style_text_letter_space(text.label, 1, 0);
  return text;
}

Value put_value(lv_obj_t* parent, const lv_font_t* font, const char* unit, Side side, int x, int y) {
  const lv_font_t* const small = kTiny;
  const int gap = font == kHuge ? 7 : 5, down = font->cap_height - small->cap_height;
  Value value;
  value.gap = side == kLeft ? gap : 0;
  value.x = x;
  value.unit = put(parent, small, kMuted, unit, side, x, y + down).label;
  lv_obj_update_layout(value.unit);
  value.number = put(parent, font, kText, "--", side,
                     side == kLeft ? x : x - lv_obj_get_width(value.unit) - gap, y);
  if (side == kLeft) {
    lv_obj_update_layout(value.number.label);
    lv_obj_set_x(value.unit, x + lv_obj_get_width(value.number.label) + gap);
  }
  return value;
}

// --- ModeBadge ---

void ModeBadge::build(lv_obj_t* parent, Side side, int x, int y) {
  side_ = side, x_ = x, mode_ = 0;
  box_ = make_box(parent, x, y, 10, kHigh, kPage, kHigh / 2);
  lv_obj_set_style_bg_opa(box_, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(box_, 1, 0);
  text_ = put(box_, kTiny, kText, "", kLeft, 11, (kHigh - kTiny->cap_height) / 2 - 1);
  lv_obj_set_hidden(box_, true);
}

void ModeBadge::update(const Reading& reading) {
  const int mode = reading.ok ? static_cast<int>(reading.value) : 0;
  if (mode == mode_) return;
  mode_ = mode;
  lv_obj_set_hidden(box_, !mode);
  if (!mode) return;
  char number[16];
  snprintf(number, sizeof(number), "MODE %d", mode);  // told by the car, but not known here
  const char* const name = drive_mode_name(mode) ? drive_mode_name(mode) : number;
  const uint32_t color = !strncmp(name, "SPORT+", 6) ? kRed
                         : !strncmp(name, "SPORT", 5) ? kOrange
                         : !strncmp(name, "ECO", 3)   ? kBlue
                                                      : kText;
  set_text(text_, name);
  set_color(text_, color);
  lv_obj_set_style_border_color(box_, lv_color_hex(color), 0);
  lv_obj_update_layout(text_.label);
  const int wide = lv_obj_get_width(text_.label) + 24;  // with its frame
  lv_obj_set_width(box_, wide);
  lv_obj_set_x(box_, side_ == kMiddle ? x_ - wide / 2 : x_);
}

// --- GearText ---

void GearText::build(const Text& text) {
  text_ = text;
  gear_ = -100;  // none shown yet
  since_ = seen_ = 0;
  from_ = 0;
}

void GearText::build_tile(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* tile = make_box(parent, x, y, w, h, kEdge, 12);
  build(put(tile, kGiant, kText, "-", kMiddle, w / 2, (h - kGiant->cap_height) / 2));
}

void GearText::update(const Reading& gear, uint64_t now_ms) {
  const Units any = {true, false};
  char shown[8];
  format_reading(shown, sizeof(shown), kGear, gear, any);
  set_text(text_, gear.ok ? shown : "-");
  const float now = gear.ok ? gear.value : -100;
  // Not when the screen was away meanwhile, nor for the first one.
  if (now != gear_ && now > -100 && gear_ > -100 && now_ms - seen_ < 400 && nbt::ui::motion()) {
    since_ = now_ms;
    from_ = now > gear_ ? 16 : -16;
  }
  gear_ = now;
  seen_ = now_ms;
  if (!since_) return;
  const float part = static_cast<float>(now_ms - since_) / kSlideMs, left = part >= 1 ? 0 : (1 - part) * (1 - part);
  lv_obj_set_style_translate_y(text_.label, static_cast<int>(static_cast<float>(from_) * left), 0);
  uint32_t color = 0;
  for (int shift = 0; shift < 24; shift += 8) {
    const float white = static_cast<float>(kText >> shift & 0xff), blue = static_cast<float>(kBlue >> shift & 0xff);
    color |= static_cast<uint32_t>(white + (blue - white) * left) << shift;
  }
  set_color(text_, color);
  if (part >= 1) since_ = 0;
}

// --- BandBar ---

int BandBar::place(float value) const {
  const Band band = band_of(channel_);
  const float part = (value - band.low) / (band.high - band.low);
  return static_cast<int>(lroundf((part < 0 ? 0 : part > 1 ? 1 : part) * static_cast<float>(w_)));
}

void BandBar::build(lv_obj_t* parent, Channel channel, int x, int y, int w, int h) {
  channel_ = channel;
  x_ = x, y_ = y, w_ = w, h_ = h;
  lit_ = at_ = -1;
  const Band band = band_of(channel);
  const int ends[5] = {0, place(band.ideal_low), place(band.ideal_high), place(band.danger), w};
  for (int i = 0; i < 4; ++i) {
    const int width = ends[i + 1] - ends[i] - (i < 3 ? 3 : 0);
    zones_[i] = width > 0 ? make_box(parent, x + ends[i], y, width, h, dark(kZoneColors[i]), h / 3) : NULL;
  }
  marker_ = make_box(parent, x, y - 5, 6, h + 10, kText, 3);
  lv_obj_set_hidden(marker_, true);
}

void BandBar::label(lv_obj_t* parent, const lv_font_t* font, Units units) {
  const Band band = band_of(channel_);
  const float values[3] = {band.ideal_low, band.ideal_high, band.danger};
  for (int i = 0; i < 3; ++i) {
    if (values[i] <= band.low) continue;
    char text[8];
    snprintf(text, sizeof(text), "%ld", lroundf(to_display(channel_, values[i], units)));
    // The last two are close together: one ends, the other begins, at its zone's edge.
    Text number = make_text(parent, font, kMuted, text);
    lv_obj_update_layout(number.label);
    const int wide = lv_obj_get_width(number.label), at = x_ + place(values[i]), last = x_ + w_ - wide;
    lv_obj_set_pos(number.label, i == 0 ? at - wide / 2 : i == 1 ? at - wide - 2 : at < last ? at : last, y_ + h_ + 13 - cap_offset(font));
  }
}

void BandBar::update(const Reading& reading) {
  const Level level = level_of(channel_, reading.value);
  const int lit = reading.ok ? static_cast<int>(level) : -1;
  if (lit != lit_) {
    if (lit_ >= 0 && zones_[lit_]) lv_obj_set_style_bg_color(zones_[lit_], lv_color_hex(dark(kZoneColors[lit_])), 0);
    if (lit >= 0 && zones_[lit]) lv_obj_set_style_bg_color(zones_[lit], lv_color_hex(kZoneColors[lit]), 0);
    if (lit < 0) lv_obj_set_hidden(marker_, true);
    if (lit_ < 0) lv_obj_set_hidden(marker_, false);
    lit_ = lit;
  }
  if (!reading.ok) return;
  const int at = place(reading.value);
  if (at != at_) lv_obj_set_x(marker_, x_ + (at < 3 ? 0 : at > w_ - 3 ? w_ - 6 : at - 3));
  at_ = at;
}

// --- RpmBar ---

bool RpmBar::build(lv_obj_t* parent, int x, int y, int w, int h, bool racing, int shift, int redline) {
  w_ = w, h_ = h, lean_ = racing ? h / 4 : 0;
  racing_ = racing, burning_ = false;
  shift_ = shift, redline_ = redline, lit_ = 0;
  object_ = lv_obj_create(parent);
  if (!object_) return false;
  lv_obj_remove_style_all(object_);
  lv_obj_set_pos(object_, x, y);
  lv_obj_set_size(object_, w + lean_, h);
  lv_obj_add_event_cb(object_, &RpmBar::on_draw, LV_EVENT_DRAW_MAIN, this);
  return true;
}

uint32_t RpmBar::color(int segment) const {
  const int rpm = segment * 100;
  if (burning_ && segment < lit_) return kRed;
  if (rpm >= redline_) return kRed;
  return rpm >= shift_ ? kOrange : rpm >= shift_ - 1000 ? kYellow : kBlue;
}

void RpmBar::touch(int from, int to) {
  if (from >= to) return;
  lv_area_t area;
  lv_obj_get_coords(object_, &area);
  const int left = area.x1;
  area.x1 = left + from * w_ / kSegments - 1;
  area.x2 = left + to * w_ / kSegments + lean_ + 1;
  lv_obj_invalidate_area(object_, &area);
}

void RpmBar::update(const Reading& reading) {
  int lit = reading.ok ? static_cast<int>(reading.value / 100.0f + 0.5f) : 0;
  lit = lit < 0 ? 0 : lit > kSegments ? kSegments : lit;
  const bool burning = racing_ && reading.ok && reading.value >= static_cast<float>(shift_);
  const int before = lit_;
  const bool turned = burning != burning_;
  lit_ = lit, burning_ = burning;
  if (turned) {
    touch(0, lit > before ? lit : before);
  } else {
    touch(lit < before ? lit : before, lit < before ? before : lit);
  }
}

void RpmBar::on_draw(lv_event_t* event) {
  static_cast<const RpmBar*>(lv_event_get_user_data(event))->draw(lv_event_get_layer(event));
}

void RpmBar::draw(lv_layer_t* layer) const {
  lv_area_t area;
  lv_obj_get_coords(object_, &area);
  for (int i = 0; i < kSegments; ++i) {
    const int left = area.x1 + i * w_ / kSegments, right = area.x1 + (i + 1) * w_ / kSegments - 4;
    const uint32_t full = color(i);
    const lv_color_t shown = lv_color_hex(i < lit_ ? full : dark(full));
    if (!racing_) {
      lv_draw_rect_dsc_t dsc;
      lv_draw_rect_dsc_init(&dsc);
      dsc.bg_color = shown;
      dsc.radius = 3;
      const lv_area_t at = {left, area.y1, right, area.y2};
      lv_draw_rect(layer, &dsc, &at);
      continue;
    }
    // Leaning to the right, rising from under half to the full height.
    const int high = h_ * (42 + 58 * i / kSegments) / 100, lean = lean_ * high / h_;
    const int top = area.y2 - high + 1;
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.color = shown;
    dsc.opa = LV_OPA_COVER;
    const int corners[2][3][2] = {{{left, area.y2}, {right, area.y2}, {left + lean, top}},
                                  {{right, area.y2}, {right + lean, top}, {left + lean, top}}};
    for (int t = 0; t < 2; ++t) {
      for (int p = 0; p < 3; ++p) {
        dsc.p[p].x = corners[t][p][0];
        dsc.p[p].y = corners[t][p][1];
      }
      lv_draw_triangle(layer, &dsc);
    }
    // Over the seam between the two.
    lv_draw_line_dsc_t seam;
    lv_draw_line_dsc_init(&seam);
    seam.color = shown;
    seam.width = 3;
    seam.p1.x = right - 1, seam.p1.y = area.y2 - 2;
    seam.p2.x = left + lean + 1, seam.p2.y = top + 2;
    lv_draw_line(layer, &seam);
  }
}

// --- ShiftLights ---

void ShiftLights::build(lv_obj_t* parent, int x, int y, int w, int h, bool racing) {
  const int gap = 8, each = (w - gap * (kLights - 1)) / kLights;
  for (int i = 0; i < kLights; ++i) {
    colors_[i] = kTrack;
    lights_[i] = make_box(parent, x + i * (each + gap), y, each, h, kTrack, racing ? 0 : h / 2);
  }
}

void ShiftLights::update(const Reading& rpm, int shift, bool strobe, uint64_t now_ms) {
  const int value = rpm.ok ? static_cast<int>(rpm.value) : 0;
  const bool now = value >= shift, off = now && strobe && now_ms / kStrobeMs % 2;
  const int lit = (value - shift + kBefore) * kLights / kBefore;
  for (int i = 0; i < kLights; ++i) {
    uint32_t color = i < 5 ? kGreen : i < 10 ? kYellow : kRed;
    if (now) color = off ? kTrack : kFlash;
    if (!now && i >= lit) color = kTrack;
    if (color == colors_[i]) continue;
    colors_[i] = color;
    lv_obj_set_style_bg_color(lights_[i], lv_color_hex(color), 0);
  }
}

// --- BoostBar ---

float boost_part(float kpa, float high) {
  const float part = (kpa - kBoostLow) / (high - kBoostLow);
  return part < 0 ? 0 : part > 1 ? 1 : part;
}

int BoostBar::place(float kpa) const {
  const float part = (kpa - kBoostLow) / (high_ - kBoostLow);
  return static_cast<int>((part < 0 ? 0 : part > 1 ? 1 : part) * static_cast<float>(w_));
}

void BoostBar::build(lv_obj_t* parent, int x, int y, int w, int h, float high_kpa, float alert_kpa) {
  x_ = x, w_ = w, high_ = high_kpa;
  from_ = wide_ = peak_at_ = -1;
  alert_ = false;
  make_box(parent, x, y, w, h, kTrack, 0);
  fill_ = make_box(parent, x, y, 0, h, kBlue, 0);
  make_box(parent, x + place(0) - 1, y - 4, 2, h + 8, kMuted, 0);
  if (alert_kpa > 0 && alert_kpa < high_) make_box(parent, x + place(alert_kpa) - 1, y - 4, 3, h + 8, kRed, 0);
  peak_ = make_box(parent, x, y - 4, 4, h + 8, kYellow, 0);
  lv_obj_set_hidden(peak_, true);
}

void BoostBar::update(const Reading& boost, float peak_kpa, bool alert) {
  const int zero = place(0), now = boost.ok ? place(boost.value) : zero;
  const int from = now < zero ? now : zero, wide = now < zero ? zero - now : now - zero;
  if (from != from_) lv_obj_set_x(fill_, x_ + from);
  if (wide != wide_) lv_obj_set_width(fill_, wide);
  if (alert != alert_) lv_obj_set_style_bg_color(fill_, lv_color_hex(alert ? kRed : kBlue), 0);
  from_ = from, wide_ = wide, alert_ = alert;
  const int peak = peak_kpa > 0 ? place(peak_kpa) : -1;
  if (peak == peak_at_) return;
  if (peak >= 0) lv_obj_set_x(peak_, x_ + (peak > w_ - 4 ? w_ - 4 : peak));
  lv_obj_set_hidden(peak_, peak < 0);
  peak_at_ = peak;
}

// --- PowerGraph ---

float PowerGraph::across(float rpm) const {
  const float part = (rpm - PowerCurve::kFirst) / (PowerCurve::kLast - PowerCurve::kFirst);
  return (part < 0 ? 0 : part > 1 ? 1 : part) * static_cast<float>(w_ - 1);
}

float PowerGraph::up(float shown) const {
  const float part = shown / static_cast<float>(top_);
  return (1 - (part < 0 ? 0 : part > 1 ? 1 : part)) * static_cast<float>(h_ - 1);
}

bool PowerGraph::build(lv_obj_t* parent, const lv_font_t* font, int x, int y, int w, int h) {
  x_ = x, y_ = y, w_ = w, h_ = h, top_ = 0, step_ = 1;
  live_x_ = -1, live_nm_y_ = live_kw_y_ = 0;
  version_ = 0;
  curve_ = NULL;
  units_.mph = units_.metric = false;
  for (int i = 0; i <= kRows; ++i) scale_[i] = make_text(parent, font, kMuted, "");
  for (int rpm = PowerCurve::kFirst; rpm <= PowerCurve::kLast; rpm += 1000) {
    char text[12];
    snprintf(text, sizeof(text), "%d", rpm / 1000);
    Text number = make_text(parent, font, kMuted, text);
    lv_obj_set_pos(number.label, x + static_cast<int>(across(static_cast<float>(rpm))) - 5, y + h + 13 - cap_offset(font));
  }
  object_ = lv_obj_create(parent);
  if (!object_) return false;
  lv_obj_remove_style_all(object_);
  // Room for the dots and the lines' width at the edges.
  lv_obj_set_pos(object_, x - 8, y - 8);
  lv_obj_set_size(object_, w + 16, h + 16);
  lv_obj_add_event_cb(object_, &PowerGraph::on_draw, LV_EVENT_DRAW_MAIN, this);
  return true;
}

void PowerGraph::update(const PowerCurve& curve, const Reading& rpm, const Reading& torque, Units units, int top) {
  bool changed = curve_ != &curve || version_ != curve.version();
  curve_ = &curve;
  version_ = curve.version();
  units_ = units;
  const float best = fmaxf(to_display(kTorque, curve.best_nm(), units), to_display(kPower, curve.best_kw(), units));
  if (best > static_cast<float>(top)) top = (static_cast<int>(best) / 100 + 1) * 100;
  if (top != top_) {
    top_ = top;
    step_ = (top + 699) / 700 * 100;
    const lv_font_t* const font = lv_obj_get_style_text_font(scale_[0].label, LV_PART_MAIN);
    const int half = cap_offset(font) + font->cap_height / 2;
    for (int i = 0; i <= kRows; ++i) {
      char text[12] = "";
      if (i * step_ <= top_) snprintf(text, sizeof(text), "%d", i * step_);
      set_text(scale_[i], text);
      const int right = x_ - 10 - lv_obj_get_style_width(lv_obj_get_parent(scale_[i].label), LV_PART_MAIN);
      lv_obj_align(scale_[i].label, LV_ALIGN_TOP_RIGHT, right,
                   y_ + static_cast<int>(up(static_cast<float>(i * step_))) - half);
    }
    changed = true;
  }
  int x = -1, nm = 0, kw = 0;
  if (rpm.ok && torque.ok && rpm.value >= PowerCurve::kFirst) {
    x = static_cast<int>(across(rpm.value));
    nm = static_cast<int>(up(to_display(kTorque, torque.value, units)));
    kw = static_cast<int>(up(to_display(kPower, power_kw(torque.value, rpm.value), units)));
  }
  if (x != live_x_ || nm != live_nm_y_ || kw != live_kw_y_) changed = true;
  live_x_ = x, live_nm_y_ = nm, live_kw_y_ = kw;
  if (changed) lv_obj_invalidate(object_);
}

void PowerGraph::on_draw(lv_event_t* event) {
  static_cast<const PowerGraph*>(lv_event_get_user_data(event))->draw(lv_event_get_layer(event));
}

void PowerGraph::draw(lv_layer_t* layer) const {
  if (!curve_ || top_ <= 0) return;
  lv_area_t area;
  lv_obj_get_coords(object_, &area);
  const int left = area.x1 + 8, top = area.y1 + 8;
  lv_draw_rect_dsc_t box;
  lv_draw_rect_dsc_init(&box);
  box.bg_color = lv_color_hex(kTrack);
  for (int value = 0; value <= top_; value += step_) {
    const int y = top + static_cast<int>(up(static_cast<float>(value)));
    const lv_area_t line = {left, y, left + w_ - 1, y};
    lv_draw_rect(layer, &box, &line);
  }
  if (live_x_ >= 0) {
    box.bg_color = lv_color_hex(kDim);
    const lv_area_t line = {left + live_x_, top, left + live_x_, top + h_ - 1};
    lv_draw_rect(layer, &box, &line);
  }
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.width = 3;
  line.round_start = line.round_end = 1;
  for (int power = 0; power < 2; ++power) {
    line.color = lv_color_hex(power ? kPowerColor : kBlue);
    for (int i = 0; i + 1 < PowerCurve::kPoints; ++i) {
      if (curve_->torque(i) < 0 || curve_->torque(i + 1) < 0) continue;
      lv_point_precise_t* const ends[2] = {&line.p1, &line.p2};
      for (int e = 0; e < 2; ++e) {
        const float rpm = static_cast<float>(PowerCurve::rpm(i + e)), nm = curve_->torque(i + e);
        const float shown = power ? to_display(kPower, power_kw(nm, rpm), units_) : to_display(kTorque, nm, units_);
        ends[e]->x = static_cast<lv_value_precise_t>(left + static_cast<int>(across(rpm)));
        ends[e]->y = static_cast<lv_value_precise_t>(top + static_cast<int>(up(shown)));
      }
      lv_draw_line(layer, &line);
    }
  }
  if (live_x_ < 0) return;
  for (int power = 0; power < 2; ++power) {
    const int x = left + live_x_, y = top + (power ? live_kw_y_ : live_nm_y_);
    box.radius = LV_RADIUS_CIRCLE;
    box.bg_color = lv_color_hex(power ? kPowerColor : kBlue);
    box.border_width = 2;
    box.border_color = lv_color_hex(kText);
    const lv_area_t dot = {x - 6, y - 6, x + 6, y + 6};
    lv_draw_rect(layer, &box, &dot);
  }
}

// --- CarView ---

lv_obj_t* CarView::part(lv_obj_t* parent, float x, float y, float w, float h, int radius) {
  // In tools/make_car.py's units, `x` and `y` the middle: 1/200 of the car's width.
  const int wide = static_cast<int>(lroundf(w * scale_)), high = static_cast<int>(lroundf(h * scale_));
  const float left = static_cast<float>(x_) + x * scale_ - static_cast<float>(wide) / 2;
  const float top = static_cast<float>(y_) + y * scale_ - static_cast<float>(high) / 2;
  return make_box(parent, static_cast<int>(lroundf(left)), static_cast<int>(lroundf(top)), wide, high, kDim, radius);
}

void CarView::build(lv_obj_t* parent, int x, int y, bool large, const CarLook& look) {
  const car_shape& shape = car_shapes[look.body];
  const lv_image_dsc_t* const car = large ? shape.large : shape.small;
  const lv_image_dsc_t* const tyres[2] = {large ? &tyre_image_large : &tyre_image_small,
                                          large ? shape.rear_tyre_large : shape.rear_tyre_small};
  x_ = x, y_ = y, degrees_ = 0, engine_ = NULL, gearbox_count_ = shaft_count_ = 0;
  scale_ = static_cast<float>(car->header.w) / 200.0f;
  engine_color_ = gearbox_color_ = shaft_color_ = kDim;
  lv_obj_t* image = lv_image_create(parent);
  lv_image_set_src(image, car);
  lv_obj_set_pos(image, x, y);
  // Lines first: the tyres, the engine and the gears lie over their ends.
  const float axle = shape.side * 2 - 15;
  if (look.front) shaft(parent, 100, shape.front, axle, 5, 0);
  if (look.rear) shaft(parent, 100, shape.rear, axle, 5, 0);
  // A row of cylinders 15.2 apart; from eight on two rows.
  const bool two = look.cylinders >= 8;
  const int each = two ? look.cylinders / 2 : look.cylinders;
  const float bore = 15.2f, length = 16 + bore * static_cast<float>(each - 1), wide = two ? 58 : 38;
  if (!look.across) {
    // Engine, gearbox (its bell, then the narrower case), shaft, rear gears.
    const float top = shape.front - 38, end = top + length;
    shaft(parent, 100, (end + 61 + shape.rear) / 2, 6, shape.rear - end - 61, 0);
    shaft(parent, 100, shape.rear, 24, 28, 3);
    shaft(parent, 100, end + 67, 14, 7, 0);
    gearbox(parent, 100, end + 11, 34, 18, 2);
    gearbox(parent, 100, end + 41, 22, 46, 3);
    if (look.front) {
      // xDrive: the transfer case behind the gearbox, a shaft beside it to the front.
      const float beside = 100 + wide / 2 + 8;
      shaft(parent, (106 + beside) / 2, end + 60, beside - 94, 12, 3);
      shaft(parent, beside, (shape.front + end + 60) / 2, 5, end + 60 - shape.front, 0);
      shaft(parent, beside, shape.front, 16, 20, 3);
    }
    engine_ = part(parent, 100, top + length / 2, wide, length, 4);
  } else {
    // Across, ahead of the front axle; the gearbox beside it.
    const float middle = 100 - 19, ahead = shape.front - 18;
    if (look.rear) {
      shaft(parent, 100, (shape.front + shape.rear) / 2, 6, shape.rear - shape.front, 0);
      shaft(parent, 100, shape.rear, 24, 28, 3);
    }
    shaft(parent, 100, shape.front, 26, 20, 3);
    gearbox(parent, middle + length / 2 + 17, ahead + 2, 30, 32, 3);
    engine_ = part(parent, middle, ahead, length, 36, 4);
  }
  for (int i = 0; i < look.cylinders; ++i) {
    const float along = bore * (static_cast<float>(i % each) - static_cast<float>(each - 1) / 2);
    const float aside = two ? (i < each ? -14.0f : 14.0f) : 0;
    lv_obj_t* hole = look.across ? part(parent, 100 - 19 + along, shape.front - 18, 10.6f, 20, large ? 3 : 2)
                                 : part(parent, 100 + aside, shape.front - 38 + length / 2 + along, 20, 10.6f, large ? 3 : 2);
    lv_obj_set_style_bg_color(hole, lv_color_hex(0x0a0e14), 0);
  }
  for (int i = 0; i < 4; ++i) {
    const lv_image_dsc_t* const tyre = tyres[i / 2];
    wheels_[i] = lv_image_create(parent);
    lv_image_set_src(wheels_[i], tyre);
    const float middle_x = (100 + (i & 1 ? shape.side : -shape.side)) * scale_;
    const float middle_y = (i < 2 ? shape.front : shape.rear) * scale_;
    lv_obj_set_pos(wheels_[i], x + static_cast<int>(lroundf(middle_x)) - tyre->header.w / 2,
                   y + static_cast<int>(lroundf(middle_y)) - tyre->header.h / 2);
    colors_[i] = 0;
  }
}

void CarView::shaft(lv_obj_t* parent, float x, float y, float w, float h, int radius) {
  if (shaft_count_ < kShaftParts) shaft_[shaft_count_++] = part(parent, x, y, w, h, radius);
}

void CarView::gearbox(lv_obj_t* parent, float x, float y, float w, float h, int radius) {
  if (gearbox_count_ < kGearboxParts) gearbox_[gearbox_count_++] = part(parent, x, y, w, h, radius);
}

void CarView::update(const uint32_t tyres[4], float steer, uint32_t engine, uint32_t gearbox, bool driven) {
  for (int i = 0; i < 4; ++i) {
    if (tyres[i] == colors_[i]) continue;
    colors_[i] = tyres[i];
    lv_obj_set_style_image_recolor(wheels_[i], lv_color_hex(tyres[i]), 0);
    lv_obj_set_style_image_recolor_opa(wheels_[i], tyres[i] ? LV_OPA_70 : LV_OPA_TRANSP, 0);
  }
  if (engine != engine_color_) lv_obj_set_style_bg_color(engine_, lv_color_hex(engine), 0);
  engine_color_ = engine;
  if (gearbox != gearbox_color_)
    for (int i = 0; i < gearbox_count_; ++i) lv_obj_set_style_bg_color(gearbox_[i], lv_color_hex(gearbox), 0);
  gearbox_color_ = gearbox;
  const uint32_t shaft = driven ? kBlue : kDim;
  if (shaft != shaft_color_)
    for (int i = 0; i < shaft_count_; ++i) lv_obj_set_style_bg_color(shaft_[i], lv_color_hex(shaft), 0);
  shaft_color_ = shaft;
  int degrees = static_cast<int>(lroundf(steer));
  degrees = degrees < -35 ? -35 : degrees > 35 ? 35 : degrees;
  if (degrees == degrees_) return;
  degrees_ = degrees;
  for (int i = 0; i < 2; ++i) lv_image_set_rotation(wheels_[i], degrees * 10);
}

}  // namespace supra
