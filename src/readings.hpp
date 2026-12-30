// SPDX-License-Identifier: MPL-2.0
/* What Redline shows, read from iDrive's own car data (control_units.hpp
 * adds what only the car's computers know) or, in demo mode, simulated. No
 * drawing here. */
#ifndef SUPRA_DASH_READINGS_HPP
#define SUPRA_DASH_READINGS_HPP

#include <stddef.h>
#include <stdint.h>

#include "nbt/app/car_data.hpp"
#include "guidance.hpp"
#include "route.hpp"

namespace supra {

/* Metric (not yet checked in a car). Four wheels: front left, front right,
 * rear left, rear right. */
enum Channel {
  // iDrive's car data.
  kRpm,           // 1/min
  kSpeed,         // km/h
  kCoolant,       // degrees C
  kOil,           // degrees C
  kFuel,          // litres
  kRange,         // km
  kOutside,       // degrees C
  kGear,          // 1.., 0 neutral, -1 reverse, -2 park
  kLateral,       // m/s2
  kLongitudinal,  // m/s2, braking negative
  kSteering,      // the steering wheel, degrees
  kDriveMode,     // the driving experience switch, iDrive's number: drive_mode_name()
  kTorque,        // Nm, as the engine computer works it out; the computers give it too
  // The car's computers.
  kBoost,          // kPa above the outside air
  kPower,          // kW, worked out from torque and rpm (add_power)
  kGearbox,        // the gearbox's oil, degrees C
  kIntake,         // intake air, degrees C
  kCharge,         // the air behind the turbo's cooler, degrees C
  kFrontTorque,    // what xDrive's clutch sends to the front wheels, Nm at the wheels
  kXdriveOn,       // 1, or 0 while it is switched off
  kPedal,          // the accelerator, %
  kLever,          // how the gearbox shifts: kLeverDrive...
  kWheel,          // km/h, four
  kTyre = kWheel + 4,      // bar, four
  kTyreTemp = kTyre + 4,   // the air in the tyre, degrees C, four
  kTyreTarget = kTyreTemp + 4,  // what the car itself wants it to have, bar, four
  kChannels = kTyreTarget + 4
};
const int kCarDataChannels = kTorque + 1;
enum { kLeverDrive = 1, kLeverSport, kLeverManual };  // kLever

struct Reading {
  bool ok;  // false: the car gives none; shown as "--", never as a number
  float value;
};

/* The cluster's lamps that iDrive tells. Its numbers are not documented:
 * lamps_of() says how each is taken, and main logs every change of them. */
struct Lamps {
  bool left, right;  // turn signals
  enum Lights { kLightsUnknown, kLightsOff, kLightsLow, kLightsHigh } lights;
  enum Traction { kTractionUnknown, kTractionOn, kTractionOff } traction;
  enum { kRaw = 4 };
  int raw[kRaw];  // turn signal, high beam, parking light, DSCActive; -1: none
};
/* `raw` into the lamps. `first_dsc`: DSCActive as first seen (-1: not yet):
 * every start switches the control on, so another value means it was changed. */
void lamps_of(int first_dsc, Lamps* lamps);

struct Readings {
  Reading at[kChannels];
  Lamps lamps;
  Route route;  // iDrive's own navigation, and the clock
  Turn turn;    // its next turn
};

/* The driver's choice: road speeds in mph or km/h; the rest imperial or metric. */
struct Units {
  bool mph, metric;
};

/* How far the car is tuned: only how far the gauges reach, never a limit. */
enum Tune { kStock, kStage1, kStage2, kStage3, kBigTurbo, kTunes };  // stage 3: hybrid turbos in the stock place
const float kBoostLow = -103.4f;  // the boost gauges' start, kPa: -15 psi
/* The engine as it left the factory: the gauges' size, never a limit.
 * `boost_step`: how many steps its boost gauge reaches further than the Supra's. */
struct Engine {
  int nm, kw, boost_step;
};
float boost_high(const Engine& engine, Tune tune);  // the boost gauges' end, kPa
/* What a tuned engine makes about: `peak_hp` where the driver told it (0: not),
 * its torque then in proportion; else a usual one for that tune. */
struct Peak {
  float nm, kw;
};
Peak peak_of(const Engine& engine, Tune tune, int peak_hp);
/* The top of the torque and power graph, in the units shown. */
int power_top(const Engine& engine, Tune tune, int peak_hp, Units units);

/* The number after "key": in iDrive's JSON text; false when there is none. */
bool json_number(const char* text, const char* key, double* out);

/* A driving mode as the car's own displays name it; NULL for a number nobody
 * has told yet. */
const char* drive_mode_name(int mode);

/* False for a number that means "not available" (iDrive passes on the bus's
 * highest one: 65535 rpm, 255 degrees) or that the car cannot have. */
bool plausible(Channel channel, double value);

/* iDrive's gear code (5 is first gear) as kGear; false when it is none. */
bool gear_of(int code, float* gear);

enum Level { kCold, kNormal, kCaution, kDanger };

/* A temperature's bar: `low` to `high`, ideal in between, too hot from
 * `danger`. Where the numbers come from: docs/limits.md. */
struct Band {
  float low, ideal_low, ideal_high, danger, high;
};
Band band_of(Channel channel);  // kCoolant, kOil, kGearbox, kIntake, kCharge
Level level_of(Channel channel, float value);  // those and kFuel; else kNormal
/* The air temperature to show: the charge air, which tells of a hot cooler; the
 * intake air where only that comes. */
Channel air_channel(const Readings& readings);
/* A tyre against the cold pressure it should have. */
Level tyre_level(float bar, float target_bar);
/* A wheel's slip, %. */
Level slip_level(float percent);

/* Each wheel's slip in %, against the other wheel on its side: the slower one
 * (a spinning wheel shows +), under braking the faster (a locking one shows
 * -). False without the four speeds. */
bool wheel_slip(const Readings& readings, float percent[4]);

/* Which wheels have lost their grip, by their speeds: spinning under power, or
 * nearly locked under hard braking, where ABS then works. Worked out from ten
 * readings a second: a short one is missed. False without the four speeds. */
struct Grip {
  bool spins[4], locks[4];
  bool any_spin, any_lock;
};
bool grip_of(const Readings& readings, Grip* out);

/* Shift lights as on a race car, not a rev counter: how many of kShiftSteps are
 * lit. None until kShiftFrom rpm before `limit`, all of them just before it;
 * from the limit on they flash (kShiftNow). */
enum { kShiftSteps = 10, kShiftFrom = 2000, kShiftNow = kShiftSteps + 1 };
int shift_steps(const Reading& rpm, int limit);

/* A tyre's colour by its temperature, without steps: blue, green at what suits
 * road and track on average, yellow, red (docs/limits.md). */
uint32_t tyre_heat_color(float celsius);

/* The front tyres' slip angle less the rear ones', degrees: above 0 the car
 * understeers, below it oversteers. ESTIMATED from steering, sideways
 * acceleration and speed (the single-track model); the car measures no slip
 * angle, and no wheel's own can be told. */
class Balance {
 public:
  Balance() : agreement_(0) {}
  /* `wheelbase` in m, `steering`: the steering wheel's degrees for one of the wheels'. */
  bool update(const Readings& readings, float wheelbase, float steering, float* degrees);

