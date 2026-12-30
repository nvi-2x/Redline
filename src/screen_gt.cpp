// SPDX-License-Identifier: MPL-2.0
/* The GT screen: two dials whose rims fill, over them speed and gear under a
 * curved row of shift bars, in the middle a view the driver changes
 * (center.hpp, GtView). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "car_shape.h"
#include "screen.hpp"

namespace supra {

namespace {
const uint32_t kWhite = 0xf5f5f5, kGrey = 0xa0a2a5, kRevs = 0xff686a, kBars = 0xe43042, kAlarm = 0xff2020, kShiftFlash = 0xb63cff,
               kAmber = 0xffb020, kLow = 0x35d07f, kHigh = 0x4c8dff;
const lv_font_t* const kGtSmall = &gt_numbers_16;
const lv_font_t* const kGtMedium = &gt_numbers_20;
const lv_font_t* const kGtLarge = &gt_numbers_44;
const lv_font_t* const kGtGear = &gt_numbers_62;
const int kMidX = CenterState::kLeftEdge, kMidY = 160, kMidW = CenterState::kRightEdge - CenterState::kLeftEdge, kMidH = 292;
const int kForceRing = 184, kForceReach = kForceRing / 2 - 9;
const char* const kGtNames[kGtViews] = {"TIRES", "WHEELS", "TEMPERATURES", "G-FORCE", "NAVIGATION"};
const Channel kFoot[3] = {kOil, kCoolant, kGearbox};
const float kNoticeable = 2;  // degrees of the estimated slip angle, as on the track screen

/* Half of the time, three times a second: no faster, for the eyes' sake. */
bool lit_now(uint64_t now_ms) { return now_ms / 167 % 2 == 0; }
}  // namespace

void Screen::build_gt_car(GtCar& car, lv_obj_t* view) {
  const int middle = kMidW / 2;
  if (look_.car.body == kBodyM550i) {
    // The car's own picture, a tyre in its temperature's colour on each wheel.
    const car_shape& shape = car_shapes[look_.car.body];
    const int wide = static_cast<int>(shape.small->header.w), left = middle - wide / 2, top = 34;
    const float scale = static_cast<float>(wide) / 200;
    lv_obj_t* image = lv_image_create(view);
    lv_image_set_src(image, shape.small);
    lv_obj_set_pos(image, left, top);
    for (int i = 0; i < 4; ++i) {
      const int w = i < 2 ? 12 : 14, h = 32;
      const float x = (100 + (i & 1 ? shape.side : -shape.side)) * scale, y = (i < 2 ? shape.front : shape.rear) * scale;
      car.tyres[i] = make_box(view, left + static_cast<int>(lroundf(x)) - w / 2, top + static_cast<int>(lroundf(y)) - h / 2,
                              w, h, kGrey, 4);
      for (int k = 1; k < 5; ++k) make_box(car.tyres[i], 0, k * 6 + 1, w, 1, 0x101113, 0);
      car.colors[i] = kGrey;
    }
    return;
  }
  lv_obj_t* body = make_box(view, middle - 27, 54, 54, 164, 0xffffff, 15);
  lv_obj_set_style_bg_opa(body, 26, 0);
  lv_obj_set_style_border_width(body, 2, 0);
  lv_obj_set_style_border_color(body, lv_color_hex(0x9a9c9f), 0);
  make_box(view, middle - 19, 102, 38, 20, 0x101113, 5);
  make_box(view, middle - 17, 182, 34, 14, 0x101113, 5);
  for (int i = 0; i < 4; ++i) {
    car.tyres[i] = make_box(view, middle + (i & 1 ? 41 : -63), i < 2 ? 56 : 154, 22, 62, kGrey, 5);
    for (int k = 1; k < 6; ++k) make_box(car.tyres[i], 0, k * 10 + 1, 22, 1, 0x101113, 0);
    car.colors[i] = kGrey;
  }
}

/* Each tyre in the colour of its temperature. One that spins or locks flashes
 * white; by the estimated slip angle only a pair can be told. */
void Screen::update_gt_car(GtCar& car, const Readings& r, const Grip& grip, float angle, uint64_t now_ms) {
  for (int i = 0; i < 4; ++i) {
    const Reading& heat = r.at[kTyreTemp + i];
    const bool pair = fabsf(angle) >= kNoticeable && (angle > 0) == (i < 2);
    uint32_t color = heat.ok ? tyre_heat_color(heat.value) : 0x6b6e72;
    if ((grip.spins[i] || grip.locks[i] || pair) && (!look_.strobe || lit_now(now_ms))) color = 0xffffff;
    if (color == car.colors[i]) continue;
    car.colors[i] = color;
    lv_obj_set_style_bg_color(car.tyres[i], lv_color_hex(color), 0);
  }
}

