# StormGuard hardware build guide

The complete guide to building the revision-4 car and the Roadside Weather
Unit from the parts ordered on 2026-12-04 and the local parts bought on
2026-12-07, written for someone who has not
built an embedded system before. Start here; the other documents in this
folder go deeper:

| Document | Use it for |
|---|---|
| **BUILD_GUIDE.md** (this file) | What the system is, every part, tools, and the physical construction (test stand first, then mobile) |
| [HARDWARE_CHECKLIST.md](HARDWARE_CHECKLIST.md) | **The authoritative parts list**: every part, quantity, connection, arrival check, verified vs assumed |
| [BUILD_CHECKLIST.md](BUILD_CHECKLIST.md) | **Print this.** Chronological tick-list to use at the bench |
| [WIRING_GUIDE.md](WIRING_GUIDE.md) | Every wire, pin to pin, with warnings |
| [POWER_GUIDE.md](POWER_GUIDE.md) | Supplies, currents, grounding, power-on and shutdown order |
| [FIRMWARE.md](FIRMWARE.md) | Build, flash and verify the two Pico 2 boards |
| [QNX_DEPLOYMENT.md](QNX_DEPLOYMENT.md) | SD card, first boot, cross-compile on Windows, deploy, start, verify |
| [COMPONENT_TESTING.md](COMPONENT_TESTING.md) | T0–T17: one subsystem at a time, with pass/fail criteria |
| [INTEGRATION_GUIDE.md](INTEGRATION_GUIDE.md) | Everything together, and the checklist before autonomous driving |
| [BENCHMARKING.md](BENCHMARKING.md) | Evidence for the judges: timing, latency, A/B, repeatability, CSV |
| [TROUBLESHOOTING.md](TROUBLESHOOTING.md) | Symptoms → causes → fixes, with a decision tree |
| [DEMO_GUIDE.md](DEMO_GUIDE.md) | The three-minute video: what to film and in what order |

These guides replace the older `hardware/BUILD_GUIDE.md`,
`hardware/ASSEMBLY.md` and `hardware/WIRING.md` (merged here on
2026-12-05). Status and schedule: [`PLAN.md`](../../PLAN.md).

> **Status (2026-12-07): nothing has been built yet.** All dimensions are
> design estimates. Every place where you must look at, measure or try
> something on the real part is marked **🔍**.

---

## 1. Audit: what the repository actually implements

### 1.1 The latest intended hardware (revision 4, final)

```
 Roadside Weather Unit (on a tile, off the car)        laptop               car
 Pico 2 #2 + BME280, DS18B20, YL-69 ──USB──► rwu_forward.py / bridge ─TCP 7601─► Raspberry Pi 5, QNX 8.0
                                             console (browser) ◄─TCP 7600────── sg-telemetryd / sg-controld
                                                                                 │ UART 115200, COBS+CRC
                                                                                 ▼
             3 × TCRT5000, VL53L1X, 2 encoders ──► Pico 2 #1 ──PWM──► L298N ──► 2 × FIT0450 (rear wheels)
                                                   1 kHz safety loop          ▲
                                                                   6×AA NiMH ─ fuse ─ E-STOP
```

Source of truth for this: `docs/VEHICLE.md`, `hardware/PURCHASING_GUIDE.md`
§0 (as ordered) and project memory (no IR sensor, home-made chassis, L298N).

### 1.2 Implemented vs planned

| Part | State on 2026-12-04 |
|---|---|
| Control core (estimator, hazard, envelope, supervisor, line follower, obstacle governor, wheel PI loops) | **Implemented**, unit- and scenario-tested in simulation |
| QNX processes (`sg-controld`, `sg-telemetryd`, `sg-devd`, `sg-supervisor`, `sg-load`) | **Implemented**, built with SDP 8.0, run in an x86_64 QNX VM. **Never run on a Pi** |
| Car firmware (`car`, L298N) and RWU firmware (`rwu`) | **Implemented**, compiles. **Never flashed** |
| Console + bridge | **Implemented**, tested with the simulator |
| Calibration options `--line-white/--line-black/--wheel-mm/--track-mm/--wet-raw` | **Added in this change** (unit-tested on the host; the QNX build must be re-run on your PC) |
| Hardware tools `scripts/hw/*` | **Added in this change**, tested against simulator recordings |
| Physical car, roadside unit, any hardware measurement | **Planned** (parts arriving Dec 5–9) |
| QNX on the Pi 5, the Pi 5 UART under QNX, Wi-Fi | **Working 2026-12-06** on the car's 4 GB Pi 5 (`QNX_DEPLOYMENT.md` §5); UART not yet used with the Pico |
| MLX90614 IR sensor, Motoron driver, battery-voltage readout | **Not in this build** (firmware supports them; not ordered) |

### 1.3 Compatibility of the purchased parts (checked on paper)

