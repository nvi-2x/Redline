// SPDX-License-Identifier: MPL-2.0
/* The settings: NBT Manager's (release/package.args) and, over them, what was
 * chosen on the settings page here. An application cannot change NBT
 * Manager's own, so ours are kept in a file; of the two the newer change
 * counts: a value of ours goes once NBT Manager's differs from the one it was
 * chosen over.
 *
 * Each tune is a profile: the shift point, the redline, the peak power and the
 * boost alert chosen while it was in force come back with it. */
#ifndef SUPRA_DASH_OPTIONS_HPP
#define SUPRA_DASH_OPTIONS_HPP

#include <stddef.h>

#include "nbt/app/settings.hpp"

namespace supra {

/* The gauge screens, in the knob's order. A new one goes at the end (the
 * driver's hidden ones are kept by place) and into kFirstScreen's choices in
 * options.cpp; the checklist "Configure screens" then has it, ticked. A unit
 * test fails when its name is missing. */
enum Page { kDaily, kDailyTwo, kSport, kSportPlus, kTrackDay, kGt, kPages };
enum { kScreens = kPages };

enum Option {
  kShiftRpm, kRedline, kShiftLight, kTune, kPeakPower, kBoostAlert, kTirePsi,
  kSpeedIn, kSpeedToo, kOtherUnits, kFirstScreen, kCarIs, kDriveIs, kSource, kDebugLog,
  kOnPage,  // those before it are on the settings page
  kCenter = kOnPage,  // what the second daily screen's middle shows
  kGtCenter,  // the GT screen's
  kHidden,  // the screens the driver took away: a bit each, so that a new screen is there
  kOptions
};

class Options {
 public:
  enum { kValueMax = nbt::app::kSettingValueMax, kFileMax = 1200 };
  Options();

  /* NBT Manager's values, at the start and whenever they change. */
  void manager(const nbt::app::Settings& settings);
  /* What `option` is on this car while nobody has chosen another. */
  void car_standard(Option option, int value);
  /* What "automatic" found, for the settings page: the model's name or "". */
  void car_found(const char* name);
  const char* get(Option option) const;
  void set(Option option, const char* value);
  /* The car found the last time (car.hpp, choice_key()), so that the next start
   * draws it at once; "": none. True when that is news, to be saved. */
  const char* last_found() const { return last_found_; }
  bool remember_found(const char* key);
  /* Somebody chose it, here or in NBT Manager: it is not just the car's standard. */
  bool chosen(Option option) const;

  /* Our values as the file's text; its length. A text that is not ours
   * changes nothing; a line that is not is left out. */
  size_t write(char* out, size_t size) const;
  void parse(const char* text);
  /* The same in `folder` (NBT_DATA_DIR); false when it cannot. */
  bool save(const char* folder) const;
  void load(const char* folder);

  /* Which gauge screens the knob goes through; one always stays. */
  bool shown(int screen) const;
  int shown_count() const;
  /* False, and nothing changed, for the last one shown. */
  bool toggle(int screen);
  /* The next one shown, `by` 1 or -1 round the circle; `from` when alone. */
  int next_shown(int from, int by) const;
  /* The opening screen, or the next one shown when that is hidden. */
  int opening() const;
  static const char* screen_name(int screen);
  /* How many opening screens can be chosen: as many as there are screens. */
  static int screens_named();
  /* The opening screen's choice `by` places from `value`, hidden ones left out. */
  void step_opening(const char* value, int by, char out[kValueMax + 1]) const;

  static const char* label(Option option);
  /* `value` in words. */
  static const char* name(Option option, const char* value);
  const char* found() const { return found_; }  // "Auto (J29)"
  static bool valid(Option option, const char* value);
  /* The choice `by` places from `value` (at an end: that end), in `out`. */
  static void step(Option option, const char* value, int by, char out[kValueMax + 1]);

 private:
  void drop_old();
  /* The values of the tune now in force, those of the one before put away. */
  void follow_tune();
  enum { kProfiles = 5, kKept = 4 };  // the tunes; what each keeps (kProfile in options.cpp)
  int tune_;  // whose values `ours_` holds
  char kept_[kProfiles][kKept][kValueMax + 1];  // "": none; of `tune_` out of date
  char found_[20], last_found_[kValueMax + 1];
  const char* base(int i) const;  // without ours
  char manager_[kOptions][kValueMax + 1];
  char car_[kOptions][kValueMax + 1];   // "": as the package says
  char ours_[kOptions][kValueMax + 1];  // "": none
  char over_[kOptions][kValueMax + 1];  // NBT Manager's when ours was chosen
};

}  // namespace supra

#endif  // SUPRA_DASH_OPTIONS_HPP
