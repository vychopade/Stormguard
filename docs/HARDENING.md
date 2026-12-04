# Hardening record

The competition hardening pass started on 2026-12-04. This file records what
was done, what is still pending, and what can only be done on the car.
Every "verified" claim below names the check that ran. Nothing in this file
has run on the Pi or on the car yet; §1 says what ran in the QNX VM.

Labels follow `docs/hardware/BENCHMARKING.md` §1: **SIM** (host simulator),
**HOST** (host unit tests), **VM** (QNX 8.0 x86_64 VM), **PI-SIMCAR**,
**BENCH**, **TRACK**.

## 1. Done and verified (HOST / SIM, 2026-12-04)

Verified by `scripts/validate_all.sh`: 28 ctest entries in Release,
ASan+UBSan and clang builds, plus clang-tidy on `core/src`, the QNX stub
type-check and the dashboard build.

| Area | What changed | Evidence |
|---|---|---|
| Operating modes | STOPPED / MANUAL / AUTO (line following) with ARM. The car starts STOPPED and disarmed, also after a controller restart. `--demand` alone never moves it. | `tests/test_operator.cpp` (20 s restart test: MCU applies 0 rpm); `docs/OPERATING_MODES.md` |
| Fault latch | E-stop, link loss or MCU failsafe, driver fault, line lost in AUTO and operator lost in MANUAL all latch to STOPPED and disarmed. Only ARM followed by a mode select drives again. ARM is refused while SAFE STOP or E-STOP holds. Before this pass, the car resumed by itself when the cause cleared. | `scenarios/vehicle_faults.scn`, `vehicle_link_faults.scn`, `vehicle_manual.scn` |
| Manual driving | Throttle, turn and speed limit, with reverse and pivot turns. A 300 ms dead-man; after 1.5 s without commands the car latches OPERATOR LOST. Reverse is capped at 30 rpm because the ToF only looks forward. Manual driving goes through the same envelope, obstacle governor, lateral limit and MCU limits as AUTO. | `vehicle_manual.scn` (obstacle and icy-road cases in manual) |
| Line search | When the line is lost: coast for 150 ms, then a bounded search arc toward the last side seen, then LINE LOST at 900 ms. Before this pass, losing the line stopped the car at once. | `test_vehicle.cpp`, `vehicle_track.scn` |
| Lateral limit | Lateral acceleration is capped at 0.8 m/s² on dry ground (an estimate, to be checked on the track), scaled by the envelope's assumed μ. In AUTO the car slows down; in MANUAL the steering is reduced. | `test_operator.cpp`, `vehicle_manual.scn` |
| Restriction explanation | Each cycle shows "Requested X %. Permitted Y %. Restriction: …", naming the binding limit. This text is used by telemetry, the console and `.sglog`. | `test_operator.cpp` JSON tests |
| MCU sequence window | While driving, the MCU accepts only sequence numbers 1 to 16 ahead of the last one. Duplicates and stale replays are rejected and counted. It leaves failsafe only on in-order frames with `motor_enable` clear, so a replayed frame cannot re-arm the motors. | `test_control.cpp` (window, wraparound, restart resync, replay) |
| Link fault injection | `fault link kind=duplicate\|delay` and `fault host kind=disconnect` in scenarios. | `vehicle_link_faults.scn` |
| Fuzzing | Seeded tests: 400k random decoder bytes, every single-bit flip, truncated and oversized frames, and random operator command text (it never arms the car). | `tests/test_fuzz.cpp` |
| Console | A driving strip with mode buttons, ARM, WASD and arrow keys (MANUAL only), an on-screen pad, a gamepad with a held trigger as the dead-man, a speed slider, and the requested vs permitted bar. When the driver's browser disconnects, the bridge sends a zero manual command. | `npm test`, `npm run build`, screenshots in `docs/img/` |
| Recording | Operator and demand commands go into `.sglog`, so a hardware run replays exactly. | `replay_main.cpp`, exact-replay ctests |
| QNX timing instrumentation | Per-cycle control-thread CPU time (`CLOCK_THREAD_CPUTIME_ID`), process CPU %, and skipped release slots, which now count as deadline misses. `sg-ipcbench` measures `MsgSend` round-trip latency. | `test_system.cpp`; QNX stub type-check only |
| Stand test | `sg-controld --stand` / `start_stormguard.sh --stand`: the line is taken as centred so the long stand tests (T11–T16, BENCH timing) can run in Line following without tape. The hardware guides were updated for ARM, mode select and latching. | `test_vehicle.cpp` |
| One validation command | `scripts/validate_all.sh [--quick] [--tidy] [--firmware]` prints a PASS / FAIL / SKIP summary. CI also runs `--quick --tidy`. | CI job `static-analysis` |
| Policy A/B | Re-run after the lateral limit was added. Car in freezing drizzle, no IR: 4850.9 → 1.5 rpm·s at 81 % of reactive safe mobility. The operator-driven scenario is excluded from the comparison. | `benchmarks/policy_comparison.md`, `policy_ab` ctest |

### On QNX (VM, 2026-12-04)

