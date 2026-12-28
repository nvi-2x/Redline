// SPDX-License-Identifier: MPL-2.0
/* The settings: NBT Manager's (release/package.args) and, over them, what was
 * chosen on the settings page here. An application cannot change NBT
 * Manager's own, so ours are kept in a file; of the two the newer change
 * counts: a value of ours goes once NBT Manager's differs from the one it was
 * chosen over. */
#ifndef SUPRA_DASH_OPTIONS_HPP
#define SUPRA_DASH_OPTIONS_HPP

#include <stddef.h>

#include "nbt/app/settings.hpp"

namespace supra {

enum Option {
  kShiftRpm, kRedline, kShiftLight, kTune, kBoostAlert, kTirePsi,
  kSpeedIn, kSpeedToo, kOtherUnits, kFirstScreen, kCarIs, kDriveIs, kSource, kDebugLog,
  kOnPage,  // those before it are on the settings page
  kCenter = kOnPage,  // what the second daily screen's middle shows
  kOptions
};

class Options {
 public:
  enum { kValueMax = nbt::app::kSettingValueMax, kFileMax = 860 };
  Options();

  /* NBT Manager's values, at the start and whenever they change. */
  void manager(const nbt::app::Settings& settings);
  /* What `option` is on this car while nobody has chosen another. */
  void car_standard(Option option, int value);
  /* What "automatic" found, for the settings page: the model's code or "". */
  void car_found(const char* code);
  const char* get(Option option) const;
  void set(Option option, const char* value);

  /* Our values as the file's text; its length. A text that is not ours
   * changes nothing; a line that is not is left out. */
  size_t write(char* out, size_t size) const;
  void parse(const char* text);
  /* The same in `folder` (NBT_DATA_DIR); false when it cannot. */
  bool save(const char* folder) const;
  void load(const char* folder);

  static const char* label(Option option);
  /* `value` in words. */
  static const char* name(Option option, const char* value);
  const char* found() const { return found_; }  // "Auto (J29)"
  static bool valid(Option option, const char* value);
  /* The choice `by` places from `value` (at an end: that end), in `out`. */
  static void step(Option option, const char* value, int by, char out[kValueMax + 1]);

 private:
  void drop_old();
  char found_[20];
  const char* base(int i) const;  // without ours
  char manager_[kOptions][kValueMax + 1];
  char car_[kOptions][kValueMax + 1];   // "": as the package says
  char ours_[kOptions][kValueMax + 1];  // "": none
  char over_[kOptions][kValueMax + 1];  // NBT Manager's when ours was chosen
};

}  // namespace supra

#endif  // SUPRA_DASH_OPTIONS_HPP
