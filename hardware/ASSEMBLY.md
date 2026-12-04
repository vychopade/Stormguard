# Assembly, bring-up and calibration (revision 3: car + Roadside Weather Unit)

Pins and wiring: `WIRING.md`. Parts: `PURCHASING_GUIDE.md`. Architecture:
`docs/VEHICLE.md`. Nothing here has been built yet (2026-12-04); the
dimensions are the design values the simulator and the firmware assume
(`core/include/stormguard/config.hpp`, `VehicleConfig`). Measure at
assembly and change the config if the build differs.

## 1. Car layout (top view, nose up)

```
            ┌──────────────── deck ~22 × 16 cm ────────────────┐
   nose ──► │  VL53L1X on the nose edge, looking forward,       │
            │  ~3–5 cm above the floor, nothing in its 27° cone │
            │  3 × QRE1113 under the nose: 15 mm apart, ~3 mm   │
            │  above the floor, centred on the car's axis       │
            │                                                   │
            │  Pico 2 #1 + breadboard        lamps G / A / R    │
            │  E-stop (22 mm hole), reachable from above        │
            │  Pi 5 on M3 standoffs     power bank under the Pi │
            │  ═══ motor ═══╗                   ╔═══ motor ═══  │
            │  [wheel]  bracket   8×AA holders   bracket [wheel]│  ← axle line
            │               Wagos, fuse, Motoron                │
            │                   caster (#955)                   │
            └───────────────────────────────────────────────────┘
```

* **Wheel track** (centre to centre of the tyres): 170 mm in the config.
  **Wheel diameter**: 80 mm (#3690). If yours differ, change
  `VehicleConfig::track_width_m` / `wheel_diameter_m`.
* **Line sensors ahead of the axle** give the steering loop look-ahead.
  About 8–10 cm in front of the axle is a good start.
* **Caster height.** The axle sits about 40 mm above the floor; the #955
  caster is about 21 mm without its spacers. Shim it with M3 nylon
  standoffs until the deck is level or slightly nose-down, so the line
  sensors keep their ~3 mm gap.
* **Weight low and between the wheels.** Batteries and the power bank go
  near the axle line so the caster carries little load.
* **Motor power stays on the Wagos** (battery, fuse, E-stop, C1, D1), not on
  the breadboard. Keep motor cables away from the encoder and I2C wires.

## 2. Test stand

Two wood blocks (≥ 5 cm) under the deck, one at each side of the axle, so
both wheels spin freely. Every first power-up, watchdog check, envelope
check and fault injection (AC-1 to AC-6) happens here, where the car cannot
run away. Keep the E-stop reachable.

## 3. Track

* 19 mm black electrical tape on a light, matte floor or white poster
  board. The simulated oval is two 1.5 m straights joined by 0.5 m radius
  ends (6.14 m per lap); anything close to that will do.
* No curve tighter than about 0.4 m radius. Avoid tape joints across the
  line on the straights (a glossy joint can read as white).
* The obstacle is a cardboard box at least 10 cm tall, placed on the
  straight, with a matte face toward the car.

## 4. Roadside Weather Unit

```
   ┌──────────────── 30 × 30 cm tile ────────────────┐
   │   YL-69 fork lying flat, taped at the far edge  │
   │   DS18B20 probe taped flat (thermal paste under │      MLX90614 on a bracket,
   │   the tape)                                     │◄──── ~8 cm above the tile,
   │                    ◎ IR spot                    │      aimed beside the DS18B20
   └─────────────────────────────────────────────────┘
   BME280 ~10 cm up beside the tile, out of the spray.
   Pico 2 #2 and breadboard on a board above and behind the tile; USB to the laptop.
```

* The MLX90614ESF-BCC's 35° field of view gives a spot about 0.63 × the
  height: about 5 cm at 8 cm. Decouple it with 100 nF at the pins.
* Keep the DS18B20 within a few cm of the IR spot. Their disagreement is
  how a dirty lens, bad mount or failed sensor is detected.
* The tile can go into a freezer; the electronics never do. Only the
  probes and the IR sensor's view reach the tile.

## 5. Bring-up order

Flash with `cd firmware/pico && pio run -e car -t upload` (car) and
`-e rwu -t upload` (RWU), or the `*_vendored` envs if the PlatformIO
registry is unreachable.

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
   flip `kMotorFlip` for that side (not the wires). Motor battery shows a
   voltage in the Car panel.
6. **E-stop.** Press it: both wheels stop at once, the console shows
   E-STOP within 100 ms (AC-2), and the Motoron's "no power" flag and GP20
   both report it. Release → 2 s hold → resume.
7. **Watchdogs.** `slay sg-controld`: within 200 ms the Pico ramps the
   wheels to zero and flashes red (AC-3). The debug hang test checks the
   Motoron's own 250 ms coast (AC-4).
8. **RWU.** Plug the RWU into the laptop and start the bridge with
   `--rwu /dev/ttyACM0` (`docs/QNX.md`). The Car panel shows the roadside
   weather unit `alive`; unplugging it makes it stale after 2 s and the
   envelope falls back to its conservative value (AC-10).
9. **Track.** Off the stand, on the line, low demand first (AC-7 to AC-9).

## 6. Calibration

See `docs/CALIBRATION.md`: ice-point checks for both surface sensors, IR
emissivity, wetness end points and the freeze signature. For the line
sensors, read the raw values on white and on tape (Diagnostics view) and
set `LineCalibration` white/black if they differ much from 350 / 3300.

**Cold test (the demo).** Chill the tile outside (Edmonton in December) or
in a freezer for 20 minutes, bring it to the RWU and mist it. As the film
freezes the wetness reading collapses while the surface holds near 0 °C;
StormGuard must report the freeze and the car must already be slowing.
Record with `--record` for the video and for replay.
