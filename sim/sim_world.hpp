// SPDX-License-Identifier: Apache-2.0
// Simulated physical world: road-tile environment, sensor models, the wheel
// drive, the serial link and a virtual MCU that runs the *same* protocol and
// McuSafety code as the real firmware. The host side talks to it only through
// bytes, exactly as it would talk to /dev/ser1.
#pragma once

#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "car_model.hpp"
#include "stormguard/mcu_safety.hpp"
#include "stormguard/protocol.hpp"
#include "stormguard/types.hpp"

namespace sg::sim {

struct Truth {
  double air_temp_c = 5.0;
  double humidity_pct = 70.0;
  double pressure_hpa = 1012.0;
  double surface_c = 5.0;
  double wetness = 0.0;      ///< 0 dry .. 1 continuous film
  double wheel_rpm = 0.0;
  bool estop_pressed = false;
  /// Surface emissivity used to forward-model the IR reading (the sensor
  /// reports a blackbody-equivalent temperature; air is the background).
  double emissivity = 0.95;
  /// Film phase-change model (opt-in per scenario with `set freeze_model=1`):
  /// a wet film on a sub-zero substrate freezes over ~40 s, holding the skin
  /// near 0 C (latent heat) while its conductivity collapses.
  double freeze_model = 0.0;
  double ice_fraction = 0.0;  ///< 0 liquid .. 1 frozen
  double skin_c = 5.0;        ///< film/skin temperature seen by the sensors
  /// 1 = the roadside unit has the optional MLX90614 IR sensor. The car as
  /// built (revision 4) has none: vehicle scenarios `set ir_present=0`, and
  /// `sg-sim --no-ir` forces it off for any scenario.
  double ir_present = 1.0;
};

enum class FaultKind { None, Stale, Invalid, Spike, Stuck, Offset, Disconnect, Duplicate, Delay };
FaultKind fault_kind_from(const std::string& s);
const char* fault_kind_name(FaultKind k);

struct SensorFault {
  FaultKind kind = FaultKind::None;
  Micros until = 0;      ///< 0 = until cleared
  double offset = 0.0;
  double stuck_value = 0.0;
  bool stuck_latched = false;
};

class SimWorld {
 public:
  explicit SimWorld(std::uint64_t seed);

  // ---- environment control (scenario / operator) ----
  bool set(const std::string& key, double value);
  bool ramp(const std::string& key, double target, double over_s, Micros now);
  bool fault(const std::string& target, FaultKind kind, double duration_s, double param, Micros now);
  bool clear_fault(const std::string& target);
  void set_estop(bool pressed) { truth_.estop_pressed = pressed; }
  /// Link faults: drop all bytes, or corrupt bytes with probability `rate`.
  void link_drop(double duration_s, Micros now) { link_drop_until_ = now + from_seconds(duration_s); }
  void link_corrupt(double rate, double duration_s, Micros now) {
    corrupt_rate_ = rate;
    corrupt_until_ = now + from_seconds(duration_s);
  }
  /// Every frame (both directions) is sent twice, and every 4th frame is
  /// followed by a replay of the frame sent three frames earlier (stale,
  /// out of order). CRC-valid: only sequence checks can catch it.
  void link_duplicate(double duration_s, Micros now) { dup_until_ = now + from_seconds(duration_s); }
  /// Extra one-way latency in both directions (ms), order preserved.
  void link_delay(double ms, double duration_s, Micros now) {
    delay_us_ = from_ms(ms);
    delay_until_ = now + from_seconds(duration_s);
  }
  /// Host -> MCU only: the controller stops sending (crashed or hung
  /// process, as the MCU sees it). MCU -> host keeps flowing.
  void host_silent(double duration_s, Micros now) { host_silent_until_ = now + from_seconds(duration_s); }

  /// Switches the world to the car (two wheels, line sensors, ToF, Motoron)
  /// with weather sensing moved to a Roadside Weather Unit whose frames
  /// travel over a separate, lossy network path (rwu_read).
  void enable_vehicle();
  bool vehicle() const { return vehicle_; }
  const CarModel& car() const { return car_; }
  /// RWU frames that have arrived over the network by `now`.
  std::vector<proto::SensorFrame> rwu_read(Micros now);

