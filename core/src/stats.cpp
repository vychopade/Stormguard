// SPDX-License-Identifier: Apache-2.0
#include "stormguard/stats.hpp"

#include <cmath>

namespace sg {

void LatencyStats::record(std::int64_t us) {
  if (us < 0) us = 0;
  const std::size_t bin = us > kMaxUs ? kMaxUs + 1 : static_cast<std::size_t>(us);
  ++hist_[bin];
  if (count_ == 0 || us < min_) min_ = us;
  if (count_ == 0 || us > max_) max_ = us;
  sum_ += us;
  ++count_;
}

void LatencyStats::reset() {
  hist_.fill(0);
  count_ = 0;
  min_ = max_ = sum_ = 0;
}

std::int64_t LatencyStats::quantile(double q) const {
  if (count_ == 0) return 0;
  if (q <= 0.0) return min_;
  if (q >= 1.0) return max_;
  // Nearest-rank definition.
  const auto rank = static_cast<std::uint64_t>(std::ceil(q * static_cast<double>(count_)));
  std::uint64_t seen = 0;
  for (std::size_t i = 0; i < hist_.size(); ++i) {
    seen += hist_[i];
    if (seen >= rank) return i > kMaxUs ? static_cast<std::int64_t>(kMaxUs) + 1 : static_cast<std::int64_t>(i);
  }
  return max_;
}

std::uint64_t LatencyStats::over(std::int64_t threshold_us) const {
  if (threshold_us < 0) return count_;
  std::uint64_t n = 0;
  const std::size_t start = threshold_us >= kMaxUs ? kMaxUs + 1 : static_cast<std::size_t>(threshold_us) + 1;
  for (std::size_t i = start; i < hist_.size(); ++i) n += hist_[i];
  return n;
}

LatencyStats::Summary LatencyStats::summary() const {
  return Summary{count_, min(), quantile(0.50), quantile(0.95), quantile(0.99), max(), mean()};
}

}  // namespace sg
