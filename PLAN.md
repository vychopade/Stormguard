# StormGuard plan and status

The one place for what is done, what is left and when. It replaces
`PROJECT_PLAN.md`, `PROGRESS.md`, `docs/HARDENING.md` and `docs/JUDGING.md`
(merged 2026-12-05). Last updated 2026-12-05 (schedule follows the delivery order).

**Deadline:** Tuesday 2026-12-15, 2:00 PM ET (12:00 noon in Edmonton).
**Target:** submit on Sunday **2026-12-13**, keeping Dec 14 and the morning
of Dec 15 as slack.

**Priority order (owner):** a working QNX-powered car first, then weather
adaptation on it, then autonomy refinements. No SLAM, LiDAR, cameras or
ROS 2 (`docs/DECISIONS.md` D19).

**Rule for this file:** a line says "done" only when the check it names has
actually run. Every number carries a label from
`docs/hardware/BENCHMARKING.md` §1: **HOST** (host unit tests), **SIM**
(host simulator), **VM** (QNX 8.0 x86_64 VM), **PI-SIMCAR**, **BENCH**,
**TRACK**. VM timing is never quoted as Pi timing.

## 1. At a glance

| Area | Done | Left | Needs hardware |
|---|---|---|---|
| Safety core and simulation | Estimator, hazard engine, envelope, supervisor, guidance, operating modes, controllers, MCU safety, protocol v3; 106 unit test cases, 12 scenarios, exact replay, fuzzing; clean under gcc, clang, ASan/UBSan | — | Lateral limit and DS18B20 lag are estimates until measured |
| Predictive vs reactive | A/B harness on ground truth; car in freezing drizzle, roadside unit as built (no IR): overspeed 4850.9 → 1.5 rpm·s at 81 % of reactive safe mobility (SIM) | — | One run on the chilled tile (AC-13) |
| QNX | Builds with SDP 8.0 (aarch64le, x86_64, `-Werror`); **on the car's 4 GB Pi 5 (2026-12-06)**: `sg_tests` 104/104, feature test 17/17, UART0 on pins 8/10, `--sim` with the console's process panel over Wi-Fi, AC-12 PI-SIMCAR three times with 0 misses (run 3: 20 min per configuration, 420 000 cycles), fault suite; main 1fe93ba `sg_tests` 106/106 and `--sim` labelled QNX · SIMULATED CAR on the Pi (2026-12-07); VM runs 2026-12-04/05/06 (2026-12-06 on main 509f8fc: 104/104, 17/17, launcher and process panel; timer re-arm seen working) | — | BENCH timing with the real Pico on the UART |
| Console and bridge | Live, diagnostics, events, benchmarks; driving strip; QNX process table; one-command demo `scripts/demo.sh` | Refresh `docs/img/` with the driving strip | Bridge with a real RWU over USB |
| Firmware | `car` (L298N) and `rwu` build | — | Never flashed; every pin, polarity and watchdog |
| Hardware | All parts ordered 2026-12-04; step-by-step guides in `docs/hardware/` | — | Build, wire, test T0–T17, AC-1 … AC-11 |
| Submission | Public repo (Apache-2.0), CI green, Devpost draft (`docs/DEVPOST.md`), storyboard and script (`demo/`) | Fill the PENDING numbers, record the video, submit | Video needs the car |

## 2. What wins, ranked

Judges watch the video first, then read the write-up, then look at the
repository (possibly with AI help). The work left is ranked by how much it
moves the score, not by how interesting it is.

| Rank | Work | Criteria it moves | Why it matters | Done when |
|---|---|---|---|---|
| 1 | **QNX on the Pi driving the real car** | Tech, QNX bonus, the "runs on the device" rule | Without it the entry is a simulation with a VM. Everything else builds on it | `sg_tests` on the Pi; car follows the line under `start_stormguard.sh` (AC-1, AC-7) |
| 2 | **Safety before motion on hardware** (E-stop, watchdogs, latch) | Tech, Design | The fault beats are the most convincing footage, and they are the gate for any motion | T12–T14 logged; AC-2 … AC-4 |
| 3 | **The video** | All four | Most judges decide here. One story: the car slows *before* the tile freezes, then survives faults | Under 3:00, every segment's AC passed on hardware or labelled SIMULATION |
| 4 | **Timing on the Pi** (AC-12) | Tech, QNX bonus | "Measured, not asserted" is the strongest technical claim; today it rests on a VM | Idle and under CPU stress, twice, in `docs/BENCHMARKS.md` |
| 5 | **Predictive vs reactive on the chilled tile** (AC-13) | Innovation, Impact | Turns the core idea from a simulation result into a hardware result | One recorded run, scored |
| 6 | **Devpost write-up with real numbers** | All four | Every PENDING in `docs/DEVPOST.md` filled or cut | Submitted text matches the repo |
| 7 | **Pre-submit repository pass** | Design, Tech | Judges and AI reviewers read the repo cold | §9 checklist done |
| 8 | Software polish (§6.1 P1) | Design | Small, visible, low risk | Before code freeze |

