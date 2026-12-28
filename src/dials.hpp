// SPDX-License-Identifier: MPL-2.0
/* Round instruments of the second daily screen: a dial with a lit face and a
 * needle, and a compass. */
#ifndef SUPRA_DASH_DIALS_HPP
#define SUPRA_DASH_DIALS_HPP

#include <stdint.h>

#include "guidance.hpp"
#include "widgets.hpp"

namespace supra {

const uint32_t kNeedle = 0xff2f4f;

/* A dial over 270 degrees, open at the bottom. Its face is drawn once into
 * pixels of its own; then only the needle and the lit rim move. */
class Dial {
 public:
  enum { kSize = 416, kHalf = kSize / 2, kStart = 135, kSweep = 270 };
  struct Scale {
    int steps, small;    // numbered steps, and lines between two of them
    int first_label;     // what a step counts
    float red, mark;     // parts of the sweep: where red begins (1: nowhere), a mark (below 0: none)
  };
  Dial();
  ~Dial() { release(); }
  /* False when there is no memory for the face. */
  bool build(lv_obj_t* parent, int x, int y, const Scale& scale);
  /* `part` 0 to 1 of the sweep; below 0: no value, no needle. */
  void update(float part, uint32_t rim, uint64_t now_ms);
  bool moving() const { return moving_; }
  /* After the screen no longer shows it. */
  void release();

 private:
  Dial(const Dial&);
  Dial& operator=(const Dial&);
  void paint(const Scale& scale);
  void needle_area(float part, lv_area_t* out) const;
  static void on_draw(lv_event_t* event);
  void draw(lv_layer_t* layer) const;
  uint32_t* pixels_;
  lv_image_dsc_t image_;
  Scale painted_;
  lv_obj_t *needle_, *rim_;
  float shown_;
  int rim_to_;
  uint32_t rim_color_;
  uint64_t seen_;
  bool moving_;
};

/* The gauge in a dial's open foot: an arc filled from the left. */
class FootArc {
 public:
  void build(lv_obj_t* parent, int x, int y);
  void update(float part, uint32_t color);

 private:
  lv_obj_t* arc_;
  int from_;
  uint32_t color_;
};

/* The next turn as an arrow. */
class TurnArrow {
 public:
  void build(lv_obj_t* parent, int x, int y, int size);
  void update(Bend bend);

 private:
  static void on_draw(lv_event_t* event);
  void draw(lv_layer_t* layer) const;
  lv_obj_t* object_;
  int size_;
  Bend bend_;
};

}  // namespace supra

#endif  // SUPRA_DASH_DIALS_HPP
