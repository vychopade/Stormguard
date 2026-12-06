// SPDX-License-Identifier: Apache-2.0
// Telemetry serialisation, scenario parsing, closed-loop determinism and
// record/replay equivalence.
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "recorder.hpp"
#include "scenario.hpp"
#include "sim_runner.hpp"
#include "stormguard/telemetry.hpp"
#include "stormguard/timer_phase.hpp"
#include "test.hpp"

using namespace sg;

namespace {

bool balanced_json(const std::string& s) {
  int depth = 0;
  bool in_str = false;
  for (std::size_t i = 0; i < s.size(); ++i) {
    const char c = s[i];
    if (in_str) {
      if (c == '\\') ++i;
      else if (c == '"') in_str = false;
      continue;
    }
    if (c == '"') in_str = true;
    else if (c == '{' || c == '[') ++depth;
    else if (c == '}' || c == ']') { if (--depth < 0) return false; }
  }
  return depth == 0 && !in_str;
}

const char* kScn = R"(name: unit
seed: 5
duration: 40
0 set air_temp=1 humidity=85 pressure=1008 surface_temp=0.6 wetness=0 demand=100
10 ramp wetness=0.9 over=2
20 expect hazard=icing_possible
25 fault surface_ir kind=stale duration=3
30 expect mode>=restricted
)";

}  // namespace

TEST("telemetry: snapshot JSON is well formed and labelled") {
  static CoreConfig cfg;
  static ControlCore core(cfg, DataSource::Hardware);
  Snapshot s;
  core.tick(from_ms(20));
  core.fill_snapshot(s);
  RuntimeInfo info{"qnx \"8.0\"", "sg-controld", "", "fifo"};
  const std::string j = snapshot_json(s, info);
  CHECK(balanced_json(j));
  CHECK(j.find("\"source\":\"hardware\"") != std::string::npos);
  CHECK(j.find("\\\"8.0\\\"") != std::string::npos);  // quotes escaped
  CHECK(j.find("\"surface_c\":null") != std::string::npos);  // no data -> null, never 0
  CHECK(j.find("nan") == std::string::npos);
}

TEST("ipc: snapshot labels live inside the struct (safe to copy between processes)") {
  // sg-controld sends Snapshot to other processes as raw bytes. A label that
  // is a pointer would dangle there, so every label must be stored inline.
  static CoreConfig cfg;
  static ControlCore core(cfg, DataSource::Hardware);
  core.tick(from_ms(20));
  static Snapshot s;
  core.fill_snapshot(s);
  const char* lo = reinterpret_cast<const char*>(&s);
  const char* hi = lo + sizeof s;
  const auto inside = [&](const char* p) { return p >= lo && p < hi; };
  CHECK(inside(s.envelope.driver));
  CHECK(inside(s.car.guidance.limiter));
  static Snapshot copy;
  std::memcpy(static_cast<void*>(&copy), &s, sizeof s);
  std::memset(static_cast<void*>(&s), 0x55, sizeof s);  // the original is gone, as in another process
  CHECK(std::strlen(copy.envelope.driver) > 0);
  CHECK(std::strcmp(copy.car.guidance.limiter, "demand") == 0);
  core.fill_snapshot(s);
}

TEST("telemetry: flat JSON command parsing") {
  auto j = parse_flat_json(R"({"cmd":"set_demand","rpm":120.5,"on":true})");
  CHECK(j.has_value());
  if (j) {
    CHECK(json_string(*j, "cmd") == "set_demand");
    CHECK_NEAR(json_number(*j, "rpm", 0), 120.5, 1e-9);
    CHECK(json_bool(*j, "on", false));
    CHECK_NEAR(json_number(*j, "missing", -1), -1, 1e-9);
  }
  CHECK(!parse_flat_json("not json").has_value());
  CHECK(!parse_flat_json(R"({"a":{"nested":1}})").has_value());
  CHECK(!parse_flat_json(R"({"a":1)").has_value());
  CHECK(parse_flat_json("{}").has_value());
}

