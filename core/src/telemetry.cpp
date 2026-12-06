// SPDX-License-Identifier: Apache-2.0
#include "stormguard/telemetry.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sg {
namespace {

// Age of the last frame at snapshot time, in ms. A frame received after the
// snapshot's cycle started is newer than s.t; report 0, not a negative age.
long long frame_age_ms(Micros now, Micros last_frame) {
  return now > last_frame ? static_cast<long long>((now - last_frame) / kMicrosPerMs) : 0;
}

class Json {
 public:
  Json& raw(const char* s) { out_ += s; return *this; }
  Json& key(const char* k) {
    sep();
    str(k);
    out_ += ':';
    need_sep_ = false;
    return *this;
  }
  Json& begin_obj() { sep(); out_ += '{'; need_sep_ = false; return *this; }
  Json& end_obj() { out_ += '}'; need_sep_ = true; return *this; }
  Json& begin_arr() { sep(); out_ += '['; need_sep_ = false; return *this; }
  Json& end_arr() { out_ += ']'; need_sep_ = true; return *this; }
  Json& str(const char* s) {
    sep();
    out_ += '"';
    for (const char* p = s; *p; ++p) {
      const char c = *p;
      if (c == '"' || c == '\\') { out_ += '\\'; out_ += c; }
      else if (static_cast<unsigned char>(c) < 0x20) {
        char b[8];
        std::snprintf(b, sizeof b, "\\u%04x", c);
        out_ += b;
      } else out_ += c;
    }
    out_ += '"';
    need_sep_ = true;
    return *this;
  }
  Json& num(double v, int prec = 3) {
    sep();
    if (!std::isfinite(v)) { out_ += "null"; }
    else {
      char b[48];
      std::snprintf(b, sizeof b, "%.*f", prec, v);
      out_ += b;
    }
    need_sep_ = true;
    return *this;
  }
  Json& integer(long long v) {
    sep();
    out_ += std::to_string(v);
    need_sep_ = true;
    return *this;
  }
  Json& boolean(bool b) { sep(); out_ += b ? "true" : "false"; need_sep_ = true; return *this; }
  Json& null() { sep(); out_ += "null"; need_sep_ = true; return *this; }

  template <typename F> Json& field(const char* k, F&& f) { key(k); f(*this); return *this; }
  Json& kv(const char* k, const char* v) { key(k); return str(v); }
  Json& kv(const char* k, const std::string& v) { key(k); return str(v.c_str()); }
  Json& kv(const char* k, double v, int prec = 3) { key(k); return num(v, prec); }
  Json& kvi(const char* k, long long v) { key(k); return integer(v); }
  Json& kvb(const char* k, bool v) { key(k); return boolean(v); }

  std::string take() { return std::move(out_); }

 private:
  void sep() {
    if (need_sep_) out_ += ',';
    need_sep_ = false;
  }
  std::string out_;
  bool need_sep_ = false;
};

void summary(Json& j, const char* k, const LatencyStats::Summary& s) {
  j.key(k).begin_obj();
  j.kvi("n", static_cast<long long>(s.n));
  j.kvi("min", s.min).kvi("p50", s.p50).kvi("p95", s.p95).kvi("p99", s.p99).kvi("max", s.max);
  j.kv("mean", s.mean, 1);
  j.end_obj();
}

}  // namespace

