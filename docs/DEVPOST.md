# Devpost submission (draft)

Draft text for the QNX Global Hackathon form. **Category: Automotive &
Mobility.** Every
number here comes from the repository; anything not yet measured on the
Raspberry Pi is marked **PENDING** and must be filled from a real run or cut
before submitting. Draft 2, 2026-12-04.

---

## Name and tagline

**StormGuard**: a QNX car that slows down *before* the road freezes.

## Inspiration

Winter in Edmonton turns a wet road into ice in minutes, and most driver-assist
systems react only once a wheel slips. In the United States, weather is a
factor in about 12 % of motor-vehicle crashes (744,911 a year, 3,807 deaths,
2019–2023 averages), and over 1,300 people a year are killed in crashes on
snowy, slushy or icy pavement ([FHWA Road Weather Management](https://ops.fhwa.dot.gov/weather/roadimpact.htm),
[FHWA Snow and Ice](https://ops.fhwa.dot.gov/Weather/weather_events/snow_ice.htm)).
Roadside weather stations already exist; what is missing is a vehicle that
treats their data as an input to its real-time safety envelope, and stays safe
when that data is late, wrong or gone.

## What it does

A small autonomous car follows a taped track under hard real-time control on a
Raspberry Pi 5 running QNX 8.0. A stationary Roadside Weather Unit watches a
road tile (air temperature and humidity, surface temperature, a water-film
probe) and streams it to the car, like a V2I roadside station. The car:

* infers the road surface (*Clear, Wet, Frost risk, Icing possible, Icing
  likely*) from temperature, moisture, dew/frost point and the cooling trend;
* predicts the freeze from the trend and **lowers its assumed friction, speed
  cap and acceleration limit before the film freezes**, and detects a film
  that froze while it watched (its conductivity collapses at 0 °C);
* keeps its stopping distance at the assumed friction inside the free range
  measured by its distance sensor, so it brakes earlier for an obstacle on ice;
* explains every decision on screen and in `/dev/stormguard/state`;
* gets *more careful*, never blind, when weather data goes stale or missing;
* starts STOPPED and disarmed, also after a controller restart; any critical
  fault (E-stop, link loss, line lost, operator lost) latches until the
  operator re-arms, and manual driving from the console goes through the same
  weather envelope, obstacle stop and limits as line following.

Honest limits: nothing measures friction or detects black ice directly; hazards
are inferred, and the friction values are assumptions per surface class.

## How we built it: QNX at the centre

| QNX feature | Where (file, function) | What it buys |
|---|---|---|
| Timer pulses on an absolute 20 ms grid, `MsgReceivePulse` | `qnx/controld/main.cpp`, `control_thread` | A 50 Hz control loop whose every release, wake, decision and transmit time is measured |
| `SCHED_FIFO` priorities (receive 42 > control 40 > everything else) and priority-inheritance mutexes | `qnx/controld/main.cpp`, `set_self_sched`, `main` | Fresh sensor frames are never stuck behind computation; no priority inversion |
| Native message passing, `name_attach` / `MsgSend` / `MsgReply` | `qnx/common/sg_ipc.hpp`, `server_thread` | Telemetry and tools are separate processes; the server runs at the *client's* priority |
| **A resource manager**: `/dev/stormguard` | `qnx/devd/main.cpp` (`io_read`, `io_write`, `io_unblock`), text in `runtime/devtext.cpp` | `cat /dev/stormguard/state`, `echo 60 > /dev/stormguard/demand_rpm`, and `cat /dev/stormguard/events`, which blocks until the next event |
| **Microkernel isolation + a heartbeat supervisor** | `qnx/supervisor/main.cpp` | The control loop pulses the supervisor every cycle. A crashed *or hung* process is detected (250 ms) and restarted; the car's MCU watchdog has already stopped the wheels |
| **Least privilege** with `procmgr_ability` | `qnx/common/privilege.hpp` | Each process keeps only the abilities it needs, locks out the rest, and runs as a non-root user |
| `TraceEvent` cycle markers | `controld --trace` | The 50 Hz loop visible in a kernel trace (System Profiler) |

The resource manager, the supervisor and least privilege are tested on QNX,
not only written: `scripts/qnx/qnx_features_test.sh` passes all 13 checks in
an x86_64 QNX 8.0 VM (`benchmarks/results/qnx-vm-features-2026-12-05.txt`;
`sg_tests` on QNX in `qnx-vm-tests-2026-12-05.txt`, the launcher and the
console's live QNX process table in `qnx-vm-start-sim-2026-12-05.txt`).
On the car's Raspberry Pi 5 under QNX 8.0 (2026-12-06), `sg_tests` passes
104/104 and the extended feature test 17/17
(`benchmarks/results/features-pi-20261206-c.txt`), and the console shows the
live QNX process table over Wi-Fi (`pi-simcar-console-20261206/`).
It reads and writes `/dev/stormguard`, confirms all three daemons run at
uid 1000 with their abilities locked, kills processes with `kill -9`, and
freezes the controller with `SIGSTOP`; the supervisor caught the frozen
controller after 294 ms and restarted it. The first run on QNX found three
bugs that no host test could (an include order only the SDP headers
expose, a stale connection after a restart, interleaved logs); all fixed.

Determinism is measured, not asserted. In an x86_64 QNX 8.0 VM with four
CPU hogs at FIFO 30, the control thread at FIFO 40 had a p99 wake latency of
285 µs with 0 missed deadlines in 5,999 cycles (`docs/BENCHMARKS.md`). On the
Raspberry Pi 5 (car simulated on a pty, 6,000 cycles per configuration,
2026-12-06): FIFO 40 wake latency p99 8.9 µs idle and 9.6 µs with four CPU
hogs, 0 deadline misses; the same loop at SCHED_OTHER under load reached a
929 µs maximum. A crashed controller was back in 35 ms, a hang detected in
249 ms (`docs/BENCHMARKS.md`, labelled PI-SIMCAR). With the real Pico on
the UART: **PENDING**.

The rest of the stack: a portable C++17 safety core shared by the QNX runtime,
the simulator, replay and the tests (no heap in the control path); a Pico 2 as
the car's I/O and safety MCU (1 kHz safety loop, 200 ms command watchdog,
hardware watchdog, a latching hardware E-stop in the motor battery line); a
second Pico 2 in the Roadside Weather Unit; a Node bridge and a Preact
engineering console.

## Does predicting beat reacting?

Same scenario, same seed, ground truth from the simulator, the weather unit as
built (contact surface probe, no IR thermometer): with the car in freezing
drizzle, overspeed exposure (rpm·s above the safe speed for the true surface)
falls from 4850.9 → 1.5 rpm·s against a reactive baseline that waits for
"wet and below 0 °C", while keeping 81 % of the reactive car's safe mobility
(`benchmarks/policy_comparison.md`, checked on every build). Simulation, not
road data. Hardware run on the chilled tile: **PENDING**.

## Challenges

* **A cheap surface probe lags the surface.** The weather unit's only surface
  sensor is a DS18B20 taped to the tile. While the surface cools, the engine
  estimates the skin temperature from the probe and its cooling rate (a
  first-order lag model), and it reports lower confidence than two sensors
  would. The lag constant is measured on the real tile.
* **Pointers do not cross process boundaries.** Two labels in the snapshot
  sent between QNX processes were `const char*`; they compiled, passed
  `is_trivially_copyable`, and would have dangled in the receiver. They are
  now inline, with a test that proves it.
* **Weather is fallible.** Every channel is gated for range, staleness and
  spikes, and missing data raises caution instead of blocking control.
* **A car that restarted itself.** An early version resumed driving on its
  own once a fault cleared. Now critical stops latch, the car starts
  disarmed, the MCU accepts only in-window sequence numbers (so a replayed
  frame cannot re-arm the motors), and a fuzzer checks that no command text
  arms the car without an explicit `arm`.

## Accomplishments

* 104 unit test cases, 12 scenario tests and 12 exact-replay tests, clean under
  gcc, clang and ASan/UBSan; the same unit tests pass natively on QNX 8.0.
* Seeded fuzz tests in every build, plus coverage-guided libFuzzer runs with
  ASan and UBSan in CI on the frame decoder, operator commands, the scenario
  parser and `/dev/stormguard` writes.
* Faults shown live: weather unit unplugged, line lost, controller killed,
  controller hung, E-stop.

## What's next

A QNX boot image that starts StormGuard at power-on; road-weather data from a
real roadside station feed; a friction estimate from wheel slip to close the
loop on the assumed friction.

## Built with

QNX SDP 8.0 (QNX Everywhere), C++17, CMake, Raspberry Pi 5, Raspberry Pi
Pico 2 (RP2350, Arduino-Pico), TypeScript, Preact, uPlot, Node.js.

## Testing instructions for judges

No hardware is needed to see the software work:

```sh
git clone https://github.com/vychopade/Stormguard && cd Stormguard
cmake -S . -B build && cmake --build build -j && ctest --test-dir build
scripts/demo.sh            # builds the console, runs the simulated car: http://localhost:8080
```

### Build and run on QNX

| | |
|---|---|
| QNX version | QNX SDP 8.0 (QNX Everywhere) |
| Target | Raspberry Pi 5 (aarch64le, QNX 8.0 quick start image) on the car; x86_64 QNX 8.0 VM from `mkqnximage` for runs without hardware |
| Toolchain | SDP 8.0 `qcc` / `q++` through CMake (`qnx/cmake/qnx-aarch64le.cmake`, `qnx-x86_64.cmake`), driven by `scripts/build_qnx.sh` |

```sh
source ~/qnx800/qnxsdp-env.sh
scripts/build_qnx.sh                        # or SG_QNX_ARCH=x86_64 for the VM
scripts/qnx/deploy_pi.sh <target-ip>        # copies binaries, runs sg_tests on QNX
# on the target, in ~/stormguard:
sh qnx_features_test.sh 1000:1000           # PASS/FAIL per check
sh start_stormguard.sh --sim                # whole runtime, simulated car
```

`qnx_features_test.sh` starts the simulated car, the supervisor and
`/dev/stormguard`, then kills and hangs processes and prints PASS/FAIL for
each check (`docs/QNX.md`).

## Video (under 3 minutes)

**PENDING** (`demo/storyboard.md`).

## Repository

https://github.com/vychopade/Stormguard (Apache-2.0)
