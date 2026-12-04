// SPDX-License-Identifier: Apache-2.0
// Ground-truth safety metrics for comparing envelope policies in simulation.
//
// The simulator knows the true surface state, so it can say what speed
// would have been safe at every instant: with the same assumed friction
// values the envelope uses (EnvelopeConfig), v_safe = v_max * sqrt(mu_true /
// mu_dry). Both policies are judged against the same truth, and both are
// also scored on mobility (mean speed), so "always crawl" does not win.
//
// These are simulation metrics under stated assumptions, not road results.
#pragma once

#include <string>

#include "stormguard/config.hpp"
#include "sim_world.hpp"

namespace sg::sim {

/// True surface class used for scoring. Ice: a film is present (or frozen)
/// on a skin at or below 0 C. Wet: a film is present. Otherwise dry.
double true_mu(const Truth& t, const EnvelopeConfig& ec);

class SafetyMetrics {
 public:
  void update(const Truth& t, double wheel_rpm, double dt_s, const CoreConfig& cfg);
  std::string json() const;

  double overspeed_rpm_s = 0.0;    ///< integral of max(0, |v| - v_safe)
  double max_overspeed_rpm = 0.0;
  double time_overspeed_s = 0.0;   ///< time with |v| > v_safe + 1 rpm
  double time_on_ice_s = 0.0;
  double speed_at_ice_onset_rpm = -1.0;  ///< |v| when the truth first became ice (-1: never)
  double safe_at_ice_onset_rpm = -1.0;
  double mean_speed_rpm = 0.0;     ///< raw mean |v|
  /// Mobility credited only up to the safe speed: mean of min(|v|, v_safe).
  /// Speed above v_safe is exposure, not useful progress, so a policy cannot
  /// look mobile by ignoring ice.
  double safe_mobility_rpm = 0.0;
  double duration_s = 0.0;

 private:
  bool was_ice_ = false;
  double speed_sum_ = 0.0;
  double safe_speed_sum_ = 0.0;
};

}  // namespace sg::sim
