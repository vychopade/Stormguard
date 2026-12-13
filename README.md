# StormGuard

**A weather-adaptive autonomous miniature car on QNX 8.0.** A small
two-wheel car follows a taped track under real-time control on a Raspberry
Pi 5 running QNX. A stationary Roadside Weather Unit watches a road tile
for the conditions under which ice forms (water on a surface at or below
freezing, or a surface near its frost point), and the car adapts its speed
and acceleration limits to that risk *before* the road freezes. It stops
for obstacles at a distance that matches the assumed grip, and every
decision is explained on screen. Physical E-stop, independent watchdogs and
fault-tolerant layers sit underneath (`docs/VEHICLE.md`).

![Console, live view: the car in the freezing-drizzle scenario (simulation)](docs/img/console-live-dark.png)

![Console, diagnostics view against sg-controld on QNX 8.0 in the x86_64 VM: control-loop timing, the QNX process table under sg-supervisor (sg-devd after a kill -9 restart), link and channel counters](docs/img/console-diagnostics-qnx.png)

*Above: simulation. Below: the real QNX runtime in the x86_64 QNX VM with the simulated car, 2026-12-06 (VM timing, not Pi timing).*

## How it works

```
 Roadside Weather Unit (tile)        laptop                  car
 BME280, DS18B20,           ── USB ─► bridge ── TCP :7601 ─► Raspberry Pi 5, QNX 8.0: sg-controld
 water probe on Pico 2 #2            console ◄─ TCP :7600 ── sg-telemetryd       50 Hz FIFO control
                                                              │ UART, COBS + CRC-16
                                                              ▼
                     line sensors ×3, ToF, encoders ──► Pico 2 #1 ──PWM──► L298N ───► 2 motors
                                                  1 kHz safety loop        ▲
                                                  command watchdog  6×AA ─ E-STOP
```

1. The **Roadside Weather Unit** samples the tile and streams 10 Hz
   frames. Water and ice stay on the tile, away from the car.
2. **QNX** checks every channel (range, staleness, spikes), fuses the
   surface sensors, predicts the freeze point and classifies the surface
   (*Clear*, *Wet*, *Frost risk*, *Icing possible*, *Icing likely*). The
   **safety envelope** turns that into an assumed friction, a speed cap and
   an acceleration limit, falling back to ice when it cannot tell. Weather
   that goes stale makes the car more conservative, never blocks control.
3. **Guidance** follows the line (3 reflectance sensors, PD steering), slows
   in curves and limits speed so the stopping distance at the envelope's
   deceleration stays inside the free range measured by the ToF sensor.
4. The **car Pico** applies wheel commands only while they keep arriving:
   200 ms of silence ramps the wheels down. If the Pico itself hangs, its
   hardware watchdog resets it after 250 ms and pull-down resistors switch
   the L298N off. The E-stop cuts motor power in hardware.
5. The car starts **STOPPED and disarmed**. The operator arms it and picks
   **MANUAL** (WASD, on-screen pad or gamepad, with a dead-man) or **AUTO**
   (line following). Both go through the same envelope, obstacle governor
   and watchdogs. Any critical stop (E-stop, link loss, driver fault, lost
   line, lost operator) latches: the car stays stopped until it is armed
   again (`docs/OPERATING_MODES.md`).
6. The **console** shows the mode, the explanation and its factors, the
   requested and permitted speed with the reason for the difference, the
   envelope, the car's line, range and wheel speeds, and the event log.

Read next:

* [`docs/HAZARD_MODEL.md`](docs/HAZARD_MODEL.md): the rules and their limits
* [`docs/OPERATING_MODES.md`](docs/OPERATING_MODES.md): operating modes, arming, graded safety states
* [`docs/QNX.md`](docs/QNX.md): the QNX design
* [`docs/DECISIONS.md`](docs/DECISIONS.md): why it is built this way

## Build and run (no hardware needed)

Requirements: CMake ≥ 3.20 (for `ctest --test-dir`), a C++17 compiler, Node 22, Python 3.

One command builds what is missing and opens the simulated car in the
console at http://localhost:8080:

```sh
scripts/demo.sh                     # car in freezing drizzle, looping
scripts/demo.sh obstacle            # or track, faults; --interactive; --policy reactive
```

Step by step:

