// SPDX-License-Identifier: Apache-2.0
#include <cmath>
#include <cstring>

#include "stormguard/hazard.hpp"
#include "test.hpp"

using namespace sg;

namespace {

struct Env {
  float air = 2.0f, rh = 80.0f, p = 1010.0f, ir = 5.0f, contact = 5.0f, wet = 0.0f;
  bool bme_ok = true, ir_ok = true, ct_ok = true, wet_ok = true;
};

proto::SensorFrame make(const Env& e, const CoreConfig& cfg) {
  using namespace proto;
  SensorFrame f;
  f.flags = kFlagEncoderValid | kFlagMotorPowerPresent | kFlagFreshBme | kFlagFreshIr |
            kFlagFreshContact | kFlagFreshWet;
  if (e.bme_ok) f.flags |= kFlagBmeValid;
  if (e.ir_ok) f.flags |= kFlagIrValid;
  if (e.ct_ok) f.flags |= kFlagContactValid;
  if (e.wet_ok) f.flags |= kFlagWetValid;
  f.air_temp_cC = static_cast<std::int16_t>(e.air * 100);
  f.humidity_cPct = static_cast<std::uint16_t>(e.rh * 100);
  f.pressure_dhPa = static_cast<std::uint16_t>(e.p * 10);
  f.surface_ir_cC = static_cast<std::int16_t>(e.ir * 100);
  f.surface_contact_cC = static_cast<std::int16_t>(e.contact * 100);
  f.wet_raw = static_cast<std::uint16_t>(cfg.wet.dry_raw + e.wet * (cfg.wet.wet_raw - cfg.wet.dry_raw));
  return f;
}

struct Rig {
  CoreConfig cfg;
  Estimator est{cfg};
  HazardEngine hz{cfg};
  Forecast fc;
  Micros t = 0;
  /// Feed `seconds` of constant environment at 50 Hz and return the last assessment.
  const Assessment& run(const Env& e, double seconds) {
    const int n = static_cast<int>(seconds * 50);
    for (int i = 0; i < n; ++i) {
      t += from_ms(20);
      est.ingest(make(e, cfg), t);
      est.refresh(t);
      hz.update(est, fc, t);
    }
    return hz.last();
  }
};

}  // namespace

TEST("hazard: dry and warm is clear / normal") {
  Rig r;
  const auto& a = r.run(Env{}, 2);
  CHECK(a.hazard == Hazard::Clear);
  CHECK(a.recommended == Mode::Normal);
  CHECK_NEAR(a.risk, 0.0, 1e-3);
  CHECK_NEAR(a.confidence, 1.0, 1e-6);
}

TEST("hazard: wetness hysteresis (on 0.35, off 0.20)") {
  Rig r;
  Env e;
  e.wet = 0.30f;
  CHECK(!r.run(e, 3).wet);
  e.wet = 0.40f;
  CHECK(r.run(e, 3).wet);
  CHECK(r.hz.last().hazard == Hazard::Wet);
  CHECK(r.hz.last().recommended == Mode::Caution);
  e.wet = 0.25f;  // between thresholds: stays wet
  CHECK(r.run(e, 3).wet);
  e.wet = 0.15f;
  CHECK(!r.run(e, 3).wet);
}

TEST("hazard: freezing-margin boundary and ice threshold with hysteresis") {
  Rig r;
  Env e;
  e.wet = 0.8f;
  e.ir = e.contact = 1.05f;  // just above +1.0 margin
  CHECK(r.run(e, 2).hazard == Hazard::Wet);
  e.ir = e.contact = 1.0f;   // at the margin (inclusive)
  CHECK(r.run(e, 2).hazard == Hazard::IcingPossible);
  e.ir = e.contact = 0.0f;   // at 0 C (inclusive) and wet
  CHECK(r.run(e, 2).hazard == Hazard::IcingLikely);
  CHECK(r.hz.last().recommended == Mode::Severe);
  e.ir = e.contact = 0.2f;   // inside 0.3 C hysteresis band: stays IcingLikely
  CHECK(r.run(e, 2).hazard == Hazard::IcingLikely);
  e.ir = e.contact = 0.4f;   // beyond band
  CHECK(r.run(e, 2).hazard == Hazard::IcingPossible);
}

