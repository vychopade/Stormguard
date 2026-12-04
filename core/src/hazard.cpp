// SPDX-License-Identifier: Apache-2.0
#include "stormguard/hazard.hpp"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace sg {
namespace {
#if defined(__GNUC__)
__attribute__((format(printf, 4, 5)))
#endif
void appendf(char* out, std::size_t cap, int& n, const char* fmt, ...) {
  if (n < 0 || static_cast<std::size_t>(n) >= cap - 1) return;
  va_list ap;
  va_start(ap, fmt);
  const int k = std::vsnprintf(out + n, cap - static_cast<std::size_t>(n), fmt, ap);
  va_end(ap);
  if (k > 0) n = std::min(n + k, static_cast<int>(cap - 1));
}
}  // namespace

void HazardEngine::reset() {
  wet_ema_.reset();
  wet_state_ = false;
  trend_.reset();
  prev_hazard_ = Hazard::Clear;
  wet_peak_ = 0.0f;
  wet_seen_ = -1;
  freeze_state_ = false;
  freeze_plateau_ = false;
  warm_since_ = 0;
  pred_state_ = false;
  pred_absent_since_ = 0;
  a_ = Assessment{};
}

const char* factor_code(FactorId f) {
  switch (f) {
    case FactorId::SurfaceTemp: return "surface_temp";
    case FactorId::SurfaceWater: return "surface_water";
    case FactorId::DewMargin: return "dew_margin";
    case FactorId::SurfaceTrend: return "surface_trend";
    case FactorId::ForecastPrecip: return "forecast_precip";
    case FactorId::FilmFreeze: return "film_freeze";
  }
  return "?";
}

const char* factor_label(FactorId f) {
  switch (f) {
    case FactorId::SurfaceTemp: return "Surface temperature";
    case FactorId::SurfaceWater: return "Surface water index";
    case FactorId::DewMargin: return "Surface minus dew point";
    case FactorId::SurfaceTrend: return "Surface temperature trend";
    case FactorId::ForecastPrecip: return "Forecast precipitation (1 h)";
    case FactorId::FilmFreeze: return "Film conductivity loss below 0.5 C";
  }
  return "?";
}

const char* factor_unit(FactorId f) {
  switch (f) {
    case FactorId::SurfaceTemp: return "degC";
    case FactorId::SurfaceWater: return "index";
    case FactorId::DewMargin: return "degC";
    case FactorId::SurfaceTrend: return "degC/min";
    case FactorId::ForecastPrecip: return "%";
    case FactorId::FilmFreeze: return "fraction";
  }
  return "";
}

float ir_emissivity_correct(float t_read_c, float t_refl_c, float eps) {
  if (!(eps > 0.0f) || eps >= 1.0f) return t_read_c;
  const double r = t_read_c + 273.15, b = t_refl_c + 273.15;
  const double s4 = (r * r * r * r - (1.0 - eps) * b * b * b * b) / eps;
  if (s4 <= 0.0) return t_read_c;
  return static_cast<float>(std::sqrt(std::sqrt(s4)) - 273.15);
}

void HazardEngine::add_factor(FactorId id, float value, float contribution, Provenance p) {
  if (a_.n_factors >= a_.factors.size()) return;
  a_.factors[a_.n_factors++] = Factor{id, value, contribution, p};
}

