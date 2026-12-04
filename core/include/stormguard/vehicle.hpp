// SPDX-License-Identifier: Apache-2.0
// Two-wheel car guidance: line position from the reflectance sensors, PD
// steering, curve slow-down, an obstacle governor that keeps the stopping
// distance (at the envelope's assumed deceleration) inside the measured free
// range, and a differential wheel-speed loop. See docs/VEHICLE.md.
//
// Pure, allocation-free, deterministic: driven by ControlCore every tick.
#pragma once

#include <array>
#include <cstdint>

#include "stormguard/config.hpp"
#include "stormguard/envelope.hpp"
#include "stormguard/protocol.hpp"
#include "stormguard/types.hpp"

namespace sg {

struct LineReading {
  bool valid = false;                 ///< sensor data present
  bool seen = false;                  ///< at least one channel over the line threshold
  float position = 0.0f;              ///< -1 (line far left) .. +1 (line far right)
  std::array<float, 3> darkness{};    ///< normalised 0 (white) .. 1 (black)
};

/// Normalises the three raw readings with `cal` and returns the weighted
/// centroid position. Left/centre/right sensors weigh -1/0/+1.
LineReading read_line(const std::uint16_t (&raw)[proto::kLineChannels], const LineCalibration& cal,
                      float seen_threshold);

/// Metres per second for a wheel speed in rpm.
inline float rpm_to_mps(float rpm, float wheel_diameter_m) {
  return rpm * 3.14159265f * wheel_diameter_m / 60.0f;
}
inline float mps_to_rpm(float mps, float wheel_diameter_m) {
  return mps * 60.0f / (3.14159265f * wheel_diameter_m);
}

/// Distance to stop from `v` (m/s) at constant deceleration `a` (m/s^2) after
/// a reaction latency `t` (s): v*t + v^2 / (2a).
float stopping_distance_m(float v, float a, float t);
/// Largest speed whose stopping distance fits in `d` metres (0 if d <= 0).
float max_speed_for_distance(float d, float a, float t);

struct GuidanceInputs {
  Micros now = 0;
  bool driving = false;               ///< mode allows motion (not SafeStop / EStop)
  float demand_rpm = 0.0f;            ///< operator cruise request
  LineReading line{};
  bool range_usable = false;          ///< ToF channel Ok/Suspect
  float range_m = 0.0f;
  float speed_rpm = 0.0f;             ///< measured forward speed (mean of both wheels)
  float accel_rpm_s = 400.0f;         ///< envelope acceleration limit (also the assumed braking)
  // Operating mode (operator.hpp). AUTO follows the line at demand_rpm;
  // MANUAL takes the operator's request instead. Both go through the same
  // obstacle, lateral-acceleration and (in ControlCore) envelope limits.
  bool manual = false;
  float manual_forward = 0.0f;        ///< -1..1 of max_rpm, after the dead-man and speed slider
  float manual_turn = 0.0f;           ///< -1 (left) .. +1 (right)
  float max_rpm = 110.0f;
  float lat_accel_max_mps2 = 0.8f;    ///< envelope-scaled lateral acceleration limit
};

struct Guidance {
  float forward_demand_rpm = 0.0f;    ///< demand after curve slow-down and obstacle cap
  float steer_rpm = 0.0f;             ///< + = turn right (left wheel faster)
  bool line_lost = false;             ///< line not seen for longer than the timeout
  Micros line_missing_for = 0;
  bool obstacle_hold = false;         ///< stopped short of an object
  bool range_fallback = false;        ///< range sensor unusable: fixed low cap applied
  float obstacle_cap_rpm = -1.0f;     ///< < 0: no obstacle constraint
  float stop_distance_m = 0.0f;       ///< at the measured speed and the envelope's deceleration
  float free_m = -1.0f;               ///< range minus margin (< 0: no target)
  ShortName limiter = "demand";     ///< what currently limits forward speed
  bool line_search = false;           ///< AUTO: line missing, bounded search in progress
  float requested_rpm = 0.0f;         ///< operator request before any limit (signed)
  float lat_cap_rpm = -1.0f;          ///< < 0: lateral limit not active
  float lat_accel_mps2 = 0.0f;        ///< v * omega of the command after limiting
  float lat_limit_mps2 = 0.0f;        ///< the limit in force
};

class VehicleGuidance {
 public:
  explicit VehicleGuidance(const VehicleConfig& cfg) : cfg_(cfg) {}
  Guidance update(const GuidanceInputs& in);
  void reset();

 private:
  const VehicleConfig& cfg_;
  bool have_line_ = false;
  Micros line_last_seen_ = 0;
  Micros last_update_ = 0;
  float last_position_ = 0.0f;
  float d_position_ = 0.0f;
  bool hold_ = false;
  Micros clear_since_ = 0;
};

/// Splits a forward PWM into left/right PWM with a PI loop on the measured
/// wheel-speed difference. Output is bounded to +/-pwm_limit per wheel.
struct WheelPwm {
  float left = 0.0f;
  float right = 0.0f;
  float diff_setpoint_rpm = 0.0f;
  float diff_measured_rpm = 0.0f;
};

class DifferentialLoop {
 public:
  explicit DifferentialLoop(const VehicleConfig& v, const ControlConfig& c) : v_(v), c_(c) {}
  /// `steer_rpm`: requested (left - right)/2; `left_rpm`/`right_rpm` measured.
  WheelPwm step(float forward_pwm, float steer_rpm, float left_rpm, float right_rpm, bool measured,
                float dt_s, bool enable);
  void reset() { integral_ = 0.0f; }

 private:
  const VehicleConfig& v_;
  const ControlConfig& c_;
  float integral_ = 0.0f;
};

}  // namespace sg
