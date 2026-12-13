# QNX 8.0 runtime

**Status (2026-12-04):** `sg-controld`, `sg-telemetryd`, `sg-load` and the
on-target `sg_tests` now **compile and link with QNX SDP 8.0** (q++
`-Vgcc_ntoaarch64le`, gcc 12.2.0, aarch64le, Release, full warning set with
`-Werror`, zero warnings) on a Windows 11 PC via
`scripts/qnx/build_direct.sh`, and the same day with CMake 4.5.1 + Ninja
(`build-qnx/`, `-O3`). They have **not** been run on a Pi. Nothing below
reports a QNX measurement.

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
 TCP :7601 │   rwu thread (low, --vehicle)                          │
 ◄─────────│  Roadside Weather Unit frames forwarded by the bridge  │
           └────────────────────────────┴───────────────────────────┘
```

* **sg-controld** holds the whole safety decision: estimator, hazard engine,
  supervisor and speed controller (`core/`, the same code the tests and the
  simulator run). Its only network socket is the `--vehicle` RWU listener
  on TCP 7601, served by a SCHED_OTHER thread below every control thread.
  That socket carries the same CRC-checked binary frames as the UART, only
  frames flagged as RWU frames are accepted, and a silent or disconnected
  RWU only makes the envelope more conservative (stale after 2 s). It is
  not authenticated: run the car on a private network or an Ethernet
  tether.
* **sg-telemetryd** also asks `sg-supervisor` for its process table twice a
  second (bounded at 100 ms) and sends it as a `processes` line; the
  console's Diagnostics view shows it as "QNX processes" (restarts, hangs,
  heartbeat age, last exit).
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
| `timer_create` + `SIGEV_PULSE` to a private channel; `MsgReceivePulse` | `controld` control thread | A periodic release on an absolute, aligned 20 ms grid (`TIMER_ABSTIME`). Pulses queue, so a late cycle is visible as latency, not silently merged. Release, wake, decision and transmit times are recorded for every cycle. If the pulses settle at a constant offset behind the grid (late by more than the deadline, less than a period, for 25 cycles in a row), the timer is re-armed onto a fresh grid and the re-arm is counted (`timer_rephases`). |
| `SCHED_FIFO` priorities (rx 42 > control 40) | `controld` | The receive path preempts the controller, so fresh sensor frames are never stuck behind computation. Both preempt anything at lower priority. The benchmark shows what happens when this is configured wrongly. |
| Priority-inheritance mutex (`PTHREAD_PRIO_INHERIT`) | state shared by the rx, control and server threads | A low-priority holder is boosted, so the control thread cannot be blocked indefinitely by priority inversion. |
| `name_attach` / `MsgSend` / `MsgReceive` / `MsgReply` | `controld` server ↔ `telemetryd` | Synchronous message passing. The server thread runs at the client's priority, so telemetry requests do not steal time from control. Fixed-size, trivially copyable messages (`qnx/common/sg_ipc.hpp`, with static_asserts). |
| Process isolation | `controld` vs `telemetryd` | If telemetryd crashes, `MsgSend` fails cleanly on its side. Control is unaffected. The demo kills telemetryd live to show this. |
| `TraceEvent(_NTO_TRACE_INSERTUSRSTREVENT)` | `controld --trace` | Cycle start/end markers visible in a kernel trace (`tracelogger` + System Profiler), to show scheduling on the real system. |
| **Our own resource manager** (`resmgr_attach`, `iofunc_*`, `_RESMGR_NOREPLY`) | `sg-devd`, `qnx/devd/main.cpp` | `/dev/stormguard/*`: the car's state as files any shell tool can read, a writable `demand_rpm`, and an `events` file whose `read()` blocks until the next event. Clients use plain `open`/`read`/`write`; the server unblocks a waiting reader on a signal (`io_unblock`). |
| Heartbeat supervisor (`posix_spawn`, `waitpid`, pulses) | `sg-supervisor`, `qnx/supervisor/main.cpp` | The control loop sends a pulse every cycle. A process that crashes **or hangs** (no beat for 250 ms) is killed and restarted with back-off. Isolation is not just claimed but used: the rest of the system keeps running while one process is replaced. |
| Least privilege (`procmgr_ability`, `setuid`) | `qnx/common/privilege.hpp`, every daemon | Each process keeps only the abilities it needs (e.g. `PUBLIC_CHANNEL`, `PRIORITY` above 63), locks them, denies everything else, then runs as a non-root uid. The supervisor keeps only `SPAWN`, `WAIT`, `SIGNAL`, `PUBLIC_CHANNEL`. |
| Resource manager UART driver (`devc-serpl011-rpi5`) | system | `write()` to `/dev/ser1` is itself a message to the driver, served at the caller's priority. |

## Supervisor, `/dev/stormguard` and least privilege

**Status (2026-12-04):** builds with SDP 8.0 (aarch64le and x86_64,
`-Werror`, 0 warnings) and passes every check of
`scripts/qnx/qnx_features_test.sh` in an x86_64 QNX 8.0 VM with the
simulated car, all three daemons at uid 1000. Transcript:
`benchmarks/results/qnx-vm-features-2026-12-04.txt`. On the car's Pi 5
(2026-12-06): 17 PASS, 0 FAIL (`benchmarks/results/features-pi-20261206-c.txt`).

One command starts the whole runtime under supervision:

```sh
bin/sg-supervisor --run-as 1000:1000 -- -d /dev/ser1 --vehicle
```

It spawns `sg-controld --heartbeat`, `sg-telemetryd` and `sg-devd`, each
dropping to uid 1000 after it has opened what it needs. Then, from any
shell on the target:

```sh
cat /dev/stormguard/state        # mode, surface class, speed cap, reason; drive mode, ARM, latch, binding limit
cat /dev/stormguard/envelope     # assumed friction, caps, what drives them
cat /dev/stormguard/timing       # wake latency, CPU per cycle, skipped slots, timer re-arms, misses (measured=1 on QNX)
cat /dev/stormguard/processes    # pid, restarts, hangs, last exit, per process
cat /dev/stormguard/events       # blocks; prints each mode change as it happens
echo 60 > /dev/stormguard/demand_rpm    # range-checked; "fast" or 500 → EINVAL
echo 1  > /dev/stormguard/reset_timing
```

| Fault | Detection | Response |
|---|---|---|
| `kill -9` of any child | `waitpid` reports the exit | Restart after 0.5 s, doubling to 8 s if it keeps failing |
| `sg-controld` hung (`kill -STOP`) | No heartbeat pulse for 250 ms | `SIGKILL`, counted as a hang, restarted; the Pico's 200 ms command watchdog has already stopped the wheels |
| `sg-devd` or `sg-telemetryd` down | — | Control is unaffected; `/dev/stormguard` reads return `EIO` while `sg-controld` is down |

`scripts/qnx/qnx_features_test.sh` exercises all of the above on the
target with the simulated car and prints PASS/FAIL for each check.

## Bringing up the Pi 5 UART

**Verified 2026-12-06** on a 4 GB Pi 5 with QSTI 20260902: `scripts/qnx/start_uart_rpi5.sh` (run as root; `start_stormguard.sh` calls it when `/dev/ser1` is missing) gives `/dev/ser1` on pins 8/10, and `gpio-rp1 get 14,15` reads back `TXD0`/`RXD0`. The QSTI does not start this driver itself; its login console is on the debug connector (`/dev/ser10`), not on pins 8/10. The QSTI's `msix-rp1` takes `--mode=config 25` (not `-m set 25l`). Not yet tested with the Pico on the wires.

From the Pi 5 serial notes collected during research, using the UART0 pins
GPIO14/15:

```sh
msix-rp1 --mode=config 25
gpio-rp1 set 14,15 a4
devc-serpl011-rpi5 -b115200 -v -c50000000 -e -F -u1 0x1f00030000,185
# -> /dev/ser1
```

The fallback is USB CDC-ACM with `devc-serusb`, which gives `/dev/serusb1`.
The Pico firmware currently uses its hardware UART, so this would also need
the firmware switched to `Serial` (USB). On a **Pi 4**, UART0 uses
`devc-serpl011` at `0xfe201000`. Check the exact options against the QSTI
image's own startup scripts before relying on them.

## Build (native QNX toolchain)

**Status (2026-12-04):** first native build done, both with
`scripts/qnx/build_direct.sh` (below) and with CMake + Ninja (the
`scripts/build_qnx.sh` configuration; on Windows run from Git Bash with
`ninja` on PATH, since the default Visual Studio generator cannot use qcc). The first build needed six fixes: `_QNX_SOURCE` (strict `-std=c++17`
hides POSIX declarations in the QNX headers), numeric `speed_t` for 230400 /
460800 baud, `rcvid_t` for receive ids, two narrowing casts, `libsocket` for
`sg-controld`, and building `sim/` + `tests/` in the QNX configuration so
`sg_tests` exists.

**Windows host without CMake.** With SDP 8.0 installed for Windows, from Git
Bash:

```sh
QNX_BASE=C:/Users/<you>/qnx800 scripts/qnx/build_direct.sh
# build-qnx-direct/sg-controld, sg-telemetryd, sg-load, sg_tests (aarch64le)
```

It uses the same sources and flags as the CMake build; keep the two in step.

**1. Host.** QNX lists Ubuntu 22.04/20.04 or RHEL 9 (x86_64) for SDP 8.0.
`scripts/qnx/Dockerfile` gives an Ubuntu 22.04 build container if the
machine runs something else; the SDP is mounted into it, never baked in.

**2. SDP 8.0, unattended.** With a myQNX account and the free
non-commercial licence from <https://www.qnx.com/getqnx> deployed in it:

```sh
export MYQNX_USER=… MYQNX_PASSWORD=… QSC_INSTALLER_URL=…   # installer URL copied from qnx.com
scripts/qnx/install_sdp.sh          # QSC -> ~/qnxinstall, SDP 8.0 (com.qnx.qnx800) -> ~/qnx800
```

This follows QNX's headless-install guide: curl login, the
`qnx-setup-lin.run … agree-to-license-terms` installer, then
`qnxsoftwarecenter_clt` to activate the licence, mirror and
`-installBaseline`. Credentials go through an options file because the CLI
logs command-line passwords in cleartext.

**3. Cross-compile.**

```sh
source ~/qnx800/qnxsdp-env.sh
scripts/build_qnx.sh
# build-qnx/qnx/sg-controld, sg-telemetryd, sg-load, and build-qnx/tests/sg_tests
```

**4. Target image.** QNX's January 2026 release added a pre-built quick
start image (QSTI) for the **Pi 5**; the install page documents the Pi 4
package (`com.qnx.qnx800.quickstart.rpi4`). Find the Pi 5 package in QSC,
flash it with Raspberry Pi Imager (custom image, no OS customisation), and
set Wi-Fi in `wpa_supplicant.conf` on the boot partition.

**5. Deploy and run the unit tests on QNX.**

```sh
scripts/build_qnx.sh                 # aarch64le -> build-qnx/
scripts/qnx/deploy_pi.sh <pi-ip>     # scp to qnxuser@pi:~/stormguard/{bin,*.sh}, runs sg_tests,
                                     # saves benchmarks/results/qnx-tests-<date>.txt
```

Checked end to end on 2026-12-04 against the x86_64 QNX VM
(`SG_BUILD_DIR=build-qnx-x86_64 SG_SSH_OPTS="-i <vm key>" deploy_pi.sh <vm-ip> root`):
69 / 69 tests passed. Not yet run against a Pi.

**6. AC-12 timing on the Pi.** On the Pi, in `~/stormguard`:

```sh
sh vm_bench.sh 20      # simulated car (sg-simlink) on a pty: works before the Pico is wired
sh run_matrix.sh 20    # the real run, with the car Pico on /dev/ser1 (UART bring-up above)
```

Each takes about 100 minutes (five configurations x 20 min). Copy
`~/stormguard/results` back to `benchmarks/results/pi-<date>/`, run
`scripts/bench/report.py` on it and put the table in `docs/BENCHMARKS.md`.

To start the runtime at boot, add the launch lines below to
`/system/etc/post_startup.sh` (as root).

## Without a Pi: QNX x86_64 VM and the simulated car

Used on 2026-12-04 to run the real QNX binaries before the hardware
arrives (results in `docs/BENCHMARKS.md`, labelled VM). On a Windows PC
with VirtualBox:

```sh
SG_QNX_ARCH=x86_64 scripts/build_qnx.sh        # build-qnx-x86_64/
# in cmd, after `call qnxsdp-env.bat`, in an empty folder:
mkqnximage --type=vbox --arch=x86_64 --hostname=stormguard-vm --cpu=2 --ram=1G   --ssh-ident=<key>.pub --data-size=200 --run=-h
mkqnximage --getip                             # host-only address, e.g. 192.168.56.x
```

Copy `sg_tests`, `sg-controld`, `sg-telemetryd`, `sg-load`, `sg-simlink`
to `/data/stormguard/bin` and `run_matrix.sh` + `vm_bench.sh` to
`/data/stormguard` (copy scripts from `git show HEAD:<path>`: a Windows
checkout has CRLF line endings, which break `sh`). Then on the VM:

```sh
bin/sg_tests
bin/sg-simlink --prio 50 --vehicle --link /tmp/l --rwu-to 127.0.0.1:7601 &
bin/sg-controld -d "$(cat /tmp/l)" --vehicle --cycle-csv run.csv
sh vm_bench.sh 2                               # five configs, 2 min each
```

`sg-simlink` is the simulated car (SimWorld with the firmware's McuSafety)
behind a pty in real time. The physics is simulated and the VM's timers are
the hypervisor's, so this checks QNX behaviour and code paths, not Pi
timing.

## Run on the target

One command, as root, in `~/stormguard` after `scripts/qnx/deploy_pi.sh`:

```sh
sh start_stormguard.sh            # car Pico on /dev/ser1; add --record to keep a .sglog
sh start_stormguard.sh --sim      # simulated car on a pty, no Pico needed
sh start_stormguard.sh --stop
```

It starts `sg-supervisor`, which starts the controller, telemetry and
`/dev/stormguard` as uid 1000, waits for `/dev/stormguard/state`, and
prints the process table. With `--sim` the controller gets `--simcar`, so the telemetry and the console say **QNX · SIMULATED CAR** instead of HARDWARE. Run in the x86_64 QNX VM with `--sim` on
2026-12-05 (`benchmarks/results/qnx-vm-start-sim-2026-12-05.txt`); not yet
run on the Pi.

### Start at boot

Call the launcher from the end of the image's start-up script, after the
network and the UART driver are up, with output to a log:

```sh
sh /data/home/qnxuser/stormguard/start_stormguard.sh > /tmp/stormguard-boot.log 2>&1 &
```

Which start-up file the QNX quick start image runs last, and the home
directory path, must be checked on the Pi itself; neither is verified yet.

Or by hand, without the supervisor:

```sh
cd ~/stormguard
bin/sg_tests                                   # unit tests, natively on QNX
bin/sg-controld -d /dev/ser1 --vehicle --record runs/$(date +%H%M).sglog &
bin/sg-telemetryd --port 7600 &
```

`--vehicle` selects the car profile (`apply_vehicle_profile`: line
guidance, two wheels, 110 rpm cap, RWU input on `--rwu-port`, default
7601). Without it the daemon runs the original single-wheel bench.

On the laptop, with the RWU Pico plugged in by USB:

```sh
cd dashboard && npm run build
node bridge/server.mjs --runtime <pi-ip>:7600 --rwu /dev/ttyACM0 --lat 53.55 --lon -113.49
# macOS: --rwu /dev/cu.usbmodem…   open http://localhost:8080
```

The bridge forwards RWU frames to `<pi-ip>:7601` (override with
`--rwu-to`) and drops them while the car is offline rather than queueing
stale weather. RWU frames are recorded in the `.sglog` as `rwu` command
lines, so `sg-replay` reproduces a hardware run including its weather
input.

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
| Hang `sg-controld` | `slay -s STOP sg-controld` (under `sg-supervisor`) | Supervisor sees no heartbeat for 250 ms, kills and restarts it; meanwhile the Pico failsafe has stopped the wheels |
| Link drop | Diagnostics → "Drop link for 2 s" (`inject_link_drop`) | Link loss detected within 150 ms → Safe stop; logged as injected |
| UART unplugged | physically | Same as link drop, plus the Pico failsafe |
| E-stop | press | Motor power cut in hardware; QNX latches E-STOP |
| CPU overload | `sg-load` at FIFO 30 vs control at FIFO 40 / 20 | See the benchmark |
