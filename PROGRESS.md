# Progress

Last updated: 2026-12-03. The repository is **local only**. Publishing to
GitHub waits for the owner's approval.

## Verified (actually executed)

| What | How it was checked | Result |
|---|---|---|
| Unit tests | `ctest --test-dir build` (gcc, Release) | 49 cases pass |
| Scenario tests | 5 scenarios, all `expect` lines | pass |
| Exact replay | `replay_*` ctest entries via `scripts/compare_runs.py` | 5 / 5 identical |
| Sanitizers | `build-asan` (ASan + UBSan), same suite | 11 / 11 ctest entries pass |
| Clang | Release build with clang++, `-Werror` | 11 / 11 pass |
| QNX sources | `scripts/check_qnx_syntax.sh` (stub headers, g++) | type-check passes. **This is not a QNX build** |
| Firmware | `pio run -e pico2_vendored` and `-e pico2_mlx90632_vendored` | Both build: RAM 2.0 % / 2.1 %, flash 1.2 % / 1.4 % |
| Dashboard | `npm test` (5 bridge/weather tests), `npm run build` (tsc + vite) | pass |
| Console end to end | sg-sim → bridge → browser; commands round trip (`set_demand`, `sim_set`, `fault`); disallowed command dropped | Works. Screenshots in `docs/img/` |
| Bench report tool | `scripts/bench/test_report.py` on a hand-written fixture | pass |

## Not yet verified

* **QNX build with SDP 8.0, and running on a Pi.** Never compiled with `qcc`.
* **Firmware on a real Pico 2.** It compiles but has never been flashed.
  Sensor drivers, encoder sign, lamps and watchdog are unverified on hardware.
* **MLX90632 temperature accuracy** on a wet, sub-zero tile.
* **GitHub Actions.** The workflow is written but has never run. The
  firmware job uses the PlatformIO registry, which was blocked in the
  development container.
* **Open-Meteo fetch.** It could not be reached from the development
  container. The gateway was built from the API documentation and tested
  against a fixture.
* **Prices** marked "estimate" in the purchasing guide.
* **Any QNX timing number.** None exist yet.

## Next steps

See `PROJECT_PLAN.md`, starting with M1 (hardware order, needs approval)
and M2 (QNX toolchain).

## Resume commands

```sh
cmake -S . -B build && cmake --build build -j && ctest --test-dir build
cmake -S . -B build-asan -DSG_SANITIZE=ON && cmake --build build-asan -j && ctest --test-dir build-asan
scripts/check_qnx_syntax.sh
(cd dashboard && npm ci && npm test && npm run build)
scripts/fetch_firmware_libs.sh && (cd firmware/pico && pio run -e pico2_mlx90632_vendored)

# live console in simulation
./build/sim/sg-sim scenarios/demo_full.scn --realtime --speed 4 --port 7600 --loop &
node dashboard/bridge/server.mjs --runtime 127.0.0.1:7600 --port 8080
```

## Environment notes (development container)

* The PlatformIO registry returned 403. scons was installed by hand, and the
  firmware libraries are vendored via git (`scripts/fetch_firmware_libs.sh`,
  `*_vendored` envs).
* open-meteo.com and the ECCC API were unreachable.
* A git bundle backup is kept at `/mnt/project-files/stormguard/stormguard.bundle`.
