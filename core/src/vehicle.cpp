// SPDX-License-Identifier: Apache-2.0
#include "stormguard/vehicle.hpp"

#include <algorithm>
#include <cmath>

#include "stormguard/signal.hpp"

namespace sg {

LineReading read_line(const std::uint16_t (&raw)[proto::kLineChannels], const LineCalibration& cal,
                      float seen_threshold) {
  LineReading r;
  r.valid = true;
  float sum = 0.0f, peak = 0.0f;
  for (std::size_t i = 0; i < proto::kLineChannels; ++i) {
    const float span = cal.black[i] - cal.white[i];
    const float n = std::fabs(span) < 1.0f ? 0.0f : clampf((raw[i] - cal.white[i]) / span, 0.0f, 1.0f);
    r.darkness[i] = n;
    sum += n;
    peak = std::fmax(peak, n);
  }
  // All three dark at once is not the track tape (it is narrower than the
  // outer sensors' spacing): it is a lifted car (no reflection reads as black) or a cross mark. Either
  // way the position is meaningless, so it does not count as "line seen".
  const bool all_dark = r.darkness[0] >= seen_threshold && r.darkness[1] >= seen_threshold &&
                        r.darkness[2] >= seen_threshold;
  r.seen = peak >= seen_threshold && !all_dark;
  r.position = sum > 1e-3f ? clampf((r.darkness[2] - r.darkness[0]) / sum, -1.0f, 1.0f) : 0.0f;
  return r;
}

float stopping_distance_m(float v, float a, float t) {
  v = std::fabs(v);
  if (a <= 1e-4f) return v > 0 ? 1e9f : 0.0f;
  return v * t + v * v / (2.0f * a);
}

float max_speed_for_distance(float d, float a, float t) {
  if (d <= 0.0f || a <= 1e-4f) return 0.0f;
  // Solve v*t + v^2/(2a) = d for v >= 0.
  return a * (-t + std::sqrt(t * t + 2.0f * d / a));
}

void VehicleGuidance::reset() {
  have_line_ = false;
  line_last_seen_ = 0;
  last_update_ = 0;
  last_position_ = 0.0f;
  d_position_ = 0.0f;
  hold_ = false;
  clear_since_ = 0;
}

Guidance VehicleGuidance::update(const GuidanceInputs& in) {
  Guidance g;
  const bool first = last_update_ == 0;
  const float dt = first ? 0.02f : clampf(static_cast<float>(to_seconds(in.now - last_update_)), 1e-3f, 0.1f);
  last_update_ = in.now;
  if (first) line_last_seen_ = in.now;  // grace period from start-up

  // ---- line ----
  if (in.line.valid && in.line.seen) {
    if (have_line_) {
      const float raw_d = (in.line.position - last_position_) / dt;
      d_position_ += (raw_d - d_position_) * 0.3f;  // light low-pass on the derivative
    } else {
      d_position_ = 0.0f;
    }
    have_line_ = true;
    last_position_ = in.line.position;
    line_last_seen_ = in.now;
  }
  g.line_missing_for = in.now - line_last_seen_;
  g.line_lost = g.line_missing_for > cfg_.line_lost_timeout;

  // ---- forward speed ----
  const float pos = have_line_ ? last_position_ : 0.0f;
  float forward = std::fmax(0.0f, in.demand_rpm) * (1.0f - cfg_.curve_slowdown * std::fabs(pos));
  g.limiter = std::fabs(pos) > 0.15f ? "curve" : "demand";

  const float a_mps2 = rpm_to_mps(std::fmax(in.accel_rpm_s, 1.0f), cfg_.wheel_diameter_m);
  g.stop_distance_m = stopping_distance_m(rpm_to_mps(in.speed_rpm, cfg_.wheel_diameter_m), a_mps2,
                                          cfg_.obstacle_latency_s);
  if (!in.range_usable) {
    g.range_fallback = true;
    g.obstacle_cap_rpm = cfg_.range_fail_cap_rpm;
    hold_ = false;
    clear_since_ = 0;
  } else {
    g.free_m = in.range_m - cfg_.obstacle_margin_m;
    if (hold_) {
      if (in.range_m > cfg_.obstacle_margin_m + cfg_.obstacle_resume_m) {
        if (clear_since_ == 0) clear_since_ = in.now;
        if (in.now - clear_since_ >= cfg_.obstacle_clear_hold) hold_ = false;
      } else {
        clear_since_ = 0;
      }
    } else if (g.free_m <= 0.0f) {
      hold_ = true;
      clear_since_ = 0;
    }
    g.obstacle_cap_rpm =
        hold_ ? 0.0f
              : mps_to_rpm(max_speed_for_distance(g.free_m, a_mps2, cfg_.obstacle_latency_s), cfg_.wheel_diameter_m);
  }
  g.obstacle_hold = hold_;
  if (g.obstacle_cap_rpm >= 0.0f && g.obstacle_cap_rpm < forward) {
    forward = g.obstacle_cap_rpm;
    g.limiter = g.range_fallback ? "range_sensor" : (hold_ ? "obstacle_hold" : "obstacle");
  }
  if (!in.driving) forward = 0.0f;
  g.forward_demand_rpm = forward;

  // ---- steering ----
  float steer = 0.0f;
  if (have_line_) {
    steer = clampf(cfg_.steer_kp_rpm * pos + cfg_.steer_kd_rpm_s * d_position_, -cfg_.steer_max_rpm,
                   cfg_.steer_max_rpm);
  }
  // No turning on the spot: steering authority scales with forward speed.
  const float authority = clampf(std::fmax(forward, std::fabs(in.speed_rpm)) / 40.0f, 0.0f, 1.0f);
  g.steer_rpm = in.driving ? steer * authority : 0.0f;
  return g;
}

WheelPwm DifferentialLoop::step(float forward_pwm, float steer_rpm, float left_rpm, float right_rpm,
                                bool measured, float dt_s, bool enable) {
  WheelPwm w;
  w.diff_setpoint_rpm = steer_rpm;
  w.diff_measured_rpm = 0.5f * (left_rpm - right_rpm);
  if (!enable) {
    integral_ = 0.0f;
    w.left = w.right = forward_pwm;
    return w;
  }
  dt_s = clampf(dt_s, 0.0f, 0.1f);
  float d = c_.kff * steer_rpm;
  if (measured) {
    const float err = steer_rpm - w.diff_measured_rpm;
    const float unsat = d + v_.steer_kp * err + v_.steer_ki * (integral_ + err * dt_s);
    if (std::fabs(forward_pwm) + std::fabs(unsat) < c_.pwm_limit) integral_ += err * dt_s;
    d += v_.steer_kp * err + v_.steer_ki * integral_;
  } else {
    integral_ = 0.0f;
  }
  w.left = clampf(forward_pwm + d, -c_.pwm_limit, c_.pwm_limit);
  w.right = clampf(forward_pwm - d, -c_.pwm_limit, c_.pwm_limit);
  return w;
}

}  // namespace sg
