# Benchmarks

Every number in this project's documentation that describes QNX timing
comes from this page, and this page only contains measured runs. Raspberry
Pi 5 runs so far are **PI-SIMCAR** (the car's Pi under QNX 8.0, car simulated
on a pty); the QNX VM runs further down measure a hypervisor, not the Pi.
No BENCH run (real Pico on the UART) yet.

## Method

* **Platform:** Raspberry Pi 5 with QNX 8.0 (QSTI image); `uname -a` is
  recorded per run.
* **Workload:** `sg-controld` with the Pico 2 attached and streaming at
  50 Hz, demand 60 rpm.
* **Matrix:** `scripts/bench/run_matrix.sh` runs five configurations for
  20 minutes each (60,000 cycles):

  | Config | Control thread | Competing load |
  |---|---|---|
  | `fifo40_idle` | FIFO 40 | none |
  | `fifo40_load` | FIFO 40 | 4 × FIFO 30 |
  | `other_idle` | SCHED_OTHER | none |
  | `other_load` | SCHED_OTHER | 4 × FIFO 30 |
  | `fifo20_load` | FIFO 20 | 4 × FIFO 30 |
* **Metrics** per cycle, from `CLOCK_MONOTONIC`:
  * wake latency: timer release → thread running;
  * period jitter: |Δwake − 20 ms|;
  * execution time;
  * decision → UART write;
  * deadline misses: release → transmit over 5 ms.
* **Statistics:** n, median, p95, p99 and max, using nearest rank and
  computed by `scripts/bench/report.py`. No outliers are removed.

## Results

### Raspberry Pi 5

**Run 3, 20 minutes per configuration (PI-SIMCAR, 2026-12-06 22:40 to
2026-12-07 01:02 UTC).** Same Pi, image, load and binaries as runs 1 and 2 (scripts from main 6bb5885);
`SG_CPU=3 SG_LOAD_CPUS=0,1,2 sh bench_suite.sh 20`
(`benchmarks/results/pi-long-20261206/suite-20261206T224013Z/`, summary in
`suite.md`; `trace.kev` is not committed). 60 000 cycles per configuration:

| Config | Wake latency p50 / p99 / max (µs) | Period jitter p50 / p99 / max (µs) | Exec p99 (µs) | Deadline misses |
|---|---:|---:|---:|---:|
| FIFO 40, idle | 9.6 / 12.1 / 59.4 | 0.9 / 4.4 / 40.2 | 7.8 | 0 |
| FIFO 40, load | 10.1 / 12.8 / 34.1 | 1.0 / 4.9 / 20.5 | 7.9 | 0 |
| FIFO 40, load, control on CPU 3, load on 0–2 | 12.5 / 36.3 / 65.0 | 6.4 / 27.0 / 44.2 | 7.5 | 0 |
| OTHER, idle | 10.8 / 14.0 / 56.7 | 1.0 / 5.4 / 43.6 | 7.8 | 0 |
| OTHER, load | 919 / 923 / 966 | 1.3 / 7.0 / 34.8 | 8.2 | 0 |
| OTHER, load on other CPUs | 17.1 / 35.2 / 1763 | 4.4 / 22.9 / 1751 | 14.2 | 0 |
| FIFO 20, load | 9.7 / 13.0 / 51.5 | 1.0 / 4.8 / 39.0 | 7.9 | 0 |

0 deadline misses in 420 000 cycles. Under load, SCHED_OTHER waits for the
load threads' 100 µs gap every millisecond (wake p50 919 µs); FIFO 40 and
FIFO 20 do not. Pinning the control thread to CPU 3 gave a higher p99 than
letting it run on any core, as in run 2; the cause has not been looked at.
MsgSend (`ipc/`, 20 000 each): ping p99 4.65 µs idle, 4.61 µs under load;
2008-byte snapshot p99 67.9 / 70.1 µs; 0 errors. Faults (`faults/faults.csv`):
link loss latched in 147 ms (timeout 150 ms), stale weather detected in
1.9 s with the cap lowered (110 → 83 rpm), controller crash to first new
cycle 50 ms, hang detected in 261 ms (limit 250 ms) and first new cycle at
314 ms, telemetry restart 17 ms, devd restart 5 ms; restarted controllers
came up stopped and disarmed. CPU saturation (20 s): 0 misses, wake p99 12 µs.

