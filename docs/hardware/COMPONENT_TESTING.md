# Component testing, one subsystem at a time

Run these tests **in order**. Each one adds one subsystem to things that
already passed, so when something fails you know where to look. Do not skip
ahead: in particular, **the car does not leave the test stand until T12,
T13 and T14 (E-stop, command watchdog, hardware watchdog) have passed.**

Nothing below has been run yet (written 2026-12-04). Write the result of
every test (date, PASS/FAIL, numbers) into the log template
[`test_log_template.csv`](test_log_template.csv) (copy it to
`benchmarks/results/hw-tests-<date>.csv`). A test passes only when it has
actually run and met its criteria.

Common references: wiring rows (U1, P1, E1 …) are in
[`WIRING_GUIDE.md`](WIRING_GUIDE.md); commands on the Pi in
[`QNX_DEPLOYMENT.md`](QNX_DEPLOYMENT.md); fixes in
[`TROUBLESHOOTING.md`](TROUBLESHOOTING.md).

**Tools used in many tests**

* Multimeter: DC volts (20 V range) and continuity (beep).
* `scripts/hw/sgframes.py` decodes what the Picos send (from a `.sglog`
  recording, or live from a USB port).
* `scripts/hw/telemetry_log.py` records the car's telemetry and events to
  CSV.
* A phone that films **slow motion** (120 or 240 fps) for stop timings.

| Phase | Tests | Needs |
|---|---|---|
| A. Laptop only | T1 roadside unit, T2 car Pico + lamps, T6a encoder levels, T9 pull-downs, T10 motor power path (T10a early spin check needs no Pico) | Picos, breadboards, sensors, Wagos, cells (no Pi needed) |
| B. Pi + QNX | T3 Pi under QNX, T4 UART link, T5 line sensors, T6b encoder counts, T7 ToF, T8 E-stop sense | Pi booting QNX |
| C. Motion on the stand | T11 motors, T12 E-stop, T13 command watchdog, T14 hardware watchdog, T15 stall cut, T16 link loss | Everything, wheels in the air |
| D. Network weather | T17 roadside unit → car | RWU + car + laptop on one network |

---

## T0. Visual and continuity inspection (before any power)

* **Components:** the assembled car or the part you are about to power.
* **Do:** with the meter on continuity, and **no cells, no USB**:
  1. 3V3 rail ↔ GND rail: **no beep**.
  2. VBAT_SW ↔ GND_M: no steady beep (a short chirp while C1 charges is
     normal).
  3. W2 (battery +) ↔ GND_M: no beep.
  4. Each Pico pin you wired ↔ its neighbour pins: no beep.
  5. Look: no bare wire ends touching; P6KE12A band toward VBAT_SW; C1 stripe
     toward GND_M; PC817 dot at pin 1; ENA/ENB jumper caps **removed**.
* **Pass:** all five as stated. **Fail →** find the short before going on.

---

## T1. Roadside Weather Unit on the laptop (Phase A)

* **Components:** RWU Pico (flashed `rwu`), second breadboard, BME280,
  DS18B20 + 4.7 kΩ, YL-69 fork + board, laptop.
* **Wiring:** `WIRING_GUIDE.md` §7, rows R1–R14.
* **Commands:** **[Windows PowerShell]**
  ```powershell
  python -m pip install pyserial      # once
  python scripts\hw\sgframes.py serial COM6 --seconds 60 -o rwu-t1.csv
  ```
* **Expected console output** (one line per second, values will differ):
  ```
  [  12.0 s] RWU air  21.43 C bme=1  RH  23.5 %  surface  21.06 C ds18b20=1  wet_raw  112  frames 120 errors 0
  ```
* **Physical behaviour:** the RWU Pico's on-board LED blinks once a second.
* **Checks and pass criteria:**

  | Check | Pass |
  |---|---|
  | `bme=1`, `ds18b20=1`, `errors 0` | all three, for 60 s |
  | Air temperature | within ±2 °C of a room thermometer (estimate of a fair check; BME280 datasheet ±1 °C, self-heating adds a little) |
  | Pressure (open `rwu-t1.csv`, column `pressure_dhPa` ÷ 10) | about 920–950 hPa in Edmonton (absolute pressure at ~670 m; estimate) |
  | Breathe on the BME280 | RH rises by > 10 % within 10 s |
  | DS18B20 vs air, both at rest for 5 min | within 1 °C |
  | Hold the probe tip in your hand | rises towards 30 °C within a minute |
  | Touch the fork tines with a wet finger | `wet_raw` rises by > 500 counts |
