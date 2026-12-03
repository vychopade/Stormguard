# Benchmarks

**No results yet.** Every number in this project's documentation that
describes QNX timing will come from this page, and this page will only
contain measured runs.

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

_To be filled from `benchmarks/results/summary.md` after the on-target run._
