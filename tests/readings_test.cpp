// SPDX-License-Identifier: MPL-2.0
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "car.hpp"
#include "center.hpp"
#include "guidance.hpp"
#include "menu_state.hpp"
#include "route.hpp"
#include "control_units.hpp"
#include "options.hpp"
#include "power_curve.hpp"
#include "readings.hpp"

namespace {
int failures = 0;
void check(bool ok, const char* what) {
  if (ok) return;
  ++failures;
  fprintf(stderr, "FAILED: %s\n", what);
}
bool shows(supra::Channel channel, bool ok, float value, bool metric, const char* expected) {
  const supra::Reading reading = {ok, value};
  const supra::Units units = {!metric, metric};
  char text[16];
  supra::format_reading(text, sizeof(text), channel, reading, units);
  return !strcmp(text, expected);
}
bool close_to(float a, float b) { return fabsf(a - b) < 0.02f; }
void give(supra::Readings* r, int channel, float value) {
  r->at[channel].ok = true;
  r->at[channel].value = value;
}

using namespace supra;
/* iDrive's messages to the cluster, made up as guidance.cpp reads them. */
struct Wire {
  uint8_t bytes[4096];
  size_t size;
  Wire() : size(0) {}
  Wire& u8(unsigned v) { bytes[size++] = static_cast<uint8_t>(v); return *this; }
  Wire& u32(uint32_t v) { return u8(v >> 24).u8(v >> 16).u8(v >> 8).u8(v); }
  Wire& f64(double v) { uint64_t b; memcpy(&b, &v, 8); return u32(static_cast<uint32_t>(b >> 32)).u32(static_cast<uint32_t>(b)); }
  Wire& zeros(int n) { while (n-- > 0) u8(0); return *this; }
  Wire& text(const char* t) {
    u32(static_cast<uint32_t>(strlen(t) * 2 + 4)).u8(0xfe).u8(0xff);
    for (; *t; ++t) u8(0).u8(static_cast<uint8_t>(*t));
    return zeros(2);
  }
  /* One model as a whole SOME/IP request at the end of this. */
  Wire& model(unsigned kind, unsigned index, const Wire& own, unsigned service = 0xb006) {
    const uint32_t id = kind << 24 | index, length = static_cast<uint32_t>(own.size) + 5;
    u8(service >> 8).u8(service).u8(0).u8(10).u32(8 + 17 + length).u32(1).u8(1).u8(1).u8(0).u8(0);
    u32(200).u32(id).u8(kind).u32(length).u32(1).u32(id).u8(kind);
    memcpy(bytes + size, own.bytes, own.size);
    size += own.size;
    return *this;
  }
};
void send(TurnReader* reader, const uint8_t* data, size_t size, uint32_t sequence, bool tagged = true, unsigned port = 30502) {
  Wire f;
  f.zeros(12);
  if (tagged) f.u8(0x81).u8(0).u8(0).u8(73);
  f.u8(8).u8(0);
  const unsigned total = static_cast<unsigned>(40 + size);
  f.u8(0x45).u8(0).u8(total >> 8).u8(total).zeros(4).u8(64).u8(6).zeros(10);
  f.u8(0x9c).u8(0x40).u8(port >> 8).u8(port).u32(sequence).u32(0).u8(0x50).u8(0x18).zeros(6);
  memcpy(f.bytes + f.size, data, size);
  reader->frame(f.bytes, f.size + size);
}
Wire step(unsigned code, unsigned index) {
  Wire w;
  w.u8(0).u8(0).u32(0xffffffff).u8(1).u32(0xffffffff).u8(code).u32(39u << 24 | index).u32(0).u32(0xffffffff).u32(29u << 24 | index);
  return w.u32(0).u32(0);
}
Wire way(const char* text, unsigned unit) {
  Wire w;
  w.u8(255).f64(3900).u32(5).zeros(5).text(text).u8(unit);
  return w.u32(0);
}
Wire state(unsigned now, uint32_t current) {
  Wire w;
  return w.u32(current).u32(0xffffffff).u8(now).zeros(8);
}
void route_start(Wire* w) {
  Wire name, road, list, rest;
  w->model(17, 0, rest.f64(4132).zeros(20));
  w->model(33, 0, state(1, 0xffffffff));
  w->model(3, 0, road.u8('e').u8('n').text("M\xe4in Stra\xdf" "e"));
  w->model(39, 0, name.zeros(6).u32(4).u32(3u << 24).zeros(2));
  w->model(29, 0, way("600", 5));
  w->model(15, 0, step(7, 0));
  w->model(32, 0, list.u32(1).u8(0).u8(1).u32(4).u32(15u << 24).zeros(4));
  w->model(33, 0, state(2, 15u << 24));
}
void turns() {
  static TurnReader whole, pieces, late;
  Turn turn;
  whole.read(&turn);
  check(!turn.ok, "no turn at first");
  static Wire start;
  route_start(&start);
  send(&whole, start.bytes, start.size, 1000);
  whole.read(&turn);
  check(turn.ok && turn.bend == kRightTurn && !strcmp(turn.distance, "600") && !strcmp(turn.unit, "ft") &&
            !strcmp(turn.road, "Main Strase") && fabsf(turn.km_left - 4.132f) < 0.001f, "the first turn");
  // Cut anywhere, sent twice, without a tag.
  for (size_t at = 0; at < start.size; at += 7) {
    const size_t n = start.size - at < 7 ? start.size - at : 7;
    send(&pieces, start.bytes + at, n, 0xfffffff0u + static_cast<uint32_t>(at), false);
    if (at % 21 == 0) send(&pieces, start.bytes + at, n, 0xfffffff0u + static_cast<uint32_t>(at), false);
  }
  pieces.read(&turn);
  check(turn.bend == kRightTurn && !strcmp(turn.road, "Main Strase"), "from pieces");
  uint32_t next = 1000 + static_cast<uint32_t>(start.size);
  Wire more;
  more.model(29, 0, way("350", 5)).model(29, 9, way("9", 1), 0xb00e);
  send(&whole, more.bytes, more.size, next);
  next += static_cast<uint32_t>(more.size);
  whole.read(&turn);
  check(!strcmp(turn.distance, "350") && turn.bend == kRightTurn, "nearer");
  // A segment missed in the middle of a message: the following whole one counts again.
  Wire second;
  second.model(29, 1, way("1.2", 1)).model(15, 1, step(2, 1)).model(33, 0, state(2, 15u << 24 | 1));
  send(&whole, more.bytes, 30, next);
  send(&whole, second.bytes, second.size, next + 500);
  whole.read(&turn);
  check(turn.bend == kSlightLeft && !strcmp(turn.distance, "1.2") && !strcmp(turn.unit, "mi") && !turn.road[0], "the next turn");
  // Another port, noise, nonsense lengths: nothing.
  send(&whole, start.bytes, start.size, 5, true, 443);
  Wire noise;
  for (int i = 0; i < 900; ++i) noise.u8(static_cast<unsigned>(i * 167 + (i >> 3)));
  for (size_t n = 0; n < noise.size; n += 13) whole.frame(noise.bytes, n);
  send(&whole, noise.bytes, noise.size, next + 500 + static_cast<uint32_t>(second.size));
  whole.read(&turn);
  check(turn.bend == kSlightLeft, "noise changes nothing");
  Wire end;
  end.model(33, 0, state(7, 0xffffffff));
  send(&whole, end.bytes, end.size, next + 500 + static_cast<uint32_t>(second.size + noise.size));
  whole.read(&turn);
  check(!turn.ok, "the end of the route");
  // Started while iDrive already guides: the distance, no arrow made up.
  send(&late, more.bytes, more.size, 77);
  late.read(&turn);
  check(turn.ok && turn.bend == kNoBend && !strcmp(turn.distance, "350"), "joined on the way");
  check(bend_of(0) == kNoBend && bend_of(200) == kNoBend && bend_of(29) == kSlightRight, "unknown codes");
}
}  // namespace

