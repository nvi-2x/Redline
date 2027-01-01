// SPDX-License-Identifier: MPL-2.0
/* The second daily screen: two round instruments, and between them a middle
 * the driver chooses (center.hpp). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "screen.hpp"

namespace supra {

namespace {
const int kDialY = 32, kSpeedX = 12, kRevsX = kWidth - 12 - Dial::kSize;
const int kMidW = CenterState::kRightEdge - CenterState::kLeftEdge, kMidH = 344, kMidY = 58;
const char* const kViewNames[kViews] = {"NAVIGATION", "SPEED", "TIRES", "TEMPERATURES", "POWER", "BLANK"};
const Channel kViewTemps[3] = {kCoolant, kOil, kGearbox};

void show_distance(char* out, size_t size, float km, Units units) {
  const float shown = to_display(kRange, km, units);
  snprintf(out, size, shown < 10 ? "%.1f" : "%.0f", static_cast<double>(shown));
}
}  // namespace

bool Screen::build_daily2(lv_obj_t* page) {
  Two& t = two_;
  // Speed on the left, the fuel in its foot.
  const bool mph = look_.units.mph;
  const Dial::Scale speed = {mph ? 8 : 13, mph ? 4 : 2, 20, 1.01f, -1};
  if (!t.speed_dial.build(page, kSpeedX, kDialY, speed)) return false;
  const int left = kSpeedX + Dial::kHalf, right = kRevsX + Dial::kHalf, middle = kDialY + Dial::kHalf;
  t.speed = put(page, kFigures, kText, "--", kMiddle, left, middle - 48);
  put(page, kSmall, kMuted, unit_name(kSpeed, look_.units), kMiddle, left, middle + 20);
  t.speed_other = put(page, kSmall, kText, "", kMiddle, left, middle + 52);
  t.fuel_arc.build(page, kSpeedX, kDialY);
  t.range = put(page, kMedium, kText, "", kMiddle, left, middle + 124);
  t.fuel = put(page, kTiny, kMuted, "", kMiddle, left, middle + 152);
  put(page, kTiny, kMuted, "E", kMiddle, left - 98, middle + 160);
  put(page, kTiny, kMuted, "F", kMiddle, left + 98, middle + 160);

  // The revs on the right with the gear, the coolant in its foot.
  const Dial::Scale revs = {8, 4, 1, static_cast<float>(look_.redline) / RpmBar::kTop,
                            static_cast<float>(look_.shift) / RpmBar::kTop};
  if (!t.rpm_dial.build(page, kRevsX, kDialY, revs)) return false;
  t.gear.build_tile(page, right - 46, middle - 82, 92, 108);
  t.rpm = put(page, kLarge, kText, "--", kMiddle, right, middle + 46);
  caption(page, "RPM", kMiddle, right, middle + 78);
  t.coolant_arc.build(page, kRevsX, kDialY);
  t.coolant = put(page, kMedium, kText, "", kMiddle, right, middle + 124);
  caption(page, "COOLANT", kMiddle, right, middle + 152);
  put(page, kTiny, kMuted, "C", kMiddle, right - 98, middle + 160);
  put(page, kTiny, kMuted, "H", kMiddle, right + 98, middle + 160);

  // Above the middle the weather and the clock.
  const int from = CenterState::kLeftEdge, to = CenterState::kRightEdge, half = kMidW / 2;
  t.outside = put(page, kSmall, kMuted, "", kLeft, from + 8, 24);
  t.clock = put(page, kSmall, kMuted, "", kRight, to - 8, 24);
  notes_[kDailyTwo] = put(page, kTiny, kYellow, "", kMiddle, from + (look_.drive_modes ? 272 : half), 26);
  modes_[kDailyTwo].build(page, kMiddle, from + (look_.drive_modes ? 160 : half), 18);
  lv_obj_t* card = t.card = make_card(page, from, kMidY, kMidW, kMidH);
  lv_obj_set_style_bg_color(card, lv_color_hex(0x0b1322), 0);
  lv_obj_set_style_bg_grad_color(card, lv_color_hex(kPage), 0);
  lv_obj_set_style_bg_grad_dir(card, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_outline_color(card, lv_color_hex(0x1f5f9a), 0);
  for (int i = 0; i < kViews; ++i) {
    t.views[i] = make_box(card, 0, 0, kMidW, kMidH, 0, 0);
    lv_obj_set_style_bg_opa(t.views[i], LV_OPA_TRANSP, 0);
    lv_obj_set_hidden(t.views[i], true);
  }
  t.view = -1;
  t.arrows[0] = put(page, kMedium, kBlue, "<", kMiddle, from + 24, 424).label;
  t.arrows[1] = put(page, kMedium, kBlue, ">", kMiddle, to - 24, 424).label;
  t.view_name = caption(page, "", kMiddle, from + half, 426);
  for (int i = 0; i < kViews; ++i)
    t.dots[i] = make_box(page, from + half - (kViews * 16 - 8) / 2 + i * 16, 453, 8, 8, kTrack, LV_RADIUS_CIRCLE);

  // Navigation: iDrive's own route, no map (route.hpp): its next turn where
  // the car tells it (guidance.hpp), else only what is left of the way.
  lv_obj_t* view = t.views[kRouteView];
  static const RouteLayout kPlaces = {30, 24, 136, 272, 52, 118, 184, 70, 140, 230, 258, 294, 146, 182};
  build_route(t.way, view, kPlaces);

  view = t.views[kSpeedView];
  t.big_speed = put(view, kGiant, kText, "--", kMiddle, half, 80);
  put(view, kLarge, kMuted, unit_name(kSpeed, look_.units), kMiddle, half, 200);
  t.big_other = put(view, kLarge, kText, "", kMiddle, half, 268);

  view = t.views[kTyreView];
  caption(view, look_.units.metric ? "COLD TARGET, BAR" : "COLD TARGET, PSI", kLeft, 24, 22);
  t.target = put(view, kTiny, kText, "", kRight, kMidW - 24, 22);
  t.car.build(view, (kMidW - 91) / 2, 82, false, look_.car);
  for (int i = 0; i < 4; ++i) {
    const bool on_right = i & 1;
    const int y = i < 2 ? 98 : 206, x = half + (on_right ? 64 : -64);
    t.tyres[i].bar = put(view, kHuge, kText, "--", on_right ? kLeft : kRight, x, y);
    t.tyres[i].degrees = put(view, kSmall, kMuted, "", on_right ? kLeft : kRight, x, y + 44);
  }

  view = t.views[kTempView];
  build_air(t.air, view, 24, 28, kMidW - 48, 10, kLarge, false);
  for (int i = 0; i < 3; ++i)
    build_temperature(t.temps[i], view, kViewTemps[i], 24, 28 + (i + 1) * 78, kMidW - 48, 10, kLarge, false);

  view = t.views[kPowerView];
  for (int i = 0; i < 2; ++i) {
    const int x = i ? half + 16 : 24;
    caption(view, i ? "POWER" : "TORQUE", kLeft, x, 28);
    (i ? t.power : t.torque) = put_value(view, kHuge, unit_name(i ? kPower : kTorque, look_.units), kLeft, x, 54);
    (i ? t.best_power : t.best_torque) = put(view, kTiny, kYellow, "", kLeft, x, 100);
  }
  make_box(view, 24, 142, kMidW - 48, 1, kEdge, 0);
  caption(view, "BOOST", kLeft, 24, 172);
  t.peak = put(view, kTiny, kYellow, "", kLeft, 24, 196);
  t.boost = put_value(view, kHuge, unit_name(kBoost, look_.units), kRight, kMidW - 24, 172);
  t.boost_bar.build(view, 24, 238, kMidW - 48, 16, boost_end(), look_.boost_alert);
  build_boost_scale(view, 24, 270, kMidW - 48);

  // The tiles over it all.
  t.scrim = make_box(page, 0, 0, kWidth, kHeight, 0x03050a, 0);
  lv_obj_set_style_bg_opa(t.scrim, LV_OPA_90, 0);
  put(t.scrim, kMedium, kText, "Show in the middle", kMiddle, kWidth / 2, 108);
  for (int i = 0; i < kViews; ++i) {
    lv_obj_t* tile = make_box(t.scrim, CenterState::kTileX + i * CenterState::kTileStep, CenterState::kTileY,
                              CenterState::kTileW, CenterState::kTileH, 0x0e1a2c, 14);
    lv_obj_set_style_bg_grad_color(tile, lv_color_hex(0x080c14), 0);
    lv_obj_set_style_bg_grad_dir(tile, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_outline_width(tile, 3, 0);
    lv_obj_set_style_outline_color(tile, lv_color_hex(kBlue), 0);
    lv_obj_set_style_outline_opa(tile, LV_OPA_TRANSP, 0);
    t.tiles[i] = tile;
    t.tile_value[i] = put(tile, kHuge, kText, "", kMiddle, CenterState::kTileW / 2, 42);
    t.tile_unit[i] = put(tile, kTiny, kMuted, "", kMiddle, CenterState::kTileW / 2, 86);
    put(tile, kSmall, kText, i == kTempView ? "TEMPS" : kViewNames[i], kMiddle, CenterState::kTileW / 2, 124);
  }
  lv_obj_set_hidden(t.scrim, true);
  t.tiles_open = false;
  t.focus = -1;
  return true;
}

void Screen::build_route(Way& t, lv_obj_t* view, const RouteLayout& at) {
  const int half = kMidW / 2;
  t.arrow.build(view, at.arrow_x, at.arrow_y, at.arrow);
  t.turn_far = put(view, kFigures, kText, "", kMiddle, at.far_x, at.far_y);
  t.turn_unit = put(view, kMedium, kMuted, "", kMiddle, at.far_x, at.unit_y);
  t.road = put(view, kMedium, kText, "", kMiddle, half, at.road_y);
  t.way_far = put(view, kFigures, kText, "", kMiddle, half, at.way_y);
  t.way_unit = put(view, kMedium, kMuted, "", kMiddle, half, at.way_unit_y);
  t.line = make_box(view, 24, at.line_y, kMidW - 48, 1, kEdge, 0);
  for (int i = 0; i < 3; ++i) {
    const Side align = i == 0 ? kLeft : i == 1 ? kMiddle : kRight;
    const int x = i == 0 ? 24 : i == 1 ? half : kMidW - 24;
    t.rest[i] = put(view, kMedium, kText, "", align, x, at.rest_y);
    t.rest_name[i] = caption(view, "", align, x, at.name_y);
  }
  t.no_route = put(view, kMedium, kText, "", kMiddle, half, at.none_y);
  t.how = put(view, kTiny, kMuted, "", kMiddle, half, at.how_y);
}

void Screen::update_route(Way& t, const Route& route, const Turn& turn) {
  char text[24] = "";
  const bool way = route.guided || turn.ok, turns = turn.ok && (turn.bend != kNoBend || turn.distance[0]);
  const float km = route.guided ? route.km : turn.km_left;
  t.arrow.update(turns ? turn.bend : kNoBend);
  set_text(t.turn_far, turns ? turn.distance[0] ? turn.distance : "--" : "");
  set_text(t.turn_unit, turns ? turn.unit : "");
  set_text(t.road, turns ? turn.road : "");
  if (way && km > 0) show_distance(text, sizeof(text), km, look_.units);
  set_text(t.way_far, turns || !way ? "" : text[0] ? text : "--");
  set_text(t.way_unit, turns || !way ? "" : look_.units.metric ? "km to go" : "miles to go");
  // Time, with a turn shown also the distance, the arrival.
  char rest[24] = "";
  if (turns && text[0]) snprintf(rest, sizeof(rest), "%.10s %s", text, unit_name(kRange, look_.units));
  set_text(t.rest[1], rest);
  set_text(t.rest_name[1], rest[0] ? "TO GO" : "");
  rest[0] = '\0';
  if (route.guided && route.minutes < 60) snprintf(rest, sizeof(rest), "%d min", route.minutes);
  else if (route.guided) snprintf(rest, sizeof(rest), "%d h %02d", route.minutes / 60, route.minutes % 60);
  set_text(t.rest[0], rest);
  set_text(t.rest_name[0], rest[0] ? "TIME LEFT" : "");
  rest[0] = '\0';
  const int at = (route.clock + route.minutes) % (24 * 60);
  if (route.guided && route.clock_ok) snprintf(rest, sizeof(rest), "%d:%02d", clock_hour(at / 60), at % 60);
  set_text(t.rest[2], rest);
  set_text(t.rest_name[2], rest[0] ? "ARRIVAL" : "");
  lv_obj_set_hidden(t.line, !way);
  set_text(t.no_route, way ? "" : "No route");
  set_text(t.how, way ? "" : "Set one in iDrive");
}

void Screen::update_tiles(const Readings& r, const CenterState& center) {
  Two& t = two_;
  if (center.is_open() != t.tiles_open) {
    t.tiles_open = center.is_open();
    lv_obj_set_hidden(t.scrim, !t.tiles_open);
  }
  if (!t.tiles_open) return;
  if (center.focus() != t.focus) {
    for (int i = 0; i < kViews; ++i)
      lv_obj_set_style_outline_opa(t.tiles[i], i == center.focus() ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    t.focus = center.focus();
  }
  // Each with its value of the moment.
  int low = kTyre;
  for (int i = kTyre; i < kTyre + 4; ++i)
    if (r.at[i].ok && (!r.at[low].ok || r.at[i].value < r.at[low].value)) low = i;
  const Channel channels[kViews] = {kRange, kSpeed, static_cast<Channel>(low), kOil, kBoost, kBoost};
  static const char* const kNotes[kViews] = {"", "", " lowest", " oil", " boost", ""};
  for (int i = 1; i < kBlankView; ++i) {
    char text[24];
    show_value(t.tile_value[i], channels[i], r.at[channels[i]], false, look_.units);
    snprintf(text, sizeof(text), "%s%s", unit_name(channels[i], look_.units), kNotes[i]);
    set_text(t.tile_unit[i], text);
  }
  char text[24] = "--";
  const Route& route = r.route;
  const bool way = route.guided;
  if (way) show_distance(text, sizeof(text), route.km, look_.units);
  set_text(t.tile_value[0], text);
  if (!way) snprintf(text, sizeof(text), "no route");
  if (way) snprintf(text, sizeof(text), "%s left", unit_name(kRange, look_.units));
  set_text(t.tile_unit[0], text);
}

void Screen::update_daily2(const Readings& r, const CenterState& center, uint64_t now_ms) {
  Two& t = two_;
  const Units units = look_.units, other = {!units.mph, units.metric};
  const Reading &speed = r.at[kSpeed], &rpm = r.at[kRpm], &fuel = r.at[kFuel], &coolant = r.at[kCoolant];
  char text[24];
  show_value(t.speed, kSpeed, speed, false, units);
  if (look_.second_speed) show_value(t.speed_other, kSpeed, speed, true, other);
  t.speed_dial.update(speed.ok ? to_display(kSpeed, speed.value, units) / (units.mph ? 160.0f : 260.0f) : -1, kBlue, now_ms);

  const Level level = fuel.ok ? level_of(kFuel, fuel.value) : kNormal;
  t.fuel_arc.update(fuel.ok ? fuel.value / look_.tank : 0, level_color(level, kBlue));
  show_value(t.range, kRange, r.at[kRange], true, units);
  set_color(t.range, level_color(level, kText));
  show_value(t.fuel, kFuel, fuel, true, units);

  // The lit rim warns as the number does; only the number flashes.
  const uint32_t number = rpm_color(rpm, look_, now_ms);
  t.rpm_dial.update(rpm.ok ? rpm.value / RpmBar::kTop : -1, number == kText ? kBlue : number == kYellow ? kYellow : kRed, now_ms);
  show_value(t.rpm, kRpm, rpm, false, units);
  set_color(t.rpm, number);
  t.gear.update(r.at[kGear], now_ms);

  const Level heat = coolant.ok ? level_of(kCoolant, coolant.value) : kNormal;
  t.coolant_arc.update(coolant.ok ? (coolant.value - 40) / 90 : 0, level_color(heat, kGreen));
  show_value(t.coolant, kCoolant, coolant, true, units);
  set_color(t.coolant, level_color(heat == kCold ? kNormal : heat, kText));

  show_value(t.outside, kOutside, r.at[kOutside], true, units);
  text[0] = '\0';
  if (r.route.clock_ok) snprintf(text, sizeof(text), "%d:%02d", clock_hour(r.route.clock / 60), r.route.clock % 60);
  set_text(t.clock, text);

  if (t.view != look_.center) {
    if (t.view >= 0) {
      lv_obj_set_hidden(t.views[t.view], true);
      lv_obj_set_style_bg_color(t.dots[t.view], lv_color_hex(kTrack), 0);
    }
    t.view = look_.center;
    lv_obj_set_hidden(t.views[t.view], false);
    lv_obj_set_style_bg_color(t.dots[t.view], lv_color_hex(kBlue), 0);
    // Blank: nothing between the dials but the weather and the clock.
    const bool blank = t.view == kBlankView;
    lv_obj_set_hidden(t.card, blank);
    for (int i = 0; i < 2; ++i) lv_obj_set_hidden(t.arrows[i], blank);
    for (int i = 0; i < kViews; ++i) lv_obj_set_hidden(t.dots[i], blank);
    set_text(t.view_name, blank ? "" : kViewNames[t.view]);
  }
  switch (look_.center) {
    case kRouteView: update_route(t.way, r.route, r.turn); break;
    case kBlankView: break;
    case kSpeedView:
      show_value(t.big_speed, kSpeed, speed, false, units);
      if (look_.second_speed) show_value(t.big_other, kSpeed, speed, true, other);
      break;
    case kTyreView: {
      update_car(t.car, r, 0, 0, now_ms);
      // One for the car, or the front's and the rear's.
      char ends[2][8];
      for (int i = 0; i < 2; ++i) {
        const Reading target = {true, tyre_target(r, i * 2)};
        format_reading(ends[i], sizeof(ends[i]), kTyre, target, units);
      }
      const bool same = !strcmp(ends[0], ends[1]);
      snprintf(text, sizeof(text), "%s%s%s", ends[0], same ? "" : " / ", same ? "" : ends[1]);
      set_text(t.target, text);
      for (int i = 0; i < 4; ++i) {
        show_value(t.tyres[i].bar, static_cast<Channel>(kTyre + i), r.at[kTyre + i], false, units);
        set_color(t.tyres[i].bar, tyre_color(r, i, kText));
        show_value(t.tyres[i].degrees, static_cast<Channel>(kTyreTemp + i), r.at[kTyreTemp + i], true, units);
      }
      break;
    }
    case kTempView:
      for (int i = 0; i < 3; ++i) update_temperature(t.temps[i], r);
      update_air(t.air, r);
      break;
    default:
      show_value(t.torque, kTorque, r.at[kTorque]);
      show_value(t.power, kPower, r.at[kPower]);
      show_best(t.best_torque, kTorque, curve_.best_nm(), curve_.best_nm_rpm());
      show_best(t.best_power, kPower, curve_.best_kw(), curve_.best_kw_rpm());
      update_boost(t.boost_bar, t.boost, t.peak, r.at[kBoost]);
  }
  update_tiles(r, center);
}

}  // namespace supra
