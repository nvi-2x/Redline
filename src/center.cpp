// SPDX-License-Identifier: MPL-2.0
#include "center.hpp"

#include <string.h>

namespace supra {

namespace {
const char* const kGtKeys[kGtViews] = {"tires", "wheels", "temps", "gforce", "nav"};
const char* const kKeys[kViews] = {"nav", "speed", "tires", "temps", "power", "blank"};  // Options' of kCenter
}

GtView gt_view(const Options& options) {
  for (int i = 0; i < kGtViews; ++i)
    if (!strcmp(options.get(kGtCenter), kGtKeys[i])) return static_cast<GtView>(i);
  return kGtTires;
}

bool gt_move(const nbt::ui::NavEvent& event, Options* options) {
  using namespace nbt::ui;
  const int middle = (CenterState::kLeftEdge + CenterState::kRightEdge) / 2;
  int by = event.key == kNavDown ? 1 : event.key == kNavUp ? -1 : 0;
  if (event.key == kNavTap && event.x >= CenterState::kLeftEdge && event.x < CenterState::kRightEdge && event.y >= 150)
    by = event.x < middle ? -1 : 1;
  if (by) options->set(kGtCenter, kGtKeys[(gt_view(*options) + by + kGtViews) % kGtViews]);
  return by != 0;
}

CenterView CenterState::view(const Options& options) {
  for (int i = 0; i < kViews; ++i)
    if (!strcmp(options.get(kCenter), kKeys[i])) return static_cast<CenterView>(i);
  return kRouteView;
}

CenterState::Result CenterState::choose(int to, Options* options) {
  open_ = false;
  if (to == view(*options)) return kTaken;
  options->set(kCenter, kKeys[to]);
  return kChosen;
}

CenterState::Result CenterState::move(const nbt::ui::NavEvent& event, uint64_t now_ms, Options* options) {
  using namespace nbt::ui;
  const int now = view(*options), next = (now + 1) % kViews, before = (now + kViews - 1) % kViews;
  if (!open_) {
    if (event.key == kNavDown) return choose(next, options);
    if (event.key == kNavUp) return choose(before, options);
    if (event.key != kNavTap || event.x < kLeftEdge || event.x >= kRightEdge) return kNotMine;
    const int third = (kRightEdge - kLeftEdge) / 3;
    const bool arrows = now != kBlankView && event.y >= kArrows;  // a blank middle shows none
    if (arrows && event.x < kLeftEdge + third) return choose(before, options);
    if (arrows && event.x >= kRightEdge - third) return choose(next, options);
    open_ = true;
    focus_ = now;
    since_ = now_ms;
    return kTaken;
  }
  since_ = now_ms;
  switch (event.key) {
    case kNavNext:
    case kNavRight:
    case kNavDown: focus_ = focus_ + 1 < kViews ? focus_ + 1 : focus_; return kTaken;
    case kNavPrev:
    case kNavLeft:
    case kNavUp: focus_ = focus_ > 0 ? focus_ - 1 : 0; return kTaken;
    case kNavSelect: return choose(focus_, options);
    case kNavTap: {
      const int along = event.x - kTileX;
      if (event.y >= kTileY && event.y < kTileY + kTileH && along >= 0 && along % kTileStep < kTileW &&
          along / kTileStep < kViews)
        return choose(along / kTileStep, options);
      open_ = false;
      return kTaken;
    }
    case kNavQuit: return kNotMine;
    default: open_ = false; return kTaken;
  }
}

}  // namespace supra
