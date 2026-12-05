// SPDX-License-Identifier: Apache-2.0
// libFuzzer target: operator command text (the console, the bridge and
// /dev/stormguard all end in parse_flat_json + apply_operator_command).
// Invariant: text alone never arms the car or selects a driving mode, so a
// fuzzer that finds a way to do it has found a safety bug (abort).
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>

#include "stormguard/control_core.hpp"
#include "stormguard/telemetry.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  using namespace sg;
  static CoreConfig cfg = [] {
    CoreConfig c;
    apply_vehicle_profile(c);
    return c;
  }();
  auto core = std::make_unique<ControlCore>(cfg, DataSource::Simulation);
  // One command per line, as the bridge and telemetryd deliver them.
  const std::string text(reinterpret_cast<const char*>(data), size);
  std::size_t start = 0;
  int cycle = 0;
  while (start <= text.size()) {
    std::size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(start, end - start);
    if (auto j = parse_flat_json(line)) {
      // "arm" is a legitimate command; the invariant is that nothing arms
      // without one, and nothing drives while a fault latch holds.
      if (j->count("cmd") && (*j)["cmd"] == "arm") return 0;
      std::string err;
      apply_operator_command(*core, *j, from_ms(20 * cycle), err);
    }
    core->tick(from_ms(20 * cycle));
    ++cycle;
    start = end + 1;
  }
  if (core->op().armed() || core->op().mode() != DriveMode::Stopped) std::abort();
  return 0;
}