* **Common failure causes:** `bme=0`: SDA/SCL swapped, STEMMA cable in the
  wrong socket colour order, BME280 not at 0x77. `ds18b20=0` or −127/85 °C:
  missing 4.7 kΩ pull-up, data on the wrong pin. `wet_raw` stuck: YL-69 VCC
  on the 3V3 rail instead of GP21, AO/DO mixed up. No lines at all: wrong
  COM port, another program has the port open, charge-only cable.
* **Troubleshooting:** `TROUBLESHOOTING.md` §5 and §6.

---

## T2. Car Pico, rails and lamps (Phase A, no Pi, no cells)

* **Components:** CAR Pico (flashed `car`) on the car breadboard, 3 LEDs +
  330 Ω, laptop USB.
* **Wiring:** rows P1, P2, L1–L3 only.
* **Do:** plug the CAR Pico into the laptop.
* **Expected:** red lamp **flashes twice per second** (failsafe: no
  commands). Green and yellow off. A COM port appears.
* **Measure:** 3V3 rail to GND = **3.2–3.4 V**.
* **Pass:** red flashing at ~2 Hz and 3.2–3.4 V. **Fail:** no light → LED
  reversed or wrong pin; 3V3 wrong → P1/P2 wiring; nothing at all →
  `FIRMWARE.md` §8.

---

## T3. Pi under QNX (Phase B)

`QNX_DEPLOYMENT.md` §4, §5, §7 and §8: first boot, **UART check**,
`sg_tests` on the Pi, feature test with the simulated car.

* **Pass:** `sg_tests` ends `… test cases, 0 failed`; the feature test
  prints only PASS lines; the UART check shows no console process on
  `/dev/ser1`.
* **Record:** the saved transcripts in `benchmarks/results/`. This is the
  first **Pi** evidence for the judges.

---

## T4. UART link Pi ↔ car Pico (AC-1)

* **Components:** Pi (QNX), CAR Pico with lamps, sensors optional. **No
  motor cells.**
* **Wiring:** U1–U4 (`WIRING_GUIDE.md` §1) after the T3 UART check passed.
* **Commands:** start StormGuard with a recording (`QNX_DEPLOYMENT.md` §9),
  start the console (§10), and on the laptop:
  **[Windows PowerShell]**
  `python scripts\hw\telemetry_log.py qnxpi.local:7600 --seconds 600 --out runs\t4`
* **Expected on the Pi** (in `/tmp/stormguard.log`):
  ```
  sg-controld: /dev/ser1 @115200, control fifo/40 every 20 ms, rx fifo/42
  sg-controld: vehicle profile, RWU frames on tcp :7601
  ```
* **Physical:** the red lamp stops flashing; the lamps follow the mode
  (with no motor power the mode is E-STOP or SAFE STOP: red).
* **Console:** car link `alive`, frames counting up, **CRC errors 0**.
* **After 10 minutes:** collect (`QNX_DEPLOYMENT.md` §12) and
  **[Git Bash]** `python scripts/hw/sgframes.py summary benchmarks/results/pi-<…>/runs/<file>.sglog`
  should report `rate 50.0 frames/s`, `seq gaps 0`, `decode errors: none`.
* **Pass (AC-1):** 10 minutes, `link_crc_errors` stays 0 in
  `runs\t4\telemetry.csv`, `link_losses` 0, rate 49–51 frames/s.
* **Common causes of failure:** TX/RX not crossed (U1/U2), no common ground
  (U3), console still on `/dev/ser1` (T3), wrong device name, baud mismatch
  (both default to 115200: do not pass `-b`).

---

## T5. Line sensors and their calibration (AC-7 preparation)

* **Components:** T4 setup + 3 TCRT5000 boards (S1–S5), the track surface
  (poster board + 25 mm gaffer tape).
* **Physical set-up:** car **on the floor/track**, not on the stand (the
  sensors must be at their driving height, about 5 mm).
* **Step 1, height:** in the console's car panel the three bars must change
  clearly when tape passes under each sensor. If they barely move, lower
  the boards (fewer standoffs); if they saturate, raise them.
