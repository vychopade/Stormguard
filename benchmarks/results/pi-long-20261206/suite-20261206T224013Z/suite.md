# StormGuard QNX suite: suite-20261206T224013Z (UNLABELLED)

Target: `QNX qnxpi 8.0.0 2026/06/05-16:21:14EDT RaspberryPi5 aarch64le`, run 2026-12-06T22:40:13Z, 20 min per scheduling configuration.
Every number below is **UNLABELLED**. VM timing is the hypervisor's, not a Raspberry Pi's.

## Scheduling (wake latency = release instant to control thread running)

| Config | Cycles | Wake p50 / p99 / max (µs) | Jitter p99 / max (µs) | Exec p99 (µs) | Deadline misses |
|---|---:|---:|---:|---:|---:|
| fifo20_load | 60000 | 9.7 / 13.0 / 51.5 | 4.8 / 39.0 | 7.9 | 0 |
| fifo40_idle | 60000 | 9.6 / 12.1 / 59.4 | 4.4 / 40.2 | 7.8 | 0 |
| fifo40_load | 60000 | 10.1 / 12.8 / 34.1 | 4.9 / 20.5 | 7.9 | 0 |
| fifo40_load_pinned | 60000 | 12.5 / 36.3 / 65.0 | 27.0 / 44.2 | 7.5 | 0 |
| other_idle | 60000 | 10.8 / 14.0 / 56.7 | 5.4 / 43.6 | 7.8 | 0 |
| other_load | 60000 | 919 / 923 / 966 | 7.0 / 34.8 | 8.2 | 0 |
| other_load_isolated | 60000 | 17.1 / 35.2 / 1763 | 22.9 / 1751 | 14.2 | 0 |

## Message passing (sg-ipcbench round trips, µs)

| Run | Request | n | p50 | p99 | max |
|---|---|---:|---:|---:|---:|
| idle | ping | 20000 | 2.57 | 4.65 | 16.31 |
| idle | snapshot | 20000 | 57.04 | 67.91 | 80.15 |
| load | ping | 20000 | 2.54 | 4.61 | 15.85 |
| load | snapshot | 20000 | 57.05 | 70.11 | 83.07 |

## Fault injection

| Test | Metric | Value | Note |
|---|---|---:|---|
| baseline | cycles | 501 count | 10 s, 50 Hz expected ~500 |
| baseline | deadline_misses | 0 count |  |
| baseline | skipped_slots | 0 count |  |
| baseline | wake_latency_p50 | 9 us |  |
| baseline | wake_latency_p99 | 11 us |  |
| baseline | wake_latency_max | 19 us |  |
| baseline | exec_p99 | 12 us | one control cycle |
| baseline | cpu_p99 | 18 us | thread CPU time per cycle |
| baseline | process_cpu_pct | 0.4 pct | all sg-controld threads |
| stale_weather | detect_ms | 1912 ms | inject -> 'weather data lost' (threshold 2 s after the last frame) |
| stale_weather | restored_after_drop_ms | 32 ms | end of the 5 s drop -> 'weather data received' |
| stale_weather | cap_rpm_before | 110 rpm |  |
| stale_weather | cap_rpm_during | 83.0 rpm | must not be higher than before |
| stale_weather | envelope_not_relaxed | 1 bool | cap during <= cap before |
| stale_weather | uncertainty_penalty_during | 0.5 ratio |  |
| stale_weather | control_continued | 1 bool | link alive, loop running while weather is stale |
| comm_loss | was_driving | 1 bool | AUTO and armed before the fault (comm_arm.txt if 0) |
| comm_loss | detect_ms | 147 ms | inject -> 'Sensor link lost' (link timeout 150 ms) |
| comm_loss | safe_stop_ms | 147 ms | inject -> mode safe_stop |
| comm_loss | latch_ms | 147 ms | inject -> stopped and disarmed (latched) |
| comm_loss | link_restored_ms | 1027 ms | inject -> link restored (drop lasts 1000 ms) |
| comm_loss | stays_stopped | 1 bool | latched: STOPPED and disarmed after the link came back |
| cpu_saturation | cycles | 1001 count | 20 s under load |
| cpu_saturation | deadline_misses | 0 count | control FIFO 40 above the load |
| cpu_saturation | skipped_slots | 0 count |  |
| cpu_saturation | wake_latency_p50 | 9 us |  |
| cpu_saturation | wake_latency_p99 | 12 us |  |
| cpu_saturation | wake_latency_max | 15 us |  |
| cpu_saturation | exec_p99 | 92 us |  |
| telemetry_crash | detect_ms | 17 ms | kill -> supervisor reaps it (20 ms tick) |
| telemetry_crash | restart_ms | 17 ms | kill -> new process spawned |
| telemetry_crash | control_pid_unchanged | 1 bool | sg-controld kept running |
| telemetry_crash | control_deadline_misses | 0 count | control loop during the 3 s around the crash |
| telemetry_crash | control_wake_latency_max | 16 us |  |
| devd_crash | restart_ms | 5 ms | kill -> new resource manager spawned |
| devd_crash | dev_back | 1 bool | /dev/stormguard/state readable again |
| controld_hang | detect_ms | 261 ms | SIGSTOP -> supervisor sees no heartbeat (limit 250 ms) |
| controld_hang | restart_ms | 281 ms | SIGSTOP -> new sg-controld spawned |
| controld_hang | first_cycle_ms | 314 ms | SIGSTOP -> first control cycle of the new process |
| controld_hang | recovery_ms | 53 ms | detected -> first control cycle (supervisor) |
| controld_hang | safe_state_after | 1 bool | new controller STOPPED and disarmed |
| controld_crash | detect_ms | 17 ms | kill -> supervisor reaps it (20 ms tick) |
| controld_crash | restart_ms | 17 ms | kill -> new sg-controld spawned |
| controld_crash | first_cycle_ms | 50 ms | kill -> first control cycle of the new process |
| controld_crash | recovery_ms | 33 ms | detected -> first control cycle (supervisor) |
| controld_crash | safe_state_after | 1 bool | new controller STOPPED and disarmed |

## Kernel trace

- date: 2026-12-07T01:02:24Z
- uname: QNX qnxpi 8.0.0 2026/06/05-16:21:14EDT RaspberryPi5 aarch64le
- seconds: 10 (load from 5 s)
- cycles_in_csv: 600
