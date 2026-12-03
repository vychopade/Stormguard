# QNX 8.0 runtime

**Status (2026-12-03):** the QNX sources are written and type-check on Linux
against stub headers (`scripts/check_qnx_syntax.sh`). They have **not** yet
been compiled with QNX SDP 8.0 or run on a Pi. That is the next milestone in
`PROJECT_PLAN.md`. Nothing below reports a QNX measurement.

| | |
|---|---|
| QNX version | QNX Software Development Platform 8.0 (QNX OS 8.0), via the free QNX Everywhere non-commercial licence |
| Target | Raspberry Pi 5 (aarch64le); Pi 4 also supported by the QSTI image |
| Toolchain | `qcc`/`q++ -Vgcc_ntoaarch64le` via `qnx/cmake/qnx-aarch64le.cmake` |
| Board image | QNX Everywhere quick start target image (QSTI) for Raspberry Pi |

## Processes

```
           ┌─────────────── QNX 8.0 on Raspberry Pi ───────────────┐
 /dev/ser1 │  sg-controld                         sg-telemetryd    │  TCP :7600
 ◄────────►│   rx thread      FIFO 42  ─┐          (normal prio)   │◄──────────► dashboard bridge
  Pico 2   │   control thread FIFO 40  ─┼─ ControlCore              │  NDJSON      (laptop)
           │   server thread  (inherits client prio)  ◄─MsgSend────│
           │   recorder thread (low)    │                           │
           └────────────────────────────┴───────────────────────────┘
```

* **sg-controld** holds the whole safety decision: estimator, hazard engine,
  supervisor and speed controller (`core/`, the same code the tests and the
  simulator run). It has no network socket.
* **sg-telemetryd** asks for snapshots over QNX message passing and serves
  NDJSON on TCP. Because it is a separate process, a dashboard, a network
  stall or a bug in the JSON code cannot block or crash the control loop.
  It forwards operator command lines to sg-controld, which accepts only
  `set_demand`, `forecast`, `reset_timing` and `inject_link_drop`. The
  bridge applies its own allowlist before that.
* **sg-load** is the benchmark's CPU load generator.

## QNX features and why each is used

| Feature | Where | Why it matters here |
|---|---|---|
| `timer_create` + `SIGEV_PULSE` to a private channel; `MsgReceivePulse` | `controld` control thread | A periodic release on an absolute, aligned 20 ms grid (`TIMER_ABSTIME`). Pulses queue, so a late cycle is visible as latency, not silently merged. Release, wake, decision and transmit times are recorded for every cycle. |
| `SCHED_FIFO` priorities (rx 42 > control 40) | `controld` | The receive path preempts the controller, so fresh sensor frames are never stuck behind computation. Both preempt anything at lower priority. The benchmark shows what happens when this is configured wrongly. |
| Priority-inheritance mutex (`PTHREAD_PRIO_INHERIT`) | state shared by the rx, control and server threads | A low-priority holder is boosted, so the control thread cannot be blocked indefinitely by priority inversion. |
| `name_attach` / `MsgSend` / `MsgReceive` / `MsgReply` | `controld` server ↔ `telemetryd` | Synchronous message passing. The server thread runs at the client's priority, so telemetry requests do not steal time from control. Fixed-size, trivially copyable messages (`qnx/common/sg_ipc.hpp`, with static_asserts). |
| Process isolation | `controld` vs `telemetryd` | If telemetryd crashes, `MsgSend` fails cleanly on its side. Control is unaffected. The demo kills telemetryd live to show this. |
| `TraceEvent(_NTO_TRACE_INSERTUSRSTREVENT)` | `controld --trace` | Cycle start/end markers visible in a kernel trace (`tracelogger` + System Profiler), to show scheduling on the real system. |
| Resource manager UART driver (`devc-serpl011-rpi5`) | system | `write()` to `/dev/ser1` is itself a message to the driver, served at the caller's priority. |

## Bringing up the Pi 5 UART

From the Pi 5 serial notes collected during research, using the UART0 pins
GPIO14/15:

```sh
msix-rp1 -m set 25l
gpio-rp1 set 14,15 a4
devc-serpl011-rpi5 -b115200 -v -c50000000 -e -F -u1 0x1f00030000,185
# -> /dev/ser1
```

The fallback is USB CDC-ACM with `devc-serusb`, which gives `/dev/serusb1`.
The Pico firmware currently uses its hardware UART, so this would also need
the firmware switched to `Serial` (USB). On a **Pi 4**, UART0 uses
`devc-serpl011` at `0xfe201000`. Check the exact options against the QSTI
image's own startup scripts before relying on them.

## Build

```sh
source ~/qnx800/qnxsdp-env.sh
scripts/build_qnx.sh
# build-qnx/qnx/sg-controld, sg-telemetryd, sg-load, and build-qnx/tests/sg_tests
```

Copy them to the target (for example `scp` to `/data/stormguard/bin`).

## Run on the target

```sh
cd /data/stormguard
bin/sg_tests                                   # unit tests, natively on QNX
bin/sg-controld -d /dev/ser1 --record runs/$(date +%H%M).sglog &
bin/sg-telemetryd --port 7600 &
```

On the laptop:

```sh
cd dashboard && npm run build
node bridge/server.mjs --runtime <pi-ip>:7600 --lat 53.55 --lon -113.49
# open http://localhost:8080
```

## Scheduling benchmark

`scripts/bench/run_matrix.sh` runs on the target. It runs five
configurations for 20 minutes each: FIFO 40 idle, FIFO 40 under load,
OTHER idle, OTHER under load, and FIFO 20 under load. The load is four
`sg-load` threads at FIFO 30. Each run writes a CSV with one row per cycle.
`scripts/bench/report.py` turns the CSVs into median, p95, p99, max and
deadline-miss counts. The results go in `benchmarks/results/` and
`docs/BENCHMARKS.md`, with the uname, command line and date of each run.

Expected result, which is **a hypothesis until measured**: FIFO 40 is
unaffected by the load. FIFO 20 and OTHER under load show large wake
latencies and deadline misses. That is exactly the misconfiguration the
supervisor's link and deadline monitoring has to catch.

## Fault injection on the real system

| Fault | How | Expected response |
|---|---|---|
| Unplug a sensor | physically | Channel `stale` or `missing` → confidence drops → Degraded |
| Kill `sg-telemetryd` | `slay sg-telemetryd` | Dashboard shows runtime disconnected; control continues; lamps keep showing the mode |
| Kill `sg-controld` | `slay sg-controld` | After 200 ms without commands the Pico failsafe ramps the motor to zero (≤ 250 ms more); red lamp flashes |
| Link drop | Diagnostics → "Drop link for 2 s" (`inject_link_drop`) | Link loss detected within 150 ms → Safe stop; logged as injected |
| UART unplugged | physically | Same as link drop, plus the Pico failsafe |
| E-stop | press | Motor power cut in hardware; QNX latches E-STOP |
| CPU overload | `sg-load` at FIFO 30 vs control at FIFO 40 / 20 | See the benchmark |