Below the line (only if everything above is done): §6.1 P2/P3 and the
backlog.

### Do not add

These would cost days and add risk without raising the score:

* New sensors (IR thermometer, cameras, LiDAR) or a hardware redesign.
* SLAM, ROS 2, ML risk models, more weather providers, a cloud backend or
  phone app.
* A new protocol version, new operating modes or new console views after
  Dec 10.
* Any change to `core/` after code freeze (Dec 12, 6 PM) other than a
  fix for a bug seen on the car, with a test.
* Claims the repository cannot back: friction measurement, black-ice
  detection, Pi timing from the VM, hardware results from simulation.

## 3. Day by day (rescheduled 2026-12-05 for the delivery order)

Parts arrive in three waves (owner, 2026-12-05): **PiShop first** (Pi 5
kit, both Picos, BME280, DS18B20, YL-69, Active Cooler), **Amazon.ca on
Mon Dec 7** (L298N + TT set with the wheels, TCRT5000s, AA holders, ELEGOO
kit, fuses, standoffs), **Digi-Key later, date unknown** (FIT0450 motors and
encoders, VL53L1X, E-stop and box, fuse holder, PC817, TVS diodes,
capacitors, resistor kit). Pi and QNX work moves to the front; everything
that makes the car move waits for Digi-Key. "D" below is the day the
Digi-Key box arrives.

**Update 2026-12-07:** Amazon.ca and Digi-Key both arrived on Dec 7
(D = Dec 7) and the local chassis parts were bought; the **PiShop box
(both Picos, BME280, DS18B20, YL-69) now arrives Wed Dec 9**. So: **Tue
Dec 8** chassis, motor power path and the T10a motor spin check with no
Pico (`docs/hardware/BUILD_CHECKLIST.md` stage 2); **Wed Dec 9** flash
both Picos, T2, T4, T9, T10 and the rest of the D row. Rows below that
need a Pico move to Dec 9 or later.