| Pair | Check | Result |
|---|---|---|
| Pico 2 GPIO ↔ Pi 5 GPIO (UART) | both 3.3 V logic | ✅ direct connection |
| Pico 3.3 V outputs → L298N IN/EN | L298 input high ≥ 2.3 V (ST datasheet) | ✅ |
| FIT0450 encoder (needs 4.5–7.5 V) → Pico (3.3 V max) | 5 V supply from VBUS, 3.3 k/4.7 k dividers → 2.9 V | ✅ if the outputs are push-pull; 🔍 **unknown output stage**, measured in T6a |
| FIT0450 (3–7.5 V, stall 2.8 A) ↔ L298N (2 A cont., 3 A peak) ↔ 6 × NiMH | motors see ~5–6.4 V; stall exceeds 2 A, cut after 0.5 s by firmware | ✅ with the stall cut; L298N has no current limit |
| FIT0450 shaft ↔ SazkJere 65 mm TT wheels | FIT0450 is sold as a "TT motor with encoder" | 🔍 likely; check on arrival |
| TCRT5000 boards ↔ Pico ADC | powered from 3.3 V, AO ≤ 3.3 V | ✅ (never 5 V) |
| VL53L1X (Adafruit 3967) ↔ Pico | STEMMA QT, 3.3 V, on-board pull-ups | ✅ |
| BME280 (Adafruit) ↔ RWU Pico | I²C 0x77 = firmware default | ✅ |
| DS18B20 ↔ RWU Pico | 3.3 V, 4.7 kΩ pull-up (included) | ✅ |
| YL-69 board ↔ RWU Pico | VCC from GP21 (switched), AO to ADC | ✅ |
| PC817 E-stop sense | 1 kΩ from 7.2–8.4 V → 6–7 mA LED current; open collector to GP20 | ✅ |
| P6KE12A TVS ↔ 6 × NiMH | 10.2 V stand-off > 8.4 V | ✅ |
| T3A 5 × 20 fuse ↔ Littelfuse 01500274Z holder | both 5 × 20 mm | ✅ |
| Pi 5 ↔ 5 V 3 A power bank | Pi runs, USB limited to 600 mA; Pico needs < 200 mA | ✅ (🔍 bank label must say 5 V 3 A) |
| Pi 5 ↔ QNX QSTI | Boots on the 4 GB Pi 5 the car uses (2026-12-06); the 1 GB kit Pi is untested | ✅ 4 GB |
| Pi 5 UART pins 8/10 ↔ QSTI serial console | QNX's guide uses the same pins for its console | ⚠️ **possible conflict**, checked in `QNX_DEPLOYMENT.md` §5 |
| Windows laptop ↔ bridge `--rwu` | bridge opens the port the Linux/macOS way | ❌ does not work on Windows → `scripts/hw/rwu_forward.py` |

### 1.4 Discrepancies found between docs and code (and what was done)

| # | Discrepancy | Effect | Resolution |
|---|---|---|---|
| 1 | The old `hardware/BUILD_GUIDE.md` §11 and `ASSEMBLY.md` §6 (since merged into this folder) said to "enter the white/black values (Diagnostics view)"; no such input exists, telemetry does not even carry raw ADC values, and `LineCalibration` defaults are compiled in **and** used by the simulator | Line following could not be calibrated without breaking the simulator's scenarios | Added `sg-controld --line-white/--line-black` (and `--wheel-mm`, `--track-mm`, `--wet-raw`); raw values come from a recording via `scripts/hw/sgframes.py` |
| 2 | `hardware/BUILD_GUIDE.md` §5 tells you to use the bridge's `--rwu COMx` on Windows; `dashboard/bridge/rwu.mjs` states it works on Linux/macOS, not Windows | Roadside unit unusable from your Windows laptop | Added `scripts/hw/rwu_forward.py` (pyserial), same behaviour as the bridge |
| 3 | QNX's QSTI guide puts the Pi's serial console on header pins 8/10 (root login, no password); StormGuard uses the same UART | Pico frames could be typed into a root shell | Check procedure in `QNX_DEPLOYMENT.md` §5 before wiring U1/U2 |
| 4 | README "How it works" step 4: "the motor controller coasts on its own after 250 ms if the Pico hangs" (Motoron behaviour) | Wrong for the L298N build | README corrected: the RP2350 watchdog resets the Pico and the enable pull-downs stop the motors |
| 5 | `docs/VEHICLE.md` §5 kinematics: 80 mm wheel, 47:1, 48 CPR, 2256 counts, 12 V, 0.46 m/s | Stale (Pololu-motor era) | Corrected to 66 mm, 120:1, 3840 counts, 0.38 m/s at 110 rpm (matches `config.hpp` and `car.cpp`) |
| 6 | Test stand: "two wood blocks ≥ 5 cm" (`hardware/BUILD_GUIDE.md`, `ASSEMBLY.md`) | The lower plate sits about 5–6.5 cm above the floor (estimate), so 5 cm blocks may not lift the wheels | Block height = measured ride height + ≥ 15 mm (§8) |
| 7 | `docs/CALIBRATION.md` §6 (DRV8874 current limit) | Applies to the old single-wheel bench, not the car | Marked as not applicable to the car |
| 8 | `PURCHASING_GUIDE.md` §4 (now archived) mentions a 6 V average-voltage cap "from VIN" | Exists only in the unordered Motoron build | `POWER_GUIDE.md` §2.1 states the L298N build has no voltage readout or cap |
| 9 | AC-12 says "under `hogs` CPU stress"; `hogs` is QNX's CPU-usage *display*; the load is `sg-load` | Wording | `BENCHMARKING.md` uses `sg-load`; `hogs` only to show the load |
| 10 | `scripts/bench/run_matrix.sh` starts `sg-controld` without `--vehicle` (bench profile) | With the car Pico it commands only the left wheel at 60 rpm | Run it with the car **on the stand**; timing is still valid (`BENCHMARKING.md` §2) |
| 11 | Stale-weather timeouts: AC-10 says "> 5 s", docs say "2 s" | Both partly right | Wetness/IR stale after 2 s, air and DS18B20 after 3 s (`config.hpp`); AC-10 allows 5 s |
| 12 | ToF mounted ~10 cm high with a 27° cone may see the floor ~40 cm ahead (geometry estimate) | False "obstacle" stops | Test T7 floor check; tilt up 5–10°; obstacle box ≥ 20 cm tall |
| 13 | RP2350 erratum E9 (input leakage) vs the 10 kΩ enable pull-downs | Worst-case 1.2 V at EN while the Pico is in reset: still "low" for the L298 | Measured in T9; 4.7 kΩ if > 0.8 V |
| 14 | `PURCHASING_GUIDE.md` §1–§7 still described the Motoron, Pololu, RobotShop/Hiwonder chassis, DFR0022 sensors, a VIN voltage cap and env `car_l298n` | Contradicted §0 (as ordered) | Moved to `hardware/archive/` (2026-12-05); `HARDWARE_CHECKLIST.md` is the one list |
| 15 | E-stop box written as "A22NZ-A-B101Y" | No such part; the Digi-Key part is A22NZ-A-B01Y (80 × 80 × 60 mm, listed for A22N) | Corrected; fit of the A22E checked on arrival |
| 16 | The Pi 5 starter kit already contains an Active Cooler, a 27 W supply, a 64 GB microSD and a reader (PiShop page, read 2026-12-05) | Second cooler ordered; power bank assumed for desk work | Separate cooler is a spare; use the 27 W supply off the track |

