// SPDX-License-Identifier: MPL-2.0
/* The settings page, worked with the iDrive knob: turn to an item, push, turn
 * to its value, push. BACK leaves a value as it was, then the page. "Configure
 * screens" opens a page of its own, a checklist of the gauge screens. */
#ifndef SUPRA_DASH_MENU_HPP
#define SUPRA_DASH_MENU_HPP

#include "menu_state.hpp"
#include "widgets.hpp"

namespace supra {

/* Its picture: two columns over the whole screen, or the checklist. */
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
  struct Check {
    lv_obj_t *row, *box, *tick;
    Text name, value;
  };
  void update_list(const MenuState& state, const Options& options);
  lv_obj_t *root_, *list_;
  bool shown_;
  Check checks_[MenuState::kChecks];
  Row rows_[MenuState::kItems];
  Text hint_;
};

}  // namespace supra

#endif  // SUPRA_DASH_MENU_HPP
