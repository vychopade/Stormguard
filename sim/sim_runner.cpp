// SPDX-License-Identifier: Apache-2.0
#include "sim_runner.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace sg::sim {
namespace {

double num(const std::map<std::string, std::string>& a, const std::string& k, double fb) {
  const auto it = a.find(k);
  if (it == a.end()) return fb;
  char* end = nullptr;
  const double v = std::strtod(it->second.c_str(), &end);
  return (end && *end == '\0') ? v : fb;
}

int mode_rank(const std::string& name) {
  for (int i = 0; i < static_cast<int>(Mode::Count); ++i)
    if (name == mode_name(static_cast<Mode>(i))) return i;
  return -1;
}
int hazard_rank(const std::string& name) {
  for (int i = 0; i < static_cast<int>(Hazard::Count); ++i)
    if (name == hazard_name(static_cast<Hazard>(i))) return i;
  return -1;
}

}  // namespace

SimRunner::SimRunner(const Scenario& sc, const CoreConfig& cfg)
    : sc_(sc), cfg_(cfg), world_(sc.seed),
      core_(std::make_unique<ControlCore>(cfg, DataSource::Simulation)) {
  core_->set_timing_measured(false);
  if (sc.profile == "vehicle") world_.enable_vehicle();
}

bool SimRunner::all_passed() const {
  for (const auto& r : results_)
    if (!r.pass) return false;
  return true;
}

void SimRunner::record_demand(double rpm) {
  // Operator inputs reach the controller outside the link, so they are logged
  // as command lines; a replay needs them to reproduce the run.
  if (!on_command_line) return;
  char buf[96];
  std::snprintf(buf, sizeof buf, "{\"cmd\":\"set_demand\",\"rpm\":%.3f}", rpm);
  on_command_line(now_, buf);
}

void SimRunner::op_command(const FlatJson& j) {
  if (on_command_line) {
    std::string line = "{";
    bool first = true;
    for (const auto& [k, v] : j) {
      line += (first ? "\"" : ",\"") + k + "\":\"" + v + "\"";
      first = false;
    }
    on_command_line(now_, line + "}");
  }
  apply_operator_command(*core_, j, now_, last_op_error_);
}

void SimRunner::apply_step(const ScenarioStep& st) {
  if (st.action == "set") {
    for (const auto& [k, v] : st.args) {
      if (k == "demand") {
        const double rpm = std::strtod(v.c_str(), nullptr);
        core_->set_demand_rpm(static_cast<float>(rpm));
        record_demand(rpm);
      } else {
        world_.set(k, std::strtod(v.c_str(), nullptr));
      }
    }
  } else if (st.action == "demand") {
    core_->set_demand_rpm(static_cast<float>(num(st.args, "rpm", 0)));
    record_demand(num(st.args, "rpm", 0));
  } else if (st.action == "ramp") {
    const double over = num(st.args, "over", 1.0);
    for (const auto& [k, v] : st.args) {
      if (k == "over") continue;
      world_.ramp(k, std::strtod(v.c_str(), nullptr), over, now_);
    }
  } else if (st.action == "forecast") {
    FlatJson j(st.args.begin(), st.args.end());
    core_->on_forecast(forecast_from_json(j, now_));
    if (on_command_line) {
      std::string line = "{\"cmd\":\"forecast\"";
      for (const auto& [k, v] : st.args) line += ",\"" + k + "\":\"" + v + "\"";
      on_command_line(now_, line + "}");
    }
    core_->events().push(now_, EventSeverity::Info, "forecast",
                         "Forecast update: precip %.0f%% in 1 h%s",
                         num(st.args, "precip_prob_1h", 0) * (num(st.args, "precip_prob_1h", 0) > 1 ? 1 : 100),
                         j.count("freezing_precip") && j["freezing_precip"] == "true" ? ", freezing" : "");
  } else if (st.action == "fault") {
    const auto kind = fault_kind_from(st.args.count("kind") ? st.args.at("kind") : "");
    world_.fault(st.positional, kind, num(st.args, "duration", 0), num(st.args, "value", 0), now_);
    core_->events().push(now_, EventSeverity::Warning, "fault_injected", "Injected %s fault on %s",
                         fault_kind_name(kind), st.positional.c_str());
  } else if (st.action == "clear") {
    world_.clear_fault(st.positional);
    core_->events().push(now_, EventSeverity::Info, "fault_cleared", "Cleared faults on %s",
                         st.positional.c_str());
  } else if (st.action == "estop") {
    world_.set_estop(st.positional == "on");
  } else if (st.action == "arm" || st.action == "disarm") {
    op_command(FlatJson{{"cmd", st.action}});
  } else if (st.action == "drive") {
    if (st.positional != "manual") manual_until_ = -1;
    op_command(FlatJson{{"cmd", "drive_mode"}, {"mode", st.positional}});
  } else if (st.action == "manual") {
    // Models the console: while in MANUAL it streams commands at 20 Hz. With
    // for=S the key is held for S seconds, then released (the stream goes on
    // with zero throttle and turn). `manual disconnect` stops the stream
    // (browser closed, network down).
    if (st.positional == "disconnect") {
      manual_until_ = -1;
      return;
    }
    manual_cmd_ = FlatJson{{"cmd", "manual"}};
    for (const char* k : {"throttle", "turn", "speed"})
      if (st.args.count(k)) manual_cmd_[k] = st.args.at(k);
    op_command(manual_cmd_);
    manual_hold_until_ = now_ + from_seconds(num(st.args, "for", 0));
    manual_until_ = now_;  // streaming
    manual_next_ = now_ + from_ms(50);
  } else if (st.action == "note") {
    core_->events().push(now_, EventSeverity::Info, "note", "%s", st.positional.c_str());
  } else if (st.action == "expect") {
    evaluate(st);
  }
}

