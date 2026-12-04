// SPDX-License-Identifier: Apache-2.0
// sg-replay: feeds a recorded session (.sglog: link bytes + operator commands)
// back through ControlCore on the recorded clock. Used to re-analyse hardware
// runs with modified thresholds and to regression-test the core against real
// sensor data. The output is clearly labelled source=replay.
//
//   sg-replay run.sglog --out replay.ndjson
//   sg-replay run.sglog --realtime --port 7600
#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "ndjson_server.hpp"
#include "recorder.hpp"
#include "stormguard/control_core.hpp"
#include "stormguard/telemetry.hpp"

using namespace sg;

int main(int argc, char** argv) {
  std::string path, out_path;
  bool realtime = false;
  int port = 7600;
  double speed = 1.0;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--realtime") realtime = true;
    else if (a == "--port" && i + 1 < argc) port = std::atoi(argv[++i]);
    else if (a == "--speed" && i + 1 < argc) speed = std::atof(argv[++i]);
    else if (a == "--out" && i + 1 < argc) out_path = argv[++i];
    else if (a[0] != '-') path = a;
  }
  if (path.empty()) {
    std::fprintf(stderr, "usage: sg-replay log.sglog [--out file.ndjson] [--realtime --port N --speed X]\n");
    return 2;
  }
  std::vector<rt::LogRecord> recs;
  std::string header, err;
  if (!rt::read_log(path, recs, header, err)) {
    std::fprintf(stderr, "sg-replay: %s\n", err.c_str());
    return 2;
  }
  if (recs.empty()) {
    std::fprintf(stderr, "sg-replay: empty log\n");
    return 2;
  }

  static CoreConfig cfg;
  if (const auto h = parse_flat_json(header); h && json_string(*h, "profile") == "vehicle")
    apply_vehicle_profile(cfg);
  auto core = std::make_unique<ControlCore>(cfg, DataSource::Replay);
  core->set_timing_measured(false);
  // Header is `{"format":"sglog/1","source":...,"label":...}`; show its label.
  std::string label = header;
  if (const auto h = parse_flat_json(header)) {
    label = json_string(*h, "label") + " (recorded from " + json_string(*h, "source", "unknown") + ")";
  }
  RuntimeInfo info{"replay of " + path, "sg-replay", label, "n/a (replayed clock)"};
  proto::StreamDecoder dec;

  std::ofstream out;
  if (!out_path.empty()) out.open(out_path);
  rt::NdjsonServer server;
  if (realtime && !server.listen(port, false, err)) {
    std::fprintf(stderr, "listen failed: %s\n", err.c_str());
    return 2;
  }
  const auto emit = [&](const std::string& line) {
    if (out.is_open()) out << line << '\n';
    if (realtime) server.broadcast(line);
  };

  // Simulator logs carry start/end markers so the control-tick phase and the
  // run length match exactly. Hardware logs have no tick record, so their
  // replay reproduces decisions up to the tick phase (see docs/SIMULATION.md).
  const auto marker = [](const rt::LogRecord& r, const char* name) {
    if (r.kind != 'C') return false;
    const auto j = parse_flat_json(r.json);
    return j && json_string(*j, "cmd") == name;
  };
  const Micros t0 = recs.front().t_us;
  const bool has_end = marker(recs.back(), "end");
  const Micros t_end = has_end ? recs.back().t_us - kMicrosPerMs : recs.back().t_us + from_ms(200);
  Micros next_tick = t0 + from_ms(7);
  Micros next_tel = t0;
  std::uint64_t ev = 0;
  std::size_t idx = 0;
  const auto start = std::chrono::steady_clock::now();
  std::uint64_t frames = 0;

  for (Micros now = t0; now <= t_end; now += kMicrosPerMs) {
    while (idx < recs.size() && recs[idx].t_us <= now) {
      const auto& r = recs[idx++];
      if (r.kind == 'R') {
        for (std::uint8_t b : r.bytes) {
          proto::Decoded d;
          if (dec.push(b, d) && d.type == proto::MsgType::Sensor) {
            core->on_sensor_frame(d.sensor, r.t_us);
            ++frames;
          }
        }
        core->on_decode_stats(dec.stats());
      } else if (auto j = parse_flat_json(r.json)) {
        const std::string c = json_string(*j, "cmd");
        std::string op_err;
        if (apply_operator_command(*core, *j, r.t_us, op_err)) {
          // operator command: applied exactly as during the run
        } else if (c == "set_demand") core->set_demand_rpm(static_cast<float>(json_number(*j, "rpm", 0)));
        else if (c == "forecast") core->on_forecast(forecast_from_json(*j, r.t_us));
        else if (c == "rwu") {
          // Roadside Weather Unit frame (COBS bytes without the delimiter, hex).
          const std::string hex = json_string(*j, "hex");
          std::vector<std::uint8_t> b;
          for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
            b.push_back(static_cast<std::uint8_t>(std::stoi(hex.substr(i, 2), nullptr, 16)));
          const proto::Decoded d = proto::decode_frame(b.data(), b.size());
          if (d.error == proto::DecodeError::None && d.type == proto::MsgType::Sensor)
            core->on_rwu_frame(d.sensor, r.t_us);
        }
      }
    }
    if (now >= next_tick) {
      next_tick += cfg.control_period;
      const auto cmd = core->tick(now);
      core->note_sent(cmd.seq, now);
    }
    while (ev < core->events().next_seq()) {
      if (const Event* e = core->events().get(ev)) emit(event_json(*e, ev, DataSource::Replay));
      ++ev;
    }
    if (now >= next_tel) {
      next_tel += from_ms(100);
      Snapshot s;
      core->fill_snapshot(s);
      emit(snapshot_json(s, info));
    }
    if (realtime) {
      const double target = to_seconds(now - t0) / speed;
      while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < target)
        server.poll(2);
    }
  }
  std::fprintf(stderr, "sg-replay: %zu records, %llu sensor frames, %.1f s\n", recs.size(),
               static_cast<unsigned long long>(frames), to_seconds(recs.back().t_us - t0));
  return 0;
}
