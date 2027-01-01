// SPDX-License-Identifier: MPL-2.0
/* Which car this is: its picture, its drivetrain and the few numbers the
 * screens need. From the model code of the car's CarPlay configuration
 * ("J29-NBTEvo-0319": nbt/app/car_profile.hpp), from iDrive's engine.info and
 * from what the car's computers answer. Where those leave it open, from the
 * three characters of the VIN that name the model: the rest is not looked at,
 * and none of it is kept or logged. No drawing. */
#ifndef SUPRA_DASH_CAR_HPP
#define SUPRA_DASH_CAR_HPP

#include <stddef.h>

#include "readings.hpp"

namespace supra {

enum Body { kBodySupra, kBodyHatch, kBodyCoupe, kBodySedan, kBodyWagon, kBodySuv, kBodyM550i, kBodies };  // car_shapes[]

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
  int tyre_psi;               // cold; the front's where the axles differ (rear_psi_more)
};

/* The car of a CarPlay model text ("" or unknown makers' too): never NULL.
 * Without any text: the Supra, this application's first car. */
const Model& model_of(const char* text);
/* `model` with the engine it was found or chosen with: a G30 with eight
 * cylinders is the M550i, a car of its own here. Else `model` itself. */
const Model& variant_of(const Model& model, int cylinders);
/* The model by the characters 4 to 6 of a BMW's VIN ("JB9": an M550i), in the
 * 17 of `vin`; NULL when it is none of the G30 sedans known here. */
const Model* model_of_vin(const char* vin, size_t size);
/* What the settings page and the log call it: "G30", "M550i"; "" unknown. */
const char* model_name(const Model& model);
/* How much more the rear tyres should have than the front ones, psi. */
int rear_psi_more(const Model& model);
/* The stability control tells the pressure each tyre should have, and it is
 * the cold one (tyre records of 5 and 7 Series: docs/limits.md). */
bool has_tyre_targets(const Model& model);
/* driving.mode35up counts the driving modes as drive_mode_name() has them:
 * told for the G30 only. */
bool has_drive_modes(const Model& model);
/* The settings page's key for `model` ("m550i"), to remember it by; NULL: none. */
const char* choice_key(const Model& model);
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

/* The cylinders a model most often has. */
int usual_cylinders(const Model& model);

/* A diesel turns slower: these for `model`'s. */
const int kDieselShift = 4700, kDieselRedline = 5300;

const char* body_name(Body body);

}  // namespace supra

#endif  // SUPRA_DASH_CAR_HPP
