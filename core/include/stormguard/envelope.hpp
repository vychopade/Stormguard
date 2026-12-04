// SPDX-License-Identifier: Apache-2.0
// Adaptive driving safety envelope: continuous speed and acceleration limits
// derived from the estimated road state, its uncertainty and its trend.
//
// Physical basis. For a vehicle that must stop within a fixed distance d on
// a surface with tyre-road friction coefficient mu, v_max^2 = 2*mu*g*d, so
// keeping the stopping distance constant gives v_max proportional to
// sqrt(mu); traction-limited acceleration is proportional to mu. The
// envelope scales the vehicle's nominal limits by those ratios.
//
// Honesty. Nothing here measures friction. mu is an *assumed* value per road
// state, interpolated from published ranges for dry, wet and icy asphalt
// (config). The envelope is a policy for acting on uncertain evidence, and
// every number it uses is visible in telemetry.
//
// Two policies share this code so they can be compared on identical data:
//  * Reactive: the "rain-triggered" baseline. Uses only the state measured
//    now (wet? at or below 0 C?), with no trend, no memory of a frozen film,
//    no forecast and no penalty for low confidence.
//  * Predictive: StormGuard. Continuous evidence (moisture x cold), the film
//    freeze latch, the predicted time to freezing, the forecast (via the
//    hazard engine's moisture term) and an uncertainty penalty that leans
//    toward the worst plausible state when evidence is weak or stale.
#pragma once

#include <cstdint>

#include "stormguard/config.hpp"
#include "stormguard/hazard.hpp"
#include "stormguard/types.hpp"

namespace sg {

enum class EnvelopePolicy : std::uint8_t { Reactive = 0, Predictive };
const char* envelope_policy_name(EnvelopePolicy p);

struct Envelope {
  EnvelopePolicy policy = EnvelopePolicy::Predictive;
  float mu_assumed = 0.8f;     ///< assumed friction used for the limits
  float mu_now = 0.8f;         ///< from present evidence only (predictive: before look-ahead/uncertainty)
  float speed_scale = 1.0f;    ///< sqrt(mu_assumed / mu_dry), 0..1
  float accel_scale = 1.0f;    ///< mu_assumed / mu_dry, 0..1
  float cap_rpm = 0.0f;        ///< speed limit
  float accel_rpm_s = 0.0f;    ///< acceleration limit
  float lookahead_penalty = 0.0f;   ///< 0..1 share of the drop caused by the prediction
  float uncertainty_penalty = 0.0f; ///< 0..1 share of the drop caused by low confidence
  const char* driver = "dry";  ///< short name of the dominant reason
};

/// Pure function of the assessment: same inputs, same envelope.
Envelope compute_envelope(const Assessment& a, const EnvelopeConfig& ec, const ControlConfig& cc,
                          EnvelopePolicy policy);

}  // namespace sg
