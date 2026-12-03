// SPDX-License-Identifier: Apache-2.0
#include "stormguard/supervisor.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace sg {

const char* event_severity_name(EventSeverity s) {
  switch (s) {
    case EventSeverity::Info: return "info";
    case EventSeverity::Warning: return "warning";
    case EventSeverity::Critical: return "critical";
  }
  return "?";
}

const char* mode_reason_name(ModeReason r) {
  switch (r) {
    case ModeReason::Hazard: return "hazard";
    case ModeReason::LinkLoss: return "link_loss";
    case ModeReason::EStop: return "estop";
    case ModeReason::Startup: return "startup";
    case ModeReason::DriverFault: return "driver_fault";
    case ModeReason::LineLost: return "line_lost";
  }
  return "?";
}

void EventLog::push(Micros t, EventSeverity s, const char* code, const char* fmt, ...) {
  Event& e = ring_[next_ % kCapacity];
  e.t = t;
  e.severity = s;
  std::snprintf(e.code, sizeof e.code, "%s", code);
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(e.text, sizeof e.text, fmt, ap);
  va_end(ap);
  ++next_;
}

const Event* EventLog::get(std::uint64_t seq) const {
  if (seq >= next_ || next_ - seq > kCapacity) return nullptr;
  return &ring_[seq % kCapacity];
}

Micros Supervisor::recovery_remaining(Micros now) const {
  if (severity(pending_) >= severity(mode_)) return 0;
  const Micros hold = mode_ == Mode::EStop ? cfg_.estop_recover_hold : cfg_.recover_hold;
  const Micros left = hold - (now - pending_since_);
  return left > 0 ? left : 0;
}

Mode Supervisor::update(const SupervisorInputs& in, Micros now, EventLog& log) {
  // Determine the target mode and why.
  Mode target = in.recommended;
  ModeReason why = ModeReason::Hazard;
  if (!in.link_alive || in.mcu_failsafe) {
    target = Mode::SafeStop;
    why = ModeReason::LinkLoss;
  }
  if (in.line_lost) {
    target = Mode::SafeStop;
    why = ModeReason::LineLost;
  }
  if (in.driver_fault) {
    target = Mode::SafeStop;
    why = ModeReason::DriverFault;
  }
  if (in.estop) {
    target = Mode::EStop;
    why = ModeReason::EStop;
  }

  if (!started_) {
    started_ = true;
    since_ = now;
    pending_ = target;
    pending_since_ = now;
  }

  if (target != pending_) {
    pending_ = target;
    pending_since_ = now;
  }

  const auto switch_to = [&](Mode m, ModeReason r) {
    const Mode old = mode_;
    mode_ = m;
    reason_ = r;
    since_ = now;
    const bool worse = severity(m) > severity(old);
    const EventSeverity sev = m == Mode::EStop || m == Mode::SafeStop
                                  ? EventSeverity::Critical
                                  : (worse ? EventSeverity::Warning : EventSeverity::Info);
    log.push(now, sev, "mode", "%s -> %s (%s)", mode_name(old), mode_name(m),
             mode_reason_name(r));
  };

  if (target == mode_) {
    reason_ = why;
    return mode_;
  }

  if (severity(target) > severity(mode_)) {
    // Escalation: E-stop and link loss act immediately; hazard escalations
    // are debounced to reject single-sample glitches.
    const bool immediate = why != ModeReason::Hazard;
    if (immediate || now - pending_since_ >= cfg_.escalate_debounce) switch_to(target, why);
  } else {
    // De-escalation: the lower target must hold continuously.
    const Micros hold =
        mode_ == Mode::EStop ? cfg_.estop_recover_hold : cfg_.recover_hold;
    if (now - pending_since_ >= hold) switch_to(target, why);
  }
  return mode_;
}

}  // namespace sg
