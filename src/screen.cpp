// SPDX-License-Identifier: MPL-2.0
#include "screen.hpp"

#include <GLES2/gl2.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nbt/app/log.hpp"
#include "nbt/ui/draw.hpp"

namespace supra {

namespace {

const int kRing = 150, kReach = kRing / 2 - 8;  // the g meter, and how far its dot goes
const Channel kTrackHeat[4] = {kCoolant, kOil, kGearbox, kCharge};  // the last: air_channel()
const char* const kWheelNames[4] = {"FL", "FR", "RL", "RR"};
const float kNoPeak = -1000;
const uint32_t kFlashMark = 0xdfeeff;  // the shift lights' strobe

/* A panel of the track screen: square, with a red edge. */
lv_obj_t* make_panel(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* panel = make_box(parent, x, y, w, h, 0x0d1014, 0);
  make_box(panel, 0, 0, w, 2, kRed, 0);
  return panel;
}

}  // namespace

uint32_t rpm_color(const Reading& rpm, const Look& look, uint64_t now_ms) {
  if (!rpm.ok) return kText;
  const int limit = look.shift < look.redline ? look.shift : look.redline;
  const int near = look.shift - 1000 < look.redline - 500 ? look.shift - 1000 : look.redline - 500;
  if (rpm.value >= static_cast<float>(limit)) return look.strobe && now_ms / 167 % 2 ? 0x9c342c : kRed;
  return rpm.value >= static_cast<float>(near) ? kYellow : kText;
}

Screen::Screen() : page_(kDaily), built_(false), moving_(false) {
  memset(&scaled_, 0, sizeof(scaled_));
  memset(&look_, 0, sizeof(look_));
  reset_peaks();
}

void Screen::reset_peaks() {
  curve_.clear();
  peak_boost_ = kNoPeak;
  peak_g_ = 0;
  balance_shown_ = 0;
}

void Screen::show_value(Text& text, Channel channel, const Reading& reading, bool unit, Units units) {
  char value[16], whole[24];
  format_reading(value, sizeof(value), channel, reading, units);
  snprintf(whole, sizeof(whole), "%s%s%s", value, unit && reading.ok ? " " : "",
           unit && reading.ok ? unit_name(channel, units) : "");
  set_text(text, whole);
}

void Screen::show_number(Value& value, const char* number) {
  if (!strcmp(value.number.shown, number)) return;
  set_text(value.number, number);
  if (!value.gap) return;  // it ends at its unit, which stays
  lv_obj_update_layout(value.number.label);
  lv_obj_set_x(value.unit, value.x + lv_obj_get_width(value.number.label) + value.gap);
}

void Screen::show_value(Value& value, Channel channel, const Reading& reading) {
  char number[16];
  format_reading(number, sizeof(number), channel, reading, look_.units);
  show_number(value, number);
}

void Screen::build_temperature(Temperature& t, lv_obj_t* parent, Channel channel, int x, int y, int w,
                               int bar_h, const lv_font_t* font, bool labels) {
  t.channel = channel;
  const char* const name = channel == kCoolant   ? "COOLANT"
                           : channel == kOil     ? "OIL"
                           : channel == kGearbox ? "TRANSMISSION"
                           : channel == kCharge  ? "CHARGE AIR"
                                                 : "INTAKE AIR";
  // With the zones' values there is no room beside the number: the name goes over it.
  const int under = labels ? 22 : 0;
  caption(parent, name, kLeft, x, labels ? y : y + font->cap_height - kTiny->cap_height);
  t.value = put_value(parent, font, unit_name(channel, look_.units), labels ? kLeft : kRight,
                      labels ? x : x + w, y + under);
  t.bar.build(parent, channel, x, y + under + font->cap_height + 12, w, bar_h);
  if (labels) t.bar.label(parent, kTiny, look_.units);
}

void Screen::update_temperature(Temperature& t, const Readings& r) {
  const Reading& reading = r.at[t.channel];
  show_value(t.value, t.channel, reading);
  // Only a warning colours the number: that it is cold the bar shows.
  const Level level = reading.ok ? level_of(t.channel, reading.value) : kNormal;
  set_color(t.value.number, level_color(level == kCold ? kNormal : level, kText));
  t.bar.update(reading);
}

void Screen::build_air(Temperature air[2], lv_obj_t* parent, int x, int y, int w, int bar_h,
                       const lv_font_t* font, bool labels) {
  lv_obj_update_layout(parent);
  for (int i = 0; i < 2; ++i) {
    air[i].box = make_box(parent, 0, 0, lv_obj_get_width(parent), lv_obj_get_height(parent), 0, 0);
    lv_obj_set_style_bg_opa(air[i].box, LV_OPA_TRANSP, 0);
    build_temperature(air[i], air[i].box, i ? kIntake : kCharge, x, y, w, bar_h, font, labels);
    lv_obj_set_hidden(air[i].box, i != 0);
  }
}

void Screen::update_air(Temperature air[2], const Readings& r) {
  const Channel shown = air_channel(r);
  for (int i = 0; i < 2; ++i) {
    lv_obj_set_hidden(air[i].box, air[i].channel != shown);
    if (air[i].channel == shown) update_temperature(air[i], r);
  }
}

float Screen::tyre_target(const Readings& r, int wheel) const {
  const Reading& own = r.at[kTyreTarget + wheel];
  return look_.car_targets && own.ok ? own.value : wheel < 2 ? look_.tyre_bar : look_.tyre_rear_bar;
}

uint32_t Screen::tyre_color(const Readings& r, int wheel, uint32_t normal) const {
  const Reading& tyre = r.at[kTyre + wheel];
  return tyre.ok ? level_color(tyre_level(tyre.value, tyre_target(r, wheel)), normal) : normal;
}

void Screen::update_car(CarView& car, const Readings& r, float steer, float angle, uint64_t now_ms) {
  uint32_t tyres[4];
  for (int i = 0; i < 4; ++i) tyres[i] = tyre_color(r, i, 0);
  // Running wide the front tyres slide, with the tail coming round the rear ones.
  const float kNoticeable = 2;  // degrees
  if (fabsf(angle) >= kNoticeable && (!look_.strobe || now_ms / 167 % 2 == 0))
    for (int i = 0; i < 2; ++i) tyres[angle > 0 ? i : 2 + i] = kRed;
  // The engine in the colour of the worse of its two fluids.
  const Reading &coolant = r.at[kCoolant], &oil = r.at[kOil], &gearbox = r.at[kGearbox];
  int worst = -1;
  if (coolant.ok) worst = level_of(kCoolant, coolant.value);
  if (oil.ok && level_of(kOil, oil.value) > worst) worst = level_of(kOil, oil.value);
  const uint32_t engine = worst < 0 ? kDim : level_color(static_cast<Level>(worst), kGreen);
  car.update(tyres, steer, engine, gearbox.ok ? level_color(level_of(kGearbox, gearbox.value), kGreen) : kDim,
             r.at[kTorque].ok && r.at[kTorque].value > 20);
}

bool Screen::too_much(const Reading& boost) const {
  return boost.ok && look_.boost_alert > 0 && boost.value >= look_.boost_alert;
}

void Screen::update_boost(BoostBar& bar, Value& value, Text& peak, const Reading& boost) {
  const bool alert = too_much(boost);
  show_value(value, kBoost, boost);
  set_color(value.number, alert ? kRed : kText);
  bar.update(boost, peak_boost_, alert);
  char text[24] = "";
  if (peak_boost_ > 0)
    snprintf(text, sizeof(text), "MAX %.1f", static_cast<double>(to_display(kBoost, peak_boost_, look_.units)));
  set_text(peak, text);
}

/* "MAX 480 @ 3200", "" before the first. */
void Screen::show_best(Text& text, Channel channel, float value, float rpm) {
  char shown[24] = "";
  if (value > 0)
    snprintf(shown, sizeof(shown), "MAX %ld @ %ld", lroundf(to_display(channel, value, look_.units)),
             lroundf(rpm / 50) * 50);
  set_text(text, shown);
}

// --- Everyday ---

void Screen::build_daily(lv_obj_t* page) {
  const int side = 376, end = side - 20, long_ = side - 40;

  lv_obj_t* fuel = make_card(page, 16, 16, side, 168);
  caption(fuel, "FUEL", kLeft, 20, 22);
  caption(fuel, "RANGE", kRight, end, 22);
  fuel_ = put_value(fuel, kLarge, unit_name(kFuel, look_.units), kLeft, 20, 52);
  range_ = put_value(fuel, kLarge, unit_name(kRange, look_.units), kRight, end, 52);
  make_box(fuel, 20, 98, long_, 12, kTrack, 6);
  fuel_bar_ = make_box(fuel, 20, 98, 0, 12, kBlue, 6);
  fuel_width_ = 0;
  fuel_level_ = kNormal;
  caption(fuel, "E", kLeft, 20, 126);
  caption(fuel, "1/2", kMiddle, side / 2, 126);
  caption(fuel, "F", kRight, end, 126);

  lv_obj_t* engine = make_card(page, 16, 200, side, 264);
  caption(engine, "GEAR", kLeft, 20, 22);
  caption(engine, "RPM", kRight, end, 22);
  daily_gear_.build_tile(engine, 20, 49, 92, 108);
  daily_rpm_ = put(engine, kFigures, kText, "--", kRight, end,
                   58 + kGiant->cap_height - kFigures->cap_height);
  // A slim bar; from the redline on its track is dark red.
  const int red = long_ * look_.redline / RpmBar::kTop;
  make_box(engine, 20, 190, long_, 12, kTrack, 6);
  make_box(engine, 20 + red, 190, long_ - red, 12, 0x3b1715, 6);
  daily_rpm_bar_ = make_box(engine, 20, 190, 0, 12, kBlue, 6);
  daily_rpm_width_ = 0;
  daily_rpm_color_ = kBlue;
  make_box(engine, 20 + long_ * look_.shift / RpmBar::kTop - 1, 186, 3, 20, kFlashMark, 1);
  for (int i = 0; i <= 8; i += 2) {
    char text[12];
    snprintf(text, sizeof(text), "%d", i);
    caption(engine, text, i == 0 ? kLeft : i == 8 ? kRight : kMiddle, 20 + long_ * i / 8, 220);
  }

  // The speed: a dial with its scale round the number.
  lv_obj_t* middle = make_card(page, 408, 16, 464, 448);
  const int size = 432, steps = look_.units.mph ? 8 : 13;
  lv_obj_t* dial = make_box(middle, 16, 14, size, size, kCard, 0);
  lv_obj_set_style_bg_opa(dial, LV_OPA_TRANSP, 0);
  make_arc(dial, size, 14, kTrack, 135, 0, 270, true);
  speed_arc_ = make_arc(dial, size, 14, kBlue, 135, 0, 0, true);
  lv_obj_set_style_arc_opa(speed_arc_, LV_OPA_TRANSP, LV_PART_INDICATOR);
  speed_angle_ = -1;
  for (int i = 0; i <= steps; ++i) {
    char text[8];
    snprintf(text, sizeof(text), "%d", i * 20);
    const float angle = (135.0f + 270.0f * static_cast<float>(i) / static_cast<float>(steps)) / 57.29578f;
    const float away = static_cast<float>(size) / 2 - 40;
    put(dial, kTiny, kMuted, text, kMiddle, size / 2 + static_cast<int>(cosf(angle) * away),
        size / 2 + static_cast<int>(sinf(angle) * away) - kTiny->cap_height / 2);
  }
  speed_ = put(dial, kGiant, kText, "--", kMiddle, size / 2, 142);
  put(dial, kMedium, kMuted, unit_name(kSpeed, look_.units), kMiddle, size / 2, 254);
  speed_other_ = put(dial, kMedium, kText, "", kMiddle, size / 2, 326);
  modes_[kDaily].build(dial, kMiddle, size / 2, 366);
  outside_ = put(middle, kTiny, kMuted, "", kLeft, 20, 22);

  lv_obj_t* tyres = make_card(page, 888, 16, side, 272);
  caption(tyres, look_.units.metric ? "TIRES  BAR" : "TIRES  PSI", kLeft, 20, 22);
  daily_car_.build(tyres, (side - 91) / 2, 54, false, look_.car);
  for (int i = 0; i < 4; ++i) {
    const bool right = i & 1;
    const int y = i < 2 ? 74 : 182, x = right ? side / 2 + 62 : side / 2 - 62;
    daily_tyres_[i].bar = put(tyres, kLarge, kText, "--", right ? kLeft : kRight, x, y);
    daily_tyres_[i].degrees = put(tyres, kTiny, kMuted, "", right ? kLeft : kRight, x, y + 34);
  }

  lv_obj_t* boost = make_card(page, 888, 304, side, 160);
  caption(boost, "BOOST", kLeft, 20, 22);
  const int wide = 220;
  lv_obj_t* half = make_box(boost, (side - wide) / 2, 20, wide, 111, kCard, 0);
  lv_obj_set_style_bg_opa(half, LV_OPA_TRANSP, 0);
  lv_obj_t* whole = make_box(half, 0, 0, wide, wide, kCard, 0);
  lv_obj_set_style_bg_opa(whole, LV_OPA_TRANSP, 0);
  make_arc(whole, wide, 12, kTrack, 180, 0, 180, false);
  boost_arc_ = make_arc(whole, wide, 12, kBlue, 180, 0, 0, false);
  boost_from_ = boost_to_ = -1;
  const int zero = static_cast<int>(180 * boost_part(0, boost_end()));
  make_arc(whole, wide, 18, kMuted, 180, zero - 1, zero, false);
  boost_ = put(boost, kLarge, kText, "--", kMiddle, side / 2, 80);
  put(boost, kTiny, kMuted, unit_name(kBoost, look_.units), kMiddle, side / 2, 113);
  char last[16];
  snprintf(last, sizeof(last), look_.units.metric ? "%.1f" : "%.0f",
           static_cast<double>(to_display(kBoost, boost_end(), look_.units)));
  put(boost, kTiny, kMuted, look_.units.metric ? "-1" : "-15", kMiddle, (side - wide) / 2 + 6, 138);
  put(boost, kTiny, kMuted, last, kMiddle, (side + wide) / 2 - 6, 138);
  notes_[kDaily] = put(tyres, kTiny, kYellow, "", kRight, end, 22);
}

void Screen::update_daily(const Readings& r, uint64_t now_ms) {
  const Units units = look_.units, other = {!units.mph, units.metric};
  const Reading& speed = r.at[kSpeed];
  show_value(speed_, kSpeed, speed, false, units);
  if (look_.second_speed) show_value(speed_other_, kSpeed, speed, true, other);
  int angle = 0;
  if (speed.ok) {
    const float part = to_display(kSpeed, speed.value, units) / (units.mph ? 160.0f : 260.0f);
    angle = static_cast<int>(lroundf(270 * (part > 1 ? 1 : part)));
  }
  if (angle != speed_angle_) {
    lv_arc_set_angles(speed_arc_, 0, angle);
    // Rounded ends draw a dot at 0: nothing at all instead.
    lv_obj_set_style_arc_opa(speed_arc_, angle ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_INDICATOR);
    speed_angle_ = angle;
  }
  show_value(outside_, kOutside, r.at[kOutside], true, units);

  const Reading& fuel = r.at[kFuel];
  show_value(fuel_, kFuel, fuel);
  show_value(range_, kRange, r.at[kRange]);
  const Level level = fuel.ok ? level_of(kFuel, fuel.value) : kNormal;
  set_color(fuel_.number, level_color(level, kText));
  const float full = fuel.ok ? fuel.value / look_.tank : 0;
  const int width = static_cast<int>(336 * (full > 1 ? 1 : full));
  if (width != fuel_width_) lv_obj_set_width(fuel_bar_, width);
  if (level != fuel_level_) lv_obj_set_style_bg_color(fuel_bar_, lv_color_hex(level_color(level, kBlue)), 0);
  fuel_width_ = width;
  fuel_level_ = level;

  daily_gear_.update(r.at[kGear], now_ms);
  const Reading& rpm = r.at[kRpm];
  show_value(daily_rpm_, kRpm, rpm, false, units);
  const bool shift = rpm.ok && rpm.value >= static_cast<float>(look_.shift);
  const bool near = rpm.ok && rpm.value >= static_cast<float>(look_.shift - 1000);
  set_color(daily_rpm_, rpm_color(rpm, look_, now_ms));
  const float turned = rpm.ok ? rpm.value / RpmBar::kTop : 0;
  const int reach = static_cast<int>(336 * (turned > 1 ? 1 : turned));
  const uint32_t color = shift ? kRed : near ? kYellow : kBlue;
  if (reach != daily_rpm_width_) lv_obj_set_width(daily_rpm_bar_, reach);
  if (color != daily_rpm_color_) lv_obj_set_style_bg_color(daily_rpm_bar_, lv_color_hex(color), 0);
  daily_rpm_width_ = reach;
  daily_rpm_color_ = color;

  update_car(daily_car_, r, 0, 0, now_ms);
  for (int i = 0; i < 4; ++i) {
    show_value(daily_tyres_[i].bar, static_cast<Channel>(kTyre + i), r.at[kTyre + i], false, units);
    set_color(daily_tyres_[i].bar, tyre_color(r, i, kText));
    show_value(daily_tyres_[i].degrees, static_cast<Channel>(kTyreTemp + i), r.at[kTyreTemp + i], true, units);
  }

  const Reading& boost = r.at[kBoost];
  show_value(boost_, kBoost, boost, false, units);
  set_color(boost_, too_much(boost) ? kRed : kText);
  const int zero = static_cast<int>(180 * boost_part(0, boost_end()));
  const int now = boost.ok ? static_cast<int>(180 * boost_part(boost.value, boost_end())) : zero;
  const int from = now < zero ? now : zero, to = now < zero ? zero : now;
  if (from != boost_from_ || to != boost_to_) {
    lv_arc_set_angles(boost_arc_, from, to);
    lv_obj_set_style_arc_opa(boost_arc_, from < to ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_INDICATOR);
    boost_from_ = from;
    boost_to_ = to;
  }
}

// --- Sport ---

/* The rpm bar's scale, 0 to 8, the capitals' top at `y`, and the shift point's mark. */
void Screen::build_rpm_scale(lv_obj_t* page, const RpmBar& bar, const lv_font_t* font, int x, int y) {
  bool marked = false;
  for (int i = 0; i <= 8; ++i) {
    char text[12];
    snprintf(text, sizeof(text), "%d", i);
    const int rpm = i * 1000;
    const uint32_t color = rpm >= look_.redline ? kRed : rpm >= look_.shift - 1000 ? kYellow : kMuted;
    // A mark on a number would hide it: a line under it instead.
    if (abs(look_.shift - rpm) <= 120) {
      marked = true;
      make_box(page, x + bar.place(rpm) - 11, y + font->cap_height + 3, 22, 3, kFlashMark, 1);
    }
    put(page, font, color, text, i == 0 ? kLeft : i == 8 ? kRight : kMiddle, x + bar.place(rpm), y);
  }
  if (!marked) make_box(page, x + bar.place(look_.shift) - 2, y - 3, 4, font->cap_height + 6, kFlashMark, 2);
}

bool Screen::build_sport(lv_obj_t* page) {
  const int x = 16, w = 1248;
  sport_lights_.build(page, x, 14, w, 16, false);
  if (!sport_bar_.build(page, x, 44, w, 112, false, look_.shift, look_.redline)) return false;
  build_rpm_scale(page, sport_bar_, kMedium, x, 170);

  const int y = 204, h = 122, number = 52;
  lv_obj_t* rpm = make_card(page, 16, y, 280, h);
  caption(rpm, "RPM", kLeft, 20, 20);
  sport_rpm_ = put(rpm, kFigures, kText, "--", kMiddle, 140, number);
  modes_[kSport].build(rpm, kMiddle, 122, 14);
  sport_call_ = caption(rpm, "", kRight, 260, 20);
  set_color(sport_call_, kRed);
  lv_obj_t* speed = make_card(page, 312, y, 224, h);
  caption(speed, look_.units.mph ? "MPH" : "KM/H", kLeft, 20, 20);
  sport_speed_ = put(speed, kFigures, kText, "--", kMiddle, 112, number);
  notes_[kSport] = put(speed, kTiny, kYellow, "", kRight, 204, 20);
  lv_obj_t* gear = make_card(page, 552, y, 176, h);
  sport_gear_.build(put(gear, kGiant, kText, "-", kMiddle, 88, (h - kGiant->cap_height) / 2));
  for (int i = 0; i < 2; ++i) {
    lv_obj_t* card = make_card(page, i ? 1012 : 744, y, 252, h);
    caption(card, i ? "POWER" : "TORQUE", kLeft, 20, 20);
    put(card, kTiny, kMuted, unit_name(i ? kPower : kTorque, look_.units), kRight, 232, 20);
    (i ? sport_power_ : sport_torque_) = put(card, kFigures, kText, "--", kMiddle, 126, number);
  }

  // From the left: the air going in, the car's fluids, the boost.
  const Channel channels[3] = {kCoolant, kOil, kGearbox};
  for (int i = 0; i < 5; ++i) {
    lv_obj_t* card = make_card(page, 16 + i * 253, 342, 236, 122);
    if (i == 0) {
      build_air(sport_air_, card, 20, 18, 196, 12, kLarge, true);
      continue;
    }
    if (i < 4) {
      build_temperature(sport_temps_[i - 1], card, channels[i - 1], 20, 18, 196, 12, kLarge, true);
      continue;
    }
    caption(card, "BOOST", kLeft, 20, 18);
    sport_peak_ = put(card, kTiny, kYellow, "", kRight, 216, 18);
    sport_boost_ = put_value(card, kLarge, unit_name(kBoost, look_.units), kLeft, 20, 40);
    sport_boost_bar_.build(card, 20, 40 + kLarge->cap_height + 12, 196, 12, boost_end(), look_.boost_alert);
    build_boost_scale(card, 20, 40 + kLarge->cap_height + 37, 196);
  }
  return true;
}

/* Under a boost bar: its ends and the outside air's pressure, 0. */
void Screen::build_boost_scale(lv_obj_t* parent, int x, int y, int w) {
  char end[16];
  snprintf(end, sizeof(end), look_.units.metric ? "%.1f" : "%.0f",
           static_cast<double>(to_display(kBoost, boost_end(), look_.units)));
  put(parent, kTiny, kMuted, look_.units.metric ? "-1" : "-15", kLeft, x, y);
  put(parent, kTiny, kMuted, "0", kMiddle, x + static_cast<int>(static_cast<float>(w) * boost_part(0, boost_end())), y);
  put(parent, kTiny, kMuted, end, kRight, x + w, y);
}

void Screen::update_sport(const Readings& r, uint64_t now_ms) {
  const Reading& rpm = r.at[kRpm];
  sport_lights_.update(rpm, look_.shift, look_.strobe, now_ms);
  sport_bar_.update(rpm);
  show_value(sport_rpm_, kRpm, rpm, false, look_.units);
  const bool shift = rpm.ok && rpm.value >= static_cast<float>(look_.shift);
  const bool red = rpm.ok && rpm.value >= static_cast<float>(look_.redline);
  set_color(sport_rpm_, rpm_color(rpm, look_, now_ms));
  set_text(sport_call_, red ? "REDLINE" : shift ? "SHIFT" : "");
  sport_gear_.update(r.at[kGear], now_ms);
  update_boost(sport_boost_bar_, sport_boost_, sport_peak_, r.at[kBoost]);
  show_value(sport_speed_, kSpeed, r.at[kSpeed], false, look_.units);
  show_value(sport_torque_, kTorque, r.at[kTorque], false, look_.units);
  show_value(sport_power_, kPower, r.at[kPower], false, look_.units);
  update_air(sport_air_, r);
  for (int i = 0; i < 3; ++i) update_temperature(sport_temps_[i], r);
}

// --- Sport+ ---

bool Screen::build_plus(lv_obj_t* page) {
  plus_lights_.build(page, 16, 8, 1248, 12, false);
  if (!plus_bar_.build(page, 16, 28, 1230, 78, true, look_.shift, look_.redline)) return false;
  build_rpm_scale(page, plus_bar_, kSmall, 16, 114);
  plus_rpm_ = put(page, kLarge, kText, "--", kLeft, 18, 32);
  notes_[kSportPlus] = put(page, kTiny, kYellow, "", kLeft, 130, 43);
  modes_[kSportPlus].build(page, kLeft, 230, 34);

  const int y = 138, h = 326;
  lv_obj_t* left = make_card(page, 16, y, 300, h);
  plus_gear_.build_tile(left, 16, 14, 92, 108);
  plus_speed_ = put(left, kFigures, kText, "--", kRight, 280, 22);
  put(left, kMedium, kMuted, unit_name(kSpeed, look_.units), kRight, 280,
      22 + kGiant->cap_height - kMedium->cap_height);
  caption(left, "BOOST", kLeft, 20, 142);
  plus_peak_ = put(left, kTiny, kYellow, "", kLeft, 20, 162);
  plus_boost_ = put_value(left, kHuge, unit_name(kBoost, look_.units), kRight, 280, 142);
  plus_boost_bar_.build(left, 20, 192, 260, 12, boost_end(), look_.boost_alert);
  build_boost_scale(left, 20, 218, 260);
  make_box(left, 20, 246, 260, 1, kEdge, 0);
  const char* const names[3] = {"LATERAL", "ACCEL", "PEAK"};
  Value* const values[3] = {&plus_side_, &plus_along_, &plus_max_};
  for (int i = 0; i < 3; ++i) {
    caption(left, names[i], kLeft, 20 + i * 97, 262);
    *values[i] = put_value(left, kSmall, "g", kLeft, 20 + i * 97, 286);
  }
  set_color(plus_max_.number, kYellow);

  lv_obj_t* middle = make_card(page, 332, y, 616, h);
  for (int i = 0; i < 2; ++i) {
    const int x = i ? 326 : 20;
    make_box(middle, x, 24, 16, 6, i ? kPowerColor : kBlue, 3);
    caption(middle, i ? "POWER" : "TORQUE", kLeft, x + 24, 22);
    (i ? plus_power_ : plus_torque_) =
        put_value(middle, kHuge, unit_name(i ? kPower : kTorque, look_.units), kLeft, x, 48);
    (i ? plus_best_power_ : plus_best_torque_) = put(middle, kTiny, kYellow, "", kRight, x + 270, 22);
  }
  if (!graph_.build(middle, kTiny, 66, 106, 528, 184)) return false;
  plus_empty_ = put(middle, kSmall, kMuted, "", kMiddle, 330, 190);

  lv_obj_t* right = make_card(page, 964, y, 300, h);
  const Channel channels[3] = {kCoolant, kOil, kGearbox};
  build_air(plus_air_, right, 20, 22 + 3 * 52, 260, 10, kMedium, false);
  for (int i = 0; i < 3; ++i)
    build_temperature(plus_temps_[i], right, channels[i], 20, 22 + i * 52, 260, 10, kMedium, false);
  make_box(right, 20, 230, 260, 1, kEdge, 0);
  caption(right, look_.units.metric ? "TIRES  BAR" : "TIRES  PSI", kLeft, 20, 244);
  for (int i = 0; i < 4; ++i) {
    const int x = i & 1 ? 156 : 20, row = i < 2 ? 266 : 295;
    put(right, kTiny, kMuted, kWheelNames[i], kLeft, x, row + kMedium->cap_height - kTiny->cap_height);
    plus_tyres_[i] = put(right, kMedium, kText, "--", kLeft, x + 34, row);
  }
  return true;
}

void Screen::update_plus(const Readings& r, uint64_t now_ms) {
  const Units units = look_.units;
  const Reading &rpm = r.at[kRpm], &torque = r.at[kTorque];
  plus_lights_.update(rpm, look_.shift, look_.strobe, now_ms);
  plus_bar_.update(rpm);
  show_value(plus_rpm_, kRpm, rpm, false, units);
  set_color(plus_rpm_, rpm_color(rpm, look_, now_ms));
  char text[24];
  plus_gear_.update(r.at[kGear], now_ms);
  show_value(plus_speed_, kSpeed, r.at[kSpeed], false, units);
  update_boost(plus_boost_bar_, plus_boost_, plus_peak_, r.at[kBoost]);

  const Reading &side = r.at[kLateral], &along = r.at[kLongitudinal];
  snprintf(text, sizeof(text), side.ok ? "%.2f" : "--", static_cast<double>(fabsf(side.value) / 9.81f));
  show_number(plus_side_, text);
  snprintf(text, sizeof(text), along.ok ? "%+.2f" : "--", static_cast<double>(along.value / 9.81f));
  show_number(plus_along_, text);
  snprintf(text, sizeof(text), peak_g_ > 0 ? "%.2f" : "--", static_cast<double>(peak_g_));
  show_number(plus_max_, text);

  show_value(plus_torque_, kTorque, torque);
  show_value(plus_power_, kPower, r.at[kPower]);
  show_best(plus_best_torque_, kTorque, curve_.best_nm(), curve_.best_nm_rpm());
  show_best(plus_best_power_, kPower, curve_.best_kw(), curve_.best_kw_rpm());
  graph_.update(curve_, rpm, torque, units, power_top(look_.engine, look_.tune, look_.peak_hp, units));
  set_text(plus_empty_, curve_.best_nm() > 0 ? "" : torque.ok ? "DRAWN AS YOU DRIVE" : "NO TORQUE READING");

  update_air(plus_air_, r);
  for (int i = 0; i < 3; ++i) update_temperature(plus_temps_[i], r);
  for (int i = 0; i < 4; ++i) {
    show_value(plus_tyres_[i], static_cast<Channel>(kTyre + i), r.at[kTyre + i], false, units);
    set_color(plus_tyres_[i], tyre_color(r, i, kText));
  }
}

// --- Track ---

const int kSplit = 368;  // the torque split's bar

bool Screen::build_track(lv_obj_t* page) {
  make_box(page, 0, 0, kWidth, kHeight, 0x000000, 0);
  track_lights_.build(page, 12, 6, 1256, 12, true);
  if (!track_bar_.build(page, 12, 24, 1230, 92, true, look_.shift, look_.redline)) return false;
  build_rpm_scale(page, track_bar_, kSmall, 12, 124);
  // In the room over the low end of the rising bar.
  track_rpm_ = put(page, kLarge, kText, "--", kLeft, 14, 32);
  notes_[kTrackDay] = put(page, kTiny, kYellow, "", kLeft, 126, 43);
  modes_[kTrackDay].build(page, kLeft, 226, 34);

  const int y = 148, h = 324;
  // On the left what the car does: gear and speed, torque and power, boost.
  lv_obj_t* left = make_panel(page, 12, y, 400, h);
  track_gear_.build_tile(left, 16, 16, 96, 108);
  track_speed_ = put(left, kGiant, kText, "--", kLeft, 134, 25);
  put(left, kMedium, kMuted, unit_name(kSpeed, look_.units), kLeft, 140, 127);
  if (has_split()) {
    caption(left, "XDRIVE (EST)", kLeft, 16, 160);
    track_split_note_ = put(left, kTiny, kMuted, "", kRight, 384, 160);
    track_front_ = put_value(left, kHuge, "% front", kLeft, 16, 180);
    track_rear_ = put_value(left, kHuge, "% rear", kRight, 384, 180);
    split_rear_ = make_box(left, 16, 224, kSplit, 10, kTrack, 3);
    split_front_ = make_box(left, 16, 224, 1, 10, kBlue, 3);
    lv_obj_set_hidden(split_front_, true);
    split_shown_ = -1;
  }
  for (int i = 0; i < 2 && !has_split(); ++i) {
    const int x = i ? 212 : 16;
    caption(left, i ? "POWER" : "TORQUE", kLeft, x, 160);
    (i ? track_power_ : track_torque_) =
        put_value(left, kHuge, unit_name(i ? kPower : kTorque, look_.units), kLeft, x, 180);
    (i ? track_best_power_ : track_best_torque_) = put(left, kTiny, kYellow, "", kLeft, x, 219);
  }
  caption(left, "BOOST", kLeft, 16, 257);
  track_peak_ = put(left, kTiny, kYellow, "", kLeft, 88, 257);
  track_boost_ = put_value(left, kLarge, unit_name(kBoost, look_.units), kRight, 384, 246);
  track_boost_bar_.build(left, 16, 280, 368, 12, boost_end(), look_.boost_alert);
  build_boost_scale(left, 16, 303, 368);

  // Round the car, each wheel's own: the text towards its wheel.
  const int wide = 448, car = 132, beside = (wide - car) / 2 - 14;
  lv_obj_t* middle = make_panel(page, 424, y, wide, h);
  track_car_.build(middle, (wide - car) / 2, 18, true, look_.car);
  for (int i = 0; i < 4; ++i) {
    const bool on_right = i & 1;
    const int top = i < 2 ? 26 : 187, x = on_right ? wide - beside : beside;
    const Side side = on_right ? kLeft : kRight;
    Tyre& t = track_tyres_[i];
    t.speed = put_value(middle, kHuge, unit_name(kSpeed, look_.units), side, x, top);
    t.pressure = put_value(middle, kMedium, unit_name(kTyre, look_.units), side, x, top + 45);
    t.temperature = put_value(middle, kSmall, unit_name(kTyreTemp, look_.units), side, x, top + 73);
    t.slip = put_value(middle, kSmall, "% slip", side, x, top + 98);
  }

  // On the right how it bears it: temperatures as numbers in their zones'
  // colours, then the forces.
  lv_obj_t* right = make_panel(page, 884, y, 384, h);
  static const char* const kHeat[4] = {"COOLANT", "OIL", "TRANSMISSION", "CHARGE AIR"};
  for (int i = 0; i < 4; ++i) {
    const int x = i & 1 ? 204 : 16, top = i < 2 ? 20 : 84;
    const Text name = caption(right, kHeat[i], kLeft, x, top);
    if (i == 3) track_air_name_ = name;
    track_heat_[i] = put_value(right, kHuge, unit_name(kTrackHeat[i], look_.units), kLeft, x, top + 19);
  }
  // Sideways and lengthways g: rings at 0.6 and 1.2.
  const int size = kRing;
  lv_obj_t* ring = make_box(right, 16, 158, size, size, 0x0d1014, LV_RADIUS_CIRCLE);
  make_arc(ring, size, 2, kDim, 0, 0, 360, false);
  make_arc(ring, size / 2, 2, kTrack, 0, 0, 360, false);
  make_box(ring, size / 2, 0, 1, size, kTrack, 0);
  make_box(ring, 0, size / 2, size, 1, kTrack, 0);
  g_dot_ = make_box(ring, size / 2 - 8, size / 2 - 8, 16, 16, kRed, LV_RADIUS_CIRCLE);
  g_x_ = g_y_ = 0;
  g_shown_ = true;
  static const char* const kForces[4] = {"LATERAL", "ACCEL", "PEAK", "SLIP (EST)"};
  Value* const values[4] = {&track_side_, &track_along_, &track_max_, &track_balance_};
  for (int i = 0; i < 4; ++i) {
    caption(right, kForces[i], kLeft, 192, 172 + i * 34);
    *values[i] = put_value(right, kMedium, i < 3 ? "g" : "\xC2\xB0", kRight, 368, 166 + i * 34);
  }
  set_color(track_max_.number, kYellow);
  track_balance_word_ = caption(right, "", kRight, 368, 299);
  return true;
}

void Screen::update_split(const Readings& r) {
  char text[32];
  const Reading &front = r.at[kFrontTorque], &on = r.at[kXdriveOn];
  if (on.ok && on.value < 0.5f)
    snprintf(text, sizeof(text), "XDRIVE OFF");
  else if (front.ok)
    snprintf(text, sizeof(text), "FRONT WHEELS %.0f %s", static_cast<double>(to_display(kFrontTorque, front.value, look_.units)),
             unit_name(kFrontTorque, look_.units));
  else
    text[0] = '\0';
  set_text(track_split_note_, text);

  float share = 0;
  const bool known = front_share(r, &share), was = split_shown_ >= 0;
  if (known) split_shown_ = was ? split_shown_ + (share - split_shown_) * 0.2f : share;
  else split_shown_ = -1;
  if (!known && !was) return;
  const int percent = static_cast<int>(lroundf(split_shown_));
  snprintf(text, sizeof(text), known ? "%d" : "--", percent);
  show_number(track_front_, text);
  snprintf(text, sizeof(text), known ? "%d" : "--", 100 - percent);
  show_number(track_rear_, text);
  const int width = known ? kSplit * percent / 100 : 0;
  lv_obj_set_hidden(split_front_, width < 1);
  lv_obj_set_width(split_front_, width < 1 ? 1 : width);
  lv_obj_set_style_bg_color(split_rear_, lv_color_hex(known ? kMuted : kTrack), 0);
}

void Screen::update_track(const Readings& r, uint64_t now_ms) {
  const Units units = look_.units;
  const Reading& rpm = r.at[kRpm];
  track_lights_.update(rpm, look_.shift, look_.strobe, now_ms);
  track_bar_.update(rpm);
  show_value(track_rpm_, kRpm, rpm, false, units);
  set_color(track_rpm_, rpm_color(rpm, look_, now_ms));
  char text[24];
  track_gear_.update(r.at[kGear], now_ms);
  show_value(track_speed_, kSpeed, r.at[kSpeed], false, units);

  update_boost(track_boost_bar_, track_boost_, track_peak_, r.at[kBoost]);
  if (has_split()) {
    update_split(r);
  } else {
    show_value(track_torque_, kTorque, r.at[kTorque]);
    show_value(track_power_, kPower, r.at[kPower]);
    show_best(track_best_torque_, kTorque, curve_.best_nm(), curve_.best_nm_rpm());
    show_best(track_best_power_, kPower, curve_.best_kw(), curve_.best_kw_rpm());
  }
  for (int i = 0; i < 4; ++i) {
    const Channel channel = i == 3 ? air_channel(r) : kTrackHeat[i];
    const Reading& heat = r.at[channel];
    if (i == 3) set_text(track_air_name_, channel == kIntake ? "INTAKE AIR" : "CHARGE AIR");
    show_value(track_heat_[i], channel, heat);
    // Without a bar the colour tells all: blue cold, green ideal, yellow, red.
    set_color(track_heat_[i].number, heat.ok ? level_color(level_of(channel, heat.value), kGreen) : kText);
  }

  float slip[4];
  const bool slips = wheel_slip(r, slip);
  for (int i = 0; i < 4; ++i) {
    Tyre& t = track_tyres_[i];
    show_value(t.speed, static_cast<Channel>(kWheel + i), r.at[kWheel + i]);
    show_value(t.pressure, static_cast<Channel>(kTyre + i), r.at[kTyre + i]);
    set_color(t.pressure.number, tyre_color(r, i, kText));
    show_value(t.temperature, static_cast<Channel>(kTyreTemp + i), r.at[kTyreTemp + i]);
    if (slips) {
      const double percent = static_cast<double>(slip[i]);
      snprintf(text, sizeof(text), "%+.1f", fabs(percent) < 0.05 ? 0.0 : percent);
      set_color(t.slip.number, level_color(slip_level(slip[i]), kText));
    } else {
      snprintf(text, sizeof(text), "--");
      set_color(t.slip.number, kText);
    }
    show_number(t.slip, text);
  }

  const Reading &side = r.at[kLateral], &along = r.at[kLongitudinal];
  const float kG = 9.81f;
  const float across = side.ok ? side.value / kG : 0, ahead = along.ok ? along.value / kG : 0;
  snprintf(text, sizeof(text), side.ok ? "%.2f" : "--", static_cast<double>(fabsf(across)));
  show_number(track_side_, text);
  snprintf(text, sizeof(text), along.ok ? "%+.2f" : "--", static_cast<double>(ahead));
  show_number(track_along_, text);
  snprintf(text, sizeof(text), peak_g_ > 0 ? "%.2f" : "--", static_cast<double>(peak_g_));
  show_number(track_max_, text);
  // The dot goes where the driver is pushed: forward under braking.
  float dx = across / 1.2f, dy = ahead / 1.2f;
  const float far = sqrtf(dx * dx + dy * dy);
  if (far > 1) dx /= far, dy /= far;
  const int gx = static_cast<int>(lroundf(dx * kReach)), gy = static_cast<int>(lroundf(dy * kReach));
  if (gx != g_x_ || gy != g_y_) lv_obj_set_pos(g_dot_, kReach + gx, kReach + gy);
  if ((side.ok && along.ok) != g_shown_) {
    g_shown_ = !g_shown_;
    lv_obj_set_hidden(g_dot_, !g_shown_);
  }
  g_x_ = gx;
  g_y_ = gy;

  float degrees = 0, sliding = 0;
  if (balance_.update(r, look_.wheelbase, look_.steering, &degrees)) {
    balance_shown_ += (degrees - balance_shown_) * 0.2f;
    const float shown = fabsf(balance_shown_) < 0.05f ? 0 : balance_shown_;
    sliding = shown;
    snprintf(text, sizeof(text), "%+.1f", static_cast<double>(shown));
    show_number(track_balance_, text);
    set_text(track_balance_word_, shown > 1 ? "UNDER" : shown < -1 ? "OVER" : "NEUTRAL");
    set_color(track_balance_.number, fabsf(shown) > 3 ? kRed : fabsf(shown) > 1 ? kYellow : kText);
  } else {
    show_number(track_balance_, "--");
    set_text(track_balance_word_, "");
    set_color(track_balance_.number, kText);
  }
  // Steering counts left as positive; the drawn wheels turn to the right.
  update_car(track_car_, r, r.at[kSteering].ok ? -r.at[kSteering].value / look_.steering : 0, sliding, now_ms);
}

bool Screen::build() {
  lv_obj_t* screen = surface_.screen();
  lv_obj_clean(screen);
  lv_obj_set_style_bg_color(screen, lv_color_hex(kPage), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  for (int i = 0; i < kPages; ++i) {
    pages_[i] = make_box(screen, 0, 0, kWidth, kHeight, kPage, 0);
    lv_obj_center(pages_[i]);
    if (i != page_) lv_obj_set_hidden(pages_[i], true);
  }
  build_daily(pages_[kDaily]);
  if (!build_daily2(pages_[kDailyTwo]) || !build_sport(pages_[kSport]) || !build_plus(pages_[kSportPlus]) || !build_track(pages_[kTrackDay]) ||
      !build_gt(pages_[kGt]))
    return false;
  menu_.build(screen, kWidth, kHeight);  // last: over them all
  return true;
}

nbt::ui::Frame* Screen::frame_for(nbt::ui::Window& window) {
  // Also as it is: a health check, and a display without a graphics chip.
  if ((window.width() == kWidth && window.height() == kHeight) || !window.has_window() || window.video().cpu_only())
    return &window.frame();
  // Wider or higher than the design by what the panel's proportions ask: the
  // pages stay in the middle, nothing is stretched.
  const size_t panel_w = static_cast<size_t>(window.width()), panel_h = static_cast<size_t>(window.height());
  size_t w = kWidth, h = (kWidth * panel_h + panel_w / 2) / panel_w;
  if (h < static_cast<size_t>(kHeight)) h = kHeight, w = (kHeight * panel_w + panel_h / 2) / panel_h;
  if (scaled_.pixels && scaled_.width == w && scaled_.height == h) return &scaled_;
  release();
  scaled_.pixels = static_cast<unsigned char*>(calloc(w * h, 4));
  if (!scaled_.pixels) return NULL;
  scaled_.width = w, scaled_.height = h, scaled_.stride = w * 4;
  if (!scaler_.init(w, h)) return NULL;
  nbt::app::log_info("drawn %dx%d for a %dx%d screen", static_cast<int>(w), static_cast<int>(h), window.width(),
                     window.height());
  return &scaled_;
}

void Screen::to_page(const nbt::ui::Window& window, int* x, int* y) const {
  int w = window.width(), h = window.height();
  if (scaled_.pixels && w > 0 && h > 0) {
    *x = *x * scaled_.width / w, *y = *y * scaled_.height / h;
    w = scaled_.width, h = scaled_.height;
  }
  *x -= (w - kWidth) / 2;  // the page is in the middle
  *y -= (h - kHeight) / 2;
}

void Screen::present(nbt::ui::Window& window) {
  if (!scaled_.pixels) {
    window.show(surface_);
    return;
  }
  nbt::ui::Area drawn = nbt::ui::Area();
  surface_.refresh(&drawn);
  if (drawn.empty()) return;
  const nbt::ui::Area* areas = NULL;
  const size_t count = surface_.areas(&areas);
  for (size_t i = 0; i < count; ++i) scaler_.upload(scaled_, areas[i]);
  // upload() leaves our texture bound: smooth, where the SDK's is for whole pixels.
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  scaler_.draw(window.width(), window.height());
  window.video().swap();
}

void Screen::release() {
  surface_.release();
  two_.speed_dial.release();
  two_.rpm_dial.release();
  gt_.face.release();
  scaler_.shutdown();
  free(scaled_.pixels);
  memset(&scaled_, 0, sizeof(scaled_));
  built_ = false;
}

bool Screen::show(nbt::ui::Window& window, Page page, const Readings& readings, const Look& look,
                  const char* note, const MenuState& menu, const Options& options, const CenterState& center, uint64_t now_ms) {
  nbt::ui::Frame* const frame = frame_for(window);
  if (!frame) return false;
  bool rebound = false;
  if (!surface_.bind(*frame, false, &rebound)) return false;
  const bool other = look.units.mph != look_.units.mph || look.units.metric != look_.units.metric ||
                     look.second_speed != look_.second_speed || look.shift != look_.shift ||
                     look.redline != look_.redline || look.tune != look_.tune ||
                     look.engine.boost_step != look_.engine.boost_step ||
                     look.drive_modes != look_.drive_modes || fabsf(look.boost_alert - look_.boost_alert) > 0.1f || !(look.car == look_.car);
  look_ = look;
  if (rebound || other || !built_) {
    page_ = page;
    if (!build()) return false;
    built_ = true;
  } else if (page != page_) {
    lv_obj_set_hidden(pages_[page_], true);
    lv_obj_set_hidden(pages_[page], false);
    page_ = page;
  }

  // The peaks and the curve run on every screen.
  if (readings.at[kRpm].ok && readings.at[kTorque].ok)
    curve_.add(readings.at[kRpm].value, readings.at[kTorque].value, now_ms);
  const Reading &boost = readings.at[kBoost], &side = readings.at[kLateral], &along = readings.at[kLongitudinal];
  if (boost.ok && boost.value > peak_boost_) peak_boost_ = boost.value;
  if (side.ok && along.ok) {
    const float g = sqrtf(side.value * side.value + along.value * along.value) / 9.81f;
    if (g > peak_g_) peak_g_ = g;
  }

  if (menu.is_open()) {
    menu_.update(menu, options);
    present(window);
    return true;
  }
  menu_.hide();
  if (page == kDaily) update_daily(readings, now_ms);
  if (page == kDailyTwo) update_daily2(readings, center, now_ms);
  if (page == kSport) update_sport(readings, now_ms);
  if (page == kSportPlus) update_plus(readings, now_ms);
  if (page == kTrackDay) update_track(readings, now_ms);
  if (page == kGt) update_gt(readings, options, now_ms);
  set_text(notes_[page], note);
  static const Reading kNoMode = {false, 0};
  modes_[page].update(look.drive_modes ? readings.at[kDriveMode] : kNoMode);
  const GearText* const gears[kPages] = {&daily_gear_, &two_.gear, &sport_gear_, &plus_gear_, &track_gear_, &gt_.gear};
  moving_ = gears[page]->moving(now_ms) ||
            (page == kDailyTwo && (two_.speed_dial.moving() || two_.rpm_dial.moving())) ||
            (page == kGt && (gt_.speed_ring.moving() || gt_.rpm_ring.moving()));
  present(window);
  return true;
}

}  // namespace supra
