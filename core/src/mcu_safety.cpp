// SPDX-License-Identifier: Apache-2.0
#include "stormguard/mcu_safety.hpp"

namespace sg {
namespace {
std::int16_t clamp16(std::int32_t v, std::int32_t lo, std::int32_t hi) {
  return static_cast<std::int16_t>(v < lo ? lo : (v > hi ? hi : v));
}
std::int32_t iabs(std::int32_t v) { return v < 0 ? -v : v; }
}  // namespace

void McuSafety::on_command(std::uint16_t seq, bool motor_enable, std::int16_t pwm,
                           std::uint32_t now_us) {
  // Sequence acceptance. While driving, only a frame that is newer than the
  // last one by 1..seq_window is accepted: a duplicate (replayed frame), an
  // older one (reordered or delayed) or a wild jump (another sender, a
  // corrupted-but-CRC-valid frame) is ignored and does not feed the
  // watchdog, so a host that keeps resending stale commands trips it. In
  // failsafe any sequence is taken as a new start (the host may have
  // restarted from 1), but leaving failsafe takes rearm_commands frames in
  // strict order with motor_enable clear: the host must first prove
  // that it commands a stop. A replayed or looping stream of driving frames
  // therefore can never re-enable the motors.
  const std::uint16_t ahead = static_cast<std::uint16_t>(seq - last_seq_);
  if (have_cmd_) {
    if (!failsafe_ && (ahead == 0 || ahead > cfg_.seq_window)) {
      ++rejected_;
      return;
    }
    if (failsafe_ && ahead == 0) {
      ++rejected_;
      return;
    }
  }
  const bool in_order = have_cmd_ && ahead == 1;
  have_cmd_ = true;
  last_cmd_us_ = now_us;
  last_seq_ = seq;
  enable_ = motor_enable;
  requested_ = clamp16(pwm, -cfg_.pwm_limit, cfg_.pwm_limit);
  if (failsafe_) {
    // motor_enable, not pwm == 0: a PWM passing through zero while the
    // host still drives must not count, and both wheels share the flag.
    good_streak_ = motor_enable ? 0 : (in_order ? static_cast<std::uint16_t>(good_streak_ + 1) : 1);
    if (good_streak_ >= cfg_.rearm_commands) {
      failsafe_ = false;
      good_streak_ = 0;
    }
  }
  if (stalled_ && requested_ == 0) stalled_ = false;  // re-arm after host releases
}

std::int16_t McuSafety::tick(std::uint32_t now_us, bool estop_open, std::int16_t wheel_drpm) {
  const std::uint32_t dt_us = ticked_ ? now_us - last_tick_us_ : 0;
  ticked_ = true;
  last_tick_us_ = now_us;

  if (!failsafe_ && (!have_cmd_ || now_us - last_cmd_us_ > cfg_.watchdog_us)) {
    failsafe_ = true;
    good_streak_ = 0;
    ++trips_;
  }

  std::int32_t target = (failsafe_ || !enable_ || stalled_) ? 0 : requested_;
  if (estop_open) target = 0;

  // Stall protection: high drive with no rotation for too long.
  if (iabs(applied_) >= cfg_.stall_pwm && iabs(wheel_drpm) < cfg_.stall_drpm) {
    if (!stall_timing_) {
      stall_timing_ = true;
      stall_start_us_ = now_us;
    } else if (now_us - stall_start_us_ >= cfg_.stall_us) {
      stalled_ = true;
      target = 0;
    }
  } else {
    stall_timing_ = false;
  }

  const std::int32_t rate = failsafe_ ? cfg_.failsafe_slew_per_ms : cfg_.slew_per_ms;
  std::int32_t max_step = static_cast<std::int32_t>((static_cast<std::int64_t>(rate) * dt_us) / 1000);
  if (max_step < 1 && dt_us > 0) max_step = 1;
  std::int32_t delta = target - applied_;
  if (delta > max_step) delta = max_step;
  if (delta < -max_step) delta = -max_step;
  applied_ = clamp16(applied_ + delta, -cfg_.pwm_limit, cfg_.pwm_limit);
  if (estop_open) applied_ = 0;  // power is gone anyway; reflect it immediately
  return applied_;
}

}  // namespace sg
