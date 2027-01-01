// SPDX-License-Identifier: MPL-2.0
#include "readings.hpp"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "power_curve.hpp"

namespace supra {

namespace {

/* The property and its JSON key for each channel, in Channel's order. The
 * names must match --bridge-cds in release/package.args; the formats are in
 * NBTFoundry/manager's docs/car-data-properties.tsv. `low` to `high` is what
 * counts as a reading. */
struct Source {
  const char* property;  // NULL: from the car's computers
  const char* key;
  const char* name;
  double low, high;
};

const Source kSources[kChannels] = {
    {"engine.RPMSpeed", "RPMSpeed", "rpm", 0, 12000},
    {"driving.speedActual", "speedActual", "speed", 0, 400},
    {"engine.temperature", "engine", "coolant", -60, 254},
    {"engine.temperature", "oil", "oil", -60, 254},
    {"sensors.fuel", "tanklevel", "fuel", 1, 150},  // 0 before the car gives one
    {"sensors.fuel", "range", "range", 1, 3000},
    {NULL, NULL, "outside", -39, 80},
    {"driving.gear", "gear", "gear", -2, 12},
    {"driving.acceleration", "lateral", "lateral g", -30, 30},
    {"driving.acceleration", "longitudinal", "longitudinal g", -30, 30},
    {"driving.steeringWheel", "angle", "steering", -1000, 1000},
    {"driving.mode35up", "mode", "drive mode", 1, 15},
    {NULL, NULL, "torque", -500, 2600},
    {NULL, NULL, "boost", -110, 400},
    {NULL, NULL, "power", -400, 1300},
    {NULL, NULL, "gearbox oil", -47, 200},
    {NULL, NULL, "intake air", -39, 200},
    {NULL, NULL, "charge air", -39, 200},
    {NULL, NULL, "front axle torque", -500, 5000},
    {NULL, NULL, "xDrive state", 0, 1},
    {NULL, NULL, "accelerator", 0, 100},
    {NULL, NULL, "gear lever", 1, 3},
    {NULL, NULL, "wheel speed FL", 0, 400},
    {NULL, NULL, "wheel speed FR", 0, 400},
    {NULL, NULL, "wheel speed RL", 0, 400},
    {NULL, NULL, "wheel speed RR", 0, 400},
    {NULL, NULL, "tyre pressure FL", 0.3, 6},
    {NULL, NULL, "tyre pressure FR", 0.3, 6},
    {NULL, NULL, "tyre pressure RL", 0.3, 6},
    {NULL, NULL, "tyre pressure RR", 0.3, 6},
    {NULL, NULL, "tyre temperature FL", -50, 126},
    {NULL, NULL, "tyre temperature FR", -50, 126},
    {NULL, NULL, "tyre temperature RL", -50, 126},
    {NULL, NULL, "tyre temperature RR", -50, 126},
    {NULL, NULL, "tyre target FL", 1, 5},
    {NULL, NULL, "tyre target FR", 1, 5},
    {NULL, NULL, "tyre target RL", 1, 5},
    {NULL, NULL, "tyre target RR", 1, 5},
};

void set(Readings* out, int channel, float value) {
  out->at[channel].ok = true;
  out->at[channel].value = value;
}

/* The four-wheel channels by their first. */
Channel kind(Channel channel) {
  if (channel == kFrontTorque) return kTorque;
  if (channel >= kTyreTarget) return kTyre;
  if (channel >= kTyreTemp) return kTyreTemp;
  if (channel >= kTyre) return kTyre;
  return channel >= kWheel ? kWheel : channel;
}

float ease(float x) {
  x = x < 0 ? 0 : x > 1 ? 1 : x;
  return x * x * (3 - 2 * x);
}

}  // namespace

bool json_number(const char* text, const char* key, double* out) {
  const size_t length = strlen(key);
  for (const char* p = strchr(text, '"'); p; p = strchr(p + 1, '"')) {
    if (strncmp(p + 1, key, length) != 0 || p[1 + length] != '"') continue;
    const char* v = p + 2 + length;
    while (*v == ' ') ++v;
    if (*v != ':') continue;
    ++v;
    char* end = NULL;
    const double number = strtod(v, &end);
    // A key whose value is an object ({"temperature":{...}}) is not a number.
    if (end == v) continue;
    if (isnan(number) || isinf(number)) return false;
    *out = number;
    return true;
  }
  return false;
}

bool plausible(Channel channel, double value) {
  // iDrive's torque before the car gives one, and the bus's "not available".
  if (channel == kTorque && (value == -1 || value == 1024)) return false;
  return value >= kSources[channel].low && value <= kSources[channel].high;
}

/* As a G30's owner matched them to the switch (docs/limits.md). */
const char* drive_mode_name(int mode) {
  switch (mode) {
    case 1: return "SPORT";
    case 2: return "SPORT+";
    case 3: return "SPORT IND";
    case 4: return "COMFORT";
    case 7: return "ECO PRO";
    case 9: return "ECO IND";
    default: return NULL;
  }
}

bool gear_of(int code, float* gear) {
  if (code >= 1 && code <= 3) {
    *gear = static_cast<float>(1 - code);
  } else if (code >= 5 && code <= 16) {
    *gear = static_cast<float>(code - 4);
  } else {
    return false;
  }
  return true;
}

namespace {
// The Supra's engine: the others' gauges are its, larger or smaller.
const float kSupraNm = 500, kSupraKw = 285;
}  // namespace

float boost_high(const Engine& engine, Tune tune) {
  static const float kHigh[3][kTunes] = {{138, 172.4f, 206.8f, 241.3f, 275.8f},      // 20, 25, 30, 35, 40 psi
                                         {172.4f, 206.8f, 275.8f, 275.8f, 344.7f},   // 25, 30, 40, 40, 50
                                         {206.8f, 275.8f, 344.7f, 344.7f, 413.7f}};  // 30, 40, 50, 50, 60
  return kHigh[engine.boost_step][tune];
}

Peak peak_of(const Engine& engine, Tune tune, int peak_hp) {
  // The Supra's: near what Toyota (stock) and tuners (stages 1 and 2) name; the
  // larger turbos are examples. Another engine's in proportion.
  static const float kPeakNm[kTunes] = {500, 650, 675, 780, 880}, kPeakKw[kTunes] = {285, 356, 373, 448, 522};
  const float nm = static_cast<float>(engine.nm), kw = static_cast<float>(engine.kw);
  Peak peak = {kPeakNm[tune] * nm / kSupraNm, kPeakKw[tune] * kw / kSupraKw};
  if (peak_hp > 0) {
    peak.kw = static_cast<float>(peak_hp) / 1.341022f;
    peak.nm = nm * peak.kw / kw;
  }
  return peak;
}

int power_top(const Engine& engine, Tune tune, int peak_hp, Units units) {
  if (peak_hp > 0) {
    const Peak peak = peak_of(engine, tune, peak_hp);
    const float most = fmaxf(to_display(kTorque, peak.nm, units), to_display(kPower, peak.kw, units));
    return static_cast<int>(ceilf(most * 1.1f / 100)) * 100;
  }
  static const int kImperial[kTunes] = {500, 600, 600, 800, 1000}, kMetric[kTunes] = {600, 800, 800, 1100, 1400};
  const float size = fmaxf(static_cast<float>(engine.nm) / kSupraNm, static_cast<float>(engine.kw) / kSupraKw);
  const float top = static_cast<float>(units.metric ? kMetric[tune] : kImperial[tune]) * size;
  return static_cast<int>(ceilf(top / 100 - 0.001f)) * 100;
}

Band band_of(Channel channel) {
  static const Band kCoolantBand = {40, 80, 110, 117, 130};
  static const Band kOilBand = {40, 80, 130, 148, 160};
  static const Band kGearboxBand = {30, 70, 100, 110, 130};
  static const Band kIntakeBand = {-10, -10, 50, 65, 80};
  static const Band kChargeBand = {-10, -10, 60, 75, 90};
  return channel == kCoolant ? kCoolantBand
         : channel == kOil   ? kOilBand
         : channel == kIntake ? kIntakeBand
         : channel == kCharge ? kChargeBand
                              : kGearboxBand;
}

Level level_of(Channel channel, float value) {
  if (channel == kFuel) return value <= 4 ? kDanger : value <= 8 ? kCaution : kNormal;
  if (channel != kCoolant && channel != kOil && channel != kGearbox && channel != kIntake && channel != kCharge)
    return kNormal;
  const Band band = band_of(channel);
  if (value >= band.danger) return kDanger;
  if (value > band.ideal_high) return kCaution;
  return value < band.ideal_low ? kCold : kNormal;
}

Channel air_channel(const Readings& readings) {
  return readings.at[kIntake].ok && !readings.at[kCharge].ok ? kIntake : kCharge;
}

Level tyre_level(float bar, float target_bar) {
  if (bar <= target_bar * 0.75f) return kDanger;
  return bar < target_bar * 0.9f || bar > target_bar * 1.25f ? kCaution : kNormal;
}

int shift_steps(const Reading& rpm, int limit) {
  if (!rpm.ok) return 0;
  const int over = static_cast<int>(rpm.value) - (limit - kShiftFrom);
  if (over < 0) return 0;
  return over >= kShiftFrom ? kShiftNow : 1 + over * kShiftSteps / kShiftFrom;
}

bool grip_of(const Readings& r, Grip* out) {
  memset(out, 0, sizeof(*out));
  float fast = 0, slow = 1000;
  for (int i = 0; i < 4; ++i) {
    if (!r.at[kWheel + i].ok) return false;
    fast = fmaxf(fast, r.at[kWheel + i].value);
    slow = fminf(slow, r.at[kWheel + i].value);
  }
  const float kLost = 8;  // %, more than a bend's inner wheel or a worn tyre makes
  const bool hard = r.at[kLongitudinal].ok && r.at[kLongitudinal].value < -3;
  float slip[4];
  if (!wheel_slip(r, slip)) return false;
  for (int i = 0; i < 4 && fast >= 10; ++i) {
    // Braking, against the fastest of all: both wheels of a side may lock.
    out->locks[i] = hard && (r.at[kWheel + i].value - fast) / fast * 100 <= -kLost;
    out->spins[i] = !hard && slip[i] >= kLost;
    out->any_lock = out->any_lock || out->locks[i];
    out->any_spin = out->any_spin || out->spins[i];
  }
  return true;
}

uint32_t tyre_heat_color(float celsius) {
  static const struct { float at; int r, g, b; } kStops[] = {
      {5, 0x3b, 0x9d, 0xff}, {65, 0x3d, 0xdc, 0x84}, {85, 0xff, 0xc2, 0x33}, {104, 0xff, 0x45, 0x3a}};
  int i = 0;
  while (i < 2 && celsius > kStops[i + 1].at) ++i;
  float part = (celsius - kStops[i].at) / (kStops[i + 1].at - kStops[i].at);
  part = part < 0 ? 0 : part > 1 ? 1 : part;
  const float r = static_cast<float>(kStops[i].r) + static_cast<float>(kStops[i + 1].r - kStops[i].r) * part,
              g = static_cast<float>(kStops[i].g) + static_cast<float>(kStops[i + 1].g - kStops[i].g) * part,
              b = static_cast<float>(kStops[i].b) + static_cast<float>(kStops[i + 1].b - kStops[i].b) * part;
  return static_cast<uint32_t>(r) << 16 | static_cast<uint32_t>(g) << 8 | static_cast<uint32_t>(b);
}

void lamps_of(int first_dsc, Lamps* lamps) {
  const int turn = lamps->raw[0], high = lamps->raw[1], parking = lamps->raw[2], dsc = lamps->raw[3];
  lamps->left = turn == 1 || turn == 3;  // 3: both
  lamps->right = turn == 2 || turn == 3;
  lamps->lights = high < 0 && parking < 0 ? Lamps::kLightsUnknown
                  : high == 1             ? Lamps::kLightsHigh
                  : parking == 1          ? Lamps::kLightsLow
                                          : Lamps::kLightsOff;
  lamps->traction = dsc < 0 || first_dsc < 0 ? Lamps::kTractionUnknown
                    : dsc == first_dsc       ? Lamps::kTractionOn
                                             : Lamps::kTractionOff;
}

void read_lamps(const nbt::app::CarData& car, Lamps* out) {
  static const struct { const char *property, *key; } kLamps[Lamps::kRaw] = {
      {"controls.turnSignal", "turnSignal"}, {"controls.lights", "brights"},
      {"controls.lights", "parking"}, {"driving.DSCActive", "DSCActive"}};
  for (int i = 0; i < Lamps::kRaw; ++i) {
    char text[201];
    double number = 0;
    const bool ok = car.read(kLamps[i].property, text, sizeof(text), NULL) && json_number(text, kLamps[i].key, &number) &&
                    number >= 0 && number < 255;
    out->raw[i] = ok ? static_cast<int>(number) : -1;
  }
}

Level slip_level(float percent) {
  const float size = fabsf(percent);
  return size >= 10 ? kDanger : size >= 4 ? kCaution : kNormal;
}

bool wheel_slip(const Readings& readings, float percent[4]) {
  for (int i = 0; i < 4; ++i)
    if (!readings.at[kWheel + i].ok) return false;
  const bool braking = readings.at[kLongitudinal].ok && readings.at[kLongitudinal].value < -1.5f;
  for (int i = 0; i < 4; ++i) {
    const float own = readings.at[kWheel + i].value, other = readings.at[kWheel + (i ^ 2)].value;
    const float reference = braking ? fmaxf(own, other) : fminf(own, other);
    percent[i] = reference >= 5 ? (own - reference) / reference * 100 : 0;
  }
  return true;
}

namespace {
/* The engine's torque at the wheels, Nm, by a tyre's usual radius (0.33 m). */
float wheel_torque(float nm, float rpm, float kmh) { return nm * rpm * 2 * 3.14159265f * 0.33f * 3.6f / (60 * kmh); }
}  // namespace

bool front_share(const Readings& readings, float* percent) {
  const Reading &on = readings.at[kXdriveOn], &front = readings.at[kFrontTorque];
  if (on.ok && on.value < 0.5f) {
    *percent = 0;
    return true;
  }
  const Reading &nm = readings.at[kTorque], &rpm = readings.at[kRpm], &speed = readings.at[kSpeed];
  if (!front.ok || !nm.ok || !rpm.ok || !speed.ok || nm.value < 30 || speed.value < 10) return false;
  const float share = front.value / wheel_torque(nm.value, rpm.value, speed.value) * 100;
  if (share > 100) return false;
  *percent = share < 0 ? 0 : share;
  return true;
}

bool Balance::update(const Readings& readings, float wheelbase, float steering, float* degrees) {
  const float kDegrees = 57.29578f;
  if (!readings.at[kSpeed].ok || !readings.at[kSteering].ok || !readings.at[kLateral].ok) return false;
  const float v = readings.at[kSpeed].value / 3.6f;
  if (v < 6) return false;  // too slow to tell
  const float steer = readings.at[kSteering].value / steering, side = readings.at[kLateral].value;
  // In gentle bends the car goes where it is steered: that tells whether both
  // count the same side as positive.
  if (fabsf(side) > 0.5f && fabsf(side) < 4) {
    agreement_ += steer * side > 0 ? 1.0f : -1.0f;
    agreement_ = agreement_ > 100 ? 100 : agreement_ < -100 ? -100 : agreement_;
  }
  if (fabsf(agreement_) < 10) return false;
  const float needed = wheelbase * side / (v * v) * kDegrees * (agreement_ > 0 ? 1.0f : -1.0f);
  // Signed by the bend, not by left or right.
  *degrees = (needed < 0 ? -1.0f : 1.0f) * (steer - needed);
  return true;
}

const char* channel_name(Channel channel) { return kSources[channel].name; }

int read_cylinders(const nbt::app::CarData& car) {
  char text[201];
  double number = 0;
  if (!car.read("engine.info", text, sizeof(text), NULL) || !json_number(text, "numberOfCylinders", &number)) return 0;
  return number >= 2 && number <= 16 ? static_cast<int>(number) : 0;
}

int read_car(const nbt::app::CarData& car, Readings* out) {
  int count = 0;
  for (int i = 0; i < kCarDataChannels; ++i) {
    const Channel channel = static_cast<Channel>(i);
    out->at[i].ok = false;
    out->at[i].value = 0;
    if (!kSources[i].property) continue;
    char text[201];
    double number = 0;
    // iDrive writes a value when it changes: an old one is still current.
    if (!car.read(kSources[i].property, text, sizeof(text), NULL)) continue;
    if (!json_number(text, kSources[i].key, &number)) continue;
    float value = static_cast<float>(number);
    if (channel == kGear ? !gear_of(static_cast<int>(value), &value) : !plausible(channel, number)) continue;
    set(out, channel, value);
    ++count;
  }
  return count;
}

void add_power(Readings* out) {
  if (!out->at[kTorque].ok || !out->at[kRpm].ok) return;
  set(out, kPower, power_kw(out->at[kTorque].value, out->at[kRpm].value));
}

void read_demo(uint64_t now_ms, const DemoCar& car, Readings* out) {
  static const float kPeakBoost[3][kTunes] = {{97, 138, 158, 190, 220}, {138, 158, 220, 220, 280}, {158, 220, 280, 280, 340}};
  const Peak peak = peak_of(car.engine, car.tune, car.peak_hp);
  const float peak_nm = peak.nm, peak_kw = peak.kw, peak_boost = kPeakBoost[car.engine.boost_step][car.tune];
  const float revs = static_cast<float>(car.redline) / 7000;  // the lap is written for the Supra's 7000
  const bool all = car.front && car.rear, front_first = car.front && (car.across || !car.rear);
  // A 24 s lap: second to fourth gear, hard braking, a long bend. Over two
  // minutes the temperatures go from cold to too hot and back: every zone shows.
  const float t = static_cast<float>(now_ms % 24000) / 1000.0f;
  const float slow = 0.5f - 0.5f * cosf(static_cast<float>(now_ms % 120000) / 120000.0f * 6.2831853f);
  static const float kPerGear[3] = {0.0148f, 0.0222f, 0.0296f};  // km/h per rpm
  int gear = 2;
  float speed, along, side = 0, steer = 0, boost, spin = 0, load = 0;
  if (t < 12) {
    gear = t < 3 ? 2 : t < 7 ? 3 : 4;
    const float start[3] = {0, 3, 7}, end[3] = {3, 7, 12}, from[3] = {1600, 4600, 5200}, to[3] = {6900, 6900, 6400};
    const int g = gear - 2;
    const float part = (t - start[g]) / (end[g] - start[g]);
    speed = (from[g] + (to[g] - from[g]) * part) * kPerGear[g];
    along = g == 0 ? 7.5f : g == 1 ? 5.0f : 3.0f;
    load = ease((t - start[g]) / 0.7f);
    boost = -20 + (peak_boost + 20) * load;
    spin = g == 0 ? 0.13f * (1 - part) : 0.015f;
    // A gentle bend, in which Balance learns the steering's side.
    side = 2 * ease((t - 7) / 0.5f) * (1 - ease((t - 10.5f) / 0.5f));
    steer = car.wheelbase * side / (speed / 3.6f * speed / 3.6f) * 57.29578f * car.steering;
  } else if (t < 15) {
    speed = 189 - 34 * (t - 12);
    gear = speed > 130 ? 4 : 3;
    along = -10;
    boost = -65;
    spin = 0;
  } else {
    speed = 87 + 12 * ease((t - 20) / 4);
    gear = 3;
    along = t > 20 ? 1.5f : 0;
    const float bend = ease((t - 15) / 1.5f) * (1 - ease((t - 21.5f) / 2));
    side = 9.2f * bend;
    const float v = speed / 3.6f;
    // Under power a rear-driven car's tail comes round; a front-driven one runs wide.
    const float turns_in = t <= 19 ? 0 : front_first ? -0.8f : all ? 4.9f : 5.2f;
    steer = (car.wheelbase * side / (v * v) * 57.29578f + (2.5f - turns_in) * bend) * car.steering;
    boost = t > 19 ? 40 : -35;
    load = t > 19 ? 0.45f : 0.1f;
    spin = t > 19 ? 0.05f * bend : 0;
  }
  const float rpm = speed / kPerGear[gear - 2] * revs;
  // Torque holds until the power does, which fades towards the redline.
  const float over = rpm > 6200 * revs ? (rpm - 6200 * revs) / (1500 * revs) : 0;
  const float full = fminf(peak_nm * (0.45f + 0.55f * ease((rpm - 1000) / 1400)),
                           peak_kw * (1 - 0.35f * over * over) * 9549.3f / rpm);
  set(out, kRpm, rpm);
  set(out, kTorque, along < -9 ? -45 : full * load);
  add_power(out);
  if (all) {
    // More to the wheels that grip: forward when the rear spins, back in the bend.
    const float share = 0.36f + spin * 1.5f - 0.01f * side;
    set(out, kFrontTorque, load * full * share * wheel_torque(1, rpm, speed));
    set(out, kXdriveOn, 1);
  }
  set(out, kSpeed, speed);
  set(out, kCoolant, 60 + 62 * slow);
  set(out, kOil, 55 + 98 * slow);
  set(out, kFuel, car.tank * 34 / 52);
  set(out, kRange, car.tank * 430 / 52);
  set(out, kOutside, 21);
  set(out, kGear, static_cast<float>(gear));
  set(out, kLateral, side);
  set(out, kLongitudinal, along);
  set(out, kSteering, steer);
  set(out, kBoost, boost);
  set(out, kGearbox, 50 + 65 * slow);
  set(out, kIntake, 24 + 20 * slow);
  set(out, kCharge, 30 + 50 * slow);
  static const float kModes[] = {4, 1, 2, 7};  // a lap each: comfort, sport, sport+, eco pro
  set(out, kDriveMode, kModes[now_ms / 24000 % 4]);
  set(out, kPedal, along < -9 ? 0 : 100 * load);
  set(out, kLever, now_ms % 48000 < 24000 ? kLeverDrive : kLeverManual);
  // One signal, then the other; the lights through their steps; the traction
  // control off in every other lap.
  out->lamps.raw[0] = t > 13 && t < 15 ? 2 : t > 20 && t < 22 ? 1 : 0;
  out->lamps.raw[1] = now_ms % 36000 >= 24000;
  out->lamps.raw[2] = now_ms % 36000 >= 12000;
  out->lamps.raw[3] = now_ms % 48000 < 24000 ? 1 : 0;
  lamps_of(1, &out->lamps);
  demo_route(now_ms, &out->route);
  for (int i = 0; i < 4; ++i) {
    const float turn = side / 9.2f * (i & 1 ? 0.03f : -0.03f);
    // The wheels that push most spin; with all four driven, less.
    const float slip = i < 2 && along < -9 ? (i == 0 && t > 13 && now_ms % 600 < 350 ? -0.16f : -0.05f) : (i < 2) == front_first ? spin * (all ? 0.4f : 1) : 0;
    set(out, kWheel + i, speed * (1 + turn + slip));
    const float target = i < 2 ? car.tyre_bar : car.tyre_rear_bar;
    set(out, kTyreTarget + i, target);
    set(out, kTyre + i, target - 0.07f + 0.32f * slow + 0.03f * static_cast<float>(i) - (i == 2 ? 0.35f * (1 - slow) : 0));
    set(out, kTyreTemp + i, 28 + 68 * slow + 2 * static_cast<float>(i & 1) + 3 * static_cast<float>(i >> 1));
  }
}

float to_display(Channel channel, float value, Units units) {
  switch (kind(channel)) {
    case kSpeed:
    case kWheel:
      return units.mph ? value * 0.621371f : value;
    case kRange:
      return units.metric ? value : value * 0.621371f;
    case kCoolant:
    case kOil:
    case kOutside:
    case kGearbox:
    case kIntake:
    case kCharge:
    case kTyreTemp:
      return units.metric ? value : value * 1.8f + 32.0f;
    case kFuel:
      return units.metric ? value : value * 0.264172f;
    case kBoost:
      return units.metric ? value / 100.0f : value * 0.1450377f;
    case kTyre:
      return units.metric ? value : value / kBarPerPsi;
    case kTorque:
      return units.metric ? value : value * 0.7375621f;
    case kPower:
      return value * (units.metric ? 1.359622f : 1.341022f);
    default:
      return value;
  }
}

const char* unit_name(Channel channel, Units units) {
  switch (kind(channel)) {
    case kRpm:
      return "RPM";
    case kSpeed:
    case kWheel:
      return units.mph ? "mph" : "km/h";
    case kCoolant:
    case kOil:
    case kOutside:
    case kGearbox:
    case kIntake:
    case kCharge:
    case kTyreTemp:
      return units.metric ? "\xC2\xB0" "C" : "\xC2\xB0" "F";
    case kFuel:
      return units.metric ? "L" : "gal";
    case kRange:
      return units.metric ? "km" : "mi";
    case kBoost:
    case kTyre:
      return units.metric ? "bar" : "psi";
    case kTorque:
      return units.metric ? "Nm" : "lb-ft";
    case kPower:
      return units.metric ? "PS" : "hp";
    default:
      return "";
  }
}

void format_reading(char* out, size_t size, Channel channel, const Reading& reading, Units units) {
  if (!reading.ok) {
    snprintf(out, size, "--");
    return;
  }
  const float value = to_display(channel, reading.value, units);
  const Channel what = kind(channel);
  if (what == kGear) {
    const int gear = static_cast<int>(value);
    snprintf(out, size, gear > 0 ? "%d" : gear == 0 ? "N" : gear == -1 ? "R" : "P", gear);
    return;
  }
  if (what == kBoost || (what == kTyre && units.metric)) {
    const double shown = static_cast<double>(value);
    snprintf(out, size, "%.1f", shown > -0.05 && shown < 0 ? 0.0 : shown);
    return;
  }
  long shown = lroundf(value);
  if (channel == kRpm) shown = (shown + 5) / 10 * 10;  // the last digit only flickers
  snprintf(out, size, "%ld", shown);
}

}  // namespace supra
