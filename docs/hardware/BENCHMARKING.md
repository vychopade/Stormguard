# Engineering validation and benchmarking on hardware

How to produce **credible, reproducible evidence** for the judges. Results
go into `benchmarks/results/<label>-<date>/` and the tables in
`docs/BENCHMARKS.md`. **No result in this file exists yet**; the tables
below are templates. A number is quoted only after the run that produced
it is saved in the repository.

## 1. Label every number by where it came from

| Label | Platform | Allowed claims |
|---|---|---|
| **SIM** | `sg-sim` on a PC (Linux) | Algorithm behaviour, A/B in simulated physics |
| **VM** | QNX 8.0 x86_64 VM on the Windows PC (`mkqnximage`) | QNX code paths work; VM timing is **not** Pi timing |
| **PI-SIMCAR** | QNX on the Pi 5, simulated car on a pty (`vm_bench.sh`) | Pi scheduling and timer behaviour; no physical I/O |
| **BENCH** | QNX on the Pi 5 + car Pico, car on the **test stand** | Real link, real latencies, watchdogs, envelope on real wheels |
| **TRACK** | The mobile car on the taped track | Line following, obstacle stops, end-to-end behaviour |

Write the label in the folder name (`pi-bench-2026-12-09/`), in the
`platform` column of the trial log, and next to every number in the
README/Devpost text. Never mix labels in one table without a column that
says which is which.

**Always record with each run:** `uname -a`, `pidin info` (saved by
`collect_pi_results.sh` as `system.txt`), the git commit (`git rev-parse
--short HEAD` on the PC), the exact command line (the `.env` files from
`run_matrix.sh` do this), battery voltage, room temperature, date and time.

## 2. Control-loop timing, jitter and deadline misses under load (AC-12)

**What:** per-cycle wake latency (timer release → control thread running),
period jitter, execution time, decision → UART write, and deadline misses
(release → transmit over 5 ms), for five scheduling configurations
(`scripts/bench/run_matrix.sh`): FIFO 40 idle, FIFO 40 under 4 × FIFO 30
`sg-load` hogs, SCHED_OTHER idle, SCHED_OTHER under load, FIFO 20 under
load.

**Step 1, PI-SIMCAR (no wiring needed, do this as soon as QNX boots).**
**[Pi, qnxuser]**
```sh
cd ~/stormguard
sh vm_bench.sh 20        # 5 configs × 20 min ≈ 100 min; Pi with the simulated car
```

**Step 2, BENCH (car Pico on the stand).** Stop the supervisor first
(`slay sg-supervisor`): the benchmark starts its own `sg-controld` on
`/dev/ser1`. Car **on the stand, wheels in the air, E-stop pressed** is
enough: the loop timing does not depend on motor power. (`run_matrix.sh`
runs the bench profile without `--vehicle`, which commands one wheel at
60 rpm; with the E-stop pressed nothing moves.) **[Pi, root]**
```sh
cd /home/qnxuser/stormguard
sh run_matrix.sh 20      # ≈ 100 min
```

**Collect and summarise. [Git Bash]**
```sh
SG_SSH_OPTS="-o MACs=hmac-sha2-256" scripts/hw/collect_pi_results.sh qnxpi.local
```
`report.py` writes `summary.md` (the table below), `summary.json` and
**`summary.csv`** (one row per configuration and metric: n, p50, p95, p99,
max, deadline misses). Statistics are nearest-rank with **no outlier
removal**; max is the true maximum.

| Config | Cycles | Wake latency p50 / p95 / p99 / max (µs) | Jitter p50 / p99 / max (µs) | Exec p99 (µs) | Deadline misses |
|---|---:|---:|---:|---:|---:|
| fifo40_idle | | | | | |
| fifo40_load | | | | | |
| other_idle | | | | | |
| other_load | | | | | |
| fifo20_load | | | | | |

**Pass (AC-12):** FIFO 40 shows **0 deadline misses** idle and under load
over 60,000 cycles each. Expected (a hypothesis until measured): FIFO 40
is unaffected by the load, OTHER and FIFO 20 under load are not.

**Repeatability:** run the matrix **twice** on different days (or after a
reboot). Report both runs side by side; if the p99 differs by more than
2×, say so and investigate before quoting either.

## 3. Sensor-to-actuator latency

Three measurements, from inside to outside:

| Measure | Tool | What it includes |
|---|---|---|
| **sensor → decision** (frame received → control output) and **decision → UART write** | `/dev/stormguard/timing`, telemetry `sensor_to_decision_p99_us`, `decision_to_tx_p99_us` (`telemetry_log.py`) | QNX side only |
| **link round trip** (command sent → Pico echoes its sequence number) | telemetry `link_rtt_p50_us`, `link_rtt_p99_us` | UART both ways + Pico loop |
| **E-stop sense → QNX E-STOP decision** | `sgframes.py latency run.sglog events.csv` | PC817 → Pico frame → UART → QNX supervisor (± one 20 ms frame) |
| **command → wheel motion** (physical) | slow-motion video: console demand change vs tyre mark moving | everything, including motor inertia |