 private:
  float agreement_;  // whether steering and acceleration count left alike: learnt
};

/* The front axle's part of the torque, %: xDrive's own figure against what the
 * engine's torque makes at the wheels, worked out from rpm and speed. An
 * estimate; false while the engine pushes little, or when the clutch could
 * carry more than there is (the figure is then no share). */
bool front_share(const Readings& readings, float* percent);

const float kBarPerPsi = 0.0689476f;

/* A short name for the log. */
const char* channel_name(Channel channel);

/* The engine's cylinders as iDrive has them; 0 while it tells none. */
int read_cylinders(const nbt::app::CarData& car);

/* The latest value of every channel iDrive has; how many the car gave. */
int read_car(const nbt::app::CarData& car, Readings* out);

/* The lamps iDrive tells, before lamps_of(). */
void read_lamps(const nbt::app::CarData& car, Lamps* out);

/* Adds the power where torque and rpm are known. */
void add_power(Readings* out);

/* The car a simulated lap is driven with. */
struct DemoCar {
  Engine engine;
  Tune tune;
  int peak_hp;
  int redline;
  float wheelbase, steering, tank, tyre_bar, tyre_rear_bar;
  bool across, front, rear;  // as CarLook
};
/* A simulated lap in `car`, `now_ms` into it. */
void read_demo(uint64_t now_ms, const DemoCar& car, Readings* out);

/* `value` of `channel` in the units shown. */
float to_display(Channel channel, float value, Units units);
const char* unit_name(Channel channel, Units units);

/* "--" without a reading, else its number in the units shown. */
void format_reading(char* out, size_t size, Channel channel, const Reading& reading, Units units);

}  // namespace supra

#endif  // SUPRA_DASH_READINGS_HPP
