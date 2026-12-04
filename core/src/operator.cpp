// SPDX-License-Identifier: Apache-2.0
#include "stormguard/operator.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "stormguard/signal.hpp"

namespace sg {

const char* drive_mode_name(DriveMode m) {
  switch (m) {
    case DriveMode::Stopped: return "stopped";
    case DriveMode::Manual: return "manual";
    case DriveMode::Auto: return "auto";
    case DriveMode::Count: break;
  }
  return "?";
}

bool drive_mode_from(const char* s, DriveMode& out) {
  if (!s) return false;
  if (std::strcmp(s, "stopped") == 0 || std::strcmp(s, "stop") == 0) out = DriveMode::Stopped;
  else if (std::strcmp(s, "manual") == 0) out = DriveMode::Manual;
  else if (std::strcmp(s, "auto") == 0 || std::strcmp(s, "autonomous") == 0) out = DriveMode::Auto;
  else return false;
  return true;
}

const char* latch_cause_name(LatchCause c) {
  switch (c) {
    case LatchCause::None: return "none";
    case LatchCause::Startup: return "startup";
    case LatchCause::EStop: return "estop";
    case LatchCause::LinkLoss: return "link_loss";
    case LatchCause::DriverFault: return "driver_fault";
    case LatchCause::LineLost: return "line_lost";
    case LatchCause::OperatorLost: return "operator_lost";
  }
  return "?";
}

namespace {
OpResult refuse(OperatorStatus& st, const char* fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
OpResult refuse(OperatorStatus& st, const char* fmt, ...) {
  OpResult r;
  r.ok = false;
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(r.why, sizeof r.why, fmt, ap);
  va_end(ap);
  ++st.rejected;
  return r;
}

LatchCause cause_for(ModeReason why) {
  switch (why) {
    case ModeReason::EStop: return LatchCause::EStop;
    case ModeReason::LinkLoss: return LatchCause::LinkLoss;
    case ModeReason::DriverFault: return LatchCause::DriverFault;
    case ModeReason::LineLost: return LatchCause::LineLost;
    case ModeReason::Hazard:
    case ModeReason::Startup: break;
  }
  return LatchCause::None;
}
}  // namespace

OpResult OperatorControl::arm(Mode ladder, ModeReason why, Micros remaining, bool link_alive, Micros now,
                              EventLog& log) {
  if (st_.armed) return OpResult{};
  if (!link_alive) return refuse(st_, "cannot arm: no link to the motor controller");
  if (ladder == Mode::SafeStop || ladder == Mode::EStop) {
    if (remaining > 0)
      return refuse(st_, "cannot arm: %s (%s), clears in %.1f s if the cause stays away", mode_name(ladder),
                    mode_reason_name(why), to_seconds(remaining));
    return refuse(st_, "cannot arm: %s (%s) is still active", mode_name(ladder), mode_reason_name(why));
  }
  st_.armed = true;
  st_.latch = LatchCause::None;
  ++st_.arms;
  log.push(now, EventSeverity::Info, "armed", "Armed by operator; select MANUAL or AUTO to drive");
  return OpResult{};
}

OpResult OperatorControl::disarm(Micros now, EventLog& log) {
  const bool was = st_.armed || st_.mode != DriveMode::Stopped;
  st_.armed = false;
  st_.mode = DriveMode::Stopped;
  st_.throttle = st_.turn = 0.0f;
  st_.deadman_released = true;
  if (was) log.push(now, EventSeverity::Info, "disarmed", "Stopped and disarmed by operator");
  return OpResult{};
}

OpResult OperatorControl::set_mode(DriveMode m, Micros now, EventLog& log) {
  if (m == DriveMode::Count) return refuse(st_, "unknown mode");
  if (m == st_.mode) return OpResult{};
  if (m != DriveMode::Stopped && !st_.armed)
    return refuse(st_, "cannot enter %s: not armed (last stop: %s)", drive_mode_name(m),
                  latch_cause_name(st_.latch));
  const DriveMode old = st_.mode;
  st_.mode = m;
  // Every mode entry starts from a zero manual request: a key still held
  // in the browser must be pressed again (no motion carried across).
  st_.throttle = st_.turn = 0.0f;
  st_.deadman_released = true;
  // The lost-operator clock starts at mode entry, so MANUAL entered from a
  // console that then disappears still disarms.
  last_manual_ = m == DriveMode::Manual ? now : -1;
  log.push(now, EventSeverity::Info, "drive_mode", "%s -> %s (operator)", drive_mode_name(old), drive_mode_name(m));
  return OpResult{};
}

OpResult OperatorControl::manual(float throttle, float turn, float speed, Micros now, EventLog&) {
  if (st_.mode != DriveMode::Manual) return refuse(st_, "manual command ignored: mode is %s", drive_mode_name(st_.mode));
  // NaN or out-of-range values are clamped, never trusted.
  st_.throttle = throttle == throttle ? clampf(throttle, -1.0f, 1.0f) : 0.0f;
  st_.turn = turn == turn ? clampf(turn, -1.0f, 1.0f) : 0.0f;
  if (speed >= 0.0f && speed == speed) st_.speed = clampf(speed, 0.0f, 1.0f);
  st_.deadman_released = false;
  last_manual_ = now;
  return OpResult{};
}

void OperatorControl::latch(LatchCause c, Micros now, EventLog& log) {
  const DriveMode old = st_.mode;
  st_.mode = DriveMode::Stopped;
  st_.armed = false;
  st_.latch = c;
  st_.throttle = st_.turn = 0.0f;
  st_.deadman_released = true;
  ++st_.latches;
  log.push(now, EventSeverity::Critical, "latched",
           "%s -> stopped and disarmed (%s). Clear the cause, then ARM to drive again", drive_mode_name(old),
           latch_cause_name(c));
}

void OperatorControl::update(Mode ladder, ModeReason why, bool line_lost, Micros now, EventLog& log) {
  // Fault latch: any stop the ladder imposes for a system reason disarms.
  // (Hazard-driven caps never reach SafeStop on the car; Startup is the
  // initial state, which is already disarmed.)
  if ((ladder == Mode::SafeStop || ladder == Mode::EStop) && (st_.armed || st_.mode != DriveMode::Stopped)) {
    LatchCause c = cause_for(why);
    if (c != LatchCause::None) {
      latch(c, now, log);
      return;
    }
  }
  if (st_.mode == DriveMode::Auto && line_lost) {
    latch(LatchCause::LineLost, now, log);
    return;
  }
  if (st_.mode == DriveMode::Manual) {
    const Micros age = last_manual_ < 0 ? -1 : now - last_manual_;
    st_.manual_age = age;
    if (age >= 0 && age > cfg_.manual_lost) {
      latch(LatchCause::OperatorLost, now, log);
      return;
    }
    if (!st_.deadman_released && age > cfg_.manual_deadman) {
      st_.deadman_released = true;
      log.push(now, EventSeverity::Warning, "deadman", "No manual command for %lld ms: request set to zero",
               static_cast<long long>(age / kMicrosPerMs));
    }
  } else {
    st_.manual_age = -1;
  }
}

OperatorStatus OperatorControl::status_at(Micros now) const {
  OperatorStatus s = st_;
  s.manual_age = (st_.mode == DriveMode::Manual && last_manual_ >= 0) ? now - last_manual_ : -1;
  return s;
}

}  // namespace sg