  /// Advance physics and the virtual MCU to `now` (call at 1 kHz).
  void step(Micros now);

  // ---- host side of the serial link ----
  /// Moves bytes that have arrived by `now` into `buf`. Returns count.
  std::size_t host_read(std::uint8_t* buf, std::size_t cap, Micros now);
  void host_write(const std::uint8_t* buf, std::size_t n, Micros now);

  const Truth& truth() const { return truth_; }
  const McuSafety& mcu() const { return safety_; }
  std::string active_faults() const;

 private:
  struct Ramp { bool active = false; double from = 0, to = 0; Micros t0 = 0, t1 = 0; };
  double* field(const std::string& key);
  Ramp* ramp_for(const std::string& key);
  SensorFault* fault_for(const std::string& target);
  void apply_ramps(Micros now);
  void physics(double dt);
  void mcu_step(Micros now);
  void emit_frame(Micros now);
  double noise(double sigma) { return sigma > 0 ? std::normal_distribution<double>(0.0, sigma)(rng_) : 0.0; }
  bool sample_channel(SensorFault& f, double truth_value, double sigma, double& out, bool& valid, Micros now);
  void push_bytes(std::deque<std::pair<Micros, std::uint8_t>>& q, const std::uint8_t* b,
                  std::size_t n, Micros now, bool to_host);

  std::mt19937_64 rng_;
  Truth truth_{};
  Ramp r_air_, r_rh_, r_p_, r_surf_, r_wet_;
  double contact_c_ = 5.0;  ///< lagged probe temperature
  double motor_rpm_ = 0.0;
  double encoder_pos_ = 0.0;

  SensorFault f_bme_, f_ir_, f_contact_, f_wet_, f_enc_;

  // car
  bool vehicle_ = false;
  CarModel car_;
  double motor_r_rpm_ = 0.0;
  double encoder_r_pos_ = 0.0;
  std::int32_t last_enc_r_count_ = 0;
  McuSafety safety_r_;
  /// Drive model: bench Pololu 25D by default, DFRobot FIT0450 on the car.
  double counts_per_rev_ = 48.0 * 46.85;
  double no_load_rpm_ = 155.0;
  SensorFault f_line_, f_tof_, f_rwu_, f_enc_r_;
  double obstacle_flag_ = 0.0, obstacle_s_ = 1.2, lift_flag_ = 0.0, place_s_ = 0.3, obstacle_ahead_ = 0.0;
  std::uint16_t car_frames_ = 0;
  std::uint16_t rwu_seq_ = 0;
  std::uint16_t rwu_fresh_ = 0;  ///< fresh bits accumulated since the last RWU frame
  std::deque<std::pair<Micros, proto::SensorFrame>> rwu_q_;
  void emit_vehicle_frames(Micros now);

  // virtual MCU state
  McuSafety safety_;
  proto::StreamDecoder mcu_rx_;
  std::uint16_t frame_seq_ = 0;
  Micros next_frame_ = 0;
  Micros next_bme_ = 0, next_ir_ = 0, next_contact_ = 0, next_wet_ = 0;
  std::int32_t last_enc_count_ = 0;
  proto::SensorFrame cur_{};  ///< latest sensor values held by the MCU

  // link
  std::deque<std::pair<Micros, std::uint8_t>> to_host_, to_mcu_;
  Micros link_drop_until_ = 0;
  Micros corrupt_until_ = 0;
  double corrupt_rate_ = 0.0;
  Micros dup_until_ = 0, delay_until_ = 0, delay_us_ = 0, host_silent_until_ = 0;
  std::uint32_t dup_count_[2] = {0, 0};
  std::vector<std::uint8_t> dup_hist_[2][3];  ///< last three frames per direction
  Micros last_step_ = 0;
  Micros tx_free_host_ = 0, tx_free_mcu_ = 0;  ///< UART serialisation
};

}  // namespace sg::sim