| Day | Hardware (owner) | Software | Exit |
|---|---|---|---|
| **Sat Dec 5** | Buy the local list; cut and drill the plates; stand blocks; tape the track on poster board (`BUILD_CHECKLIST.md` Stage 2). If the Pi kit comes today, start the Pi row now | Long idle VM run to confirm the timer re-arm fix (§6.1) | Plates, stand and track ready |
| **Pi day** (Dec 5 or 6) | Write the QNX image; first boot with the Active Cooler; QNX serial console on pins 8/10 (T3, `QNX_DEPLOYMENT.md` §5); network to the PC; flash both Picos from the PC | Deploy; `sg_tests`, `qnx_features_test.sh 1000:1000`, `start_stormguard.sh --sim` and the console's process panel on the Pi (PI-SIMCAR); **AC-12 PI-SIMCAR run 1**, idle and under CPU stress | **M3** QNX on the Pi |
| **Sun Dec 6** | Car Pico rails and lamps by USB (T2); UART link Pi ↔ car Pico on jumpers, 10 min with 0 CRC errors (T4, AC-1) | AC-12 PI-SIMCAR run 2; first **BENCH** timing with the real Pico on the UART | AC-1; Pi timing in `docs/BENCHMARKS.md` |
| **Mon Dec 7** (Amazon) | T0 inspection; roadside unit on the breadboard (T1); T9 L298N enable pull-downs with the Pico in reset; TCRT5000 bar on the chassis, calibrated on the poster track by hand (T5); start the DS18B20 freezer lag test | Fill `car.args` with line calibration; RWU → bridge → car over the network (T17, AC-10) | RWU live; line sensors calibrated |
| **Tue Dec 8** | Power path with fuses, AA packs and Wago blocks, no motors (T10 as far as possible); finish the DS18B20 lag test; chill the tile and characterise film-freeze on the RWU (`CALIBRATION.md` §5) | Set `contact_lag_tau_s` from the measurement and re-run the A/B; screenshots from the real Pi | **Fallback check at end of day** (§10): QNX on the Pi, almost certain met by now |
| **D** (Digi-Key, hoped Dec 8–9) | Check the FIT0450 pinout and wheel fit on the D shaft; encoders (T6), ToF (T7), E-stop sense (T8); motors with wheels in the air (T11, AC-5); then **T12 E-stop, T13 command watchdog, T14 hardware watchdog before any motion** | AC-12 BENCH run 2 with motors running | T12–T14 logged; **M4** on the stand (AC-1 … AC-6) |
| **D+1** | Track: AC-7 laps, AC-8 obstacle stops dry/wet/ice, AC-9 line lost; manual driving; T15, T16 | Fix only what the car shows, with tests | **M5** |
| **D+2** | Chilled tile: AC-10, AC-11, AC-13; film each segment as it passes | Score the hardware A/B; fill `docs/BENCHMARKS.md` | **M6, M7** |
| **Sat Dec 12** | Rehearse the video end to end (or catch up D+2 if Digi-Key came Dec 10) | Fill every PENDING in `docs/DEVPOST.md`; §9 repository pass; **code freeze 6 PM** | **M8** |
| **Sun Dec 13** | Record final takes; edit under 3:00; upload to YouTube | Submit on Devpost; check every link from a phone | **M9, M10 submitted** |
| Mon Dec 14 – Tue Dec 15 noon | Slack only | Fixes to the submission text only | Deadline 12:00 Edmonton |

**Digi-Key decision point.** D must be **Dec 10 at the latest** for the
stand, track and tile days to fit before the Dec 12 freeze. If the
tracking shows a later date, decide on Dec 9 with the owner what the video
shows; until then nothing is redesigned. Everything before D (Pi timing,
UART link, RWU, line calibration, DS18B20 lag, film-freeze signature) is
footage and evidence on its own.

## 4. Milestones

| # | Milestone | Date | Exit criterion | State |
|---|---|---|---|---|
| M0 | Software complete in simulation | 12-03 | Tests, scenarios, replay, console | ✓ |
| M0b | Envelope + reactive baseline A/B | 12-03 | `benchmarks/policy_comparison.md` from `scripts/eval_policies.py` | ✓ |
| M1 | Parts ordered | 12-04 | Digi-Key, PiShop, Amazon.ca orders | ✓ |
| M2 | Vehicle software in simulation | 12-04 | Protocol v3, line follower, obstacle governor, RWU path, vehicle scenarios | ✓ |
| M2b | QNX features and hardening in the VM | 12-04 | Feature test 12/12, `sg_tests` 101/101 (VM) | ✓ |
| M3 | QNX on the Pi | **Pi day (12-05/06), by 12-08** | `sg_tests` passes on the Pi; `start_stormguard.sh --sim` runs (PI-SIMCAR) | ✓ 2026-12-06 on the car's Pi 5 (**4 GB**, QSTI 20260902): `sg_tests` 104/104, feature test 17/17, `--sim` with the console's process panel over Wi-Fi (`benchmarks/results/*pi*20261206*`). The car uses this 4 GB Pi (owner, 2026-12-06); the 1 GB kit Pi is a spare, not booted |
| M4 | Car on the test stand | D (Digi-Key day, ≤ 12-10) | AC-1 … AC-6; T12–T14 logged | open |
| M5 | Car on the track | D+1 | AC-7 … AC-9 | open |
| M6 | Roadside unit and weather adaptation live | 12-07 (RWU), D+2 (on the car) | AC-10, AC-11; DS18B20 lag measured | open |
| M7 | Timing on the Pi | 12-06 (PI-SIMCAR, BENCH 1), D (BENCH 2) | AC-12 (PI-SIMCAR, then BENCH, twice) | PI-SIMCAR ✓ three runs 2026-12-06 (0 misses; 2 min × 5, 2 min × 7, 20 min × 7 configurations, 4 GB Pi); no-pause stress run not completed (Pi stopped answering); BENCH open |
| M8 | Code freeze; docs final | 12-12 | All PENDING numbers filled or cut; `CLAUDE.md` removed | open |
| M9 | Video recorded and edited | 12-12 → 12-13 | Under 3:00 (`demo/storyboard.md`) | open |
| M10 | Devpost submitted | **12-13** | Form complete; Dec 14–15 slack | open |