std::string snapshot_json(const Snapshot& s, const RuntimeInfo& info) {
  Json j;
  j.begin_obj();
  j.kv("type", "telemetry");
  j.kv("t", to_seconds(s.t), 3);
  j.kvi("cycle", static_cast<long long>(s.cycle));
  j.kv("source", data_source_name(s.source));
  j.key("runtime").begin_obj();
  j.kv("platform", info.platform).kv("process", info.runtime).kv("scenario", info.scenario);
  j.kv("sched", info.sched);
  j.end_obj();

  j.key("mode").begin_obj();
  j.kv("active", mode_name(s.mode)).kv("reason", mode_reason_name(s.reason));
  j.kv("since", to_seconds(s.mode_since), 3).kv("pending", mode_name(s.pending));
  j.kv("recovery_remaining_s", to_seconds(s.recovery_remaining), 1);
  j.end_obj();

  const Assessment& a = s.assessment;
  j.key("hazard").begin_obj();
  j.kv("class", hazard_name(a.hazard));
  j.kv("risk", a.risk, 1).kv("confidence", a.confidence, 2);
  j.kv("recommended", mode_name(a.recommended));
  j.kvb("awareness_degraded", a.awareness_degraded).kvb("icing_predicted", a.icing_predicted);
  j.key("surface_c"); a.surface_valid ? j.num(a.surface_c, 2) : j.null();
  j.kvb("surface_disagree", a.surface_disagree);
  j.key("dew_point_c"); a.dew_valid ? j.num(a.dew_point_c, 2) : j.null();
  j.key("wetness"); a.wetness_valid ? j.num(a.wetness, 3) : j.null();
  j.kvb("wet", a.wet);
  j.key("trend_c_per_min"); a.trend_valid ? j.num(a.trend_c_per_min, 3) : j.null();
  j.key("time_to_freeze_s"); a.time_to_freeze_s >= 0 ? j.num(a.time_to_freeze_s, 0) : j.null();
  j.kv("moisture", a.moisture, 2).kv("cold", a.cold, 2);
  j.kv("ir_correction_c", a.ir_correction_c, 2);
  j.kv("lag_comp_c", a.lag_comp_c, 2);
  j.kvb("freeze_observed", a.freeze_observed).kvb("freeze_plateau", a.freeze_plateau);
  j.kv("conductivity_drop", a.conductivity_drop, 2);
  j.kv("explanation", a.explanation);
  j.key("factors").begin_arr();
  for (std::uint8_t i = 0; i < a.n_factors; ++i) {
    const Factor& f = a.factors[i];
    j.begin_obj();
    j.kv("code", factor_code(f.id)).kv("label", factor_label(f.id)).kv("value", f.value, 3);
    j.kv("unit", factor_unit(f.id));
    j.kv("contribution", f.contribution, 1).kv("provenance", provenance_name(f.provenance));
    j.end_obj();
  }
  j.end_arr();
  j.end_obj();

  j.key("channels").begin_arr();
  for (std::size_t i = 0; i < kChannelCount; ++i) {
    const auto& c = s.channels[i];
    const auto ch = static_cast<Channel>(i);
    j.begin_obj();
    j.kv("id", channel_name(ch)).kv("unit", channel_unit(ch));
    j.key("value"); c.has_value() ? j.num(c.value, 3) : j.null();
    j.kv("health", health_name(c.health));
    j.key("age_ms"); c.updated ? j.integer((s.t - c.updated) / kMicrosPerMs) : j.null();
    j.kvi("accepted", c.accepted).kvi("rejected_spike", c.rejected_spike);
    j.kvi("rejected_range", c.rejected_range).kvi("invalid", c.invalid_flagged);
    j.end_obj();
  }
  j.end_arr();

  j.key("vehicle").begin_obj();
  j.kv("demand_rpm", s.control.demand_rpm, 1).kv("cap_rpm", s.control.cap_rpm, 1);
  j.kv("setpoint_rpm", s.control.setpoint_rpm, 1).kv("measured_rpm", s.control.measured_rpm, 1);
  j.kv("pwm_cmd", s.control.pwm, 0).kvi("pwm_applied", s.pwm_applied);
  j.kvb("motor_enable", s.control.motor_enable).kvb("motor_power", s.motor_power);
  j.kvb("estop", s.estop).kvb("mcu_failsafe", s.mcu_failsafe).kvb("driver_fault", s.driver_fault);
  j.key("motor_current_a"); s.motor_current_a >= 0 ? j.num(s.motor_current_a, 3) : j.null();
  j.end_obj();

  j.key("envelope").begin_obj();
  j.kvb("enabled", s.envelope_enabled).kv("policy", envelope_policy_name(s.envelope.policy));
  j.kv("mu_assumed", s.envelope.mu_assumed, 3).kv("mu_now", s.envelope.mu_now, 3);
  j.kv("speed_scale", s.envelope.speed_scale, 3).kv("accel_scale", s.envelope.accel_scale, 3);
  j.kv("cap_rpm", s.envelope.cap_rpm, 1).kv("accel_rpm_s", s.envelope.accel_rpm_s, 1);
  j.kv("lookahead_penalty", s.envelope.lookahead_penalty, 3).kv("uncertainty_penalty", s.envelope.uncertainty_penalty, 3);
  j.kv("driver", s.envelope.driver);
  j.end_obj();

  if (s.car.enabled) {
    const CarState& c = s.car;
    j.key("car").begin_obj();
    j.key("line").begin_obj();
    j.kvb("valid", c.line.valid).kvb("seen", c.line.seen).kv("position", c.line.position, 3);
    j.key("darkness").begin_arr();
    for (float d : c.line.darkness) j.num(d, 3);
    j.end_arr();
    j.kvb("lost", c.guidance.line_lost).kvb("stand_test", c.stand_test);
    j.kvi("missing_ms", c.guidance.line_missing_for / kMicrosPerMs);
    j.end_obj();
    j.key("range_m"); c.range_m >= 0 ? j.num(c.range_m, 3) : j.null();
    j.kvb("obstacle_hold", c.guidance.obstacle_hold).kvb("range_fallback", c.guidance.range_fallback);
    j.key("obstacle_cap_rpm"); c.guidance.obstacle_cap_rpm >= 0 ? j.num(c.guidance.obstacle_cap_rpm, 1) : j.null();
    j.kv("stop_distance_m", c.guidance.stop_distance_m, 3);
    j.key("free_m"); c.guidance.free_m >= 0 ? j.num(c.guidance.free_m, 3) : j.null();
    j.kv("forward_demand_rpm", c.guidance.forward_demand_rpm, 1).kv("steer_rpm", c.guidance.steer_rpm, 1);
    j.kv("limiter", c.guidance.limiter);
    j.kv("left_rpm", c.left_rpm, 1).kv("right_rpm", c.right_rpm, 1);
    j.kv("pwm_left", c.wheels.left, 0).kv("pwm_right", c.wheels.right, 0);
    j.kvi("pwm_applied_left", c.pwm_applied_l).kvi("pwm_applied_right", c.pwm_applied_r);
    j.kv("speed_mps", c.speed_mps, 3).kv("odometer_m", c.odometer_m, 2);
    j.kvb("motor_no_power", c.motor_no_power).kvb("motor_timeout", c.motor_timeout);
    j.key("vbat_v"); c.vbat_v >= 0 ? j.num(c.vbat_v, 2) : j.null();
    j.key("rwu").begin_obj();
    j.kvb("alive", c.rwu.alive);
    j.key("age_ms"); c.rwu.last_frame ? j.integer(frame_age_ms(s.t, c.rwu.last_frame)) : j.null();
    j.kvi("frames", c.rwu.frames).kvi("seq_gaps", c.rwu.seq_gaps).kvi("losses", c.rwu.losses);
    j.end_obj();
    j.kv("lat_accel_mps2", c.guidance.lat_accel_mps2, 3).kv("lat_limit_mps2", c.guidance.lat_limit_mps2, 3);
    j.kvb("line_search", c.guidance.line_search);
    j.end_obj();

    const DriveState& d = s.drive;
    j.key("drive").begin_obj();
    j.kv("mode", drive_mode_name(d.op.mode)).kvb("armed", d.op.armed).kv("latch", latch_cause_name(d.op.latch));
    j.kv("throttle", d.op.throttle, 2).kv("turn", d.op.turn, 2).kv("speed", d.op.speed, 2);
    j.kvb("deadman_released", d.op.deadman_released);
    j.key("manual_age_ms"); d.op.manual_age >= 0 ? j.integer(d.op.manual_age / kMicrosPerMs) : j.null();
    j.kvi("arms", d.op.arms).kvi("latches", d.op.latches).kvi("rejected", d.op.rejected);
    j.kv("requested_rpm", d.requested_rpm, 1).kv("permitted_rpm", d.permitted_rpm, 1);
    j.kv("requested_pct", d.requested_pct, 0).kv("permitted_pct", d.permitted_pct, 0);
    j.kv("binding", d.binding).kv("restriction", d.restriction);
    j.end_obj();
  }

  j.key("forecast").begin_obj();
  j.kvb("valid", s.forecast.valid);
  if (s.forecast.valid) {
    j.kv("age_s", to_seconds(s.t - s.forecast.received), 0);
    j.kvi("issued_unix", s.forecast.issued_unix_s);
    j.kv("precip_prob_1h", s.forecast.precip_prob_1h, 2).kv("precip_mm_1h", s.forecast.precip_mm_1h, 2);
    j.kv("temp_min_3h_c", s.forecast.temp_min_3h_c, 1);
    j.kvb("freezing_precip", s.forecast.freezing_precip).kvi("alert_level", s.forecast.alert_level);
    j.kvb("from_cache", s.forecast.from_cache);
  }
  j.end_obj();

  j.key("link").begin_obj();
  j.kvb("alive", s.link.alive);
  j.key("age_ms"); s.link.last_frame ? j.integer(frame_age_ms(s.t, s.link.last_frame)) : j.null();
  j.kvi("frames_ok", s.link.frames_ok).kvi("crc_errors", s.link.crc_errors);
  j.kvi("framing_errors", s.link.framing_errors).kvi("seq_gaps", s.link.seq_gaps);
  j.kvi("losses", s.link.link_losses).kvi("last_loss_detect_ms", s.link.last_loss_detect_ms);
  j.end_obj();

  j.key("timing").begin_obj();
  j.kvb("measured", s.timing.measured);
  j.kvi("cycles", static_cast<long long>(s.timing.cycles));
  j.kvi("deadline_us", s.timing.deadline);
  j.kvi("deadline_misses", static_cast<long long>(s.timing.deadline_misses));
  summary(j, "jitter_us", s.timing.period_error);
  summary(j, "wake_latency_us", s.timing.wake_latency);
  summary(j, "exec_us", s.timing.exec);
  summary(j, "sensor_to_decision_us", s.timing.sensor_to_decision);
  summary(j, "decision_to_tx_us", s.timing.decision_to_tx);
  summary(j, "link_rtt_us", s.timing.link_rtt);
  summary(j, "cpu_us", s.timing.cpu);
  j.kvi("skipped_slots", static_cast<long long>(s.timing.skipped_slots));
  j.kvi("timer_rephases", static_cast<long long>(s.timing.timer_rephases));
  j.key("process_cpu_pct");
  s.timing.process_cpu_pct >= 0 ? j.num(s.timing.process_cpu_pct, 2) : j.null();
  j.end_obj();

  j.kvi("event_next", static_cast<long long>(s.event_next));
  j.end_obj();
  return j.take();
}

