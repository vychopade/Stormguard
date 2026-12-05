// SPDX-License-Identifier: Apache-2.0
#include "devtext.hpp"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace sg::devtext {
namespace {

void line(std::string& out, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void line(std::string& out, const char* fmt, ...) {
  char buf[320];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n > 0) out.append(buf, static_cast<std::size_t>(n) < sizeof buf ? static_cast<std::size_t>(n) : sizeof buf - 1);
  out.push_back('\n');
}

double secs(Micros t) { return to_seconds(t); }

/// Values that may be missing print as "none", never as 0.
void num_or_none(std::string& out, const char* key, bool valid, double v, int prec) {
  if (valid && std::isfinite(v)) line(out, "%s=%.*f", key, prec, v);
  else line(out, "%s=none", key);
}

}  // namespace

std::string state(const Snapshot& s) {
  const Assessment& a = s.assessment;
  std::string o;
  o.reserve(640);
  line(o, "source=%s", data_source_name(s.source));
  line(o, "cycle=%llu", static_cast<unsigned long long>(s.cycle));
  line(o, "mode=%s", mode_name(s.mode));
  line(o, "reason=%s", mode_reason_name(s.reason));
  line(o, "mode_for_s=%.1f", secs(s.t - s.mode_since));
  line(o, "hazard=%s", hazard_name(a.hazard));
  line(o, "risk=%.0f", static_cast<double>(a.risk));
  line(o, "confidence=%.2f", static_cast<double>(a.confidence));
  line(o, "icing_predicted=%d", a.icing_predicted ? 1 : 0);
  num_or_none(o, "surface_c", a.surface_valid, static_cast<double>(a.surface_c), 2);
  num_or_none(o, "time_to_freeze_s", a.time_to_freeze_s >= 0.0f, static_cast<double>(a.time_to_freeze_s), 0);
  line(o, "speed_cap_rpm=%.1f", static_cast<double>(s.envelope.cap_rpm));
  line(o, "mu_assumed=%.2f", static_cast<double>(s.envelope.mu_assumed));
  line(o, "estop=%d", s.estop ? 1 : 0);
  line(o, "mcu_failsafe=%d", s.mcu_failsafe ? 1 : 0);
  line(o, "link=%s", s.link.alive ? "alive" : "lost");
  if (s.car.enabled) {
    line(o, "rwu=%s", s.car.rwu.alive ? "alive" : "lost");
    line(o, "speed_mps=%.3f", static_cast<double>(s.car.speed_mps));
    line(o, "limiter=%s", static_cast<const char*>(s.car.guidance.limiter));
    const DriveState& d = s.drive;
    line(o, "drive_mode=%s", drive_mode_name(d.op.mode));
    line(o, "armed=%d", d.op.armed ? 1 : 0);
    line(o, "latch=%s", latch_cause_name(d.op.latch));
    line(o, "requested_pct=%.0f", static_cast<double>(d.requested_pct));
    line(o, "permitted_pct=%.0f", static_cast<double>(d.permitted_pct));
    line(o, "binding=%s", static_cast<const char*>(d.binding));
    if (d.restriction[0]) line(o, "restriction=%s", d.restriction);
  }
  line(o, "explanation=%s", a.explanation);
  return o;
}

std::string envelope(const Snapshot& s) {
  const Envelope& e = s.envelope;
  std::string o;
  line(o, "enabled=%d", s.envelope_enabled ? 1 : 0);
  line(o, "policy=%s", envelope_policy_name(e.policy));
  line(o, "mu_assumed=%.2f", static_cast<double>(e.mu_assumed));
  line(o, "mu_now=%.2f", static_cast<double>(e.mu_now));
  line(o, "speed_scale=%.3f", static_cast<double>(e.speed_scale));
  line(o, "accel_scale=%.3f", static_cast<double>(e.accel_scale));
  line(o, "cap_rpm=%.1f", static_cast<double>(e.cap_rpm));
  line(o, "accel_rpm_s=%.1f", static_cast<double>(e.accel_rpm_s));
  line(o, "lookahead_penalty=%.2f", static_cast<double>(e.lookahead_penalty));
  line(o, "uncertainty_penalty=%.2f", static_cast<double>(e.uncertainty_penalty));
  line(o, "driver=%s", static_cast<const char*>(e.driver));
  return o;
}