**Fallback (§10):** if QNX is not running on the Pi by the end of Dec 8, the QNX
evidence comes from the VM (already in hand) and the car is driven from
QNX in the VM over the bridge only if it can be done honestly; otherwise
the video shows the car's MCU safety layers, the simulation and the VM
runs, each labelled.


## 5. Verified (actually executed)

| What | Check | Result | Label |
|---|---|---|---|
| Unit tests | `sg_tests`, gcc Release, 2026-12-05 | 106 unit test cases pass | HOST |
| All host checks | `scripts/validate_all.sh --tidy`, 2026-12-04 | Release, ASan + UBSan and clang: 28 / 28 ctest entries each; QNX stub type-check; dashboard tests and build; clang-tidy clean on `core/` | HOST |
| Scenarios | 12 scenarios (6 bench, 6 vehicle: track, obstacle, faults, freeze, manual, link faults), every `expect` line | pass | SIM |
| Exact replay | `replay_*` ctest entries via `scripts/compare_runs.py`, including recorded RWU frames and operator commands | identical | SIM |
| Predictive vs reactive | `policy_ab` ctest (`scripts/eval_policies.py --check`, ≥ 75 % of reactive safe mobility), with IR and with every scenario forced to no IR | pass; car in freezing drizzle, no IR: overspeed 4850.9 → 1.5 rpm·s at 81 % safe mobility | SIM |
| Fuzzing | `tests/test_fuzz.cpp` (seeded, every build) and `scripts/fuzz.sh` (libFuzzer + ASan/UBSan, 4 targets, 30 s each, 2026-12-05) | pass, no crash or broken invariant | HOST |
| QNX build | SDP 8.0 on the owner's Windows PC, CMake and `build_direct.sh`, aarch64le and x86_64, `-Werror`, 2026-12-04 | 0 warnings, all targets | — |
| QNX unit tests | `sg_tests` in an x86_64 QNX 8.0 VM (VirtualBox, `mkqnximage`) | 101 test cases, 0 failed (`benchmarks/results/qnx-vm-hardening-2026-12-04.txt`) | VM |
| QNX features | `scripts/qnx/qnx_features_test.sh 1000:1000` in the VM | 12 PASS / 0 FAIL: `/dev/stormguard` files, bad writes rejected, blocking event stream, all daemons at uid 1000 with abilities locked, `kill -9` restarts, a `SIGSTOP`ped controller detected as hung (294 ms) and restarted. The first run found 3 bugs, all fixed (`benchmarks/results/qnx-vm-features-2026-12-04.txt`). 2026-12-05 on main 58a9df0: 13 PASS / 0 FAIL, including the safe start (`qnx-vm-features-2026-12-05.txt`) | VM |
| Safe start on QNX | VM: started with `--demand 80` and 80 written to `/dev/stormguard/demand_rpm` | Stayed STOPPED and disarmed at 0 rpm for 19 s | VM |
| QNX timing | `scripts/qnx/vm_bench.sh 2`, `sg-ipcbench`, control-thread CPU | FIFO 40 under 4 × FIFO 30 load: p99 wake 285 µs, 0 misses in 5,999 cycles; idle VM runs and deadline-miss counts unreliable (`docs/BENCHMARKS.md`) | VM |
| Firmware | `pio run -e car_vendored -e car_motoron_vendored -e rwu_vendored -e pico2_vendored` | All build; car (L298N) RAM 2.0 %, flash 1.2 % | — |
| Console | `npm test` (8 tests), `npm run build`; sim → bridge → browser in both themes and at phone width | pass; screenshots in `docs/img/` | SIM |
| Hardware tools | `hw_tools` ctest: `sgframes.py` on a sim `.sglog` (E-stop latency, CRC error counted), `rwu_forward.py` against a pty (20/20 frames) | pass, sim data and a pty, not a real Pico | SIM |
| Calibration options | `sg-controld --line-white/--line-black/--wheel-mm/--track-mm/--wet-raw/--envelope`, unit test; present in each QNX build | pass; not run on a target | HOST |
| CI | GitHub Actions on every push to main | green | — |

