# Build checklist (chronological)

One list from today to a car that has passed its safety gate. Tick items
in order; each points to the guide with the details. Three stages, split
by what you have in your hands. Written 2026-12-04, stages re-cut for the parts in hand on 2026-12-07;
**nothing is ticked yet**. The parts list itself (quantities, connections, arrival
checks) is [`HARDWARE_CHECKLIST.md`](HARDWARE_CHECKLIST.md).

* **Stage 1:** no hardware needed (laptop and QNX VM only).
* **Stage 2:** everything in hand on 2026-12-07: the Amazon.ca order
  (L298N + wheels set, TCRT5000 boards, AA holders, ELEGOO kit, fuses),
  the **Digi-Key** order (FIT0450 motors, VL53L1X, E-stop + box, fuse
  holder, PC817, TVS, diodes, capacitor, resistor kit), the Vibit standoff
  kit, the university breadboard and jumpers, and the Home Depot parts.
  Chassis, motor power path and a first motor spin on the stand.
* **Stage 3:** needs the **PiShop** box (Pi 5 kit, two Pico 2, BME280,
  DS18B20, YL-69, cooler), due Wed 2026-12-09. (QNX already runs on a
  Pi 5, see `PLAN.md`.)

Legend: 🔍 = a physical check nobody has done yet; 🛑 = safety gate, do
not continue until it passes.

---

## Stage 1: no hardware needed

### Software on the Windows PC

- [ ] Pull the branch with these guides and rebuild the QNX binaries with
      the SDP (`QNX_DEPLOYMENT.md` §6). **Needed:** `sg-controld` gained the
      calibration options (`--line-white`, `--wheel-mm`, `--wet-raw`,
      `--envelope` …); they were type-checked here, not yet built with `qcc`.
- [ ] Run the new options once in the QNX VM:
      `bin/sg-controld --help` lists them; a bad value
      (`--wheel-mm 5`) exits with an error (VM set-up as before, `docs/QNX.md`).
- [ ] Install Python 3 and `python -m pip install pyserial`
      (for `sgframes.py`, `rwu_forward.py`).
- [ ] Install VS Code + PlatformIO, or use the command line
      (`FIRMWARE.md` §1); build both firmware envs (`FIRMWARE.md` §2) so
      the `.uf2` files are ready before the Picos arrive.
- [ ] Download the QNX Pi 5 quick-start image through the QNX Software
      Center and install Raspberry Pi Imager (`QNX_DEPLOYMENT.md` §2).
- [ ] Dashboard: `cd dashboard && npm ci && npm run build` on the laptop
      (`QNX_DEPLOYMENT.md` §10).

### Reading and preparation

- [ ] Read `WIRING_GUIDE.md` §0 (physical pin vs GPIO number, the damage
      rules) and `POWER_GUIDE.md` §1, §5, §6.
- [ ] Print or keep open: `WIRING_GUIDE.md` §1–§7 tables and the diagrams in
      `img/`; `COMPONENT_TESTING.md`; `test_log_template.csv`.
- [ ] Copy `test_log_template.csv` to
      `benchmarks/results/hw-tests-<date>.csv` for the trial log.
- [ ] Decide the track shape and size from the room
      (`BUILD_GUIDE.md` §9; oval, straights ≥ 1.5 m for the obstacle test).

---

## Stage 2: chassis, power and motor spin (parts on hand, before PiShop)

Everything here uses parts already in hand on 2026-12-07: the Amazon.ca
and Digi-Key orders, the university breadboard and jumpers, and the Home
Depot parts (`BUILD_GUIDE.md` §2.3). **You do not need to wait for the
PiShop box** (Pi kit, Picos, BME280, DS18B20, YL-69, due Wed 2026-12-09)
to do any of it. Planned for Tue 2026-12-08.

### Still to buy (cheap, when convenient)

- [ ] Not bought on 2026-12-07 and not needed until stage 3 or driving:
      6 AA **NiMH** + charger (for the spin check below, six fresh **alkaline**
      AAs are acceptable instead, T10a only), 5 V
      3 A power bank + USB-C cable, 2 micro-USB **data** cables, thermal
      paste, foam tape, zip ties, gaffer tape, poster board, tile, stand
      blocks, box, electrical tape, masking tape. Ask before buying
      anything not on that list.
- [ ] Optional: 4 × **M4 × 25** screws, only if you want a thick shim to
      level the nose (`BUILD_GUIDE.md` §5.3; a slightly low nose is fine).
- [ ] Confirm the tools in `BUILD_GUIDE.md` §2.5: multimeter, Robertson
      #0, 7 mm wrench, drill with 1/8 in, 4.5 mm and 10 mm bits.

