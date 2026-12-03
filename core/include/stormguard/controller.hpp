// SPDX-License-Identifier: Apache-2.0
// Wheel speed controller: mode-dependent speed cap and acceleration limit,
// then feed-forward + PI with anti-windup. Output is a bounded PWM request;
// the MCU independently re-applies its own limits (defence in depth).
#pragma once

#include "stormguard/config.hpp"
#include "stormguard/envelope.hpp"
#include "stormguard/types.hpp"

namespace sg {

struct ControlOutput {
  float demand_rpm = 0.0f;    ///< operator request
  float cap_rpm = 0.0f;       ///< mode speed cap
  float setpoint_rpm = 0.0f;  ///< after cap and slew limiting
  float measured_rpm = 0.0f;
  float pwm = 0.0f;           ///< -1000..1000
  bool motor_enable = false;
};

class SpeedController {
 public:
  explicit SpeedController(const ControlConfig& cfg) : cfg_(cfg) {}

  /// `dt_s` is the measured time since the previous call (not the nominal
  /// period) so that jitter does not distort the integral or the slew limit.
  /// With `env`, driving modes (Normal..Severe) use the envelope's speed and
  /// acceleration limits instead of the fixed per-mode table; SafeStop and
  /// EStop are unchanged.
  ControlOutput step(Mode mode, float demand_rpm, float measured_rpm, bool measured_valid,
                     float dt_s, const Envelope* env = nullptr);
  void reset();
  float setpoint() const { return setpoint_; }

 private:
  const ControlConfig& cfg_;
  float setpoint_ = 0.0f;
  float integral_ = 0.0f;
};

}  // namespace sg
