# Judging criteria review

QNX Global Hackathon, Automotive & Mobility. Four equally weighted
criteria plus a bonus for the best use of QNX. Reviewed 2026-12-03 for
the vehicle direction; updated 2026-12-04. The rule applied throughout: **demonstrated
engineering quality over feature count.** Every claim below must be shown
running, with a number, by the video and the repo.

## Criterion by criterion

| Criterion | What wins it | StormGuard's answer | Evidence the judge will see | State |
|---|---|---|---|---|
| **Technological implementation** | A working system on QNX; real-time behaviour that is measured, not asserted | A car driven by `sg-controld` on QNX: 50 Hz timer-pulse loop at SCHED_FIFO 40, PI mutexes, `name_attach` IPC, process isolation with a heartbeat supervisor that restarts crashed or hung processes, a `/dev/stormguard` resource manager, least-privilege daemons; a nine-layer safety stack of which six layers work without QNX; exact record/replay; 101 unit test cases + 12 scenarios + A/B harness, clean under gcc, clang and ASan/UBSan | Loop period median/p95/p99/max idle and under CPU stress (AC-12); fault-injection clips (AC-2 to AC-4, AC-9); `ctest` output | Core done in sim; binaries build with SDP 8.0 (2026-12-04, not yet run on a target). **Car and timing pending** |
| **Design** | Clear to use and to understand; looks engineered | Engineering console with the mode ladder, the envelope's μ, speed and acceleration caps with the reason, factor breakdown, honest stale/disconnected states; physical lamps on the car | `docs/img/`, live in the video | Envelope and car panels done (`docs/img/`) |
| **Potential impact** | Real problem; credible path to real cars | Winter icing; slowing *before* the road freezes; V2I road-weather data treated as fallible; cheap sensors; no false friction claims | `docs/HAZARD_MODEL.md`, `docs/VEHICLE.md` §6 | Written |
| **Innovation & AI creativity** | A new idea, shown to work better than the obvious one | Predictive envelope (icing prediction, film-freeze phase-change detection, uncertainty-weighted μ) against a reactive baseline, scored on ground truth | `benchmarks/policy_comparison.md`: overspeed exposure 398.5 → 7.5 rpm·s (freezing drizzle), 7889.9 → 2.2 (film freeze) and, with the roadside unit as built (no IR), 4850.9 → 1.5 (car in freezing drizzle) at 77–86 % of reactive safe mobility, **in simulation**; one hardware A/B run planned (AC-13) | Sim done |
| **Bonus: best use of QNX** | QNX primitives used for what they are for | Pulses + absolute timers, FIFO priorities, priority inheritance, client-priority message passing, our own resource manager (`/dev/stormguard`, with a blocking event stream), a heartbeat supervisor that detects crashed *and hung* processes, `procmgr_ability` least privilege, `TraceEvent`, a scheduling benchmark matrix | `docs/QNX.md`, `scripts/qnx/qnx_features_test.sh`, `scripts/bench/` | Timing, resource manager, supervisor restarts (crash and hang) and least privilege all pass in the QNX 8.0 VM (2026-12-04); Pi pending |

## What we cut or refused, and why

| Idea | Decision |
|---|---|
| Camera lane following, SLAM, LiDAR, ROS 2 | Out (D19). High cost, low judged value, adds risk to "running on the device". |
| More weather providers, ML risk model | Out. The rule-based model is explainable and testable; that is a strength here. |
| Soldered sensor arrays, bare driver carriers | Out for solderless assembly and schedule. |
| Wireless E-stop | Out. A latching hardware E-stop on the car plus the Pico hardware watchdog and the L298N enable pull-downs is simpler to prove. |

## Biggest risks to the score

1. **QNX not yet run on the Pi.** The binaries build with SDP 8.0;
   running `sg_tests` and the UART on the Pi is next (M3).
2. **Parts after Dec 10.** All ordered Dec 4 from Canadian stock. The
   RWU and the stand tests need no track.
3. **The A/B result only in simulation.** Planned single hardware run on
   the stand with the chilled RWU tile (AC-13).

## Submission requirements

| Requirement | Plan | Status |
|---|---|---|
| Video < 3 min, running on the device | `demo/storyboard.md` (vehicle, rewritten 2026-12-04) | Pending hardware |
| Public repo, OSI licence | Apache-2.0, detected by GitHub | Public since 2026-12-04; CI green |
| Build instructions with QNX version, target, toolchain | `README.md`, `docs/QNX.md` | Written |
| New work after Nov 2, 2026 | All commits from 2026-12-03 | Yes |