### Unpack and check what arrived

- [ ] SazkJere set: L298N module, 65 mm wheels. 🔍 Remove the **ENA/ENB
      jumper caps** on the L298N now and keep them in a bag
      (`WIRING_GUIDE.md` §4.1); leave the **5 V regulator jumper on**.
- [ ] FIT0450 × 2: 🔍 motor and encoder cable ends (`WIRING_GUIDE.md`
      §3.4), 🔍 wheel push-fit on the D shaft.
- [ ] Digi-Key small parts: E-stop + yellow box, fuse holder, P6KE12A,
      100 µF capacitor, PC817, 1N4148, resistor kit, VL53L1X + cables.
- [ ] TCRT5000 boards: 🔍 pins fitted, labels AO/DO/GND/VCC (order varies,
      write it down).
- [ ] Count jumpers: **F-M ≥ 21** (+3 for the spin check), M-M ≥ 30
      (`BUILD_GUIDE.md` §2.4).
- [ ] Fuses: T3A time-lag, 5 × 20 mm.
- [ ] Vibit kit: which standoff lengths are there, and are there **F-F**
      standoffs (decides the top of the pillars, `BUILD_GUIDE.md` §5.7)?

### Chassis (`BUILD_GUIDE.md` §5)

- [ ] Cut the two 250 × 150 mm plates from the 1/4 in plywood; mark the
      centre line, NOSE/REAR and the axle line **30 mm** from the rear
      (§5.1, `img/car-top.svg`).
- [ ] Drill both plates clamped together for the four pillar holes
      (1/8 in); drill the two 10 mm cable holes (§5.1).
- [ ] Motors (§5.2): 🔍 pinout with the meter; 🔍 test-fit a motor
      between two corner braces with the #4-40 × 1 in screws (holes line
      up, shaft clear, screw reaches through the nut); fix the braces under
      the lower plate with M4 × 16 + nuts; wheels on; shafts in line.
- [ ] Caster (§5.3): front edge of its plate ~20 mm from the nose,
      🔍 swivel circle clears the sensor line by ≥ 5 mm; M4 × 16; no
      plywood shim (washers only, ≤ 3 mm). Front a few mm low is fine.
      **Measure and write down ride height H** and the nose height.
- [ ] Line-sensor hangers (§5.4): standoff stacks at y ≈ 240, sensor faces
      4–6 mm above the floor (3–8 mm works), all three level.
- [ ] L298N on four 6 mm standoffs; battery holders on foam tape (§5.5).
- [ ] E-stop into its box, two 18 AWG wires, continuity check, box
      screwed to the upper plate (§5.6).
- [ ] Pillars: two 20 mm M-F per corner; F-F or 10 mm recess at the top;
      ≥ 5 mm clearance over the L298N heatsink (§5.7). Dry-fit both decks.
- [ ] 📹 Film short clips of the build (`demo/footage.md`, "Build clips").

### Power path (`WIRING_GUIDE.md` §5, §4.2)

- [ ] Charge the 6 NiMH cells (or have 6 fresh alkaline AAs for T10a only).
- [ ] T0 continuity checks on the power path, no cells
      (`COMPONENT_TESTING.md` T0).
- [ ] Join the two 3 × AA holders in series (W1); measure **7.2–8.5 V**
      with fresh NiMH (8.5–9.7 V with alkaline). 🔍 About half that means
      one holder is reversed. Cell out again.
- [ ] Wire W2 → fuse holder (T3A) → W3 → E-stop (NC, **in series**) →
      VBAT_SW; C1 and D1 (**band to VBAT_SW**) across VBAT_SW and GND_M (a);
      GND_M (a) → GND_M (b). All 18 AWG, 11 mm strip, every lever tug-tested.
- [ ] L298N +12V from VBAT_SW, GND from GND_M (a) (M7, M8). 5V terminal
      empty. Label every wire end with masking tape.
- [ ] With cells in and E-stop pressed: VBAT_SW 0 V. Released: VBAT_SW =
      battery voltage and the L298N LED on; its 5V terminal ≥ 4.75 V.
      Press the E-stop again. (The full T10 runs again with the Pico.)

### Test stand, first motor spin

- [ ] Build the stand: blocks at least **ride height + 15 mm**, only under
      bare plywood (`BUILD_GUIDE.md` §8); wheels spin free.
