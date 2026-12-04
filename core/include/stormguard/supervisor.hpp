// SPDX-License-Identifier: Apache-2.0
// Mode supervisor: turns the hazard engine's recommendation plus system-level
// faults (link loss, E-stop) into the active operating mode, with debounced
// escalation and held, controlled recovery.
#pragma once

#include <array>
#include <cstdint>

#include "stormguard/config.hpp"
#include "stormguard/types.hpp"

namespace sg {

enum class EventSeverity : std::uint8_t { Info = 0, Warning, Critical };
const char* event_severity_name(EventSeverity s);

struct Event {
  Micros t = 0;
  EventSeverity severity = EventSeverity::Info;
  char code[24] = {};
  char text[200] = {};
};

/// Fixed-size ring of recent events; consumers poll by sequence number.
class EventLog {
 public:
  static constexpr std::size_t kCapacity = 128;
  void push(Micros t, EventSeverity s, const char* code, const char* fmt, ...)
#if defined(__GNUC__)
      __attribute__((format(printf, 5, 6)))
#endif
      ;
  std::uint64_t next_seq() const { return next_; }
  /// Returns the event with sequence `seq` if still retained.
  const Event* get(std::uint64_t seq) const;

 private:
  std::array<Event, kCapacity> ring_{};
  std::uint64_t next_ = 0;
};

struct SupervisorInputs {
  Mode recommended = Mode::Normal;  ///< from HazardEngine
  bool link_alive = true;
  bool estop = false;               ///< E-stop contact open or motor power absent
  bool mcu_failsafe = false;
  bool driver_fault = false;        ///< motor driver reports a fault (overcurrent, overtemperature, UVLO)
  bool line_lost = false;           ///< car: track line not seen for the configured timeout
};

enum class ModeReason : std::uint8_t { Hazard = 0, LinkLoss, EStop, Startup, DriverFault, LineLost };
const char* mode_reason_name(ModeReason r);

class Supervisor {
 public:
  explicit Supervisor(const SupervisorConfig& cfg) : cfg_(cfg) {}

  /// Returns the active mode at `now`. Writes transitions to `log`.
  Mode update(const SupervisorInputs& in, Micros now, EventLog& log);

  Mode mode() const { return mode_; }
  ModeReason reason() const { return reason_; }
  Micros mode_since() const { return since_; }
  /// Remaining time before a pending de-escalation applies (0 if none).
  Micros recovery_remaining(Micros now) const;
  Mode pending_target() const { return pending_; }

 private:
  const SupervisorConfig& cfg_;
  Mode mode_ = Mode::SafeStop;
  ModeReason reason_ = ModeReason::Startup;
  Micros since_ = 0;
  Mode pending_ = Mode::SafeStop;
  Micros pending_since_ = 0;
  bool started_ = false;
};

}  // namespace sg
