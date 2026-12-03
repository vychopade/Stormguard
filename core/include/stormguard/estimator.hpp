// SPDX-License-Identifier: Apache-2.0
// Converts raw MCU sensor frames into validated channel values with explicit
// health, freshness and provenance. Everything downstream (hazard engine,
// supervisor, UI) consumes ChannelState, never raw counts.
#pragma once

#include <array>
#include <cstdint>

#include "stormguard/config.hpp"
#include "stormguard/protocol.hpp"
#include "stormguard/types.hpp"

namespace sg {

struct ChannelState {
  float value = 0.0f;
  Micros updated = 0;       ///< host time of last accepted sample
  Health health = Health::Missing;
  std::uint32_t accepted = 0;
  std::uint32_t rejected_range = 0;
  std::uint32_t rejected_spike = 0;
  std::uint32_t invalid_flagged = 0;
  bool has_value() const { return accepted > 0; }
};

class Estimator {
 public:
  explicit Estimator(const CoreConfig& cfg) : cfg_(cfg) {}

  /// Ingest one decoded sensor frame received at host time `rx`.
  void ingest(const proto::SensorFrame& f, Micros rx);
  /// Re-evaluate staleness at time `now` (call every control tick).
  void refresh(Micros now);

  const ChannelState& channel(Channel c) const { return ch_[static_cast<std::size_t>(c)]; }
  bool usable(Channel c) const {
    const auto h = channel(c).health;
    return h == Health::Ok || h == Health::Suspect;
  }

  bool motor_power_present() const { return motor_power_; }
  bool estop_sense() const { return estop_sense_; }
  bool mcu_failsafe() const { return mcu_failsafe_; }
  bool driver_fault() const { return driver_fault_; }
  /// Motor current in A from the driver's current-sense output; negative if not measured.
  double motor_current_a() const { return current_valid_ ? motor_current_mA_ / 1000.0 : -1.0; }
  std::int16_t pwm_applied() const { return pwm_applied_; }
  std::int32_t encoder_count() const { return encoder_count_; }

 private:
  void accept(Channel c, float v, bool valid_flag, bool fresh, Micros rx);

  const CoreConfig& cfg_;
  std::array<ChannelState, kChannelCount> ch_{};
  static constexpr std::uint8_t kSpikeConfirm = 5;  // ~0.5 s at 10 Hz
  std::array<Micros, kChannelCount> suspect_until_{};
  std::array<std::uint8_t, kChannelCount> pending_jumps_{};
  std::array<float, kChannelCount> pending_value_{};
  bool motor_power_ = false;
  bool estop_sense_ = false;
  bool mcu_failsafe_ = false;
  bool driver_fault_ = false;
  bool current_valid_ = false;
  std::uint16_t motor_current_mA_ = 0;
  std::int16_t pwm_applied_ = 0;
  std::int32_t encoder_count_ = 0;
};

/// Converts the conductive plate ADC reading to a 0..1 wetness index.
float normalise_wetness(std::uint16_t raw, const WetCalibration& cal);

}  // namespace sg
