# Console against the car's Pi 5, simulated car (PI-SIMCAR), 2026-12-07

Main 1fe93ba built for aarch64le, deployed to the car's Raspberry Pi 5
(4 GB, QNX 8.0 QSTI), `sg_tests` 106/106 (`../qnx-tests-20261206-2040.txt`),
started with `sh start_stormguard.sh --sim`. Bridge on the laptop:
`node dashboard/bridge/server.mjs --runtime 192.168.1.137:7600`, over Wi-Fi.
The top bar shows **QNX · SIMULATED CAR**: real QNX processes and real
timing, car simulated by `sg-simlink` (no Pico). Screenshots from the
browser pane at 1600 × 1000, saved downscaled to 800 × 500.

* `live.jpg`: Live view, stopped and disarmed.
* `diagnostics.jpg`: control-loop timing, QNX process table (supervisor,
  uid 1000), channel counters, link counters.
* `benchmarks.jpg`: the 20-minute Pi table from `../pi-long-20261206/`.
