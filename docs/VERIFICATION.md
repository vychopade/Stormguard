# Verification

What has actually been run, and the acceptance criteria the system is
measured against. Every result carries its label (HOST, SIM, VM, PI-SIMCAR,
BENCH, TRACK; `docs/hardware/BENCHMARKING.md` §1). VM timing is never
quoted as Pi timing. Nothing counts until it has run.

## 1. Verified in software and on QNX

| What | Check | Result | Label |
|---|---|---|---|
| Unit tests | `sg_tests`, gcc Release, 2026-12-05 | 106 unit test cases pass | HOST |
| All host checks | `scripts/validate_all.sh --tidy`, 2026-12-04 | Release, ASan + UBSan and clang: 28 / 28 ctest entries each; QNX stub type-check; dashboard tests and build; clang-tidy clean on `core/` | HOST |
| Scenarios | 12 scenarios (6 bench, 6 vehicle: track, obstacle, faults, freeze, manual, link faults), every `expect` line | pass | SIM |
| Exact replay | `replay_*` ctest entries via `scripts/compare_runs.py`, including recorded RWU frames and operator commands | identical | SIM |
| Predictive vs reactive | `policy_ab` ctest (`scripts/eval_policies.py --check`, ≥ 75 % of reactive safe mobility), with IR and with every scenario forced to no IR | pass; car in freezing drizzle, no IR: overspeed 4850.9 → 1.5 rpm·s at 81 % safe mobility | SIM |
| Fuzzing | `tests/test_fuzz.cpp` (seeded, every build) and `scripts/fuzz.sh` (libFuzzer + ASan/UBSan, 4 targets, 30 s each, 2026-12-05) | pass, no crash or broken invariant | HOST |
| QNX build | SDP 8.0 on a Windows 11 PC, CMake and `build_direct.sh`, aarch64le and x86_64, `-Werror`, 2026-12-04 | 0 warnings, all targets | — |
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

## 2. Hardware tests

Each hardware test is one line in `benchmarks/results/hw-tests-<date>.csv`
(format: `docs/hardware/test_log_template.csv`; test IDs from
`docs/hardware/COMPONENT_TESTING.md`). As of 2026-12-12 the car's power
path, the car Pico, the QNX ↔ Pico link, the E-stop input, the encoders,
manual driving on the stand and the floor, the E-stop and command-watchdog
stops (T12, T13) and the Roadside Weather Unit over the network have been
checked functionally. On 2026-12-14 the car was driven in Manual and Line
following for about 74 minutes while filming, with live timing recorded
(`benchmarks/results/car-live-20261214/`). Most entries are PARTIAL: they record what was seen
and say which measurement is still missing.

## 3. Acceptance criteria

Hardware criteria are checked on the day and recorded (`.sglog` plus a line in
`benchmarks/results/hw-tests-*.csv`). Nothing counts until it has run.

| ID | Criterion | Evidence | State |
|---|---|---|---|
| AC-1 | `sg-controld` runs at 50 Hz on the Pi and talks to the car Pico with 0 CRC errors over 10 min | Link stats in the console | open |
| AC-2 | E-stop: motors unpowered at once; QNX shows E-STOP within 100 ms; latched until released and re-armed | Event log, video | hw partial: wheels stop when pressed during motion (T12, 2026-12-12); latency and latch not yet measured |
| AC-3 | Kill `sg-controld`: Pico failsafe ramps the wheels to 0 within 200 ms + ramp time | Recorded run | hw partial: wheels stop after `slay -s KILL` / `-s STOP` while driving (T13, 2026-12-12); stop time not yet measured |
| AC-4 | Hang the Pico (`H` on its USB console): hardware watchdog reset and enable pull-downs stop the wheels within 250 ms | Recorded run | open |
| AC-5 | Both wheels hold a speed setpoint within ±5 rpm on the stand | Console chart | open |
| AC-6 | The envelope visibly changes the wheel caps on the stand when RWU data changes | Console | SIM ✓, hw open |
| AC-7 | 5 laps of the taped oval without leaving the line | Video | SIM ✓ (`vehicle_track`, max lateral ≤ 3 cm), hw open |
| AC-8 | Stops before a box on the straight at every envelope setting (dry, wet, ice) with distance ≥ margin | ToF log | SIM ✓ (`vehicle_obstacle`: gaps 10–11 cm, never below 6 cm), hw open |
| AC-9 | Line lost (lift the car) → stop and latch within the line-search window | Event log | SIM ✓ (`vehicle_faults`), hw open |
| AC-10 | RWU stale > 5 s → envelope falls to its conservative value, with the reason | Console | SIM ✓ (`vehicle_faults`: degraded, μ ≤ 0.5 within 4 s), hw open |
| AC-11 | Film-freeze on the chilled tile is detected and the car slows before the reactive baseline would | Recorded run | SIM ✓, hw open |
| AC-12 | Loop period median / p95 / p99 / max idle and under CPU stress on QNX; no deadline miss at 50 Hz | `docs/BENCHMARKS.md` | PI-SIMCAR ✓ three runs (2026-12-06, 0 misses; 20-minute run: FIFO 40 wake p99 12.1 µs idle, 12.8 µs loaded, 60 000 cycles each); TRACK ✓ live on the car during filming (2026-12-14): 0 misses in 221,964 cycles, wake p99 9 µs, no extra CPU load (`benchmarks/results/car-live-20261214/`); BENCH under CPU stress open |
| AC-13 | Predictive vs reactive: lower overspeed exposure at ≥ 75 % of reactive safe mobility, in sim and in one hardware run | `benchmarks/policy_comparison.md`, `policy_ab` ctest | SIM ✓ (car in freezing drizzle, no IR: 4850.9 → 1.5 rpm·s at 81 %), hw open |
| AC-14 | All unit, scenario and replay tests pass under gcc, clang and ASan/UBSan | `ctest` | ✓ (2026-12-04) |
