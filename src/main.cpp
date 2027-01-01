// SPDX-License-Identifier: MPL-2.0
/* Redline: live readings of a GR Supra, or a BMW with the same head unit, on
 * the iDrive screen, an NBT Manager application on the NBT App SDK. It reads iDrive's own car data and asks the
 * car's computers for more (reads only: control_units.hpp). Turning the knob
 * changes the screen, a push (or OPTION) opens the settings (menu.hpp), a long
 * BACK hold closes it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <new>

#include "nbt/app/car_data.hpp"
#include "nbt/app/car_profile.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/ui/window.hpp"
#include "car.hpp"
#include "control_units.hpp"
#include "menu.hpp"
#include "options.hpp"
#include "readings.hpp"
#include "screen.hpp"

namespace {

const unsigned kFrameMs = 50, kSlideMs = 16, kReadMs = 100, kReportMs = 10000;

struct Config {
  supra::Look look;
  supra::Page page;  // the one it opens with
  bool demo;
};

/* A setting's whole number, or `fallback` outside `low` to `high`. */
int number(const char* text, int low, int high, int fallback) {
  const int value = atoi(text);
  return value < low || value > high ? fallback : value;
}

/* What the car told about itself. */
struct Found {
  const supra::Model* model;  // by its model code
  bool transfer_case, diesel;
  bool named;                 // the car has a model code
  int cylinders;              // iDrive's number, 0 until it tells it
};

/* The model in force: the driver's choice over the one found. */
const supra::Model& model_now(const supra::Options& options, const Found& found) {
  const supra::Choice* const choice = supra::choice_of(options.get(supra::kCarIs));
  return choice ? supra::variant_of(supra::model_of(choice->code), choice->cylinders) : *found.model;
}

Config read_config(supra::Options& options, const Found& found) {
  Config config;
  const supra::Model& model = model_now(options, found);
  // Another car than this one, chosen to see it: with its own engine, and
  // nothing of what this one's computers told.
  const supra::Choice* const choice = supra::choice_of(options.get(supra::kCarIs));
  const bool other = choice && found.named && strcmp(model.code, found.model->code) != 0;
  const bool diesel = found.diesel && !other;
  const int cylinders = choice ? choice->cylinders : 0;
  options.car_standard(supra::kShiftRpm, diesel ? supra::kDieselShift : model.shift);
  options.car_standard(supra::kRedline, diesel ? supra::kDieselRedline : model.redline);
  options.car_standard(supra::kTirePsi, model.tyre_psi);
  const char* drive = options.get(supra::kDriveIs);
  config.look.car = supra::look_of(model, !strcmp(drive, "rear")  ? supra::kDriveRear
                                          : !strcmp(drive, "all") ? supra::kDriveAll
                                                                  : supra::kDriveAuto,
                                   found.transfer_case && !other, cylinders);
  config.look.wheelbase = model.wheelbase;
  config.look.steering = model.steering;
  config.look.tank = static_cast<float>(model.tank);
  config.look.engine = supra::engine_of(model, config.look.car.cylinders, diesel);
  config.page = static_cast<supra::Page>(options.opening());
  config.look.units.mph = strcmp(options.get(supra::kSpeedIn), "kmh") != 0;
  config.look.units.metric = !strcmp(options.get(supra::kOtherUnits), "metric");
  config.look.second_speed = strcmp(options.get(supra::kSpeedToo), "off") != 0;
  config.look.shift = number(options.get(supra::kShiftRpm), 3000, 7900, 6500);
  config.look.redline = number(options.get(supra::kRedline), 3000, 7900, 7000);
  config.look.strobe = strcmp(options.get(supra::kShiftLight), "steady") != 0;
  const int psi = number(options.get(supra::kTirePsi), 20, 60, 38);
  config.look.tyre_bar = static_cast<float>(psi) * supra::kBarPerPsi;
  config.look.tyre_rear_bar = static_cast<float>(psi + supra::rear_psi_more(model)) * supra::kBarPerPsi;
  config.look.car_targets = supra::has_tyre_targets(model) && !options.chosen(supra::kTirePsi);
  config.look.drive_modes = supra::has_drive_modes(model);
  const char* tune = options.get(supra::kTune);
  config.look.tune = !strcmp(tune, "stage1")      ? supra::kStage1
                     : !strcmp(tune, "stage2")    ? supra::kStage2
                     : !strcmp(tune, "stage3")    ? supra::kStage3
                     : !strcmp(tune, "big_turbo") ? supra::kBigTurbo
                                                  : supra::kStock;
  config.look.peak_hp = number(options.get(supra::kPeakPower), 100, 2000, 0);
  config.look.boost_alert =
      static_cast<float>(number(options.get(supra::kBoostAlert), 10, 60, 0)) * supra::kBarPerPsi * 100.0f;
  config.look.center = supra::CenterState::view(options);
  config.look.gt_center = supra::gt_view(options);
  config.demo = !strcmp(options.get(supra::kSource), "demo");
  nbt::app::log_set_debug(!strcmp(options.get(supra::kDebugLog), "on"));
  return config;
}

