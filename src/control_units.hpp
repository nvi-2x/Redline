// SPDX-License-Identifier: MPL-2.0
/* What iDrive's car data has not: boost, gearbox oil, charge and intake
 * air, wheel speeds, tyres; torque. Asked of the car's computers through NBT Manager
 * (capability `diag`), on a thread of its own because an answer takes time.
 * Only two kinds of request exist here, both reads: OBD current data (01) and
 * read data by identifier (22). The signed package allows no other. */
#ifndef SUPRA_DASH_CONTROL_UNITS_HPP
#define SUPRA_DASH_CONTROL_UNITS_HPP

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

#include "car.hpp"
#include "nbt/app/diag.hpp"
#include "readings.hpp"

namespace supra {

/* The things asked for, in the order of kJobs. */
enum Job {
  kJobPressureBmw,  // the pressure behind the turbo: BMW's own way, then the standard ones
  kJobPressure87,
  kJobPressure70,
  kJobPressure0B,
  kJobWheels,
  kJobOutsideAirBmw,  // the air's pressure, which boost is counted from: two ways
  kJobOutsideAir,
  kJobIntake,
  kJobCharge,
  kJobGearbox,  // two ways
  kJobGearboxOld,
  kJobTorqueReference,  // what the torque's percent are of
  kJobTorque,
  kJobFuelType,      // once: a diesel?
  kJobTransferCase,  // once: xDrive?
  kJobCarModel,      // once: the model in the VIN, of the engine's computer or another
  kJobFrontTorque,   // what xDrive sends forward (two ways), and whether it is on
  kJobFrontTorqueG,
  kJobXdriveOn,
  kJobPedal,  // the accelerator: two ways
  kJobPedalSensor,
  kJobProgram,  // the gearbox's, then its lever: automatic, sport or manual
  kJobLever,
  kJobOutside,
  kJobTyre,  // four
  kJobs = kJobTyre + 4
};

/* The request for `job` in `uds` (3 bytes at most); its size. */
size_t job_request(int job, uint8_t* ecu, uint8_t uds[3]);

/* The values in the whole `answer` to `job`: up to four, metric (pressures of
 * the manifold and the air in kPa absolute; the torque in %, its reference in
 * Nm; a tyre: bar, degrees and, where the car tells it, the bar it should
 * have). How many;
 * 0 when the answer is a refusal, another one's or holds no value. */
int job_decode(int job, const uint8_t* answer, size_t size, float out[4]);

class ControlUnits {
 public:
  ControlUnits();
  ~ControlUnits();
  /* False when NBT Manager did not grant `diag`. */
  bool start();
  void stop();
  /* The wheels are asked for only while they are shown. */
  void want_wheels(bool wanted) { wheels_ = wanted; }
  /* The accelerator and the gear lever too. */
  void want_pedal(bool wanted) { pedal_ = wanted; }
  /* The transfer case only on a car that may have one: elsewhere nobody
   * answers, and that takes time. */
  void want_transfer_case(bool wanted) { transfer_ = wanted; }
  /* The model only where nothing else tells it. */
  void want_car_model(bool wanted) { model_wanted_ = wanted; }
  /* The one the VIN names, NULL while not known. */
  const Model* car_model() const { return model_; }
  /* What was found so far; both stay once true. */
  bool diesel() const { return diesel_; }
  bool transfer_case() const { return transfer_case_; }
  /* Adds the values still current at `now_ms`; how many. */
  int read(uint64_t now_ms, Readings* out);

 private:
  ControlUnits(const ControlUnits&);
  ControlUnits& operator=(const ControlUnits&);
  static void* run_thread(void* self);
  void run();
  void ask(int job, uint64_t now_ms);
  void store(int job, const float* values, int count, uint64_t now_ms);

  struct Value {
    float value;
    uint64_t until_ms;  // 0: none
  };
  nbt::app::Diag diag_;
  pthread_t thread_;
  pthread_mutex_t mutex_;
  bool started_;
  volatile bool stop_, wheels_, pedal_, transfer_, model_wanted_, diesel_, transfer_case_;
  const Model* volatile model_;
  Value values_[kChannels];  // under mutex_
  // The thread's own.
  uint64_t next_ms_[kJobs];
  int refused_[kJobs];
  bool answered_[kJobs];
  float outside_air_;  // kPa, 0: not known
  float torque_reference_;  // Nm, 0: not known
  int program_;  // the gearbox's shift program, -1: not known
  float pedal_low_, pedal_high_;  // what its sensor gave so far
  int silent_;
  int tries_[3];  // of the three that are asked once
};

}  // namespace supra

#endif  // SUPRA_DASH_CONTROL_UNITS_HPP
