// SPDX-License-Identifier: Apache-2.0
// Independent safety logic that runs on the microcontroller (and inside the
// simulator's virtual MCU). It does not trust the host: it enforces a command
// watchdog, PWM bounds, slew limiting and stall protection on its own.
//
// Freestanding: integer math only, no heap, no STL containers, so the same
// source compiles into the RP2350 firmware.
#pragma once

#include <cstdint>

namespace sg {

struct McuSafetyConfig {
  std::uint32_t watchdog_us = 200000;     ///< host silence before failsafe
  std::uint16_t rearm_commands = 5;       ///< in-order commands with motor_enable clear (seq + 1 each) to leave failsafe
  std::uint16_t seq_window = 16;          ///< accept seq last+1 .. last+16 while running (lost frames allowed)
  std::int16_t pwm_limit = 1000;
  std::int16_t slew_per_ms = 8;           ///< max |dPWM| per millisecond (0..1000 in 125 ms)
  std::int16_t failsafe_slew_per_ms = 4;  ///< ramp-down rate when the host is lost
  std::int16_t stall_pwm = 650;           ///< |pwm| above which a stall is suspected
  std::int16_t stall_drpm = 20;           ///< |speed| below which (deci-rpm) the wheel is stalled
  std::uint32_t stall_us = 1500000;
};

class McuSafety {
 public:
  explicit McuSafety(const McuSafetyConfig& cfg = McuSafetyConfig{}) : cfg_(cfg) {}

  /// A valid command frame arrived at MCU time `now_us`.
  void on_command(std::uint16_t seq, bool motor_enable, std::int16_t pwm, std::uint32_t now_us);

  /// Advance to `now_us`; returns the PWM to apply to the driver.
  /// `estop_open` is the E-stop sense input; `wheel_drpm` measured speed.
  std::int16_t tick(std::uint32_t now_us, bool estop_open, std::int16_t wheel_drpm);

  bool failsafe() const { return failsafe_; }
  bool stalled() const { return stalled_; }
  std::uint16_t last_seq() const { return last_seq_; }
  std::uint32_t command_age_us(std::uint32_t now_us) const {
    return have_cmd_ ? now_us - last_cmd_us_ : 0xFFFFFFFFu;
  }
  std::int16_t applied() const { return applied_; }
  std::uint32_t failsafe_trips() const { return trips_; }
  /// Frames ignored for a duplicate, old or out-of-window sequence number.
  std::uint32_t rejected() const { return rejected_; }

 private:
  McuSafetyConfig cfg_;
  bool have_cmd_ = false;
  std::uint32_t last_cmd_us_ = 0;
  std::uint32_t last_tick_us_ = 0;
  bool ticked_ = false;
  std::uint16_t last_seq_ = 0;
  std::int16_t requested_ = 0;
  bool enable_ = false;
  bool failsafe_ = true;  ///< start safe until the host proves it is alive
  std::uint16_t good_streak_ = 0;
  std::int16_t applied_ = 0;
  bool stalled_ = false;
  std::uint32_t stall_start_us_ = 0;
  bool stall_timing_ = false;
  std::uint32_t trips_ = 0;
  std::uint32_t rejected_ = 0;
};

}  // namespace sg
