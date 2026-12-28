// SPDX-License-Identifier: MPL-2.0
/* Which car this is: its picture, its drivetrain and the few numbers the
 * screens need. From the model code of the car's CarPlay configuration
 * ("J29-NBTEvo-0319": nbt/app/car_profile.hpp), from iDrive's engine.info and
 * from what the car's computers answer. Never from the VIN. No drawing. */
#ifndef SUPRA_DASH_CAR_HPP
#define SUPRA_DASH_CAR_HPP

#include <stddef.h>

#include "readings.hpp"

namespace supra {

enum Body { kBodySupra, kBodyHatch, kBodyCoupe, kBodySedan, kBodyWagon, kBodySuv, kBodies };  // car_shapes[]

/* What a model has always. */
struct Model {
  char code[4];  // "J29"; "" for a car that is not in the list
  Body body;
  /* 'r' rear-driven, 'a' all four, 'x' rear or xDrive, 'f' front-driven or
   * all four with the engine across. */
  char drive;
  float wheelbase, steering;  // m; steering wheel degrees per wheel degree
  int tank;                   // litres
  int shift, redline;         // rpm, a petrol engine's; the driver can choose others
  int tyre_psi;
};

/* The car of a CarPlay model text ("" or unknown makers' too): never NULL.
 * Without any text: the Supra, this application's first car. */
const Model& model_of(const char* text);
/* The car the driver chose on the settings page (`key`: Options' values of
 * kCarIs), with the engine it is mostly seen with; NULL for "auto". */
struct Choice {
  const char* key;
  const char* code;
  int cylinders;
};
const Choice* choice_of(const char* key);

/* The car as drawn. */
struct CarLook {
  Body body;
  bool across, front, rear;  // the engine across; which axles are driven
  int cylinders;
};
bool operator==(const CarLook& a, const CarLook& b);

enum DriveChoice { kDriveAuto, kDriveRear, kDriveAll };
/* `transfer_case`: the car has one (it answered). `cylinders`: 0 unknown. */
CarLook look_of(const Model& model, DriveChoice choice, bool transfer_case, int cylinders);

/* The engine such a car has: M models and the Supra their own, the others the
 * usual one with that many cylinders. */
Engine engine_of(const Model& model, int cylinders, bool diesel);

/* The number of cylinders in iDrive's engine.info text; 0 when none. */
int cylinders_of(const char* text);

/* A diesel turns slower: these for `model`'s. */
const int kDieselShift = 4700, kDieselRedline = 5300;

const char* body_name(Body body);

}  // namespace supra

#endif  // SUPRA_DASH_CAR_HPP
