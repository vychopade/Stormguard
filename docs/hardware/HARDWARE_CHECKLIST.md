# Hardware checklist (authoritative)

The one list of every part the revision-4 car and Roadside Weather Unit
(RWU) need, how many, where each one connects and what still has to be
checked. It follows `hardware/PURCHASING_GUIDE.md` §0 (as ordered). If
another document disagrees with this list, this list and the firmware
(`firmware/pico/src/car.cpp`, `rwu.cpp`) are right; please fix the other
document. Audited 2026-12-05 against the firmware, `WIRING_GUIDE.md`,
`POWER_GUIDE.md`, `BUILD_GUIDE.md`, `COMPONENT_TESTING.md`,
`QNX_DEPLOYMENT.md` and `docs/CALIBRATION.md`.

The car and roadside unit have been built from this list (December
2026); hardware test results are in `benchmarks/results/hw-tests-*.csv`
(summary: `docs/VERIFICATION.md` §2). 🔍 marks a
check to do with the part in hand; 🛑 marks a safety gate.

Firmware envs: car Pico = **`car`** (L298N), RWU Pico = **`rwu`**
(`*_vendored` only where the PlatformIO registry is blocked). Do **not**
flash `car_motoron` (no Motoron), `pico2` or `pico2_mlx90632` (old
single-wheel bench and IR-sensor builds, kept only for history).

## 1. Car electronics

| ✓ | Part | Qty used (bought) | Connects to | Source | 🔍 On arrival |
|---|---|---|---|---|---|
| ☐ | Raspberry Pi 5 1 GB starter kit (case, Active Cooler, 27 W PSU, 64 GB microSD, reader) | 1 | Power bank (USB-C); pins 6/8/10 → Pico UART; USB-A → Pico | PiShop | Kit contents; one cooler fitted |
| ☐ | Raspberry Pi Active Cooler | 0 (1) | spare: the kit has one | PiShop | — |
| ☐ | Pico 2 with header (car) | 1 | `car.cpp` pins, `WIRING_GUIDE.md` §8 | PiShop | Headers soldered |
| ☐ | L298N module (SazkJere set) | 1 | ENA GP14, IN1 GP15, IN2 GP16, ENB GP17, IN3 GP18, IN4 GP19; +12V ← VBAT_SW; GND ← GND_M | Amazon | ENA/ENB caps removed; 5 V jumper **on**; 5V terminal **empty**; 8 flyback diodes |
| ☐ | DFRobot FIT0450 motor + encoder | 2 | Motor → L298N OUT1–4; encoder VCC ← Pico VBUS 5 V; A/B → dividers → GP10–13 | Digi-Key | 🔍 Pinout with a meter (T6a); output push-pull or open-collector; cable far ends |
| ☐ | 65 mm TT wheels (SazkJere) | 2 (4) | FIT0450 D shaft | Amazon | 🔍 Push fit on the shaft |
| ☐ | DUTTY TCRT5000 board (VCC/GND/DO/AO) | 3 (10) | VCC ← **3V3** (never 5 V); AO → GP26/27/28 | Amazon | 4 pins incl. AO |
| ☐ | Adafruit 3967 VL53L1X + 4209 cable | 1 + 1 | 3V3, GND, SDA GP2, SCL GP3 (I²C1) | Digi-Key | Floor return at ride height (T7) |
| ☐ | Omron A22E-M-01 E-stop (1 NC) | 1 | In series after the fuse → VBAT_SW | Digi-Key | NC contact closed when released (meter) |
| ☐ | Omron A22NZ-A-B01Y box (1 hole, 80 × 80 × 60 mm) | 1 | Upper plate | Digi-Key | 🔍 A22E fits the 22 mm hole and the box depth (box is listed for A22N) |
| ☐ | PC817 optocoupler | 1 (2) | LED: VBAT_SW → 1 kΩ → pin 1, pin 2 → GND_M; pin 4 → GP20 (pull-up), pin 3 → GND | Digi-Key | Pin 1 dot |
| ☐ | 1N4148-TAP | 1 (2) | Across PC817 pins 1–2, band on pin 1 | Digi-Key | — |
| ☐ | P6KE12A TVS | 1 (2) | VBAT_SW–GND_M, band to VBAT_SW | Digi-Key | Band orientation |
| ☐ | EEU-FR1V101 100 µF 35 V | 1 (2) | VBAT_SW–GND_M, + to VBAT_SW | Digi-Key | Polarity stripe |
| ☐ | Littelfuse 01500274Z holder + BOJACK T3AL250V fuse | 1 + 1 (20) | Battery + → fuse → E-stop | Digi-Key / Amazon | "T" (time-lag) marking |
| ☐ | QTEATAK 3 × AA holders | 2 (8) | In series (W1) = 6 cells | Amazon | — |
| ☐ | SparkFun 10969 resistors | 330 Ω ×3, 1 kΩ ×1, 10 kΩ ×2, 3.3 kΩ ×4, 4.7 kΩ ×4 (+4.7 kΩ spare for T9) | Lamps, PC817, ENA/ENB pull-downs, encoder dividers (3.3 k series, 4.7 k to GND) | Digi-Key | Colour bands with a meter |
| ☐ | LEDs green, amber, red (ELEGOO) | 3 | GP6/7/8 via 330 Ω | Amazon | — |
| ☐ | ELEGOO 830-point breadboard + jumpers | 1 | Car logic | Amazon | — |
| ☐ | Female-to-male jumpers | ≥ 21 | Pi header 3, L298N header 6, line sensors 9, YL-69 3 | University + ELEGOO | 🔍 Count |

