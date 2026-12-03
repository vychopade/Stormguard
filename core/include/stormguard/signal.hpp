// SPDX-License-Identifier: Apache-2.0
// Small signal-processing building blocks: EMA, time-windowed linear trend,
// and psychrometric helpers. Fixed capacity, no allocation.
#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "stormguard/types.hpp"

namespace sg {

/// Exponential moving average with explicit initialisation on first sample.
class Ema {
 public:
  explicit Ema(float alpha = 0.1f) : alpha_(alpha) {}
  float update(float x) {
    value_ = has_ ? value_ + alpha_ * (x - value_) : x;
    has_ = true;
    return value_;
  }
  void reset() { has_ = false; }
  bool has_value() const { return has_; }
  float value() const { return value_; }

 private:
  float alpha_;
  float value_ = 0.0f;
  bool has_ = false;
};

/// Least-squares slope over a sliding time window. Samples are decimated to at
/// most one per `min_spacing` so a 60 s window fits in a fixed buffer.
class TrendEstimator {
 public:
  static constexpr std::size_t kCapacity = 256;

  TrendEstimator(Micros window, Micros min_spacing)
      : window_(window), min_spacing_(min_spacing) {}

  void add(Micros t, float value);
  void reset() { count_ = 0; head_ = 0; }

  struct Fit {
    double slope_per_s = 0.0;  ///< units per second
    double intercept = 0.0;    ///< value at the newest sample time
    double residual_std = 0.0;
    Micros span = 0;
    std::size_t n = 0;
  };
  /// Returns a fit if at least `min_span` of history and 5 samples exist.
  std::optional<Fit> fit(Micros min_span) const;

 private:
  struct Sample { Micros t; float v; };
  void evict(Micros now);
  const Sample& at(std::size_t i) const { return buf_[(head_ + i) % kCapacity]; }

  std::array<Sample, kCapacity> buf_{};
  std::size_t head_ = 0;
  std::size_t count_ = 0;
  Micros window_;
  Micros min_spacing_;
};

/// Magnus-formula dew point (degC) over water. Valid roughly -45..60 C.
float dew_point_c(float air_temp_c, float rh_pct);
/// Frost point (degC) over ice, used when the surface is below 0 C.
float frost_point_c(float air_temp_c, float rh_pct);

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
/// Linear ramp: 0 at `zero_at`, 1 at `one_at` (either order), clamped.
inline float ramp(float x, float zero_at, float one_at) {
  if (zero_at == one_at) return x >= one_at ? 1.0f : 0.0f;
  return clampf((x - zero_at) / (one_at - zero_at), 0.0f, 1.0f);
}

}  // namespace sg