const Assessment& HazardEngine::update(const Estimator& est, const Forecast& fc, Micros now) {
  const auto& hc = cfg_.hazard;
  const Hazard prev = prev_hazard_;
  a_ = Assessment{};
  a_.t = now;

  // ---- 1. Surface temperature: fuse redundant IR + contact sensors --------
  const bool ir_ok = est.usable(Channel::SurfaceIr);
  const bool ct_ok = est.usable(Channel::SurfaceContact);
  float ir = est.channel(Channel::SurfaceIr).value;
  if (ir_ok && hc.ir_emissivity < 1.0f && est.usable(Channel::AirTemp)) {
    const float corrected = ir_emissivity_correct(ir, est.channel(Channel::AirTemp).value, hc.ir_emissivity);
    a_.ir_correction_c = corrected - ir;
    ir = corrected;
  }
  const float ct = est.channel(Channel::SurfaceContact).value;
  float conf_surface = 0.0f;
  if (ir_ok && ct_ok) {
    if (std::fabs(ir - ct) <= hc.surface_agreement_c) {
      a_.surface_c = hc.ir_weight * ir + (1.0f - hc.ir_weight) * ct;
      conf_surface = 1.0f;
    } else {
      // Disagreement: be conservative (colder reading) and lower confidence.
      a_.surface_c = std::min(ir, ct);
      a_.surface_disagree = true;
      conf_surface = 0.55f;
    }
    a_.surface_valid = true;
  } else if (ir_ok) {
    a_.surface_c = ir;
    a_.surface_valid = true;
    conf_surface = 0.75f;
  } else if (ct_ok) {
    a_.surface_c = ct;
    a_.surface_valid = true;
    conf_surface = 0.65f;  // contact probe lags the surface skin temperature
  }

  // ---- 2. Ambient: dew point ------------------------------------------------
  const bool amb_ok = est.usable(Channel::AirTemp) && est.usable(Channel::Humidity);
  if (amb_ok) {
    const float t = est.channel(Channel::AirTemp).value;
    const float rh = est.channel(Channel::Humidity).value;
    a_.dew_point_c = (a_.surface_valid && a_.surface_c < 0.0f) ? frost_point_c(t, rh)
                                                               : dew_point_c(t, rh);
    a_.dew_valid = true;
  }
  const float conf_ambient = amb_ok ? 1.0f : 0.6f;

  // ---- 3. Wetness with EMA + hysteresis -------------------------------------
  const bool wet_ok = est.usable(Channel::Wetness);
  a_.wetness_valid = wet_ok;
  if (wet_ok) {
    a_.wetness = clampf(wet_ema_.update(est.channel(Channel::Wetness).value), 0.0f, 1.0f);
    if (!wet_state_ && a_.wetness >= hc.wet_on) wet_state_ = true;
    if (wet_state_ && a_.wetness <= hc.wet_off) wet_state_ = false;
  } else {
    wet_ema_.reset();  // do not resume from a stale filtered value
    // Keep the last wet decision (conservative) rather than assuming dry.
  }
  a_.wet = wet_state_;

  // ---- 3b. Film-freeze (phase change) signature -------------------------------
  // Liquid water conducts; ice barely does. If a film that was wet loses most
  // of its conductivity while the surface sits at or below freezing, the
  // likeliest explanation is that it froze, not that it dried.
  if (wet_ok) {
    if (wet_state_) {
      wet_peak_ = std::max(wet_peak_, a_.wetness);
      wet_seen_ = now;
    } else if ((wet_seen_ >= 0 && now - wet_seen_ > hc.freeze_lookback) ||
               (a_.surface_valid && a_.surface_c > hc.melt_clear_c)) {
      // Too long ago, or the film went away on a surface well above freezing
      // (it dried or drained): no longer evidence of anything.
      wet_peak_ = 0.0f;
      wet_seen_ = -1;
    }
    if (wet_peak_ > 0.0f) a_.conductivity_drop = clampf(1.0f - a_.wetness / wet_peak_, 0.0f, 1.0f);
    const bool cold_surface = a_.surface_valid && a_.surface_c <= hc.freeze_detect_max_c;
    if (!freeze_state_ && wet_seen_ >= 0 && wet_peak_ >= hc.wet_on && cold_surface &&
        a_.conductivity_drop >= hc.freeze_conductivity_drop) {
      freeze_state_ = true;
      warm_since_ = 0;
    }
  }
  if (freeze_state_) {
    if (a_.surface_valid && a_.surface_c >= hc.melt_clear_c) {
      if (warm_since_ == 0) warm_since_ = now;
      if (now - warm_since_ >= hc.melt_clear_hold) {
        freeze_state_ = false;
        freeze_plateau_ = false;
        wet_peak_ = 0.0f;
        wet_seen_ = -1;
      }
    } else {
      warm_since_ = 0;
    }
  }
  a_.freeze_observed = freeze_state_;
  const float conf_wet = wet_ok ? 1.0f : 0.4f;

  // ---- 4. Forecast usability -------------------------------------------------
  const bool fc_ok = fc.valid && (now - fc.received) <= hc.forecast_max_age;
  const bool fc_precip = fc_ok && (fc.precip_prob_1h >= hc.forecast_precip_prob_on ||
                                   fc.freezing_precip);

  // ---- 5. Trend + prediction -------------------------------------------------
  if (a_.surface_valid) {
    trend_.add(now, a_.surface_c);
    if (auto f = trend_.fit(hc.trend_min_span)) {
      a_.trend_valid = true;
      a_.trend_c_per_min = static_cast<float>(f->slope_per_s * 60.0);
      const float slope_s = static_cast<float>(f->slope_per_s);
      // Contact-only lag compensation. Without the IR sensor the surface is
      // the DS18B20 taped to the tile, a first-order lag (time constant tau)
      // behind the skin. During a steady ramp the lag error is slope * tau,
      // so the skin is estimated as contact + slope * tau. Applied only while
      // cooling (the conservative direction), capped, and only to a contact-
      // only reading: the trend itself is fitted to the raw value.
      if (!ir_ok && ct_ok && slope_s < 0.0f && hc.contact_lag_tau_s > 0.0f) {
        a_.lag_comp_c = std::max(-hc.contact_lag_max_c, slope_s * hc.contact_lag_tau_s);
        a_.surface_c += a_.lag_comp_c;
      }
      if (a_.trend_c_per_min <= -hc.trend_min_slope_c_per_min && a_.surface_c > hc.ice_c) {
        a_.time_to_freeze_s = (a_.surface_c - hc.ice_c) / -slope_s;
      }
    }
  } else {
    trend_.reset();
  }
  // Latent-heat plateau: a freezing film holds near 0 C while it releases
  // heat. Supporting evidence only (it can be brief); shown in the explanation.
  if (freeze_state_ && a_.trend_valid && std::fabs(a_.trend_c_per_min) <= hc.plateau_max_slope_c_per_min &&
      a_.surface_c >= -1.0f && a_.surface_c <= hc.freeze_detect_max_c) {
    freeze_plateau_ = true;
  }
  a_.freeze_plateau = freeze_plateau_;

  // ---- 6. Moisture and cold evidence ------------------------------------------
  const bool condensing =
      a_.surface_valid && a_.dew_valid && (a_.surface_c - a_.dew_point_c) <= hc.dew_margin_c;
  float moisture = a_.wet ? std::max(a_.wetness, hc.wet_on) : a_.wetness * 0.5f;
  if (condensing) moisture = std::max(moisture, 0.6f);
  if (fc_precip) moisture = std::max(moisture, 0.4f * std::max(fc.precip_prob_1h, 0.5f));
  a_.moisture = clampf(moisture, 0.0f, 1.0f);
  a_.cold = a_.surface_valid ? ramp(a_.surface_c, hc.clear_above_c, hc.ice_c) : 0.0f;

  // Prediction with hysteresis: raise immediately, clear only after the raw
  // condition has been absent for prediction_clear_hold, or at once if the
  // surface is warming. Noise around the threshold must not toggle it.
  const bool raw_pred = a_.time_to_freeze_s >= 0.0f &&
                        a_.time_to_freeze_s <= hc.prediction_horizon_s &&
                        (a_.wet || condensing || fc_precip);
  if (raw_pred) {
    pred_state_ = true;
    pred_absent_since_ = 0;
  } else if (pred_state_) {
    if (pred_absent_since_ == 0) pred_absent_since_ = now;
    const bool warming = a_.trend_valid && a_.trend_c_per_min > 0.0f;
    if (warming || now - pred_absent_since_ >= hc.prediction_clear_hold) pred_state_ = false;
  }
  a_.icing_predicted = pred_state_;

  // ---- 7. Classification with threshold hysteresis ---------------------------
  // Once in a colder class, require 0.3 C of warming to leave it.
  constexpr float kHyst = 0.3f;
  const float ice_th = hc.ice_c + (prev == Hazard::IcingLikely ? kHyst : 0.0f);
  const bool was_cold_class = prev == Hazard::IcingPossible || prev == Hazard::IcingLikely ||
                              prev == Hazard::FrostRisk;
  const float margin_th = hc.freeze_margin_c + (was_cold_class ? kHyst : 0.0f);

  Hazard h = Hazard::Clear;
  if (a_.surface_valid) {
    if ((a_.wet && a_.surface_c <= ice_th) || (freeze_state_ && a_.surface_c <= hc.melt_clear_c)) {
      h = Hazard::IcingLikely;
    } else if ((a_.wet || fc_precip) && a_.surface_c <= margin_th) {
      h = Hazard::IcingPossible;
    } else if (condensing && a_.surface_c <= margin_th) {
      h = Hazard::FrostRisk;
    } else if (a_.wet) {
      h = Hazard::Wet;
    }
  } else if (freeze_state_) {
    h = Hazard::IcingLikely;  // surface reading lost after a freeze: keep the conservative class
  } else if (a_.wet) {
    h = Hazard::Wet;
  }
  a_.hazard = h;
  prev_hazard_ = h;
  if (h == Hazard::IcingLikely) {
    // Already at the predicted condition: the forecast of it is moot.
    pred_state_ = false;
    pred_absent_since_ = 0;
    a_.icing_predicted = false;
  }

  // ---- 8. Risk score: additive named factors ---------------------------------
  if (freeze_state_) a_.moisture = std::max(a_.moisture, 0.8f);  // frozen film is still a film
  if (a_.surface_valid) {
    add_factor(FactorId::SurfaceTemp, a_.surface_c, 55.0f * a_.cold * a_.moisture, Provenance::Measured);
  }
  if (wet_ok || a_.wet) {
    add_factor(FactorId::SurfaceWater, a_.wetness,
               a_.wet ? 30.0f * std::max(a_.wetness, hc.wet_on) : 0.0f, Provenance::Measured);
  }
  if (freeze_state_ || a_.conductivity_drop > 0.0f) {
    // Replaces the water contribution the frozen film no longer produces.
    add_factor(FactorId::FilmFreeze, a_.conductivity_drop, freeze_state_ ? 30.0f : 0.0f,
               Provenance::Derived);
    if (freeze_state_) a_.moisture = std::max(a_.moisture, hc.wet_on);
  }
  if (a_.dew_valid && a_.surface_valid) {
    add_factor(FactorId::DewMargin, a_.surface_c - a_.dew_point_c,
               condensing ? 8.0f * a_.cold : 0.0f, Provenance::Derived);
  }
  if (a_.trend_valid) {
    add_factor(FactorId::SurfaceTrend, a_.trend_c_per_min,
               a_.icing_predicted ? 10.0f : 0.0f, Provenance::Derived);
  }
  if (fc_ok) {
    const float c = std::min(15.0f, 5.0f * fc.precip_prob_1h + (fc.freezing_precip ? 7.0f : 0.0f) +
                                        (fc.alert_level >= 2 ? 3.0f : 0.0f));
    add_factor(FactorId::ForecastPrecip, fc.precip_prob_1h * 100.0f, c, Provenance::Forecast);
  }
  float risk = 0.0f;
  for (std::uint8_t i = 0; i < a_.n_factors; ++i) risk += a_.factors[i].contribution;
  a_.risk = clampf(risk, 0.0f, 100.0f);

  // ---- 9. Confidence ----------------------------------------------------------
  a_.confidence = clampf(0.6f * conf_surface + 0.3f * conf_wet + 0.1f * conf_ambient, 0.0f, 1.0f);
  a_.awareness_degraded = !a_.surface_valid || a_.confidence < hc.min_confidence;

  // ---- 10. Recommended response ----------------------------------------------
  Mode m = Mode::Normal;
  switch (h) {
    case Hazard::Clear: m = Mode::Normal; break;
    case Hazard::Wet: m = Mode::Caution; break;
    case Hazard::FrostRisk: m = Mode::Restricted; break;
    case Hazard::IcingPossible: m = Mode::Restricted; break;
    case Hazard::IcingLikely: m = Mode::Severe; break;
    case Hazard::Count: break;
  }
  if (a_.icing_predicted && severity(m) < severity(Mode::Restricted)) m = Mode::Restricted;
  if (a_.awareness_degraded && severity(m) < severity(Mode::Degraded)) m = Mode::Degraded;
  if (!a_.surface_valid && !wet_ok && hc.no_awareness_stops) m = Mode::SafeStop;  // no road-state awareness at all
  a_.recommended = m;

  explain(fc, fc_ok);
  return a_;
}

