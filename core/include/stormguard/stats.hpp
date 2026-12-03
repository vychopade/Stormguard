// SPDX-License-Identifier: Apache-2.0
// Latency/jitter statistics with exact percentiles at 1 us resolution up to
// kMaxUs, plus an overflow bucket whose true maximum is still tracked.
// Fixed memory, O(1) record, suitable for use inside a real-time loop.
#pragma once

#include <array>
#include <cstdint>

namespace sg {

class LatencyStats {
 public:
  static constexpr std::uint32_t kMaxUs = 50000;  ///< 50 ms histogram range

  void record(std::int64_t us);
  void reset();

  std::uint64_t count() const { return count_; }
  std::int64_t min() const { return count_ ? min_ : 0; }
  std::int64_t max() const { return count_ ? max_ : 0; }
  double mean() const { return count_ ? static_cast<double>(sum_) / static_cast<double>(count_) : 0.0; }
  /// q in [0,1]. Returns kMaxUs+1 for quantiles that fall into the overflow bucket.
  std::int64_t quantile(double q) const;
  std::uint64_t over(std::int64_t threshold_us) const;  ///< samples strictly above threshold

  struct Summary {
    std::uint64_t n;
    std::int64_t min, p50, p95, p99, max;
    double mean;
  };
  Summary summary() const;

 private:
  std::array<std::uint32_t, kMaxUs + 2> hist_{};  // [0..kMaxUs] plus overflow
  std::uint64_t count_ = 0;
  std::int64_t min_ = 0;
  std::int64_t max_ = 0;
  std::int64_t sum_ = 0;
};

}  // namespace sg