**Not completed:** a 5-minute-per-configuration stress run with the load
never pausing (`SG_LOAD_IDLE_US=0`) started right after; the Pi stopped
answering on the network during its first configuration (FIFO 40, *no*
load), wrote no CSV, and needed a power cycle. Cause unknown; it was not in
the load part of the run. Not retried yet.

**Runs 1 and 2, 2 minutes per configuration (PI-SIMCAR, 2026-12-06).** The car's Raspberry Pi 5 **4 GB** (4 × Cortex-A76,
1.5 GHz) with QNX 8.0 QSTI 20260902, binaries from main 37a36b3, car simulated
by `sg-simlink` on a pty (no Pico, no physical I/O). 120 s per configuration
(6000 cycles at 50 Hz); load is `sg-load`, 4 threads at FIFO 30. No BENCH run yet.

Run 2 (`bench_suite.sh 2`, `benchmarks/results/pi-suite-20261206/`, summary in
`suite.md`):

| Config | Wake latency p50 / p99 / max (µs) | Period jitter p50 / p99 / max (µs) | Exec p99 (µs) | Deadline misses |
|---|---:|---:|---:|---:|
| FIFO 40, idle | 5.9 / 8.9 / 32.4 | 0.6 / 3.3 / 25.5 | 7.9 | 0 |
| FIFO 40, load | 6.6 / 9.6 / 30.9 | 0.7 / 3.8 / 20.8 | 7.9 | 0 |
| FIFO 40, load, control on CPU 3, load on 0–2 | 5.8 / 15.1 / 26.5 | 0.9 / 10.3 / 18.1 | 7.4 | 0 |
| OTHER, idle | 6.3 / 9.7 / 43.4 | 0.6 / 4.0 / 36.3 | 8.1 | 0 |
| OTHER, load | 19.2 / 70.5 / 929 | 2.7 / 58.3 / 910 | 7.9 | 0 |
| OTHER, load on other CPUs | 5.5 / 16.6 / 3026 | 1.4 / 17.8 / 3018 | 15.2 | 0 |
| FIFO 20, load | 6.6 / 10.8 / 36.9 | 0.7 / 5.4 / 28.9 | 7.9 | 0 |

Run 1 (`vm_bench.sh 2`, `benchmarks/results/pi-simcar-1-20261206/`): five
configurations, 0 deadline misses in each; FIFO 40 wake latency p99 9.1 µs
idle, 8.6 µs under load; OTHER under load p50 913 µs.

The load threads spin 900 µs and sleep 100 µs (`run_matrix.sh`), so each
core has a short gap every millisecond; that is why FIFO 20 under the load
still met every deadline (wake p99 10.8 µs). These finite runs show typical
and tail latency; they do not prove a worst case. MsgSend round trips
(`ipc/`): ping p99 4.9 µs, 2008-byte snapshot p99 83 µs, 0 errors in 40 000.
Faults (`benchmarks/results/pi-faults-20261206/faults.csv`): link loss latched
in 137 ms, controller crash to first new cycle 35 ms, hang detected in 249 ms.

### QNX 8.0 x86_64 VM, hardening build, 2026-12-04 (not a Pi)

Same VM, vehicle profile against `sg-simlink`, after the hardening pass
(main d1d44aa). Transcript: `benchmarks/results/qnx-vm-hardening-2026-12-04.txt`.

**Message passing** (`sg-ipcbench --n 10000`, `sg-controld` running), µs:

| Request | Mean | Median | p95 | p99 | Max |
|---|---:|---:|---:|---:|---:|
| Ping (empty `MsgSend` round trip) | 14.56 | 12.68 | 23.88 | 55.98 | 825.91 |
| GetSnapshot (full state copy) | 56.73 | 52.01 | 80.80 | 140.74 | 293.31 |

The VM reports a 1 ms clock resolution, but its `CLOCK_MONOTONIC`
readings are finer than that, so the sub-millisecond values are kept with
that caveat.