using namespace supra;

namespace {

/* A car of the settings page in the simulated lap. */
DemoCar demo_in(const char* key, Tune tune, DriveChoice drive = kDriveAuto, bool diesel = false) {
  const Choice& choice = *choice_of(key);
  const Model& m = variant_of(model_of(choice.code), choice.cylinders);
  const CarLook look = look_of(m, drive, false, choice.cylinders);
  const DemoCar car = {engine_of(m, choice.cylinders, diesel), tune, 0, diesel ? kDieselRedline : m.redline, m.wheelbase,
                       m.steering, static_cast<float>(m.tank), static_cast<float>(m.tyre_psi) * kBarPerPsi,
                       static_cast<float>(m.tyre_psi + rear_psi_more(m)) * kBarPerPsi,
                       look.across, look.front, look.rear};
  return car;
}

/* One simulated lap: everything it shows belongs to this car. */
void lap(const char* key, const DemoCar& car) {
  Balance balance;
  float most_rpm = 0, most_boost = 0, most_nm = 0, most_kw = 0, most_angle = 0, slip[4], spun[2] = {0, 0};
  for (uint64_t ms = 0; ms < 24000; ms += 50) {
    Readings r;
    memset(&r, 0, sizeof(r));
    read_demo(ms, car, &r);
    most_rpm = fmaxf(most_rpm, r.at[kRpm].value);
    most_boost = fmaxf(most_boost, r.at[kBoost].value);
    most_nm = fmaxf(most_nm, r.at[kTorque].value);
    most_kw = fmaxf(most_kw, r.at[kPower].value);
    float angle = 0;
    if (balance.update(r, car.wheelbase, car.steering, &angle)) most_angle = fmaxf(most_angle, fabsf(angle));
    if (wheel_slip(r, slip))
      for (int i = 0; i < 4; ++i) spun[i / 2] = fmaxf(spun[i / 2], slip[i]);
    check(r.at[kFuel].value < car.tank && r.at[kFuel].value > car.tank / 2, key);
    for (int i = 0; i < 4; ++i) check(fabsf(r.at[kTyre + i].value - (i < 2 ? car.tyre_bar : car.tyre_rear_bar)) < 0.5f, key);
  }
  const float redline = static_cast<float>(car.redline);
  check(most_rpm > redline * 0.95f && most_rpm <= redline, key);
  check(most_boost <= boost_high(car.engine, car.tune) && most_boost > boost_high(car.engine, car.tune) / 2, key);
  for (int metric = 0; metric < 2; ++metric) {
    const Units units = {true, metric == 1};
    const float top = static_cast<float>(power_top(car.engine, car.tune, car.peak_hp, units));
    const float best = fmaxf(to_display(kTorque, most_nm, units), to_display(kPower, most_kw, units));
    check(best <= top && best > top * 0.4f, key);
  }
  check(most_angle < 4, key);  // no slip angle out of another car's wheelbase
  Readings pulling;
  memset(&pulling, 0, sizeof(pulling));
  read_demo(5000, car, &pulling);
  float share = 0;
  check(front_share(pulling, &share) == (car.front && car.rear) && (!car.front || !car.rear || (share > 25 && share < 60)), key);
  const bool front_first = car.front && (car.across || !car.rear);
  check(spun[front_first ? 0 : 1] > 3 && spun[front_first ? 1 : 0] < 1, key);
}

void every_car() {
  char key[Options::kValueMax + 1] = "auto", next[Options::kValueMax + 1];
  for (;;) {
    Options::step(kCarIs, key, 1, next);
    if (!strcmp(next, key)) break;
    memcpy(key, next, sizeof(key));
    for (int tune = kStock; tune <= kBigTurbo; ++tune) {
      lap(key, demo_in(key, static_cast<Tune>(tune)));
      lap(key, demo_in(key, static_cast<Tune>(tune), kDriveAll));
      lap(key, demo_in(key, static_cast<Tune>(tune), kDriveAuto, true));
    }
  }
  const Units imperial = {true, false}, metric = {false, true};
  static const int kTops[kTunes][2] = {{500, 600}, {600, 800}, {600, 800}, {800, 1100}, {1000, 1400}};
  for (int tune = kStock; tune <= kBigTurbo; ++tune) {
    const DemoCar own = demo_in("supra", static_cast<Tune>(tune));
    check(power_top(own.engine, own.tune, 0, imperial) == kTops[tune][0] &&
              power_top(own.engine, own.tune, 0, metric) == kTops[tune][1], "the Supra's graph as it was");
  }
  check(boost_high(demo_in("supra", kStock).engine, kStock) == 138, "the Supra's boost gauge as it was");
  // A tuned M550i: the driver's own figure, not the tune's usual one.
  DemoCar tuned = demo_in("m550i", kStage3);
  tuned.peak_hp = 850;
  lap("m550i", tuned);
  const Peak peak = peak_of(tuned.engine, tuned.tune, 850);
  check(fabsf(to_display(kPower, peak.kw, imperial) - 850) < 1 && fabsf(peak.nm - 1212) < 2, "850 hp");
  check(power_top(tuned.engine, kStage3, 850, imperial) == 1000 && fabsf(boost_high(tuned.engine, kStage3) - 275.8f) < 0.1f, "its gauges");
}

}  // namespace