void SimRunner::evaluate(const ScenarioStep& st) {
  const auto& a = core_->assessment();
  Snapshot snap;
  core_->fill_snapshot(snap);
  for (const auto& [key, want] : st.args) {
    ExpectResult r;
    r.t = st.t;
    r.line = st.line;
    std::string k = key;
    std::string op = "=";
    if (k.size() > 2 && (k.substr(k.size() - 2) == ">=" || k.substr(k.size() - 2) == "<=")) {
      op = k.substr(k.size() - 2);
      k = k.substr(0, k.size() - 2);
    }
    r.condition = k + op + want;
    const auto cmp = [&](double actual, double target) {
      if (op == ">=") return actual >= target;
      if (op == "<=") return actual <= target;
      return actual == target;
    };
    if (k == "mode") {
      r.actual = mode_name(core_->mode());
      r.pass = mode_rank(want) >= 0 && cmp(static_cast<int>(core_->mode()), mode_rank(want));
    } else if (k == "hazard") {
      r.actual = hazard_name(a.hazard);
      r.pass = hazard_rank(want) >= 0 && cmp(static_cast<int>(a.hazard), hazard_rank(want));
    } else if (k == "predicted") {
      r.actual = a.icing_predicted ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "link") {
      r.actual = snap.link.alive ? "alive" : "lost";
      r.pass = r.actual == want;
    } else if (k == "risk") {
      r.actual = std::to_string(a.risk);
      r.pass = cmp(a.risk, std::strtod(want.c_str(), nullptr));
    } else if (k == "wheel_rpm") {
      r.actual = std::to_string(world_.truth().wheel_rpm);
      r.pass = cmp(world_.truth().wheel_rpm, std::strtod(want.c_str(), nullptr));
    } else if (k == "mcu_failsafe") {
      r.actual = world_.mcu().failsafe() ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "freeze") {
      r.actual = a.freeze_observed ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "degraded") {
      r.actual = a.awareness_degraded ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "reason") {
      r.actual = mode_reason_name(snap.reason);
      r.pass = r.actual == want;
    } else if (k == "laps") {
      r.actual = std::to_string(world_.car().laps());
      r.pass = cmp(world_.car().laps(), std::strtod(want.c_str(), nullptr));
    } else if (k == "collision") {
      r.actual = car_metrics_.collided ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "min_gap") {
      r.actual = std::to_string(car_metrics_.min_gap_m);
      r.pass = cmp(car_metrics_.min_gap_m, std::strtod(want.c_str(), nullptr));
    } else if (k == "lateral") {
      r.actual = std::to_string(car_metrics_.max_lateral_m);
      r.pass = cmp(car_metrics_.max_lateral_m, std::strtod(want.c_str(), nullptr));
    } else if (k == "speed_mps") {
      r.actual = std::to_string(world_.car().speed_mps());
      r.pass = cmp(world_.car().speed_mps(), std::strtod(want.c_str(), nullptr));
    } else if (k == "gap") {
      r.actual = std::to_string(world_.car().gap());
      r.pass = cmp(world_.car().gap(), std::strtod(want.c_str(), nullptr));
    } else if (k == "obstacle_hold") {
      r.actual = snap.car.guidance.obstacle_hold ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "line_lost") {
      r.actual = snap.car.guidance.line_lost ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "range_fallback") {
      r.actual = snap.car.guidance.range_fallback ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "drive") {
      r.actual = drive_mode_name(snap.drive.op.mode);
      r.pass = r.actual == want;
    } else if (k == "armed") {
      r.actual = snap.drive.op.armed ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "latch") {
      r.actual = latch_cause_name(snap.drive.op.latch);
      r.pass = r.actual == want;
    } else if (k == "op") {
      r.actual = last_op_error_.empty() ? "ok" : "refused";
      r.pass = r.actual == want;
    } else if (k == "binding") {
      r.actual = static_cast<const char*>(snap.drive.binding);
      r.pass = r.actual == want;
    } else if (k == "permitted_pct") {
      r.actual = std::to_string(snap.drive.permitted_pct);
      r.pass = cmp(snap.drive.permitted_pct, std::strtod(want.c_str(), nullptr));
    } else if (k == "lat_accel") {
      r.actual = std::to_string(snap.car.guidance.lat_accel_mps2);
      r.pass = cmp(snap.car.guidance.lat_accel_mps2, std::strtod(want.c_str(), nullptr));
    } else if (k == "crc_errors") {
      r.actual = std::to_string(snap.link.crc_errors + snap.link.framing_errors);
      r.pass = cmp(snap.link.crc_errors + snap.link.framing_errors, std::strtod(want.c_str(), nullptr));
    } else if (k == "mcu_rejected") {
      r.actual = std::to_string(world_.mcu().rejected());
      r.pass = cmp(world_.mcu().rejected(), std::strtod(want.c_str(), nullptr));
    } else if (k == "line_search") {
      r.actual = snap.car.guidance.line_search ? "true" : "false";
      r.pass = r.actual == want;
    } else if (k == "rwu") {
      r.actual = snap.car.rwu.alive ? "alive" : "lost";
      r.pass = r.actual == want;
    } else if (k == "mu") {
      r.actual = std::to_string(core_->envelope().mu_assumed);
      r.pass = cmp(core_->envelope().mu_assumed, std::strtod(want.c_str(), nullptr));
    } else {
      r.actual = "unknown key";
      r.pass = false;
    }
    results_.push_back(r);
  }
}

