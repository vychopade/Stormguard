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
#include "stormguard/operator.hpp"
#include "stormguard/protocol.hpp"
#include "stormguard/stats.hpp"
#include "stormguard/supervisor.hpp"
#include "stormguard/types.hpp"
#include "stormguard/vehicle.hpp"

namespace sg {

/// Measurements the runtime takes around each control cycle.
struct CycleTiming {
  Micros release = 0;    ///< scheduled release time of this cycle
  Micros wake = 0;       ///< when the control thread actually started running
  Micros decided = 0;    ///< after ControlCore::tick returned
  Micros sent = 0;       ///< after the command bytes were handed to the driver
  Micros cpu = -1;       ///< CPU time the control thread used this cycle (< 0: not measured)
};

struct TimingSummary {
  LatencyStats::Summary period_error{};      ///< |actual period - nominal|
  LatencyStats::Summary wake_latency{};      ///< wake - release
  LatencyStats::Summary exec{};              ///< decided - wake
  LatencyStats::Summary sensor_to_decision{};///< frame rx -> decision
  LatencyStats::Summary decision_to_tx{};    ///< decision -> bytes written
  LatencyStats::Summary link_rtt{};          ///< command sent -> echoed (minus MCU hold time)
  LatencyStats::Summary cpu{};               ///< control-thread CPU time per cycle (thread CPU clock)
  std::uint64_t cycles = 0;
  std::uint64_t deadline_misses = 0;         ///< late cycles plus skipped release slots
  std::uint64_t skipped_slots = 0;           ///< releases that never ran (overrun by whole periods)
  std::uint64_t timer_rephases = 0;          ///< times the release timer was re-armed after losing phase
  float process_cpu_pct = -1.0f;             ///< controller process CPU, % of one core (< 0: not measured)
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

/// Roadside Weather Unit stream (V2I road-weather data over the network).
struct RwuStatus {
  bool alive = false;
  Micros last_frame = 0;
  std::uint32_t frames = 0;
  std::uint32_t seq_gaps = 0;
  std::uint32_t losses = 0;
};

/// Car state for telemetry (vehicle profile only).
struct CarState {
  bool enabled = false;
  bool stand_test = false;         ///< sg-controld --stand (VehicleConfig::stand_test)
  LineReading line{};
  Guidance guidance{};
  WheelPwm wheels{};
  float left_rpm = 0.0f, right_rpm = 0.0f;
  float speed_mps = 0.0f;
  double odometer_m = 0.0;
  double range_m = -1.0;           ///< < 0: not usable
  std::int16_t pwm_applied_l = 0, pwm_applied_r = 0;
  bool motor_no_power = false;
  bool motor_timeout = false;
  double vbat_v = -1.0;
  RwuStatus rwu{};
};

/// Operating mode, arming and the plain-language restriction (car only).
struct DriveState {
  OperatorStatus op{};
  float requested_rpm = 0.0f;   ///< signed operator request (AUTO: cruise demand)
  float permitted_rpm = 0.0f;   ///< largest |speed| all limits allow right now
  float requested_pct = 0.0f;   ///< of max_rpm
  float permitted_pct = 0.0f;
  ShortName binding = "none";   ///< the tightest limit: envelope, obstacle, lateral, ...
  char restriction[224] = {};   ///< e.g. "Requested 80%. Permitted 32%. Restriction: ..."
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
  CarState car{};
  DriveState drive{};
  Forecast forecast{};
  LinkStatus link{};
  TimingSummary timing{};
  std::uint64_t event_next = 0;
};

class ControlCore {
 public:
  ControlCore(const CoreConfig& cfg, DataSource source);

  void on_sensor_frame(const proto::SensorFrame& f, Micros rx);
  /// A Roadside Weather Unit frame (forwarded over the network).
  void on_rwu_frame(const proto::SensorFrame& f, Micros rx);
  void on_decode_stats(const proto::StreamDecoder::Stats& s);
  void on_forecast(const Forecast& f) { forecast_ = f; }
  void set_demand_rpm(float rpm) { demand_rpm_ = rpm; }
  float demand_rpm() const { return demand_rpm_; }

  // Operator commands (operator.hpp). Car profile only; the bench profile
  // refuses them. Each returns ok=false with a reason when refused.
  OpResult op_arm(Micros now);
  OpResult op_disarm(Micros now);
  OpResult op_set_mode(DriveMode m, Micros now);
  OpResult op_manual(float throttle, float turn, float speed, Micros now);
  const OperatorControl& op() const { return op_; }

  /// One control cycle at time `now`. Returns the command to transmit.
  proto::CommandFrame tick(Micros now);
  /// Runtime reports timing for the cycle just executed.
  void record_timing(const CycleTiming& t);
  /// Runtime reports release slots that were skipped after an overrun; each
  /// counts as a deadline miss (it never produced a command).
  void note_skipped_slots(std::uint64_t n) {
    skipped_slots_ += n;
    deadline_misses_ += n;
  }
  /// Runtime reports that it re-armed its release timer onto a fresh grid
  /// because wake latency sat at a constant offset (TimerPhaseGuard).
  void note_timer_rephase() { ++timer_rephases_; }
  void set_process_cpu(float pct) { process_cpu_pct_ = pct; }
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
  const Guidance& guidance() const { return guidance_; }
  const RwuStatus& rwu() const { return rwu_; }

 private:
  void track_health_events(Micros now);
  void track_vehicle_events(Micros now);
  void explain_restriction(Mode mode);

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
  // car
  OperatorControl op_;
  DriveState drive_{};
  VehicleGuidance guide_;
  DifferentialLoop diff_;
  LineReading line_{};
  Guidance guidance_{};
  WheelPwm wheels_{};
  double odometer_m_ = 0.0;
  RwuStatus rwu_{};
  bool have_rwu_ = false;
  std::uint16_t last_rwu_seq_ = 0;
  bool prev_line_lost_ = false, prev_hold_ = false, prev_range_fb_ = false, prev_motor_timeout_ = false;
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
  LatencyStats period_err_, wake_lat_, exec_, s2d_, d2tx_, rtt_, cpu_;
  std::uint64_t deadline_misses_ = 0;
  std::uint64_t skipped_slots_ = 0;
  std::uint64_t timer_rephases_ = 0;
  float process_cpu_pct_ = -1.0f;
  Micros pending_rx_for_decision_ = -1;
};

}  // namespace sg
