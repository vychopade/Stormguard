# StormGuard

**Weather-aware vehicle safety on QNX 8.0.** StormGuard watches a road
surface for the conditions under which ice forms: water on a surface at or
below freezing, or a surface near its frost point. It predicts the freeze
point from the cooling trend and limits vehicle speed before the road gets
there. Every decision is explained on screen. A physical prototype (a road
tile, a driven wheel and a hardware E-stop) runs the same code that is
tested here.

Entry for the QNX Global Hackathon, Automotive & Mobility.

![Console, live view](docs/img/console-live-dark.png)

## Status (2026-12-03)

| Part | State |
|---|---|
| Safety core (estimator, hazard engine, supervisor, controller, MCU safety, protocol) | Done. 49 unit tests, 5 scenario tests and 5 exact-replay tests pass, including under ASan + UBSan and with clang |
| Simulator, scenario DSL, record/replay | Done |
| Dashboard (bridge, weather gateway, console) | Done. Screenshots in `docs/img/` |
| Pico 2 firmware | Builds for both IR sensor variants. **Not yet run on hardware** |
| QNX runtime (`sg-controld`, `sg-telemetryd`, `sg-load`) | Written; type-checks against stub headers. **Not yet built with QNX SDP or run on a Pi** |
| Hardware | Selected and priced (`hardware/PURCHASING_GUIDE.md`). **Not purchased** |
| QNX timing benchmarks | Tooling done. **No measurements yet** |

See `PROGRESS.md` for detail and `PROJECT_PLAN.md` for the plan.

## How it works

```
  sensors ──► Pico 2 (RP2350) ──UART/COBS/CRC──► Raspberry Pi 5, QNX 8.0 ──TCP──► bridge ──WS──► console
  BME280      1 kHz safety loop                  sg-controld: FIFO 40 control  (laptop)          (browser)
  MLX90614    command watchdog                     timer pulses, PI-mutex     weather gateway
  DS18B20     slew / clamp / stall                 hazard + supervisor        (Open-Meteo, cached)
  water probe motor + encoder ◄── 12 V ◄── E-STOP (hardware)
```

1. The **Pico 2** samples the sensors and streams 50 Hz frames. It applies
   motor commands only while they keep arriving: after 200 ms of silence it
   ramps the motor down by itself.
2. **QNX** checks every channel (range, staleness, spikes). It fuses the two
   surface sensors, computes the dew point and wetness, predicts the freeze
   point, and classifies the surface as *Clear*, *Wet*, *Frost risk*,
   *Icing possible* or *Icing likely*. It then picks a mode: Normal, Caution,
   Restricted, Degraded, Severe, Safe stop or E-stop. Each mode has a speed
   cap and an acceleration limit.
3. The **console** shows the mode, the explanation, the factors behind it
   (with provenance), the signals and the event log.

Read next:

* [`docs/HAZARD_MODEL.md`](docs/HAZARD_MODEL.md): the rules and their limits
* [`docs/QNX.md`](docs/QNX.md): the QNX design
* [`docs/DECISIONS.md`](docs/DECISIONS.md): why it is built this way

## Build and run (no hardware needed)

Requirements: CMake ≥ 3.20 (for `ctest --test-dir`), a C++17 compiler, Node 22, Python 3.

```sh
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure        # unit, scenario and replay tests

cd dashboard && npm ci && npm run build && cd ..
./build/sim/sg-sim scenarios/demo_full.scn --realtime --port 7600 --loop &
node dashboard/bridge/server.mjs --runtime 127.0.0.1:7600 --port 8080
# open http://localhost:8080 — the top bar shows SIMULATION
```

Interactive simulation, where the console's simulation panel drives
temperature, water and faults:

```sh
./build/sim/sg-sim --interactive --port 7600
```

Sanitizers: `cmake -S . -B build-asan -DSG_SANITIZE=ON`.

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
cd firmware/pico
pio run -e pico2 -t upload               # MLX90614ESF-BCC IR sensor (recommended)
pio run -e pico2_mlx90632 -t upload      # MLX90632 IR sensor (option)
```

Wiring: [`hardware/WIRING.md`](hardware/WIRING.md). Parts and prices:
[`hardware/PURCHASING_GUIDE.md`](hardware/PURCHASING_GUIDE.md).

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
| `hardware/` | Purchasing, wiring, assembly |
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