What the hardening pass changed (2026-12-04), with its tests:

| Area | Change | Evidence |
|---|---|---|
| Operating modes | STOPPED / MANUAL / AUTO with ARM; starts STOPPED and disarmed, also after a controller restart; `--demand` alone never moves it | `tests/test_operator.cpp`, `docs/OPERATING_MODES.md` |
| Fault latch | E-stop, link loss or MCU failsafe, driver fault, line lost in AUTO, operator lost in MANUAL latch to STOPPED; only ARM + a mode select drives again | `vehicle_faults`, `vehicle_link_faults`, `vehicle_manual` scenarios |
| Manual driving | Throttle, turn, speed limit, reverse capped at 30 rpm, 300 ms dead-man, OPERATOR LOST after 1.5 s; same envelope, obstacle governor, lateral limit and MCU limits as AUTO | `vehicle_manual` |
| Line search | Coast 150 ms, bounded arc toward the last side seen, LINE LOST at 900 ms | `test_vehicle.cpp`, `vehicle_track` |
| Lateral limit | 0.8 m/s² dry (estimate), scaled by the assumed μ | `test_operator.cpp` |
| MCU sequence window | Only sequence numbers 1–16 ahead accepted; leaves failsafe only on in-order frames with `motor_enable` clear | `test_control.cpp` |
| Restriction text | "Requested X %. Permitted Y %. Restriction: …" in telemetry, console and `.sglog` | `test_operator.cpp` |
| Timing instrumentation | Control-thread CPU per cycle, process CPU %, skipped release slots counted as misses; `sg-ipcbench` | `test_system.cpp`; VM |
| Stand mode | `--stand`: line taken as centred for stand tests; ARM still required | `test_vehicle.cpp` |

## 6. Left to do

### 6.1 Software (no hardware needed)

| Priority | Item | State |
|---|---|---|
| ✓ | `/dev/stormguard/state` shows drive mode, ARM, latch, requested/permitted and the binding limit; `timing` shows CPU per cycle, skipped slots, process CPU | Done 2026-12-05 (HOST test; the feature test now checks the safe start). Needs a QNX build |
| ✓ | Coverage-guided fuzzing: libFuzzer + ASan/UBSan on the frame decoder, operator commands (never arms without `arm`), scenario parser and demand writes | Done 2026-12-05: `scripts/fuzz.sh`, 30 s per target clean here, CI job 60 s each |
| ✓ | Devpost draft, storyboard, script and checklist follow latched stops and re-arming | Done 2026-12-05 |
| ✓ | `scripts/screenshots.cjs` captures every console image from any running console | Done 2026-12-05; diagnostics image refreshed (SIM) |
| ✓ | Rebuild with SDP 8.0 and run in the VM: `qnx_features_test.sh` (13 checks), `start_stormguard.sh --sim`, the console's QNX process panel | Done 2026-12-05 (VM): 13/13, launcher up, panel shows the live process table and a `kill -9` restart (`benchmarks/results/qnx-vm-start-sim-2026-12-05.txt`). No QNX screenshot yet: Playwright is not installed on the PC |
| ✓ | sg-controld wake latency after a VM stall: in one idle VM run, cycles kept a 20 ms period but sat 5.7 ms (then 15.7 ms) off the assumed release grid, so 1941 of 2200 cycles counted as misses; a restart cleared it | Code done 2026-12-05: `TimerPhaseGuard` re-arms the timer onto a fresh absolute grid after 25 consecutive cycles late by more than the deadline but less than a period, and counts it as `timer_rephases` (`/dev/stormguard/timing`, console). HOST unit tests pass. VM 2026-12-06 (main 509f8fc): during a burst of host load the guard re-armed twice and then 33 misses in about 51,000 cycles (0.06%), where before every later cycle was late; an earlier instance had 26 re-arms and 0.97% misses over 1.32 M cycles across host sleeps (`benchmarks/results/qnx-vm-timer-rephase-2026-12-06.txt`). This shows recovery; the cause is still not proven |
| P2 | Gamepad mapping on more controllers | Standard Gamepad API layout only; needs controllers |
| Backlog | Control-tick times in `.sglog` for exact hardware replays; ECCC alerts once their schema is verified; runtime config file | Not planned before submission |

### 6.2 Needs the hardware (nothing below has run)