### 1.5 Pins, voltages and interfaces (verified against the code)

All pin assignments in `WIRING_GUIDE.md` were checked line by line against
`firmware/pico/src/car.cpp` and `rwu.cpp` (its §8 is the cross-check
table). Interfaces: UART0 115200 8N1 (Pi ↔ car Pico), I2C1 400 kHz
(VL53L1X), I2C0 100 kHz (BME280), 1-Wire (DS18B20), 3 ADC channels (line),
1 ADC channel (film probe), 4 interrupt inputs (encoders), 2 × 20 kHz PWM +
4 direction outputs (L298N), 1 digital input with pull-up (E-stop sense),
USB CDC (RWU → laptop), TCP 7600 (telemetry) and 7601 (RWU frames).

---

## 2. Complete hardware inventory

Detailed specifications per part. The authoritative list of parts and
quantities is [`HARDWARE_CHECKLIST.md`](HARDWARE_CHECKLIST.md); if the two
ever disagree, the checklist wins.

**Legend.** *Solder*: "no" means the part can be used with jumpers, Wagos
or screw terminals as bought. *Essential*: needed for the car to drive
safely or for the demo's weather story.

### 2.1 Car electronics

| Component (exact model) | Qty | Purpose | Operating voltage | Interface | Cables / connectors | Solder | Essential | From |
|---|---:|---|---|---|---|---|---|---|
| Raspberry Pi 5 **1 GB** (PiShop starter kit) | 1 | QNX 8.0 computer: control, telemetry, `/dev/stormguard` | 5 V USB-C (5.1 V 3 A rec.) | UART to Pico, Wi-Fi | USB-C from power bank; F-M jumpers on pins 6/8/10; micro-USB cable to Pico | no | yes | PiShop |
| microSD card (in the kit, 🔍) | 1 | QNX boot image | — | — | card reader on the laptop if needed | no | yes | Pi kit |
| Raspberry Pi Active Cooler (one is in the Pi kit; the separately ordered one is a spare) | 1 | Cooling (QNX fan control not verified; heatsink works passively) | 5 V fan header | fan header | own lead | no | recommended | PiShop |
| Raspberry Pi **Pico 2 with header** (RP2350) | 1 | Car I/O + safety MCU | 5 V USB in, 3.3 V logic | UART, I²C, ADC, PWM, GPIO | micro-USB **data** cable to the Pi | no (headers fitted) | yes | PiShop |
| L298N dual H-bridge module (red, from the SazkJere set) | 1 | Motor driver | VS 6–8.4 V here (≤ 12 V with its 5 V jumper on); logic 5 V from its own regulator | PWM (ENA/ENB) + 4 direction inputs | screw terminals (power, motors); header pins (F-M jumpers) | no | yes | Amazon |
| DFRobot **FIT0450** TT gearmotor with encoder (6 V, 160 rpm, 120:1) | 2 | Rear drive wheels + wheel speed | motor 3–7.5 V; encoder 4.5–7.5 V | 2 motor wires; quadrature A/B | 2-pin motor cable, 4-pin encoder cable (🔍 far ends) | no | yes | Digi-Key |
| 65 mm TT wheels (SazkJere set) | 2 (+2 spare) | Drive wheels | — | — | push-fit on the D shaft (🔍) | no | yes | Amazon |
| DUTTY TCRT5000 reflectance boards (AO/DO/GND/VCC) | 3 (+7 spare) | Line sensing | 3.3 V here (3.3–5 V listed) | analog AO | 4 header pins → F-M jumpers | no (🔍 pins fitted) | yes | Amazon |
| Adafruit **3967** VL53L1X ToF | 1 | Forward range (obstacles) | 3.3 V here (3–5 V) | I²C (0x29) | STEMMA QT → Adafruit 4209 cable | no | yes | Digi-Key |
| Adafruit **4209** STEMMA QT to male header cable, 150 mm | 2 | ToF and BME280 to breadboards | — | — | — | no | yes | Digi-Key |
| Omron **A22E-M-01** 40 mm push-lock E-stop, 1 NC | 1 | Hardware motor-power cut | battery voltage | NC contact | screw terminals; red hook-up wire | no | yes | Digi-Key |
| Omron **A22NZ-A-B01Y** one-hole control box (80 × 80 × 60 mm) | 1 | Holds the E-stop on the deck | — | — | M4 × 16 or nylon M3 screws to the plate | no | yes | Digi-Key |
| Sharp **PC817X2NSZ9F** optocoupler | 1 (+1) | E-stop / motor-power sense, isolated | LED 6–7 mA; output 3.3 V | digital | breadboard | no | yes | Digi-Key |
| 1N4148 diode (DO-35, 1N4148-TAP) | 1 (+1) | Reverse protection for the PC817 LED | — | — | breadboard | no | yes | Digi-Key |
| Vishay **P6KE12A** TVS diode | 1 (+1) | Clamps motor-side voltage spikes | 10.2 V stand-off | — | legs into Wagos | no | yes | Digi-Key |
| Panasonic **EEU-FR1V101** 100 µF 35 V | 1 (+1) | Motor-supply bulk capacitor | ≤ 35 V | — | legs into Wagos | no | yes | Digi-Key |
| Littelfuse **01500274Z** in-line 5 × 20 fuse holder | 1 | Holds the motor fuse | — | — | wire leads into Wagos | no | yes | Digi-Key |
| BOJACK **T3AL250V** 5 × 20 mm time-lag fuse | 1 (+19) | Short-circuit protection | 250 V rating | — | in the holder | no | yes | Amazon |
| QTEATAK AA holders, **3 × AA** | 2 (of 8) | Battery, joined in series = 6 cells | 3.6–4.2 V each | — | wire leads into Wagos | no | yes | Amazon |
| AA **NiMH** cells (≥ 2000 mAh) + charger | 6 (+6 spare ideal) | Motor battery | 1.2 V nominal each | — | — | no | yes | local |
| USB-C power bank **5 V 3 A**, ≥ 10 000 mAh | 1 | Pi supply on the car | 5 V | — | 3 A USB-C cable | no | yes | local |
| SparkFun **10969** resistor kit | 1 | 330 Ω ×3 (lamps), 1 kΩ ×1 (PC817), 10 kΩ ×2 (EN pull-downs), 3.3 kΩ ×4 + 4.7 kΩ ×4 (encoder dividers), 4.7 kΩ spare for T9 | — | — | breadboard | no | yes | Digi-Key |
| LEDs 5 mm green, yellow, red (ELEGOO kit) | 3 | Mode lamps | ~2 V, 4 mA | GPIO | breadboard | no | recommended | Amazon |
| ELEGOO EL-CK-003 kit: **830-point breadboard**, M-M jumpers | 1 | Car logic wiring | — | — | — | no | yes | Amazon |
| Female-to-male jumpers ~20 cm | **≥ 21** (🔍 count) | Pi header (3), L298N header (6), line sensors (9), YL-69 (3) | — | — | — | no | yes | university + ELEGOO |
| Male-to-male jumpers | ~30 | Breadboard links, encoder cables (if their ends are female) | — | — | — | no | yes | ELEGOO |
| Wago 221 **5-port** (221-415 type) | 2 | VBAT_SW and GND_M (a) | — | — | lever | no | yes | Home Depot |
| Wago 221 **3-port** (221-413 type) | 4 | W1, W2, W3, GND_M (b) | — | — | lever | no | yes | Home Depot |
| Hook-up wire **18 AWG stranded**, ~2 m | 1 | Battery, fuse, E-stop, Wago and L298N power wiring (the two links up to the breadboard are M-M jumpers, `WIRING_GUIDE.md` §5) | — | — | stripped 11 mm for Wagos | no | yes | Home Depot |
| micro-USB **data** cables | 2 | Car Pico ↔ Pi; RWU Pico ↔ laptop (and flashing) | 5 V | USB | — | no | yes | local |