bool Screen::build_gt(lv_obj_t* page) {
  Gt3& t = gt_;
  const bool mph = look_.units.mph;
  const int left = Gt::kSpeedX, right = Gt::kRevsX, y = Gt::kDialY;
  GtFace::Marks marks;
  memset(&marks, 0, sizeof(marks));
  const int each = mph ? 20 : 40;
  marks.speed_steps = mph ? 9 : 7, marks.speed_small = 4;
  marks.red = static_cast<float>(look_.redline) / RpmBar::kTop;
  if (!t.face.build(page, marks)) return false;
  t.top = static_cast<float>(marks.speed_steps * each);

  // Over the middle: the shift bars, speed and gear.
  t.bars.build(page);
  const float dot = 640;  // over the middle: lit with the flash
  t.shift_dot = make_box(page, static_cast<int>(dot) - 5, static_cast<int>(Gt::panel_top(dot)) - 14, 10, 10, 0x55575b, LV_RADIUS_CIRCLE);
  t.dot_lit = false;
  t.speed = put(page, kGtLarge, kWhite, "--", kRight, 618, 80);
  put(page, kTiny, kGrey, unit_name(kSpeed, look_.units), kRight, 616, 126);
  t.gear_box = make_box(page, 650, 58, 92, 90, 0, 0);
  lv_obj_set_style_bg_opa(t.gear_box, LV_OPA_TRANSP, 0);
  t.gear.build(put(t.gear_box, kGtGear, kWhite, "--", kMiddle, 46, 22));
  t.lever_box = make_box(page, 752, 80, 46, 36, 0x26272a, 5);
  t.lever = put(t.lever_box, kGtMedium, kWhite, "D", kMiddle, 23, 11);
  t.lever_name = put(page, kTiny, kGrey, "", kMiddle, 775, 126);
  lv_obj_set_hidden(t.lever_box, true);
  t.signals[0].build(page, GtLamp::kLeft, 360, 112);
  t.signals[1].build(page, GtLamp::kRight, 920, 112);

  // The dials.
  t.speed_ring.build(page, left, y, Gt::kDial, Gt::kRing, Gt::kStart, Gt::kSweep, kWhite);
  t.rpm_ring.build(page, right, y, Gt::kDial, Gt::kRing, Gt::kStart, Gt::kSweep, kRevs);
  for (int i = 0; i <= marks.speed_steps; ++i) {
    char text[16];
    snprintf(text, sizeof(text), "%d", i * each);
    const float angle = (Gt::kStart + Gt::kSweep * static_cast<float>(i * each) / t.top) / 57.29578f;
    put(page, kGtSmall, kWhite, text, kMiddle, left + static_cast<int>(lroundf(cosf(angle) * 122)),
        y + static_cast<int>(lroundf(sinf(angle) * 132)) - kGtSmall->cap_height / 2);
  }
  for (int i = 0; i <= 8; ++i) {
    char text[16];
    snprintf(text, sizeof(text), "%d", i);
    const float angle = (Gt::kStart + Gt::kSweep * static_cast<float>(i) / 8) / 57.29578f;
    put(page, kGtMedium, kWhite, text, kMiddle, right + static_cast<int>(lroundf(cosf(angle) * 130)),
        y + static_cast<int>(lroundf(sinf(angle) * 130)) - kGtMedium->cap_height / 2);
  }
  put(page, kTiny, kGrey, unit_name(kSpeed, look_.units), kMiddle, left, y - 80);
  put(page, kTiny, kGrey, "x1000 rpm", kMiddle, right, y - 88);
  t.fuel_ring.build(page, left, Gt::kFuelY, Gt::kFuelR, Gt::kSmallRing, 180, 180, kWhite);
  put(page, kTiny, kWhite, "E", kMiddle, left - 62, Gt::kFuelY - 8);
  put(page, kTiny, kWhite, "F", kMiddle, left + 62, Gt::kFuelY - 8);
  caption(page, "FUEL", kMiddle, left, Gt::kFuelY - 14);
  t.range = put_value(page, kGtMedium, unit_name(kRange, look_.units), kLeft, left - 40, y + 69);
  set_color(t.range.number, kWhite);
  t.boost_ring.build(page, right, Gt::kBoostY, Gt::kBoostR, Gt::kSmallRing, Gt::kStart, Gt::kSweep, kWhite);
  t.boost = put(page, kGtMedium, kWhite, "--", kMiddle, right, Gt::kBoostY - 10);
  put(page, kTiny, kGrey, unit_name(kBoost, look_.units), kMiddle, right, Gt::kBoostY + 14);
  caption(page, "BOOST", kMiddle, right, Gt::kBoostY + 62);

  // The pedals.
  t.brake = make_box(page, Gt::kBrakeX + 3, Gt::kPedalY + 3, 11, 1, kBars, 1);
  t.gas = make_box(page, Gt::kGasX + 3, Gt::kPedalY + 3, 11, 1, kWhite, 1);
  t.brake_high = t.gas_high = t.range_wide = -1;
  caption(page, "BRAKE", kMiddle, Gt::kBrakeX + 8, Gt::kPedalY + Gt::kPedalH + 10);
  caption(page, "GAS", kMiddle, Gt::kGasX + 8, Gt::kPedalY + Gt::kPedalH + 10);

  static const GtLamp::Kind kKinds[4] = {GtLamp::kTraction, GtLamp::kSlip, GtLamp::kAbs, GtLamp::kLight};
  for (int i = 0; i < 4; ++i) t.lamps[i].build(page, kKinds[i], (i < 2 ? left : right) + (i & 1 ? 32 : -32), 446);
  t.traction_off = put(page, kTiny, kAmber, "", kRight, left - 62, 440);

  // The middle: its name between two arrows, the views, a foot of temperatures.
  lv_obj_t* middle = make_box(page, kMidX, kMidY, kMidW, kMidH, 0, 0);
  lv_obj_set_style_bg_opa(middle, LV_OPA_TRANSP, 0);
  put(middle, kMedium, kWhite, "<", kMiddle, 40, 14);
  put(middle, kMedium, kWhite, ">", kMiddle, kMidW - 40, 14);
  t.view_name = caption(middle, "", kMiddle, kMidW / 2, 18);
  for (int i = 0; i < kGtViews; ++i) {
    t.views[i] = make_box(middle, 0, 0, kMidW, kMidH, 0, 0);
    lv_obj_set_style_bg_opa(t.views[i], LV_OPA_TRANSP, 0);
    lv_obj_set_hidden(t.views[i], true);
  }
  t.view = -1;
  t.foot = make_box(middle, 0, 236, kMidW, 50, 0, 0);
  lv_obj_set_style_bg_opa(t.foot, LV_OPA_TRANSP, 0);
  static const char* const kFootNames[3] = {"OIL", "COOLANT", "TRANS"};
  for (int i = 0; i < 3; ++i) {
    const int x = 72 + i * 120;
    caption(t.foot, kFootNames[i], kMiddle, x, 6);
    t.foot_heat[i] = put_value(t.foot, kGtMedium, unit_name(kFoot[i], look_.units), kLeft, x - 40, 26);
  }

  for (int v = 0; v < 2; ++v) {
    lv_obj_t* view = t.views[v ? kGtWheels : kGtTires];
    build_gt_car(t.cars[v], view);
    for (int i = 0; i < 4; ++i) {
      const Side side = i & 1 ? kLeft : kRight;
      const int x = kMidW / 2 + (i & 1 ? 74 : -74), top = i < 2 ? 56 : 154;
      t.first[v][i] = put_value(view, kGtMedium, unit_name(v ? kSpeed : kTyreTemp, look_.units), side, x, top + 12);
      t.second[v][i] = put_value(view, kSmall, v ? "% slip" : unit_name(kTyre, look_.units), side, x, top + 40);
    }
  }
  lv_obj_t* view = t.views[kGtWheels];
  caption(view, "SLIP ANGLE (EST)", kLeft, 28, 256);
  t.angle = put_value(view, kGtMedium, "\xC2\xB0", kLeft, 196, 252);
  t.angle_word = caption(view, "", kRight, kMidW - 24, 256);

  view = t.views[kGtHeat];
  static const Channel kRows[3] = {kOil, kCoolant, kGearbox};
  for (int i = 0; i < 3; ++i) build_temperature(t.temps[i], view, kRows[i], 24, 50 + i * 58, kMidW - 48, 10, kLarge, false);
  build_air(t.air, view, 24, 50 + 3 * 58, kMidW - 48, 10, kLarge, false);

  // Where the driver is pushed: rings at 0.6 and 1.2 g.
  view = t.views[kGtForce];
  lv_obj_t* ring = make_box(view, 28, 44, kForceRing, kForceRing, 0x101113, LV_RADIUS_CIRCLE);
  make_arc(ring, kForceRing, 2, kGrey, 0, 0, 360, false);
  make_arc(ring, kForceRing / 2, 1, 0x5a5c5f, 0, 0, 360, false);
  make_box(ring, kForceRing / 2, 0, 1, kForceRing, 0x3a3c3f, 0);
  make_box(ring, 0, kForceRing / 2, kForceRing, 1, 0x3a3c3f, 0);
  for (int i = 0; i < Gt3::kTrail; ++i) {
    t.trail[i] = make_box(ring, kForceRing / 2 - 3, kForceRing / 2 - 3, 6, 6, kRevs, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(t.trail[i], static_cast<lv_opa_t>(140 - i * 10), 0);
    t.trail_x[i] = t.trail_y[i] = kForceRing / 2;
  }
  t.trail_at = 0;
  t.force = make_box(ring, kForceRing / 2 - 9, kForceRing / 2 - 9, 18, 18, kBars, LV_RADIUS_CIRCLE);
  static const char* const kForces[3] = {"LATERAL", "ACCEL", "PEAK"};
  for (int i = 0; i < 3; ++i) {
    caption(view, kForces[i], kLeft, 236, 60 + i * 56);
    t.forces[i] = put_value(view, kGtMedium, "g", kLeft, 236, 80 + i * 56);
  }

  static const RouteLayout kPlaces = {24, 46, 104, 256, 56, 112, 166, 72, 138, 202, 220, 252, 118, 152};
  build_route(t.way, t.views[kGtRoute], kPlaces);

  for (int i = 0; i < kPages; ++i) t.dots[i] = make_box(page, 0, 464, 7, 7, 0x5a5c5f, LV_RADIUS_CIRCLE);
  t.dots_for = -1;
  modes_[kGt].build(page, kLeft, 20, 12);
  notes_[kGt] = put(page, kTiny, kYellow, "", kRight, kWidth - 20, 14);
  return true;
}

void Screen::update_gt_middle(const Readings& r, const Grip& grip, float angle, bool angled, uint64_t now_ms) {
  Gt3& t = gt_;
  char text[24];
  if (t.view != look_.gt_center) {
    if (t.view >= 0) lv_obj_set_hidden(t.views[t.view], true);
    t.view = look_.gt_center;
    lv_obj_set_hidden(t.views[t.view], false);
    set_text(t.view_name, kGtNames[t.view]);
    lv_obj_set_hidden(t.foot, t.view != kGtTires && t.view != kGtForce);
  }
  if (t.view == kGtTires || t.view == kGtForce) {
    for (int i = 0; i < 3; ++i) {
      const Reading& heat = r.at[kFoot[i]];
      show_value(t.foot_heat[i], kFoot[i], heat);
      set_color(t.foot_heat[i].number, heat.ok ? level_color(level_of(kFoot[i], heat.value), kGreen) : kWhite);
    }
  }
  switch (t.view) {
    case kGtTires:
      update_gt_car(t.cars[0], r, grip, angle, now_ms);
      for (int i = 0; i < 4; ++i) {
        show_value(t.first[0][i], static_cast<Channel>(kTyreTemp + i), r.at[kTyreTemp + i]);
        show_value(t.second[0][i], static_cast<Channel>(kTyre + i), r.at[kTyre + i]);
        set_color(t.second[0][i].number, tyre_color(r, i, kWhite));
      }
      break;
    case kGtWheels: {
      update_gt_car(t.cars[1], r, grip, angle, now_ms);
      float slip[4];
      const bool known = wheel_slip(r, slip);
      for (int i = 0; i < 4; ++i) {
        show_value(t.first[1][i], static_cast<Channel>(kWheel + i), r.at[kWheel + i]);
        const double percent = known ? static_cast<double>(slip[i]) : 0;
        snprintf(text, sizeof(text), known ? "%+.1f" : "--", fabs(percent) < 0.05 ? 0.0 : percent);
        show_number(t.second[1][i], text);
        set_color(t.second[1][i].number, known ? level_color(slip_level(slip[i]), kWhite) : kWhite);
      }
      snprintf(text, sizeof(text), angled ? "%+.1f" : "--", static_cast<double>(fabsf(angle) < 0.05f ? 0 : angle));
      show_number(t.angle, text);
      set_color(t.angle.number, fabsf(angle) >= kNoticeable ? kRed : kWhite);
      set_text(t.angle_word, !angled ? "" : angle > 1 ? "UNDER" : angle < -1 ? "OVER" : "NEUTRAL");
      break;
    }
    case kGtHeat:
      for (int i = 0; i < 3; ++i) update_temperature(t.temps[i], r);
      update_air(t.air, r);
      break;
    case kGtForce: {
      const Reading &side = r.at[kLateral], &along = r.at[kLongitudinal];
      const float across = side.ok ? side.value / 9.81f : 0, ahead = along.ok ? along.value / 9.81f : 0;
      float dx = across / 1.2f, dy = ahead / 1.2f;
      const float far = sqrtf(dx * dx + dy * dy);
      if (far > 1) dx /= far, dy /= far;
      const int x = kForceRing / 2 + static_cast<int>(lroundf(dx * kForceReach)),
                y = kForceRing / 2 + static_cast<int>(lroundf(dy * kForceReach));
      lv_obj_set_pos(t.force, x - 9, y - 9);
      lv_obj_set_hidden(t.force, !side.ok || !along.ok);
      if (now_ms - t.trail_at >= 120) {  // where it was in the last second and a half
        t.trail_at = now_ms;
        for (int i = Gt3::kTrail - 1; i > 0; --i) t.trail_x[i] = t.trail_x[i - 1], t.trail_y[i] = t.trail_y[i - 1];
        t.trail_x[0] = x, t.trail_y[0] = y;
        for (int i = 0; i < Gt3::kTrail; ++i) lv_obj_set_pos(t.trail[i], t.trail_x[i] - 3, t.trail_y[i] - 3);
      }
      snprintf(text, sizeof(text), side.ok ? "%.2f" : "--", static_cast<double>(fabsf(across)));
      show_number(t.forces[0], text);
      snprintf(text, sizeof(text), along.ok ? "%+.2f" : "--", static_cast<double>(ahead));
      show_number(t.forces[1], text);
      snprintf(text, sizeof(text), peak_g_ > 0 ? "%.2f" : "--", static_cast<double>(peak_g_));
      show_number(t.forces[2], text);
      break;
    }
    default: update_route(t.way, r.route, r.turn);
  }
}

void Screen::update_gt(const Readings& r, const Options& options, uint64_t now_ms) {
  Gt3& t = gt_;
  const Units units = look_.units;
  const Reading &speed = r.at[kSpeed], &rpm = r.at[kRpm], &boost = r.at[kBoost], &fuel = r.at[kFuel];

  // Only the shift bars flash, from the shift point or the redline on: purple
  // and out, as shift lights do. The rev dial just shows the revs.
  const int limit = look_.shift < look_.redline ? look_.shift : look_.redline, steps = shift_steps(rpm, limit);
  const bool alarm = steps == kShiftNow, dark = alarm && look_.strobe && !lit_now(now_ms);
  const bool near = rpm_color(rpm, look_, now_ms) == kYellow;
  t.rpm_ring.update(0, rpm.ok ? rpm.value / RpmBar::kTop : 0, alarm ? kAlarm : near ? kYellow : kRevs, now_ms);
  t.bars.update(dark ? 0 : alarm ? Gt::kBars : steps * Gt::kBars / kShiftSteps, alarm ? kShiftFlash : kBars);
  if (alarm != t.dot_lit) {
    t.dot_lit = alarm;
    lv_obj_set_style_bg_color(t.shift_dot, lv_color_hex(alarm ? kShiftFlash : 0x55575b), 0);
  }

  show_value(t.speed, kSpeed, speed, false, units);
  t.speed_ring.update(0, speed.ok ? to_display(kSpeed, speed.value, units) / t.top : 0, kWhite, now_ms);
  t.gear.update(r.at[kGear], now_ms);
  const int lever = r.at[kLever].ok ? static_cast<int>(r.at[kLever].value) : 0;
  lv_obj_set_hidden(t.lever_box, !lever);
  if (lever) set_text(t.lever, lever == kLeverManual ? "M" : lever == kLeverSport ? "S" : "D");
  set_text(t.lever_name, !lever ? "" : lever == kLeverManual ? "MANUAL" : lever == kLeverSport ? "SPORT" : "AUTO");

  const Level low = fuel.ok ? level_of(kFuel, fuel.value) : kNormal;
  t.fuel_ring.update(0, fuel.ok ? fuel.value / look_.tank : 0, level_color(low, kWhite), now_ms);
  show_value(t.range, kRange, r.at[kRange]);
  lv_obj_update_layout(t.range.unit);
  const int wide = lv_obj_get_width(t.range.number.label), all = wide + t.range.gap + lv_obj_get_width(t.range.unit);
  if (all != t.range_wide) {  // number and unit together in the frame's middle
    t.range_wide = all;
    t.range.x = Gt::kSpeedX - all / 2;
    lv_obj_set_x(t.range.number.label, t.range.x);
    lv_obj_set_x(t.range.unit, t.range.x + wide + t.range.gap);
  }
  const float zero = boost_part(0, boost_end());
  t.boost_ring.update(zero, boost.ok ? boost_part(boost.value, boost_end()) : zero, too_much(boost) ? kRed : kWhite, now_ms);
  show_value(t.boost, kBoost, boost, false, units);
  set_color(t.boost, too_much(boost) ? kRed : kWhite);

  // The brake by how hard the car slows with the foot off the accelerator:
  // the pedal itself no computer tells us.
  const Reading &pedal = r.at[kPedal], &along = r.at[kLongitudinal];
  const float slows = along.ok && along.value < -1.2f && !(pedal.ok && pedal.value > 5) ? -along.value / 11 : 0;
  const float parts[2] = {slows, pedal.ok ? pedal.value / 100 : 0};
  for (int i = 0; i < 2; ++i) {
    const int high = static_cast<int>(lroundf((parts[i] > 1 ? 1 : parts[i]) * (Gt::kPedalH - 6)));
    int& shown = i ? t.gas_high : t.brake_high;
    if (high == shown) continue;
    lv_obj_t* const bar = i ? t.gas : t.brake;
    lv_obj_set_hidden(bar, high < 1);
    lv_obj_set_pos(bar, (i ? Gt::kGasX : Gt::kBrakeX) + 3, Gt::kPedalY + 3 + Gt::kPedalH - 6 - high);
    lv_obj_set_height(bar, high < 1 ? 1 : high);
    shown = high;
  }

  float angle = 0;
  const bool angled = balance_.update(r, look_.wheelbase, look_.steering, &angle);
  if (angled) balance_shown_ += (angle - balance_shown_) * 0.2f;
  const float sliding = angled ? balance_shown_ : 0;
  Grip grip;
  (void)grip_of(r, &grip);

  // The control at work while a wheel slips and it is on; without it the
  // tyre's own lamp.
  const Lamps& lamps = r.lamps;
  const bool slips = grip.any_spin || fabsf(sliding) >= kNoticeable, off = lamps.traction == Lamps::kTractionOff;
  const uint32_t flash = !look_.strobe || lit_now(now_ms) ? kAmber : 0;
  t.lamps[0].update(off ? kAmber : slips && lamps.traction == Lamps::kTractionOn ? flash : 0);
  t.lamps[1].update(slips && lamps.traction != Lamps::kTractionOn ? flash : 0);
  t.lamps[2].update(grip.any_lock ? flash : 0);
  t.lamps[3].update(lamps.lights == Lamps::kLightsHigh ? kHigh : lamps.lights == Lamps::kLightsLow ? kLow : 0);
  set_text(t.traction_off, off ? "TC OFF" : "");
  const bool blink = now_ms / 400 % 2 == 0;
  t.signals[0].update(lamps.left && blink ? kLow : 0);
  t.signals[1].update(lamps.right && blink ? kLow : 0);

  update_gt_middle(r, grip, sliding, angled, now_ms);

  // A dot for each screen the knob goes through.
  int hidden = 0;
  for (int i = 0; i < kPages; ++i) hidden |= options.shown(i) ? 0 : 1 << i;
  if (hidden != t.dots_for) {
    t.dots_for = hidden;
    int x = kWidth / 2 - (options.shown_count() * 20 - 13) / 2;
    for (int i = 0; i < kPages; ++i) {
      lv_obj_set_hidden(t.dots[i], !options.shown(i));
      if (!options.shown(i)) continue;
      lv_obj_set_x(t.dots[i], x);
      lv_obj_set_style_bg_color(t.dots[i], lv_color_hex(i == kGt ? 0xffffff : 0x5a5c5f), 0);
      x += 20;
    }
  }
}

}  // namespace supra
