// SPDX-License-Identifier: MPL-2.0
#include "route.hpp"

#include <math.h>
#include <string.h>

#include "readings.hpp"

namespace supra {

void RouteReader::read(const nbt::app::CarData& car, float kmh, uint64_t now_ms, Route* out) {
  char left[201], time[201];
  if (!car.read("navigation.infoToFinalDestination", left, sizeof(left), NULL)) left[0] = '\0';
  if (!car.read("vehicle.time", time, sizeof(time), NULL)) time[0] = '\0';
  decode(left, time, kmh, now_ms, out);
}

void RouteReader::compare(float left, float kmh, uint64_t now_ms) {
  const uint64_t gap = now_ms - last_ms_;
  last_ms_ = now_ms;
  if (from_ <= 0 || kmh < 0 || gap > 2000 || left > from_ + 0.05f) {  // new, or another way
    from_ = left;
    driven_ = 0;
    return;
  }
  driven_ += kmh * static_cast<float>(gap) / 3600000;
  if (driven_ < 2) return;
  const float shrunk = from_ - left, ratio = shrunk > 0 ? driven_ / shrunk : 0;
  if (ratio > 1.5f && ratio < 1.72f) miles_ = true;
  if (ratio > 0.93f && ratio < 1.07f) miles_ = false;
  from_ = left;
  driven_ = 0;
}

void RouteReader::decode(const char* left, const char* time, float kmh, uint64_t now_ms,
                         Route* out) {
  memset(out, 0, sizeof(*out));
  double value, other;
  if (json_number(time, "hour", &value) && json_number(time, "minute", &other) && value >= 0 && value < 24 &&
      other >= 0 && other < 60) {
    out->clock_ok = true;
    out->clock = static_cast<int>(value) * 60 + static_cast<int>(other);
  }
  // Without a route there is nothing left of it.
  if (!json_number(left, "distance", &value) || !json_number(left, "remainingTime", &other) || value <= 0 ||
      other <= 0 || value > 1e7 || other >= 32767) {
    from_ = 0;
    return;
  }
  if (km_each_ <= 0) {
    static const float kPairs[4][2] = {{1, 1}, {0.001f, 1.0f / 60}, {0.001f, 1}, {1, 1.0f / 60}};
    for (int i = 0; i < 4; ++i) {
      const float pace = static_cast<float>(value / other) * kPairs[i][0] / kPairs[i][1] * 60;
      if (pace < 12 || pace > 130) continue;
      km_each_ = kPairs[i][0];
      minutes_each_ = kPairs[i][1];
    }
    if (km_each_ <= 0) return;
  }
  const float plain = static_cast<float>(value) * km_each_;
  compare(plain, kmh, now_ms);
  out->guided = true;
  out->km = miles_ ? plain * 1.609344f : plain;
  out->minutes = static_cast<int>(lround(other * static_cast<double>(minutes_each_)));
}

void demo_route(uint64_t now_ms, Route* out) {
  const float t = static_cast<float>(now_ms % 240000) / 1000;
  out->guided = out->clock_ok = true;
  out->km = 14.6f - t * 0.022f;
  out->minutes = 17 - static_cast<int>(t / 60);
  out->clock = 10 * 60 + 53 + static_cast<int>(t / 60);
}

}  // namespace supra