std::string channels(const Snapshot& s) {
  std::string o;
  for (std::size_t i = 0; i < kChannelCount; ++i) {
    const ChannelState& c = s.channels[i];
    const auto ch = static_cast<Channel>(i);
    char key[48];
    std::snprintf(key, sizeof key, "%s", channel_name(ch));
    if (c.has_value()) {
      line(o, "%s=%.3f %s health=%s age_s=%.2f", key, static_cast<double>(c.value), channel_unit(ch),
           health_name(c.health), secs(s.t - c.updated));
    } else {
      line(o, "%s=none health=%s", key, health_name(c.health));
    }
  }
  return o;
}

std::string timing(const Snapshot& s) {
  const TimingSummary& t = s.timing;
  std::string o;
  line(o, "measured=%d", t.measured ? 1 : 0);
  line(o, "cycles=%llu", static_cast<unsigned long long>(t.cycles));
  line(o, "deadline_misses=%llu", static_cast<unsigned long long>(t.deadline_misses));
  line(o, "skipped_slots=%llu", static_cast<unsigned long long>(t.skipped_slots));
  line(o, "timer_rephases=%llu", static_cast<unsigned long long>(t.timer_rephases));
  line(o, "deadline_us=%lld", static_cast<long long>(t.deadline));
  num_or_none(o, "process_cpu_pct", t.process_cpu_pct >= 0.0f, static_cast<double>(t.process_cpu_pct), 1);
  const auto row = [&](const char* name, const LatencyStats::Summary& x) {
    if (x.n == 0) {
      line(o, "%s_us=none", name);
      return;
    }
    line(o, "%s_us=p50:%lld p99:%lld max:%lld n:%llu", name, static_cast<long long>(x.p50),
         static_cast<long long>(x.p99), static_cast<long long>(x.max), static_cast<unsigned long long>(x.n));
  };
  row("wake_latency", t.wake_latency);
  row("period_error", t.period_error);
  row("exec", t.exec);
  row("sensor_to_decision", t.sensor_to_decision);
  row("decision_to_tx", t.decision_to_tx);
  row("cpu", t.cpu);
  return o;
}

std::string event_line(const Event& e, std::uint64_t seq) {
  std::string o;
  line(o, "%llu %.3f %s %s %s", static_cast<unsigned long long>(seq), secs(e.t), event_severity_name(e.severity),
       e.code, e.text);
  return o;
}

WriteResult parse_demand(const char* data, std::size_t n, float max_rpm) {
  WriteResult r;
  std::string v(data, n);
  while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ' || v.back() == '\t')) v.pop_back();
  std::size_t i = 0;
  while (i < v.size() && (v[i] == ' ' || v[i] == '\t')) ++i;
  v.erase(0, i);
  if (v.empty() || v.size() > 16) {
    r.error = "expected a number of rpm";
    return r;
  }
  char* end = nullptr;
  const double rpm = std::strtod(v.c_str(), &end);
  if (end == v.c_str() || *end != '\0' || !std::isfinite(rpm)) {
    r.error = "expected a number of rpm";
    return r;
  }
  if (rpm < 0.0 || rpm > static_cast<double>(max_rpm)) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "out of range 0..%.0f rpm", static_cast<double>(max_rpm));
    r.error = buf;
    return r;
  }
  char buf[96];
  std::snprintf(buf, sizeof buf, "{\"cmd\":\"set_demand\",\"rpm\":%.1f}", rpm);
  r.ok = true;
  r.command = buf;
  return r;
}

WriteResult parse_reset_timing() {
  WriteResult r;
  r.ok = true;
  r.command = "{\"cmd\":\"reset_timing\"}";
  return r;
}

}  // namespace sg::devtext
