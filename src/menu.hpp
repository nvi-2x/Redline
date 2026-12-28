// SPDX-License-Identifier: MPL-2.0
/* The settings page, worked with the iDrive knob: turn to an item, push, turn
 * to its value, push. BACK leaves a value as it was, then the page. */
#ifndef SUPRA_DASH_MENU_HPP
#define SUPRA_DASH_MENU_HPP

#include "nbt/ui/nav.hpp"
#include "options.hpp"
#include "widgets.hpp"

namespace supra {

/* Where the driver is. No drawing. */
class MenuState {
 public:
  enum { kReset = 0, kFirstOption = 1, kClose = kFirstOption + kOnPage, kItems = kClose + 1, kRows = kItems / 2 };
  enum Result { kNothing, kResetPeaks, kChanged };
  MenuState() : open_(false), editing_(false), focus_(kFirstOption) { value_[0] = '\0'; }

  void open();
  /* One move; kChanged: `options` has a new value. */
  Result move(nbt::ui::NavKey key, Options* options);
  bool is_open() const { return open_; }
  bool editing() const { return editing_; }
  int focus() const { return focus_; }
  /* What item `i` shows: the value being chosen, else the one in force. */
  const char* value(int i, const Options& options) const;

 private:
  bool open_, editing_;
  int focus_;
  char value_[Options::kValueMax + 1];
};

/* Its picture: two columns over the whole screen. */
class MenuView {
 public:
  MenuView() : root_(NULL) {}
  void build(lv_obj_t* parent, int w, int h);
  void update(const MenuState& state, const Options& options);
  void hide();

 private:
  struct Row {
    lv_obj_t* box;
    Text label, value;
    int look;  // 0 plain, 1 in focus, 2 being changed
  };
  lv_obj_t* root_;
  bool shown_;
  Row rows_[MenuState::kItems];
  Text hint_;
};

}  // namespace supra

#endif  // SUPRA_DASH_MENU_HPP
