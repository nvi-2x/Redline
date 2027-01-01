// SPDX-License-Identifier: MPL-2.0
/* Redline's screens: two for everyday, sport, sport+ (the graph), track, GT. */
#ifndef SUPRA_DASH_SCREEN_HPP
#define SUPRA_DASH_SCREEN_HPP

#include "nbt/ui/gl_presenter.hpp"
#include "nbt/ui/surface.hpp"
#include "nbt/ui/window.hpp"
#include "center.hpp"
#include "dials.hpp"
#include "gt_parts.hpp"
#include "menu.hpp"
#include "power_curve.hpp"
#include "readings.hpp"
#include "widgets.hpp"

namespace supra {

const int kWidth = 1280, kHeight = 480;


/* What the settings choose about the look. */
struct Look {
  Units units;
  bool second_speed;  // the other speed unit, small
  int shift, redline;  // rpm
  bool strobe;
  float tyre_bar, tyre_rear_bar;  // the cold pressure the tyres should have
  bool car_targets;  // the car's own targets, where it tells them, count instead
  bool drive_modes;  // the car's numbers for its driving modes are known
  Tune tune;  // how far the gauges reach
  int peak_hp;  // what the driver says the engine makes; 0: not told
  float boost_alert;  // kPa; 0: none
  CarLook car;
  float wheelbase, steering, tank;  // the car's (Model)
  Engine engine;                    // how large its gauges are
  CenterView center;                // the second daily screen's middle
  GtView gt_center;                 // the GT screen's
};

/* An rpm number's colour: yellow near the shift point or the redline, then
 * flashing red. */
uint32_t rpm_color(const Reading& rpm, const Look& look, uint64_t now_ms);

class Screen {
 public:
  Screen();
  /* Draws what changed on `page` and shows it. `note`: a word at the top
   * right ("DEMO", "WAITING"), "" for none. The settings page covers it all
   * while `menu` is open. False when LVGL cannot draw. */
  bool show(nbt::ui::Window& window, Page page, const Readings& readings, const Look& look,
            const char* note, const MenuState& menu, const Options& options, const CenterState& center, uint64_t now_ms);
  /* A finger's place on the window as one on the 1280 x 480 page. */
  void to_page(const nbt::ui::Window& window, int* x, int* y) const;
  /* Something slides: the next frame should come soon. */
  bool moving() const { return moving_; }
  /* The peaks (boost, g) and the torque curve begin again. */
  void reset_peaks();
  /* Before the window closes. */
  void release();

 private:
  Screen(const Screen&);
  Screen& operator=(const Screen&);
  float boost_end() const { return boost_high(look_.engine, look_.tune); }

  struct Tyre {
    Value speed, pressure, temperature, slip;
  };
  struct DailyTyre {
    Text bar, degrees;
  };
  struct Temperature {
    lv_obj_t* box;  // the air's only: what to hide
    Channel channel;
    Value value;
    BandBar bar;
  };

  /* iDrive's route: the next turn, else the way left; time and arrival. */
  struct Way {
    TurnArrow arrow;
    Text turn_far, turn_unit, road, way_far, way_unit, no_route, how, rest[3], rest_name[3];
    lv_obj_t* line;
  };
  struct RouteLayout {
    int arrow_x, arrow_y, arrow, far_x, far_y, unit_y, road_y, way_y, way_unit_y, line_y, rest_y, name_y, none_y, how_y;
  };
  struct GtCar {
    lv_obj_t* tyres[4];
    uint32_t colors[4];
  };

  bool build();
  /* The screens are drawn 1280 wide; on another panel into a frame of our
   * own of the panel's proportions, which the graphics chip then scales. */
  nbt::ui::Frame* frame_for(nbt::ui::Window& window);
  void present(nbt::ui::Window& window);
  void build_daily(lv_obj_t* page);
  void build_rpm_scale(lv_obj_t* page, const RpmBar& bar, const lv_font_t* font, int x, int y);
  bool build_daily2(lv_obj_t* page);
  bool build_sport(lv_obj_t* page);
  bool build_plus(lv_obj_t* page);
  bool build_track(lv_obj_t* page);
  void build_temperature(Temperature& t, lv_obj_t* parent, Channel channel, int x, int y, int w,
                         int bar_h, const lv_font_t* font, bool labels);
  /* The charge air's and the intake air's, one over the other: one is seen. */
  void build_air(Temperature air[2], lv_obj_t* parent, int x, int y, int w, int bar_h,
                 const lv_font_t* font, bool labels);
  void update_air(Temperature air[2], const Readings& r);
  void build_boost_scale(lv_obj_t* parent, int x, int y, int w);
  void update_daily(const Readings& r, uint64_t now_ms);
  void update_daily2(const Readings& r, const CenterState& center, uint64_t now_ms);
  void build_route(Way& way, lv_obj_t* view, const RouteLayout& at);
  void update_route(Way& way, const Route& route, const Turn& turn);
  bool build_gt(lv_obj_t* page);
  void build_gt_car(GtCar& car, lv_obj_t* view);
  void update_gt_car(GtCar& car, const Readings& r, const Grip& grip, float angle, uint64_t now_ms);
  void update_gt(const Readings& r, const Options& options, uint64_t now_ms);
  void update_gt_middle(const Readings& r, const Grip& grip, float angle, bool angled, uint64_t now_ms);
  void update_tiles(const Readings& r, const CenterState& center);
  /* Twelve hours with miles, else 24. */
  int clock_hour(int hour) const { return look_.units.mph ? (hour + 11) % 12 + 1 : hour; }
  void update_sport(const Readings& r, uint64_t now_ms);
  void update_plus(const Readings& r, uint64_t now_ms);
  void update_track(const Readings& r, uint64_t now_ms);
  void update_boost(BoostBar& bar, Value& value, Text& peak, const Reading& boost);
  /* `angle`: the estimated slip angle (Balance); a noticeable one flashes the
   * axle that slides. */
  void update_car(CarView& car, const Readings& r, float steer, float angle, uint64_t now_ms);
  void show_best(Text& text, Channel channel, float value, float rpm);
  bool too_much(const Reading& boost) const;
  void update_temperature(Temperature& t, const Readings& r);
  void show_number(Value& value, const char* number);
  void show_value(Value& value, Channel channel, const Reading& reading);
  void show_value(Text& text, Channel channel, const Reading& reading, bool unit, Units units);
  float tyre_target(const Readings& r, int wheel) const;  // bar, cold
  uint32_t tyre_color(const Readings& r, int wheel, uint32_t normal) const;