* **Step 2, record:** start StormGuard with `--record` (§9), then:
  1. 0–10 s: car still, all three sensors over **white**.
  2. 10–40 s: slide the car slowly sideways across the tape, back and
     forth, so each sensor passes over the tape several times.
  Stop StormGuard, collect, then **[Git Bash]**:
  ```sh
  python scripts/hw/sgframes.py summary <run>.sglog --window 0 9
  python scripts/hw/sgframes.py summary <run>.sglog --window 10 40
  ```
  From the first: each channel's **median = white**. From the second: for
  each channel take **p95 if tape reads higher than white, p05 if lower**
  = black.
* **Step 3, apply:** add to the start command (after `--vehicle`):
  `--line-white L,C,R --line-black L,C,R` with your numbers, e.g.
  `--line-white 410,395,430 --line-black 3150,3080,3200`. `sg-controld`
  prints the values it uses and refuses a channel where white and black
  are less than 200 counts apart.
* **Pass:** white and black differ by **> 1000 counts** on every channel
  (good margin; 200 is the hard minimum), and with the calibration applied
  the console shows "on line" with position ≈ 0 when the centre sensor is
  over the tape, ≈ −1 over the left, ≈ +1 over the right.
* **Failure causes:** boards on DO instead of AO; VCC on 5 V (readings
  pinned at 4095); too high above the floor; glossy tape (use matte gaffer).

---

## T6. Encoders: levels, counts per turn, direction

**T6a, levels (Phase A, laptop USB only):** rows E1–E6 wired, CAR Pico on
the laptop's USB, no cells. Turn a wheel **slowly** by hand while measuring
pin 14 (then 15, 16, 17) to GND.

| Reading when the signal is high | Meaning |
|---|---|
| **2.5–3.1 V** | ✅ pass |
| above 3.3 V | ❌ **unplug at once**: divider wrong (4.7 k and 3.3 k swapped) |
| 1.0–2.2 V | ❌ stop: the encoder output is probably open-collector with a weak pull-up; do not guess a fix, ask |
| never changes | encoder not powered (VBUS row), wrong wire on the pin, or the board's labels are wrong (`WIRING_GUIDE.md` §3.4) |

**T6b, counts and direction (Phase B, with QNX):** StormGuard running with
`--record`, no cells. Mark each tyre with tape. Turn the **left** wheel
**forward** (the way it turns when the car drives forward) exactly **10
turns** by hand, then the right one. Collect and run `sgframes.py summary`.

* `encoder left: … change N`: N / 10 ≈ **3840** (`SG_COUNTS_PER_REV`).
  If ≈ 7680 per turn, rebuild the firmware with `-DSG_COUNTS_PER_REV=7680`
  (`FIRMWARE.md` §7). Anything else: ask.
* The change must be **positive** for forward rotation on both sides. If a
  side is negative, flip that side's entry in `kEncFlip` in `car.cpp`,
  rebuild, reflash, repeat.
* **Pass:** both sides 3840 ± 2 % per turn and positive.

**Measure for the config:** wheel diameter (calliper or ruler across the
tyre, mm) and track (tyre centre to centre, mm). Add `--wheel-mm D
--track-mm W` to the start command.

---

## T7. ToF range sensor (AC-8 preparation)

* **Components:** T4 setup + VL53L1X (T1–T4 rows), tape measure.
* **Do:** car on the floor, nothing in front for 2 m. Then hold a matte
  card (A4 or larger) square in front of the sensor at 0.20, 0.50, 1.00
  and 1.50 m (measured from the sensor face).
* **Read:** console "Range ahead", or record and run `sgframes.py summary`
  with a `--window` for each distance (`tof_mm`).
* **Pass:** each distance within ±5 cm (estimate of what the demo needs; the
  obstacle margin is 12 cm), and with nothing ahead the console reads
  "beyond 4 m" or the distance to the far wall.
* **🔍 Floor check (important):** the VL53L1X sees a 27° cone. Mounted
  about 10 cm above the floor, the lower edge of that cone reaches the floor
  about 40 cm ahead (geometry estimate). If, with nothing ahead, the range
  reads a steady value below 1.5 m, the sensor is seeing the floor: tilt it
  up 5–10° with a folded-card wedge and retest, and use an obstacle box at
  least 20 cm tall.
* **Failure causes:** protective film still on the sensor window (🔍 if
  there is one, peel it), SDA/SCL swapped (range always invalid), sensor
  pointed at the deck edge.

---

## T8. E-stop sense (no motors)