int main() {
  using namespace supra;
  double n = 0;
  check(json_number("{\"RPMSpeed\":2450}", "RPMSpeed", &n) && n == 2450, "a plain number");
  check(json_number("{\"temperature\":{\"engine\":90,\"oil\":-5}}", "oil", &n) && n == -5, "a nested one");
  check(!json_number("{\"temperature\":{\"engine\":90}}", "temperature", &n), "an object is no number");
  check(!json_number("{\"RPMSpeed\":}", "RPMSpeed", &n), "a missing value");
  check(!json_number("", "RPMSpeed", &n) && !json_number("\"", "RPMSpeed", &n), "broken texts");
  check(!json_number("{\"RPMSpeedX\":1}", "RPMSpeed", &n), "a longer key");
  check(!json_number("{\"RPMSpeed\":nan}", "RPMSpeed", &n), "not a number");

  check(!plausible(kRpm, 65535) && plausible(kRpm, 0) && plausible(kRpm, 6500), "rpm not available");
  check(!plausible(kOil, 255) && plausible(kOil, -20), "oil not available");
  check(!plausible(kFuel, 0), "fuel not available");

  check(shows(kCoolant, true, 90, false, "194") && shows(kCoolant, true, 90, true, "90"), "degrees");
  check(shows(kSpeed, true, 100, false, "62") && shows(kSpeed, true, 0, false, "0"), "speed");
  check(shows(kFuel, true, 52, false, "14") && shows(kRange, true, 500, false, "311"), "fuel, range");
  check(shows(kRpm, true, 2447, false, "2450"), "rpm in tens");
  check(shows(kRpm, false, 2447, false, "--"), "no reading, no number");

  check(shows(kBoost, true, 100, false, "14.5") && shows(kBoost, true, -0.1f, false, "0.0"), "boost");
  check(shows(static_cast<Channel>(kTyre + 3), true, 2.62f, false, "38") &&
            shows(static_cast<Channel>(kTyre + 1), true, 2.62f, true, "2.6"), "tyre pressure");
  check(shows(static_cast<Channel>(kTyreTemp + 2), true, 30, false, "86"), "tyre temperature");
  check(shows(kGear, true, 3, false, "3") && shows(kGear, true, -1, false, "R") &&
            shows(kGear, true, 0, false, "N") && shows(kGear, true, -2, false, "P"), "gears");
  float gear = 9;
  check(gear_of(5, &gear) && gear == 1 && gear_of(2, &gear) && gear == -1 && !gear_of(255, &gear) &&
            !gear_of(0, &gear), "gear codes");

  check(level_of(kCoolant, 60) == kCold && level_of(kCoolant, 105) == kNormal &&
            level_of(kCoolant, 112) == kCaution && level_of(kCoolant, 117) == kDanger, "coolant zones");
  check(level_of(kOil, 60) == kCold && level_of(kOil, 120) == kNormal &&
            level_of(kOil, 140) == kCaution && level_of(kOil, 148) == kDanger, "oil zones");
  check(level_of(kIntake, 0) == kNormal && level_of(kGearbox, 111) == kDanger, "other zones");
  check(level_of(kFuel, 30) == kNormal && level_of(kFuel, 7) == kCaution &&
            level_of(kFuel, 3) == kDanger, "fuel zones");
  check(level_of(kSpeed, 300) == kNormal && level_of(kOutside, 60) == kNormal, "no zones");
  check(tyre_level(1.96f, 2.62f) == kDanger && tyre_level(2.2f, 2.62f) == kCaution &&
            tyre_level(2.9f, 2.62f) == kNormal && tyre_level(3.4f, 2.62f) == kCaution, "tyre zones");

  {
    Readings r;
    memset(&r, 0, sizeof(r));
    float slip[4], degrees = 0;
    check(!wheel_slip(r, slip), "no wheel speeds, no slip");
    const float spinning[4] = {50, 50, 55, 50}, locking[4] = {45, 50, 50, 50};
    for (int i = 0; i < 4; ++i) give(&r, kWheel + i, spinning[i]);
    check(wheel_slip(r, slip) && close_to(slip[2], 10) && slip[0] == 0 && slip[3] == 0, "a spinning wheel");
    for (int i = 0; i < 4; ++i) give(&r, kWheel + i, locking[i]);
    give(&r, kLongitudinal, -8);
    check(wheel_slip(r, slip) && close_to(slip[0], -10) && slip[2] == 0, "a locking wheel");

    // 72 km/h, 2 m/s2: the bend needs 0.707 degrees of the front wheels.
    for (int sign = -1; sign <= 1; sign += 2) {
      Balance balance;
      give(&r, kSpeed, 72);
      give(&r, kLateral, 2);
      give(&r, kSteering, static_cast<float>(sign) * 0.7075f * 15.1f);
      check(!balance.update(r, 2.47f, 15.1f, &degrees), "the sides not learnt yet");
      for (int i = 0; i < 20; ++i) balance.update(r, 2.47f, 15.1f, &degrees);
      check(balance.update(r, 2.47f, 15.1f, &degrees) && fabsf(degrees) < 0.05f, "a neutral bend");
      give(&r, kSteering, static_cast<float>(sign) * 2.7075f * 15.1f);
      check(balance.update(r, 2.47f, 15.1f, &degrees) && fabsf(degrees - 2) < 0.05f, "understeer");
      give(&r, kLateral, -8);
      give(&r, kSteering, 0);
      check(balance.update(r, 2.47f, 15.1f, &degrees) && fabsf(degrees + 2.83f) < 0.05f, "oversteer, the other way");
      give(&r, kSpeed, 10);
      check(!balance.update(r, 2.47f, 15.1f, &degrees), "too slow to tell");
    }
  }

  {
    float v[4];
    const uint8_t map87[] = {0x41, 0x87, 0x01, 0x19, 0x00, 0, 0}, map70[] = {0x41, 0x70, 0x03, 0, 0, 0x19, 0x00};
    check(job_decode(kJobPressure87, map87, sizeof(map87), v) == 1 && v[0] == 200, "manifold, 87");
    check(job_decode(kJobPressure70, map70, sizeof(map70), v) == 1 && v[0] == 200, "manifold, 70");
    check(!job_decode(kJobPressure70, map87, sizeof(map87), v), "another one's answer");
    const uint8_t refused[] = {0x7F, 0x22, 0x31};
    for (int job = 0; job < kJobs; ++job)
      for (size_t size = 0; size <= sizeof(refused); ++size)
        check(!job_decode(job, refused, size, v), "a refusal");
    const uint8_t wheels[] = {0x62, 0xDB, 0xE4, 0x13, 0x88, 0x13, 0x89, 0x13, 0x8A, 0x13, 0x8B, 0, 0};
    check(job_decode(kJobWheels, wheels, sizeof(wheels), v) == 4 && v[0] == 50 && close_to(v[3], 50.03f), "wheels");
    check(!job_decode(kJobWheels, wheels, 10, v), "wheels cut short");
    uint8_t tyre[32] = {0x62, 0xDC, 0x9A, 0, 0, 0, 0, 0, 0x3C, 0x0A, 31};
    check(job_decode(kJobTyre + 2, tyre, sizeof(tyre), v) == 2 && close_to(v[0], 2.62f) && v[1] == 31, "a tyre");
    tyre[8] = 0x9C, tyre[9] = 0x18, tyre[10] = 127;
    check(!job_decode(kJobTyre + 2, tyre, sizeof(tyre), v), "a tyre asleep");
    // Records of a 2018 5 Series (OBDb, tests of BMW-5-Series): FL and RR.
    uint8_t g30[] = {0x62, 0xDC, 0x98, 0x51, 0xAC, 0x21, 0x95, 0x00, 0x09, 0xAC, 0x3C, 0x09, 0x60, 0xB1,
                     0xE8, 0x5D, 0x00, 0x3B, 0x00, 0x01, 0xFF, 0x00, 0x00, 0xFF, 0x05, 0x03, 0x00};
    check(job_decode(kJobTyre, g30, sizeof(g30), v) == 3 && close_to(v[0], 2.476f) && close_to(v[1], 15.56f) && close_to(v[2], 2.4f),
          "a G30's tyre, and what it should have");
    const uint8_t behind[] = {0x62, 0xDC, 0x9B, 0x51, 0xAB, 0x20, 0xF0, 0x02, 0x0A, 0x35, 0x35, 0x0A, 0xF0, 0xA1,
                              0x48, 0x5D, 0x00, 0x36, 0x00, 0x01, 0xFF, 0x00, 0x00, 0xFF, 0x05, 0x03, 0x00};
    check(job_decode(kJobTyre + 3, behind, sizeof(behind), v) == 3 && close_to(v[0], 2.613f) && close_to(v[2], 2.8f), "one behind has more");
    g30[11] = g30[12] = 0xFF;
    check(job_decode(kJobTyre, g30, sizeof(g30), v) == 2, "no target");
    g30[8] = 0x18, g30[9] = 0x9C, g30[10] = 0xFF;
    check(!job_decode(kJobTyre, g30, sizeof(g30), v), "a G30's tyre asleep");
    const uint8_t pull[] = {0x62, 0xDB, 0x32, 0x08, 0x22, 0x00, 0x02, 0x08, 0x4C, 0x00, 0x20};
    check(job_decode(kJobFrontTorqueG, pull, sizeof(pull), v) == 1 && close_to(v[0], 520.5f), "a G30's front axle");
    const uint8_t coast[] = {0x62, 0xDB, 0x32, 0xFF, 0xF7, 0x00, 0x02, 0x00, 0x00, 0x00, 0x20};
    check(job_decode(kJobFrontTorqueG, coast, sizeof(coast), v) == 1 && close_to(v[0], -2.25f), "below zero");
    const uint8_t none[] = {0x62, 0xDB, 0x32, 0xFF, 0xF7, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x20};
    check(!job_decode(kJobFrontTorqueG, none, sizeof(none), v), "no valid signal");
    const uint8_t oil[] = {0x62, 0xDA, 0x12, 0x00, 0x86};
    check(job_decode(kJobGearboxOld, oil, sizeof(oil), v) == 1 && v[0] == 86, "gearbox oil");
    for (int job = 0; job < kJobs; ++job) {
      uint8_t ecu, uds[3];
      job_request(job, &ecu, uds);
      check((ecu == 0x12 || ecu == 0x18 || ecu == 0x19 || ecu == 0x29) && (uds[0] == 0x01 || uds[0] == 0x22), "reads only");
    }
  }

  {
    float v[4];
    const uint8_t boost[] = {0x62, 0x42, 0x05, 0x7D, 0x00}, air[] = {0x62, 0x42, 0x01, 0x64, 0x80};
    check(job_decode(kJobPressureBmw, boost, sizeof(boost), v) == 1 && v[0] == 250, "BMW's charge pressure");
    check(job_decode(kJobOutsideAirBmw, air, sizeof(air), v) == 1 && v[0] == 100.5f, "BMW's outside air");
    check(!job_decode(kJobPressureBmw, boost, 4, v) && !job_decode(kJobPressureBmw, air, sizeof(air), v), "boost cut short");
    const uint8_t oil[] = {0x62, 0x60, 0x00, 126}, none[] = {0x62, 0x60, 0x00, 40};
    check(job_decode(kJobGearbox, oil, sizeof(oil), v) == 1 && v[0] == 86, "the later gearbox's oil");
    check(!job_decode(kJobGearbox, none, sizeof(none), v), "an unused value");
    uint8_t charge[] = {0x41, 0x77, 0x01, 95, 0, 0, 0};
    check(job_decode(kJobCharge, charge, sizeof(charge), v) == 1 && v[0] == 55, "charge air");
    charge[2] = 0x02;
    check(!job_decode(kJobCharge, charge, sizeof(charge), v), "a charge air sensor without a value");
    charge[4] = 90;
    check(job_decode(kJobCharge, charge, sizeof(charge), v) == 1 && v[0] == 50, "the second charge air sensor");
    charge[2] = 0;
    check(!job_decode(kJobCharge, charge, sizeof(charge), v), "no charge air sensor");
    check(!job_decode(kJobCharge, charge, 4, v), "charge air cut short");
    Readings air_only;
    memset(&air_only, 0, sizeof(air_only));
    check(air_channel(air_only) == kCharge, "no air temperature yet");
    air_only.at[kIntake].ok = true;
    check(air_channel(air_only) == kIntake, "the intake air where no charge air comes");
    air_only.at[kCharge].ok = true;
    check(air_channel(air_only) == kCharge, "the charge air first");
    check(level_of(kCharge, 60) == kNormal && level_of(kCharge, 61) == kCaution && level_of(kCharge, 75) == kDanger,
          "charge air zones");
    const uint8_t percent[] = {0x41, 0x62, 205}, reference[] = {0x41, 0x63, 0x02, 0x58};
    check(job_decode(kJobTorque, percent, sizeof(percent), v) == 1 && v[0] == 80, "torque, %");
    check(job_decode(kJobTorqueReference, reference, sizeof(reference), v) == 1 && v[0] == 600, "torque's reference");

    check(!plausible(kTorque, -1) && !plausible(kTorque, 1024) && plausible(kTorque, 500), "torque not available");
    check(shows(kTorque, true, 500, false, "369") && shows(kTorque, true, 500, true, "500"), "torque");
    Readings r;
    memset(&r, 0, sizeof(r));
    add_power(&r);
    check(!r.at[kPower].ok, "no torque, no power");
    give(&r, kRpm, 5252);
    give(&r, kTorque, 500);
    add_power(&r);
    check(shows(kPower, r.at[kPower].ok, r.at[kPower].value, false, "369"), "hp equals lb-ft at 5252 rpm");

    PowerCurve curve;
    const int at2000 = (2000 - PowerCurve::kFirst) / PowerCurve::kStep;
    curve.add(1950, 300, 0);
    check(curve.torque(at2000) < 0 && curve.best_nm() == 0, "one reading is no curve");
    curve.add(2150, 400, 100);
    check(close_to(curve.torque(at2000), 325) && close_to(curve.torque(at2000 + 1), 375) &&
              curve.torque(at2000 + 2) < 0 && curve.best_nm() == 400, "what lies between two readings");
    curve.add(1950, 100, 200);
    check(close_to(curve.torque(at2000), 325), "the most stays");
    curve.add(2050, 400, 5000);
    curve.add(5000, 450, 5100);
    check(curve.torque(at2000 + 10) < 0 && curve.best_nm() == 400, "not over a pause or a leap");
    curve.add(9000, 500, 5200);
    curve.add(5000, -50, 5300);
    check(curve.best_nm() == 400, "nothing off the graph or without drive");
    curve.clear();
    check(curve.torque(at2000) < 0 && curve.best_kw() == 0, "cleared");
  }

  {
    check(!strcmp(model_of("J29-NBTEvo-0319").code, "J29") && model_of("").body == kBodySupra, "the Supra, also unnamed");
    check(model_of("F31-NBTEvo-0716").body == kBodyWagon && model_of("G01").body == kBodySuv, "BMWs by their code");
    check(model_of("F300-X").body == kBodySedan && !model_of("F300-X").code[0] && !model_of("Z99-NBTEvo").code[0],
          "an unknown car is a plain sedan");
    const CarLook supra_look = look_of(model_of("J29"), kDriveAuto, false, 0);
    check(!supra_look.front && supra_look.rear && !supra_look.across && supra_look.cylinders == 6, "the Supra's drivetrain");
    const CarLook rear = look_of(model_of("F30"), kDriveAuto, false, 4), all = look_of(model_of("F30"), kDriveAuto, true, 4);
    check(!rear.front && rear.rear && all.front && all.rear && !(rear == all) && all.cylinders == 4, "xDrive once found");
    const CarLook mini = look_of(model_of("F56"), kDriveAuto, false, 3), m5 = look_of(model_of("F90"), kDriveAuto, false, 8);
    check(mini.across && mini.front && !mini.rear && m5.front && m5.rear, "front-driven, and always all four");
    check(look_of(model_of("F30"), kDriveAll, false, 0).front && !look_of(model_of("F30"), kDriveRear, true, 0).front,
          "the driver's choice first");
    check(usual_cylinders(model_of("J29-NBTEvo-0319")) == 6 && usual_cylinders(model_of("F90")) == 8 &&
              usual_cylinders(model_of("F56")) == 3 && usual_cylinders(model_of("Z99")) == 4, "cylinders");
    const Model &g30 = model_of("G30-NBTEvo-0318"), &m550i = variant_of(g30, 8);
    check(&variant_of(g30, 6) == &g30 && &variant_of(model_of("F90"), 8) == &model_of("F90"), "only a G30 with eight cylinders");
    check(!strcmp(model_name(m550i), "M550i") && !strcmp(model_name(g30), "G30") && m550i.body == kBodyM550i, "the M550i");
    check(usual_cylinders(g30) == 6 && usual_cylinders(m550i) == 8 && rear_psi_more(m550i) == 6 && !rear_psi_more(g30), "its own figures");
    const CarLook eight = look_of(m550i, kDriveAuto, false, 0);
    check(eight.front && eight.rear && eight.cylinders == 8 && engine_of(m550i, 8, false).nm == 650 && engine_of(g30, 6, false).nm == 450,
          "always xDrive, a V8");
    // Made-up numbers in the form of a VIN.
    check(model_of_vin("WBAJB9C50J0000000", 17) == &m550i && model_of_vin("WBAJB910000000000", 17) == &m550i, "an M550i by its VIN");
    check(model_of_vin("WBAJE7C50J0000000", 17) == &g30 && model_of_vin("WBAJA5C50J0000000", 17) == &g30, "another G30");
    check(!model_of_vin("WBAXX9C50J0000000", 17) && !model_of_vin("WBSJB9C50J0000000", 17) && !model_of_vin("WBAJB9C50J000000", 16) &&
              !model_of_vin("", 0), "none it knows");
    check(!strcmp(choice_key(m550i), "m550i") && !strcmp(choice_key(g30), "5series") && !choice_key(model_of("F10")), "how it is remembered");
    check(has_drive_modes(m550i) && !has_drive_modes(model_of("J29")) && has_tyre_targets(m550i) && !has_tyre_targets(model_of("F30")),
          "what only it tells");
    check(!strcmp(drive_mode_name(1), "SPORT") && !strcmp(drive_mode_name(2), "SPORT+") && !strcmp(drive_mode_name(4), "COMFORT") &&
              !strcmp(drive_mode_name(7), "ECO PRO") && !drive_mode_name(5), "driving modes");
    check(!plausible(kDriveMode, -1) && !plausible(kDriveMode, 63) && plausible(kDriveMode, 9), "no driving mode");
    // Every car on the settings page is a known one, and fits its row.
    char value[Options::kValueMax + 1] = "auto", next[Options::kValueMax + 1];
    int cars = 0;
    for (;; ++cars) {
      Options::step(kCarIs, value, 1, next);
      if (!strcmp(next, value)) break;
      memcpy(value, next, sizeof(value));
      const Choice* const choice = choice_of(value);
      check(choice && model_of(choice->code).code[0] && strlen(Options::name(kCarIs, value)) <= 17, value);
    }
    check(cars == 16 && !choice_of("auto"), "all the cars");
    Options found;
    found.car_found("J29");
    check(!strcmp(found.found(), "Auto (J29)"), "the car found, by name");
    every_car();
    turns();
    {
      // iDrive's distance and time, whatever their units.
      const struct { const char* left; bool guided; } kLeft[] = {
          {"{\"infoToFinalDestination\":{\"airDistance\":11.1,\"direction\":3,\"distance\":15.000,\"remainingTime\":15,\"routeHandle\":1}}", true},
          {"{\"infoToFinalDestination\":{\"distance\":15000.000,\"remainingTime\":900}}", true},
          {"{\"infoToFinalDestination\":{\"distance\":15000.000,\"remainingTime\":15}}", true},
          {"{\"infoToFinalDestination\":{\"distance\":15.000,\"remainingTime\":900}}", true},
          {"{\"infoToFinalDestination\":{\"distance\":0.000,\"remainingTime\":0}}", false},
          {"{\"infoToFinalDestination\":{\"distance\":15.000,\"remainingTime\":-1}}", false},
          {"{\"infoToFinalDestination\":{\"distance\":15.000,\"remainingTime\":100}}", false},  // a walk, or no unit we know
          {"", false}};
      Route way;
      for (size_t i = 0; i < sizeof(kLeft) / sizeof(kLeft[0]); ++i) {
        RouteReader reader;
        reader.decode(kLeft[i].left, "", -1, 0, &way);
        check(way.guided == kLeft[i].guided && !way.clock_ok, "a route or none");
        check(!way.guided || (fabsf(way.km - 15) < 0.01f && way.minutes == 15), "15 km in 15 minutes");
      }
      RouteReader reader;
      reader.decode("", "{\"time\":{\"hour\":9,\"minute\":5,\"second\":1}}", 0, 0, &way);
      check(way.clock == 545, "the clock");
      // 96.56 km/h is a mile a minute: ten minutes with the distance in miles, then in kilometres.
      for (int metric = 0; metric < 2; ++metric) {
        RouteReader drive;
        for (int s = 0; s <= 600; ++s) {
          char left[120];
          const double driven = s / 60.0 * (metric ? 1.609344 : 1);
          snprintf(left, sizeof(left), "{\"distance\":%1.3f,\"remainingTime\":%d}", 30 - driven, 30 - s / 60);
          drive.decode(left, "", 96.56f, static_cast<uint64_t>(s) * 1000, &way);
        }
        check(fabsf(way.km - (metric ? 30 - 16.09f : 20 * 1.609344f)) < 0.1f, "miles told from kilometres");
      }
    }
    {
      Options options;
      CenterState center;
      const nbt::ui::NavEvent down = {nbt::ui::kNavDown, 0, 0}, next = {nbt::ui::kNavNext, 0, 0},
                              push = {nbt::ui::kNavSelect, 0, 0}, middle = {nbt::ui::kNavTap, 640, 200},
                              beside = {nbt::ui::kNavTap, 100, 200}, back = {nbt::ui::kNavBack, 0, 0};
      check(CenterState::view(options) == kRouteView && center.move(next, 0, &options) == CenterState::kNotMine &&
                center.move(beside, 0, &options) == CenterState::kNotMine, "turning still changes the screen");
      check(center.move(down, 0, &options) == CenterState::kChosen && CenterState::view(options) == kSpeedView, "a tilt goes one on");
      check(center.move(middle, 0, &options) == CenterState::kTaken && center.is_open() && center.focus() == kSpeedView, "the tiles");
      check(center.move(next, 0, &options) == CenterState::kTaken && center.move(push, 0, &options) == CenterState::kChosen &&
                !center.is_open() && CenterState::view(options) == kTyreView, "turn and push");
      (void)center.move(middle, 0, &options);
      check(center.move(back, 0, &options) == CenterState::kTaken && !center.is_open(), "BACK closes the tiles");
      (void)center.move(middle, 1000, &options);
      center.tick(5000);
      check(center.is_open(), "time to choose");
      center.tick(9100);
      check(!center.is_open(), "the tiles close by themselves");
    }
    {
      // An F36's own values (nf-gauges issue 4): 137 Nm in front, 55.5 Nm of
      // engine at 6.0 times the wheels' turns.
      float value[4], share = 0;
      const uint8_t torque[] = {0x62, 0x40, 0x03, 0x0A, 0x4D, 0x02}, invalid[] = {0x62, 0x40, 0x03, 0x0A, 0x4D, 0x01};
      check(job_decode(kJobFrontTorque, torque, sizeof(torque), value) == 1 && value[0] == 137, "the front axle's torque");
      check(!job_decode(kJobFrontTorque, invalid, sizeof(invalid), value), "a torque not valid");
      const uint8_t off[] = {0x62, 0xDB, 0xE1, 0x00};
      check(job_decode(kJobXdriveOn, off, sizeof(off), value) == 1 && value[0] == 0, "xDrive switched off");
      Readings r;
      memset(&r, 0, sizeof(r));
      check(!front_share(r, &share), "no share without values");
      give(&r, kRpm, 1332);
      give(&r, kSpeed, 27.62f);
      give(&r, kTorque, 55.5f);
      give(&r, kFrontTorque, 137);
      check(front_share(r, &share) && fabsf(share - 41.1f) < 1, "41% in front");
      give(&r, kTorque, 22);
      check(!front_share(r, &share), "no share with little torque");
      give(&r, kTorque, 32);
      give(&r, kFrontTorque, 250);
      check(!front_share(r, &share), "a clutch that could carry more");
      give(&r, kXdriveOn, 0);
      check(front_share(r, &share) && share == 0, "all to the rear");
    }
    float v[4];
    const uint8_t diesel[] = {0x41, 0x51, 4}, index[] = {0x62, 0xF1, 0x50, 0x0F, 0x1D, 0x30}, none[] = {0x7F, 0x22, 0x31};
    check(job_decode(kJobFuelType, diesel, sizeof(diesel), v) == 1 && v[0] == 4, "a diesel");
    check(job_decode(kJobTransferCase, index, sizeof(index), v) == 1 && !job_decode(kJobTransferCase, none, sizeof(none), v),
          "a transfer case");
  }

  {
    // The car's own standard value until somebody chooses.
    nbt::app::Settings theirs;
    Options options;
    options.manager(theirs);
    options.car_standard(kRedline, 5300);
    check(!strcmp(options.get(kRedline), "5300"), "the car's redline");
    options.set(kRedline, "5500");
    options.car_standard(kRedline, 7500);
    check(!strcmp(options.get(kRedline), "5500"), "the driver's stays");
    options.set(kRedline, "7500");
    char text[Options::kFileMax];
    options.write(text, sizeof(text));
    check(!strstr(text, "redline"), "the car's own needs no line");
    theirs.set("redline", "6500");
    options.manager(theirs);
    check(!strcmp(options.get(kRedline), "6500"), "NBT Manager's choice over the car's");
  }

  {
    Options options;
    check(options.shown_count() == kScreens && options.opening() == 0, "all screens at first");
    check(Options::screens_named() == kScreens, "every screen has its name in the checklist");
    check(options.toggle(0) && options.toggle(3) && options.toggle(5) && options.shown_count() == 3 && !options.shown(0), "three hidden");
    check(options.opening() == 1, "a hidden opening screen: the next one");
    check(options.next_shown(1, 1) == 2 && options.next_shown(2, 1) == 4 && options.next_shown(4, 1) == 1 &&
              options.next_shown(1, -1) == 4, "the knob passes the hidden ones");
    char value[Options::kValueMax + 1];
    options.step_opening("sport", 1, value);
    check(!strcmp(value, "track"), "no hidden opening screen to choose");
    options.step_opening("track", 1, value);
    check(!strcmp(value, "track"), "the end");
    char text[Options::kFileMax];
    options.write(text, sizeof(text));
    Options again;
    again.parse(text);
    check(!again.shown(0) && again.shown(1) && !again.shown(3), "kept");
    check(again.toggle(1) && again.toggle(2) && !again.toggle(4) && again.shown(4), "the last one stays");
    check(again.next_shown(4, 1) == 4 && again.next_shown(4, -1) == 4, "alone");
    again.parse("SUPRADASH1\nhidden 63 0\n");
    check(again.shown_count() == 1, "a file that hides all is not taken");
    check(again.toggle(0) && again.opening() == 0, "back again");

    using namespace nbt::ui;
    Options mine;
    MenuState menu;
    menu.open();
    (void)menu.move(kNavPrev, &mine);
    check(!strcmp(menu.value(menu.focus(), mine), "6 of 6") || kScreens != 6, "the row above the first setting");
    check(menu.move(kNavSelect, &mine) == MenuState::kNothing && menu.listing(), "the checklist");
    check(menu.move(kNavSelect, &mine) == MenuState::kChanged && !mine.shown(0), "a push hides");
    check(menu.move(kNavSelect, &mine) == MenuState::kChanged && mine.shown(0), "and shows");
    (void)menu.move(kNavBack, &mine);
    check(menu.is_open() && !menu.listing(), "BACK: the settings");
  }

  {
    // Each tune is a profile with its own shift point, redline, power and alert.
    Options options, again;
    options.set(kShiftRpm, "6000");
    options.set(kTune, "stage3");
    check(!strcmp(options.get(kShiftRpm), "6500") && !strcmp(options.get(kPeakPower), "auto"), "a new profile begins with the standards");
    options.set(kPeakPower, "850");
    options.set(kShiftRpm, "6800");
    options.set(kBoostAlert, "34");
    options.set(kTirePsi, "36");
    char text[Options::kFileMax];
    check(options.write(text, sizeof(text)) > 0, "profiles written");
    again.parse(text);
    for (int i = 0; i < 2; ++i) {
      Options& o = i ? again : options;
      check(!strcmp(o.get(kTune), "stage3") && !strcmp(o.get(kPeakPower), "850") && !strcmp(o.get(kShiftRpm), "6800"), "stage 3's");
      o.set(kTune, "stock");
      check(!strcmp(o.get(kShiftRpm), "6000") && !strcmp(o.get(kPeakPower), "auto") && !strcmp(o.get(kBoostAlert), "off"), "stock's again");
      check(!strcmp(o.get(kTirePsi), "36"), "the tires are no tune's");
      o.set(kTune, "stage3");
      check(!strcmp(o.get(kPeakPower), "850") && !strcmp(o.get(kBoostAlert), "34"), "and stage 3's");
    }
    check(!*options.last_found() && options.remember_found("m550i") && !options.remember_found("m550i") && !options.remember_found(NULL), "a car found");
    check(options.write(text, sizeof(text)) > 0, "written");
    again.parse(text);
    check(!strcmp(again.last_found(), "m550i"), "and known the next time");
    again.parse("SUPRADASH1\nfound zeppelin car\nfound auto car\n");
    check(!strcmp(again.last_found(), "m550i"), "no such car");
    again.parse("SUPRADASH1\nstage3_9 5 kept\nstage3_ 5 kept\nstage3_0 99 kept\nprofile stage9 now\n");
    check(!strcmp(again.get(kPeakPower), "850"), "a damaged file changes nothing");
  }

  {
    // Grip: a wheel that spins, one that locks, and a bend, which is neither.
    Readings r;
    memset(&r, 0, sizeof(r));
    Grip grip;
    check(!grip_of(r, &grip) && !grip.any_spin, "no speeds, no grip lost");
    for (int i = 0; i < 4; ++i) r.at[kWheel + i].ok = true, r.at[kWheel + i].value = i & 1 ? 103.0f : 97.0f;
    check(grip_of(r, &grip) && !grip.any_spin && !grip.any_lock, "a bend");
    r.at[kWheel + 3].value = 118;
    check(grip_of(r, &grip) && grip.spins[3] && !grip.spins[1] && !grip.any_lock, "one spins");
    r.at[kWheel + 3].value = 103;
    r.at[kWheel].value = r.at[kWheel + 2].value = 80;
    r.at[kLongitudinal].ok = true;
    r.at[kLongitudinal].value = -9;
    check(grip_of(r, &grip) && grip.locks[0] && grip.locks[2] && !grip.locks[1] && !grip.any_spin, "a whole side locks");
    r.at[kLongitudinal].value = -1;
    check(grip_of(r, &grip) && !grip.any_lock, "not without braking");

    check(tyre_heat_color(-10) == 0x3b9dff && tyre_heat_color(65) == 0x3ddc84 && tyre_heat_color(150) == 0xff453a, "a tyre's colours");
    check((tyre_heat_color(35) & 0xff) > (tyre_heat_color(55) & 0xff), "they change without steps");

    Lamps lamps = {false, false, Lamps::kLightsUnknown, Lamps::kTractionUnknown, {1, 0, 1, 2}};
    lamps_of(2, &lamps);
    check(lamps.left && !lamps.right && lamps.lights == Lamps::kLightsLow && lamps.traction == Lamps::kTractionOn, "lamps");
    lamps.raw[0] = 3, lamps.raw[1] = 1, lamps.raw[3] = 0;
    lamps_of(2, &lamps);
    check(lamps.left && lamps.right && lamps.lights == Lamps::kLightsHigh && lamps.traction == Lamps::kTractionOff, "changed");
    for (int i = 0; i < Lamps::kRaw; ++i) lamps.raw[i] = -1;
    lamps_of(-1, &lamps);
    check(!lamps.left && lamps.lights == Lamps::kLightsUnknown && lamps.traction == Lamps::kTractionUnknown, "no lamps");

    float value[4];
    const uint8_t pedal[] = {0x41, 0x5A, 0xFF}, lever[] = {0x62, 0xDA, 0x27, 0x00, 0x04, 0x00, 0x06, 0x00, 0x00},
                  short_lever[] = {0x62, 0xDA, 0x27, 0x00, 0x06}, air[] = {0x41, 0x46, 0x3C}, none[] = {0x41, 0x46, 0xFF};
    check(job_decode(kJobPedal, pedal, sizeof(pedal), value) == 1 && close_to(value[0], 100), "the accelerator");
    check(job_decode(kJobLever, lever, sizeof(lever), value) == 1 && value[0] == 6, "an F36's lever in M");
    check(!job_decode(kJobLever, short_lever, sizeof(short_lever), value), "another gearbox's");
    check(job_decode(kJobOutside, air, sizeof(air), value) == 1 && value[0] == 20, "outside");
    check(!job_decode(kJobOutside, none, sizeof(none), value), "none outside");

    Options options;
    const nbt::ui::NavEvent down = {nbt::ui::kNavDown, 0, 0}, turn = {nbt::ui::kNavNext, 0, 0}, right = {nbt::ui::kNavTap, 700, 300},
                            left = {nbt::ui::kNavTap, 500, 300}, dial = {nbt::ui::kNavTap, 100, 300};
    check(gt_view(options) == kGtTires && !gt_move(turn, &options) && !gt_move(dial, &options), "the GT screen's middle");
    check(gt_move(down, &options) && gt_view(options) == kGtWheels && gt_move(right, &options) && gt_view(options) == kGtHeat, "one on");
    check(gt_move(left, &options) && gt_move(left, &options) && gt_move(left, &options) && gt_view(options) == kGtRoute, "round to the last");
  }

  {
    nbt::app::Settings theirs;
    theirs.set("redline", "7250");
    Options options;
    check(!strcmp(options.get(kRedline), "7000"), "the standard redline");
    options.manager(theirs);
    check(!strcmp(options.get(kRedline), "7250"), "NBT Manager's value");
    options.set(kRedline, "7400");
    options.set(kTune, "no_such");
    check(!strcmp(options.get(kRedline), "7400") && !strcmp(options.get(kTune), "stock"), "our value over it");
    char text[Options::kFileMax];
    check(options.write(text, sizeof(text)) > 0, "written");
    Options again;
    again.manager(theirs);
    again.parse(text);
    check(!strcmp(again.get(kRedline), "7400"), "read back");
    again.manager(theirs);
    check(!strcmp(again.get(kRedline), "7400"), "NBT Manager's unchanged: ours stays");
    theirs.set("redline", "6500");
    again.manager(theirs);
    check(!strcmp(again.get(kRedline), "6500"), "NBT Manager's newer change counts");
    again.parse("SUPRADASH1\nredline 99999 6500\nredline\nx y z\nspeed kmh mph\n");
    check(!strcmp(again.get(kRedline), "6500") && !strcmp(again.get(kSpeedIn), "kmh"), "bad lines are left out");
    char next[Options::kValueMax + 1];
    Options::step(kRedline, "7000", 1, next);
    check(!strcmp(next, "7050"), "a step up");
    Options::step(kRedline, "7900", 1, next);
    check(!strcmp(next, "7900"), "the end");
    Options::step(kBoostAlert, "off", 1, next);
    check(!strcmp(next, "15"), "from a word to a number");
    Options::step(kBoostAlert, "15", -1, next);
    check(!strcmp(next, "off"), "and back");
    // Every value full: the file still fits.
    for (int i = 0; i < kOptions; ++i) {
      Options::step(static_cast<Option>(i), options.get(static_cast<Option>(i)), 1, next);
      options.set(static_cast<Option>(i), next);
    }
    check(options.write(text, sizeof(text)) > 0, "all of them written");
  }

  {
    Reading rpm = {true, 4499};
    check(shift_steps(rpm, 6500) == 0, "no shift lights at low revs");
    rpm.value = 4500;
    check(shift_steps(rpm, 6500) == 1, "the first");
    rpm.value = 5500;
    check(shift_steps(rpm, 6500) == 6, "half way");
    rpm.value = 6499;
    check(shift_steps(rpm, 6500) == kShiftSteps, "all of them just before");
    rpm.value = 6500;
    check(shift_steps(rpm, 6500) == kShiftNow, "the flash");
    rpm.ok = false;
    check(shift_steps(rpm, 6500) == 0, "no revs, no lights");
  }

  for (uint64_t ms = 0; ms < 130000; ms += 50) {
    Readings demo;
    memset(&demo, 0, sizeof(demo));
    read_demo(ms, demo_in("supra", static_cast<Tune>(ms / 50 % 4)), &demo);
    for (int i = 0; i < kChannels; ++i)
      if (i == kFrontTorque || i == kXdriveOn ? demo.at[i].ok  // the Supra has no xDrive
                                             : !demo.at[i].ok || !plausible(static_cast<Channel>(i), demo.at[i].value)) {
        check(false, "a demo value out of range");
        ms = 130000;
      }
  }
  if (!failures) printf("readings: OK\n");
  return failures != 0;
}
