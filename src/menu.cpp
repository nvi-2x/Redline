// SPDX-License-Identifier: MPL-2.0
#include "menu.hpp"

#include <stdio.h>
#include <string.h>

namespace supra {

void MenuState::open() {
  open_ = true;
  editing_ = false;
  focus_ = kFirstOption;
}

const char* MenuState::value(int i, const Options& options) const {
  if (i < kFirstOption || i >= kClose) return "";
  const Option option = static_cast<Option>(i - kFirstOption);
  const char* const value = editing_ && i == focus_ ? value_ : options.get(option);
  return option == kCarIs && !strcmp(value, "auto") ? options.found() : Options::name(option, value);
}

MenuState::Result MenuState::move(nbt::ui::NavKey key, Options* options) {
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
      if (!editing_) {
        snprintf(value_, sizeof(value_), "%s", options->get(option));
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
    Options::step(option, value_, by, next);
    memcpy(value_, next, sizeof(value_));
  } else {
    focus_ += by;
    focus_ = focus_ < 0 ? 0 : focus_ >= kItems ? kItems - 1 : focus_;
  }
  return kNothing;
}

void MenuView::build(lv_obj_t* parent, int w, int h) {
  root_ = make_box(parent, 0, 0, w, h, kPage, 0);
  lv_obj_center(root_);
  lv_obj_set_hidden(root_, true);
  shown_ = false;
  put(root_, kMedium, kText, "Settings", kLeft, 36, 24);
  hint_ = put(root_, kTiny, kMuted, "", kRight, w - 36, 29);
  for (int i = 0; i < MenuState::kItems; ++i) {
    const int column = i / MenuState::kRows, row = i % MenuState::kRows;
    Row& r = rows_[i];
    r.box = make_box(root_, 16 + column * 632, 60 + row * 52, 616, 45, kCard, 13);
    lv_obj_set_style_outline_width(r.box, 2, 0);
    lv_obj_set_style_outline_color(r.box, lv_color_hex(kBlue), 0);
    lv_obj_set_style_outline_opa(r.box, LV_OPA_TRANSP, 0);
    const char* const label = i == MenuState::kReset   ? "Clear peaks and graph"
                              : i == MenuState::kClose ? "Back to the gauges"
                                                       : Options::label(static_cast<Option>(i - MenuState::kFirstOption));
    r.label = put(r.box, kSmall, kText, label, kLeft, 20, 15);
    r.value = put(r.box, kSmall, kMuted, "", kRight, 596, 15);
    r.look = 0;
  }
}

void MenuView::hide() {
  if (root_ && shown_) lv_obj_set_hidden(root_, true);
  shown_ = false;
}

void MenuView::update(const MenuState& state, const Options& options) {
  for (int i = 0; i < MenuState::kItems; ++i) {
    Row& r = rows_[i];
    const int look = i != state.focus() ? 0 : state.editing() ? 2 : 1;
    char text[24];
    snprintf(text, sizeof(text), look == 2 ? "<  %s  >" : "%s", state.value(i, options));
    set_text(r.value, text);
    set_color(r.value, look == 2 ? kBlue : look == 1 ? kText : kMuted);
    if (look == r.look) continue;
    r.look = look;
    lv_obj_set_style_bg_color(r.box, lv_color_hex(look == 2 ? 0x12304a : look ? kEdge : kCard), 0);
    lv_obj_set_style_outline_opa(r.box, look ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  }
  // Two short texts: a Text holds 23 characters.
  if (hint_.color != (state.editing() ? kText : kMuted) || !shown_) {
    set_color(hint_, state.editing() ? kText : kMuted);
    lv_label_set_text(hint_.label, state.editing() ? "Turn: change     Push: save     BACK: cancel"
                                                   : "Turn: choose     Push: open     BACK: close");
  }
  if (!shown_) lv_obj_set_hidden(root_, false);
  shown_ = true;
}

}  // namespace supra
