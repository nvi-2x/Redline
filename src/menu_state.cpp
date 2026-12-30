// SPDX-License-Identifier: MPL-2.0
#include "menu_state.hpp"

#include <stdio.h>
#include <string.h>

namespace supra {

void MenuState::open() {
  open_ = true;
  editing_ = listing_ = false;
  focus_ = kFirstOption;
}

const char* MenuState::value(int i, const Options& options) const {
  if (i == kConfigure) {
    snprintf(count_, sizeof(count_), "%d of %d", options.shown_count(), static_cast<int>(kScreens));
    return count_;
  }
  if (i < kFirstOption || i >= kClose) return "";
  const Option option = static_cast<Option>(i - kFirstOption);
  const char* const value = editing_ && i == focus_ ? value_ : options.get(option);
  if (option == kFirstScreen && !(editing_ && i == focus_)) return Options::screen_name(options.opening());
  return option == kCarIs && !strcmp(value, "auto") ? options.found() : Options::name(option, value);
}

MenuState::Result MenuState::move_list(nbt::ui::NavKey key, Options* options) {
  switch (key) {
    case nbt::ui::kNavNext:
    case nbt::ui::kNavDown: check_ += check_ < kDone; return kNothing;
    case nbt::ui::kNavPrev:
    case nbt::ui::kNavUp: check_ -= check_ > 0; return kNothing;
    case nbt::ui::kNavOption: open_ = listing_ = false; return kNothing;
    case nbt::ui::kNavBack: listing_ = false; return kNothing;
    case nbt::ui::kNavSelect:
      if (check_ != kDone) return options->toggle(check_) ? kChanged : kNothing;
      listing_ = false;
      return kNothing;
    default: return kNothing;
  }
}

MenuState::Result MenuState::move(nbt::ui::NavKey key, Options* options) {
  if (listing_) return move_list(key, options);
  const Option option = static_cast<Option>(focus_ - kFirstOption);
  int by = 0;
  switch (key) {
    case nbt::ui::kNavNext: by = 1; break;
    case nbt::ui::kNavPrev: by = -1; break;
    // A tilt: up is more while a value is chosen, and the row above while not.
    case nbt::ui::kNavUp: by = editing_ ? 1 : -1; break;
    case nbt::ui::kNavDown: by = editing_ ? -1 : 1; break;
    case nbt::ui::kNavRight:
    case nbt::ui::kNavPageDown: by = editing_ ? 1 : focus_ < kRows ? kRows : 0; break;
    case nbt::ui::kNavLeft:
    case nbt::ui::kNavPageUp: by = editing_ ? -1 : focus_ >= kRows ? -kRows : 0; break;
    case nbt::ui::kNavOption:
      open_ = editing_ = false;
      return kNothing;
    case nbt::ui::kNavBack:
      if (!editing_) open_ = false;
      editing_ = false;
      return kNothing;
    case nbt::ui::kNavSelect:
      if (focus_ == kClose || focus_ == kReset) {
        open_ = false;
        return focus_ == kReset ? kResetPeaks : kNothing;
      }
      if (focus_ == kConfigure) {
        listing_ = true;
        check_ = 0;
        return kNothing;
      }
      if (!editing_) {
        snprintf(value_, sizeof(value_), "%s", options->get(option));
        if (option == kFirstScreen) options->step_opening(options->get(option), 0, value_);
        editing_ = true;
        return kNothing;
      }
      editing_ = false;
      if (!strcmp(value_, options->get(option))) return kNothing;
      options->set(option, value_);
      return kChanged;
    default:
      return kNothing;
  }
  if (editing_) {
    char next[sizeof(value_)];
    if (option == kFirstScreen) {
      options->step_opening(value_, by, next);  // not to a hidden one
    } else {
      Options::step(option, value_, by, next);
    }
    memcpy(value_, next, sizeof(value_));
  } else {
    focus_ += by;
    focus_ = focus_ < 0 ? 0 : focus_ >= kItems ? kItems - 1 : focus_;
  }
  return kNothing;
}

}  // namespace supra