### 2.2 Roadside Weather Unit

| Component (exact model) | Qty | Purpose | Voltage | Interface | Cables | Solder | Essential | From |
|---|---:|---|---|---|---|---|---|---|
| Raspberry Pi Pico 2 with header | 1 | RWU controller | 5 V USB, 3.3 V logic | USB CDC to laptop | micro-USB data cable | no | yes | PiShop |
| Adafruit BME280 (STEMMA QT) | 1 | Air temperature, humidity, pressure | 3.3 V | I²C 0x77 | Adafruit 4209 cable | no | yes | PiShop |
| Waterproof DS18B20 probe + 4.7 kΩ ("extras") | 1 | Surface (tile) temperature | 3.3 V | 1-Wire | 3 bare wires (twist the strands before pushing into the breadboard) | no | yes | PiShop |
| YL-69 fork + comparator board + F-F cable | 1 | Water film on the tile | 3.3 V (switched from GP21) | analog AO | F-F cable (fork–board), F-M jumpers (board–breadboard) | no | yes | PiShop |
| Half-size breadboard | 1 | RWU wiring | — | — | — | no | yes | university |
| Matte ceramic tile ~30 × 30 cm | 1 | The "road" surface | — | — | — | no | yes | local |
| Thermal paste (small) | 1 | DS18B20 tip to tile contact | — | — | — | no | yes | local |

### 2.3 Mechanical and consumables (as bought, 2026-12-07)

| Item (as bought) | Qty used | Purpose | From |
|---|---:|---|---|
| **1/4 in (6.35 mm) plywood**, cut to two plates ~250 × 150 mm | 2 | Lower and upper deck (home-made chassis) | Home Depot |
| **38 mm (1.5 in) swivel caster** | 1 | Front support, centre of the nose | Home Depot |
| **Everbilt 1.5 in corner braces** (4-pack) | 4 | Motor mounts (two per motor) | Home Depot |
| **#4-40 × 1 in pan machine screws, Robertson #0** + **#4-40 nuts** | 4 + 4 | Through the motor gearbox holes (the store had no M3); one washer under the head only | Home Depot |
| **M4 × 16 hex cap screws** + M4 nuts + M4 washers | 12 | Braces to the lower plate (8, 🔍 depends on the brace holes) and the caster (4) | Home Depot |
| **Vibit 640-piece M3 nylon standoff kit** (M-F standoffs, nylon screws and nuts) | 1 | Deck pillars (two 20 mm M-F per corner ≈ 40 mm), L298N feet (6 mm), line-sensor hangers, E-stop box screws (12 mm) | Amazon |
| **18 AWG stranded hook-up wire** | ~2 m | Battery, fuse, E-stop, Wago and L298N power wiring | Home Depot |
| **Wago 221 lever connectors, 5-port and 3-port** (10-packs) | 2 × 5-port, 4 × 3-port (+1 spare 3-port for the spin check) | Motor power path (`WIRING_GUIDE.md` §5) | Home Depot |
| Double-sided foam tape, small zip ties | 1 each | Pi case, breadboard, cells, cable management | local (🔍 if not bought yet) |
| 25 mm **matte black gaffer** tape | 1 roll | Track line | local (🔍) |
| White poster board | 2–4 sheets | Track surface | local (🔍) |
| Cardboard box ≥ 20 cm tall (see T7) | 1 | Obstacle | local (🔍) |
| Wood blocks or book stacks for the stand | 2 | Test stand (height in §8) | scrap |

Not used any more: M3 × 30 / M3 × 10 metal screws (replaced by #4-40
and M4 above) and the Pawfly kit (the standoffs are the Vibit kit).

### 2.4 Missing or easy-to-forget items

Not on the purchase lists but needed or strongly recommended; all are
cheap. **None requires an expensive purchase.**