  nbt::ui::Surface surface_;
  nbt::ui::GlPresenter scaler_;
  nbt::ui::Frame scaled_;  // no pixels: the window's own frame fits
  Look look_;
  Page page_;
  bool built_, moving_;
  MenuView menu_;
  lv_obj_t* pages_[kPages];
  Text notes_[kPages];
  ModeBadge modes_[kPages];

  // Everyday.
  Text speed_, speed_other_, outside_, boost_;
  Value fuel_, range_;
  lv_obj_t* speed_arc_;
  int speed_angle_, boost_from_, boost_to_;
  lv_obj_t* fuel_bar_;
  int fuel_width_;
  Level fuel_level_;
  lv_obj_t* boost_arc_;
  GearText daily_gear_;
  Text daily_rpm_;
  lv_obj_t* daily_rpm_bar_;
  int daily_rpm_width_;
  uint32_t daily_rpm_color_;
  DailyTyre daily_tyres_[4];
  CarView daily_car_;

  // Everyday, the second.
  struct Two {
    Dial speed_dial, rpm_dial;
    FootArc fuel_arc, coolant_arc;
    GearText gear;
    Text speed, speed_other, range, fuel, rpm, coolant, outside, clock, view_name;
    lv_obj_t *views[kViews], *dots[kViews];
    int view;
    Way way;
    lv_obj_t *card, *arrows[2];
    Text big_speed, big_other, target;
    CarView car;
    DailyTyre tyres[4];
    Temperature temps[3], air[2];
    Value torque, power, boost;
    Text best_torque, best_power, peak;
    BoostBar boost_bar;
    lv_obj_t *scrim, *tiles[kViews];
    Text tile_value[kViews], tile_unit[kViews];
    bool tiles_open;
    int focus;
  };
  Two two_;

  // Sport.
  ShiftLights sport_lights_;
  RpmBar sport_bar_;
  Text sport_rpm_, sport_speed_, sport_call_, sport_torque_, sport_power_, sport_peak_;
  GearText sport_gear_;
  Value sport_boost_;
  BoostBar sport_boost_bar_;
  Temperature sport_temps_[3], sport_air_[2];

  // Sport+.
  ShiftLights plus_lights_;
  RpmBar plus_bar_;
  GearText plus_gear_;
  Text plus_rpm_, plus_speed_, plus_peak_;
  BoostBar plus_boost_bar_;
  Value plus_boost_, plus_side_, plus_along_, plus_max_, plus_torque_, plus_power_;
  Text plus_best_torque_, plus_best_power_, plus_empty_;
  PowerGraph graph_;
  PowerCurve curve_;
  Temperature plus_temps_[3], plus_air_[2];
  Text plus_tyres_[4];

  // Track.
  ShiftLights track_lights_;
  RpmBar track_bar_;
  GearText track_gear_;
  Text track_rpm_, track_speed_, track_peak_;
  Value track_boost_, track_torque_, track_power_;
  Text track_best_torque_, track_best_power_;
  // In their place on a car with xDrive: how it divides the torque.
  bool has_split() const { return look_.car.front && look_.car.rear; }
  void update_split(const Readings& r);
  Value track_front_, track_rear_;
  Text track_split_note_;
  lv_obj_t *split_rear_, *split_front_;
  float split_shown_;  // %; below 0: none
  BoostBar track_boost_bar_;
  Value track_heat_[4];
  Text track_air_name_;
  Tyre track_tyres_[4];
  CarView track_car_;
  Balance balance_;

  // GT.
  struct Gt3 {
    enum { kTrail = 12 };
    GtFace face;
    GtRing speed_ring, rpm_ring, fuel_ring, boost_ring;
    GtBars bars;
    GearText gear;
    GtLamp lamps[4], signals[2];
    lv_obj_t *shift_dot, *gear_box, *lever_box, *brake, *gas, *foot, *force;
    lv_obj_t *views[kGtViews], *dots[kPages], *trail[kTrail];
    Text speed, lever, lever_name, boost, traction_off, view_name, angle_word;
    Value range;
    Value foot_heat[3], first[2][4], second[2][4], angle, forces[3];
    GtCar cars[2];
    Temperature temps[3], air[2];
    Way way;
    float top;  // the speed ring's end
    bool dot_lit;
    int brake_high, gas_high, range_wide, view, dots_for, trail_x[kTrail], trail_y[kTrail];
    uint64_t trail_at;
  };
  Gt3 gt_;
  Value track_side_, track_along_, track_max_, track_balance_;
  Text track_balance_word_;
  lv_obj_t* g_dot_;
  int g_x_, g_y_;
  bool g_shown_;
  float peak_boost_, peak_g_, balance_shown_;
};

}  // namespace supra

#endif  // SUPRA_DASH_SCREEN_HPP
