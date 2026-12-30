// SPDX-License-Identifier: MPL-2.0
#include "menu.hpp"

#include <stdio.h>
#include <string.h>

namespace supra {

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
    r.box = make_box(root_, 16 + column * 632, 58 + row * 46, 616, 40, kCard, 12);
    lv_obj_set_style_outline_width(r.box, 2, 0);
    lv_obj_set_style_outline_color(r.box, lv_color_hex(kBlue), 0);
    lv_obj_set_style_outline_opa(r.box, LV_OPA_TRANSP, 0);
    const char* const label = i == MenuState::kReset   ? "Clear peaks and graph"
                              : i == MenuState::kConfigure ? "Configure screens"
                              : i == MenuState::kClose ? "Back to the gauges"
                                                       : Options::label(static_cast<Option>(i - MenuState::kFirstOption));
    r.label = put(r.box, kSmall, kText, label, kLeft, 20, 13);
    r.value = put(r.box, kSmall, kMuted, "", kRight, 596, 13);
    r.look = 0;
  }
  // The checklist: over the page, with the same title line.
  static const lv_point_precise_t kTick[] = {{0, 7}, {6, 13}, {17, 0}};
  list_ = make_box(root_, 0, 0, w, h, kPage, 0);
  lv_obj_set_hidden(list_, true);
  put(list_, kMedium, kText, "Configure screens", kLeft, 36, 24);
  const Text hint = put(list_, kTiny, kMuted, "", kRight, w - 36, 29);
  lv_label_set_text(hint.label, "Turn: choose     Push: show or hide     BACK: settings");  // longer than a Text holds
  // More screens than now: lower rows, down to the box's own height.
  const int room = (h - 72) / MenuState::kChecks, pitch = room < 68 ? room : 68, high = pitch - 10;
  static_assert((480 - 72) / MenuState::kChecks >= 40, "the checklist needs a second column");
  for (int i = 0; i < MenuState::kChecks; ++i) {
    Check& c = checks_[i];
    c.row = make_box(list_, 16, 64 + i * pitch, w - 32, high, kCard, 14);
    lv_obj_set_style_outline_width(c.row, 2, 0);
    lv_obj_set_style_outline_color(c.row, lv_color_hex(kBlue), 0);
    const bool done = i == MenuState::kDone;
    c.name = put(c.row, kMedium, kText, done ? "Done" : Options::screen_name(i), kLeft, done ? 24 : 76, (high - 18) / 2);
    c.value = put(c.row, kSmall, kMuted, "", kRight, w - 32 - 24, (high - 14) / 2);
    c.box = c.tick = NULL;
    if (done) continue;
    c.box = make_box(c.row, 24, (high - 30) / 2, 30, 30, kBlue, 8);
    lv_obj_set_style_border_width(c.box, 2, 0);
    c.tick = lv_line_create(c.row);
    lv_line_set_points(c.tick, kTick, 3);
    lv_obj_set_pos(c.tick, 30, (high - 30) / 2 + 8);
    lv_obj_set_style_line_width(c.tick, 4, 0);
    lv_obj_set_style_line_rounded(c.tick, true, 0);
    lv_obj_set_style_line_color(c.tick, lv_color_hex(kPage), 0);
  }
}

void MenuView::update_list(const MenuState& state, const Options& options) {
  for (int i = 0; i < MenuState::kChecks; ++i) {
    Check& c = checks_[i];
    const bool focus = i == state.check(), on = c.box && options.shown(i);
    lv_obj_set_style_bg_color(c.row, lv_color_hex(focus ? kEdge : kCard), 0);
    lv_obj_set_style_outline_opa(c.row, focus ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (!c.box) continue;
    lv_obj_set_style_bg_opa(c.box, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(c.box, lv_color_hex(on ? kBlue : kMuted), 0);
    lv_obj_set_hidden(c.tick, !on);
    set_color(c.name, on ? kText : kMuted);
    set_text(c.value, !on ? "Hidden" : options.shown_count() == 1 ? "One must stay" : "");
  }
}

void MenuView::hide() {
  if (root_ && shown_) lv_obj_set_hidden(root_, true);
  shown_ = false;
}

void MenuView::update(const MenuState& state, const Options& options) {
  lv_obj_set_hidden(list_, !state.listing());
  if (state.listing()) update_list(state, options);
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
