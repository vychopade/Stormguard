// SPDX-License-Identifier: Apache-2.0
// Scenario files (.scn): a deterministic, seeded timeline of environmental
// changes, forecasts, fault injections and expectations. Format reference:
// docs/SIMULATION.md.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "stormguard/types.hpp"

namespace sg::sim {

struct ScenarioStep {
  double t = 0.0;             ///< seconds from scenario start
  std::string action;         ///< set | ramp | forecast | fault | clear | estop | expect | note
  std::map<std::string, std::string> args;
  std::string positional;     ///< e.g. "on"/"off" for estop, target for fault
  int line = 0;
};

struct Scenario {
  std::string name = "unnamed";
  std::string description;
  std::uint64_t seed = 1;
  double duration = 60.0;
  std::string profile = "bench";    ///< "bench" (single wheel) or "vehicle" (car + roadside weather unit)
  std::vector<ScenarioStep> steps;  ///< sorted by time (stable)
};

struct ParseError {
  int line = 0;
  std::string message;
};

/// Parses scenario text. On failure returns nullopt and fills `err`.
std::optional<Scenario> parse_scenario(const std::string& text, ParseError& err);
std::optional<Scenario> load_scenario(const std::string& path, ParseError& err);

}  // namespace sg::sim