| Item | Why | Cost (estimate) |
|---|---|---|
| **Electrical tape** or heat-shrink + lighter | Cover the fuse-holder joints, E-stop terminals and any bare lead | 2–5 CAD |
| **Masking tape + fine marker** | Label every signal wire at both ends | 2–4 CAD |
| microSD card reader (USB) | Only if the laptop has no slot | 8–15 CAD |
| Spare 3 × AA NiMH set or longer charging time | A full test day drains one set (estimate 1.5–3 h) | 10–20 CAD |
| Taller stand blocks | §8: block height must exceed the ride height by ≥ 15 mm (a 2×4 on edge, 89 mm, works) | scrap wood |
| Small cardboard wedge | Tilt the ToF if it sees the floor (T7) | free |
| Crushed ice + insulated cup | DS18B20 0 °C check (`docs/CALIBRATION.md` §1) | free |
| Spray bottle | Misting the RWU tile | 2 CAD |
| Ethernet cable (optional) | Fallback if Wi-Fi to the Pi fails (stand tests only) | likely owned |
| Phone tripod or stack of books | Steady slow-motion video for timings | free |

Confirm counts before you start: **F-M jumpers ≥ 21**, M-M ≥ 30, 330 Ω ×3,
1 kΩ ×1, 10 kΩ ×2, 3.3 kΩ ×4, 4.7 kΩ ×5.

### 2.5 Tools (not components)

| Tool | Used for | Must have? |
|---|---|---|
| Multimeter (DC V, continuity, Ω) | Every power step, pinout checks, encoder levels | **yes** |
| Small flat screwdriver (2.5–3 mm) | L298N and E-stop screw terminals | yes |
| **Robertson #0** (square) screwdriver | The #4-40 motor screws | yes |
| **7 mm wrench** (or small adjustable / socket) | M4 nuts and the M4 hex cap heads | yes |
| Needle-nose pliers | Holding #4-40 and nylon nuts | yes |
| Wire stripper + flush cutter | 18 AWG wire, cable ends | yes |
| Drill + bits: **1/8 in (3.2 mm)**, **4.5 mm (or 3/16 in)**, **10 mm (or 3/8 in)** | 1/8: M3 nylon screws, #4-40; 4.5: M4; 10: cable holes and the shallow recesses in §5.7 | yes |
| Ruler / square, pencil, clamps | Marking, drilling both plates together | yes |
| Safety glasses | Drilling, cutting | yes |
| Sandpaper | Plate edges | nice |
| Tape measure (2 m) | ToF test, track | yes |
| Calliper (or a ruler) | Wheel diameter, track width | ruler is enough |
| Phone with slow-motion video | Stop-time evidence (T12–T14) | yes |
| Soldering iron | **Not needed** for this build | no |

---

## 3. Platform: plywood

**Plywood (bought: 1/4 in, 6.35 mm).** Reasons, in order of importance:

1. **No printer and no CAD needed.** Two 250 × 150 mm plates are cut in
   minutes.
2. **Electrically safe:** wood does not conduct, so a loose wire touching
   the deck cannot short anything (an aluminium deck could).
3. **Easy to change:** a misplaced hole is fixed by drilling another one.
4. **Stiff enough:** 1/4 in plywood under the motors keeps the axle
   straight; the weight sits low.

**Dimensions (from the actual parts, estimates until measured):**

| Constraint | Size | Result |
|---|---|---|
| FIT0450 under the plate, shaft across the car, motor body pointing forward | ~70 mm long, ~20 mm thick (estimate, 🔍) | motors occupy roughly y 20–100 at the plate's side edges |
| Upper deck: breadboard 165 × 55, Pi in case ~95 × 65, E-stop box 80 × 80 (seller dimensions; others estimates) | ~250 cm² + cable room | 250 × 150 mm |
| Lower deck: 2 holders ~60 × 47, power bank ~140 × 70, L298N ~43 × 43, Wagos + fuse ~70 × 40 | ~230 cm² | 250 × 150 mm |
| Line-sensor look-ahead: ≥ 150 mm ahead of the axle (simulator value) | axle 30 mm from the rear | sensor eyes at ~250 mm from the rear = ~220 mm ahead |

**Chosen: two 1/4 in plywood plates, 250 mm long × 150 mm wide, joined by
four ~40 mm nylon pillars.**

See the diagrams: [`img/car-top.svg`](img/car-top.svg) (top-down, both
decks) and [`img/car-side.svg`](img/car-side.svg) (side view with heights).

---

## 4. Layout (where everything goes)

Coordinates are millimetres from the **rear edge** (y) and from the
**centre line** (x, negative = left, seen from behind).

### Lower plate (1/4 in plywood)

| Part | Position | Notes |
|---|---|---|
| Motor axle line | y = 30 | Both FIT0450 hang **under** the plate, shaft on this line, motor body pointing forward (to about y ≈ 100, 🔍) |
| Motor braces | under, at the side edges, y ≈ 15–60 | Two per motor, one each side of the gearbox (§5.2) |
| Battery holders (2 × 3 × AA) | on top, y 15–75, x −68…−5 and +5…+68 | Over the drive wheels: weight on the driven wheels improves grip |
| Power bank | on top, y 70–140, across the width (leave ≥ 10 mm to the lower cable hole) | Strapped with zip ties through two pairs of holes |
| Caster | under, centre line, mounting plate's front edge ~20 mm from the nose (centre y ≈ 205, 🔍 depends on the plate size) | Its swivel circle must clear the line sensors by ≥ 5 mm (§5.3) |
| L298N (heatsink up) | on top, y 160–205, x −65…−20 | On four 6 mm nylon standoffs, clear of the caster screw heads |
| Wagos, fuse holder, C1, D1 | on top, y 160–230, x +25…+70 | Foam tape; nothing left of x = +20: the caster bolts come up through the centre strip (mark them from below first) |
| Line sensors (3) | hangers through the plate at y ≈ 240, x = −24, 0, +24; sensor eyes at the nose (y ≈ 245–255) | Sensor face 4–6 mm above the floor (3–8 mm works) |
| Pillar holes | (±65, 10), (±65, 240) | Drill both plates together |
| Cable hole | Ø 10 mm at (−40, 155) | Power wires up to the E-stop and the breadboard |