TEST("telemetry: forecast accepts percent or fraction and back-dates cached data") {
  auto j = parse_flat_json(R"({"cmd":"forecast","precip_prob_1h":80,"age_s":600,"from_cache":true})");
  CHECK(j.has_value());
  const Forecast f = forecast_from_json(*j, from_seconds(1000));
  CHECK_NEAR(f.precip_prob_1h, 0.8, 1e-6);
  CHECK_EQ(f.received, from_seconds(400));
  CHECK(f.from_cache);
}

TEST("scenario: parser accepts valid file and reports errors with line numbers") {
  sim::ParseError err;
  auto sc = sim::parse_scenario(kScn, err);
  CHECK(sc.has_value());
  if (sc) {
    CHECK(sc->name == "unit");
    CHECK_EQ(sc->seed, 5u);
    CHECK_EQ(sc->steps.size(), 5u);
  }
  CHECK(!sim::parse_scenario("0 explode now\n", err).has_value());
  CHECK_EQ(err.line, 1);
  CHECK(!sim::parse_scenario("name: x\n\n5 ramp wetness=1\n", err).has_value());
  CHECK_EQ(err.line, 3);
  CHECK(!sim::parse_scenario("5 estop maybe\n", err).has_value());
}

TEST("sim: closed loop is deterministic for a given seed") {
  static CoreConfig cfg;
  sim::ParseError err;
  auto sc = sim::parse_scenario(kScn, err);
  std::vector<std::string> a, b;
  for (auto* out : {&a, &b}) {
    sim::SimRunner r(*sc, cfg);
    r.on_event = [out](const Event& e, std::uint64_t) {
      out->push_back(std::to_string(e.t) + e.code + e.text);
    };
    r.run_to_end();
    CHECK(r.all_passed());
  }
  CHECK(!a.empty());
  CHECK(a == b);
}

TEST("replay: recorded link bytes reproduce the simulated decisions") {
  static CoreConfig cfg;
  sim::ParseError err;
  auto sc = sim::parse_scenario(kScn, err);
  const std::string path = "test_replay.sglog";
  std::vector<std::string> live_modes;
  {
    rt::Recorder rec;
    std::string e;
    CHECK(rec.open(path, "simulation", "unit", e));
    sim::SimRunner r(*sc, cfg);
    r.on_host_rx = [&](Micros t, const std::uint8_t* b, std::size_t n) { rec.rx(t, b, n); };
    r.on_event = [&](const Event& ev, std::uint64_t) {
      if (std::string(ev.code) == "mode" || std::string(ev.code) == "hazard")
        live_modes.push_back(ev.text);
    };
    r.run_to_end();
  }
  std::vector<rt::LogRecord> recs;
  std::string header, e;
  CHECK(rt::read_log(path, recs, header, e));
  CHECK(header.find("sglog/1") != std::string::npos);

  // Replay with the same control grid (first tick 7 ms after t=0).
  // ~1.2 MB: on the heap, because the QNX main-thread stack is far smaller than Linux's 8 MB.
  auto core_owner = std::make_unique<ControlCore>(cfg, DataSource::Replay);
  ControlCore& core = *core_owner;
  core.set_demand_rpm(100.0f);  // from the scenario's set line
  proto::StreamDecoder dec;
  std::size_t idx = 0;
  Micros next_tick = from_ms(7);
  std::vector<std::string> replay_modes;
  std::uint64_t ev = 0;
  for (Micros now = 0; now <= from_seconds(40); now += kMicrosPerMs) {
    while (idx < recs.size() && recs[idx].t_us <= now) {
      for (auto byte : recs[idx].bytes) {
        proto::Decoded d;
        if (dec.push(byte, d) && d.type == proto::MsgType::Sensor) core.on_sensor_frame(d.sensor, recs[idx].t_us);
      }
      ++idx;
    }
    if (now >= next_tick) {
      next_tick += cfg.control_period;
      core.tick(now);
    }
    while (ev < core.events().next_seq()) {
      const Event* x = core.events().get(ev++);
      if (x && (std::string(x->code) == "mode" || std::string(x->code) == "hazard"))
        replay_modes.push_back(x->text);
    }
  }
  CHECK(!live_modes.empty());
  CHECK(live_modes == replay_modes);
  std::remove(path.c_str());
}