std::string event_json(const Event& e, std::uint64_t seq, DataSource src) {
  Json j;
  j.begin_obj();
  j.kv("type", "event").kvi("seq", static_cast<long long>(seq));
  j.kv("t", to_seconds(e.t), 3).kv("severity", event_severity_name(e.severity));
  j.kv("code", e.code).kv("text", e.text).kv("source", data_source_name(src));
  j.end_obj();
  return j.take();
}

std::optional<FlatJson> parse_flat_json(const std::string& in) {
  FlatJson out;
  std::size_t i = 0;
  const auto ws = [&] { while (i < in.size() && std::isspace(static_cast<unsigned char>(in[i]))) ++i; };
  const auto parse_string = [&](std::string& s) -> bool {
    if (i >= in.size() || in[i] != '"') return false;
    ++i;
    while (i < in.size() && in[i] != '"') {
      if (in[i] == '\\' && i + 1 < in.size()) {
        ++i;
        switch (in[i]) {
          case 'n': s += '\n'; break;
          case 't': s += '\t'; break;
          default: s += in[i]; break;
        }
      } else {
        s += in[i];
      }
      ++i;
    }
    if (i >= in.size()) return false;
    ++i;
    return true;
  };
  ws();
  if (i >= in.size() || in[i] != '{') return std::nullopt;
  ++i;
  ws();
  if (i < in.size() && in[i] == '}') return out;
  while (i < in.size()) {
    ws();
    std::string k, v;
    if (!parse_string(k)) return std::nullopt;
    ws();
    if (i >= in.size() || in[i] != ':') return std::nullopt;
    ++i;
    ws();
    if (i < in.size() && in[i] == '"') {
      if (!parse_string(v)) return std::nullopt;
    } else {
      const std::size_t st = i;
      while (i < in.size() && in[i] != ',' && in[i] != '}' &&
             !std::isspace(static_cast<unsigned char>(in[i])))
        ++i;
      v = in.substr(st, i - st);
      if (v.empty() || v[0] == '{' || v[0] == '[') return std::nullopt;
    }
    out[k] = v;
    ws();
    if (i < in.size() && in[i] == ',') { ++i; continue; }
    if (i < in.size() && in[i] == '}') return out;
    return std::nullopt;
  }
  return std::nullopt;
}