### Upper plate

| Part | Position | Notes |
|---|---|---|
| ToF (VL53L1X) | front edge, centre, looking forward | Nothing in front of it, not even a wire; 🔍 floor check T7 |
| Breadboard 830 (with the CAR Pico) | left side, lengthwise, flush with the left edge, y 40–205, x −75…−20 (as laid out 2026-12-09) | Pico at the rear end of the board, USB facing the Pi |
| Lamps (on the breadboard) | front end of the breadboard | Visible from the front and the camera |
| Pi 5, bare board (85 × 56 mm, no case: var's own 4 GB Pi, 2026-12-09) | front right, y 145–230, x +5…+61, ports toward the nose | GPIO header toward the breadboard; Active Cooler on; foam-tape pads under the corners + one zip tie (its holes are M2.5, the M3 standoffs do not fit) |
| E-stop box (80 × 80 mm) | rear right, flush with the right edge, y 15–95, x −5…+75; ≥ 5 mm to the breadboard, ~10 mm to the Pi | Clear of the rear pillars; screwed down; reachable from behind and both sides |
| Cable hole | Ø 10 mm at (−40, 25), behind the breadboard's rear end | E-stop wires and sense wires down |

---

## 5. Building the chassis (step by step)

> Do §5–§7 with **no electronics powered**. Cells stay in their packet.
> Everything in §5 can be done before the PiShop box (Pi, Picos,
> sensors) arrives; the order for those days is in
> [`BUILD_CHECKLIST.md`](BUILD_CHECKLIST.md), stage 2.

**Every position in §4–§5 is a layout choice, not a measurement of your
parts.** Before cutting or drilling, do a **dry layout**: put the real
parts on the plywood (or paper cut to the plate size), pencil around them,
and move any hole that lands under a part. Mark holes through the part
itself (brace, caster plate, L298N, E-stop box), not from a ruler, and do
one test joint per screw size. Fixed rules: nothing sits on a pillar spot;
pillars ≥ 5 mm taller than the tallest lower-deck part; the caster's swivel
circle clears the sensors by ≥ 5 mm; every screw end at least flush with
its nut; ≥ 10 mm of air under each tyre on the stand.

**Which screw goes where** (all bought 2026-12-07):

| Joint | Fastener | Hole in the plywood |
|---|---|---|
| Motor ↔ braces | #4-40 × 1 in pan screw (Robertson #0), washer under the head only, #4-40 nut | none (through the gearbox) |
| Brace ↔ lower plate | M4 × 16 hex cap, washer each side, M4 nut (7 mm wrench) | 4.5 mm |
| Caster ↔ lower plate | M4 × 16 hex cap, washer, M4 nut | 4.5 mm |
| Pillars, L298N feet, sensor hangers | Vibit M3 nylon standoffs, 12 mm nylon screws, nylon nuts | 1/8 in (3.2 mm) |
| E-stop box ↔ upper plate | spare M4 × 16 + nut, or 12 mm nylon M3 screws + nylon nuts (🔍 box hole size) | 4.5 mm or 1/8 in |

**Thread length matters.** 1/4 in plywood is 6.35 mm thick. An M4 × 16
through plywood + a ~2 mm bracket or caster plate leaves about 4–5 mm for
the washer and nut, which is just enough. Do not stack extra plywood under
an M4 × 16: the nut will not reach the thread. A nut is only safe when
the screw end comes at least flush with the nut's outer face.

### 5.1 Plates

1. Get two plates 250 × 150 mm. On the lower plate draw the **centre
   line** lengthwise and write **NOSE** at one end and **REAR** at the
   other. Mark which face is the top.
2. Draw the **axle line** across the plate **30 mm** from the rear edge.
3. Clamp both plates together, edges aligned. Drill the four **pillar
   holes** (1/8 in) at 10 mm from the side edges and 10 mm from the
   front/rear edges, through both plates. Mark both plates "this side up"
   and which end is the nose.
4. Drill the two **cable holes** (10 mm, or several 1/8 in holes filed
   together) at the positions in §4: lower plate (−40, 155), upper plate
   (−40, 25).
5. Sand any splinters. ✅ **Check:** the plates line up hole for hole.

### 5.2 Motors (lower plate)

The FIT0450 has a TT-style gearbox: two mounting holes run straight
through the gearbox, **parallel to the output shaft**. So each motor
bolts flat against the upright leg of a corner brace, and the brace's
other leg screws to the underside of the plate.

**Default (2026-12-09): one brace per motor**, upright leg on the
gearbox's **inner** face, flat leg pointing **inward** under the plate.
With the gearbox's outer face at the plate edge, an outer brace's flat
leg would have to reach past the edge or sit over the gearbox (no room
for the M4 nut), so it is not used. Diagram:
`/mnt/project-files/stormguard/build/step2-motor-mount.png` (project files).

1. **🔍 Pinout first.** With the meter on Ω, find the two motor pins on
   the FIT0450 cable (a few ohms between them; `WIRING_GUIDE.md` §3.4).
   Write the order on masking tape on the motor.
2. **🔍 Test-fit one motor.** Hold a brace's upright leg against each face
   of the gearbox (one brace on the inner face, one on the outer face, as
   in a 2-wheel robot kit). Check three things:
   * a brace hole lines up with each gearbox hole. If a brace has only one
     usable hole, mark the second through the gearbox hole and drill it
     with the 1/8 in bit (steel: clamp the brace, slow speed, a drop of
     oil, safety glasses);
   * the outer brace does not cover the output shaft or touch the wheel
     hub (if it does, use only the inner brace for that motor);
   * the screw is long enough: push a #4-40 × 1 in screw (washer under the
     head) through brace → gearbox → brace and thread the nut on. The
     screw end must come at least flush with the nut. If it does not, use
     **one brace** (inner face) per motor and put the washer under the
     screw head on the outer gearbox face.
3. Assemble both motors: two screws per motor, nuts on the inner side.
   Tighten with the Robertson #0 until snug, then stop: **the gearbox is
   plastic** and cracks if crushed. The motor must not rock on the brace.
