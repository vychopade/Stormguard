// SPDX-License-Identifier: Apache-2.0
// Operating modes of the car (STOPPED, MANUAL, AUTONOMOUS line following),
// the arming procedure and the fault latch.
//
// This sits *above* the safety ladder (Supervisor: NORMAL .. E-STOP), not in
// place of it. The ladder says how fast the car may go; the operating mode
// says whether, and by whose command, it moves at all. Both modes feed the
// same guidance, envelope, obstacle governor, speed controller and MCU
// limits, so a manual command can never bypass a safety restriction.
//
// Rules (docs/OPERATING_MODES.md):
//  * Start-up, every controller restart and every reconnect begin STOPPED
//    and disarmed. Nothing moves until an operator sends `arm` and then
//    selects MANUAL or AUTO.
//  * A critical condition (E-stop, sensor-link loss, motor-driver fault,
//    line lost in AUTO, operator lost in MANUAL) drops to STOPPED and
//    disarms, recording the cause (the latch). The car does not resume by
//    itself when the cause clears.
//  * `arm` is refused while the safety ladder is in SAFE STOP or E-STOP,
//    i.e. until the cause has cleared and the ladder's recovery hold passed.
//  * MANUAL uses a dead-man: the console streams commands while a key or
//    button is held; a gap of `manual_deadman` zeroes the request, a gap of
//    `manual_lost` drops to STOPPED and disarms.
//
// Pure, allocation-free, deterministic.
#pragma once

#include <cstdint>

#include "stormguard/config.hpp"
#include "stormguard/supervisor.hpp"
#include "stormguard/types.hpp"

namespace sg {

enum class DriveMode : std::uint8_t { Stopped = 0, Manual, Auto, Count };
const char* drive_mode_name(DriveMode m);
/// Parses "stopped" | "manual" | "auto" (also "autonomous"); false if unknown.
bool drive_mode_from(const char* s, DriveMode& out);

/// Why the car was last stopped and disarmed.
enum class LatchCause : std::uint8_t {
  None = 0,       ///< armed, or disarmed by the operator
  Startup,        ///< process (re)started: never armed yet
  EStop,
  LinkLoss,
  DriverFault,
  LineLost,       ///< AUTO could not recover the line within the search window
  OperatorLost,   ///< MANUAL: no operator command for manual_lost
};
const char* latch_cause_name(LatchCause c);

/// Result of an operator command. `ok` false carries a reason for the UI.
struct OpResult {
  bool ok = true;
  char why[96] = {};
};

struct OperatorStatus {
  DriveMode mode = DriveMode::Stopped;
  bool armed = false;
  LatchCause latch = LatchCause::Startup;
  float throttle = 0.0f;       ///< manual, -1..1 as last received
  float turn = 0.0f;           ///< manual, -1 (left) .. +1 (right)
  float speed = 0.5f;          ///< manual speed scale 0..1 (console slider)
  bool deadman_released = true;///< manual request currently zero because commands stopped
  Micros manual_age = -1;      ///< time since the last manual command (-1: none)
  std::uint32_t arms = 0, latches = 0, rejected = 0;
};

class OperatorControl {
 public:
  explicit OperatorControl(const OperatorConfig& cfg) : cfg_(cfg) {}

  /// `ladder` is the supervisor's current mode; `remaining` its recovery
  /// time left (for the refusal message).
  OpResult arm(Mode ladder, ModeReason why, Micros remaining, bool link_alive, Micros now, EventLog& log);
  OpResult disarm(Micros now, EventLog& log);
  OpResult set_mode(DriveMode m, Micros now, EventLog& log);
  /// One manual command (throttle and turn in -1..1, speed 0..1, < 0 keeps).
  OpResult manual(float throttle, float turn, float speed, Micros now, EventLog& log);

  /// Once per control cycle, after the supervisor. Applies the fault latch
  /// and the dead-man. `line_lost` is the guidance flag (AUTO only).
  void update(Mode ladder, ModeReason why, bool line_lost, Micros now, EventLog& log);

  DriveMode mode() const { return st_.mode; }
  bool armed() const { return st_.armed; }
  /// Manual request after the dead-man: forward fraction -1..1 and turn -1..1.
  float manual_forward() const { return st_.deadman_released ? 0.0f : st_.throttle * st_.speed; }
  float manual_turn() const { return st_.deadman_released ? 0.0f : st_.turn; }
  const OperatorStatus& status() const { return st_; }
  OperatorStatus status_at(Micros now) const;

 private:
  void latch(LatchCause c, Micros now, EventLog& log);

  const OperatorConfig& cfg_;
  OperatorStatus st_{};
  Micros last_manual_ = -1;
};

}  // namespace sg
