# Build checklist (chronological)

One list from today to a car that has passed its safety gate. Tick items
in order; each points to the guide with the details. Three stages, split
by what you have in your hands. Written 2026-12-04; **nothing is ticked
yet**. The parts list itself (quantities, connections, arrival
checks) is [`HARDWARE_CHECKLIST.md`](HARDWARE_CHECKLIST.md).

* **Stage 1:** no hardware needed (laptop and QNX VM only).
* **Stage 2:** parts you already have or will have tomorrow: the Amazon.ca
  order (SazkJere L298N + wheels set, TCRT5000 boards, AA holders, ELEGOO
  kit, fuses, standoffs), the university breadboard and jumpers, and the
  local hardware-store items.
* **Stage 3:** needs the remaining parts: **PiShop** (Pi 5, two Pico 2,
  BME280, DS18B20, YL-69, cooler; the Pi kit has its own cooler, 27 W
  supply and microSD) and **Digi-Key** (FIT0450 motors,
  VL53L1X, STEMMA cables, E-stop + box, PC817, TVS, diodes, capacitor,
  fuse holder, resistor kit), expected Dec 5–9.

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

## Stage 2: with parts on hand (Amazon, university, local)

### Shopping (local, cheap)

- [ ] Buy the local items in `BUILD_GUIDE.md` §2.3 and §2.4: plywood plates,
      caster, L brackets, M3 screws/nuts/washers, hook-up wire, **Wagos
      (2 × 221-415, 4 × 221-413)**, 6 AA NiMH + charger, 5 V 3 A power bank
      + USB-C cable, 2 micro-USB **data** cables, thermal paste, foam tape,
      zip ties, gaffer tape, poster board, tile, wood blocks, box, electrical
      tape, masking tape. Ask before buying anything not on that list.
- [ ] Confirm the tools in `BUILD_GUIDE.md` §2.5 (multimeter is a must).

### Unpack and check what arrived

- [ ] SazkJere set: L298N module, 65 mm wheels. 🔍 Remove the **ENA/ENB
      jumper caps** on the L298N now and keep them in a bag
      (`WIRING_GUIDE.md` §4.1); leave the **5 V regulator jumper on**.
- [ ] TCRT5000 boards: 🔍 pins fitted, labels AO/DO/GND/VCC (order varies,
      write it down).
- [ ] Count jumpers: **F-M ≥ 21**, M-M ≥ 30 (`BUILD_GUIDE.md` §2.4).
- [ ] Fuses: T3A time-lag, 5 × 20 mm.
- [ ] AA holders: two 3 × AA holders; 🔍 check each lead's polarity with
      the meter once cells are in.

### Chassis (`BUILD_GUIDE.md` §3–§6)

- [ ] Cut / get the two 250 × 150 mm plates; mark the layout from
      `BUILD_GUIDE.md` §4 and `img/car-top.svg`.
- [ ] Drill both plates clamped together for the pillar holes; drill the
      caster, cable-pass and E-stop-box holes (`BUILD_GUIDE.md` §5.1).
- [ ] Motor mounts: 🔍 use one SazkJere **TT motor as a template** for the
      L-bracket and M3 × 30 holes; the FIT0450 has a TT-style gearbox, but
      check its holes against the template when it arrives before final
      drilling of anything that differs (`BUILD_GUIDE.md` §5.2).
- [ ] Fit the caster and measure ride height with a 65 mm wheel held in
      place (`BUILD_GUIDE.md` §5.3); write it down.
- [ ] Line-sensor hangers from nylon standoffs, sensor faces 4–6 mm above the
      floor, 24 mm apart (`BUILD_GUIDE.md` §5.4).
- [ ] Mount the L298N on standoffs (lower plate) and the breadboard (foam
      tape, upper plate).
- [ ] Assemble the pillars; dry-fit both decks.

### Power path, part 1 (no E-stop yet, no motors)

- [ ] Charge the 6 NiMH cells.
- [ ] Join the two 3 × AA holders in series (`WIRING_GUIDE.md` §5, W1);
      measure **7.2–8.5 V** with fresh cells. 🔍 ≈ 4 V means one holder is
      reversed.
- [ ] Mount the cell holders, Wagos and the cable route; label every wire
      end with masking tape. **Do not connect the battery to the L298N yet:**
      the fuse holder and E-stop are in the Digi-Key order.

### Test stand and track

- [ ] Build the stand: blocks at least **ride height + 15 mm**
      (`BUILD_GUIDE.md` §8); check the wheels spin free with the car on it.
- [ ] Lay the track: poster board, 25 mm matte gaffer line, curves no
      tighter than `BUILD_GUIDE.md` §9 says.
- [ ] Obstacle box ≥ 20 cm tall with a matte face.

---

## Stage 3: when the PiShop and Digi-Key parts arrive

### Arrival checks

- [ ] Pi kit: 🔍 microSD present and its size; power supply; case.
- [ ] Picos: headers fitted.
- [ ] FIT0450: 🔍 motor and encoder cable ends (`WIRING_GUIDE.md` §3.4),
      🔍 wheel push-fit on the D shaft, 🔍 mounting holes vs the template.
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
- [ ] Motor power path with fuse, E-stop (NC, **in series**), TVS and
      capacitor (§5), one-star grounding (§6), L298N power (§4.2). Motor
      cables **out** of OUT1–OUT4 for now.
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
