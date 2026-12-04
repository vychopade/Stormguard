# Assembly, bring-up and calibration (revision 4 final: car + Roadside Weather Unit)

> **Current step-by-step guides:** [`docs/hardware/`](../docs/hardware/)
> (start with [`BUILD_CHECKLIST.md`](../docs/hardware/BUILD_CHECKLIST.md)).
> They were written later (2026-12-04) and win where the two differ.

Beginner step-by-step version: `BUILD_GUIDE.md`. Pins and wiring: `WIRING.md`. Parts: `PURCHASING_GUIDE.md`. Architecture:
`docs/VEHICLE.md`. Nothing here has been built yet (2026-12-04); the
dimensions are design estimates that the simulator and the firmware assume
(`core/include/stormguard/config.hpp`, `VehicleConfig`). Measure at
assembly and change the config if the build differs.

## 1. Car layout (home-made two-plate chassis, nose up)

```
 UPPER PLATE                                 LOWER PLATE and below
 ┌──────────────── nose ────────────────┐    ┌──────────────── nose ────────────────┐
 │ VL53L1X on the front edge, looking   │    │ caster on M3 standoffs (centre line) │
 │ forward, nothing in its 27° cone     │    │ 3 × TCRT5000 under the nose, 24 mm    │
 │ breadboard: Pico 2 #1, lamps G/A/R,  │    │ apart, ~5 mm above the floor,        │
 │ dividers, PC817, pull-ups            │    │ centred on the car's axis            │
 │ E-stop box (screwed down)            │    │ L298N on standoffs, Wagos, fuse,     │
 │ Pi 5 + Active Cooler on standoffs    │    │ C1/D1 on the Wagos                   │
 │ power bank (strapped)                │    │ 2 × 3×AA NiMH holders in series      │
 │                                      │    │ [wheel] FIT0450 ═══ ═══ FIT0450 [wheel] │ ← rear axle
 └──────────────────────────────────────┘    └──────────────────────────────────────┘
```

* **Drive.** The two FIT0450 go under the **rear** of the lower plate,
  shafts on one line, fixed with M3 × 30 mm screws through their gearbox
  holes (`BUILD_GUIDE.md` §3). Wheels are the 65 mm TT wheels from the
  SazkJere set; check they fit the FIT0450 shaft before final assembly.
* **Wheel track and diameter.** The config assumes 150 mm (tyre centre to
  centre) and 66 mm. Measure and change `VehicleConfig::track_width_m` /
  `wheel_diameter_m`.
* **Caster.** A 1.5 inch swivel caster under the nose. The axle sits
  about 33 mm above the floor. Shim the caster with M3 nylon spacers until the lower deck is level or slightly
  nose-down. Drill two 3 mm holes on the centre line (acrylic drills easily;
  go slowly).
* **Line sensors ahead of the axle** give the steering loop look-ahead:
  put them at the very front, roughly 15–20 cm ahead of the axle on this
  chassis. Hang them from the lower deck on M3 standoffs so their height
  can be changed. The TCRT5000 works best close to the floor; start
  at ~5 mm.
* **E-stop.** Screw the Omron control box to the top deck through its base
  holes and the deck's slots (M3 or M4 screws with nuts), button up and
  reachable from any side. Battery leads enter through the box's cable
  entry; strain-relieve them with a zip tie. Never mount it with tape only.
* **Weight low and between the wheels.** Battery holders and power bank go
  near the rear axle so the caster carries little load. Strap the power
  bank with zip ties or a hook-and-loop strap.
* **Pi.** In the starter kit's case with the lid off, taped and zip-tied
  to the upper plate; the case fan or the Active Cooler, not both. Route
  the UART jumpers (Pi pins 6, 8, 10) to the breadboard.
* **Motor power stays on the Wagos** (battery, fuse, E-stop, C1, D1,
  L298N power), never on the breadboard. Keep motor leads away from the
  encoder and I2C wires.

## 2. Test stand

Two wood blocks (≥ 5 cm) under the deck, one at each side of the axle, so
both wheels spin freely. Every first power-up, watchdog check, envelope
check and fault injection (AC-1 to AC-6) happens here, where the car cannot
run away. Keep the E-stop reachable.

## 3. Track

