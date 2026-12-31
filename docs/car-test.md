<!-- SPDX-License-Identifier: MPL-2.0 -->
# Installing Redline and the first test in the car

About 30 minutes. Stay parked, outdoors (part C runs the engine), with nothing
plugged into the OBD port. If a warning light or message appears on the car's
own display, stop and close the app.

**Files, both in the `install` folder on the PC:**

- `supra-dash-0.4.0.nbt`: the app
- `developer-public.pem`: the public key. Never copy the private key
  (`supra-dash-key.pem`) to the phone.

Send both to your phone, for example by USB cable or cloud storage.

## A. Install

| # | Do | Expect |
| --- | --- | --- |
| A1 | Connect the phone to the car. **Car › Self test** | NBT Manager 0.57.1 or later. Write down the head unit's firmware (`NBTevo_...`) |
| A2 | Phone: **Car › Manage › Developer keys › Pick a key file**, choose `developer-public.pem` | Fingerprint **995f 6483 3b28 a9da** |
| A3 | **Send to the car**. On the car, compare the fingerprint and answer Yes only if it is the same | "Developer key added" |
| A4 | Phone: **Downloads › Add file**, choose `supra-dash-0.4.0.nbt`, then install it | The car asks you to approve it |
| A5 | Read what the car lists | It uses car data and engine data. It must **not** say "clear fault codes" or "control the car". If it does, reject it |
| A6 | Approve | Redline is checked, then installed. If the check fails, the car refuses the app: note the message |
| A7 | In the app's settings, set **Debug log** to on | |

## B. Ignition on, engine off

| # | Do | Expect |
| --- | --- | --- |
| B1 | Open Redline | The Daily screen, filling all of the display. **Take a photo** |
| B2 | Turn the knob | Daily, Daily V2, Sport, Sport+, Track, GT |
| B3 | Push the knob; change a setting; BACK | The settings page opens; the change is kept |
| B2a | On Daily V2, tap the middle, then a tile; tap the arrows below; tilt the knob up and down | The middle changes each time |
| B2b | Set a route in iDrive's own maps, open Daily V2, **Navigation** | Distance, time left and arrival as iDrive shows them, miles or kilometers above all; the clock right |
| B2c | Native build only: with Redline open, start the route again | Arrow, distance and road name as behind the steering wheel. The log says `turns: iDrive guides the cluster` |
| B2d | Start a route in CarPlay's Apple Maps | Does an arrow appear behind the steering wheel? Note it |
| B3b | Settings, **Configure screens**: push on Sport to hide it, BACK twice, turn the knob | Sport is passed over; it comes back when ticked again |
| B3a | Settings, **Car** | "Auto (J29)": the app recognised the Supra. Note it if it says anything else |
| B3c | On GT, tilt the knob up and down, then tap the left and the right half of the middle | Tires, Wheels, Temperatures, G-force, Navigation, round and round |
| B3d | On GT, with Debug log on: turn signals left, right, hazard; lights off, low, high beam; traction control button once, then held | The arrows and lamps follow. The log says `lamp ...: number` at each change: send it, these numbers are not documented |
| B3e | On GT, press the accelerator slowly (engine off) | The GAS bar follows, empty with the foot off |
| B4 | Compare fuel and range with the car's display | Close to the same |
| B5 | Boost | About 0 psi |

## C. Engine running, still parked

| # | Do | Expect |
| --- | --- | --- |
| C1 | Start the engine; compare RPM with the car's own | Close to the same, without much delay |
| C2 | Boost at idle | Below zero |
| C3 | Raise the RPM gently to about 2500 once the engine is warm | RPM and boost follow smoothly |
| C4 | Coolant and oil after 10 minutes | Rising; close to the car's own where it shows them |
| C5 | Sport, first box at the bottom | CHARGE AIR or INTAKE AIR: note which, its number and the outside temperature |
| C6 | Foot on the brake: R, N, D, then P | The gear follows |
| C6a | On GT: D, then the lever to the left, then + | D, S and M, as the car shows them; nothing where the gearbox does not tell |
| C7 | Look at all six screens | Note everything that stays `--`. **Take a photo** of each |
| C8 | Hold BACK | The app closes |

Tires may show `--`: their sensors sleep until the car has moved. Wheel speeds,
torque under load and shift lights cannot be tested while parked.

## D. An M550i (G30)

After parts B and C, with Debug log on. D5 and D6 need a drive: let a passenger
read the screen, or stop first.

| # | Do | Expect |
| --- | --- | --- |
| D1 | Settings, **Car**: Auto. Engine on, wait half a minute | "Auto (M550i)", and the log's `car: M550i, from its model code` or `car: M550i`. If it says "Auto (unknown)" or "Auto (G30)", send the log and choose M550i |
| D1a | Close Redline and start it again | The M550i from the first picture on; the log says `as found before`. The VIN is nowhere in the log |
| D2 | Daily, Daily V2 (Tires), Track, GT | The M550i: grey mirrors, sunroof, a V8, a shaft to the front axle |
| D3 | Go through every driving mode: Eco Pro, Comfort, Sport, Sport+, the Individual ones, Comfort Plus or Adaptive if it has them | The same name on Redline. For "MODE" and a number, note both: that number is not known yet |
| D4 | Daily V2, Tires: the target | The door label's, front and rear |
| D5 | After ten minutes of driving, compare the four tires with iDrive's own tire page | The same within 1 psi. **Look at the rear left and rear right**: if they are swapped, say so. To tell them apart, let 4 psi out of one rear tire while parked, drive on briefly, then fill it again |
| D6 | Track, XDRIVE (EST), pulling away on a straight | A share in front that rises and falls; `--` with little torque |

## E. Afterwards

On the phone, open Redline's page and its log, and save it. It says which
readings the car gave, not their values. Bring back the log, the photos and
the notes.

To remove the app: uninstall Redline from the phone.
