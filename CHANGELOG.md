# Changelog

## Unreleased

### 2026-12-03
* Portable safety core:
  * estimator with validation and spike confirmation;
  * explainable hazard engine with freeze-point prediction;
  * mode supervisor with debounced escalation and held recovery;
  * speed controller;
  * MCU safety logic;
  * COBS/CRC protocol.
* Simulator with scenario DSL and fault injection; five seeded scenarios.
* Exact record and replay for simulator logs.
* QNX runtime sources: `sg-controld`, `sg-telemetryd`, `sg-load`.
* Pico 2 firmware with MLX90614 and MLX90632 variants.
* Dashboard bridge with an offline-capable weather gateway; engineering console.
* Benchmark tooling, CI workflow, and the documentation set.