* **25 mm (1″) matte black gaffer tape** on a light, matte floor or white
  poster board. The width matches the 24 mm sensor spacing. The simulated oval is two 1.5 m straights joined by 0.5 m radius
  ends (6.14 m per lap); anything close to that will do.
* No curve tighter than about 0.4 m radius. Avoid tape joints across the
  line on the straights (a glossy joint can read as white).
* The obstacle is a cardboard box at least 10 cm tall, placed on the
  straight, with a matte face toward the car.

## 4. Roadside Weather Unit

```
   ┌──────────────── 30 × 30 cm tile ────────────────┐
   │   YL-69 fork lying flat, taped at the far edge  │
   │   DS18B20 probe taped flat (thermal paste under │
   │   the tape)                                     │
   └─────────────────────────────────────────────────┘
   BME280 ~10 cm up beside the tile, out of the spray.
   Pico 2 #2 and breadboard on a board above and behind the tile; USB to the laptop.
```

* Revision 4 has no IR sensor: the DS18B20 alone measures the surface,
  and the hazard engine reports lower surface confidence. An MLX90614 can
  be added later (the firmware reads one at 0x5A if fitted).
* The tile can go into a freezer; the electronics never do. Only the
  probes reach the tile.

## 5. Bring-up order

Flash with `cd firmware/pico && pio run -e car -t upload` (car) and
`-e rwu -t upload` (RWU), or the `*_vendored` envs if the PlatformIO
registry is unreachable. `car` is the L298N build that was ordered; `car_motoron` is the
unordered Motoron alternative.

1. **Car Pico alone, on the stand.** USB to the laptop, motor battery off.
   The red LED flashes: no commands, so the watchdog keeps the motors off.
2. **Pi + QNX.** Connect the UART (`WIRING.md` §2) and run
   `sg-controld -d /dev/ser1 --vehicle` and `sg-telemetryd`. In the console
   the MCU link is `alive` with no CRC errors, and the Car panel shows the
   three line-sensor bars moving when you pass a white card and black tape
   under the nose.
3. **ToF.** Move a hand in front of the nose: Range ahead follows it;
   nothing in front reads "beyond 4 m".
4. **Encoders.** Turn each wheel forward by hand: its wheel speed must be
   positive. If not, flip `kEncFlip` for that side in `car.cpp`.
5. **Motors, still on the stand.** Batteries in, E-stop released. Set a
   small demand: both wheels must turn forward. If one turns backward,
   flip `kMotorFlip` for that side (not the wires). (With the L298N the
   console shows no battery voltage; the Motoron build would.)
6. **E-stop.** Press it: both wheels stop at once, the console shows
   E-STOP within 100 ms (AC-2), reported by the PC817 on GP20. Release → 2 s hold → resume.
7. **Watchdogs.** `slay sg-controld`: within 200 ms the Pico ramps the
   wheels to zero and flashes red (AC-3). Then, with a wheel turning, send
   `H` on the car Pico's USB serial console: the Pico freezes with its
   pins driven; the RP2350 hardware watchdog resets it after 250 ms and the
   enable pull-downs stop the wheels (AC-4).
8. **RWU.** Plug the RWU into the laptop and start the bridge with
   `--rwu /dev/ttyACM0` (`docs/QNX.md`). The Car panel shows the roadside
   weather unit `alive`; unplugging it makes it stale after 2 s and the
   envelope falls back to its conservative value (AC-10).
9. **Track.** Off the stand, on the line, low demand first (AC-7 to AC-9).

## 6. Calibration

See `docs/CALIBRATION.md`: ice-point checks for both surface sensors, IR
emissivity, wetness end points and the freeze signature. For the line
sensors, read the raw values on white and on tape (Diagnostics view) and
set `LineCalibration` white/black per channel. The defaults (350 / 3300)
are QRE1113 values used by the simulator; the TCRT5000 boards will differ, which the calibration handles. Adjust the sensor
height first so white and tape are far apart.

**Cold test (the demo).** Chill the tile outside (Edmonton in December) or
in a freezer for 20 minutes, bring it to the RWU and mist it. As the film
freezes the wetness reading collapses while the surface holds near 0 °C;
StormGuard must report the freeze and the car must already be slowing.
Record with `--record` for the video and for replay.
