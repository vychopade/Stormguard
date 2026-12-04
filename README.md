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

Entry for the QNX Global Hackathon, Automotive & Mobility.

![Console, live view: the car in the freezing-drizzle scenario (simulation)](docs/img/console-live-dark.png)

## Status (2026-12-04)

| Part | State |
|---|---|
| Safety core (estimator, hazard engine, envelope, supervisor, guidance, controllers, MCU safety, protocol v3) | Done. 100 unit test cases, 12 scenario tests and 12 exact-replay tests pass under gcc, clang and ASan + UBSan |
| Predictive vs reactive envelope | Done in simulation: the car in freezing drizzle, overspeed exposure 4850.9 → 1.5 rpm·s at 81 % of the reactive safe mobility, with the roadside unit as built (no IR sensor) (`benchmarks/policy_comparison.md`) |
| Operating modes STOPPED / MANUAL / AUTO, ARM and fault latch, manual driving (keyboard, pad, gamepad) through the same safety layers | Done in simulation and tests (`docs/OPERATING_MODES.md`). **Not yet run on QNX or the car** |
| Simulator (track, line sensors, ToF, roadside weather stream, link and sensor fault injection), record/replay | Done |
| Console and bridge (incl. RWU serial → car forwarding) | Done. Screenshots in `docs/img/` |
| Pico 2 firmware (`car`, `rwu`) | Builds. **Not yet run on hardware** |
| QNX runtime (`sg-controld --vehicle`, `sg-telemetryd`, `sg-devd` serving `/dev/stormguard`, `sg-supervisor`, `sg-load`) | Builds with QNX SDP 8.0 for aarch64le and x86_64; in an x86_64 QNX 8.0 VM on 2026-12-04 all unit tests passed (77/77 at the time) and the on-target feature test passes every check (crash and hang restarts, least privilege). **Not yet run on a Pi** |
| Hardware | All parts ordered 2026-12-04, arriving Dec 5–9. **Not yet built** |
| QNX timing benchmarks | Measured in the VM only (`docs/BENCHMARKS.md`). **No Pi measurements yet** |

See `PROGRESS.md` for detail and `PROJECT_PLAN.md` for the plan and
acceptance criteria.

## How it works

```
 Roadside Weather Unit (tile)        laptop                  car
 BME280, DS18B20,           ── USB ─► bridge ── TCP :7601 ─► Raspberry Pi 5, QNX 8.0: sg-controld
 water probe on Pico 2 #2            console ◄─ TCP :7600 ── sg-telemetryd       50 Hz FIFO control
                                                              │ UART, COBS + CRC-16
                                                              ▼
                     line sensors ×3, ToF, encoders ──► Pico 2 #1 ──PWM──► L298N ───► 2 motors
                                                  1 kHz safety loop        ▲
                                                  command watchdog   6×AA ─ fuse ─ E-STOP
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
| Target | Raspberry Pi 5 (or Pi 4), aarch64le, QNX quick start image |
| Toolchain | `qcc` / `q++`, variant `gcc_ntoaarch64le` |

```sh
source ~/qnx800/qnxsdp-env.sh
scripts/build_qnx.sh
```

Deploying, the UART setup and running on the target are covered in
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

Parts and prices: [`hardware/PURCHASING_GUIDE.md`](hardware/PURCHASING_GUIDE.md).

## Building and testing the hardware

Step-by-step guides in [`docs/hardware/`](docs/hardware/), written before
the parts arrived and not yet carried out:
[build checklist](docs/hardware/BUILD_CHECKLIST.md) (start here),
[build](docs/hardware/BUILD_GUIDE.md),
[wiring](docs/hardware/WIRING_GUIDE.md),
[power](docs/hardware/POWER_GUIDE.md),
[QNX on the Pi](docs/hardware/QNX_DEPLOYMENT.md),
[firmware](docs/hardware/FIRMWARE.md),
[component tests](docs/hardware/COMPONENT_TESTING.md),
[integration](docs/hardware/INTEGRATION_GUIDE.md),
[benchmarking](docs/hardware/BENCHMARKING.md),
[troubleshooting](docs/hardware/TROUBLESHOOTING.md) and
[demo video](docs/hardware/DEMO_GUIDE.md).

## Repository map

| Path | Contents |
|---|---|
| `core/` | Portable safety core, shared by tests, simulator, replay, QNX and (partly) firmware |
| `qnx/` | QNX processes and toolchain file |
| `sim/` | Simulator, scenario runner, replay |
| `runtime/` | NDJSON TCP server, recorder (shared by the simulator and QNX) |
| `firmware/pico/` | RP2350 firmware |
| `dashboard/` | Bridge, weather gateway, console |
| `scenarios/` | Seeded test and demo scenarios |
| `tests/` | Unit tests |
| `scripts/` | QNX build, benchmarks, replay check, firmware library fetch |
| `docs/` | Design and reference documentation |
| `hardware/` | Purchasing guide and earlier wiring/assembly notes (the current guides are in `docs/hardware/`) |
| `demo/` | Video storyboard, script, checklist |

## Honest limits

StormGuard does not measure friction, and it does not detect ice that has
already formed (frozen water is not conductive). The thresholds are
engineering choices for a bench demonstrator, not road-validated values.
The forecast is regional and advisory. Details are in
[`docs/HAZARD_MODEL.md`](docs/HAZARD_MODEL.md#limitations).

## Related work (background, from general knowledge)

* Road weather stations and vehicle-mounted optical road-state sensors
  (for example Vaisala and Lufft MARWIS) measure surface state directly, at
  much higher cost.
* Production slippery-road alerts (for example Volvo's connected alerts)
  and friction estimators (for example NIRA Dynamics) infer grip from wheel
  dynamics and share it between vehicles.

StormGuard is complementary. It is a low-cost, explainable, predictive
layer that acts before any wheel slips.

## License

Apache-2.0. See `LICENSE`.