| Test | What it proves | Guide |
|---|---|---|
| ✓ 2026-12-06: QNX serial console on Pi pins 8/10 | Free: the QSTI console is on the debug connector (`/dev/ser10`); `start_uart_rpi5.sh` brings up `/dev/ser1` | `docs/hardware/QNX_DEPLOYMENT.md` §5 |
| `sg_tests` and `qnx_features_test.sh` on the Pi | ✓ on the car's 4 GB Pi 5 (2026-12-06) | `QNX_DEPLOYMENT.md` |
| T6a/T6b FIT0450 pinout, encoder level, counts per turn | Speed feedback (3840 counts per turn expected) | `docs/hardware/COMPONENT_TESTING.md` |
| T7 ToF floor return at ride height | The obstacle governor does not see the floor | T7 |
| T9 L298N enable pull-downs with the Pico in reset | Wheels stay still during reset (RP2350-E9) | T9 |
| T12 E-stop, T13 command watchdog, T14 hardware watchdog | Required before any motion off the stand | T12–T14 |
| ARM and latch on the car | E-stop, UART unplug and lifting the car each latch | `docs/OPERATING_MODES.md` |
| MANUAL on the stand, then the floor | Dead-man and operator-lost over real Wi-Fi | |
| Lateral limit 0.8 m/s² | Checked against slip on the tape track | `docs/CALIBRATION.md` |
| AC-12 timing on the Pi | Wake latency, jitter, misses, CPU, IPC round trip (PI-SIMCAR, then BENCH, twice) | `docs/BENCHMARKS.md` |
| DS18B20 offset and lag (freezer test) | The 12 s lag constant (estimate) | `docs/CALIBRATION.md` §1, §1b |
| AC-13 on the chilled tile | Predictive beats reactive on hardware, once | §7 |
| On arrival | Wheel fit on the FIT0450 D shaft, FIT0450 cable ends, TCRT5000 pin order, caster and ride height, microSD in the Pi kit, the Active Cooler under QNX | `docs/hardware/BUILD_CHECKLIST.md` |
| Also unverified | 230400/460800 baud on the Pi 5 UART (default 115200); the bridge reading a real RWU over USB; the Open-Meteo fetch (unreachable from the development container, tested on a fixture) | |

## 7. Acceptance criteria

Hardware criteria are checked on the day and recorded (`.sglog` plus a line
in §5). Nothing counts until it has run.

| ID | Criterion | Evidence | State |
|---|---|---|---|
| AC-1 | `sg-controld` runs at 50 Hz on the Pi and talks to the car Pico with 0 CRC errors over 10 min | Link stats in the console | open |
| AC-2 | E-stop: motors unpowered at once; QNX shows E-STOP within 100 ms; latched until released and re-armed | Event log, video | open |
| AC-3 | Kill `sg-controld`: Pico failsafe ramps the wheels to 0 within 200 ms + ramp time | Recorded run | open |
| AC-4 | Hang the Pico (`H` on its USB console): hardware watchdog reset and enable pull-downs stop the wheels within 250 ms | Recorded run | open |
| AC-5 | Both wheels hold a speed setpoint within ±5 rpm on the stand | Console chart | open |
| AC-6 | The envelope visibly changes the wheel caps on the stand when RWU data changes | Console | SIM ✓, hw open |
| AC-7 | 5 laps of the taped oval without leaving the line | Video | SIM ✓ (`vehicle_track`, max lateral ≤ 3 cm), hw open |
| AC-8 | Stops before a box on the straight at every envelope setting (dry, wet, ice) with distance ≥ margin | ToF log | SIM ✓ (`vehicle_obstacle`: gaps 10–11 cm, never below 6 cm), hw open |
| AC-9 | Line lost (lift the car) → stop and latch within the line-search window | Event log | SIM ✓ (`vehicle_faults`), hw open |
| AC-10 | RWU stale > 5 s → envelope falls to its conservative value, with the reason | Console | SIM ✓ (`vehicle_faults`: degraded, μ ≤ 0.5 within 4 s), hw open |
| AC-11 | Film-freeze on the chilled tile is detected and the car slows before the reactive baseline would | Recorded run | SIM ✓, hw open |
| AC-12 | Loop period median / p95 / p99 / max idle and under CPU stress on QNX; no deadline miss at 50 Hz | `docs/BENCHMARKS.md` | PI-SIMCAR ✓ three runs (2026-12-06, 0 misses; 20-minute run: FIFO 40 wake p99 12.1 µs idle, 12.8 µs loaded, 60 000 cycles each); BENCH open |
| AC-13 | Predictive vs reactive: lower overspeed exposure at ≥ 75 % of reactive safe mobility, in sim and in one hardware run | `benchmarks/policy_comparison.md`, `policy_ab` ctest | SIM ✓ (car in freezing drizzle, no IR: 4850.9 → 1.5 rpm·s at 81 %), hw open |
| AC-14 | All unit, scenario and replay tests pass under gcc, clang and ASan/UBSan | `ctest` | ✓ (2026-12-04) |

