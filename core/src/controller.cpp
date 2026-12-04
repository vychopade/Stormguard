// SPDX-License-Identifier: Apache-2.0
#include "stormguard/controller.hpp"

#include <cmath>

#include "stormguard/signal.hpp"

namespace sg {

void SpeedController::reset() {
  setpoint_ = 0.0f;
  integral_ = 0.0f;
}

ControlOutput SpeedController::step(Mode mode, float demand_rpm, float measured_rpm,
                                    bool measured_valid, float dt_s, const Envelope* env) {
  ControlOutput o;
  dt_s = clampf(dt_s, 0.0f, 0.1f);  // a long stall must not cause a huge step
  const auto& lim = cfg_.limits[static_cast<std::size_t>(mode)];
  o.demand_rpm = clampf(demand_rpm, -cfg_.max_rpm, cfg_.max_rpm);
  const bool driving = mode != Mode::SafeStop && mode != Mode::EStop;
  o.cap_rpm = (env && driving) ? env->cap_rpm : cfg_.max_rpm * lim.speed_cap;
  o.measured_rpm = measured_rpm;

  if (mode == Mode::EStop) {
    // Motor power is physically removed; hold everything at zero so that
    // recovery starts from rest instead of a wound-up integrator.
    reset();
    o.motor_enable = false;
    return o;
  }

  float target = clampf(o.demand_rpm, -o.cap_rpm, o.cap_rpm);
  const float accel = mode == Mode::SafeStop ? cfg_.safe_stop_decel_rpm_s
                                             : ((env && driving) ? env->accel_rpm_s : lim.accel_rpm_s);
  // Decelerating toward a lower cap is always allowed at least at the
  // safe-stop rate, so a mode change can never be delayed by a gentle ramp.
  const bool slowing = std::fabs(target) < std::fabs(setpoint_);
  const float rate = slowing ? std::fmax(accel, cfg_.safe_stop_decel_rpm_s) : accel;
  const float max_step = rate * dt_s;
  setpoint_ += clampf(target - setpoint_, -max_step, max_step);
  o.setpoint_rpm = setpoint_;

  if (!measured_valid) {
    // Without speed feedback, run open-loop feed-forward only, and never
    // above the Degraded cap.
    integral_ = 0.0f;
    const float cap = cfg_.max_rpm * cfg_.limits[static_cast<std::size_t>(Mode::Degraded)].speed_cap;
    o.pwm = clampf(cfg_.kff * clampf(setpoint_, -cap, cap), -cfg_.pwm_limit, cfg_.pwm_limit);
    o.motor_enable = mode != Mode::SafeStop || std::fabs(setpoint_) > 0.5f;
    return o;
  }

  const float err = setpoint_ - measured_rpm;
  const float unsat = cfg_.kff * setpoint_ + cfg_.kp * err + cfg_.ki * (integral_ + err * dt_s);
  // Conditional integration anti-windup.
  if (std::fabs(unsat) < cfg_.pwm_limit) integral_ += err * dt_s;
  float pwm = cfg_.kff * setpoint_ + cfg_.kp * err + cfg_.ki * integral_;
  pwm = clampf(pwm, -cfg_.pwm_limit, cfg_.pwm_limit);

  if (mode == Mode::SafeStop && std::fabs(setpoint_) < 0.5f && std::fabs(measured_rpm) < 2.0f) {
    // Standstill reached: de-energise and clear state.
    pwm = 0.0f;
    integral_ = 0.0f;
    o.motor_enable = false;
  } else {
    o.motor_enable = true;
  }
  // Never drive against the commanded direction when the setpoint is ~0.
  if (std::fabs(setpoint_) < 0.5f && pwm * measured_rpm > 0.0f) pwm = 0.0f;
  o.pwm = pwm;
  return o;
}

}  // namespace sg
