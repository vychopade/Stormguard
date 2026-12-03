# Project plan

Deadline: **Tuesday, December 15, 2026, 2:00 PM ET** (12:00 noon in
Edmonton). Today is 2026-12-03, so 12 days remain. Hardware shipping is the
critical path.

## Milestones

| # | Milestone | Target date | Depends on | Exit criterion |
|---|---|---|---|---|
| M0 | Software complete in simulation | 2026-12-03 ✓ | — | Tests, scenarios, replay and dashboard all pass. Done |
| M1 | Hardware ordered | **2026-12-04** | List approved by owner 2026-12-03; owner places the order | Order placed, E-stop and hub sourced |
| M2 | QNX toolchain + Pi image | 2026-12-05 | QNX Everywhere account, Pi, microSD | `scripts/build_qnx.sh` builds; `sg_tests` passes **on the Pi** |
| M3 | UART link Pi ⇄ Pico | 2026-12-07 | M1 parts (Pico 2), M2 | `sg-controld` shows link alive, CRC errors 0 for 10 min |
| M4 | Sensors and motor on the bench | 2026-12-09 | M1 all parts | All channels `ok`; closed-loop speed; E-stop and watchdog verified (`hardware/ASSEMBLY.md` bring-up) |
| M5 | Calibration + outdoor cold test | 2026-12-10 | M4, cold weather | Wet calibration in config; recorded freeze run with the hazard sequence |
| M6 | Benchmarks measured | 2026-12-11 | M3 | `docs/BENCHMARKS.md` filled from the 5-config matrix |
| M7 | Video recorded and edited | 2026-12-13 | M4–M6 | Under 3:00, follows `demo/storyboard.md` |
| M8 | Repo published + Devpost submitted | **2026-12-14** | Owner approval to publish | One day of slack before the deadline |

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Parts arrive late from Ontario | Medium | Order on day 1. The demo can use the simulator with an honest SIMULATION label, but this loses points: "running on its device" is required |
| QNX Pi 5 UART bring-up differs from notes | Medium | USB CDC fallback (`devc-serusb`); Pi 4 path; check the QSTI startup scripts |
| QNX build issues (stub headers hid something) | Medium | Fix on day M2; the code is small and isolated in `qnx/` |
| Motor stall | Low | DRV8874 hardware current limit (~1.46 A, below stall) plus firmware stall cut-off; FAULT reported to QNX |
| No sub-zero weather on test day | Low (Edmonton, Dec) | Freezer-chilled tile |
| IR accuracy on a wet, sub-zero tile | Medium | Industrial-range MLX90614ESF-BCC; emissivity correction; ice-bath calibration; contact-probe cross-check |
| Film-freeze signature weaker on real hardware than in sim | Medium | Characterise on day M3 (`docs/CALIBRATION.md` §5); tune the threshold from the measured drop |
| Cross-border parcel (Pololu) delayed in customs | Low–Medium | Courier service; RobotShop Canada as the alternative source |

## Backlog (after the must-haves)

* Record control-tick times in `.sglog` so hardware replays are exact.
* ECCC weather alerts once their API schema is verified.
* Runtime config file instead of compiled-in thresholds.
* Pulse-based `sg-telemetryd` notifications instead of polling.
* Optional: QNX `slog2` integration for the event log.
