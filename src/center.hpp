// SPDX-License-Identifier: MPL-2.0
/* The middle of the second daily screen: which view it shows, and the tiles
 * to choose another. By touch: a tap in the middle opens the tiles, a tap on
 * one takes it, the arrows below go one on. By the knob: a tilt up or down
 * goes one on; with the tiles open turn, push, BACK. No drawing. */
#ifndef SUPRA_DASH_CENTER_HPP
#define SUPRA_DASH_CENTER_HPP

#include <stdint.h>

#include "nbt/ui/nav.hpp"
#include "options.hpp"

namespace supra {

enum CenterView { kRouteView, kSpeedView, kTyreView, kTempView, kPowerView, kBlankView, kViews };

/* The GT screen's middle: a tilt up or down, or a tap on its left or right
 * half, goes one on. True when `options` has a new view. */
enum GtView { kGtTires, kGtWheels, kGtHeat, kGtForce, kGtRoute, kGtViews };
GtView gt_view(const Options& options);
bool gt_move(const nbt::ui::NavEvent& event, Options* options);

class CenterState {
 public:
  // On the 1280 x 480 page.
  enum {
    kLeftEdge = 448, kRightEdge = 832, kArrows = 420,  // the middle; from there down its arrows
    kTileX = 30, kTileY = 158, kTileW = 190, kTileH = 164, kTileStep = 206
  };
  enum Result { kNotMine, kTaken, kChosen };
  CenterState() : open_(false), focus_(0), since_(0) {}
  /* The view in force. */
  static CenterView view(const Options& options);
  /* One move (a tap in the page's pixels); kChosen: `options` has a new view. */
  Result move(const nbt::ui::NavEvent& event, uint64_t now_ms, Options* options);
  /* The tiles close by themselves when nobody chooses. */
  void tick(uint64_t now_ms) { if (open_ && now_ms - since_ > 8000) open_ = false; }
  void close() { open_ = false; }
  bool is_open() const { return open_; }
  int focus() const { return focus_; }

 private:
  Result choose(int view, Options* options);
  bool open_;
  int focus_;
  uint64_t since_;
};

}  // namespace supra

#endif  // SUPRA_DASH_CENTER_HPP
