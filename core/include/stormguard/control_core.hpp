// SPDX-License-Identifier: Apache-2.0
// ControlCore wires the estimator, hazard engine, supervisor and speed
// controller into one deterministic control step. It is OS-agnostic: the
// QNX runtime, the host simulator and the replay tool all drive it, and the
// runtime supplies timestamps and timing measurements.
#pragma once

#include <array>
#include <cstdint>

#include "stormguard/config.hpp"
#include "stormguard/controller.hpp"
#include "stormguard/envelope.hpp"
#include "stormguard/estimator.hpp"
#include "stormguard/hazard.hpp"
#include "stormguard/protocol.hpp"
#include "stormguard/stats.hpp"
#include "stormguard/supervisor.hpp"
#include "stormguard/types.hpp"

namespace sg {

/// Measurements the runtime takes around each control cycle.
struct CycleTiming {
  Micros release = 0;    ///< scheduled release time of this cycle
  Micros wake = 0;       ///< when the control thread actually started running
  Micros decided = 0;    ///< after ControlCore::tick returned
  Micros sent = 0;       ///< after the command bytes were handed to the driver
};

struct TimingSummary {
  LatencyStats::Summary period_error{};      ///< |actual period - nominal|
  LatencyStats::Summary wake_latency{};      ///< wake - release
  LatencyStats::Summary exec{};              ///< decided - wake
  LatencyStats::Summary sensor_to_decision{};///< frame rx -> decision
  LatencyStats::Summary decision_to_tx{};    ///< decision -> bytes written
  LatencyStats::Summary link_rtt{};          ///< command sent -> echoed (minus MCU hold time)
  std::uint64_t cycles = 0;
  std::uint64_t deadline_misses = 0;
  Micros deadline = 0;
  bool measured = false;  ///< false when timing comes from simulated time
};

struct LinkStatus {
  bool alive = false;
  Micros last_frame = 0;
  std::uint32_t frames_ok = 0;
  std::uint32_t crc_errors = 0;
  std::uint32_t framing_errors = 0;
  std::uint32_t seq_gaps = 0;
  std::uint32_t link_losses = 0;
  Micros last_loss_detect_ms = 0;  ///< detection delay of the last loss (ms)
};

struct Snapshot {
  Micros t = 0;
  DataSource source = DataSource::Simulation;
  std::uint64_t cycle = 0;
  Mode mode = Mode::SafeStop;
  ModeReason reason = ModeReason::Startup;
  Micros mode_since = 0;
  Mode pending = Mode::SafeStop;
  Micros recovery_remaining = 0;
  Assessment assessment{};
  std::array<ChannelState, kChannelCount> channels{};
  ControlOutput control{};
  std::int16_t pwm_applied = 0;
  bool motor_power = false;
  bool estop = false;
  bool mcu_failsafe = false;
  bool driver_fault = false;
  double motor_current_a = -1.0;  ///< < 0: not measured
  bool envelope_enabled = false;
  Envelope envelope{};
  Forecast forecast{};
  LinkStatus link{};
  TimingSummary timing{};
  std::uint64_t event_next = 0;
};

class ControlCore {
 public:
  ControlCore(const CoreConfig& cfg, DataSource source);

  void on_sensor_frame(const proto::SensorFrame& f, Micros rx);
  void on_decode_stats(const proto::StreamDecoder::Stats& s);
  void on_forecast(const Forecast& f) { forecast_ = f; }
  void set_demand_rpm(float rpm) { demand_rpm_ = rpm; }
  float demand_rpm() const { return demand_rpm_; }

  /// One control cycle at time `now`. Returns the command to transmit.
  proto::CommandFrame tick(Micros now);
  /// Runtime reports timing for the cycle just executed.
  void record_timing(const CycleTiming& t);
  /// Runtime reports the time the command with `seq` was transmitted.
  void note_sent(std::uint16_t seq, Micros t) { sent_at_[seq % sent_at_.size()] = {seq, t}; }

  void fill_snapshot(Snapshot& s) const;
  const EventLog& events() const { return log_; }
  EventLog& events() { return log_; }
  void reset_timing();
  void set_timing_measured(bool m) { timing_measured_ = m; }

  const CoreConfig& config() const { return cfg_; }
  Mode mode() const { return sup_.mode(); }
  const Assessment& assessment() const { return hazard_.last(); }
  const Envelope& envelope() const { return env_; }

 private:
  void track_health_events(Micros now);

  const CoreConfig& cfg_;
  DataSource source_;
  Estimator est_;
  HazardEngine hazard_;
  Supervisor sup_;
  SpeedController ctl_;
  EventLog log_;
  Forecast forecast_{};
  float demand_rpm_ = 0.0f;
  ControlOutput last_out_{};
  Envelope env_{};
  std::uint16_t cmd_seq_ = 0;
  std::uint64_t cycle_ = 0;
  Micros last_tick_ = 0;
  Micros last_wake_ = 0;

  // link
  LinkStatus link_{};
  bool have_frame_ = false;
  std::uint16_t last_rx_seq_ = 0;
  Micros last_frame_rx_ = 0;
  Micros link_lost_at_ = 0;
  struct Sent { std::uint16_t seq; Micros t; };
  std::array<Sent, 64> sent_at_{};
  std::uint16_t last_echo_ = 0xFFFF;

  // health edge tracking for events
  std::array<Health, kChannelCount> prev_health_{};
  Hazard prev_hazard_ = Hazard::Clear;
  bool prev_predicted_ = false;
  bool prev_freeze_ = false;

  // timing
  bool timing_measured_ = false;
  LatencyStats period_err_, wake_lat_, exec_, s2d_, d2tx_, rtt_;
  std::uint64_t deadline_misses_ = 0;
  Micros pending_rx_for_decision_ = -1;
};

}  // namespace sg
