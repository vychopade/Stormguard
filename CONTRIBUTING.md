# Contributing

* Build and test before committing: `cmake --build build && ctest --test-dir build`.
  Also run the sanitizer build (`-DSG_SANITIZE=ON`) for changes in `core/`.
* Warnings are errors (`SG_WERROR=ON` by default).
* `core/` must stay portable:
  * C++17;
  * no allocation in the control cycle;
  * no exceptions on the hot path;
  * trivially copyable structs for anything that crosses QNX IPC.
* Keep pin maps in `firmware/pico/src/car.cpp`, `rwu.cpp` and `docs/hardware/WIRING_GUIDE.md` in sync.
* Any change to a threshold in `config.hpp` must update `docs/HAZARD_MODEL.md`
  and any scenario expectations it affects.
* Never add illustrative numbers to the console or docs. Show "not measured"
  until a measurement exists.
* Each source file starts with `// SPDX-License-Identifier: Apache-2.0`.
