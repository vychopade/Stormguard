// SPDX-License-Identifier: Apache-2.0
// Text served by sg-devd's /dev/stormguard files, and parsing of what is
// written to them. Portable (no QNX headers) so it is unit-tested on the host;
// qnx/devd/main.cpp is only the resource-manager glue.
//
// Every file is "key=value" lines, so any shell tool is a client:
//   cat /dev/stormguard/state
//   grep mu_assumed /dev/stormguard/envelope
//   echo 60 > /dev/stormguard/demand_rpm
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "stormguard/control_core.hpp"

namespace sg::devtext {

/// Mode, reason, hazard, the explanation sentence and link/RWU health.
std::string state(const Snapshot& s);
/// The safety envelope: assumed friction, caps, and why.
std::string envelope(const Snapshot& s);
/// Every input channel: value, unit, health, age.
std::string channels(const Snapshot& s);
/// Control-loop timing measured by sg-controld (microseconds).
std::string timing(const Snapshot& s);
/// One line per event: "<seq> <t_s> <severity> <code> <text>".
std::string event_line(const Event& e, std::uint64_t seq);

/// What a write to a control file means, as the command line sg-controld
/// accepts (the same allowlisted JSON schema the console uses).
struct WriteResult {
  bool ok = false;
  std::string command;  ///< flat JSON line for ipc::CommandRequest
  std::string error;    ///< reason, when !ok
};
/// demand_rpm: a number of wheel rpm, 0..max_rpm. Whitespace and one
/// trailing newline (from echo) are accepted; anything else is rejected.
WriteResult parse_demand(const char* data, std::size_t n, float max_rpm);
/// reset_timing: any write clears the timing statistics.
WriteResult parse_reset_timing();

}  // namespace sg::devtext
