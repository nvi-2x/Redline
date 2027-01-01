<!-- SPDX-License-Identifier: MPL-2.0 -->
# Where the zones and limits come from

None of these is a Toyota limit for the car's engine, and the car's own
warnings come first. "Our choice" means that no source was found.

| What | Values | Source |
| --- | --- | --- |
| Coolant, red | from 117 °C (243 °F) | BMW, Cooling Systems training manual, "System Protection": engine power reduction starts at 117, emergency from 125 (N54 engine; no such table found for the Supra's B58) [1] |
| Coolant, ideal | 80-110 °C (176-230 °F) | The same manual: BMW steers its engines to 90, 95, 104 or 108 °C. The margins are our choice |
| Oil, red | from 148 °C (298 °F) | The same manual: power reduction starts at 148, emergency from 158 (N54) [1] |
| Oil, ideal | 80-130 °C (176-266 °F) | Our choice, below that limit |
| Gearbox oil | ideal 70-100, red from 110 °C (158-212, 230 °F) | Weak: owners' forums and another app's default. ZF publishes only a filling temperature |
| Intake air | yellow above 50, red from 65 °C (122, 149 °F) | NBTFoundry/nf-gauges |
| Charge air (behind the intercooler) | yellow above 60, red from 75 °C (140, 167 °F) | NBTFoundry/nf-gauges; no figure found for the B58 |
| Tyre target | 38 psi (2.6 bar) cold, all four | Toyota, Supra owner's manual (from Jul. '21 production), 3.0 models, 255/35 and 275/35 ZR 19 [2]. The door label counts |
| Tyre, red | 25% below the target | FMVSS 138: when a car's own warning must come on [3] |
| Tyre, yellow | 10% below, or 25% above | Our choice; warm tyres read higher than cold |
| Tyre temperature, GT screen | blue at 5, green at 65, yellow at 85, red from 104 °C (41, 149, 185, 219 °F), mixed in between | Blue: Michelin warns against using summer tyres below 40 °F [21]. Red: the top of the 160-220 °F Michelin calls the sweet spot of its Pilot Sport Cup [21]. Green: the middle between its best grip on a track, 180 °F [22], and 120 °F on the road, our guess; no figure found for the Pilot Super Sport or 4S. All are the tread's; the car measures the air inside, which is cooler |
| Shift light | 6500 rpm | The end of the engine's peak power, 5800-6500 rpm, Toyota [4]. A setting |
| Redline | 7000 rpm | A press drive of the 2021 car [5]. A setting |
| Boost, gauge range | 20, 25, 30, 35 or 40 psi by the tune setting | A range, not a limit. A JB4 guide: about 10-16 psi on a stock 2021+ Supra [6]; tuner pages: about 20 (stage 1) and 22-24 (stage 2) |
| Boost alert | off, or the driver's own | A setting: only the tuner knows the target |
| Torque and power, graph range | 500, 600, 600, 800 or 1000 by the tune, or a tenth above the peak power the driver entered (its torque in proportion to the stock engine's); it grows by itself | Stock 382 hp, 368 lb-ft (Toyota). Stage 1 about 480 lb-ft, 478 bhp; stage 2 about 497 lb-ft, 500 bhp (one tuner's claims [7, 8]) |
| Slip | yellow 4%, red 10% | NBTFoundry/nf-gauges |
| Fuel | yellow 8 l, red 4 l | Our choice; the tank (52 l) from [2] |

**Other cars** (`src/car.cpp`). These figures have a source:

