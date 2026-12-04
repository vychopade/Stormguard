# Progress

Last updated: 2026-12-04. Direction: the vehicle (`docs/VEHICLE.md`). The repository is **local only**. Publishing to
GitHub waits for the owner's approval.

## Verified (actually executed)

| What | How it was checked | Result |
|---|---|---|
| Unit tests | `sg_tests` (gcc, Release), 2026-12-04 | 69 cases pass |
| Scenario tests | 10 scenarios (6 bench, 4 vehicle: track, obstacle, faults, freeze), all `expect` lines | pass |
| Exact replay | `replay_*` ctest entries via `scripts/compare_runs.py`, including recorded RWU frames | 10 / 10 identical |
| Predictive vs reactive A/B | `policy_ab` ctest entry (`scripts/eval_policies.py --check`, 75 % of reactive safe mobility) | pass; vehicle freezing drizzle overspeed 5473.1 → 24.6 rpm·s at 80 % safe mobility (sim) |
| Sanitizers | `build-asan` (ASan + UBSan), same suite, 2026-12-04 | 22 / 22 ctest entries pass |
| Clang | Release build with clang++, `-Werror`, 2026-12-04 | 22 / 22 pass |
| QNX sources | `scripts/check_qnx_syntax.sh` (stub headers, g++), including the `--vehicle` RWU listener | type-check passes. **This is not a QNX build** |
| QNX build | `scripts/qnx/build_direct.sh` with QNX SDP 8.0 on Windows (q++ `-Vgcc_ntoaarch64le`, gcc 12.2.0, Release, `-Werror`), 2026-12-04 | `sg-controld`, `sg-telemetryd`, `sg-load`, `sg_tests` compile and link for aarch64le, 0 warnings. Same result with CMake 4.5.1 + Ninja (`scripts/build_qnx.sh` configuration, `build-qnx/`). **Not run on a target.** |
| QNX unit tests | `sg_tests` in an SDP 8.0 x86_64 QNX VM (VirtualBox, `mkqnximage`), 2026-12-04 | 69 / 69 pass (`benchmarks/results/qnx-vm-tests-2026-12-04.txt`). **VM, not a Pi** |
| QNX runtime in a VM | `sg-controld --vehicle` against `sg-simlink` (simulated car on a pty) + forwarded RWU frames over TCP 7601; timing matrix `scripts/qnx/vm_bench.sh 2` | Runs; reaches normal mode; FIFO 40 under 4 × FIFO 30 load: p99 wake 285 µs, 0 misses in 5,999 cycles; idle VM runs unreliable (`docs/BENCHMARKS.md`). **VM, not a Pi** |
| Firmware | `pio run -e car_vendored -e car_l298n_vendored -e rwu_vendored -e pico2_vendored` (2026-12-04, after the revision-4 final driver change) | All four build. Car (Motoron): RAM 2.0 %, flash 1.2 % |
| Dashboard | `npm test` (8 tests: weather gateway, RWU frame splitter and serial→TCP forwarding against a file and a local socket), `npm run build` (tsc + vite) | pass |
| Console end to end | sg-sim (vehicle profile) → bridge → browser; car and safety-envelope panels render in both themes with no console errors | Works. Screenshots in `docs/img/` (vehicle freeze scenario at 1:59) |
| Bench report tool | `scripts/bench/test_report.py` on a hand-written fixture | pass |

## Simulation model (2026-12-04)

The vehicle simulator now models the revision-4 car: 66 mm wheels, 150 mm
track, line sensors 24 mm apart and 150 mm ahead of the axle over 25 mm
tape, ToF 170 mm ahead, FIT0450 drive (150 rpm at full command, 3840
counts per wheel rev) and the 0.5 s stall cut. The chassis numbers are
design estimates until the car is measured. Two findings from the switch:

* A box placed around a 0.5 m curve was only seen 7 cm away (the ToF looks
  straight ahead), and the icy stop left a 3.9 cm gap. The obstacle
  scenario now puts the box on a straight, as on the real track; the
  limitation is documented in `docs/VEHICLE.md`.
* The A/B mobility check was counting speed above the safe speed as
  mobility, so a reactive car that ignored ice looked faster. It now
  compares *safe mobility* (mean of min(speed, safe speed)) at the plan's
  75 % threshold; raw mean speed is still in the table.

## Purchases (2026-12-04)

