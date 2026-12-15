# Live timing on the car, filming session (TRACK, 2026-12-14)

Source: `terminal.png`, the owner's screen recording of the Pi shell at
about 23:00 MT on 2026-12-14 (Mountain time), sg-controld up 4439 s on the
real car: Pi 5 (4 GB) under QNX 8.0, car Pico 2 on /dev/ser1, line-sensor
calibration from `car.args`, driven on and off in Manual and Line following
during filming. No competing CPU load (sg-load not running). Values copied
from `cat /dev/stormguard/timing`:

| Field | Value |
|---|---|
| cycles | 221,964 (50 Hz, about 74 min) |
| deadline_misses | 0 (deadline 5,000 us) |
| skipped_slots / timer_rephases | 0 / 0 |
| wake_latency_us | p50 5, p99 9, max 56 |
| period_error_us | p50 1, p99 4, max 51 |
| exec_us | p50 14, p99 19, max 99 |
| decision_to_tx_us | p50 29, p99 31, max 76 |
| cpu_us | p50 16, p99 21, max 98 |
| process_cpu_pct | 0.4 |

`sensor_to_decision_us` (p50 10,399, p99 13,578) is the age of the newest
car frame when the cycle starts; frames arrive every 20 ms, so it is
dominated by the frame period, not by processing.

Also in the capture: `uname -a` = `QNX qnxpi 8.0.0 ... RaspberryPi5
aarch64le`; `pidin` shows sg-controld rx thread 42f and control thread 40f;
all processes run as uid 1000 with 0 restarts.