| Car | Values | Source |
| --- | --- | --- |
| M3, M4 (F80, F82) | shift 7300 (end of peak power), redline 7600, 425 hp, 406 lb-ft | BMW [9] |
| M4 (F82) | wheelbase 2812 mm | [10] |
| M5 (F90) | wheelbase 117.4 in, tank 20.1 gal, steering 14.3:1, shift 6600 (end of peak power), 600 hp, 553 lb-ft | BMW [11]. Redline 7000: our choice, not found |
| M2 (F87) | redline 7000, wheelbase 2693 mm, tank 13.7 gal, 365 hp, 343 lb-ft | BMW [12] |
| X1 (F48) | wheelbase 105.1 in, tank 16.1 gal, steering 15.7:1, 258 lb-ft | BMW [13] |
| X5 (F15) | wheelbase 2933 mm, tank 85 l | [14] |
| M550i xDrive (G30) | 4962 x 1868 mm, wheelbase 2975 mm, track 1600 and 1597 mm, steering 16.3:1, tank 68 l, tires 245/40 and 275/35 R 19, shift 6000 (end of peak power), 650 Nm | BMW's data sheet [23]. 340 kW, 456 hp SAE. Redline 6500: our choice, not found |
| M550i, tire target | 35 psi in front, 41 behind | A tire maker's table for the 19 inch summer tires [24]; 38 and 42 on 20 inch. The door label counts |
| 5 Series (G30) | wheelbase 2975 mm, tank 68 l | [15] |
| 7 Series (G11) | wheelbase 3070 mm | BMW [16]; tank 78 l [17] |
| X3 (G01) | wheelbase 2864 mm | [18]; tank: sources differ, 60-68 l, we use 65 |
| MINI (F56) | wheelbase 2495 mm, tank 40 l (Cooper) | [19] |

Everything else about them is rounded from general knowledge: the other
models, shift points and redlines not named above, a diesel's 4700 and 5300
rpm, steering 15:1 or 16:1, and the 35 psi tire target, one for all four
wheels (but the M550i's) although many BMWs want more at the back. Drivers should set their own;
the tire pressure is on the door label.

The temperature zones above are the same for every car. They fit a BMW petrol
engine with the 8-speed automatic best; diesels, M dual-clutch gearboxes and
the gearboxes of front-driven cars have limits of their own.

The boost and graph ranges and the simulated values grow or shrink with the
engine (`engine_of()`): its own for M models, else the usual engine with that
many cylinders. The boost gauge starts at 20 psi, at 25 for the M3, M4, X3 M
and X4 M, at 30 for the M5, X5 M, X6 M and diesels: our choice, a size only.

**Which car.** CarPlay's configuration names the model (`G30-NBTEvo-0318`), but not
in every car: a 2018 M550i's gave none. There, and for a G30 whose cylinders iDrive
does not tell, Redline asks the computers for the VIN (`22 F190`: the engine's, then
the gearbox's and the stability control's) and compares its characters 4 to 6 with
BMW's production codes [27]: JB9 is the M550i xDrive (JB91 Europe, JB93 USA); JA5,
JA7, JB3, JB5, JC3, JC5, JC9, JD1, JD3, JD9, JE3, JE5 and JE7 are other G30 sedans.
The VIN is wiped after that: it is not logged, saved or shown. Only the model found
("m550i") is saved, so that the next start draws the right car at once.

**Tires of the G series.** The stability control's record of a tire (`22 DC98` to
`DC9B`) has two layouts. F series cars answer 29 bytes: pressure low byte first,
degrees Celsius. The 2017 to 2022 5 Series in OBDb's collection [25] answer 24:
pressure high byte first, degrees Fahrenheit, then the pressure the tire should
have. The length tells them apart. On those 5 Series that target stays the same
while the tire warms (2.4 bar in front and 2.8 behind on a 2018 one), so on a G30,
G31, G11 or G12 it is used in place of the setting until the driver chooses one.
Which of `DC9A` and `DC9B` is the left rear tire follows OBDb. The records number
the wheels otherwise than an F series car's (3 and 2 instead of 2 and 3): compare
with iDrive's own tire page (docs/car-test.md, D5).

**Driving mode.** iDrive's `driving.mode35up`, as the owner of a 2017 540i (G30)
matched it to the switch [26]: 1 Sport, 2 Sport+, 3 Sport Individual, 4 Comfort,
7 Eco Pro, 9 Eco Pro Individual. `driving.mode` gave -1 there. Comfort Plus and
Adaptive are not known: another number shows as MODE and the number, and is
logged. Shown on a G30 only; other cars may count differently.

Torque is the engine computer's own calculation, power is worked out from it
and the rpm: no dyno's figure. A tune can make the calculation wrong.
The standard request it answers (SAE J1979, `01 62`) ends at 130% of its reference
torque (`01 63`): with a reference of 650 Nm at 845 Nm, 623 lb-ft. A car that makes
more shows that much and no more, unless its tune raises the reference.

