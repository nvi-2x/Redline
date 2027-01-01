// SPDX-License-Identifier: MPL-2.0
/* The pieces Redline's screens are made of, on LVGL. Each is made once and
 * changed in place: only what changed is drawn again. */
#ifndef SUPRA_DASH_WIDGETS_HPP
#define SUPRA_DASH_WIDGETS_HPP

#include "lvgl.h"
#include "power_curve.hpp"
#include "car.hpp"
#include "readings.hpp"

/* src/fonts (tools/make_numbers.py): five sizes of text, two of figures. */
extern "C" const lv_font_t dash_numbers_16;
extern "C" const lv_font_t dash_numbers_20;
extern "C" const lv_font_t dash_numbers_24;
extern "C" const lv_font_t dash_numbers_32;
extern "C" const lv_font_t dash_numbers_44;
extern "C" const lv_font_t dash_numbers_72;
extern "C" const lv_font_t dash_numbers_128;

namespace supra {

const lv_font_t* const kTiny = &dash_numbers_16;  // captions, scales, units
const lv_font_t* const kSmall = &dash_numbers_20;
const lv_font_t* const kMedium = &dash_numbers_24;
const lv_font_t* const kLarge = &dash_numbers_32;
const lv_font_t* const kHuge = &dash_numbers_44;
const lv_font_t* const kFigures = &dash_numbers_72;
const lv_font_t* const kGiant = &dash_numbers_128;

const uint32_t kPage = 0x07090c, kCard = 0x12161c, kEdge = 0x222933, kTrack = 0x262e39;
const uint32_t kText = 0xf4f7fb, kMuted = 0x8d97a5, kDim = 0x4a5564;
const uint32_t kBlue = 0x4cb8ff, kGreen = 0x3ddc84, kYellow = 0xffc233, kRed = 0xff453a;
const uint32_t kPowerColor = 0xff8a2b;  // the graph's power; its torque is kBlue

/* A level's colour; a normal one's is `normal`. */
uint32_t level_color(Level level, uint32_t normal);

struct Text {
  lv_obj_t* label;
  char shown[24];
  uint32_t color;
};
/* A number and its unit, a label of its own. */
struct Value {
  Text number;
  lv_obj_t* unit;
  int x, gap;  // gap 0: the unit stays, else it follows the number's end
};
/* From a label's top to the top of its capitals. */
inline int cap_offset(const lv_font_t* font) { return font->line_height - font->base_line - font->cap_height; }
enum Side { kLeft, kMiddle, kRight };
/* `value` with its left end, middle or right end at `x` and the top of its
 * capitals at `y`, both from the parent's corner: what stands in a row lines
 * up whatever its size. */
Text put(lv_obj_t* parent, const lv_font_t* font, uint32_t color, const char* value, Side side, int x, int y);
/* A quiet heading: small capitals, spaced. */
Text caption(lv_obj_t* parent, const char* value, Side side, int x, int y);
/* A number and its small grey unit on one line; `side`: kLeft or kRight. */
Value put_value(lv_obj_t* parent, const lv_font_t* font, const char* unit, Side side, int x, int y);

/* The driving mode in a small frame of its colour; nothing while the car tells
 * none. */
class ModeBadge {
 public:
  enum { kHigh = 24 };
  /* `x`: its left end or its middle; `y`: its top. */
  void build(lv_obj_t* parent, Side side, int x, int y);
  void update(const Reading& mode);

 private:
  lv_obj_t* box_;
  Text text_;
  Side side_;
  int x_, mode_;
};

/* The gear: a new one slides into place, from below when shifting up, and
 * goes from blue to white. */
class GearText {
 public:
  enum { kSlideMs = 240 };
  /* A tile of its own, so that the gear is not read as part of a number
   * beside it. */
  void build_tile(lv_obj_t* parent, int x, int y, int w, int h);
  void build(const Text& text);
  void update(const Reading& gear, uint64_t now_ms);
  bool moving(uint64_t now_ms) const { return since_ && now_ms - since_ < kSlideMs; }

 private:
  Text text_;
  float gear_;
  uint64_t since_, seen_;
  int from_;
};

Text make_text(lv_obj_t* parent, const lv_font_t* font, uint32_t color, const char* value);
void set_text(Text& text, const char* value);
void set_color(Text& text, uint32_t color);

lv_obj_t* make_box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, int radius);
lv_obj_t* make_card(lv_obj_t* parent, int x, int y, int w, int h);
/* An arc of `size` centred in `box`: `thick`, over `from` to `to` degrees
 * counted from `start` (0: the right, clockwise). */
lv_obj_t* make_arc(lv_obj_t* box, int size, int thick, uint32_t color, int start, int from, int to,
                   bool rounded);

/* A temperature: its bar in zones (cold blue, ideal green, yellow, red), the
 * value's zone lit and a marker on the value. */