## 8. Judging criteria and how each is met

Four equally weighted criteria plus a bonus for the best use of QNX. Rule:
demonstrated engineering quality over feature count; every claim shown
running, with a number.

| Criterion | StormGuard's answer | Evidence | State |
|---|---|---|---|
| Technological implementation | Car driven by `sg-controld` on QNX: 50 Hz timer-pulse loop at SCHED_FIFO 40, PI mutexes, message passing, supervisor restarts of crashed or hung processes, `/dev/stormguard`, least privilege; layered safety (six layers work without QNX); exact replay; 106 unit test cases + 12 scenarios + A/B | Timing (AC-12), fault clips (AC-2 … AC-4, AC-9), `ctest` | VM ✓; car and Pi timing open |
| Design | Console: one clear answer up top, evidence below; envelope μ, caps and the binding restriction; honest stale/disconnected states; lamps on the car | `docs/img/`, the video | Done in SIM |
| Potential impact | Winter icing; slowing before the road freezes; V2I road-weather data treated as fallible; cheap sensors; no friction claims | `docs/HAZARD_MODEL.md`, `docs/VEHICLE.md` | Written |
| Innovation | Predictive envelope (icing prediction, film-freeze detection, uncertainty-weighted μ) against a reactive baseline on ground truth | `benchmarks/policy_comparison.md` (SIM); AC-13 on hardware | SIM ✓ |
| Bonus: best use of QNX | Pulses on an absolute timer grid, FIFO priorities, priority inheritance, client-priority message passing, a resource manager with a blocking event stream, a heartbeat supervisor, `procmgr_ability`, `TraceEvent`, a scheduling benchmark | `docs/QNX.md`, `scripts/qnx/qnx_features_test.sh` | VM ✓; Pi open |

QNX technology inventory:

| Technology | Where | Status |
|---|---|---|
| `timer_create` + `SIGEV_PULSE`, absolute 20 ms grid | `qnx/controld` | VM |
| `SCHED_FIFO` (rx 42 > control 40 > load 30) | `qnx/controld`, `qnx/loadgen` | VM |
| `PTHREAD_PRIO_INHERIT` mutex | `qnx/controld` | VM |
| `name_attach` / `MsgSend` / `MsgReceive` / `MsgReply` | `controld` ↔ `telemetryd`, `sg-ipcbench` | VM (round trip measured) |
| Resource manager `/dev/stormguard` | `qnx/devd` | VM |
| Heartbeat supervisor (`posix_spawn`, `waitpid`, pulses, back-off) | `qnx/supervisor` | VM |
| Least privilege (`procmgr_ability`, uid 1000) | `qnx/common/privilege.hpp` | VM |
| `TraceEvent` user events | `controld --trace` | Built, not captured |
| `CLOCK_THREAD_CPUTIME_ID` / `CLOCK_PROCESS_CPUTIME_ID` | `controld` | VM |
| `devc-serpl011-rpi5` UART | Pi | Driver up as `/dev/ser1` on pins 8/10 (2026-12-06); no Pico on the wires yet |

Submission requirements:

| Requirement | Where | State |
|---|---|---|
| Video under 3 min, on the device | `demo/storyboard.md`, `demo/script.md`, `docs/hardware/DEMO_GUIDE.md` | Needs the car |
| Public repo with a licence GitHub detects | Apache-2.0 | ✓ since 2026-12-04 |
| Build instructions: QNX version, target, toolchain | `README.md`, `docs/QNX.md` | ✓ |
| New work in the submission period | All commits from 2026-12-03 | ✓ |
| Write-up | `docs/DEVPOST.md` (PENDING numbers to fill) | Draft |

## 9. Pre-submit repository pass (Dec 12)

