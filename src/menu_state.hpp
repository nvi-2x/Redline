// SPDX-License-Identifier: MPL-2.0
/* The settings page without its picture (menu.hpp). */
#ifndef SUPRA_DASH_MENU_STATE_HPP
#define SUPRA_DASH_MENU_STATE_HPP

#include "nbt/ui/nav.hpp"
#include "options.hpp"

namespace supra {

/* Where the driver is. No drawing. */
class MenuState {
 public:
  enum {
    kReset = 0, kConfigure, kFirstOption, kClose = kFirstOption + kOnPage, kItems, kRows = (kItems + 1) / 2,
    kDone = kScreens, kChecks  // the checklist's rows: the screens, then "Done"
  };
  enum Result { kNothing, kResetPeaks, kChanged };
  MenuState() : open_(false), editing_(false), listing_(false), focus_(kFirstOption), check_(0) { value_[0] = '\0'; }

  void open();
  /* One move; kChanged: `options` has a new value. */
  Result move(nbt::ui::NavKey key, Options* options);
  bool is_open() const { return open_; }
  bool editing() const { return editing_; }
  int focus() const { return focus_; }
  bool listing() const { return listing_; }  // the checklist is open
  int check() const { return check_; }       // its row in focus
  /* What item `i` shows: the value being chosen, else the one in force. */
  const char* value(int i, const Options& options) const;

 private:
  Result move_list(nbt::ui::NavKey key, Options* options);
  bool open_, editing_, listing_;
  int focus_, check_;
  char value_[Options::kValueMax + 1];
  mutable char count_[16];  // "4 of 5"
};

}  // namespace supra

#endif  // SUPRA_DASH_MENU_STATE_HPP
