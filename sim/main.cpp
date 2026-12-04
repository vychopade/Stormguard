// SPDX-License-Identifier: Apache-2.0
// sg-sim: host simulator. Runs the real ControlCore against SimWorld.
//
//   sg-sim scenarios/freezing_drizzle.scn --fast             # batch, check expectations
//   sg-sim scenarios/freezing_drizzle.scn --realtime --port 7600   # live, for the dashboard
//   sg-sim --interactive --port 7600                         # open-ended, UI drives environment
//
// Output in --fast mode: optional NDJSON telemetry (--out) and a pass/fail
// summary of `expect` lines. Exit code 0 only if every expectation passed.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

#include "ndjson_server.hpp"
#include "recorder.hpp"
#include "sim_runner.hpp"
#include "stormguard/telemetry.hpp"

using namespace sg;

namespace {

void usage() {
  std::fprintf(stderr,
               "usage: sg-sim [scenario.scn] [--fast | --realtime | --interactive]\n"
               "              [--port N] [--speed X] [--out telemetry.ndjson] [--record run.sglog]\n"
               "              [--loop] [--quiet] [--policy predictive|reactive|fixed]\n"
               "              [--metrics metrics.json] [--no-ir] [--no-lag-comp]\n"
               "  --no-ir   roadside unit without the optional IR sensor (the car as built)\n"
               "  --no-lag-comp  disable the contact-probe lag compensation (for the A/B)\n");
}

const char* kInteractive = R"(name: interactive
description: Open-ended session driven from the dashboard simulation panel
seed: 7
duration: 86400
0 set air_temp=4.0 humidity=72 pressure=1011 surface_temp=4.5 wetness=0 demand=110
)";

std::string platform_label() {
#if defined(__linux__)
  return "linux host (simulation)";
#elif defined(__APPLE__)
  return "macos host (simulation)";
#else
  return "host (simulation)";
#endif
}

}  // namespace

