// SPDX-License-Identifier: Apache-2.0
// Explainable road-weather hazard assessment.
//
// Design rules (see docs/HAZARD_MODEL.md):
//  * Classification is rule-based and deterministic so every decision can be
//    traced to named measurements and thresholds.
//  * The risk score is an additive sum of named factor contributions; the UI
//    shows each contribution, so the score is never a black box.
//  * Confidence reflects sensor health/agreement, not model certainty.
//  * Hazards are *inferred*. Nothing here measures friction or detects black
//    ice directly; wording in explanations reflects that.
#pragma once

#include <array>
#include <cstdint>

#include "stormguard/config.hpp"
#include "stormguard/estimator.hpp"
#include "stormguard/signal.hpp"
#include "stormguard/types.hpp"

namespace sg {

/// External forecast as received from the (non-real-time) weather gateway.
struct Forecast {
  bool valid = false;
  Micros received = 0;            ///< host monotonic time of receipt
  std::int64_t issued_unix_s = 0; ///< provider timestamp
  float precip_prob_1h = 0.0f;    ///< 0..1
  float precip_mm_1h = 0.0f;
  float temp_min_3h_c = 0.0f;
  bool freezing_precip = false;   ///< freezing rain/drizzle or snow expected
  std::uint8_t alert_level = 0;   ///< 0 none, 1 statement, 2 watch/advisory, 3 warning
  bool from_cache = false;
};

/// Named contributors to the risk score. An enum (not strings) so that an
/// Assessment is position-independent and can cross a process boundary in a
/// QNX message unchanged.
enum class FactorId : std::uint8_t { SurfaceTemp = 0, SurfaceWater, DewMargin, SurfaceTrend, ForecastPrecip, FilmFreeze };
const char* factor_code(FactorId f);
const char* factor_label(FactorId f);
const char* factor_unit(FactorId f);

/// Corrects a blackbody-equivalent IR reading for surface emissivity `eps`
/// with background (reflected) temperature `t_refl_c`, using the total
/// radiance balance T_read^4 = eps*T_s^4 + (1-eps)*T_refl^4 (kelvin).
/// The MLX90614's 5.5-14 um band is approximated by the T^4 law; the
/// residual is covered by the ice-bath calibration (docs/CALIBRATION.md).
float ir_emissivity_correct(float t_read_c, float t_refl_c, float eps);

struct Factor {
  FactorId id = FactorId::SurfaceTemp;
  float value = 0.0f;
  float contribution = 0.0f;  ///< risk points
  Provenance provenance = Provenance::Measured;
};

struct Assessment {
  Micros t = 0;
  Hazard hazard = Hazard::Clear;
  float risk = 0.0f;         ///< 0..100
  float confidence = 0.0f;   ///< 0..1
  Mode recommended = Mode::Normal;
  bool awareness_degraded = false;
  bool icing_predicted = false;

  // Fused/derived quantities (valid flags where they can be missing).
  bool surface_valid = false;
  float surface_c = 0.0f;
  bool surface_disagree = false;
  float ir_correction_c = 0.0f;  ///< emissivity correction applied to the IR reading (negative = colder)
  float lag_comp_c = 0.0f;       ///< contact-probe lag compensation applied (contact only; <= 0)
  bool dew_valid = false;
  float dew_point_c = 0.0f;
  bool wetness_valid = false;  ///< false while the wetness channel is unusable
  float wetness = 0.0f;       ///< filtered 0..1
  bool wet = false;
  bool trend_valid = false;
  float trend_c_per_min = 0.0f;
  float time_to_freeze_s = -1.0f;  ///< -1 when no crossing predicted
  float moisture = 0.0f;           ///< 0..1 combined moisture evidence
  float cold = 0.0f;               ///< 0..1 proximity to freezing
  bool freeze_observed = false;    ///< film-freeze signature seen (latched until melt)
  bool freeze_plateau = false;     ///< latent-heat plateau near 0 C seen during the freeze
  float conductivity_drop = 0.0f;  ///< 0..1 loss of film conductivity vs the recent wet peak

  std::array<Factor, 8> factors{};
  std::uint8_t n_factors = 0;
  char explanation[200] = {};
};

class HazardEngine {
 public:
  explicit HazardEngine(const CoreConfig& cfg)
      : cfg_(cfg),
        wet_ema_(cfg.hazard.wet_ema_alpha),
        trend_(cfg.hazard.trend_window, from_ms(250)) {}

  /// Runs one assessment. Cheap (microseconds); called every control tick.
  const Assessment& update(const Estimator& est, const Forecast& fc, Micros now);
  const Assessment& last() const { return a_; }
  void reset();

 private:
  void add_factor(FactorId id, float value, float contribution, Provenance p);
  void explain(const Forecast& fc, bool forecast_usable);

  const CoreConfig& cfg_;
  Ema wet_ema_;
  bool wet_state_ = false;
  TrendEstimator trend_;
  Hazard prev_hazard_ = Hazard::Clear;
  bool pred_state_ = false;
  Micros pred_absent_since_ = 0;
  // Film-freeze detector state.
  float wet_peak_ = 0.0f;
  Micros wet_seen_ = -1;
  bool freeze_state_ = false;
  bool freeze_plateau_ = false;
  Micros warm_since_ = 0;
  Assessment a_{};
};

}  // namespace sg