Exact lists in `hardware/PURCHASING_GUIDE.md` §0. Ordered online by the
owner: **Digi-Key** (motors, ToF, E-stop and box, small parts) and
**PiShop** (2 × Pico 2, BME280, DS18B20, YL-69, Raspberry Pi 5 1 GB
starter kit). Pololu dropped (shipping cost): no Motoron, so the L298N is
the driver and `car` is the L298N build. RobotShop's L298N and caster are
backordered, so the **L298N (BOJACK) comes from Amazon.ca**. The line sensors are now
a **DUTTY TCRT5000 10-pack** from Amazon.ca (AO pin, 3.3–5 V), replacing
Mouser's DFR0022, if it arrives by about Dec 8; fallback is SparkFun
ROB-09453 (QRE1113 analog) on Digi-Key. Chassis: waiting on the owner
(a 2WD TT kit with caster from Amazon.ca was proposed).

**Still to buy (Amazon.ca or locally):** 3 A time-lag 5 × 20 mm fuses
(e.g. Bussmann GMD-3A), 6 × AA holder with switch, 6 × AA NiMH + charger,
USB-C power bank 5 V 3 A (if not owned) and a short 3 A USB-C cable, Wago
221-413 ×6, 2 half-size breadboards, jumper kit, LEDs (green, amber, red),
M3/M2.5 standoffs, foam tape, zip ties, 25 mm matte black gaffer tape,
white poster board, a ~30 × 30 cm matte tile, a multimeter if not owned.

Unverified until the parts arrive: the chassis' fit for the FIT0450 and
its deck space; QNX on the 1 GB Pi 5.

## Not yet verified

* **Running on a Pi under QNX.** The binaries build with SDP 8.0
  (2026-12-04) and run in an x86_64 QNX VM, but have never run on a Pi;
  `sg_tests` has run on QNX only in that VM. The RWU
  TCP listener has run only in the VM (frames from sg-simlink). 230400/460800 baud on the Pi 5 UART
  driver is untested (default is 115200).
* **Firmware on a real Pico 2.** `car` and `rwu` compile but have never been
  flashed. L298N, VL53L1X, TCRT5000 line sensors (sensing height, polarity),
  encoder signs, motor directions, the VIN duty cap, the 0.5 s stall cut,
  the `H` hang test, lamps and watchdogs are unverified on hardware.
* **The bridge reading a real RWU over USB.** Tested only against a file
  standing in for the serial device.
* **Any vehicle behaviour on hardware** (AC-1 to AC-11). The car exists only
  in simulation; the parts are not yet ordered (revision-4 final list
  approved for ordering by the owner 2026-12-04; the owner places the orders).
* **MLX90632 temperature accuracy** on a wet, sub-zero tile.
* **GitHub Actions.** The workflow is written but has never run. The
  firmware job uses the PlatformIO registry, which was blocked in the
  development container.
* **Open-Meteo fetch.** It could not be reached from the development
  container. The gateway was built from the API documentation and tested
  against a fixture.
* **Prices, stock and delivery dates** marked "estimate" in the purchasing
  guide, the X2 chassis' fit for the FIT0450 shaft and the Pi under QNX with
  the Active Cooler (fan control unknown).
* **Any QNX timing number.** None exist yet.

## Next steps

See `PROJECT_PLAN.md`: M1 (owner places the approved order, Dec 4) and M3
(the binaries build with SDP 8.0 on the owner's PC; next is running
`sg_tests` on the Pi under QNX).

## Resume commands

```sh
cmake -S . -B build && cmake --build build -j && ctest --test-dir build
cmake -S . -B build-asan -DSG_SANITIZE=ON && cmake --build build-asan -j && ctest --test-dir build-asan
scripts/check_qnx_syntax.sh
(cd dashboard && npm ci && npm test && npm run build)
scripts/fetch_firmware_libs.sh && (cd firmware/pico && pio run -e car_vendored -e rwu_vendored)

# live console in simulation (car)
./build/sim/sg-sim scenarios/vehicle_freeze.scn --realtime --speed 4 --port 7600 &
node dashboard/bridge/server.mjs --runtime 127.0.0.1:7600 --port 8080
```

## Environment notes (development container)

* The PlatformIO registry returned 403. scons was installed by hand, and the
  firmware libraries are vendored via git (`scripts/fetch_firmware_libs.sh`,
  `*_vendored` envs).
* open-meteo.com and the ECCC API were unreachable.
* A git bundle backup is kept at `/mnt/project-files/stormguard/stormguard.bundle`.
