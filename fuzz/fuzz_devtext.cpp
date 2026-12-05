// SPDX-License-Identifier: Apache-2.0
// libFuzzer target: writes to /dev/stormguard/demand_rpm (sg-devd).
// Invariant: an accepted write is a finite rpm inside 0..max.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "devtext.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto r = sg::devtext::parse_demand(reinterpret_cast<const char*>(data), size, 110.0f);
  if (r.ok) {
    const auto p = r.command.find("\"rpm\":");
    if (p == std::string::npos) std::abort();
    const double v = std::atof(r.command.c_str() + p + 6);
    if (!std::isfinite(v) || v < 0.0 || v > 110.0) std::abort();
  }
  return 0;
}
