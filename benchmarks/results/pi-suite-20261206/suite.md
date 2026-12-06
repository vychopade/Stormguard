# StormGuard QNX suite: pi-suite-20261206 (UNLABELLED)

Target: `QNX qnxpi 8.0.0 2026/06/05-16:21:14EDT RaspberryPi5 aarch64le`, run 2026-09-02T00:26:29Z, 2 min per scheduling configuration.
Every number below is **UNLABELLED**. VM timing is the hypervisor's, not a Raspberry Pi's.

## Scheduling (wake latency = release instant to control thread running)

| Config | Cycles | Wake p50 / p99 / max (µs) | Jitter p99 / max (µs) | Exec p99 (µs) | Deadline misses |
|---|---:|---:|---:|---:|---:|
| fifo20_load | 6000 | 6.6 / 10.8 / 36.9 | 5.4 / 28.9 | 7.9 | 0 |
| fifo40_idle | 6000 | 5.9 / 8.9 / 32.4 | 3.3 / 25.5 | 7.9 | 0 |
| fifo40_load | 6000 | 6.6 / 9.6 / 30.9 | 3.8 / 20.8 | 7.9 | 0 |
| fifo40_load_pinned | 6000 | 5.8 / 15.1 / 26.5 | 10.3 / 18.1 | 7.4 | 0 |
| other_idle | 5999 | 6.3 / 9.7 / 43.4 | 4.0 / 36.3 | 8.1 | 0 |
| other_load | 6000 | 19.2 / 70.5 / 929 | 58.3 / 910 | 7.9 | 0 |
| other_load_isolated | 5999 | 5.5 / 16.6 / 3026 | 17.8 / 3018 | 15.2 | 0 |

## Message passing (sg-ipcbench round trips, µs)

| Run | Request | n | p50 | p99 | max |
|---|---|---:|---:|---:|---:|
| idle | ping | 20000 | 2.59 | 4.85 | 10.83 |
| idle | snapshot | 20000 | 73.28 | 82.89 | 89.85 |
| load | ping | 20000 | 2.54 | 4.96 | 18.76 |
| load | snapshot | 20000 | 73.30 | 84.50 | 98.22 |

## Fault injection

| Test | Metric | Value | Note |
|---|---|---:|---|
| baseline | cycles | 500 count | 10 s, 50 Hz expected ~500 |
| baseline | deadline_misses | 0 count |  |
| baseline | skipped_slots | 0 count |  |
| baseline | wake_latency_p50 | 6 us |  |
| baseline | wake_latency_p99 | 10 us |  |
| baseline | wake_latency_max | 28 us |  |
| baseline | exec_p99 | 24 us | one control cycle |
| baseline | cpu_p99 | 30 us | thread CPU time per cycle |
| baseline | process_cpu_pct | 0.3 pct | all sg-controld threads |
| stale_weather | detect_ms | 2014 ms | inject -> 'weather data lost' (threshold 2 s after the last frame) |
| stale_weather | restored_after_drop_ms | 14 ms | end of the 5 s drop -> 'weather data received' |
| stale_weather | cap_rpm_before | 110 rpm |  |
| stale_weather | cap_rpm_during | 105 rpm | must not be higher than before |
| stale_weather | envelope_not_relaxed | 1 bool | cap during <= cap before |
| stale_weather | uncertainty_penalty_during | 0.1 ratio |  |
| stale_weather | control_continued | 1 bool | link alive, loop running while weather is stale |
| comm_loss | was_driving | 1 bool | AUTO and armed before the fault (comm_arm.txt if 0) |
| comm_loss | detect_ms | 149 ms | inject -> 'Sensor link lost' (link timeout 150 ms) |
| comm_loss | safe_stop_ms | 149 ms | inject -> mode safe_stop |
| comm_loss | latch_ms | 149 ms | inject -> stopped and disarmed (latched) |
| comm_loss | link_restored_ms | 1029 ms | inject -> link restored (drop lasts 1000 ms) |
| comm_loss | stays_stopped | 1 bool | latched: STOPPED and disarmed after the link came back |
| cpu_saturation | cycles | 1001 count | 20 s under load |
| cpu_saturation | deadline_misses | 0 count | control FIFO 40 above the load |
| cpu_saturation | skipped_slots | 0 count |  |
| cpu_saturation | wake_latency_p50 | 5 us |  |
| cpu_saturation | wake_latency_p99 | 9 us |  |
| cpu_saturation | wake_latency_max | 39 us |  |
| cpu_saturation | exec_p99 | 21 us |  |

## Kernel trace

Missing (no trace/trace_summary.txt).
