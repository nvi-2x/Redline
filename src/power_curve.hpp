// SPDX-License-Identifier: MPL-2.0
/* The torque curve of this drive: the most torque seen at each 100 rpm. The
 * numbers are the engine computer's own calculation, not a dyno's. */
#ifndef SUPRA_DASH_POWER_CURVE_HPP
#define SUPRA_DASH_POWER_CURVE_HPP

#include <stdint.h>

namespace supra {

/* Nm at `rpm`, in kW. */
inline float power_kw(float nm, float rpm) { return nm * rpm / 9549.3f; }

class PowerCurve {
 public:
  enum { kFirst = 1000, kLast = 8000, kStep = 100, kPoints = (kLast - kFirst) / kStep + 1 };
  PowerCurve() : version_(0) { clear(); }
  void clear();
  /* Two readings in a row fill what lies between them; not over a pause, nor
   * a leap (a gear change: torque and rpm are then not of the same moment). */
  void add(float rpm, float nm, uint64_t now_ms);
  /* Nm at point `i` (kFirst + i * kStep rpm); negative: none seen. */
  float torque(int i) const { return nm_[i]; }
  static int rpm(int i) { return kFirst + i * kStep; }
  /* Changes with the curve. */
  unsigned version() const { return version_; }
  /* 0 before the first. */
  float best_nm() const { return best_nm_; }
  float best_nm_rpm() const { return best_nm_rpm_; }
  float best_kw() const { return best_kw_; }
  float best_kw_rpm() const { return best_kw_rpm_; }

 private:
  float nm_[kPoints];
  float last_rpm_, last_nm_, best_nm_, best_nm_rpm_, best_kw_, best_kw_rpm_;
  uint64_t last_ms_;
  bool has_last_;
  unsigned version_;
};

}  // namespace supra

#endif  // SUPRA_DASH_POWER_CURVE_HPP