- [ ] Fresh clone on a clean machine: the README commands and
      `scripts/demo.sh` work as written.
- [ ] `scripts/validate_all.sh` passes; CI green on the final commit.
- [ ] Every number in `README.md`, `docs/DEVPOST.md`, `docs/QNX.md` and
      this file carries its label and matches its source
      (`docs_consistency` ctest).
- [ ] `docs/img/` screenshots come from the real car where possible.
- [ ] Remove `CLAUDE.md`; no leftover TODOs, stale status lines or
      references to deleted files.
- [ ] Licence detected by GitHub; repository description and topics set.
- [ ] Video link and Devpost link in the README only if the owner wants
      them there.

## 10. Risks, limits and decisions

| Risk | Likelihood | Mitigation |
|---|---|---|
| QNX bring-up on the Pi 5 (UART, Wi-Fi) differs from the notes | Closed 2026-12-06: QNX, `/dev/ser1`, Wi-Fi and NTP work on the car's 4 GB Pi | Fallback above; USB CDC for the Pico; Ethernet tether |
| Digi-Key box late (motors, E-stop, ToF) | Medium | Pi, UART, RWU, line and DS18B20 work all run before it (§3); decision point Dec 9 if D would be after Dec 10 |
| Line sensors weak on the floor | Medium | Poster-board track; per-channel calibration flags |
| Film-freeze signature weaker on hardware | Medium | Characterise on the RWU first (`docs/CALIBRATION.md` §5) |
| A/B only in simulation | Medium | One run on the chilled tile (AC-13) |
| Caster height mismatch (38 mm caster ~1 cm short, 2026-12-07) | Low | Nose a few mm low is fine; ≤ 3 mm washer shim on the M4 × 16 screws (`docs/hardware/BUILD_GUIDE.md` §5.3) |
| No sub-zero weather on test day | Low (Edmonton) | Freezer-chilled tile |

Known limits (stated wherever results are shown): μ is assumed per
surface class, nothing measures friction or detects black ice, hazards are
inferred; the lateral limit (0.8 m/s²) and DS18B20 lag (12 s) are
estimates; the ToF looks forward only, so reverse is capped; the L298N has
no current limiting (stall cut and 3 A fuse protect it); all timing so far
is VM timing; the car has not moved yet.

Cut on purpose: camera lane following, SLAM, LiDAR, ROS 2 (D19); more
weather providers and an ML risk model (the rule-based model is
explainable and testable); soldered arrays; a wireless E-stop (a latching
hardware E-stop with the Pico watchdog and enable pull-downs is simpler to
prove).

## 11. Reference

**Parts (final, 2026-12-04):** exact lists in
`hardware/PURCHASING_GUIDE.md` §0, the build in `docs/hardware/`. Digi-Key:
FIT0450 ×2, VL53L1X + 2 STEMMA cables, Omron E-stop + box, PC817, P6KE12A,
fuse holder, 1N4148, 100 µF caps, SparkFun resistor kit. PiShop: Pi 5 1 GB
kit, 2 × Pico 2, BME280, DS18B20, YL-69, Active Cooler. Amazon.ca: TCRT5000
×10, TT motors + 65 mm wheels + L298N, AA holders, ELEGOO kit, 3 A
slow-blow fuses, M3 standoffs. Local: chassis plates, caster, wire, Wagos,
NiMH cells, power bank, tile, poster board (chassis hardware, wire and
Wagos bought 2026-12-07, `docs/hardware/BUILD_GUIDE.md` §2.3). No IR
sensor (final decision).

**Simulation model:** the revision-4 car (66 mm wheels, 150 mm track, line
sensors 24 mm apart and 150 mm ahead of the axle, ToF 170 mm ahead, FIT0450
at 150 rpm full command, 3840 counts per wheel turn, 0.5 s stall cut).
Chassis numbers are design estimates until measured. The obstacle box sits
on a straight because the ToF only looks ahead; the A/B compares *safe*
mobility, mean of min(speed, safe speed).

**Development container:** the PlatformIO registry returns 403 (scons
installed by hand, `*_vendored` firmware envs); open-meteo.com and the ECCC
API are unreachable.

**Resume commands:**

```sh
cmake -S . -B build && cmake --build build -j && ctest --test-dir build
scripts/validate_all.sh                 # every check that runs without hardware
scripts/demo.sh                         # live console on the simulated car, http://localhost:8080
```
