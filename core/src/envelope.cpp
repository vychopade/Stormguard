// SPDX-License-Identifier: Apache-2.0
#include "stormguard/envelope.hpp"

#include <algorithm>
#include <cmath>

#include "stormguard/signal.hpp"

namespace sg {

const char* envelope_policy_name(EnvelopePolicy p) {
  return p == EnvelopePolicy::Reactive ? "reactive" : "predictive";
}

Envelope compute_envelope(const Assessment& a, const EnvelopeConfig& ec, const ControlConfig& cc,
                          EnvelopePolicy policy) {
  Envelope e;
  e.policy = policy;
  const float dry = ec.mu_dry, wet = ec.mu_wet, ice = ec.mu_ice;

  if (policy == EnvelopePolicy::Reactive) {
    // Measured-now classification only.
    if (a.wet && a.surface_valid && a.surface_c <= 0.0f) {
      e.mu_now = ice;
      e.driver = "wet_below_zero";
    } else if (a.wet) {
      e.mu_now = wet;
      e.driver = "wet";
    } else {
      e.mu_now = dry;
      e.driver = "dry";
    }
    e.mu_assumed = e.mu_now;
  } else {
    // Continuous present-state estimate: moisture blends dry->wet, and
    // moisture x cold blends wet->ice.
    // Film evidence f: 1 once the surface is classified wet; below that it
    // rises with the moisture evidence (condensation, forecast, a partial
    // film) so the limit tightens smoothly rather than in one step.
    const float m = a.wet ? 1.0f : clampf(a.moisture / ec.film_evidence_full, 0.0f, 1.0f);
    const float c = clampf(a.cold, 0.0f, 1.0f);
    float mu = dry - m * (dry - wet) - m * c * (wet - ice);
    e.driver = m > 0.05f ? (m * c > 0.5f ? "moisture_cold" : "moisture") : "dry";
    if (a.freeze_observed) {
      mu = ice;  // the film froze: a conductive sensor reading "dry" means ice
      e.driver = "film_frozen";
    }
    e.mu_now = mu;

    // Look-ahead: if freezing is predicted within the horizon, lean toward
    // ice in proportion to how soon.
    if (a.icing_predicted && a.time_to_freeze_s >= 0.0f) {
      const float k = clampf(1.0f - a.time_to_freeze_s / ec.lookahead_s, 0.0f, 1.0f);
      const float mu_pred = std::min(mu, wet) - k * (std::min(mu, wet) - ice);
      if (mu_pred < mu) {
        e.lookahead_penalty = (mu - mu_pred) / std::max(dry - ice, 1e-3f);
        mu = mu_pred;
        e.driver = "freeze_predicted";
      }
    }
    // Uncertainty: with low confidence, lean toward the worst plausible
    // state: ice when it is cold enough to freeze or when the surface
    // temperature is unknown (it cannot then be ruled out), otherwise wet.
    const float worst = (c > 0.0f || !a.surface_valid) ? ice : std::min(mu, wet);
    const float u = ec.uncertainty_weight * clampf(1.0f - a.confidence, 0.0f, 1.0f);
    const float mu_u = mu - u * (mu - worst);
    if (mu_u < mu) {
      e.uncertainty_penalty = (mu - mu_u) / std::max(dry - ice, 1e-3f);
      if (e.uncertainty_penalty > e.lookahead_penalty && e.uncertainty_penalty > 0.05f) e.driver = "low_confidence";
      mu = mu_u;
    }
    e.mu_assumed = mu;
  }

  e.mu_assumed = clampf(e.mu_assumed, ice, dry);
  e.speed_scale = std::sqrt(e.mu_assumed / dry);
  e.accel_scale = e.mu_assumed / dry;
  e.cap_rpm = cc.max_rpm * e.speed_scale;
  e.accel_rpm_s = std::max(ec.min_accel_rpm_s, ec.nominal_accel_rpm_s * e.accel_scale);
  return e;
}

}  // namespace sg