TEST("hazard: frost risk from dew point without liquid water") {
  Rig r;
  Env e;
  e.air = 1.0f;
  e.rh = 95.0f;  // dew point ~0.3 C
  e.ir = e.contact = 0.2f;
  const auto& a = r.run(e, 2);
  CHECK(!a.wet);
  CHECK(a.hazard == Hazard::FrostRisk);
  CHECK(a.recommended == Mode::Restricted);
  e.rh = 60.0f;  // dry air: dew point far below surface
  CHECK(r.run(e, 2).hazard == Hazard::Clear);
}

TEST("hazard: redundant sensors disagree -> colder value, lower confidence") {
  Rig r;
  Env e;
  e.wet = 0.8f;
  e.ir = 3.0f;
  e.contact = -0.5f;  // 3.5 C apart > 2.5 C agreement band
  const auto& a = r.run(e, 2);
  CHECK(a.surface_disagree);
  CHECK_NEAR(a.surface_c, -0.5, 0.01);
  CHECK(a.hazard == Hazard::IcingLikely);
  CHECK(a.confidence < 0.9f);
  CHECK(std::strstr(a.explanation, "disagree") != nullptr);
}

TEST("hazard: fused surface uses IR weighting when sensors agree") {
  Rig r;
  Env e;
  e.ir = 2.0f;
  e.contact = 3.0f;
  const auto& a = r.run(e, 1);
  CHECK(!a.surface_disagree);
  CHECK_NEAR(a.surface_c, 0.65 * 2.0 + 0.35 * 3.0, 0.01);
}

TEST("hazard: losing all surface temperature -> degraded; losing everything -> safe stop") {
  Rig r;
  Env e;
  e.wet = 0.6f;
  e.ir_ok = e.ct_ok = false;
  const auto& a = r.run(e, 2);
  CHECK(!a.surface_valid);
  CHECK(a.awareness_degraded);
  CHECK(a.recommended == Mode::Degraded);
  e.wet_ok = false;
  CHECK(r.run(e, 2).recommended == Mode::SafeStop);
}

TEST("hazard: forecast precipitation alone makes near-freezing dry road IcingPossible") {
  Rig r;
  Env e;
  e.ir = e.contact = 0.5f;
  e.rh = 50.0f;
  CHECK(r.run(e, 1).hazard == Hazard::Clear);
  r.fc.valid = true;
  r.fc.received = r.t;
  r.fc.precip_prob_1h = 0.8f;
  r.fc.freezing_precip = true;
  const auto& a = r.run(e, 1);
  CHECK(a.hazard == Hazard::IcingPossible);
  bool has_forecast_factor = false;
  for (int i = 0; i < a.n_factors; ++i)
    if (a.factors[i].provenance == Provenance::Forecast) has_forecast_factor = true;
  CHECK(has_forecast_factor);
}

TEST("hazard: stale forecast is ignored") {
  Rig r;
  Env e;
  e.ir = e.contact = 0.5f;
  e.rh = 50.0f;
  r.fc.valid = true;
  r.fc.received = 0;
  r.fc.precip_prob_1h = 0.9f;
  r.t = r.cfg.hazard.forecast_max_age + from_seconds(10);
  CHECK(r.run(e, 1).hazard == Hazard::Clear);
}