Slip angle: the car measures none. The track screen's value is the front
tyres' less the rear tyres', worked out from steering ratio and wheelbase
(the Supra's: 15.1:1, 2470 mm), sideways acceleration and speed; it is marked EST.

The tires in the car picture on the track screen flash red (steady when the
shift light is set to steady) from 2 degrees of that estimate, our choice: the
front pair when the car runs wide, the rear pair when its tail comes round. It
cannot tell one tire of a pair from the other.

The GT screen calls a wheel slipping when it spins 8% faster than the other on
its side, and locked when it is 8% slower than the fastest under braking of
more than 0.3 g: our choice. ABS and traction control tell no application when
they work, so their lamps show what the wheels do, ten times a second at best.
Its brake bar is not the pedal but how hard the car slows with the foot off the
accelerator, full at 1.1 g.

xDrive split: the transfer case's own front axle torque (`22 4003`, seen on an
F36 [20]) against the engine's torque times rpm over wheel speed, for a tire of
0.33 m radius; marked EST. In that owner's log it gives about 41% in steady
driving; taken as torque before the final drive it would give an impossible
116%. No share is shown below 30 Nm of engine torque, below 10 km/h or when
the clutch could carry more than the engine makes. Unproven on other models,
the engine-across ones among them. A G30's transfer case answers `22 DB32` instead, in
quarters of a Nm [25]: taken for the same torque, not proven. `22 DBE1` of the stability control tells
whether xDrive is switched off. The app only reads it.

1. https://archive.org/download/BMWTechnicalTrainingDocuments/ST055%20Engine%20Electronics/09_Cooling%20Systems.pdf (pages 39, 42, 43)
2. https://assets.sia.toyota.com/publications/en/om-s/OM99Z58U/pdf/OM99Z58U.pdf (pages 267, 268, 331)
3. https://www.ecfr.gov/current/title-49/subtitle-B/chapter-V/part-571/subpart-B/section-571.138
4. https://pressroom.toyota.com/2021-toyota-gr-supra-hits-the-streets-with-more-power-a91-edition-and-first-ever-four-cylinder-turbo-model/
5. https://news.yahoo.com/first-drive-2021-toyota-gr-120000316.html
6. https://www.supramkv.com/threads/supra-ultimate-b58-jb4-guide-and-log-review-v1.20544/
7. https://www.garagewhifbitz.co.uk/supraa90-tuning-stage-1
8. https://www.garagewhifbitz.co.uk/?p=9874
9. https://newsroom.bmwgroup.com/americas/the-all-new-bmw-m3-sedan-and-bmw-m4-coupe
10. https://topgear.com/car-reviews/bmw/m4-2dr/spec
11. https://newsroom.bmwgroup.com/americas/the-all-new-2018-bmw-m5-the-quintessential-high-performance-sedan
12. https://press.bmwgroup.com/usa/article/attachment/T0238507EN_US/391960
13. https://newsroom.bmwgroup.com/americas/the-all-new-bmw-x1
14. https://paultan.org/research/bmw/x5/f15/xdrive35i-ckd-2014/
15. https://en.avtotachki.com/bmw-5-series-sedan-g30-540i/
16. https://www.press.bmwgroup.com/slovak/article/attachment/T0221574SK/314433
17. https://en.avtotachki.com/bmw-7-series-g11-740i/
18. https://www.ultimatespecs.com/de/car-specs/BMW/110771/BMW-G01-X3-M40i.html
19. https://paultan.org/research/mini/hatch/f56/cooper-2018/
20. https://github.com/NBTFoundry/nf-gauges/issues/4
21. Michelin, Care and Feeding (track tyres): https://www.tirerack.com/images/pdf/Michelin_Care_and_Feeding.pdf
22. Michelin Tire Technology, Porsche Club of America, 2018: https://www.pca.org/sites/default/files/Michelin-Tire-Technology-Steve-Calder-TTW-2018.pdf
23. https://www.press.bmwgroup.com/poland/article/attachment/T0266751PL/374577
24. https://www.michelinman.com/auto/manufacturers/bmw/m550i-xdrive
25. OBDb, BMW 5 Series, signal set and recorded answers (CC BY-SA 4.0): https://github.com/OBDb/BMW-5-Series
26. https://github.com/LeongKY/HUD-Plus/issues/10
27. https://www.bimmerarchive.org/e-code/g30.html