/* The simulated lap is this car's. */
supra::DemoCar demo_car(const supra::Look& look) {
  const supra::DemoCar car = {look.engine,   look.tune,     look.peak_hp, look.redline,    look.wheelbase, look.steering, look.tank,
                              look.tyre_bar, look.tyre_rear_bar, look.car.across, look.car.front, look.car.rear};
  return car;
}

/* Whether peaks and curve seen under `a` say nothing under `b`. Another car
 * matters to the simulated lap only: real readings are always this car's. */
bool other_lap(const Config& a, const Config& b) {
  if (a.demo != b.demo || a.look.tune != b.look.tune) return true;
  return b.demo && (!(a.look.car == b.look.car) || a.look.engine.nm != b.look.engine.nm ||
                    a.look.engine.kw != b.look.engine.kw || a.look.peak_hp != b.look.peak_hp || a.look.redline != b.look.redline);
}

/* Says once in the log which readings this car gives, never their values. */
class Report {
 public:
  explicit Report(uint64_t start_ms) : start_(start_ms), missing_logged_(false) {
    memset(seen_, 0, sizeof(seen_));
  }
  void update(const supra::Readings& readings, uint64_t now_ms) {
    const bool late = !missing_logged_ && now_ms - start_ >= kReportMs;
    for (int i = 0; i < supra::kChannels; ++i) {
      const char* name = supra::channel_name(static_cast<supra::Channel>(i));
      if (readings.at[i].ok && !seen_[i]) {
        seen_[i] = true;
        nbt::app::log_info("reading %s: ok", name);
      } else if (late && !seen_[i]) {
        nbt::app::log_info("reading %s: none after 10 s", name);
      }
    }
    if (late) missing_logged_ = true;
  }

 private:
  uint64_t start_;
  bool missing_logged_;
  bool seen_[supra::kChannels];
};

/* The lamps, and in the log how iDrive counts them: that is not documented. */
class LampReader {
 public:
  LampReader() : first_dsc_(-1), lines_(0) {
    for (int i = 0; i < supra::Lamps::kRaw; ++i) last_[i] = -1;
  }
  void read(const nbt::app::CarData& car, supra::Lamps* out) {
    static const char* const kNames[supra::Lamps::kRaw] = {"turn signal", "high beam", "parking light", "traction control"};
    supra::read_lamps(car, out);
    if (first_dsc_ < 0) first_dsc_ = out->raw[3];
    supra::lamps_of(first_dsc_, out);
    for (int i = 0; i < supra::Lamps::kRaw; ++i) {
      if (out->raw[i] == last_[i] || lines_ >= 60) continue;
      last_[i] = out->raw[i];
      ++lines_;
      nbt::app::log_info("lamp %s: %d", kNames[i], last_[i]);
    }
  }

 private:
  int first_dsc_, last_[supra::Lamps::kRaw], lines_;
};

}  // namespace

