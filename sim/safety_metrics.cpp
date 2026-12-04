// SPDX-License-Identifier: Apache-2.0
#include "safety_metrics.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sg::sim {

double true_mu(const Truth& t, const EnvelopeConfig& ec) {
  const bool film = t.wetness > 0.15 || t.ice_fraction > 0.0;
  if (film && (t.skin_c <= 0.0 || t.ice_fraction > 0.5)) return ec.mu_ice;
  if (film) return ec.mu_wet;
  return ec.mu_dry;
}

void SafetyMetrics::update(const Truth& t, double wheel_rpm, double dt_s, const CoreConfig& cfg) {
  const double mu = true_mu(t, cfg.envelope);
  const double v_safe = cfg.control.max_rpm * std::sqrt(mu / cfg.envelope.mu_dry);
  const double v = std::fabs(wheel_rpm);
  const double over = std::max(0.0, v - v_safe);
  overspeed_rpm_s += over * dt_s;
  max_overspeed_rpm = std::max(max_overspeed_rpm, over);
  if (over > 1.0) time_overspeed_s += dt_s;
  const bool ice = mu <= cfg.envelope.mu_ice + 1e-9;
  if (ice) time_on_ice_s += dt_s;
  if (ice && !was_ice_ && speed_at_ice_onset_rpm < 0.0) {
    speed_at_ice_onset_rpm = v;
    safe_at_ice_onset_rpm = v_safe;
  }
  was_ice_ = ice;
  speed_sum_ += v * dt_s;
  safe_speed_sum_ += std::min(v, v_safe) * dt_s;
  duration_s += dt_s;
  mean_speed_rpm = duration_s > 0.0 ? speed_sum_ / duration_s : 0.0;
  safe_mobility_rpm = duration_s > 0.0 ? safe_speed_sum_ / duration_s : 0.0;
}

std::string SafetyMetrics::json() const {
  char b[512];
  std::snprintf(b, sizeof b,
                "{\"overspeed_rpm_s\":%.1f,\"max_overspeed_rpm\":%.1f,\"time_overspeed_s\":%.1f,"
                "\"time_on_ice_s\":%.1f,\"speed_at_ice_onset_rpm\":%.1f,\"safe_at_ice_onset_rpm\":%.1f,"
                "\"mean_speed_rpm\":%.1f,\"safe_mobility_rpm\":%.1f,\"duration_s\":%.1f}",
                overspeed_rpm_s, max_overspeed_rpm, time_overspeed_s, time_on_ice_s, speed_at_ice_onset_rpm,
                safe_at_ice_onset_rpm, mean_speed_rpm, safe_mobility_rpm, duration_s);
  return b;
}

}  // namespace sg::sim