4. Hold motor + braces **under** the lower plate: output shaft on the
   axle line (y = 30) pointing **outward**, motor body pointing toward
   the nose, the gearbox's outer face at the plate's side edge so the
   wheel sits just outside the plate. Mark the brace holes on the plate.
5. Drill **4.5 mm** at the marks. Fix each brace with an **M4 × 16**,
   washer under the head (top of the plate), washer + M4 nut under the
   brace. Tighten with the 7 mm wrench. Heads go **on top**, so nothing
   sticks down near the wheels.
6. Same on the other side, mirrored. Lay a ruler across both shafts:
   they must be on **one straight line**, square to the centre line.
7. Push a **65 mm wheel** onto each shaft (**🔍** it must not wobble or slip
   when you hold the wheel and twist the motor body; if it does not fit,
   stop and ask).
8. ✅ **Check:** push each wheel sideways and up: the motor does not move.
   Spin each wheel by hand: it turns freely and nothing rubs.

### 5.3 Caster and ride height

The 38 mm caster is **about 1 cm shorter** than the wheels' axle height
(var's estimate, 2026-12-07; step 6 measures it), so the nose sits low without a shim. A
**slightly** low nose is fine and even helps: the line sensors then sit
close to the floor.

1. Turn the plate over. Place the caster on the centre line with the
   front edge of its mounting plate **~20 mm from the nose**. Mark its
   holes, drill **4.5 mm**.
2. **🔍 Sweep check before screwing:** turn the caster a full circle. Its
   wheel must stay **≥ 5 mm behind** the line-sensor hanger line
   (y ≈ 240). If it reaches further, move the caster back until it clears
   (the car is just as stable with the caster 3–4 cm further back).
3. Shim, if you shim at all, only by **≤ 3 mm** with these screws: two or
   three M4 washers on each screw between caster plate and plywood. A
   1/4 in plywood shim is too thick for an M4 × 16 (§5 "Thread length").
4. Screw the caster on: M4 × 16 from the top, washer, caster plate (and
   shim washers), washer, nut.
5. Stand the car on a flat table. **Expected: front a few mm low** (up to
   ~8 mm). Check that the rear wheels still carry the car (press on the
   nose: the wheels must not lift).
6. **Measure the ride height H**: floor to the underside of the lower
   plate, at the axle. Write it down (expected ~50–65 mm, estimate). Also
   measure the height of the plate's underside at the nose. You need
   both for the sensor hangers (§5.4) and the stand (§8).
7. ✅ **Check:** all three wheels touch the table; the caster swivels a full
   turn without hitting anything.

### 5.4 Line sensors

(The TCRT5000 boards came with the Amazon order, so this can be done now.)

1. Drill three 1/8 in holes across the nose at x = −24, 0, +24 mm,
   y ≈ 240 (adjust so each board's mounting hole lines up and the sensor
   eyes point to the floor at the nose).
2. Each hanger: a 12 mm nylon screw from the **top** of the plate into
   the female end of a standoff stack; the stack's male end goes through
   the board's hole and takes a nylon nut. Sensor (the black two-eyed
   part) faces the floor.
3. Choose the stack from the kit's lengths so the sensor face sits
   **4–6 mm above the floor** with the car standing on its wheels and
   caster (3–8 mm still works). A stack of coins is a good gauge.
4. Keep the boards' pins pointing up or back so the jumpers do not drag
   on the floor.
5. ✅ **Check:** all three sensor faces at the same height (± 1 mm), and
   the caster still swivels freely past them.

### 5.5 Lower-deck parts

1. Battery holders: two strips of foam tape + a zip tie each, at the rear
   (§4), leads toward the centre. Place the foam strips beside the brace
   screw heads (or move a holder forward until it sits flat).
2. Power bank: across the middle, two zip ties through drilled holes, USB-C
   port toward the cable hole. (Not needed until driving; leave it off
   until then if you have not bought it yet.)
3. L298N: **pull off the ENA and ENB jumper caps now** (bag them), leave the
   5 V regulator jumper on. Mount it heatsink up on **four 6 mm M-F
   standoffs**: 12 mm nylon screw from under the plate into each
   standoff's female end, male end up through the board's corner hole,
   nylon nut on top. Screw terminals face the Wago area.
4. Wagos, fuse holder, C1, D1: foam tape in the Wago area (§4), wired in
   `WIRING_GUIDE.md` §5.

### 5.6 E-stop

1. Fit the button into the yellow box's hole and tighten its ring nut
   from inside.
2. Cut two pieces of **18 AWG** wire ~30 cm long (red, or mark them with
   red tape), strip 7 mm at the contact end and 11 mm at the far end.
   Twist each stripped end tight. Screw one into each of the contact's
   two terminals. Pull them out through the box's cable entry and
   zip-tie them **inside** the box (strain relief).
3. **Meter (continuity):** button released → the two wires beep; pressed →
   no beep. Leave it pressed.
4. Screw the box to the **upper** plate (§4) through its base holes: a
   spare M4 × 16 + nut each if the holes take M4, otherwise 12 mm nylon
   M3 screws + nylon nuts (🔍 hole size). **Never tape alone:** the button
   is hit hard.

### 5.7 Upper deck and pillars

1. Pillars: at each corner, **two 20 mm M-F standoffs** screwed together
   (≈ 40 mm). Fix each pillar to the lower plate with a 12 mm nylon screw
   from **below** into the bottom standoff's female end.
2. Top end: the male thread is ~6 mm, shorter than the 6.35 mm plywood,
   so a nut on top would not catch it. Either
   * put an **F-F standoff** on top if the kit has them and screw down
     through the upper plate with a 12 mm nylon screw, **or**
   * from the top of the upper plate, drill each pillar hole out to
     **10 mm, about 3 mm deep** (a shallow recess), so the nylon nut sits
     in the recess and grips the thread.
3. **Clearance:** with the upper plate on, the L298N heatsink and the
   power bank must clear it by ≥ 5 mm. If not, add a 6 mm or 10 mm
   standoff to every pillar.