**Procedure (BENCH):** 10-minute run on the stand (`start_stormguard.sh --stand`, ARM, Line following) at 60 rpm with
`telemetry_log.py`; take the last row's p50/p99 values. For E-stop: 10
presses (T8 method). For the physical measure: 5 trials at 240 fps
(4.2 ms per frame).

Report median and max over trials, with n.

## 4. Watchdog response time

| Watchdog | Trigger | Measure | Expected (design) |
|---|---|---|---|
| Pico command watchdog | `slay -s KILL sg-controld` (or `-s STOP`) | video frames from the kill (terminal visible in the shot, or a clap) to the tyre stopping; or the `.sglog` before the gap | ≤ 200 ms + ramp (AC-3) |
| Supervisor hang detection | `slay -s STOP sg-controld` | `cat /dev/stormguard/processes` (hang count; detection time in `/tmp/stormguard.log` timestamps) | ~250 ms (VM: detected after 294 ms) |
| RP2350 hardware watchdog | `H` over the Pico's USB | video: send moment (screen in shot) to wheels stopping | ≈ 250 ms (AC-4) |
| Link-loss detection | Diagnostics "Drop link for 2 s" | telemetry `link_last_loss_detect_ms` | ≤ 150 ms |

**Repeatability:** **10 trials each**, write every trial in the trial log
(`trial` column 1–10), report median, max and n. A single trial is an
anecdote, not a result.

**Video timing method:** phone on a tripod, 240 fps slow motion, both the
trigger (screen or hand) and a tape flag on the tyre in frame. Count frames
between trigger and the flag stopping, × 4.17 ms. Uncertainty ±2 frames
(±8 ms): state it.

## 5. Communication failure and recovery

| Fault | Detection metric | Recovery metric |
|---|---|---|
| Injected link drop (2 s) | `link_last_loss_detect_ms` | time from the drop's end to the mode leaving SAFE STOP (events.csv) |
| UART wire pulled 2 s | event `link` lost | event restored + ladder back to NORMAL (the car stays STOPPED until ARM) |
| RWU unplugged 15 s | channel stale events (2 s wetness, 3 s others) | `rwu_alive` back to 1, channels `ok` |
| Telemetry client dropped | none needed: control continues | console reconnect time |

10 trials each for the injected drop (it is repeatable from the console),
5 for the others.

## 6. Predictive vs reactive (AC-13)

The simulation result is in `benchmarks/policy_comparison.md` (SIM). The
hardware run uses the same chilled-tile procedure twice:

1. Chill the tile to the same temperature both times (same freezer time,
   check the DS18B20 reading before misting).
2. Car on the stand with `--stand`, ARM, Line following at 100 rpm (BENCH) or on the track (TRACK).
3. **Run A:** start `sg-controld` with `--envelope predictive` (the
   default), mist the tile, record 3 minutes.
4. Re-chill. **Run B:** `--envelope reactive`, same misting, record.
5. `telemetry.csv` from each: wheel speed (`left_rpm`, `right_rpm`), the
   cap, the hazard class and `freeze_observed` over time.

**Compare:** (a) time from misting to the first cap reduction, (b) the time
between the first cap reduction and `freeze_observed` (predictive should
act before the freeze is observed; reactive only after), (c) mean speed
before the freeze. Report both runs, label BENCH or TRACK, n = 1 each
unless you repeat (state n). **Do not** compute the simulation's
"overspeed exposure" for hardware: it needs the true safe speed, which only
the simulator knows.

## 7. Sensor accuracy and calibration

| Sensor | Reference | Procedure | Report |
|---|---|---|---|
| DS18B20 | melting ice = 0.0 °C | `docs/CALIBRATION.md` §1 | offset (°C) |
| DS18B20 lag on the tile | step into the freezer | `docs/CALIBRATION.md` §1b | τ (s), feeds `contact_lag_tau_s` |
| BME280 air T / RH | room thermometer; breath test | T1 | difference |
| Film probe | dry / continuous film | T17 R3 | `--wet-raw` values |
| Line sensors | white / tape | T5 | white/black per channel, span |
| Encoders | 10 hand turns | T6b | counts per turn |
| Wheel diameter, track | ruler | T6 | mm |
| ToF | tape measure, 0.2–1.5 m | T7 | error per distance |
| Speed estimate | 2 m measured on the floor, stopwatch or video | TRACK | odometer vs real distance |

## 8. Repeatability and the trial log

* Use [`test_log_template.csv`](test_log_template.csv) for every trial:
  one row per trial, with `platform` = the label from §1 and
  `evidence_file` = the recording, CSV or video name.
* Minimum n: timing matrix 2 runs; watchdogs 10; E-stop 10; obstacle stops
  5 per envelope setting; laps 5; A/B 1 + 1 (state it).
* Keep failed trials in the log with the reason. Remove nothing.
* Commit `benchmarks/results/…` with the raw CSVs, not just summaries.

## 9. What to put in `docs/BENCHMARKS.md`

For each result: label, date, commit, command, n, the table, and one
sentence on what it does **not** show (e.g. "BENCH: wheels in the air, no
load torque"). Keep the existing VM section; add Pi sections above it.