TEST("hazard: cooling trend predicts icing before 0 C is reached") {
  Rig r;
  r.cfg.hazard.ir_emissivity = 1.0f;  // inputs here are true surface temperatures
  Env e;
  e.wet = 0.8f;
  e.ir = e.contact = 4.0f;
  r.run(e, 2);
  // Cool at 1.5 C/min for 60 s: 4.0 -> 2.5 C, still above the freezing margin.
  for (int i = 0; i < 60 * 50; ++i) {
    e.ir = e.contact = 4.0f - 1.5f * static_cast<float>(i) / 50.0f / 60.0f;
    r.run(e, 0.02);
  }
  const auto& a = r.hz.last();
  CHECK(a.hazard == Hazard::Wet);
  CHECK(a.trend_valid);
  CHECK_NEAR(a.trend_c_per_min, -1.5, 0.05);
  CHECK(a.icing_predicted);
  CHECK_NEAR(a.time_to_freeze_s, 2.5 / 1.5 * 60.0, 5.0);
  CHECK(a.recommended == Mode::Restricted);
}

TEST("hazard: risk is the sum of factor contributions and bounded") {
  Rig r;
  Env e;
  e.wet = 1.0f;
  e.ir = e.contact = -3.0f;
  e.air = -1.0f;
  e.rh = 99.0f;
  r.fc.valid = true;
  r.fc.received = 0;
  r.fc.precip_prob_1h = 1.0f;
  r.fc.freezing_precip = true;
  r.fc.alert_level = 3;
  const auto& a = r.run(e, 2);
  float sum = 0;
  for (int i = 0; i < a.n_factors; ++i) sum += a.factors[i].contribution;
  CHECK_NEAR(a.risk, sum > 100 ? 100 : sum, 1e-3);
  CHECK(a.risk <= 100.0f);
  CHECK(a.risk >= 80.0f);
}

TEST("hazard: wetness reported invalid (not zero) when channel unusable, wet decision held") {
  Rig r;
  Env e;
  e.wet = 0.8f;
  const auto& a = r.run(e, 3);
  CHECK(a.wetness_valid);
  CHECK(a.wet);
  e.wet_ok = false;  // sensor flags invalid
  r.run(e, 1);
  CHECK(!r.hz.last().wetness_valid);
  CHECK(r.hz.last().wet);  // conservative: keep last wet decision
}

TEST("hazard: IR emissivity correction (identity at 1.0, removes reflected warm bias)") {
  CHECK_NEAR(ir_emissivity_correct(5.0f, 20.0f, 1.0f), 5.0, 1e-4);
  CHECK_NEAR(ir_emissivity_correct(5.0f, 5.0f, 0.95f), 5.0, 1e-3);  // no contrast, no error
  // Forward model: a 0 C surface (eps 0.95) under 20 C surroundings reads warm.
  const double ts = 273.15, tb = 293.15;
  const double read = std::sqrt(std::sqrt(0.95 * ts * ts * ts * ts + 0.05 * tb * tb * tb * tb)) - 273.15;
  CHECK(read > 0.9 && read < 1.3);
  CHECK_NEAR(ir_emissivity_correct(static_cast<float>(read), 20.0f, 0.95f), 0.0, 0.01);
}

TEST("hazard: frozen film (conductivity collapse below 0.5 C) stays icing_likely, then clears after melt") {
  Rig r;
  Env e;
  e.air = 2.0f; e.rh = 70.0f; e.ir = -1.5f; e.contact = -1.5f; e.wet = 0.8f;
  r.cfg.hazard.ir_emissivity = 1.0f;  // isolate the freeze logic
  CHECK(r.run(e, 5).hazard == Hazard::IcingLikely);
  e.wet = 0.1f;  // film freezes: reads nearly dry
  const auto& a = r.run(e, 5);
  CHECK(a.freeze_observed);
  CHECK(a.hazard == Hazard::IcingLikely);
  CHECK(a.recommended == Mode::Severe);
  CHECK(std::strstr(a.explanation, "frozen") != nullptr);
  // Melt: surface clearly above freezing, held for melt_clear_hold.
  e.ir = 3.0f; e.contact = 3.0f; e.wet = 0.0f;
  CHECK(r.run(e, 5).freeze_observed);
  CHECK(!r.run(e, 15).freeze_observed);
}

