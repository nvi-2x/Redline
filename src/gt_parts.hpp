// SPDX-License-Identifier: MPL-2.0
/* The pieces of the GT screen (screen_gt.cpp): its still picture, the rings
 * that fill, the curved row of shift bars, the lamps and turn signals. */
#ifndef SUPRA_DASH_GT_PARTS_HPP
#define SUPRA_DASH_GT_PARTS_HPP

#include <stdint.h>

#include "widgets.hpp"

/* src/fonts (tools/make_numbers.py): Michroma, capitals of a few letters. */
extern "C" const lv_font_t gt_numbers_16;
extern "C" const lv_font_t gt_numbers_20;
extern "C" const lv_font_t gt_numbers_44;
extern "C" const lv_font_t gt_numbers_62;

namespace supra {

/* Where things stand on the 1280 x 480 page; the still picture and what moves
 * over it share these. */
struct Gt {
  enum {
    kDialY = 245, kSpeedX = 205, kRevsX = 1075, kDial = 172,      // the dials' middles and radius
    kRing = 11,                                                   // how thick their rings are
    kFuelY = kDialY + 42, kFuelR = 46, kBoostY = kDialY + 20, kBoostR = 50, kSmallRing = 8,
    kPanelLeft = 410, kPanelRight = 870, kBars = 92,
    kPedalY = 196, kPedalH = 150, kPedalW = 17, kBrakeX = 418, kGasX = 845,
    kStart = 135, kSweep = 270
  };
  static float panel_top(float x);  // the curve over the shift bars
};

/* All that stands still: ground, dials with their lines, panel, frames. Drawn
 * once into pixels of its own, as big as the page. */
class GtFace {
 public:
  struct Marks {
    int speed_steps, speed_small;  // the speed ring's lines
    float red;                                // the revs' red zone, a part of 8000
  };
  GtFace() : pixels_(NULL) {}
  ~GtFace() { release(); }
  /* False when there is no memory. */
  bool build(lv_obj_t* parent, const Marks& marks);
  void release();

 private:
  GtFace(const GtFace&);
  GtFace& operator=(const GtFace&);
  void paint(const Marks& marks);
  uint32_t* pixels_;
  lv_image_dsc_t image_;
  Marks painted_;
};

/* An arc that fills, gliding from reading to reading. */
class GtRing {
 public:
  void build(lv_obj_t* parent, int x, int y, int radius, int thick, int start, int sweep, uint32_t color);
  /* `from` to `to`, parts of the sweep; the end glides. */
  void update(float from, float to, uint32_t color, uint64_t now_ms);
  bool moving() const { return moving_; }

 private:
  lv_obj_t* arc_;
  int sweep_, shown_from_, shown_to_;
  uint32_t color_;
  float at_;
  uint64_t seen_;
  bool moving_;
};

/* The curved row of shift bars over the speed (shift_steps() in readings.hpp);
 * the unlit ones are in the still picture. */
class GtBars {
 public:
  void build(lv_obj_t* parent);
  void update(int lit, uint32_t color);

 private:
  static void on_draw(lv_event_t* event);
  void draw(lv_layer_t* layer) const;
  lv_obj_t* object_;
  int lit_;
  uint32_t color_;
};

/* A lamp of the cluster, and the turn signals. `color` 0: unlit. */
class GtLamp {
 public:
  enum Kind { kTraction, kSlip, kAbs, kLight, kLeft, kRight, kParked };
  enum { kSize = 44 };
  void build(lv_obj_t* parent, Kind kind, int x, int y);  // its middle
  void update(uint32_t color);
  void become(Kind kind);  // the ABS lamp turns into the parking brake's, and back

 private:
  static void on_draw(lv_event_t* event);
  void draw(lv_layer_t* layer) const;
  lv_obj_t* object_;
  Text word_;
  Kind kind_;
  uint32_t color_;
};

}  // namespace supra

#endif  // SUPRA_DASH_GT_PARTS_HPP