TEST("timing: skipped release slots count as deadline misses; CPU per cycle is summarised") {
  static CoreConfig cfg;
  auto core = std::make_unique<ControlCore>(cfg, DataSource::Hardware);
  core->set_timing_measured(true);
  CycleTiming t{0, 50, 400, 500};
  t.cpu = 300;
  core->record_timing(t);
  CycleTiming late{20000, 20050, 26000, 26100};  // sent 6.1 ms after release: over the 5 ms deadline
  core->record_timing(late);
  core->note_skipped_slots(3);
  core->note_timer_rephase();
  core->set_process_cpu(2.5f);
  Snapshot s;
  core->fill_snapshot(s);
  CHECK_EQ(s.timing.deadline_misses, 4u);
  CHECK_EQ(s.timing.skipped_slots, 3u);
  CHECK_EQ(s.timing.timer_rephases, 1u);
  CHECK_EQ(s.timing.deadline_misses, 4u);  // a re-arm is reported, not counted as a miss
  CHECK_EQ(s.timing.cpu.n, 1u);  // the late cycle had no CPU sample
  CHECK_EQ(s.timing.cpu.max, 300);
  CHECK_NEAR(s.timing.process_cpu_pct, 2.5, 1e-6);
  const std::string j = snapshot_json(s, RuntimeInfo{});
  CHECK(j.find("\"skipped_slots\":3") != std::string::npos);
  CHECK(j.find("\"timer_rephases\":1") != std::string::npos);
  CHECK(j.find("\"process_cpu_pct\":2.50") != std::string::npos);
}

TEST("timer phase guard: a constant offset over the deadline triggers one re-arm; jitter and overload do not") {
  constexpr std::int64_t P = 20000000, D = 5000000;  // 20 ms period, 5 ms deadline
  TimerPhaseGuard g(P, D, 25);
  // Normal cycles never trigger.
  for (int i = 0; i < 1000; ++i) CHECK(!g.update(700000));
  // The VM case: every wake 5.7 ms behind the grid. Fires on the 25th cycle, once.
  int fired = 0;
  for (int i = 0; i < 24; ++i) fired += g.update(5700000);
  CHECK_EQ(fired, 0);
  CHECK(g.update(5700000));
  CHECK_EQ(g.run(), 0u);
  // Occasional late cycles mixed with on-time ones (real load) never accumulate.
  for (int i = 0; i < 1000; ++i) CHECK(!g.update(i % 3 == 0 ? 600000 : 7000000));
  // A whole-period overrun is the skipped-slot path, not a phase loss.
  g.reset();
  for (int i = 0; i < 100; ++i) CHECK(!g.update(P + 1000));
  // Exactly at the deadline is on time.
  for (int i = 0; i < 100; ++i) CHECK(!g.update(D));
}

TEST("timer phase guard: the re-armed grid starts on a period boundary at least one period ahead") {
  constexpr std::int64_t P = 20000000;
  for (std::int64_t now : {0LL, 1LL, 19999999LL, 20000000LL, 123456789012LL}) {
    const std::int64_t r = next_grid_release(now, P);
    CHECK_EQ(r % P, 0);
    CHECK(r - now > P);
    CHECK(r - now <= 2 * P);
  }
}

TEST("telemetry: a link frame newer than the snapshot reports age 0, not a negative age") {
  Snapshot s;
  s.t = from_ms(1000);
  s.link.alive = true;
  s.link.last_frame = from_ms(1010);  // arrived after the cycle started
  const std::string j = snapshot_json(s, RuntimeInfo{});
  CHECK(j.find("\"age_ms\":0") != std::string::npos);
  CHECK(j.find("\"age_ms\":-") == std::string::npos);
}
