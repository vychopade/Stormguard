# Demo video guide (3 minutes)

How to film the submission video so that every claim in it is backed by a
recorded run. The shot list is [`demo/storyboard.md`](../../demo/storyboard.md),
the voice-over is [`demo/script.md`](../../demo/script.md), the day-of list
is [`demo/checklist.md`](../../demo/checklist.md). This guide says **what to
prove, in which order to record it, and which evidence to keep**. Written
2026-12-04; nothing in it has been filmed yet.

## 1. What the video has to prove (in order of weight)

| Priority | Point | Shown by | Evidence kept |
|---|---|---|---|
| 1 | **It really runs on QNX on the Pi 5** | QNX shell on the Pi (`uname -a`, `pidin` listing `sg-controld`, `sg-supervisor`), console top bar **HARDWARE** | terminal capture, `system.txt` |
| 2 | **Predictive control**: the car slows *before* the film freezes | Segment 3: chilled tile misted, hazard rises, cap drops, wheels slow, `freeze_observed` later | `telemetry.csv` + `.sglog` of that run (INTEGRATION 2.2/2.3) |
| 3 | **Motor response** follows the envelope | Wheel-speed chart against the cap line | same `telemetry.csv` |
| 4 | **Determinism under load** | `cat /dev/stormguard/timing` before and after `sg-load` hogs; Benchmarks view | `benchmarks/results/pi-bench-…/summary.csv` |
| 5 | **Fault recovery** | hang/kill `sg-controld`, supervisor restart, RWU unplug → DEGRADED | `/dev/stormguard/processes`, `events.csv` |
| 6 | **Independent safety** | E-stop cuts motor power; Pico command watchdog; RP2350 watchdog | slow-motion video, trial log rows |
| 7 | **Quantitative results** | one table with labels (BENCH/TRACK/SIM) | `docs/BENCHMARKS.md` |

Rule for every segment: a number appears on screen or in the voice-over
only if the run that produced it is saved under `benchmarks/results/` or
`runs/`. A segment whose acceptance criterion has not passed on hardware
is cut or shown with the console's **SIMULATION** banner and said aloud.

## 2. Record the evidence first, the video second

Film the tests themselves while you do them in `INTEGRATION_GUIDE.md`; most
of the video is cut from these takes. Each take needs `--record` on the
car and `telemetry_log.py` on the laptop.

| Storyboard # | Test to record | Guide | Camera |
|---|---|---|---|
| 1 | 5 laps at the video speed (AC-7) | INTEGRATION 2.8 | track, low side angle |
| 2 | close-ups, QNX shell | — | hand-held, then screen capture |
| 3–4 | chilled-tile run, predictive (AC-11, AC-6) | INTEGRATION 2.2, 2.3; BENCHMARKING §6 run A | split: RWU tile + car/console |
| 5 | obstacle stop dry and icy (AC-8) | INTEGRATION 2.9 | side, tape measure in shot |
| 6 | RWU unplug 15 s (AC-10) | INTEGRATION 2.6 | console + hand on the USB plug |
| 7 | lift off the line (AC-9) | INTEGRATION 2.10 | 240 fps + console |
| 8 | `slay -s STOP sg-controld` on the stand (AC-3) | INTEGRATION 2.5, §4 | 240 fps, terminal in shot |
| 9 | E-stop press (AC-2) | COMPONENT T12 | 240 fps, wheels and button |
| 10 | timing matrix twice (AC-12); A/B run B reactive (AC-13) | BENCHMARKING §2, §6 | screen capture of the Benchmarks view |

Keep every raw take, even failed ones, and note the file name in the
`evidence_file` column of the trial log
([`test_log_template.csv`](test_log_template.csv)).

## 3. Filming setup

* **Cameras:** phone on a tripod for the track (1080p, 60 fps), a second
  phone or webcam on the RWU tile. Safety shots (segments 7–9) at 240 fps
  slow motion with the trigger (hand, screen) and a tape flag on a tyre in
  frame, so the stopping time can be counted (BENCHMARKING §4).
* **Screen:** OBS (or the Windows Game Bar) at 1920 × 1080, console in the
  dark theme, browser zoom 100 %, notifications off.
* **Terminal:** large font (≥ 18 pt), `ssh` session to the Pi as in
  `QNX_DEPLOYMENT.md` §4; type the commands, do not paste unseen text.
* **Light:** even and bright on the track; the TCRT5000s work best without
  direct sunlight on the floor.
* **Sound:** record the voice-over separately afterwards from
  `demo/script.md`; keep the room sound low under it.

## 4. Order on the recording day

1. Stand: power up, `sh start_stormguard.sh --record` with `car.args` (INTEGRATION §1),
   console HARDWARE. Record segments 8 and 9 on the stand first (they need
   the wheels in the air).
2. Put the tile in the freezer (≥ 20 min).
3. Track: checklist in INTEGRATION §3, then segments 1, 5, 7.
4. Tile out: segments 3–4 and 6 (the tile warms fast; do the A/B pair
   back to back with a re-chill between them).
5. Laptop: segment 10 from the saved benchmark results; segment 2
   close-ups last (no power needed).
6. Copy everything off the Pi (`scripts/hw/collect_pi_results.sh`) before
   switching the car off.

## 5. Editing

* Total under **3:00** (Devpost limit; check the rules page again before
  uploading).
* Lower-third label on every result shot: **BENCH**, **TRACK** or
  **SIM**, the same labels as BENCHMARKING §1.
* Slow-motion shots: show the frame counter or a timestamp overlay when a
  time is quoted.
* No music over speech; captions for the voice-over help judges watching
  without sound.
* Fill in the bracketed values in `demo/script.md` only from
  `docs/BENCHMARKS.md`.

## 6. What not to claim

* That the car *detects ice* or *measures friction*: it infers the risk
  of ice and assumes μ per road class.
* Timing numbers from the VM as Pi numbers.
* "Real-time guarantee" in general: say what was measured (n cycles,
  p99, max, misses) under which load.
* Simulation results (overspeed exposure) as hardware results.
