// SPDX-License-Identifier: Apache-2.0
// Text of the /dev/stormguard files (sg-devd) and parsing of writes to them.
#include <string>

#include "devtext.hpp"
#include "stormguard/telemetry.hpp"
#include "test.hpp"

using namespace sg;

namespace {
bool has_line(const std::string& text, const std::string& l) {
  return text.find(l + "\n") != std::string::npos;
}
}  // namespace

TEST("devtext: state is key=value lines; missing values are none, not 0") {
  static CoreConfig cfg;
  static ControlCore core(cfg, DataSource::Hardware);
  core.tick(from_ms(20));
  static Snapshot s;
  core.fill_snapshot(s);
  const std::string t = devtext::state(s);
  CHECK(has_line(t, "source=hardware"));
  CHECK(t.find("mode=") != std::string::npos);
  CHECK(has_line(t, "surface_c=none"));
  CHECK(has_line(t, "time_to_freeze_s=none"));
  CHECK(t.back() == '\n');
  for (std::size_t i = 0, start = 0; i < t.size(); ++i) {  // every line is key=value
    if (t[i] != '\n') continue;
    const std::string l = t.substr(start, i - start);
    CHECK(l.find('=') != std::string::npos && l.find('=') > 0);
    start = i + 1;
  }
}

TEST("devtext: envelope, channels and timing render") {
  static CoreConfig cfg;
  static ControlCore core(cfg, DataSource::Hardware);
  core.tick(from_ms(20));
  static Snapshot s;
  core.fill_snapshot(s);
  CHECK(devtext::envelope(s).find("driver=") != std::string::npos);
  CHECK(devtext::channels(s).find("surface_contact=none") != std::string::npos);
  const std::string tm = devtext::timing(s);
  CHECK(has_line(tm, "measured=0"));
  CHECK(has_line(tm, "wake_latency_us=none"));
}

TEST("devtext: event line carries seq, time, severity, code and text") {
  Event e;
  e.t = from_seconds(12.5);
  e.severity = EventSeverity::Warning;
  std::snprintf(e.code, sizeof e.code, "rwu_lost");
  std::snprintf(e.text, sizeof e.text, "Roadside unit silent for 2 s");
  CHECK(devtext::event_line(e, 7) == "7 12.500 warning rwu_lost Roadside unit silent for 2 s\n");
}

TEST("devtext: demand writes accept echo output and reject anything else") {
  auto ok = devtext::parse_demand("60\n", 3, 110.0f);
  CHECK(ok.ok);
  CHECK(ok.command == "{\"cmd\":\"set_demand\",\"rpm\":60.0}");
  CHECK(devtext::parse_demand("  42.5 ", 7, 110.0f).ok);
  CHECK(devtext::parse_demand("0", 1, 110.0f).ok);
  CHECK(!devtext::parse_demand("", 0, 110.0f).ok);
  CHECK(!devtext::parse_demand("fast\n", 5, 110.0f).ok);
  CHECK(!devtext::parse_demand("60rpm", 5, 110.0f).ok);
  CHECK(!devtext::parse_demand("-1", 2, 110.0f).ok);
  CHECK(!devtext::parse_demand("111", 3, 110.0f).ok);
  CHECK(!devtext::parse_demand("nan", 3, 110.0f).ok);
  CHECK(!devtext::parse_demand("1e3", 3, 110.0f).ok);
  const auto r = devtext::parse_demand("{\"cmd\":\"x\"}", 11, 110.0f);  // no JSON injection
  CHECK(!r.ok && r.command.empty());
  CHECK(devtext::parse_reset_timing().command == "{\"cmd\":\"reset_timing\"}");
}

TEST("devtext: car state shows drive mode, ARM and latch; timing shows CPU and skipped slots") {
  static CoreConfig cfg;
  apply_vehicle_profile(cfg);
  static ControlCore core(cfg, DataSource::Hardware);
  core.tick(from_ms(20));
  static Snapshot s;
  core.fill_snapshot(s);
  const std::string t = devtext::state(s);
  CHECK(has_line(t, "drive_mode=stopped"));
  CHECK(has_line(t, "armed=0"));
  CHECK(has_line(t, "latch=startup"));
  CHECK(t.find("permitted_pct=") != std::string::npos);
  CHECK(t.find("binding=") != std::string::npos);
  const std::string tm = devtext::timing(s);
  CHECK(has_line(tm, "skipped_slots=0"));
  CHECK(has_line(tm, "timer_rephases=0"));
  CHECK(has_line(tm, "process_cpu_pct=none"));  // not measured: none, never 0
  CHECK(has_line(tm, "cpu_us=none"));
  core.set_process_cpu(2.5f);
  core.fill_snapshot(s);
  CHECK(has_line(devtext::timing(s), "process_cpu_pct=2.5"));
}

TEST("devtext: the QNX runtime against sg-simlink reports source=simcar, never hardware") {
  static CoreConfig cfg;
  static ControlCore core(cfg, DataSource::SimulatedCar);
  core.tick(from_ms(20));
  static Snapshot s;
  core.fill_snapshot(s);
  const std::string t = devtext::state(s);
  CHECK(has_line(t, "source=simcar"));
  CHECK(snapshot_json(s, RuntimeInfo{}).find("\"source\":\"simcar\"") != std::string::npos);
}
