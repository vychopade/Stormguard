# Progress

Last updated: 2026-12-04. Direction: the vehicle (`docs/VEHICLE.md`). The repository is public at
github.com/vychopade/stormguard (Apache-2.0); CI runs on every push to main.

## Verified (actually executed)

| What | How it was checked | Result |
|---|---|---|
| Unit tests | `sg_tests` (gcc, Release), 2026-12-04 | 101 unit test cases pass (operating modes, MCU sequence window, lateral limit, line search, seeded fuzzing of the decoder and command parser added in the hardening pass) |
| Hardening pass (2026-12-04) | `scripts/validate_all.sh --tidy` in the development container | Release, ASan + UBSan and clang: 28 / 28 ctest entries each; QNX stub type-check; dashboard tests and build; clang-tidy (bugprone, clang-analyzer) clean on `core/`. New scenarios `vehicle_manual` and `vehicle_link_faults` with exact replays. Host and simulation |
| Hardening pass on QNX (2026-12-04, **VM**) | Fresh CMake build with SDP 8.0 on the owner's PC, `-Werror`; x86_64 QNX 8.0 VM (VirtualBox) with `sg-simlink` | aarch64le and x86_64 built with 0 warnings, no source changes; `sg_tests` 101 test cases, 0 failed; `qnx_features_test.sh` 12 PASS / 0 FAIL; started with `--demand 80` and 80 written to `/dev/stormguard/demand_rpm`, the car stayed STOPPED and disarmed for 19 s at 0 rpm; `--stand` checks pass; `sg-ipcbench` and control-thread CPU measured (`docs/BENCHMARKS.md`). Transcript: `benchmarks/results/qnx-vm-hardening-2026-12-04.txt`. Not yet on the Pi |
| Scenario tests | 10 scenarios (6 bench, 4 vehicle: track, obstacle, faults, freeze), all `expect` lines | pass |
| Exact replay | `replay_*` ctest entries via `scripts/compare_runs.py`, including recorded RWU frames | 10 / 10 identical |
| Predictive vs reactive A/B | `policy_ab` ctest entry (`scripts/eval_policies.py --check`, 75 % of reactive safe mobility), with IR and again with every scenario forced to no IR | pass; the car in freezing drizzle with the roadside unit as built (no IR): overspeed 4850.9 → 1.5 rpm·s at 81 % safe mobility (sim) |
| Sanitizers | `build-asan` (ASan + UBSan), same suite, 2026-12-04 | 24 / 24 ctest entries pass (re-run 2026-12-04 with the calibration options and the hardware-tool test) |
| Clang | Release build with clang++, `-Werror`, 2026-12-04 | 24 / 24 pass |
| QNX sources | `scripts/check_qnx_syntax.sh` (stub headers, g++), including the `--vehicle` RWU listener | type-check passes. **This is not a QNX build** |
| QNX build | `scripts/qnx/build_direct.sh` with QNX SDP 8.0 on Windows (q++ `-Vgcc_ntoaarch64le`, gcc 12.2.0, Release, `-Werror`), 2026-12-04 | `sg-controld`, `sg-telemetryd`, `sg-load`, `sg_tests` compile and link for aarch64le, 0 warnings. Same result with CMake 4.5.1 + Ninja (`scripts/build_qnx.sh` configuration, `build-qnx/`). **Not run on a target.** |
| QNX unit tests | `sg_tests` in an SDP 8.0 x86_64 QNX VM (VirtualBox, `mkqnximage`), 2026-12-04 | 69 / 69 pass (`benchmarks/results/qnx-vm-tests-2026-12-04.txt`). **VM, not a Pi** |
| QNX runtime in a VM | `sg-controld --vehicle` against `sg-simlink` (simulated car on a pty) + forwarded RWU frames over TCP 7601; timing matrix `scripts/qnx/vm_bench.sh 2` | Runs; reaches normal mode; FIFO 40 under 4 × FIFO 30 load: p99 wake 285 µs, 0 misses in 5,999 cycles; idle VM runs unreliable (`docs/BENCHMARKS.md`). **VM, not a Pi** |
| QNX resource manager, supervisor, least privilege | `scripts/qnx/qnx_features_test.sh 1000:1000` in the same VM, 2026-12-04; aarch64le and x86_64 builds with SDP 8.0, `-Werror`, 0 warnings | All checks PASS on the second run (`/dev/stormguard` files, rejected bad writes, blocking event stream, all three daemons at uid 1000 with abilities locked, `kill -9` restarts, a `SIGSTOP`ped controller detected as hung after 294 ms and restarted). The first run found 3 bugs, fixed: an include-order build error, `sg-devd` not reconnecting after a controller restart, and interleaved log lines. `sg_tests` 77/77 on the VM (`benchmarks/results/qnx-vm-features-2026-12-04.txt`, `qnx-vm-tests-2026-12-04-r2.txt`). **VM, not a Pi** |
| Firmware | `pio run -e car_vendored -e car_motoron_vendored -e rwu_vendored -e pico2_vendored` (2026-12-04, after the L298N became the default `car` build) | All four build. Car (L298N): RAM 2.0 %, flash 1.2 % |
| Dashboard | `npm test` (8 tests: weather gateway, RWU frame splitter and serial→TCP forwarding against a file and a local socket), `npm run build` (tsc + vite) | pass |
| Console end to end | sg-sim (vehicle profile) → bridge → browser; redesigned console (2026-12-04) renders in both themes and at phone width with no console errors; runtime-disconnected banner checked | Works. Screenshots in `docs/img/` (vehicle freeze scenario at about 2:02; before: `console-before-redesign.png`) |
| Bench report tool | `scripts/bench/test_report.py` on a hand-written fixture | pass |
| Hardware tools | `hw_tools` ctest (`scripts/hw/test_hw_tools.py`): `sgframes.py` decodes a sim `.sglog`, finds the E-stop transitions and latency, counts a corrupted frame as a CRC error; `rwu_forward.py` against a pty (20/20 frames identical), 2026-12-04 | pass. **Sim data and a pty, not a real Pico** |
| Calibration options | `sg-controld --line-white/--line-black/--wheel-mm/--track-mm/--wet-raw/--envelope` (`hw_calibration.hpp`), unit test in `test_vehicle.cpp`; QNX side built with SDP 8.0 on Windows (`build_direct.sh` aarch64le, `build_qnx.sh` aarch64le and x86_64, `-Werror`), 2026-12-04 | pass: all six targets link, 0 warnings, all six option strings present in each `sg-controld`. **Not yet run on a target** |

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

