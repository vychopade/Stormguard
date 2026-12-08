# Footage tracker (what var still has to record)

The shot list for the video in `demo/storyboard.md`, plus what each shot
needs and whether it can be filmed yet. Keep this up to date as shots are
filmed (put the file name in the last column). Status words:

* **Can film now**: everything it needs works today.
* **After parts**: needs the Picos, motors or RWU (PiShop order).
* **After tests**: needs the acceptance test in "Needs" to pass on hardware.
* **Filmed**: done; file name in the last column.

Started 2026-12-06. Parts expected 2026-12-07.

## Shots for the storyboard

| Seg | Shot | Needs | Status | File |
|---|---|---|---|---|
| 1 | Car lapping the taped oval, green lamp, console NORMAL | AC-7 | After tests | |
| 2a | Close-up: Pi 5 booting QNX, shell with `uname -a` and `pidin` | Pi on QNX (done) | **Can film now** | |
| 2b | Close-ups: Pico 2, L298N, E-stop on the car | parts | After parts | |
| 2c | RWU tile with its probes | RWU built | After parts | |
| 3 | RWU tile chilled and misted, split screen with the car slowing | AC-6, AC-11 | After tests | |
| 4 | Console: factors table, explanation sentence, envelope reason | AC-6 (real RWU data) | After tests (simulated version can be filmed now, labelled SIMULATION) | |
| 5 | Car approaching the box, dry then icy, earlier braking | AC-8 | After tests | |
| 6 | Hand unplugs RWU USB, console shows DEGRADED | AC-10 | After tests | |
| 7 | Hand lifts car off track, LINE LOST, stopped and disarmed | AC-9 | After tests | |
| 8 | Terminal: `slay -s STOP sg-controld`, supervisor restarts it, `restarts=1` | AC-3 | Supervisor part **can film now** with `start_stormguard.sh --sim` (label SIMULATION); the wheels-stop part after parts | |
| 9 | Hand presses E-stop while wheels turn, E-STOP latched | AC-2 | After tests | |
| 10 | Console Benchmarks view with the Pi table; A/B table | AC-12 (PI-SIMCAR done), AC-13 | Pi table (20-minute run) **can film now**; A/B after tests | |
| 11 | Car parked, wide, repository URL | car built | After parts | |

## Can film today (no parts needed)

1. **Pi boot to QNX shell** (seg 2a): phone on the Pi, power it on, then the
   laptop terminal: `ssh qnxuser@qnxpi.local`, `uname -a`, `pidin info`.
2. **Control threads at real-time priority** (seg 2a / 8): after tonight's
   run, as root: `sh start_stormguard.sh --sim`, then
   `cat /dev/stormguard/processes` and `pidin -p <sg-controld pid>`
   (shows control 40f, rx 42f). Label SIMULATION (no car).
3. **Process restart** (seg 8, simulated): `slay -s STOP sg-controld`, wait,
   `cat /dev/stormguard/processes` shows the hang detected and `restarts=1`.
   Label SIMULATION.
4. **Console Benchmarks page** (seg 10): screen recording of the
   Benchmarks view after it is updated with tonight's 20-minute results.

The long timing run is finished (2026-12-07), so 2, 3 and 4 can be filmed.
The console now labels the simulated car **QNX · SIMULATED CAR** in the top
bar (reference screenshots: `benchmarks/results/pi-simcar-console-20261207/`).
StormGuard is already running with `--sim` on the Pi; for shot 2 just run
the `cat`/`pidin` commands, or `sh start_stormguard.sh --stop` and start it
again on camera.

## Build clips (Tue 2026-12-08, before the PiShop box)

Short phone clips while building (`docs/hardware/BUILD_CHECKLIST.md`
stage 2). They feed seg 2b and seg 11 and make the "real hardware" point
without narration. Landscape, steady (phone on books), 5–15 s each.

| Clip | When | File |
|---|---|---|
| Parts laid out on the table (motors, L298N, E-stop, plywood) | before cutting | |
| Drilling the plates / bolting a motor to its braces | §5.1–5.2 | |
| Underside: motors, caster, line-sensor hangers | after §5.4 | |
| Wagos, fuse and E-stop wiring close-up | after the power path | |
| **First wheel spin on the stand, then the E-stop press stopping it** | T10a | |
| Both decks assembled, car on the stand | end of day | |

## Rules for every shot (from `demo/checklist.md`)

* Any simulated or VM footage is labelled on screen and in the voice-over.
* Console: dark theme, 100 % zoom, 1920 × 1080, notifications off.
* No music you don't own; no third-party logos or overlays.
* Video under 3:00, YouTube **Public**.
