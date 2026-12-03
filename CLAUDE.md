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