**Control-thread CPU per cycle** (`CLOCK_THREAD_CPUTIME_ID`, 60 s,
3,040 cycles): median 22, p95 32, p99 59, max 145 µs; process CPU 0.54 %;
0 skipped slots and 0 deadline misses in that run.

**Deadline misses in the VM are not reliable.** Four further 20 s runs gave
455, 693, 0 and 979 misses out of about 990 cycles, while the work per cycle
stayed near 20 µs. The per-cycle logs show two causes. In one run, the
timer's wake-up offset stepped in whole milliseconds (about 0.07 → 1 → 2 →
6 ms after the slot) and stayed there. The loop still ran every 20 ms, but
past the 5 ms deadline every cycle counted as a miss. In another run the VM
did not get enough CPU time. A guess, not tested: the guest's clock and
timer drift apart. The same idle offset appeared in the earlier VM matrix
below. Only the Pi can settle this. Check there for the same millisecond
steps.

### QNX 8.0 x86_64 VM, 2026-12-04 (not a Pi)

* **Platform:** SDP 8.0 x86_64 image from `mkqnximage --type=vbox`,
  VirtualBox 7.2.22 on the owner's Windows 11 PC, 2 vCPU, 1 GB.
  `QNX stormguard-vm 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64`.
* **Workload:** bench profile, demand 60 rpm, against `sg-simlink` (the
  simulated car behind a pty at FIFO 50) instead of the Pico:
  `scripts/qnx/vm_bench.sh 2`, i.e. the same five configurations for
  **2 minutes each** (about 6,000 cycles), one run.
* **Data:** `benchmarks/results/qnx-vm-2026-12-04-run2/` (CSV per cycle,
  `summary.md`). Times in µs.

| Config | Cycles | Wake latency p50 / p99 / max | Period jitter p50 / p99 / max | Exec p99 | Deadline misses |
|---|---:|---:|---:|---:|---:|
| fifo40_idle | 5962 | 3992 / 17312 / 19889 | 31.9 / 9974 / 41396 | 53.6 | 2505 |
| fifo40_load | 5999 | 214 / 285 / 1439 | 9.8 / 75.6 / 1228 | 14.2 | 0 |
| other_idle | 6000 | 262 / 1044 / 1622 | 16.9 / 816 / 1359 | 23.0 | 0 |
| other_load | 5992 | 1156 / 6186 / 17167 | 11.7 / 8005 / 90014 | 990 | 252 |
| fifo20_load | 5992 | 1174 / 4204 / 18196 | 13.7 / 4025 / 27011 | 1000 | 302 |

What this does and does not show:

* **Under load, priorities behave as designed.** FIFO 40 above four FIFO 30
  hogs kept a 285 µs p99 wake latency and missed no deadline; the same load
  over SCHED_OTHER or FIFO 20 caused 252 and 302 misses and stalls up to
  18 ms. This is the expected shape from the Method section, measured once
  in a VM.
* **Idle runs in this VM are not trustworthy.** `fifo40_idle` was bad in
  both matrix runs, and a separate order check (60 s each: FIFO 40, OTHER,
  FIFO 40) gave wake latency p50 of 16.3 ms, 17.3 ms and 0.3 ms. The period
  jitter p50 stayed near 23 µs, so the loop still ran every 20 ms but with a
  large, run-to-run-varying offset from the timer grid. The likely cause is
  VirtualBox's timer delivery to an idle guest (busy vCPUs fix it), but that
  is not proven; if the Pi shows the same idle offset, look at QNX timer
  tolerance and the clock period first.
* **Bug found and fixed by the first run** (`qnx-vm-2026-12-04-run1/`,
  summary only): after a stall, queued timer pulses were each run as a
  cycle, pushing the release grid up to ~260 ms ahead of real time
  (negative wake latency). `sg-controld` now drops pulses that arrive before
  their release time; run 2 dropped 17, 0, 0, 7 and 7 of them.
* The `sg-simlink` thread itself woke more than 2 ms late 6,435 times in
  614 s at FIFO 50, which is another sign of coarse timer delivery in this
  VM.