4. Feed the E-stop and power wires through the cable holes. Fix the upper
   plate.
5. Breadboard: foam tape on its back, position from §4. Check first that
   its rails are continuous (`WIRING_GUIDE.md` §2). (Its parts come with
   the PiShop box; the board itself can go on now.)
6. Pi (bare board, no case; plywood does not conduct): fit the Active
   Cooler first (peel the pads, push its two pins through the board
   holes, plug its lead into the FAN header). Four small foam-tape pads
   under the corners, press it onto the plate, then one zip tie over the
   board through two 1/8 in holes beside it (clear of the header and
   ports). No screws: the Pi's holes are M2.5, the kit's standoffs are M3.
7. ToF on the front edge: foam tape on a small wooden block or folded
   card so it looks straight ahead, nothing in its view. The nose sits a
   little low (§5.3), so tilt the ToF **up** by the same few degrees.
8. ✅ **Check:** pick the car up and shake it gently: nothing moves. Roll it
   by hand: it rolls straight.

---

## 6. Cable management and short protection

* **Route by type.** Motor and battery wires stay on the lower plate,
  along the edges. Signal jumpers (encoders, line sensors) go up through
  the front of the car; the UART jumpers run straight from the Pi header to
  the breadboard. Cross power and signal wires at right angles, never in
  one bundle.
* **Twist** each motor's two leads together; twist the encoder cable's
  wires loosely.
* **Zip-tie** bundles to the plate every ~8 cm, through two 3 mm holes
  drilled side by side. Leave a little slack at each connector (a tug on a
  wheel must not pull a jumper).
* **Nothing drags.** Check that no wire hangs within 15 mm of the floor or
  touches a wheel. Line-sensor jumpers leave the boards upward.
* **Cover bare metal.** Electrical tape over the fuse-holder joints, the
  E-stop terminals (inside the box is fine), any stripped length that
  shows outside a Wago, and the TVS/C1 legs. Each Wago lever closed and
  every wire tug-tested.
* **No loose metal on the deck:** no stray screws, nuts or resistor legs.
  Cut excess component legs before power.
* **Label** every signal wire at both ends (masking tape, e.g. `L-A`,
  `ENB`, `S-C`).
* **One ground joint** between motor and logic grounds (P4). Do not add
  another "just in case".
* **The breadboard never carries motor current.** Only the 1 kΩ sense wire
  (~6 mA) and the ground link come up from the Wagos.

---

## 7. Roadside Weather Unit assembly

1. RWU Pico into the half-size breadboard, straddling the centre gap, USB
   at the board edge.
2. Wire rows R1–R14 (`WIRING_GUIDE.md` §7).
3. Tile: a dab of **thermal paste** under the DS18B20's metal tip, then tape
   it flat on the tile with one strip of tape across (not over the whole
   tip). YL-69 fork flat at the far edge of the tile, tines touching the
   surface, taped across its plastic end.
4. BME280 about 10 cm above and beside the tile, out of any spray (tape it
   to a small upright card).
5. The breadboard sits on a book **above and behind** the tile. The tile
   can go in a freezer; **the electronics never do**.
6. Test: `COMPONENT_TESTING.md` T1.

Diagram: [`img/wiring-rwu.svg`](img/wiring-rwu.svg).

---

## 8. Stationary bench configuration (the test stand)

The test stand is the same car, lifted so both drive wheels spin in the
air. It is **not** a separate design. Every first power-up, watchdog test
and fault injection happens here (`COMPONENT_TESTING.md` T0–T17).

1. **Block height.** Ride height H from §5.3 + **at least 15 mm**. Example:
   H = 58 mm → blocks ≥ 73 mm. A 2×4 offcut **standing on edge** (89 mm) or
   a stack of books works; two 5 cm blocks may **not** be enough.
2. **Where.** Only under bare plywood, never under a motor, brace or the
   caster. The motors hang under the plate from the rear to about
   y ≈ 100 at both side edges, so:
   * **rear block:** a short offcut (≤ 100 mm long, so it fits between the
     two gearboxes) across the car under the rear edge, half of it
     sticking out behind the car;
   * **front block:** across the plate at y ≈ 110–150, just ahead of the
     motors and behind the caster. Turn the caster so its wheel trails
     toward the nose, away from the block.
   🔍 Check on your car that neither block touches a motor, an encoder or
   the caster.
3. **Clearance check.** Spin each wheel by hand: ≥ 10 mm of air under the
   tyre. The caster may hang free. Line sensors must not touch the blocks.
4. **Secure it.** The car must not walk off the blocks if a wheel grabs: a
   loop of masking tape from the plate to each block, or a heavy book
   against the side.
5. **Reachable E-stop.** Place the car so the E-stop is closest to you.
6. **Connections on the stand.** Pi on its 27 W supply (or the power
   bank), car Pico on the Pi's USB (or on the laptop for T14), RWU on the
   laptop. Cells in only for the tests that need motor power.

## 9. Fully mobile configuration

Only after T12, T13 and T14 have passed (`COMPONENT_TESTING.md`).

1. Everything on board: Pi on the power bank, car Pico on the Pi's USB, no
   cable to the laptop (telemetry and the RWU travel over Wi-Fi).
2. Check every zip tie and Wago again; shake test; nothing dragging.
3. **Track.** 25 mm matte black gaffer tape on white poster board or a
   light matte floor: two ~1.5 m straights joined by curves of ~0.5 m
   radius (6.14 m per lap, the simulated oval), no curve tighter than
   0.4 m. No tape joints across the line on the straights. The obstacle
   box goes on a **straight** (the ToF cannot see round curves).
4. **Run order:** E-stop pressed → start StormGuard (with your calibration
   options) → console HARDWARE, all `alive` → car on the line → release
   E-stop → speed 20 rpm, ARM, Line following. Raise only when it tracks the line.
5. Stand by the E-stop with the car in reach. Continue with
   [`INTEGRATION_GUIDE.md`](INTEGRATION_GUIDE.md).