int main(int argc, char** argv) {
  std::string path, out_path, record_path, metrics_path, policy = "predictive";
  bool fast = false, realtime = false, interactive = false, loop = false, quiet = false, no_ir = false,
       no_lag_comp = false;
  int port = 7600;
  double speed = 1.0;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--fast") fast = true;
    else if (a == "--realtime") realtime = true;
    else if (a == "--interactive") interactive = true;
    else if (a == "--loop") loop = true;
    else if (a == "--quiet") quiet = true;
    else if (a == "--no-ir") no_ir = true;
    else if (a == "--no-lag-comp") no_lag_comp = true;
    else if (a == "--port" && i + 1 < argc) port = std::atoi(argv[++i]);
    else if (a == "--speed" && i + 1 < argc) speed = std::atof(argv[++i]);
    else if (a == "--out" && i + 1 < argc) out_path = argv[++i];
    else if (a == "--record" && i + 1 < argc) record_path = argv[++i];
    else if (a == "--policy" && i + 1 < argc) policy = argv[++i];
    else if (a == "--metrics" && i + 1 < argc) metrics_path = argv[++i];
    else if (a == "-h" || a == "--help") { usage(); return 0; }
    else if (!a.empty() && a[0] != '-') path = a;
    else { usage(); return 2; }
  }
  if (!fast && !realtime && !interactive) fast = true;
  if (interactive) realtime = true;
  if (path.empty() && !interactive) {
    usage();
    return 2;
  }

  sim::ParseError perr;
  auto sc = interactive && path.empty() ? sim::parse_scenario(kInteractive, perr)
                                        : sim::load_scenario(path, perr);
  if (!sc) {
    std::fprintf(stderr, "scenario error (line %d): %s\n", perr.line, perr.message.c_str());
    return 2;
  }

  static CoreConfig cfg;  // static: shared by reference with the runner
  if (sc->profile == "vehicle") apply_vehicle_profile(cfg);
  if (policy == "reactive") cfg.envelope.reactive_baseline = true;
  else if (policy == "fixed") cfg.envelope.enabled = false;
  else if (policy != "predictive") { std::fprintf(stderr, "unknown --policy %s\n", policy.c_str()); return 2; }
  if (no_lag_comp) cfg.hazard.contact_lag_tau_s = 0.0f;
  RuntimeInfo info{platform_label(), "sg-sim", sc->name, "n/a (simulated time)"};

  do {
    sim::SimRunner runner(*sc, cfg);
    if (no_ir) runner.world().set("ir_present", 0.0);
    std::ofstream out;
    if (!out_path.empty()) out.open(out_path);
    std::unique_ptr<rt::Recorder> rec;
    if (!record_path.empty()) {
      rec = std::make_unique<rt::Recorder>();
      std::string err;
      if (!rec->open(record_path, "simulation", sc->name, err, sc->profile)) {
        std::fprintf(stderr, "record: %s\n", err.c_str());
        return 2;
      }
      runner.on_host_rx = [&](Micros t, const std::uint8_t* b, std::size_t n) { rec->rx(t, b, n); };
      runner.on_command_line = [&](Micros t, const std::string& l) { rec->command(t, l); };
    }

    rt::NdjsonServer server;
    if (realtime) {
      std::string err;
      if (!server.listen(port, false, err)) {
        std::fprintf(stderr, "listen :%d failed: %s\n", port, err.c_str());
        return 2;
      }
      server.on_line = [&](const std::string& line) {
        auto j = parse_flat_json(line);
        if (!j) return;
        const std::string e = runner.handle_command(*j);
        if (!e.empty()) std::fprintf(stderr, "command rejected: %s\n", e.c_str());
      };
      std::fprintf(stderr, "sg-sim: '%s' on tcp :%d (speed x%.1f)\n", sc->name.c_str(), port, speed);
    }

    runner.on_telemetry = [&](const Snapshot& s) {
      const std::string line = snapshot_json(s, info);
      if (out.is_open()) out << line << '\n';
      if (realtime) server.broadcast(line);
    };
    runner.on_event = [&](const Event& e, std::uint64_t seq) {
      const std::string line = event_json(e, seq, DataSource::Simulation);
      if (out.is_open()) out << line << '\n';
      if (realtime) server.broadcast(line);
      if (!quiet && fast) std::printf("%9.3f  %-8s %-14s %s\n", to_seconds(e.t), event_severity_name(e.severity), e.code, e.text);
    };

    if (fast) {
      runner.run_to_end();
    } else {
      const auto start = std::chrono::steady_clock::now();
      while (true) {
        // Advance simulated time to match wall-clock time x speed.
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const double target = wall * speed;
        bool alive = true;
        while (runner.now_s() < target && (alive = runner.step())) {
        }
        if (!alive) break;
        server.poll(5);
      }
    }

    int failed = 0;
    for (const auto& r : runner.results()) {
      if (!r.pass) ++failed;
      if (!quiet || !r.pass)
        std::printf("expect t=%7.2f  %-28s actual=%-16s %s\n", r.t, r.condition.c_str(),
                    r.actual.c_str(), r.pass ? "PASS" : "FAIL");
    }
    std::printf("scenario '%s': %zu expectations, %d failed\n", sc->name.c_str(),
                runner.results().size(), failed);
    if (!metrics_path.empty()) {
      std::ofstream m(metrics_path);
      m << "{\"scenario\":\"" << sc->name << "\",\"policy\":\"" << policy << "\",\"expect_failed\":" << failed
        << ",\"metrics\":" << runner.metrics().json();
      if (sc->profile == "vehicle") {
        const auto& cm = runner.car_metrics();
        m << ",\"car\":{\"laps\":" << runner.world().car().laps() << ",\"collided\":"
          << (cm.collided ? "true" : "false") << ",\"min_gap_m\":" << (cm.min_gap_m > 1e8 ? -1.0 : cm.min_gap_m)
          << ",\"max_lateral_m\":" << cm.max_lateral_m << "}";
      }
      m << "}\n";
    }
    if (!loop) return failed == 0 ? 0 : 1;
  } while (loop);
  return 0;
}
