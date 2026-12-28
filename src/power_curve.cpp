// SPDX-License-Identifier: MPL-2.0
#include "power_curve.hpp"

#include <math.h>

namespace supra {

namespace {
const uint64_t kPauseMs = 500;
const float kLeapRpm = 600, kLeapNm = 250;
}  // namespace

void PowerCurve::clear() {
  for (int i = 0; i < kPoints; ++i) nm_[i] = -1;
  last_rpm_ = last_nm_ = best_nm_ = best_nm_rpm_ = best_kw_ = best_kw_rpm_ = 0;
  last_ms_ = 0;
  has_last_ = false;
  ++version_;
}

void PowerCurve::add(float rpm, float nm, uint64_t now_ms) {
  if (nm <= 0 || rpm < kFirst || rpm > kLast) {
    has_last_ = false;
    return;
  }
  const bool joined = has_last_ && now_ms - last_ms_ <= kPauseMs && fabsf(rpm - last_rpm_) <= kLeapRpm &&
                      fabsf(nm - last_nm_) <= kLeapNm;
  const float rpm0 = last_rpm_, nm0 = last_nm_;
  last_rpm_ = rpm, last_nm_ = nm, last_ms_ = now_ms, has_last_ = true;
  if (!joined) return;
  if (nm > best_nm_) {
    best_nm_ = nm, best_nm_rpm_ = rpm;
    ++version_;
  }
  if (power_kw(nm, rpm) > best_kw_) {
    best_kw_ = power_kw(nm, rpm), best_kw_rpm_ = rpm;
    ++version_;
  }
  const float low = rpm < rpm0 ? rpm : rpm0, high = rpm < rpm0 ? rpm0 : rpm;
  for (int i = static_cast<int>(ceilf((low - kFirst) / kStep)); i < kPoints; ++i) {
    const float at = static_cast<float>(PowerCurve::rpm(i));
    if (at > high) break;
    const float value = high > low ? nm0 + (nm - nm0) * (at - rpm0) / (rpm - rpm0) : nm;
    if (value <= nm_[i]) continue;
    nm_[i] = value;
    ++version_;
  }
}

}  // namespace supra
