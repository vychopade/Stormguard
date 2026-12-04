// SPDX-License-Identifier: Apache-2.0
// Deterministic closed-loop simulation: SimWorld <-> bytes <-> ControlCore,
// driven by a Scenario on a 1 kHz simulated clock.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "scenario.hpp"
#include "safety_metrics.hpp"
#include "sim_world.hpp"
#include "stormguard/config.hpp"
#include "stormguard/control_core.hpp"
#include "stormguard/telemetry.hpp"

namespace sg::sim {

struct ExpectResult {
  double t = 0;
  int line = 0;
  std::string condition;
  std::string actual;
  bool pass = false;
};

class SimRunner {
 public:
  SimRunner(const Scenario& sc, const CoreConfig& cfg);

  /// Advance one millisecond. Returns false once the scenario duration is reached.
  bool step();
  /// Run to completion as fast as possible.
  void run_to_end();

  /// Operator / UI commands (JSON objects), e.g. set_demand, sim_set, fault.
  /// Returns an error string, empty on success.
  std::string handle_command(const FlatJson& cmd);

  Micros now() const { return now_; }
  double now_s() const { return to_seconds(now_); }
  const Scenario& scenario() const { return sc_; }
  ControlCore& core() { return *core_; }
  SimWorld& world() { return world_; }
  const std::vector<ExpectResult>& results() const { return results_; }
  bool all_passed() const;
  const SafetyMetrics& metrics() const { return metrics_; }
  struct CarMetrics {
    double min_gap_m = 1e9;      ///< closest bumper-to-obstacle distance (truth)
    double max_lateral_m = 0.0;  ///< largest |offset| of the car centre from the tape
    bool collided = false;
  };
  const CarMetrics& car_metrics() const { return car_metrics_; }

  /// Called every 100 ms of simulated time with a fresh snapshot.
  std::function<void(const Snapshot&)> on_telemetry;
  /// Called for every new event.
  std::function<void(const Event&, std::uint64_t seq)> on_event;
  /// Called with every byte block the host receives (for recording/replay).
  std::function<void(Micros, const std::uint8_t*, std::size_t)> on_host_rx;
  /// Called with every operator command (for recording/replay).
  std::function<void(Micros, const std::string&)> on_command_line;

 private:
  void record_demand(double rpm);
  /// Applies and records an operator command (arm, drive_mode, manual, ...).
  void op_command(const FlatJson& j);
  void apply_step(const ScenarioStep& st);
  void evaluate(const ScenarioStep& st);
  void drain_events();

  Scenario sc_;
  const CoreConfig& cfg_;
  SimWorld world_;
  SafetyMetrics metrics_;
  CarMetrics car_metrics_;
  std::unique_ptr<ControlCore> core_;  // large (histograms): keep off the stack
  proto::StreamDecoder dec_;
  Micros now_ = 0;
  Micros next_control_ = from_ms(7);  // control grid phase-shifted from MCU frames
  Micros next_telemetry_ = 0;
  bool end_marked_ = false;
  std::size_t next_step_ = 0;
  std::uint64_t event_seq_ = 0;
  std::vector<ExpectResult> results_;
  // Scenario `manual ... for=S`: the console's 20 Hz command stream.
  FlatJson manual_cmd_;
  Micros manual_until_ = -1;     ///< >= 0 while the console streams
  Micros manual_hold_until_ = 0; ///< key held until then
  Micros manual_next_ = 0;
  std::string last_op_error_;
};

}  // namespace sg::sim