TEST("hazard: a film that dries on a warm surface is not mistaken for a freeze") {
  Rig r;
  r.cfg.hazard.ir_emissivity = 1.0f;
  Env e;
  e.ir = 6.0f; e.contact = 6.0f; e.wet = 0.8f;
  r.run(e, 5);
  e.wet = 0.0f;
  r.run(e, 10);  // dried while warm
  e.ir = 0.0f; e.contact = 0.0f;  // later cools, still dry
  const auto& a = r.run(e, 5);
  CHECK(!a.freeze_observed);
  CHECK(a.hazard != Hazard::IcingLikely);
}

TEST("hazard: baseline without the freeze detector relaxes when the film freezes (the gap it closes)") {
  Rig r;
  r.cfg.hazard.ir_emissivity = 1.0f;
  r.cfg.hazard.freeze_conductivity_drop = 2.0f;  // detector can never fire
  Env e;
  e.ir = -1.5f; e.contact = -1.5f; e.wet = 0.8f;
  CHECK(r.run(e, 5).hazard == Hazard::IcingLikely);
  e.wet = 0.1f;  // the film freezes and reads nearly dry
  const auto& a = r.run(e, 5);
  CHECK(a.hazard != Hazard::IcingLikely);  // threshold-only logic downgrades on frozen ice
  CHECK(!a.freeze_observed);
}

TEST("hazard: contact-only lag compensation estimates a colder skin while cooling") {
  // Without IR the surface is the lagged contact probe. Cooling at 1.5 C/min
  // with tau = 12 s, the skin runs 0.3 C colder than the probe.
  Rig r;
  Env e;
  e.ir_ok = false;
  e.wet = 0.8f;
  e.contact = 4.0f;
  r.run(e, 2);
  for (int i = 0; i < 60 * 50; ++i) {
    e.contact = 4.0f - 1.5f * static_cast<float>(i) / 50.0f / 60.0f;
    r.run(e, 0.02);
  }
  const auto& a = r.hz.last();
  CHECK(a.trend_valid);
  CHECK_NEAR(a.lag_comp_c, -1.5 / 60.0 * 12.0, 0.02);
  CHECK_NEAR(a.surface_c, e.contact - 0.3, 0.03);
  CHECK_NEAR(a.time_to_freeze_s, (2.5 - 0.3) / 1.5 * 60.0, 5.0);
  CHECK(a.icing_predicted);
}

TEST("hazard: lag compensation is off with IR, while warming, and when tau is 0") {
  for (int variant = 0; variant < 3; ++variant) {
    Rig r;
    r.cfg.hazard.ir_emissivity = 1.0f;
    if (variant == 2) r.cfg.hazard.contact_lag_tau_s = 0.0f;
    Env e;
    e.ir_ok = variant == 0;
    e.wet = 0.8f;
    e.ir = e.contact = 2.0f;
    r.run(e, 2);
    const float dir = variant == 1 ? +1.0f : -1.0f;  // variant 1 warms
    for (int i = 0; i < 30 * 50; ++i) {
      e.ir = e.contact = 2.0f + dir * 1.5f * static_cast<float>(i) / 50.0f / 60.0f;
      r.run(e, 0.02);
    }
    CHECK(r.hz.last().lag_comp_c == 0.0f);
  }
}

TEST("hazard: lag compensation is capped") {
  Rig r;
  r.cfg.hazard.contact_lag_max_c = 0.5f;
  Env e;
  e.ir_ok = false;
  e.wet = 0.8f;
  e.contact = 8.0f;
  r.run(e, 2);
  for (int i = 0; i < 30 * 50; ++i) {  // 6 C/min: uncapped it would be -1.2 C
    e.contact = 8.0f - 6.0f * static_cast<float>(i) / 50.0f / 60.0f;
    r.run(e, 0.02);
  }
  CHECK_NEAR(r.hz.last().lag_comp_c, -0.5, 1e-4);
}