```sh
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure        # unit, scenario and replay tests

cd dashboard && npm ci && npm run build && cd ..
./build/sim/sg-sim scenarios/vehicle_freeze.scn --realtime --speed 4 --port 7600 &
node dashboard/bridge/server.mjs --runtime 127.0.0.1:7600 --port 8080
# open http://localhost:8080 — the top bar shows SIMULATION
```

Interactive simulation, where the console's simulation panel drives
temperature, water and faults:

```sh
./build/sim/sg-sim --interactive --port 7600
```

Every check that runs without hardware (Release, ASan + UBSan, clang,
QNX stub type-check, dashboard; `--tidy` adds clang-tidy, `--firmware` the
Pico builds), with a PASS / FAIL / SKIP summary:

```sh
scripts/validate_all.sh
```

## Build for QNX 8.0

| | |
|---|---|
| QNX version | QNX SDP 8.0 (QNX Everywhere, non-commercial licence) |
| Targets | Raspberry Pi 5 (or Pi 4), aarch64le, QNX 8.0 quick start image; or an x86_64 QNX 8.0 VM made with `mkqnximage` (no hardware needed) |
| Toolchain | QNX SDP 8.0 `qcc` / `q++`, variants `gcc_ntoaarch64le` and `gcc_ntox86_64`, CMake toolchain files in `qnx/cmake/` |
| Host | Linux or Windows with the SDP installed (macOS untested) |

```sh
source ~/qnx800/qnxsdp-env.sh                # Windows: call qnxsdp-env.bat, then Git Bash
scripts/build_qnx.sh                         # Pi: build-qnx/ (aarch64le)
SG_QNX_ARCH=x86_64 scripts/build_qnx.sh      # VM: build-qnx-x86_64/
```

Copy the build to the target and run the unit tests there with
`scripts/qnx/deploy_pi.sh <target-ip>` (for the VM:
`SG_BUILD_DIR=build-qnx-x86_64`). Then, on the target:

```sh
cd ~/stormguard
bin/sg_tests                          # unit tests on QNX
sh qnx_features_test.sh 1000:1000     # /dev/stormguard, supervisor restarts, least privilege: PASS/FAIL per check
sh start_stormguard.sh --sim          # whole runtime with a simulated car, no Pico needed
sh start_stormguard.sh                # on the car: Pico on /dev/ser1
cat /dev/stormguard/state             # live state from the resource manager
```

Then point the console at the target:
`node dashboard/bridge/server.mjs --runtime <target-ip>:7600 --port 8080`.
The VM, the UART setup and start at boot are covered in
[`docs/QNX.md`](docs/QNX.md).

## Firmware (Pico 2)

```sh
scripts/fetch_firmware_libs.sh           # once; or use the registry envs `car` / `rwu`
cd firmware/pico
pio run -e car_vendored -t upload        # car Pico: L298N driver, sensors, 1 kHz safety loop
pio run -e rwu_vendored -t upload        # Roadside Weather Unit Pico: BME280, DS18B20, film probe
```

The roadside unit is built without an IR thermometer; the firmware detects
one at boot (MLX90614 at 0x5A) and uses it only if fitted.

Parts: [`hardware/PURCHASING_GUIDE.md`](hardware/PURCHASING_GUIDE.md) and [`docs/hardware/HARDWARE_CHECKLIST.md`](docs/hardware/HARDWARE_CHECKLIST.md).

## Building and testing the hardware

Step-by-step guides in [`docs/hardware/`](docs/hardware/):
[build checklist](docs/hardware/BUILD_CHECKLIST.md) (start here),
[build](docs/hardware/BUILD_GUIDE.md),
[wiring](docs/hardware/WIRING_GUIDE.md),
[power](docs/hardware/POWER_GUIDE.md),
[QNX on the Pi](docs/hardware/QNX_DEPLOYMENT.md),
[firmware](docs/hardware/FIRMWARE.md),
[component tests](docs/hardware/COMPONENT_TESTING.md),
[integration](docs/hardware/INTEGRATION_GUIDE.md),
[benchmarking](docs/hardware/BENCHMARKING.md),
[troubleshooting](docs/hardware/TROUBLESHOOTING.md).
What has been tested, on which platform, and the acceptance criteria:
[`docs/VERIFICATION.md`](docs/VERIFICATION.md).

## License

Apache-2.0. See `LICENSE`.
