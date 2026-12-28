// SPDX-License-Identifier: MPL-2.0
/* What BMW's own navigation tells: what is left of the way, and the clock. The
 * turns: guidance.hpp. Not its map, and nothing of a phone's (CarPlay, Android
 * Auto): neither reaches an application. Never asked: where the car is. No
 * drawing. */
#ifndef SUPRA_DASH_ROUTE_HPP
#define SUPRA_DASH_ROUTE_HPP

#include <stddef.h>
#include <stdint.h>

#include "nbt/app/car_data.hpp"

namespace supra {

struct Route {
  bool guided, clock_ok;
  float km;       // guided: of the way left
  int minutes;    // guided: left
  int clock;      // minutes since midnight
};

class RouteReader {
 public:
  RouteReader() : km_each_(0), minutes_each_(0), miles_(false), from_(0), driven_(0), last_ms_(0) {}
  /* `kmh`: the car's speed, negative when unknown. */
  void read(const nbt::app::CarData& car, float kmh, uint64_t now_ms, Route* out);
  /* iDrive's texts, "" for one it has not given. */
  void decode(const char* left, const char* time, float kmh, uint64_t now_ms, Route* out);

 private:
  void compare(float left, float kmh, uint64_t now_ms);
  /* The units of iDrive's distance and time are not documented. Kilometres or
   * metres, minutes or seconds: only one pair makes a car's average speed.
   * Miles: found by the way the car itself covers meanwhile. 0: not yet. */
  float km_each_, minutes_each_;
  bool miles_;
  float from_, driven_;  // the distance left when the comparison began; driven since, km
  uint64_t last_ms_;
};

/* A simulated way, `now_ms` into it. */
void demo_route(uint64_t now_ms, Route* out);

}  // namespace supra

#endif  // SUPRA_DASH_ROUTE_HPP
