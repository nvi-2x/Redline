// SPDX-License-Identifier: MPL-2.0
#include "car.hpp"

#include <string.h>

namespace supra {

namespace {

/* BMW and MINI models that came with an NBT EVO, and the Supra. What has a
 * source, and what is only rounded, is in docs/limits.md; the driver can
 * choose the shift point, redline and tire target. */
const Model kModels[] = {
    {"J29", kBodySupra, 'r', 2.47f, 15.1f, 52, 6500, 7000, 38},
    // 1 and 2 series, rear-driven.
    {"F20", kBodyHatch, 'x', 2.69f, 15, 52, 6500, 7000, 35},
    {"F21", kBodyHatch, 'x', 2.69f, 15, 52, 6500, 7000, 35},
    {"F22", kBodyCoupe, 'x', 2.69f, 15, 52, 6500, 7000, 35},
    {"F23", kBodyCoupe, 'x', 2.69f, 15, 52, 6500, 7000, 35},
    {"F87", kBodyCoupe, 'r', 2.69f, 15, 52, 6500, 7000, 35},
    // 3 and 4 series.
    {"F30", kBodySedan, 'x', 2.81f, 15, 60, 6500, 7000, 35},
    {"F35", kBodySedan, 'x', 2.92f, 15, 60, 6500, 7000, 35},
    {"F31", kBodyWagon, 'x', 2.81f, 15, 60, 6500, 7000, 35},
    {"F34", kBodyHatch, 'x', 2.92f, 15, 60, 6500, 7000, 35},
    {"F32", kBodyCoupe, 'x', 2.81f, 15, 60, 6500, 7000, 35},
    {"F33", kBodyCoupe, 'x', 2.81f, 15, 60, 6500, 7000, 35},
    {"F36", kBodySedan, 'x', 2.81f, 15, 60, 6500, 7000, 35},
    {"F80", kBodySedan, 'r', 2.81f, 15, 60, 7300, 7600, 35},
    {"F82", kBodyCoupe, 'r', 2.81f, 15, 60, 7300, 7600, 35},
    {"F83", kBodyCoupe, 'r', 2.81f, 15, 60, 7300, 7600, 35},
    // 5, 6 and 7 series.
    {"F10", kBodySedan, 'x', 2.97f, 15, 70, 6500, 7000, 35},
    {"F11", kBodyWagon, 'x', 2.97f, 15, 70, 6500, 7000, 35},
    {"F06", kBodySedan, 'x', 2.97f, 15, 70, 6500, 7000, 35},
    {"F12", kBodyCoupe, 'x', 2.86f, 15, 70, 6500, 7000, 35},
    {"F13", kBodyCoupe, 'x', 2.86f, 15, 70, 6500, 7000, 35},
    {"G30", kBodySedan, 'x', 2.98f, 15, 68, 6500, 7000, 35},
    {"G38", kBodySedan, 'x', 3.11f, 15, 68, 6500, 7000, 35},
    {"G31", kBodyWagon, 'x', 2.98f, 15, 68, 6500, 7000, 35},
    {"F90", kBodySedan, 'a', 2.98f, 14.3f, 76, 6600, 7000, 35},
    {"G32", kBodyHatch, 'x', 3.07f, 15, 68, 6500, 7000, 35},
    {"G11", kBodySedan, 'x', 3.07f, 15, 78, 6500, 7000, 35},
    {"G12", kBodySedan, 'x', 3.21f, 15, 78, 6500, 7000, 35},
    // X models with the engine lengthways.
    {"F25", kBodySuv, 'x', 2.81f, 16, 67, 6500, 7000, 35},
    {"F26", kBodySuv, 'x', 2.81f, 16, 67, 6500, 7000, 35},
    {"F15", kBodySuv, 'x', 2.93f, 16, 85, 6500, 7000, 35},
    {"F16", kBodySuv, 'x', 2.93f, 16, 85, 6500, 7000, 35},
    {"F85", kBodySuv, 'a', 2.93f, 16, 85, 6500, 7000, 35},
    {"F86", kBodySuv, 'a', 2.93f, 16, 85, 6500, 7000, 35},
    {"G01", kBodySuv, 'x', 2.86f, 16, 65, 6500, 7000, 35},
    {"G08", kBodySuv, 'x', 2.86f, 16, 65, 6500, 7000, 35},
    {"G02", kBodySuv, 'x', 2.86f, 16, 65, 6500, 7000, 35},
    {"F97", kBodySuv, 'a', 2.86f, 16, 65, 6800, 7300, 35},
    {"F98", kBodySuv, 'a', 2.86f, 16, 65, 6800, 7300, 35},
    // The engine across: front-driven, or all four.
    {"F39", kBodySuv, 'f', 2.67f, 16, 51, 6000, 6500, 35},
    {"F45", kBodyHatch, 'f', 2.67f, 16, 51, 6000, 6500, 35},
    {"F46", kBodyWagon, 'f', 2.78f, 16, 51, 6000, 6500, 35},
    {"F48", kBodySuv, 'f', 2.67f, 15.7f, 61, 6000, 6500, 35},
    {"F49", kBodySuv, 'f', 2.78f, 16, 51, 6000, 6500, 35},
    {"F52", kBodySedan, 'f', 2.67f, 16, 51, 6000, 6500, 35},
    {"F54", kBodyWagon, 'f', 2.67f, 15, 48, 6000, 6500, 35},
    {"F55", kBodyHatch, 'f', 2.57f, 15, 40, 6000, 6500, 35},
    {"F56", kBodyHatch, 'f', 2.50f, 15, 40, 6000, 6500, 35},
    {"F57", kBodyHatch, 'f', 2.50f, 15, 40, 6000, 6500, 35},
    {"F60", kBodySuv, 'f', 2.67f, 15, 51, 6000, 6500, 35},
};

/* A car that is not in the list. */
const Model kUnknown = {"", kBodySedan, 'x', 2.81f, 15, 60, 6500, 7000, 35};

/* The M550i xDrive as sold from 2017 to 2019: BMW's data sheet (docs/limits.md),
 * but for the redline. 35 psi in front, 41 behind on its 19 inch wheels. */
const Model kM550i = {"G30", kBodyM550i, 'a', 2.975f, 16.3f, 68, 6000, 6500, 35};

/* Engines of their own; the others are kUsual's by their cylinders. */
const struct {
  char code[4];
  int cylinders;
  Engine engine;
} kEngines[] = {
    {"J29", 6, {500, 285, 0}}, {"J29", 4, {400, 190, 0}}, {"F87", 6, {465, 272, 0}}, {"F80", 6, {550, 317, 1}},
    {"F82", 6, {550, 317, 1}}, {"F83", 6, {550, 317, 1}}, {"F90", 8, {750, 441, 2}}, {"F85", 8, {750, 423, 2}},
    {"F86", 8, {750, 423, 2}}, {"G30", 8, {650, 340, 1}}, {"F97", 6, {600, 353, 1}}, {"F98", 6, {600, 353, 1}},
};
const struct {
  int cylinders;
  Engine petrol, diesel;
} kUsual[] = {
    {3, {220, 100, 0}, {270, 85, 2}},
    {4, {350, 185, 0}, {400, 140, 2}},
    {6, {450, 240, 0}, {620, 195, 2}},
    {8, {650, 330, 0}, {740, 230, 2}},
    {12, {800, 448, 0}, {800, 448, 0}},
};

const Choice kChoices[] = {
    {"supra", "J29", 6}, {"1series", "F20", 4}, {"2series", "F22", 4}, {"m2", "F87", 6},
    {"3series", "F30", 4}, {"3wagon", "F31", 4}, {"4series", "F32", 4}, {"m4", "F82", 6},
    {"5series", "G30", 6}, {"m550i", "G30", 8}, {"m5", "F90", 8}, {"7series", "G11", 6}, {"x1", "F48", 4},
    {"x3", "G01", 4}, {"x5", "F15", 6}, {"mini", "F56", 3},
};

}  // namespace

const Model& model_of(const char* text) {
  if (!*text) return kModels[0];
  for (size_t i = 0; i < sizeof(kModels) / sizeof(kModels[0]); ++i) {
    // The code alone or before its "-": "F300" is no F30.
    const char after = strncmp(text, kModels[i].code, 3) == 0 ? text[3] : 'x';
    if (after == '-' || after == '\0' || after == '_' || after == ' ') return kModels[i];
  }
  return kUnknown;
}

const Model& variant_of(const Model& model, int cylinders) {
  return cylinders == 8 && !strcmp(model.code, kM550i.code) ? kM550i : model;
}

const Model* model_of_vin(const char* vin, size_t size) {
  // docs/limits.md, "Which car". Its 530e and later years are not listed there.
  static const char kG30[][4] = {"JA5", "JA7", "JB3", "JB5", "JC3", "JC5", "JC9", "JD1", "JD3", "JD9", "JE3", "JE5", "JE7"};
  if (size != 17 || strncmp(vin, "WBA", 3) != 0) return NULL;
  if (!strncmp(vin + 3, "JB9", 3)) return &kM550i;
  for (size_t i = 0; i < sizeof(kG30) / sizeof(kG30[0]); ++i)
    if (!strncmp(vin + 3, kG30[i], 3)) return &model_of("G30");
  return NULL;
}

const char* choice_key(const Model& model) {
  for (size_t i = 0; i < sizeof(kChoices) / sizeof(kChoices[0]); ++i)
    if (&variant_of(model_of(kChoices[i].code), kChoices[i].cylinders) == &model) return kChoices[i].key;
  return NULL;
}

const char* model_name(const Model& model) { return &model == &kM550i ? "M550i" : model.code; }

int rear_psi_more(const Model& model) { return &model == &kM550i ? 6 : 0; }

bool has_tyre_targets(const Model& model) {
  static const char* const kCodes[] = {"G30", "G31", "G11", "G12"};
  for (size_t i = 0; i < sizeof(kCodes) / sizeof(kCodes[0]); ++i)
    if (!strcmp(model.code, kCodes[i])) return true;
  return false;
}

bool has_drive_modes(const Model& model) { return !strcmp(model.code, "G30"); }

const Choice* choice_of(const char* key) {
  for (size_t i = 0; i < sizeof(kChoices) / sizeof(kChoices[0]); ++i)
    if (!strcmp(key, kChoices[i].key)) return &kChoices[i];
  return NULL;
}

bool operator==(const CarLook& a, const CarLook& b) {
  return a.body == b.body && a.across == b.across && a.front == b.front && a.rear == b.rear &&
         a.cylinders == b.cylinders;
}

int usual_cylinders(const Model& model) {
  if (&model == &kM550i) return 8;
  for (size_t i = 0; i < sizeof(kChoices) / sizeof(kChoices[0]); ++i)
    if (!strcmp(kChoices[i].code, model.code)) return kChoices[i].cylinders;
  for (size_t i = 0; i < sizeof(kEngines) / sizeof(kEngines[0]); ++i)
    if (!strcmp(kEngines[i].code, model.code)) return kEngines[i].cylinders;
  return 4;
}

CarLook look_of(const Model& model, DriveChoice choice, bool transfer_case, int cylinders) {
  CarLook look;
  look.body = model.body;
  look.across = model.drive == 'f';
  const bool all = choice == kDriveAll || (choice == kDriveAuto && (model.drive == 'a' || transfer_case));
  look.front = all || look.across;
  look.rear = all || !look.across;
  if (choice == kDriveRear) look.front = false, look.rear = true;
  look.cylinders = cylinders ? cylinders : usual_cylinders(model);
  return look;
}

Engine engine_of(const Model& model, int cylinders, bool diesel) {
  for (size_t i = 0; !diesel && i < sizeof(kEngines) / sizeof(kEngines[0]); ++i)
    if (!strcmp(kEngines[i].code, model.code) && kEngines[i].cylinders == cylinders) return kEngines[i].engine;
  size_t i = 0;
  while (i + 1 < sizeof(kUsual) / sizeof(kUsual[0]) && kUsual[i].cylinders < cylinders) ++i;
  return diesel ? kUsual[i].diesel : kUsual[i].petrol;
}

const char* body_name(Body body) {
  static const char* const kNames[kBodies] = {"Supra", "hatchback", "coupe", "sedan", "wagon", "SUV", "M550i"};
  return kNames[body];
}

}  // namespace supra
