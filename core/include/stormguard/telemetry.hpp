// SPDX-License-Identifier: Apache-2.0
// Telemetry serialisation (NDJSON) and operator-command parsing. This code
// runs only in non-real-time contexts (telemetry thread/process, simulator),
// so it is free to allocate.
#pragma once

#include <map>
#include <optional>
#include <string>

#include "stormguard/control_core.hpp"

namespace sg {

/// Static description of where the runtime is executing, shown in the UI.
struct RuntimeInfo {
  std::string platform;   ///< e.g. "qnx-8.0-aarch64", "linux-x86_64 (host)"
  std::string runtime;    ///< e.g. "sg-controld", "sg-sim"
  std::string scenario;   ///< scenario name for simulation/replay
  std::string sched;      ///< scheduling configuration label
};

std::string snapshot_json(const Snapshot& s, const RuntimeInfo& info);
std::string event_json(const Event& e, std::uint64_t seq, DataSource src);

/// Minimal flat JSON object: string, number and boolean values only.
using FlatJson = std::map<std::string, std::string>;
std::optional<FlatJson> parse_flat_json(const std::string& line);

double json_number(const FlatJson& j, const std::string& key, double fallback);
std::string json_string(const FlatJson& j, const std::string& key, const std::string& fallback = "");
bool json_bool(const FlatJson& j, const std::string& key, bool fallback);

/// Applies an operator command: {"cmd":"arm"}, {"cmd":"disarm"} (also
/// "stop"), {"cmd":"drive_mode","mode":"stopped|manual|auto"},
/// {"cmd":"manual","throttle":-1..1,"turn":-1..1,"speed":0..1}. Returns false
/// if `j` is not an operator command; otherwise `err` is empty on success or
/// says why it was refused. The same function serves sg-controld, sg-sim and
/// sg-replay, so a recorded run replays identically.
bool apply_operator_command(ControlCore& core, const FlatJson& j, Micros now, std::string& err);

/// Builds a Forecast from a {"cmd":"forecast",...} object.
Forecast forecast_from_json(const FlatJson& j, Micros now);

}  // namespace sg
