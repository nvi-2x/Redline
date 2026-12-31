// SPDX-License-Identifier: MPL-2.0
#include "control_units.hpp"

#include <string.h>
#include <time.h>

#include "nbt/app/clock.hpp"
#include "nbt/app/log.hpp"

namespace supra {

namespace {

/* Engine 0x12, gearbox 0x18, stability control 0x29. The OBD numbers are SAE
 * J1979's. 4205 and 4201 are how BoostDeck and other iDrive 6 apps read boost;
 * an owner reports BoostDeck working on a 2023 Supra, whose gearbox refused
 * DA12. 6000 is said to be the later gearbox's (Custom-ID6-Apps), not proven.
 * The others were read on other cars of BMW's, never yet on a Supra:
 * the wheels and the gearbox as NBTFoundry/nf-gauges has them (an F36, a
 * G31), the tyres as seblj06/idrive-circuit found them (an F87); the tyres and
 * the front axle's torque of the G30 as OBDb has them (docs/limits.md). */
struct Ask {
  const char* name;
  uint8_t ecu, service;
  uint16_t id;
  unsigned every_ms, keep_ms;
};
const Ask kAsks[kJobs] = {
    {"boost (4205)", 0x12, 0x22, 0x4205, 100, 1000},
    {"boost (87)", 0x12, 0x01, 0x87, 100, 1000},
    {"boost (70)", 0x12, 0x01, 0x70, 100, 1000},
    {"boost (0B)", 0x12, 0x01, 0x0B, 100, 1000},
    {"wheel speeds", 0x29, 0x22, 0xDBE4, 100, 1000},
    {"air pressure (4201)", 0x12, 0x22, 0x4201, 30000, 0},
    {"air pressure (33)", 0x12, 0x01, 0x33, 30000, 0},
    {"intake air", 0x12, 0x01, 0x0F, 2000, 15000},
    {"charge air", 0x12, 0x01, 0x77, 2000, 15000},
    {"gearbox oil (6000)", 0x18, 0x22, 0x6000, 3000, 15000},
    {"gearbox oil (DA12)", 0x18, 0x22, 0xDA12, 3000, 15000},
    {"torque reference", 0x12, 0x01, 0x63, 60000, 0},
    {"torque", 0x12, 0x01, 0x62, 100, 1000},
    {"fuel type", 0x12, 0x01, 0x51, 5000, 0},
    {"transfer case", 0x19, 0x22, 0xF150, 5000, 0},
    {"car model", 0x12, 0x22, 0xF190, 2000, 0},
    {"front axle torque", 0x19, 0x22, 0x4003, 200, 1000},
    {"front axle torque (DB32)", 0x19, 0x22, 0xDB32, 200, 1000},  // a G30's
    {"xDrive state", 0x29, 0x22, 0xDBE1, 5000, 15000},
    // SAE J1979's: the pedal's travel; its sensor, which does not begin at 0.
    {"accelerator (5A)", 0x12, 0x01, 0x5A, 100, 1000},
    {"accelerator (49)", 0x12, 0x01, 0x49, 100, 1000},
    {"shift program (4423)", 0x18, 0x22, 0x4423, 500, 3000},  // an 8HP's, as nf-gauges found on an F36
    {"gear lever (DA27)", 0x18, 0x22, 0xDA27, 500, 3000},
    {"outside air", 0x12, 0x01, 0x46, 10000, 120000},
    // A sensor speaks seldom, and sleeps when the car stands.
    {"tyre FL", 0x29, 0x22, 0xDC98, 5000, 600000},
    {"tyre FR", 0x29, 0x22, 0xDC99, 5000, 600000},
    {"tyre RL", 0x29, 0x22, 0xDC9A, 5000, 600000},
    {"tyre RR", 0x29, 0x22, 0xDC9B, 5000, 600000},
};
const int kTries = 3;  // of a question asked once
// The VIN is in most computers: the engine's twice, the gearbox's, the stability control's.
const uint8_t kModelEcus[] = {0x12, 0x12, 0x18, 0x29};
const int kModelTries = sizeof(kModelEcus);
const unsigned kTimeoutMs = 500, kRefusedMs = 60000, kSilentMs = 3000;

unsigned big16(const uint8_t* d) { return static_cast<unsigned>(d[0]) << 8 | d[1]; }

void sleep_ms(long ms) {
  struct timespec ts = {0, ms * 1000000L};
  nanosleep(&ts, NULL);
}

}  // namespace

size_t job_request(int job, uint8_t* ecu, uint8_t uds[3]) {
  const Ask& ask = kAsks[job];
  *ecu = ask.ecu;
  uds[0] = ask.service;
  if (ask.service == 0x01) {
    uds[1] = static_cast<uint8_t>(ask.id);
    return 2;
  }
  uds[1] = static_cast<uint8_t>(ask.id >> 8);
  uds[2] = static_cast<uint8_t>(ask.id & 0xFF);
  return 3;
}

int job_decode(int job, const uint8_t* answer, size_t size, float out[4]) {
  uint8_t ecu, uds[3];
  const size_t head = job_request(job, &ecu, uds);
  if (size <= head || answer[0] != (uds[0] | 0x40) || memcmp(answer + 1, uds + 1, head - 1) != 0) return 0;
  const uint8_t* d = answer + head;
  const size_t n = size - head;
  switch (job) {
    case kJobPressureBmw:  // 1/128 kPa
      if (n != 2) return 0;
      out[0] = static_cast<float>(big16(d)) / 128.0f;
      return out[0] >= 10 && out[0] <= 450 ? 1 : 0;
    case kJobOutsideAirBmw:  // 1/256 kPa
      if (n != 2) return 0;
      out[0] = static_cast<float>(big16(d)) / 256.0f;
      return out[0] >= 50 && out[0] <= 115 ? 1 : 0;
    case kJobPressure87:  // which sensors there are, then A's and B's in 1/32 kPa
      if (n < 5 || !(d[0] & 0x01)) return 0;
      out[0] = static_cast<float>(big16(d + 1)) / 32.0f;
      return out[0] > 0 ? 1 : 0;
    case kJobPressure70:  // the same, A's sensor after its target
      if (n < 5 || !(d[0] & 0x02)) return 0;
      out[0] = static_cast<float>(big16(d + 3)) / 32.0f;
      return out[0] > 0 ? 1 : 0;
    case kJobPressure0B:
      // One byte: it ends at 255 kPa, so a full one may be more.
      out[0] = d[0];
      return d[0] > 0 && d[0] < 255 ? 1 : 0;
    case kJobOutsideAir:
      out[0] = d[0];
      return d[0] >= 50 && d[0] <= 115 ? 1 : 0;
    case kJobIntake:
      out[0] = static_cast<float>(d[0]) - 40.0f;
      return d[0] > 0 && d[0] < 255 ? 1 : 0;
    case kJobCharge:  // which sensors there are (two on each bank), then a byte each
      if (n < 5) return 0;
      for (int i = 0; i < 4; ++i) {
        if (!(d[0] & 1 << i) || d[1 + i] == 0 || d[1 + i] == 255) continue;
        out[0] = static_cast<float>(d[1 + i]) - 40.0f;
        return 1;
      }
      return 0;
    case kJobGearbox:  // one byte; 0, 40 and 255 are an unused value's
      if (n != 1 || d[0] == 0 || d[0] == 40 || d[0] == 255) return 0;
      out[0] = static_cast<float>(d[0]) - 40.0f;
      return 1;
    case kJobTorqueReference:
      if (n != 2) return 0;
      out[0] = static_cast<float>(big16(d));
      return out[0] >= 100 && out[0] <= 2000 ? 1 : 0;
    case kJobTorque:
      if (n != 1) return 0;
      out[0] = static_cast<float>(d[0]) - 125.0f;
      return 1;
    case kJobFuelType:  // SAE J1979: 1 petrol, 4 diesel, ...
      out[0] = d[0];
      return d[0] > 0 && d[0] < 255 ? 1 : 0;
    case kJobTransferCase:  // its diagnostic index: that it has one is enough
      out[0] = 1;
      return n >= 3 ? 1 : 0;
    case kJobCarModel:  // the VIN: only whether it names a known model
      out[0] = 1;
      return model_of_vin(reinterpret_cast<const char*>(d), n) ? 1 : 0;
    case kJobFrontTorque:  // Nm + 2500, then 2 for a valid signal
      if (n != 3 || d[2] != 2) return 0;
      out[0] = static_cast<float>(big16(d)) - 2500.0f;
      return 1;
    case kJobFrontTorqueG:  // a quarter Nm, signed; 2 for a valid signal; the target; the clutch's state
      if (n != 8 || big16(d + 2) != 2) return 0;
      out[0] = static_cast<float>(static_cast<int16_t>(big16(d))) / 4.0f;
      return 1;
    case kJobXdriveOn:
      out[0] = d[0];
      return n == 1 && d[0] <= 1 ? 1 : 0;
    case kJobPedal:
    case kJobPedalSensor:
      if (n != 1) return 0;
      out[0] = static_cast<float>(d[0]) * 100.0f / 255.0f;
      return 1;
    case kJobLever:
      if (n != 6) return 0;  // another gearbox's layout
      out[0] = static_cast<float>(big16(d + 2));
      return out[0] <= 7 ? 1 : 0;
    case kJobProgram:
      if (n != 2) return 0;
      out[0] = static_cast<float>(big16(d));
      return out[0] <= 15 ? 1 : 0;
    case kJobOutside:
      out[0] = static_cast<float>(d[0]) - 40.0f;
      return n == 1 && d[0] > 0 && d[0] < 255 ? 1 : 0;
    case kJobGearboxOld: {
      if (n != 2) return 0;  // another gearbox's layout
      const int raw = static_cast<int>(big16(d));
      out[0] = static_cast<float>(raw) - 48.0f;
      return raw > 0 && raw < 248 ? 1 : 0;
    }
    case kJobWheels:  // 1/100 km/h
      if (n < 8) return 0;
      for (int i = 0; i < 4; ++i) {
        const unsigned raw = big16(d + 2 * i);
        if (raw > 40000) return 0;
        out[i] = static_cast<float>(raw) / 100.0f;
      }
      return 4;
    default: {  // a tyre: at 5 its pressure in mbar, at 7 its degrees
      if (n == 24) {
        // The G series' record: high byte first, Fahrenheit, at 8 the pressure it should have.
        const unsigned mbar = big16(d + 5), target = big16(d + 8);
        if (mbar < 300 || mbar > 6000 || d[7] == 255) return 0;  // asleep
        out[0] = static_cast<float>(mbar) / 1000.0f;
        out[1] = (static_cast<float>(d[7]) - 32.0f) / 1.8f;
        out[2] = static_cast<float>(target) / 1000.0f;
        return target >= 1000 && target <= 5000 ? 3 : 2;
      }
      // The F series' longer one: low byte first, Celsius.
      if (n < 16) return 0;
      const unsigned mbar = static_cast<unsigned>(d[5]) | static_cast<unsigned>(d[6]) << 8;
      if (mbar < 300 || mbar > 6000 || d[7] >= 127) return 0;  // 6300 and 127: asleep
      out[0] = static_cast<float>(mbar) / 1000.0f;
      out[1] = d[7];
      return 2;
    }
  }
}

ControlUnits::ControlUnits()
    : started_(false), stop_(false), wheels_(false), pedal_(false), transfer_(false), model_wanted_(false), diesel_(false), transfer_case_(false), model_(NULL), outside_air_(0), torque_reference_(0), program_(-1), pedal_low_(100), pedal_high_(75), silent_(0) {
  pthread_mutex_init(&mutex_, NULL);
  memset(values_, 0, sizeof(values_));
  memset(next_ms_, 0, sizeof(next_ms_));
  memset(refused_, 0, sizeof(refused_));
  memset(answered_, 0, sizeof(answered_));
  memset(tries_, 0, sizeof(tries_));
}

ControlUnits::~ControlUnits() {
  stop();
  pthread_mutex_destroy(&mutex_);
}

bool ControlUnits::start() {
  if (started_) return true;
  if (!diag_.init()) return false;
  if (pthread_create(&thread_, NULL, &ControlUnits::run_thread, this) != 0) return false;
  started_ = true;
  return true;
}

void ControlUnits::stop() {
  if (!started_) return;
  stop_ = true;
  diag_.cancel();
  pthread_join(thread_, NULL);
  started_ = false;
}

void* ControlUnits::run_thread(void* self) {
  static_cast<ControlUnits*>(self)->run();
  return NULL;
}

void ControlUnits::run() {
  while (!stop_) {
    // The one that has waited longest past its time.
    const uint64_t now = nbt::app::monotonic_ms();
    int job = -1;
    for (int i = 0; i < kJobs; ++i) {
      if (next_ms_[i] > now || (i == kJobWheels && !wheels_)) continue;
      if ((i == kJobPedal || i == kJobPedalSensor || i == kJobProgram || i == kJobLever) && !pedal_) continue;
      if ((i == kJobFrontTorque || i == kJobFrontTorqueG || i == kJobXdriveOn) && !(wheels_ && transfer_case_)) continue;
      if (i == kJobFuelType || i == kJobTransferCase || i == kJobCarModel) {
        // Only while the computers answer, a few times, until one tells.
        if (silent_ || !(answered_[kJobIntake] || answered_[kJobPressureBmw] || answered_[kJobTorque])) continue;
        if (answered_[i] || tries_[i - kJobFuelType] >= (i == kJobCarModel ? kModelTries : kTries)) continue;
        if ((i == kJobTransferCase && !transfer_) || (i == kJobCarModel && !model_wanted_)) continue;
      }
      if (job < 0 || next_ms_[i] < next_ms_[job]) job = i;
    }
    if (job < 0) {
      sleep_ms(10);
      continue;
    }
    ask(job, now);
    // Nothing answers (ignition off, no way to the computers): ask seldom.
    for (unsigned waited = 0; silent_ >= 3 && waited < kSilentMs && !stop_; waited += 50) sleep_ms(50);
  }
}

void ControlUnits::ask(int job, uint64_t now_ms) {
  uint8_t ecu, uds[3], answer[64];
  size_t size = 0;
  const size_t length = job_request(job, &ecu, uds);
  if (job == kJobCarModel) ecu = kModelEcus[tries_[job - kJobFuelType]];
  const nbt::app::Diag::Status status =
      diag_.request(ecu, uds, length, answer, sizeof(answer), &size, kTimeoutMs);
  next_ms_[job] = now_ms + kAsks[job].every_ms;
  if (status == nbt::app::Diag::kCancelled) return;
  const bool once = job == kJobFuelType || job == kJobTransferCase || job == kJobCarModel;
  if (once) {
    // Silence here means a car without that computer, not a car asleep.
    if (++tries_[job - kJobFuelType] == (job == kJobCarModel ? kModelTries : kTries)) nbt::app::log_info("car computers: %s asked", kAsks[job].name);
    if (status != nbt::app::Diag::kOk) return;
  }
  if (status != nbt::app::Diag::kOk) {
    if (++silent_ == 3)
      nbt::app::log_info("car computers: no answer (status %d)", static_cast<int>(status));
    return;
  }
  silent_ = 0;
  float values[4];
  const int count = job_decode(job, answer, size, values);
  if (job == kJobCarModel) {
    if (count > 0) model_ = model_of_vin(reinterpret_cast<const char*>(answer) + 3, size - 3);
    memset(answer + 1, 0, sizeof(answer) - 1);  // no copy of the VIN stays
  }
  if (count > 0) {
    refused_[job] = 0;
    if (!answered_[job]) nbt::app::log_info("car computers: %s ok", kAsks[job].name);
    answered_[job] = true;
    store(job, values, count, now_ms);
    return;
  }
  // Not known to this car's computer, or a tyre asleep: after three times, seldom.
  if (++refused_[job] < 3) return;
  if (refused_[job] == 3)
    nbt::app::log_info("car computers: %s gives nothing (%02x, %u bytes)", kAsks[job].name,
                       size ? answer[0] : 0, static_cast<unsigned>(size));
  if (job < kJobTyre) next_ms_[job] = now_ms + kRefusedMs;
}

void ControlUnits::store(int job, const float* values, int count, uint64_t now_ms) {
  if (job == kJobOutsideAir || job == kJobOutsideAirBmw) {
    outside_air_ = values[0];
    if (job == kJobOutsideAirBmw) next_ms_[kJobOutsideAir] = now_ms + kRefusedMs;
    return;
  }
  if (job == kJobFuelType) {
    diesel_ = values[0] > 3.5f && values[0] < 4.5f;
    return;
  }
  if (job == kJobTransferCase) {
    transfer_case_ = true;
    return;
  }
  if (job == kJobCarModel) return;
  if (job == kJobProgram) {
    program_ = static_cast<int>(values[0]);
    return;
  }
  if (job == kJobTorqueReference) {
    torque_reference_ = values[0];
    return;
  }
  int first = job == kJobIntake                               ? kIntake
              : job == kJobCharge                             ? kCharge
              : job == kJobGearbox || job == kJobGearboxOld ? kGearbox
              : job == kJobWheels                             ? kWheel
              : job == kJobFrontTorque || job == kJobFrontTorqueG ? kFrontTorque
              : job == kJobXdriveOn                           ? kXdriveOn
              : job == kJobPedal || job == kJobPedalSensor    ? kPedal
              : job == kJobLever                              ? kLever
              : job == kJobOutside                            ? kOutside
                                                              : kBoost;
  int step = 1;
  float shown[4];
  memcpy(shown, values, sizeof(float) * static_cast<size_t>(count));
  if (job <= kJobPressure0B) {
    // The best way that answers is enough.
    for (int i = job + 1; i <= kJobPressure0B; ++i) next_ms_[i] = now_ms + kRefusedMs;
    if (outside_air_ <= 0) return;  // boost is above the air's pressure: not known yet
    shown[0] -= outside_air_;
  } else if (job == kJobTorque) {
    if (torque_reference_ <= 0) return;
    first = kTorque;
    shown[0] *= torque_reference_ / 100.0f;
  } else if (job == kJobLever) {
    // 0 and 3: D; 4 to 6: the gate to its left, sport and manual alike, which
    // the program tells apart; 7: M.
    const int lever = static_cast<int>(shown[0]);
    const bool sport = program_ == 2 || program_ == 3, manual = program_ == 0 || program_ == 8;
    if (program_ < 0) return;
    const int mode = lever == 0 || lever == 3 ? kLeverDrive : lever == 7 ? kLeverManual : lever < 4 ? 0
                     : sport ? kLeverSport : manual ? kLeverManual : 0;
    if (!mode) return;
    shown[0] = static_cast<float>(mode);
  } else if (job == kJobFrontTorque || job == kJobFrontTorqueG) {
    next_ms_[job == kJobFrontTorque ? kJobFrontTorqueG : kJobFrontTorque] = now_ms + kRefusedMs;
  } else if (job == kJobPedal) {
    next_ms_[kJobPedalSensor] = now_ms + kRefusedMs;
  } else if (job == kJobPedalSensor) {
    // From the least it gave (the foot off) to the most, at least 75%.
    if (shown[0] < pedal_low_) pedal_low_ = shown[0];
    if (shown[0] > pedal_high_) pedal_high_ = shown[0];
    shown[0] = pedal_high_ > pedal_low_ ? (shown[0] - pedal_low_) / (pedal_high_ - pedal_low_) * 100 : 0;
  } else if (job == kJobGearbox) {
    next_ms_[kJobGearboxOld] = now_ms + kRefusedMs;
  } else if (job >= kJobTyre) {
    first = kTyre + job - kJobTyre;
    step = kTyreTemp - kTyre;
  }
  pthread_mutex_lock(&mutex_);
  for (int i = 0; i < count; ++i) {
    const int channel = first + i * step;
    if (!plausible(static_cast<Channel>(channel), static_cast<double>(shown[i]))) continue;
    values_[channel].value = shown[i];
    values_[channel].until_ms = now_ms + kAsks[job].keep_ms;
  }
  pthread_mutex_unlock(&mutex_);
}

int ControlUnits::read(uint64_t now_ms, Readings* out) {
  int count = 0;
  pthread_mutex_lock(&mutex_);
  for (int i = kCarDataChannels; i < kChannels; ++i) {
    out->at[i].ok = values_[i].until_ms > now_ms;
    out->at[i].value = out->at[i].ok ? values_[i].value : 0;
    if (out->at[i].ok) ++count;
  }
  static const int kBoth[] = {kTorque, kOutside};  // among iDrive's channels
  for (int i = 0; i < 2; ++i) {
    const int channel = kBoth[i];
    if (out->at[channel].ok || values_[channel].until_ms <= now_ms) continue;
    out->at[channel].ok = true;
    out->at[channel].value = values_[channel].value;
    ++count;
  }
  pthread_mutex_unlock(&mutex_);
  return count;
}

}  // namespace supra
