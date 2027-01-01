/* SPDX-License-Identifier: MPL-2.0 */
/* A car from above in two sizes and where its axles are, in the picture's
 * units (200 x 440). Written by tools/make_car.py into car_image.c. */
#ifndef SUPRA_DASH_CAR_SHAPE_H
#define SUPRA_DASH_CAR_SHAPE_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

struct car_shape {
  const lv_image_dsc_t *large, *small;
  const lv_image_dsc_t *rear_tyre_large, *rear_tyre_small; /* wider than the front ones on some cars */
  float front, rear, side; /* the axles' y; the tyres' distance from the middle */
};
/* In the order of supra::Body (car.hpp). */
extern const struct car_shape car_shapes[];
extern const lv_image_dsc_t tyre_image_large, tyre_image_small;

#ifdef __cplusplus
}
#endif

#endif