void SimRunner::drain_events() {
  const EventLog& log = core_->events();
  while (event_seq_ < log.next_seq()) {
    if (const Event* e = log.get(event_seq_); e && on_event) on_event(*e, event_seq_);
    ++event_seq_;
  }
}

bool SimRunner::step() {
  if (to_seconds(now_) > sc_.duration) {
    if (on_command_line && !end_marked_) on_command_line(now_, "{\"cmd\":\"end\"}");
    end_marked_ = true;
    return false;
  }
  if (now_ == 0 && on_command_line) on_command_line(now_, "{\"cmd\":\"start\"}");
  while (next_step_ < sc_.steps.size() && sc_.steps[next_step_].t <= to_seconds(now_) + 1e-9) {
    apply_step(sc_.steps[next_step_++]);
  }
  if (manual_until_ >= 0 && now_ >= manual_next_) {
    if (core_->op().mode() != DriveMode::Manual) {
      manual_until_ = -1;  // the console streams only in MANUAL
    } else {
      if (now_ >= manual_hold_until_) {
        manual_cmd_["throttle"] = "0";  // key released
        manual_cmd_["turn"] = "0";
      }
      op_command(manual_cmd_);
      manual_next_ += from_ms(50);
    }
  }
  world_.step(now_);
  metrics_.update(world_.truth(), world_.truth().wheel_rpm, 0.001, cfg_);

  std::uint8_t buf[256];
  std::size_t n;
  while ((n = world_.host_read(buf, sizeof buf, now_)) > 0) {
    if (on_host_rx) on_host_rx(now_, buf, n);
    for (std::size_t i = 0; i < n; ++i) {
      proto::Decoded d;
      if (dec_.push(buf[i], d) && d.type == proto::MsgType::Sensor) core_->on_sensor_frame(d.sensor, now_);
    }
    core_->on_decode_stats(dec_.stats());
  }
  if (world_.vehicle()) {
    // Roadside Weather Unit frames arrive over the network, not the UART.
    // They are recorded as command lines so that replays reproduce them.
    for (const auto& f : world_.rwu_read(now_)) {
      if (on_command_line) {
        std::uint8_t b[proto::kMaxEncoded + 1];
        const std::size_t len = proto::encode_sensor(f, b, sizeof b);
        static const char* hex = "0123456789abcdef";
        std::string line = "{\"cmd\":\"rwu\",\"hex\":\"";
        for (std::size_t i = 0; i + 1 < len; ++i) {  // without the 0x00 delimiter
          line += hex[b[i] >> 4];
          line += hex[b[i] & 15];
        }
        on_command_line(now_, line + "\"}");
      }
      core_->on_rwu_frame(f, now_);
    }
    const auto& car = world_.car();
    car_metrics_.min_gap_m = std::min(car_metrics_.min_gap_m, car.gap());
    car_metrics_.max_lateral_m = std::max(car_metrics_.max_lateral_m, std::fabs(car.lateral_error()));
    car_metrics_.collided = car_metrics_.collided || car.collided();
  }

  if (now_ >= next_control_) {
    const Micros release = next_control_;
    next_control_ += cfg_.control_period;
    const proto::CommandFrame cmd = core_->tick(now_);
    std::uint8_t out[proto::kMaxEncoded + 1];
    const std::size_t len = proto::encode_command(cmd, out, sizeof out);
    world_.host_write(out, len, now_);
    core_->note_sent(cmd.seq, now_);
    // Simulated time: these are model values, flagged as not measured.
    core_->record_timing(CycleTiming{release, now_, now_, now_});
  }

  drain_events();
  if (now_ >= next_telemetry_) {
    next_telemetry_ += from_ms(100);
    if (on_telemetry) {
      Snapshot s;
      core_->fill_snapshot(s);
      on_telemetry(s);
    }
  }
  now_ += kMicrosPerMs;
  return true;
}