class BandBar {
 public:
  void build(lv_obj_t* parent, Channel channel, int x, int y, int w, int h);
  /* The zones' values under the bar. */
  void label(lv_obj_t* parent, const lv_font_t* font, Units units);
  void update(const Reading& reading);

 private:
  int place(float value) const;
  Channel channel_;
  int x_, y_, w_, h_;
  lv_obj_t* zones_[4];
  lv_obj_t* marker_;
  int lit_, at_;
};

/* The engine speed as a row of segments, one for each 100 rpm: blue, yellow
 * near the shift point, orange from it, red from the redline. `racing`: they lean
 * and grow, and all burn red from the shift point. */
class RpmBar {
 public:
  enum { kSegments = 80, kTop = kSegments * 100 };
  /* False when LVGL has no memory. */
  bool build(lv_obj_t* parent, int x, int y, int w, int h, bool racing, int shift, int redline);
  void update(const Reading& reading);
  /* Where `rpm` is, pixels from the bar's left. */
  int place(int rpm) const { return rpm * w_ / kTop; }

 private:
  static void on_draw(lv_event_t* event);
  void draw(lv_layer_t* layer) const;
  void touch(int from, int to);
  uint32_t color(int segment) const;
  lv_obj_t* object_;
  int w_, h_, lean_, shift_, redline_, lit_;
  bool racing_, burning_;
};

/* The shift lights: they fill in the last 1500 rpm before the shift point and
 * strobe (or, without `strobe`, stay on) from it. Only these small lights
 * flash, never a large part of the screen. */
class ShiftLights {
 public:
  enum { kLights = 14, kBefore = 1500, kStrobeMs = 100 };
  void build(lv_obj_t* parent, int x, int y, int w, int h, bool racing);
  void update(const Reading& rpm, int shift, bool strobe, uint64_t now_ms);

 private:
  lv_obj_t* lights_[kLights];
  uint32_t colors_[kLights];
};

/* Boost on a line from kBoostLow to `high_kpa`: filled from the outside
 * air's pressure, with a mark on the peak and one on the driver's alert. */
class BoostBar {
 public:
  void build(lv_obj_t* parent, int x, int y, int w, int h, float high_kpa, float alert_kpa);
  /* `peak_kpa` 0 or less: none yet. */
  void update(const Reading& boost, float peak_kpa, bool alert);

 private:
  int place(float kpa) const;
  lv_obj_t *fill_, *peak_;
  int x_, w_, from_, wide_, peak_at_;
  float high_;
  bool alert_;
};
/* The part of a boost gauge that `kpa` fills, 0 to 1. */
float boost_part(float kpa, float high);

/* Torque and power against the engine speed, with a dot on the present. */
class PowerGraph {
 public:
  /* The plot; its scales stand to the left and under it. False when LVGL has
   * no memory. */
  bool build(lv_obj_t* parent, const lv_font_t* font, int x, int y, int w, int h);
  /* `top`: the scale's end; it grows with the curve. */
  void update(const PowerCurve& curve, const Reading& rpm, const Reading& torque, Units units, int top);

 private:
  enum { kRows = 7 };
  static void on_draw(lv_event_t* event);
  void draw(lv_layer_t* layer) const;
  float across(float rpm) const;
  float up(float shown) const;
  const PowerCurve* curve_;
  lv_obj_t* object_;
  Text scale_[kRows + 1];
  int x_, y_, w_, h_, top_, step_, live_x_, live_nm_y_, live_kw_y_;
  unsigned version_;
  Units units_;
};

/* The car from above: four tyres and its drivetrain (engine with its
 * cylinders, gearbox, shafts and gears to the driven axles). */
class CarView {
 public:
  void build(lv_obj_t* parent, int x, int y, bool large, const CarLook& look);
  /* `tyres`: 0 a plain tyre, else its warning's colour. `steer`: the front
   * wheels' angle, degrees, right positive. `driven`: torque goes to the
   * wheels. */
  void update(const uint32_t tyres[4], float steer, uint32_t engine, uint32_t gearbox, bool driven);

 private:
  enum { kGearboxParts = 2, kShaftParts = 8 };
  void shaft(lv_obj_t* parent, float x, float y, float w, float h, int radius);
  void gearbox(lv_obj_t* parent, float x, float y, float w, float h, int radius);
  lv_obj_t* part(lv_obj_t* parent, float x, float y, float w, float h, int radius);
  lv_obj_t* wheels_[4];
  lv_obj_t *engine_, *gearbox_[kGearboxParts], *shaft_[kShaftParts];
  int gearbox_count_, shaft_count_;
  uint32_t colors_[4], engine_color_, gearbox_color_, shaft_color_;
  int degrees_, x_, y_;
  float scale_;
};

}  // namespace supra

#endif  // SUPRA_DASH_WIDGETS_HPP