double json_number(const FlatJson& j, const std::string& key, double fallback) {
  const auto it = j.find(key);
  if (it == j.end()) return fallback;
  char* end = nullptr;
  const double v = std::strtod(it->second.c_str(), &end);
  return (end && *end == '\0' && std::isfinite(v)) ? v : fallback;
}

std::string json_string(const FlatJson& j, const std::string& key, const std::string& fallback) {
  const auto it = j.find(key);
  return it == j.end() ? fallback : it->second;
}

bool json_bool(const FlatJson& j, const std::string& key, bool fallback) {
  const auto it = j.find(key);
  if (it == j.end()) return fallback;
  if (it->second == "true") return true;
  if (it->second == "false") return false;
  return fallback;
}

bool apply_operator_command(ControlCore& core, const FlatJson& j, Micros now, std::string& err) {
  const std::string c = json_string(j, "cmd");
  OpResult r;
  if (c == "arm") {
    r = core.op_arm(now);
  } else if (c == "disarm" || c == "stop") {
    r = core.op_disarm(now);
  } else if (c == "drive_mode") {
    DriveMode m = DriveMode::Count;
    if (!drive_mode_from(json_string(j, "mode").c_str(), m)) {
      err = "unknown drive mode";
      return true;
    }
    r = core.op_set_mode(m, now);
  } else if (c == "manual") {
    r = core.op_manual(static_cast<float>(json_number(j, "throttle", 0)), static_cast<float>(json_number(j, "turn", 0)),
                       static_cast<float>(json_number(j, "speed", -1)), now);
  } else {
    return false;
  }
  err = r.ok ? "" : r.why;
  return true;
}

Forecast forecast_from_json(const FlatJson& j, Micros now) {
  Forecast f;
  f.valid = json_bool(j, "valid", true);
  f.received = now;
  f.issued_unix_s = static_cast<std::int64_t>(json_number(j, "issued_unix", 0));
  f.precip_prob_1h = static_cast<float>(json_number(j, "precip_prob_1h", 0) );
  if (f.precip_prob_1h > 1.0f) f.precip_prob_1h /= 100.0f;  // accept percent
  f.precip_mm_1h = static_cast<float>(json_number(j, "precip_mm_1h", 0));
  f.temp_min_3h_c = static_cast<float>(json_number(j, "temp_min_3h_c", 0));
  f.freezing_precip = json_bool(j, "freezing_precip", false);
  f.alert_level = static_cast<std::uint8_t>(json_number(j, "alert_level", 0));
  f.from_cache = json_bool(j, "from_cache", false);
  // Age at receipt: the gateway may forward a cached forecast.
  const double age = json_number(j, "age_s", 0);
  if (age > 0) f.received = now - from_seconds(age);
  return f;
}

}  // namespace sg