* **Components:** T4 setup + power path (W1–Gb, K1–K5), **L298N motor
  outputs disconnected** (motor cables out of OUT1–OUT4), cells in.
* **Do and measure:**

  | E-stop | VBAT_SW | GP20 (pin 26) | Console |
  |---|---|---|---|
  | pressed | 0 V | ≈ 3.3 V (HIGH) | E-STOP, reason estop |
  | released | 7–8.5 V | < 0.4 V (LOW) | E-STOP clears after the 2 s hold |
* **Timing:** run `telemetry_log.py` and record (`--record`) while you press
  and release 10 times. Then:
  `python scripts/hw/sgframes.py latency <run>.sglog runs\t8\events.csv`
  prints, per press, the time from the first frame with `estop_sense=1` to
  the QNX E-STOP decision.
* **Pass (part of AC-2):** every row ≤ 100 ms (add up to 20 ms for the
  Pico's own frame period; the printed note says so).
* **Failure causes:** PC817 reversed (dot), 1N4148 band on the wrong pin,
  K2 to the logic ground instead of GND_M, fuse blown.

---

## T9. L298N enable pull-downs (Phase A, safety)

* **Components:** CAR Pico (laptop USB), M1–M6 + the two 10 kΩ, L298N
  logic only (**no cells**).
* **Do:** measure ENA (pin 19's row) and ENB (pin 22's row) to GND:
  1. Pico running (red flashing): **< 0.1 V** (failsafe holds EN low).
  2. Hold the Pico in reset: jumper **pin 30 (RUN)** to a GND pin with a
     short wire, measure again, remove the jumper.
  3. Unplug the Pico's USB, measure again.
* **Pass:** all three **< 0.8 V** (the L298 treats < 1.5 V as low; 0.8 V
  leaves margin for the RP2350-E9 leakage, `WIRING_GUIDE.md` §4.1). If
  step 2 reads higher, change that pull-down to 4.7 kΩ and repeat.

---

## T10. Motor power path (no Pico motion)

* **Components:** power path complete, L298N +12V/GND connected, **motor
  cables still out**, Pico running (failsafe), cells in.
* **Do:** E-stop pressed: VBAT_SW 0 V, L298N power LED off. Released:
  VBAT_SW = battery voltage, LED on, OUT1–OUT4 ≈ 0 V (EN low).
  Measure the L298N **5V** terminal (output of its regulator): ≥ 4.75 V.
* **Pass:** as stated; nothing warm after 2 minutes. Write down the battery
  voltage (fresh cells: 8.0–8.5 V).
* **Failure causes:** series join wrong (≈ 4 V), fuse holder open, E-stop
  wired across instead of in series (VBAT_SW live while pressed: **stop and
  rewire**).

---

## T10a. Early motor spin check, before the Picos (optional, stand only)

For the days before the PiShop box: proves the battery, fuse, E-stop,
L298N and both motors work, with no Pico, Pi or software. It does **not**
replace T10–T12 (they run again with the Pico), and it is not the E-stop
gate T12.

> ⚠️ Nothing limits the motors in this test: no software, no stall cut,
> no watchdog. The **E-stop is the only off switch**. Car on the stand
> (`BUILD_GUIDE.md` §8), wheels in the air, hand near the button, each
> run **≤ 10 s**, never hold a wheel.

* **Components:** power path complete with fuse, E-stop, C1, D1
  (`WIRING_GUIDE.md` §5), L298N +12V/GND connected (M7, M8), motor cables
  in OUT1/OUT2 (left) and OUT3/OUT4 (right), car on the stand, E-stop
  **pressed**. The header has nothing on it yet.
* **Temporary wiring (left motor):**
  1. Put the **ENA** jumper cap back on (it ties ENA to the L298N's own
     5 V: bridge A always enabled).
  2. One F-M jumper from **IN1** to a spare Wago 3-port, and one F-M
     jumper from the free **5 V header pin beside ENB** (the pin the ENB
     cap would connect to; 🔍 check the board's silkscreen says 5V there)
     into the same Wago: IN1 = high.
  3. One F-M jumper from **IN2** to a free port of **GND_M (b)**: IN2 =
     low.
* **Cells:** NiMH as usual. If they are not bought yet, six fresh
  **alkaline** AAs are acceptable for this test only: about 9–9.7 V,
  still below the P6KE12A's 10.2 V stand-off and the L298N's limit. After
  the L298N's ~2 V drop (estimate) the motor sees about 7–8 V, at or a
  little above its 7.5 V rating, so keep each run to ~5 s. Use NiMH for everything after
  T10a (`POWER_GUIDE.md` §7).
* **Do:** cells in. Measure W2 to GND_M: 7.0–8.5 V (NiMH) or 8.5–9.7 V
  (alkaline). Release the E-stop:
  the L298N power LED lights and the **left** wheel spins. Count to five,
  **press the E-stop**: the wheel stops at once. Swap the IN1/IN2
  jumpers: it spins the other way. Press the E-stop.
* **Right motor:** E-stop pressed. Move the cap from ENA to **ENB**, the
  5 V jumper to the free 5 V pin beside **ENA**, and the IN jumpers to
  IN3 (high) / IN4 (low). Same steps.
* **Afterwards:** E-stop pressed, one cell out, **remove all temporary
  jumpers and both jumper caps** (back in the bag; `WIRING_GUIDE.md`
  §4.1). Leave the 5 V regulator jumper on.
* **Pass:** each wheel spins both ways while released and stops every
  time the button is pressed; the L298N is no more than warm; the fuse is
  intact. Write down which way each wheel turned with IN1/IN3 high, but
  **do not swap motor wires** because of it: forward direction is set in
  software (`kMotorFlip`, T11).
* **Failure causes:** nothing spins: fuse, E-stop wired across instead of
  in series, holder polarity (≈ 4 V), cap not on EN. Spins with the
  E-stop pressed: **stop, take a cell out, rewire the E-stop in series**.
  One side only: that motor's cable or OUT terminals.

---

## T11. Motors, wheels in the air (AC-5)

* **Set-up:** car on the **test stand** (`BUILD_GUIDE.md` §8), wheels
  clear, motor cables in OUT1–OUT4, E-stop reachable.
* **Start:** `sh start_stormguard.sh --stand` (§9 of `QNX_DEPLOYMENT.md`).
  `--stand` takes the line as centred, so **Line following** drives both
  wheels straight on the stand without tape under the sensors. Every later
  stand test (T12–T14, T16) uses it too; never use it on the floor.
* **Do:** release E-stop, wait for the 2 s hold. In the console set the
  line-following speed to **20 rpm**, press **ARM**, then **Line
  following**. Then 40, then 80. The car starts STOPPED and disarmed, and
  any critical stop (E-stop, link loss) latches: press ARM and select the
  mode again after each one (`docs/OPERATING_MODES.md`).
* **Expected:** both wheels turn **forward** (top of the tyre moving toward
  the nose), at the same speed, measured speeds positive and following the
  setpoint. Car lamps green (or the mode's colour).
* **Pass (AC-5):** at 40 and 80 rpm each wheel holds the setpoint within
  ±5 rpm (console wheel-speed chart, or `left_rpm`/`right_rpm` in
  `telemetry.csv`) after 2 s.
* **If a wheel turns backwards:** flip that side's `kMotorFlip` in
  `car.cpp` (not the wires), rebuild, reflash. If it turns forward but shows
  negative speed: `kEncFlip` (T6b).
* **If a wheel does not move:** ENA/ENB jumper caps still on? EN and IN
  wires swapped? Stall cut (T15) after the wheel rubbed the stand?

---

## T12. Hardware E-stop under motion (AC-2) 🛑 gate

* **Set-up:** T11 (`--stand`, ARM, Line following), speed 80 rpm, both wheels turning. Phone filming the
  wheels and the console in slow motion.
* **Do:** press the E-stop. Release, wait, repeat **5 times**.
* **Expected:** wheels lose power at once (coast to a stop, no driven
  motion), console E-STOP within 100 ms (T8 method). After release + 2 s
  the car stays **STOPPED and disarmed** (latched, "E-stop -> stopped and
  disarmed"); ARM is refused while E-STOP holds. Only ARM + Line following
  turns the wheels again.
* **Pass:** 5 of 5: no driven wheel motion after the press, E-STOP shown,
  no wheel motion after the release until ARM and a mode are selected.

## T13. Command watchdog (AC-3) 🛑 gate

* **Set-up:** T11 (`--stand`, ARM, Line following), speed 60 rpm.
* **Do A (process killed):** **[Pi, root]** `slay -s KILL sg-controld`
  (under the supervisor it is restarted after 0.5 s; that is fine and part
  of the evidence).
* **Do B (process hung):** `slay -s STOP sg-controld`. The supervisor sees
  no heartbeat for 250 ms, kills it and restarts it.
* **Expected:** within **200 ms** of the last command the Pico ramps both
  wheels to 0 and the red lamp flashes; `cat /dev/stormguard/processes`
  shows `restarts` (A) or `hangs` (B) increased; after the restart the
  controller is **STOPPED and disarmed** (it never resumes by itself), and
  the wheels stay still until ARM + Line following.
* **Measure:** slow-motion video, count frames from the command (screen) to
  the wheels stopping. Or record and look at `cmd_age_us` and
  `pwm_applied` in the decoded CSV around the event.
* **Pass:** wheels stopped within 200 ms + the ramp (well under 0.5 s),
  5 of 5 trials each for A and B.

## T14. Hardware watchdog (AC-4) 🛑 gate

* **Set-up:** T11 (`--stand`, ARM, Line following) at 60 rpm, but the CAR Pico's **USB plugged into
  the laptop** (its UART still to the Pi).
* **Do:** **[Windows PowerShell]**
  `python -c "import serial; serial.Serial('COM7', 115200).write(b'H')"`
* **Expected:** the Pico freezes with its pins driven; the RP2350 watchdog
  resets it after 250 ms; ENA/ENB fall through the pull-downs; wheels stop
  driving; the Pico restarts with the motors off (red flashing) and the
  link comes back.
* **Pass:** wheels stop driving within about 250 ms (slow-motion video),
  5 of 5.

**Only after T12, T13 and T14 have all passed may the car run on the
floor.**

## T15. Stall cut

* **Set-up:** T11 (`--stand`, ARM, Line following), speed 60 rpm.
* **Do:** gently stop the **left** tyre with a cloth-covered hand (the
  FIT0450 stall torque is small, 0.8 kgf·cm). Hold for 2 s. Release.
  Repeat on the right.
* **Expected:** the controller raises the PWM; above 65 % with no rotation
  for **0.5 s**, the firmware cuts that wheel; the console shows the stall
  / driver reason and QNX goes to a safe mode.
* **Pass:** drive cut within ~0.5–0.7 s of the wheel stopping; nothing hot;
  fuse intact.

## T16. Link loss

* **Set-up:** T11 (`--stand`, ARM, Line following), speed 60 rpm.
* **Do A:** console Diagnostics → "Drop link for 2 s" (`inject_link_drop`).
* **Do B:** pull the U2 jumper (Pi TX → Pico RX) for 2 s, then put it back.
* **Expected:** A: QNX detects the loss within 150 ms → SAFE STOP, logged as
  injected. B: the Pico's 200 ms watchdog stops the wheels; QNX sees its
  commands unanswered. In both the stop latches: when the link returns the
  car stays STOPPED and disarmed until ARM + Line following.
* **Pass:** wheels stop in both and stay stopped after the link returns;
  `link_losses` increments; `link_last_loss_detect_ms` ≤ 150 for A.

## T17. Roadside unit → car over the network (AC-10)

* **Set-up:** car on the stand running StormGuard; RWU on the laptop;
  `rwu_forward.py COMx qnxpi.local:7601` running (Windows) or the bridge with
  `--rwu` (Linux/macOS).
* **Expected:** console car panel shows the roadside unit `alive`, the
  surface temperature and wetness channels `ok`, hazard *Clear* at room
  temperature.
* **Do:** unplug the RWU's USB for 15 s, then plug it back and restart the
  forwarder.
* **Expected:** wetness stale after 2 s, the other weather channels after
  3 s (`config.hpp`); mode drops to DEGRADED with the reason; envelope
  assumed μ falls to its conservative value; recovers after the RWU
  returns.
* **Pass (AC-10):** stale and DEGRADED within 5 s; μ ≤ 0.5; recovery
  without restarting anything on the car.

### Film-probe calibration (R3)

With the RWU on the laptop, read `wet_raw` (T1 command) **dry**, and with
a **continuous water film** across the fork tines. Pass both to the car:
`--wet-raw DRY,FILM` (e.g. `--wet-raw 120,2300`).

---

## Gate before mobile testing

All of: T0–T17 passed and logged, E-stop reachable while the car moves,
someone (you) standing by the E-stop, track clear, demand starting at
20 rpm. Then continue with [`INTEGRATION_GUIDE.md`](INTEGRATION_GUIDE.md).