## Purchases (2026-12-04, final)

Exact lists in `hardware/PURCHASING_GUIDE.md` §0; assembly in arrival
order in `hardware/BUILD_GUIDE.md`. **Digi-Key:** FIT0450 ×2, VL53L1X + 2
STEMMA cables, Omron E-stop + box, PC817, P6KE12A, fuse holder, 1N4148,
100 µF caps, SparkFun resistor kit. **PiShop:** Pi 5 1 GB starter kit,
2 × Pico 2, BME280, DS18B20, YL-69, Active Cooler. **Amazon.ca:** DUTTY
TCRT5000 ×10 (AO on 3V3), SazkJere TT motors + 65 mm wheels + L298N (the
car driver; `car` is the L298N build), QTEATAK AA holders (2 × 3×AA in
series), ELEGOO EL-CK-003 kit, BOJACK 3 A slow-blow fuses, Pawfly M3
standoffs. **University:** second breadboard, F-M jumpers. **Local:**
home-made two-plate chassis (plywood/acrylic ~250 × 150 mm), corner
braces + M3 screws for the motors, 1.5 in caster, hook-up wire, Wago
221-415 ×2 + 221-413 ×4, NiMH cells + charger, power bank, micro-USB data
cables, thermal paste, tape, tile, poster board. Pololu, Mouser and
RobotShop were dropped (shipping cost, backorders).

Unverified until the parts arrive: TT wheel fit on the FIT0450 shaft and
the FIT0450 cable ends; caster height; QNX on the 1 GB Pi 5.

## Not yet verified

* **The hardening pass on QNX** (operating modes, manual driving, CPU and
  skipped-slot timing, `sg-ipcbench`): stub type-check only. Next: qcc
  build and `sg_tests` in the QNX VM, then `sg-ipcbench` idle and under
  `sg-load`.
* **Manual driving and the lateral-acceleration limit on the car**
  (0.8 m/s² dry is an estimate) and the bounded line search on real tape.
* **The MCU sequence window in the firmware on a Pico** (same source as the
  simulated MCU, which is tested).

* **Running on a Pi under QNX.** The binaries build with SDP 8.0
  (2026-12-04) and run in an x86_64 QNX VM, but have never run on a Pi;
  `sg_tests` has run on QNX only in that VM. The RWU
  TCP listener has run only in the VM (frames from sg-simlink). 230400/460800 baud on the Pi 5 UART
  driver is untested (default is 115200).
* **Firmware on a real Pico 2.** `car` and `rwu` compile but have never been
  flashed. L298N, VL53L1X, TCRT5000 line sensors (sensing height, polarity),
  encoder signs, motor directions, the 0.5 s stall cut,
  the `H` hang test, lamps and watchdogs are unverified on hardware.
* **The bridge reading a real RWU over USB.** Tested only against a file
  standing in for the serial device.
* **Any vehicle behaviour on hardware** (AC-1 to AC-11). The car exists only
  in simulation; all parts were ordered 2026-12-04 and arrive Dec 5–9.
* **The DS18B20 lag time constant** (`contact_lag_tau_s`, 12 s estimate) on
  the real tile (`docs/CALIBRATION.md` §1b). The roadside unit is built
  without an IR sensor; the no-IR path has run only in simulation.
* **GitHub Actions** runs green on main (first runs 2026-12-04); this file
  lists only what was run by hand.
* **Open-Meteo fetch.** It could not be reached from the development
  container. The gateway was built from the API documentation and tested
  against a fixture.
* **Prices, stock and delivery dates** marked "estimate" in the purchasing
  guide, the X2 chassis' fit for the FIT0450 shaft and the Pi under QNX with
  the Active Cooler (fan control unknown).
* **Any QNX timing number on the Pi.** The only numbers are from the x86_64
  VM (`docs/BENCHMARKS.md`).

* **The hardware guides** in `docs/hardware/` (2026-12-04) were written
  before the parts arrived; none of their steps or tests has been carried
  out. Open physical checks are listed in `CLAUDE.md` (Hardware integration).

## Next steps

See `PROJECT_PLAN.md`. M1 is done (all parts ordered Dec 4). Next is M3:
running `sg_tests` on the Pi under QNX the day the Pi arrives.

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