- [ ] Motor cables into OUT1/OUT2 (left) and OUT3/OUT4 (right).
- [ ] **T10a early spin check** (`COMPONENT_TESTING.md`): each wheel spins
      both ways, the E-stop stops it every time. Then remove the temporary
      jumpers and **both EN caps**. 📹 Film the first spin and an E-stop
      press.
- [ ] Log T0 and T10a in `benchmarks/results/hw-tests-<date>.csv`.

### Track

- [ ] Lay the track: poster board, 25 mm matte gaffer line, curves no
      tighter than `BUILD_GUIDE.md` §9 says.
- [ ] Obstacle box ≥ 20 cm tall with a matte face.

---

## Stage 3: when the PiShop box arrives (Wed 2026-12-09)

### Arrival checks

- [ ] Pi kit: 🔍 microSD present and its size; power supply; case.
- [ ] Picos: headers fitted.
- [ ] Encoder output type (open collector or push-pull) is 🔍 unknown:
      T6a measures it before the dividers are trusted.

### Pi and QNX (`QNX_DEPLOYMENT.md`)

- [ ] Flash the QNX image with Pi Imager ("Use custom", **no** OS
      customisation) (§3); add `wpa_supplicant.conf` for Wi-Fi.
- [ ] First boot with **nothing on the header** (§4): `ssh` in, `uname -a`.
- [ ] 🔍 **UART check** (§5): is the QNX serial console on pins 8/10? If
      yes, follow §5 before wiring the car Pico.
- [ ] Copy the binaries, run the unit tests on the Pi (§7), the QNX feature
      test with the simulated car (§8).
- [ ] **PI-SIMCAR timing matrix** (`BENCHMARKING.md` §2 step 1) as soon as
      QNX boots: no wiring needed, 100 minutes.

### Firmware (`FIRMWARE.md`)

- [ ] Flash `rwu` to Pico #2 and `car` to Pico #1 (§3); mark which is which
      with tape.
- [ ] Verify both (§4).

### Wiring, in this order (`WIRING_GUIDE.md`)

- [ ] RWU breadboard (§7, R1–R14).
- [ ] Car logic: rails (§2), lamps (§3.1), ToF (§3.2), line sensors (§3.3),
      encoder dividers (§3.4), PC817 sense (§3.5), L298N control pins with
      the 10 kΩ EN pull-downs (§4.1).
- [ ] Motor power path (§5, built in stage 2): add the PC817 sense jumper
      and the GND_M (b) → breadboard GND link (P4, one-star grounding §6).
      **Motor cables out** of OUT1–OUT4 until T11.
- [ ] UART link Pi ↔ car Pico (§1, U1–U4) only after the UART check.
- [ ] Cross-check every pin against `WIRING_GUIDE.md` §8.

### Component tests (`COMPONENT_TESTING.md`), in order

- [ ] T0 continuity, no power.
- [ ] Phase A: T1 RWU, T2 car Pico + lamps, T6a encoder levels,
      **T9 EN pull-downs**, T10 motor power path.
- [ ] Phase B: T3 Pi, T4 UART link, T5 line sensors (write the calibration
      values), T6b encoder counts + T6 wheel/track measurements, T7 ToF,
      T8 E-stop sense.
- [ ] Put the measured values into `car.args` (`INTEGRATION_GUIDE.md` §1)
      and check `sg-controld` prints them.
- [ ] Phase C on the stand: T11 motors.
- [ ] 🛑 **T12 E-stop under motion**.
- [ ] 🛑 **T13 command watchdog**.
- [ ] 🛑 **T14 hardware watchdog**.
- [ ] T15 stall cut, T16 link loss.
- [ ] Phase D: T17 RWU → car over the network; R3 film-probe calibration.
- [ ] 🛑 Gate before mobile testing (`COMPONENT_TESTING.md`, last section)
      all ticked and logged.

### Integration and evidence

- [ ] `INTEGRATION_GUIDE.md` §2.1–2.7 on the stand.
- [ ] BENCH timing matrix (`BENCHMARKING.md` §2 step 2), twice on different
      days.
- [ ] DS18B20 checks: ice-water offset and the freezer lag test
      (`docs/CALIBRATION.md` §1, §1b).
- [ ] `INTEGRATION_GUIDE.md` §3 checklist, then §2.8–2.11 on the track.
- [ ] Watchdog, E-stop and recovery trials, n = 10 / 10 / 5
      (`BENCHMARKING.md` §4, §5).
- [ ] Predictive vs reactive A/B on the chilled tile (`BENCHMARKING.md` §6).
- [ ] Results into `docs/BENCHMARKS.md` with labels; commit the raw CSVs.
- [ ] Record the video (`DEMO_GUIDE.md`).