void SimRunner::run_to_end() {
  while (step()) {
  }
}

std::string SimRunner::handle_command(const FlatJson& cmd) {
  const std::string c = json_string(cmd, "cmd");
  if (on_command_line) {
    std::ostringstream o;
    o << '{';
    bool first = true;
    for (const auto& [k, v] : cmd) {
      o << (first ? "" : ",") << '"' << k << "\":\"" << v << '"';
      first = false;
    }
    o << '}';
    on_command_line(now_, o.str());
  }
  if (std::string err; apply_operator_command(*core_, cmd, now_, err)) return err;
  if (c == "set_demand") {
    core_->set_demand_rpm(static_cast<float>(json_number(cmd, "rpm", 0)));
    return "";
  }
  if (c == "forecast") {
    core_->on_forecast(forecast_from_json(cmd, now_));
    return "";
  }
  if (c == "sim_set") {
    const std::string key = json_string(cmd, "key");
    const double v = json_number(cmd, "value", 0);
    const double over = json_number(cmd, "ramp_s", 0);
    const bool ok = over > 0 ? world_.ramp(key, v, over, now_) : world_.set(key, v);
    return ok ? "" : "unknown key " + key;
  }
  if (c == "fault") {
    const std::string target = json_string(cmd, "target");
    const auto kind = fault_kind_from(json_string(cmd, "kind"));
    if (!world_.fault(target, kind, json_number(cmd, "duration_s", 0), json_number(cmd, "value", 0), now_))
      return "invalid fault";
    core_->events().push(now_, EventSeverity::Warning, "fault_injected", "Injected %s fault on %s",
                         fault_kind_name(kind), target.c_str());
    return "";
  }
  if (c == "clear_fault") {
    world_.clear_fault(json_string(cmd, "target", "all"));
    core_->events().push(now_, EventSeverity::Info, "fault_cleared", "Cleared faults on %s",
                         json_string(cmd, "target", "all").c_str());
    return "";
  }
  if (c == "estop") {
    world_.set_estop(json_bool(cmd, "on", false));
    return "";
  }
  if (c == "reset_timing") {
    core_->reset_timing();
    return "";
  }
  return "unknown command '" + c + "'";
}

}  // namespace sg::sim
