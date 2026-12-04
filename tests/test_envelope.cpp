// SPDX-License-Identifier: Apache-2.0
#include "stormguard/envelope.hpp"
#include <cmath>

#include "test.hpp"

using namespace sg;

namespace {
Assessment base() {
  Assessment a;
  a.surface_valid = true;
  a.surface_c = 5.0f;
  a.confidence = 1.0f;
  return a;
}
}  // namespace

TEST("envelope: dry and confident gives the nominal limits; sqrt(mu) speed scaling") {
  CoreConfig cfg;
  const auto e = compute_envelope(base(), cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
  CHECK_NEAR(e.mu_assumed, cfg.envelope.mu_dry, 1e-6);
  CHECK_NEAR(e.cap_rpm, cfg.control.max_rpm, 1e-3);
  Assessment a = base();
  a.wet = true; a.surface_c = -1.0f; a.cold = 1.0f; a.moisture = 1.0f;
  const auto ice = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
  CHECK_NEAR(ice.mu_assumed, cfg.envelope.mu_ice, 1e-4);
  CHECK_NEAR(ice.speed_scale, std::sqrt(0.1 / 0.8), 1e-4);
  CHECK_NEAR(ice.accel_scale, 0.1 / 0.8, 1e-4);
}

TEST("envelope: limits tighten monotonically with moisture and cold") {
  CoreConfig cfg;
  float prev = 1e9f;
  for (int i = 0; i <= 10; ++i) {
    Assessment a = base();
    a.moisture = 0.06f * static_cast<float>(i);
    a.cold = 0.1f * static_cast<float>(i);
    const auto e = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
    CHECK(e.cap_rpm <= prev + 1e-4f);
    prev = e.cap_rpm;
  }
}

TEST("envelope: reactive baseline ignores prediction, film freeze and uncertainty") {
  CoreConfig cfg;
  Assessment a = base();
  a.surface_c = 0.2f; a.cold = 0.9f;
  a.icing_predicted = true; a.time_to_freeze_s = 30.0f;
  a.freeze_observed = true;  // frozen film reads dry
  a.confidence = 0.3f;
  const auto r = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Reactive);
  const auto p = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
  CHECK_NEAR(r.mu_assumed, cfg.envelope.mu_dry, 1e-6);
  CHECK_NEAR(p.mu_assumed, cfg.envelope.mu_ice, 1e-4);
  CHECK(p.cap_rpm < r.cap_rpm);
}

TEST("envelope: low confidence leans toward the worst plausible state") {
  CoreConfig cfg;
  Assessment a = base();
  a.surface_c = 1.0f; a.cold = 0.66f; a.moisture = 0.2f;
  a.confidence = 1.0f;
  const auto sure = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
  a.confidence = 0.4f;
  const auto unsure = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
  CHECK(unsure.mu_assumed < sure.mu_assumed);
  CHECK(unsure.uncertainty_penalty > 0.0f);
  CHECK(unsure.mu_assumed >= cfg.envelope.mu_ice);
}

TEST("envelope: predicted freeze lowers the limit in proportion to how soon") {
  CoreConfig cfg;
  Assessment a = base();
  a.surface_c = 2.0f; a.cold = 0.33f; a.wet = true; a.moisture = 0.8f;
  const auto now = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
  a.icing_predicted = true;
  a.time_to_freeze_s = 450.0f;
  const auto later = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
  a.time_to_freeze_s = 60.0f;
  const auto soon = compute_envelope(a, cfg.envelope, cfg.control, EnvelopePolicy::Predictive);
  CHECK(later.mu_assumed < now.mu_assumed);
  CHECK(soon.mu_assumed < later.mu_assumed);
  CHECK(soon.lookahead_penalty > later.lookahead_penalty);
}
