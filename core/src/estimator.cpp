// SPDX-License-Identifier: Apache-2.0
#include "stormguard/estimator.hpp"

#include <cmath>

#include "stormguard/signal.hpp"

namespace sg {

float normalise_wetness(std::uint16_t raw, const WetCalibration& cal) {
  return clampf((static_cast<float>(raw) - cal.dry_raw) / (cal.wet_raw - cal.dry_raw), 0.0f,
                1.2f);
}

void Estimator::accept(Channel c, float v, bool valid_flag, bool fresh, Micros rx) {
  const auto i = static_cast<std::size_t>(c);
  auto& s = ch_[i];
  const auto& lim = cfg_.channels[i];
  if (!fresh) return;  // sensor produced no new sample this frame
  if (!valid_flag) {
    ++s.invalid_flagged;
    s.health = Health::Invalid;
    s.updated = rx;  // the MCU is talking about it; it is just not valid
    return;
  }
  if (!std::isfinite(v) || v < lim.min || v > lim.max) {
    ++s.rejected_range;
    s.health = Health::Invalid;
    s.updated = rx;
    return;
  }
  const bool jump = lim.max_step > 0.0f && s.has_value() && s.health != Health::Stale &&
                    s.health != Health::Invalid && std::fabs(v - s.value) > lim.max_step;
  if (jump) {
    // Reject an implausible jump but keep the previous value. A genuine step
    // change persists: after kSpikeConfirm consecutive jumped samples that
    // agree with each other, it is accepted as the new level.
    const bool consistent =
        pending_jumps_[i] > 0 && std::fabs(v - pending_value_[i]) <= lim.max_step;
    pending_jumps_[i] = consistent ? pending_jumps_[i] + 1 : 1;
    pending_value_[i] = v;
    if (pending_jumps_[i] < kSpikeConfirm) {
      ++s.rejected_spike;
      s.health = Health::Suspect;
      suspect_until_[i] = rx + from_ms(500);
      return;
    }
  }
  pending_jumps_[i] = 0;
  s.value = v;
  s.updated = rx;
  ++s.accepted;
  if (suspect_until_[i] == 0 || rx > suspect_until_[i]) {
    suspect_until_[i] = 0;
    s.health = Health::Ok;
  } else {
    s.health = Health::Suspect;
  }
}

void Estimator::ingest_weather(const proto::SensorFrame& f, Micros rx) {
  using namespace proto;
  const auto has = [&](std::uint16_t bit) { return (f.flags & bit) != 0; };
  const bool bme = has(kFlagBmeValid), fresh_bme = has(kFlagFreshBme);
  accept(Channel::AirTemp, f.air_temp_cC / 100.0f, bme, fresh_bme, rx);
  accept(Channel::Humidity, f.humidity_cPct / 100.0f, bme, fresh_bme, rx);
  accept(Channel::Pressure, f.pressure_dhPa / 10.0f, bme, fresh_bme, rx);
  accept(Channel::SurfaceIr, f.surface_ir_cC / 100.0f, has(kFlagIrValid), has(kFlagFreshIr), rx);
  accept(Channel::SurfaceContact, f.surface_contact_cC / 100.0f, has(kFlagContactValid),
         has(kFlagFreshContact), rx);
  accept(Channel::Wetness, normalise_wetness(f.wet_raw, cfg_.wet), has(kFlagWetValid),
         has(kFlagFreshWet), rx);
}

void Estimator::ingest(const proto::SensorFrame& f, Micros rx) {
  using namespace proto;
  if ((f.flags2 & kF2Rwu) != 0) {
    ingest_weather(f, rx);
    return;
  }
  const auto has = [&](std::uint16_t bit) { return (f.flags & bit) != 0; };
  const auto has2 = [&](std::uint16_t bit) { return (f.flags2 & bit) != 0; };
  const bool bme = has(kFlagBmeValid), fresh_bme = has(kFlagFreshBme);
  accept(Channel::AirTemp, f.air_temp_cC / 100.0f, bme, fresh_bme, rx);
  accept(Channel::Humidity, f.humidity_cPct / 100.0f, bme, fresh_bme, rx);
  accept(Channel::Pressure, f.pressure_dhPa / 10.0f, bme, fresh_bme, rx);
  accept(Channel::SurfaceIr, f.surface_ir_cC / 100.0f, has(kFlagIrValid), has(kFlagFreshIr), rx);
  accept(Channel::SurfaceContact, f.surface_contact_cC / 100.0f, has(kFlagContactValid),
         has(kFlagFreshContact), rx);
  accept(Channel::Wetness, normalise_wetness(f.wet_raw, cfg_.wet), has(kFlagWetValid),
         has(kFlagFreshWet), rx);
  accept(Channel::WheelSpeed, f.wheel_drpm / 10.0f, has(kFlagEncoderValid), true, rx);
  motor_power_ = has(kFlagMotorPowerPresent);
  estop_sense_ = has(kFlagEStopSense);
  mcu_failsafe_ = has(kFlagMcuFailsafe);
  driver_fault_ = has(kFlagDriverFault);
  current_valid_ = has(kFlagCurrentValid);
  motor_current_mA_ = f.motor_current_mA;
  pwm_applied_ = f.pwm_applied;
  encoder_count_ = f.encoder_count;

  vehicle_ = has2(kF2Vehicle);
  if (vehicle_) {
    accept(Channel::WheelSpeedR, f.wheel_r_drpm / 10.0f, has2(kF2EncoderRValid), true, rx);
    accept(Channel::Range, f.tof_mm / 1000.0f, has2(kF2TofValid), has2(kF2FreshTof), rx);
    line_valid_ = has2(kF2LineValid);
    if (line_valid_) {
      for (std::size_t i = 0; i < kLineChannels; ++i) line_raw_[i] = f.line_raw[i];
      line_updated_ = rx;
    }
    motor_no_power_ = has2(kF2MotorNoPower);
    motor_timeout_ = has2(kF2MotorTimeout);
    vbat_valid_ = has2(kF2VbatValid);
    vbat_mV_ = f.vbat_mV;
    pwm_applied_r_ = f.pwm_applied_r;
    encoder_count_r_ = f.encoder_count_r;
  }
}

void Estimator::refresh(Micros now) {
  for (std::size_t i = 0; i < kChannelCount; ++i) {
    auto& s = ch_[i];
    if (s.accepted == 0 && s.invalid_flagged == 0 && s.rejected_range == 0) {
      s.health = Health::Missing;
      continue;
    }
    if (now - s.updated > cfg_.channels[i].stale_after) {
      s.health = Health::Stale;
    } else if (s.health == Health::Suspect && suspect_until_[i] != 0 && now > suspect_until_[i]) {
      s.health = Health::Ok;
      suspect_until_[i] = 0;
    }
  }
}

}  // namespace sg