int main(int argc, char** argv) {
  /* 1. The bridge: NBT Manager's descriptors, the launch mode, the settings. */
  nbt::app::log_init("supra-dash");
  nbt::app::Lifecycle lifecycle;
  const int started = lifecycle.init(argc, argv);
  if (started != 0) return started;
  nbt::app::log_install_crash_handlers();
  supra::Options options;
  options.manager(lifecycle.settings());
  options.load(lifecycle.data_dir());
  // CarPlay's configuration names the model; NBT_CARPLAY_INI: a test's.
  nbt::app::CarProfile profile;
  const bool named = nbt::app::read_car_profile(&profile, getenv("NBT_CARPLAY_INI"));
  Found found = {&supra::model_of(profile.model), false, false, named && profile.model[0], 0};
  const bool from_carplay = found.named;
  const supra::Choice* const last = from_carplay ? NULL : supra::choice_of(options.last_found());
  if (last) {
    found.model = &supra::variant_of(supra::model_of(last->code), last->cylinders);
    found.named = true;
  }
  options.car_found(found.named ? supra::model_name(*found.model) : "");
  Config config = read_config(options, found);
  nbt::app::log_info("car: %s, drawn as %s", !named ? "no profile" : profile.model[0] ? profile.model : "no model",
                     supra::body_name(config.look.car.body));
  if (last) nbt::app::log_info("car: %s, as found before", supra::model_name(*found.model));
  supra::MenuState menu;
  supra::CenterState center;
  supra::RouteReader route;
  supra::Guidance* const guidance = new (std::nothrow) supra::Guidance;  // too large for the stack
  if (!guidance) return 1;

  /* 2. The window on a user launch; a health check (after an install or an
   * update) has no screen and no input, and draws off screen. */
  nbt::app::log_stage("window");
  nbt::ui::Window window;
  nbt::ui::WindowConfig look = {"Redline", 0, 0, false, NULL, 0};
#ifndef __QNX__
  // The desktop's window in another panel's size, as "1440x540" (the car has its own).
  const char* const panel = getenv("NBT_TEST_PANEL");
  if (panel && sscanf(panel, "%dx%d", &look.width, &look.height) != 2) look.width = look.height = 0;
#endif
  if (!window.open(lifecycle, look)) return 1;

  /* 3. The first frame, also in a health check, so the check covers it. */
  supra::Screen screen;
  supra::Readings readings;
  memset(&readings, 0, sizeof(readings));
  supra::Page page = config.page;
  if (!screen.show(window, page, readings, config.look, "", menu, options, center, 0)) {
    nbt::app::log_info("the screen could not be drawn");
    return 1;
  }
  nbt::app::CarData car;
  const bool have_car = car.init();
  nbt::app::log_info("ready, %dx%d, caps %s, car data %s", window.width(), window.height(),
                     lifecycle.bridge_caps(), have_car ? "granted" : "not granted");
  nbt::app::log_info("shift %d, redline %d", config.look.shift, config.look.redline);
  bool learnt = false;  // something new about the car
  if (!lifecycle.send_ready()) return 1;
  supra::ControlUnits computers;
  if (lifecycle.is_user_mode() && !config.demo)
    nbt::app::log_info("car computers: %s", computers.start() ? "granted" : "not granted");
  if (lifecycle.is_user_mode() && !config.demo)
    nbt::app::log_info("turns: %s", guidance->start() ? "granted" : "not granted");
  bool turned = false, asked = false;
  int drive_mode = 0, mode_lines = 0;
  nbt::app::log_stage("running");

  /* 4. The loop: input, readings, the heartbeat with the status line and the
   * settings, the screen drawn where it changed, then a short sleep. */
  const uint64_t start = nbt::app::monotonic_ms();
  uint64_t read_at = 0;
  int given = 0;
  Report report(start);
  LampReader lamps;
  while (!lifecycle.stopping()) {
    const uint64_t now = nbt::app::monotonic_ms();
    window.poll(now);
    bool changed = false;  // a setting, here or in NBT Manager
    center.tick(now);
    for (nbt::ui::NavEvent event; window.next(now, &event);) {
      if (page == supra::kDailyTwo && !menu.is_open()) {
        if (event.key == nbt::ui::kNavTap) screen.to_page(window, &event.x, &event.y);
        const supra::CenterState::Result result = center.move(event, now, &options);
        if (result == supra::CenterState::kChosen) {
          config.look.center = supra::CenterState::view(options);
          nbt::app::log_info("middle view %d", config.look.center);
          if (!options.save(lifecycle.data_dir())) nbt::app::log_info("the settings could not be saved");
        }
        if (result != supra::CenterState::kNotMine) continue;
      }
      if (page == supra::kGt && !menu.is_open()) {
        if (event.key == nbt::ui::kNavTap) screen.to_page(window, &event.x, &event.y);
        if (supra::gt_move(event, &options)) {
          config.look.gt_center = supra::gt_view(options);
          nbt::app::log_info("gt view %d", config.look.gt_center);
          if (!options.save(lifecycle.data_dir())) nbt::app::log_info("the settings could not be saved");
          continue;
        }
      }
      if (event.key == nbt::ui::kNavQuit) {
        nbt::app::log_info("BACK held: closing");
        lifecycle.request_stop();
      } else if (menu.is_open()) {
        const supra::MenuState::Result result = menu.move(event.key, &options);
        if (result == supra::MenuState::kResetPeaks) {
          screen.reset_peaks();
          nbt::app::log_info("peaks cleared");
        }
        if (result == supra::MenuState::kChanged) {
          changed = true;
          if (!options.save(lifecycle.data_dir())) nbt::app::log_info("the settings could not be saved");
        }
        if (!menu.is_open()) nbt::app::log_info("settings page closed");
      } else if (event.key == nbt::ui::kNavNext || event.key == nbt::ui::kNavRight ||
                 event.key == nbt::ui::kNavPageDown) {
        page = static_cast<supra::Page>(options.next_shown(page, 1));
        nbt::app::log_info("screen %d", page);
      } else if (event.key == nbt::ui::kNavPrev || event.key == nbt::ui::kNavLeft ||
                 event.key == nbt::ui::kNavPageUp) {
        page = static_cast<supra::Page>(options.next_shown(page, -1));
        nbt::app::log_info("screen %d", page);
      } else if (event.key == nbt::ui::kNavSelect || event.key == nbt::ui::kNavOption) {
        menu.open();
        nbt::app::log_info("settings page");
      }
    }

    if (config.demo) {
      supra::read_demo(now - start, demo_car(config.look), &readings);
      supra::demo_turn(now - start, config.look.units.metric, &readings.turn);
    } else if (now - read_at >= kReadMs) {
      read_at = now;
      memset(&readings, 0, sizeof(readings));
      computers.want_wheels(page == supra::kTrackDay || page == supra::kGt);
      computers.want_pedal(page == supra::kGt);
      given = have_car ? supra::read_car(car, &readings) : 0;
      if (have_car) lamps.read(car, &readings.lamps);
      if (have_car && !found.cylinders && (found.cylinders = supra::read_cylinders(car)) > 0) {
        nbt::app::log_info("engine: %d cylinders", found.cylinders);
        const supra::Model& variant = supra::variant_of(*found.model, found.cylinders);
        if (found.named && &variant != found.model) {
          found.model = &variant;
          options.car_found(supra::model_name(variant));
          nbt::app::log_info("car: %s", supra::model_name(variant));
          learnt = true;
        }
      }
      computers.want_car_model(!from_carplay || !strcmp(found.model->code, "G30"));
      const supra::Model* const told = computers.car_model();
      if (told && !asked) {
        asked = true;
        const supra::Model& model = supra::variant_of(*told, found.cylinders);
        nbt::app::log_info("car: %s, from its model code", supra::model_name(model));
        learnt = learnt || !found.named || &model != found.model;
        found.model = &model;
        found.named = true;
        options.car_found(supra::model_name(model));
        if (!from_carplay && options.remember_found(supra::choice_key(model)) && !options.save(lifecycle.data_dir()))
          nbt::app::log_info("the settings could not be saved");
      }
      // Its numbers are not documented: a new one is worth knowing.
      const supra::Reading& mode = readings.at[supra::kDriveMode];
      if (mode.ok && static_cast<int>(mode.value) != drive_mode && mode_lines < 30) {
        drive_mode = static_cast<int>(mode.value);
        ++mode_lines;
        nbt::app::log_info("drive mode: %d", drive_mode);
      }
      if (have_car && (page == supra::kDailyTwo || page == supra::kGt))
        route.read(car, readings.at[supra::kSpeed].ok ? readings.at[supra::kSpeed].value : -1, now, &readings.route);
      if (guidance->started()) {
        guidance->read(&readings.turn);
        if (!turned && guidance->messages()) {
          turned = true;
          nbt::app::log_info("turns: iDrive guides the cluster");
        }
      }
      const char kind = (found.named ? *found.model : model_now(options, found)).drive;
      computers.want_transfer_case(kind != 'r');
      if (computers.transfer_case() && !found.transfer_case) {
        nbt::app::log_info("car: xDrive");
        found.transfer_case = learnt = true;
      }
      if (computers.diesel() && !found.diesel) {
        nbt::app::log_info("car: diesel");
        found.diesel = learnt = true;
      }
      given += computers.read(now, &readings);
      supra::add_power(&readings);
      if (lifecycle.is_user_mode()) report.update(readings, now);
    }
    const char* note = config.demo ? "DEMO" : !have_car ? "NO ACCESS" : given ? "" : "WAITING";

    bool theirs = false;
    lifecycle.tick(now, config.demo ? "Demo" : given ? "Car data" : "No car data", &theirs);
    if (theirs) options.manager(lifecycle.settings());
    if (learnt) {
      learnt = false;
      const Config before = config;
      config = read_config(options, found);
      if (other_lap(before, config)) screen.reset_peaks();
    }
    if (theirs || changed) {
      const Config before = config;
      config = read_config(options, found);
      if (theirs && config.page != before.page) page = config.page;
      if (!options.shown(page)) page = static_cast<supra::Page>(options.next_shown(page, 1));
      if (other_lap(before, config)) screen.reset_peaks();  // no demo peak among the car's
      if (!config.demo && lifecycle.is_user_mode()) (void)computers.start(), (void)guidance->start();
      read_at = 0;  // no demo value stays on the screen
      if (!config.demo) memset(&readings, 0, sizeof(readings));
      nbt::app::log_info("settings changed, drawn as %s", supra::body_name(config.look.car.body));
      continue;
    }
    (void)lifecycle.consume_show_requested(); /* always on screen */

    if (!screen.show(window, page, readings, config.look, note, menu, options, center, now)) return 1;
    window.wait(screen.moving() ? kSlideMs : kFrameMs);
  }

  delete guidance;
  /* 5. A clean end: status 0 when asked to stop. */
  nbt::app::log_stage("closing");
  computers.stop();
  screen.release();
  window.close();
  lifecycle.close_fds();
  return 0;
}