## 2. Roadside Weather Unit

| ✓ | Part | Qty | Connects to | Source | 🔍 On arrival |
|---|---|---|---|---|---|
| ☐ | Pico 2 with header (RWU) | 1 | Laptop USB (data cable) | PiShop | — |
| ☐ | Adafruit BME280 + 4209 cable | 1 + 1 | 3V3, GND, SDA GP4, SCL GP5 (I²C0, 0x77) | PiShop / Digi-Key | — |
| ☐ | Waterproof DS18B20 + 4.7 kΩ | 1 | Data GP22, 4.7 kΩ to 3V3 | PiShop | Wire colours; 0 °C check (`CALIBRATION.md` §1) |
| ☐ | YL-69 fork + board | 1 | VCC ← GP21 (switched), AO → GP26 | PiShop | — |
| ☐ | Breadboard | 1 | RWU wiring | University | — |
| ☐ | Matte tile ~30 × 30 cm, thermal paste | 1 each | DS18B20 tip on the tile | Local | — |

No IR thermometer is fitted; the firmware probes for one and runs without it.

## 3. Power, mechanics and consumables (local)

**Bought 2026-12-07 (Home Depot):** ☑ 1/4 in plywood (two 250 × 150 mm
plates) · ☑ 38 mm swivel caster · ☑ 4 Everbilt 1.5 in corner braces ·
☑ #4-40 × 1 in Robertson pan screws + nuts (motors) · ☑ 12 × M4 × 16 hex
cap + nuts + washers (braces, caster) · ☑ 18 AWG stranded wire · ☑ Wago
221 5-port (2 used) and 3-port (4 used + 1 for T10a) · ☑ Vibit M3 nylon
standoff kit (Amazon): pillars, L298N feet, sensor hangers.
How each is used: `BUILD_GUIDE.md` §2.3, §5.

**Still to buy:** ☐ 6 × AA NiMH ≥ 2000 mAh + charger (not alkaline for
driving) · ☐ 5 V 3 A USB-C bank ≥ 10 000 mAh + 3 A cable (label must say
5V⎓3A) · ☐ 2 micro-USB **data** cables · ☐ foam tape, zip ties,
electrical tape, masking tape + marker · ☐ 25 mm matte black gaffer tape,
white poster board · ☐ stand blocks (ride height + ≥ 15 mm) ·
☐ cardboard box ≥ 20 cm · ☐ multimeter.

## 4. What is verified and what is assumed

| Verified in software (dates in `docs/VERIFICATION.md` §1) | Assumed, not tested on hardware |
|---|---|
| Firmware envs `car` and `rwu` compile and run on the Picos (2026-12-11/12) | FIT0450 encoder output type, pinout and 3840 counts per wheel turn |
| Pin map in `WIRING_GUIDE.md` §8 matches `car.cpp`/`rwu.cpp` (re-checked 2026-12-05) | Encoder high level ≈ 2.9 V through the dividers |
| Host unit, scenario and replay tests; fuzzing | L298N 5 V logic holds above 4.75 V on 6 × NiMH under load (T10) |
| QNX build with SDP 8.0; `sg_tests` and the features test in an x86_64 QNX VM | Enable pull-downs hold EN low with the Pico in reset (T9, RP2350-E9) |
| Stall cut 0.5 s, command watchdog 200 ms, hardware watchdog 250 ms in code and unit tests | Stall cut, watchdogs and E-stop on the real car (T12–T15) |
| Simulated car (66 mm wheels, 150 mm track) | Wheel fit, track width, ride height, caster height, line-sensor height, ToF floor return |
| — | QNX boots on the 1 GB Pi 5; `/dev/ser1` on pins 8/10 is free of a console; Wi-Fi; Active Cooler fan under QNX; any Pi timing (AC-12) |
| — | Pi 5 stable on the 5 V 3 A bank; Pico USB load under the 600 mA limit |
| — | DS18B20 offset and lag on the tile |

## 5. Remaining physical integration blockers, in order

1. Build the chassis and motor power path with the parts in hand
   (`BUILD_CHECKLIST.md` stage 2); buy the rest of §3.
2. 🔍 Kit contents, wheel fit on the FIT0450 shaft, FIT0450 pinout and
   encoder level (T6a) **before** connecting the encoders to the Pico.
3. 🔍 QNX first boot on the 1 GB Pi 5 and the serial-console check on
   pins 8/10 (`QNX_DEPLOYMENT.md` §5) **before** wiring U1/U2. Fallback:
   the QNX VM if the Pi does not run QNX by the end of Dec 8.
4. 🔍 T9 enable pull-downs and T10 power path (L298N 5V terminal ≥ 4.75 V).
5. 🛑 T12 E-stop, T13 command watchdog, T14 hardware watchdog passed and
   logged **before any motion off the stand**.
6. Calibration into `car.args`: line white/black, wheel diameter, track
   width (`CALIBRATION.md`, `--line-white/--line-black/--wheel-mm/--track-mm`).
7. AC-1 … AC-14 on hardware; AC-12 timing on the Pi; AC-13 A/B on the
   chilled tile.
