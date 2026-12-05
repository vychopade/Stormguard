// SPDX-License-Identifier: Apache-2.0
// libFuzzer target: the scenario file parser (scenarios/*.scn).
#include <cstddef>
#include <cstdint>
#include <string>

#include "scenario.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  sg::sim::ParseError err;
  (void)sg::sim::parse_scenario(std::string(reinterpret_cast<const char*>(data), size), err);
  return 0;
}
