// SPDX-License-Identifier: Apache-2.0
#pragma once
// Detects a periodic release timer that has drifted off its release grid.
//
// sg-controld arms one absolute periodic timer and measures every cycle
// against the grid it started on. If the timer's phase shifts (seen in a QNX
// VM after a host stall: cycles kept a 20 ms period but every wake sat a
// constant 5.7 ms behind the grid), each later cycle is reported late
// although the loop runs normally. A real overload looks different: wake
// latency varies, or exceeds a whole period and is handled as skipped slots.
//
// The guard reports a constant lateness above the deadline but below one
// period, held for `cycles_needed` consecutive cycles. The runtime then
// re-arms the timer onto a fresh absolute grid and counts the re-arm, so
// the event stays visible. Late cycles before the re-arm still count as
// deadline misses; nothing is hidden.
#include <cstdint>

namespace sg {

class TimerPhaseGuard {
 public:
  TimerPhaseGuard(std::int64_t period_ns, std::int64_t deadline_ns, std::uint32_t cycles_needed)
      : period_ns_(period_ns), deadline_ns_(deadline_ns), needed_(cycles_needed ? cycles_needed : 1) {}

  /// Feed the wake latency (wake - release, ns) of the cycle that just ran,
  /// after skipped slots were accounted. Returns true when the timer should
  /// be re-armed; the run count then starts again.
  bool update(std::int64_t wake_latency_ns) {
    if (wake_latency_ns > deadline_ns_ && wake_latency_ns < period_ns_) {
      if (++run_ >= needed_) {
        run_ = 0;
        return true;
      }
    } else {
      run_ = 0;
    }
    return false;
  }

  void reset() { run_ = 0; }
  std::uint32_t run() const { return run_; }

 private:
  std::int64_t period_ns_;
  std::int64_t deadline_ns_;
  std::uint32_t needed_;
  std::uint32_t run_ = 0;
};

/// The first absolute release on the `period_ns` grid strictly after `now_ns`
/// plus one spare period, so the timer is never armed in the past.
inline std::int64_t next_grid_release(std::int64_t now_ns, std::int64_t period_ns) {
  return (now_ns / period_ns + 2) * period_ns;
}

}  // namespace sg
