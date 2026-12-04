# StormGuard: working rules for this repository

StormGuard is a QNX 8.0 Global Hackathon entry (Automotive & Mobility,
deadline 2026-12-15 2:00 PM ET): a small autonomous car on a Raspberry Pi 5
running QNX that adapts its speed and acceleration limits to road-weather
risk reported by a stationary Roadside Weather Unit. Start with
`docs/VEHICLE.md`, then `PROJECT_PLAN.md` (milestones and acceptance
criteria) and `PROGRESS.md` (what has actually been verified).

## Hard rules (from the owner)

* **Independent project.** Do not inspect, reference, integrate with or
  depend on any other project or repository of the owner's.
* **Never fabricate** hardware compatibility, measurements, test results,
  prices, stock or implementation status. Mark estimates as estimates.
  A test passes only when it has actually run and passed.
* **Ask the owner first** before purchasing anything, publishing the
  repository, destructive operations, or significant changes outside this
  directory. Never purchase anything yourself.
* Honest claims only: hazards are *inferred*; nothing measures friction or
  detects black ice directly. μ values are assumptions per road class.
* Weather data is advisory and off the critical path. Missing or stale
  weather must make the car more conservative, never block control.
* No SLAM, LiDAR, cameras or ROS 2 unless the owner decides otherwise
  (`docs/DECISIONS.md` D19). A working QNX vehicle comes before autonomy.
* Commit after each coherent step with a descriptive message, as the
  owner (var). Keep docs, wiring and code in step.

## Layout

| Path | What |
|---|---|
| `core/` | Portable C++17 control core shared by QNX, sim, tests and (protocol, MCU safety) firmware. No heap in the control path. |
| `qnx/` | `sg-controld` (50 Hz, SCHED_FIFO, pulses, `name_attach`), `sg-telemetryd`, load generator, tools |
| `sim/` | `sg-sim`: the real `ControlCore` against `SimWorld`; scenarios in `scenarios/*.scn` |
| `runtime/` | NDJSON server and `.sglog` recorder (host and QNX) |
| `firmware/pico/` | RP2350 firmware: `car` (I/O + safety MCU on the vehicle) and `rwu` (weather unit) |
| `dashboard/` | Node bridge + Preact/uPlot engineering console |
| `hardware/` | Purchasing guide, wiring, assembly |
| `docs/` | Architecture, hazard model, protocol, QNX, decisions, benchmarks, design system |

## Commands

```sh
cmake -S . -B build && cmake --build build -j && ctest --test-dir build
cmake -S . -B build-asan -DSG_SANITIZE=ON && cmake --build build-asan -j && ctest --test-dir build-asan
scripts/check_qnx_syntax.sh            # type-check of QNX sources with stub headers (NOT a QNX build)
python3 scripts/eval_policies.py       # predictive vs reactive A/B, writes benchmarks/policy_comparison.md
scripts/validate_all.sh [--tidy] [--firmware]   # every check that runs without hardware, PASS/FAIL/SKIP summary
(cd dashboard && npm ci && npm test && npm run build)
scripts/fetch_firmware_libs.sh && (cd firmware/pico && pio run -e car_vendored -e rwu_vendored)
```

The development container cannot reach the PlatformIO registry or
open-meteo; use the `*_vendored` firmware envs (`PROGRESS.md`).

## Conventions

* Warnings are errors (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion`).
* Every behaviour change in `core/` gets a unit test or a scenario
  `expect` line. Scenarios are seeded and deterministic; replays must match
  exactly.
* Protocol changes bump `proto::kVersion` and update `docs/PROTOCOL.md`
  and both firmware envs.
* Thresholds live in `core/include/stormguard/config.hpp` with a comment
  saying where the number comes from.
* UI follows `docs/DESIGN_SYSTEM.md`; refresh `docs/img/` screenshots when
  the console changes visibly, and look at them before committing.
* Docs say what has and has not been verified, with dates.

## Operating modes and safety invariants (hardening pass, 2026-12-04)

`docs/OPERATING_MODES.md` is the reference. Invariants that every change
must keep (each has a test or scenario):

* The car starts STOPPED and disarmed, also after a controller restart;
  `--demand` alone never moves it.
* Critical stops latch (E-stop, link loss or MCU failsafe, driver fault,
  line lost in AUTO, operator lost in MANUAL); only `arm` + a mode select
  drives again, and `arm` is refused while SAFE STOP / E-STOP holds.
* MANUAL and AUTO share guidance, envelope, obstacle governor, lateral
  limit, controller and MCU limits. Never add a path around them.
* The MCU accepts only in-window sequence numbers and leaves failsafe only
  on in-order `motor_enable`-clear commands.
* Operator commands go through `apply_operator_command()` in every runtime
  and are recorded, so replays stay exact.

Hardening record (done / pending / hardware-dependent): `docs/HARDENING.md`.

## Hardware integration

The step-by-step hardware guides are in `docs/hardware/` (start with
`BUILD_CHECKLIST.md`); they supersede `hardware/BUILD_GUIDE.md`,
`ASSEMBLY.md` and `WIRING.md` where they differ. Diagrams in
`docs/hardware/img/` are generated by `scripts/hw/make_diagrams.py`: change
the script, not the SVGs, and re-run it.

* **Pins:** `firmware/pico/src/car.cpp` and `rwu.cpp` are the source of
  truth. A pin change updates the firmware, `docs/hardware/WIRING_GUIDE.md`
  (including its §8 cross-check), `hardware/WIRING.md` and the diagram
  script together.
* **Per-car calibration** goes on the `sg-controld` command line
  (`--line-white/--line-black/--wheel-mm/--track-mm/--wet-raw/--envelope`,
  `core/include/stormguard/hw_calibration.hpp`), kept in `car.args` on the
  Pi. Do not change the defaults in `config.hpp` for one car: the simulator
  and the deterministic scenarios depend on them.
* **Tools:** `scripts/hw/sgframes.py` (decode `.sglog`/serial frames, E-stop
  latency), `telemetry_log.py` (telemetry to CSV), `rwu_forward.py` (RWU on
  Windows → car TCP 7601), `collect_pi_results.sh` (results off the Pi).
  Covered by the `hw_tools` ctest.
* **Stand tests** run with `sg-controld --stand` (`start_stormguard.sh
  --stand`): the line is taken as centred so Line following drives straight
  on blocks. Never on the floor. ARM and a mode select are still required.
* **Labels:** every number is SIM, VM, PI-SIMCAR, BENCH or TRACK
  (`docs/hardware/BENCHMARKING.md` §1). Never quote VM timing as Pi timing.
* **Safety order:** no motion off the test stand until T12 (E-stop), T13
  (command watchdog) and T14 (hardware watchdog) have passed and are logged.

### Outstanding validation (as of 2026-12-04; nothing below has run)

* QNX serial console on Pi pins 8/10 (`QNX_DEPLOYMENT.md` §5) before wiring
  the UART.
* On arrival: FIT0450 pinout and encoder high level (T6a), counts per wheel
  turn (T6b), wheel fit on the D shaft, TCRT5000 pin order, microSD in the
  Pi kit, ride height and stand-block height.
* L298N enable pull-downs held low with the Pico in reset (T9, RP2350-E9).
* ToF floor return at ride height (T7); DS18B20 offset and lag (§1, §1b of
  `docs/CALIBRATION.md`).
* AC-1 … AC-14 on hardware; AC-12 timing on the Pi (PI-SIMCAR, then BENCH,
  twice); predictive vs reactive A/B on the chilled tile (AC-13).