Fresh `-Werror` CMake build with SDP 8.0 for aarch64le and x86_64: 0
warnings, no source changes. In the x86_64 QNX 8.0 VM: `sg_tests` 101 test
cases, 0 failed; `qnx_features_test.sh` 12 / 12 PASS; the car started with
`--demand 80` stayed STOPPED and disarmed at 0 rpm; `--stand` prints its
warning and is refused without `--vehicle`. IPC and CPU numbers are in
`docs/BENCHMARKS.md`. Transcript:
`benchmarks/results/qnx-vm-hardening-2026-12-04.txt`.

## 2. Pending (software, no hardware needed)

| Priority | Item | Note |
|---|---|---|
| P1 | `/dev/stormguard/state` and `timing` should show the drive mode, ARM, latch, `cpu_us`, `skipped_slots` and `process_cpu_pct` | Today these are only in the telemetry stream (port 7600). Writing `demand_rpm` alone already does not move the car (VM check). |
| P1 | Refresh the console screenshots in `docs/img/` with the driving strip | |
| P2 | Gamepad mapping on more controllers | Tested only against the standard Gamepad API layout in code. |
| P3 | Fuzz with libFuzzer or AFL in CI | The seeded fuzz tests cover the decoder and the command parser today. |

## 3. Hardware-dependent (nothing below has run)

| Test | What it proves | Guide |
|---|---|---|
| QNX serial console on Pi pins 8/10 | The UART is free for the Pico link | `docs/hardware/QNX_DEPLOYMENT.md` §5 |
| T6a/T6b FIT0450 pinout, encoder level, counts per turn | Speed feedback is right (3840 counts per turn expected) | `docs/hardware/` T6 |
| T7 ToF floor return at ride height | The obstacle governor does not see the floor | T7 |
| T9 L298N EN pull-downs with the Pico in reset | The wheels stay still during reset (RP2350-E9) | T9 |
| T12 E-stop, T13 command watchdog, T14 hardware watchdog | Required before any motion off the stand | T12–T14 |
| ARM and latch on the car | E-stop, UART unplug and lifting the car off the line each latch, and nothing moves until ARM | `docs/OPERATING_MODES.md` |
| MANUAL on the stand, then on the floor | Dead-man and operator-lost latch over real Wi-Fi | |
| Lateral limit 0.8 m/s² | The estimate is checked against slip on the tape track | `docs/CALIBRATION.md` |
| AC-12 timing on the Pi (PI-SIMCAR, then BENCH, twice) | Wake latency, jitter, deadline misses, CPU, IPC round trip on the real target | `docs/BENCHMARKS.md` |
| DS18B20 offset and lag (freezer test) | The 12 s lag constant used for compensation | `docs/CALIBRATION.md` §1, §1b |
| AC-13 A/B on the chilled tile | Predictive beats reactive on hardware, once | `PROJECT_PLAN.md` |

## 4. QNX technology inventory

| Technology | Where | Status |
|---|---|---|
| `timer_create` + `SIGEV_PULSE`, absolute 20 ms grid | `qnx/controld` | VM |
| `SCHED_FIFO` priorities (rx 42 > control 40 > load 30) | `qnx/controld`, `qnx/loadgen` | VM |
| `PTHREAD_PRIO_INHERIT` mutex | `qnx/controld` | VM |
| `name_attach` / `MsgSend` / `MsgReceive` / `MsgReply` | `controld` ↔ `telemetryd`, `sg-ipcbench` | VM (round trip measured) |
| Resource manager `/dev/stormguard` (`resmgr_attach`, `iofunc_*`, blocking `events`) | `qnx/devd` | VM |
| Heartbeat supervisor (`posix_spawn`, `waitpid`, pulses, back-off restart) | `qnx/supervisor` | VM |
| Least privilege (`procmgr_ability`, uid 1000) | `qnx/common/privilege.hpp` | VM |
| `TraceEvent` user events for System Profiler | `controld --trace` | Built, not yet captured |
| `CLOCK_THREAD_CPUTIME_ID` / `CLOCK_PROCESS_CPUTIME_ID` | `controld` | VM |
| `devc-serpl011-rpi5` UART | Pi | Not yet run |

## 5. Known limitations

* μ is assumed for each surface class. Nothing measures friction or detects
  black ice directly. Hazards are inferred.
* The lateral limit (0.8 m/s²) and the DS18B20 lag (12 s) are estimates.
* The ToF only looks forward, so reverse is capped rather than protected.
* The L298N has no current limiting. Protection is the 6 V average-voltage
  cap, the 0.5 s stall cut and the 3 A fuse.
* All timing so far is VM timing. It must never be quoted as Pi timing.
* The car has not moved yet. Every vehicle result is SIM.

## 6. Readiness (2026-12-04)

| Criterion | State |
|---|---|
| Software in simulation | Strong: modes, latch, manual and AUTO through one safety layer, all tested, sanitizer-clean and fuzzed |
| QNX evidence | Everything in this pass built with qcc (both architectures) and passing in the QNX VM; VM deadline-miss counts are unreliable (see `docs/BENCHMARKS.md`) |
| Hardware | Parts arrive Dec 5–9. No physical test has run. |
| Biggest risk | Bringing up the Pi with QNX and the UART before Dec 8 (VM fallback in the plan) |