void HazardEngine::explain(const Forecast& fc, bool fc_ok) {
  char* out = a_.explanation;
  const std::size_t cap = sizeof a_.explanation;
  int n = 0;
  switch (a_.hazard) {
    case Hazard::Clear:
      n = std::snprintf(out, cap, "No surface water detected%s.",
                        a_.surface_valid ? "; surface above freezing margin" : "");
      break;
    case Hazard::Wet:
      n = std::snprintf(out, cap, "Water film on surface (index %.2f) at %.1f C.", a_.wetness,
                        a_.surface_c);
      break;
    case Hazard::FrostRisk:
      n = std::snprintf(out, cap,
                        "Surface %.1f C is within %.1f C of dew/frost point %.1f C: "
                        "condensation may freeze.",
                        a_.surface_c, a_.surface_c - a_.dew_point_c, a_.dew_point_c);
      break;
    case Hazard::IcingPossible:
      n = std::snprintf(out, cap, "%s with surface at %.1f C (freezing margin %.1f C).",
                        a_.wet ? "Water film" : "Precipitation forecast", a_.surface_c,
                        cfg_.hazard.freeze_margin_c);
      break;
    case Hazard::IcingLikely:
      if (a_.freeze_observed && !a_.wet) {
        n = std::snprintf(out, cap,
                          "Film conductivity fell %.0f%% with the surface at %.1f C: water film "
                          "likely frozen, not dried.",
                          a_.conductivity_drop * 100.0f, a_.surface_c);
      } else {
        n = std::snprintf(out, cap,
                          "Water film (index %.2f) on a surface at %.1f C: ice formation likely.",
                          a_.wetness, a_.surface_c);
      }
      break;
    case Hazard::Count: break;
  }
  if (n < 0) n = 0;
  if (a_.icing_predicted) appendf(out, cap, n, " Trend %.2f C/min reaches 0 C in ~%.0f s.", a_.trend_c_per_min,
                                 a_.time_to_freeze_s);
  if (a_.freeze_plateau) appendf(out, cap, n, " Latent-heat plateau seen near 0 C.");
  if (a_.surface_disagree) appendf(out, cap, n, " Surface sensors disagree; using colder reading.");
  if (!a_.surface_valid) appendf(out, cap, n, " Surface temperature unavailable.");
  if (fc_ok && fc.freezing_precip) appendf(out, cap, n, " Forecast: freezing precipitation.");
}

}  // namespace sg
