// SPDX-License-Identifier: Apache-2.0
#include "stormguard/signal.hpp"

#include <cmath>

namespace sg {

void TrendEstimator::evict(Micros now) {
  while (count_ > 0 && now - at(0).t > window_) {
    head_ = (head_ + 1) % kCapacity;
    --count_;
  }
}

void TrendEstimator::add(Micros t, float value) {
  if (count_ > 0) {
    const Sample& last = at(count_ - 1);
    if (t < last.t) {  // time went backwards: restart rather than corrupt the fit
      reset();
    } else if (t - last.t < min_spacing_) {
      return;
    }
  }
  evict(t);
  if (count_ == kCapacity) {
    head_ = (head_ + 1) % kCapacity;
    --count_;
  }
  buf_[(head_ + count_) % kCapacity] = Sample{t, value};
  ++count_;
}

std::optional<TrendEstimator::Fit> TrendEstimator::fit(Micros min_span) const {
  if (count_ < 5) return std::nullopt;
  const Micros t0 = at(0).t;
  const Micros tn = at(count_ - 1).t;
  if (tn - t0 < min_span) return std::nullopt;
  // Regress on seconds relative to the newest sample for numerical stability.
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  const double n = static_cast<double>(count_);
  for (std::size_t i = 0; i < count_; ++i) {
    const double x = to_seconds(at(i).t - tn);
    const double y = static_cast<double>(at(i).v);
    sx += x; sy += y; sxx += x * x; sxy += x * y;
  }
  const double den = n * sxx - sx * sx;
  if (std::fabs(den) < 1e-12) return std::nullopt;
  Fit f;
  f.slope_per_s = (n * sxy - sx * sy) / den;
  f.intercept = (sy - f.slope_per_s * sx) / n;
  double ss = 0;
  for (std::size_t i = 0; i < count_; ++i) {
    const double x = to_seconds(at(i).t - tn);
    const double r = static_cast<double>(at(i).v) - (f.intercept + f.slope_per_s * x);
    ss += r * r;
  }
  f.residual_std = std::sqrt(ss / n);
  f.span = tn - t0;
  f.n = count_;
  return f;
}

float dew_point_c(float t, float rh) {
  // Magnus coefficients (Alduchov & Eskridge 1996) over water.
  constexpr float a = 17.625f, b = 243.04f;
  rh = clampf(rh, 1.0f, 100.0f);
  const float g = std::log(rh / 100.0f) + a * t / (b + t);
  return b * g / (a - g);
}

float frost_point_c(float t, float rh) {
  // Magnus coefficients over ice.
  constexpr float aw = 17.625f, bw = 243.04f;
  constexpr float ai = 22.587f, bi = 273.86f;
  rh = clampf(rh, 1.0f, 100.0f);
  // Vapour pressure ratio is the same; solve for ice-saturation temperature.
  const float g = std::log(rh / 100.0f) + aw * t / (bw + t);
  return bi * g / (ai - g);
}

}  // namespace sg
