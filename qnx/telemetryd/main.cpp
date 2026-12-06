// SPDX-License-Identifier: Apache-2.0
// sg-telemetryd: non-real-time bridge between sg-controld (QNX native
// messages) and the network (NDJSON over TCP). Runs at low priority in its own
// process: if it stalls, crashes or is flooded by the network, the control
// loop is unaffected (tested in benchmarks/fault_isolation.md).
//
// Least privilege: after opening its TCP port it keeps no procmgr abilities
// at all and, with --run-as, switches to an unprivileged uid.

#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include "../common/privilege.hpp"
#include "../common/sg_ipc.hpp"
#include "ndjson_server.hpp"
#include "stormguard/telemetry.hpp"

using namespace sg;

namespace {
volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

std::string json_str(const char* p, std::size_t max) {
  std::string o = "\"";
  for (std::size_t i = 0; i < max && p[i]; ++i) {
    const char c = p[i];
    if (c == '"' || c == '\\') o += '\\';
    if (static_cast<unsigned char>(c) >= 0x20) o += c;
  }
  return o + "\"";
}

// One NDJSON line with the supervisor's process table, or {"supervisor":false}
// when the runtime was started without sg-supervisor. Bounded at 100 ms so a
// stuck supervisor cannot stall telemetry.
std::string processes_json(int& sup_coid) {
  if (sup_coid < 0) sup_coid = name_open(ipc::kSupervisorName, 0);
  static ipc::SupervisorStatusReply rep;
  const ipc::Header req{static_cast<std::uint16_t>(ipc::MsgType::GetSupervisorStatus), 0};
  const std::uint64_t timeout = 100'000'000;
  bool ok = false;
  if (sup_coid >= 0) {
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, nullptr, &timeout, nullptr);
    ok = MsgSend(sup_coid, &req, sizeof req, &rep, sizeof rep) != -1 && rep.status == 0;
    if (!ok) {
      name_close(sup_coid);
      sup_coid = -1;
    }
  }
  if (!ok) return "{\"type\":\"processes\",\"supervisor\":false}";
  std::string o = "{\"type\":\"processes\",\"supervisor\":true,\"run_as_uid\":" + std::to_string(rep.run_as_uid) + ",\"procs\":[";
  char buf[96];
  for (int i = 0; i < rep.count && i < ipc::kMaxProcs; ++i) {
    const ipc::ProcStatus& p = rep.procs[i];
    if (i) o += ',';
    o += "{\"name\":" + json_str(p.name, sizeof p.name);
    std::snprintf(buf, sizeof buf, ",\"pid\":%d,\"restarts\":%u,\"hangs\":%u,\"critical\":%s", static_cast<int>(p.pid),
                  static_cast<unsigned>(p.restarts), static_cast<unsigned>(p.hangs), p.critical ? "true" : "false");
    o += buf;
    if (p.pid > 0)
      std::snprintf(buf, sizeof buf, ",\"up_s\":%.1f", static_cast<double>(rep.now_ms - p.up_since_ms) / 1000.0);
    else
      std::snprintf(buf, sizeof buf, ",\"up_s\":null");
    o += buf;
    if (p.last_beat_ms >= 0)
      std::snprintf(buf, sizeof buf, ",\"heartbeat_age_ms\":%lld", static_cast<long long>(rep.now_ms - p.last_beat_ms));
    else
      std::snprintf(buf, sizeof buf, ",\"heartbeat_age_ms\":null");
    o += buf;
    if (p.last_recovery_ms >= 0)
      std::snprintf(buf, sizeof buf, ",\"recovery_ms\":%d", static_cast<int>(p.last_recovery_ms));
    else
      std::snprintf(buf, sizeof buf, ",\"recovery_ms\":null");
    o += buf;
    o += ",\"last_exit\":" + (p.last_exit[0] ? json_str(p.last_exit, sizeof p.last_exit) : std::string("null")) + "}";
  }
  return o + "]}";
}

std::string platform() {
  utsname u{};
  if (uname(&u) != 0) return "qnx";
  return std::string(u.sysname) + " " + u.release + " " + u.machine;
}
}  // namespace

int main(int argc, char** argv) {
  // The supervised processes share one log; line-buffer stderr so each line
  // reaches it in one write instead of interleaving character by character.
  std::setvbuf(stderr, nullptr, _IOLBF, BUFSIZ);
  int port = 7600;
  int rate_hz = 10;
  std::string sched = "control fifo/40, rx fifo/42";
  priv::RunAs run_as;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--port" && i + 1 < argc) port = std::atoi(argv[++i]);
    else if (a == "--rate" && i + 1 < argc) rate_hz = std::atoi(argv[++i]);
    else if (a == "--sched-label" && i + 1 < argc) sched = argv[++i];
    else if (a == "--run-as" && i + 1 < argc) {
      if (!priv::parse_run_as(argv[++i], run_as)) {
        std::fprintf(stderr, "sg-telemetryd: --run-as UID[:GID]\n");
        return 2;
      }
    }
  }
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);
  std::signal(SIGPIPE, SIG_IGN);

  rt::NdjsonServer server;
  std::string err;
  if (!server.listen(port, false, err)) {
    std::fprintf(stderr, "sg-telemetryd: listen :%d: %s\n", port, err.c_str());
    return 1;
  }
  if (!priv::drop_privileges(run_as, nullptr, 0, err)) {
    std::fprintf(stderr, "sg-telemetryd: %s\n", err.c_str());
    return 1;
  }
  priv::log_privileges("sg-telemetryd", run_as, "none");
  RuntimeInfo info{platform(), "sg-controld", "", sched};

  int coid = -1;
  std::uint64_t next_event = 0;
  static ipc::GetSnapshotReply snap;
  static ipc::GetEventsReply evs;

  server.on_line = [&](const std::string& line) {
    if (coid < 0) return;
    ipc::CommandRequest req{};
    req.hdr.type = static_cast<std::uint16_t>(ipc::MsgType::Command);
    std::snprintf(req.json, sizeof req.json, "%s", line.c_str());
    ipc::CommandReply rep{};
    if (MsgSend(coid, &req, sizeof req, &rep, sizeof rep) == -1 || rep.status != 0)
      std::fprintf(stderr, "sg-telemetryd: command rejected: %s\n", rep.error);
  };

  const long period_ms = 1000 / (rate_hz > 0 ? rate_hz : 10);
  int sup_coid = -1;
  timespec last_proc{};
  while (!g_stop) {
    // Process health at 2 Hz, before anything that needs sg-controld: it is
    // most interesting exactly while the controller is being restarted.
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    if ((now.tv_sec - last_proc.tv_sec) * 1000 + (now.tv_nsec - last_proc.tv_nsec) / 1000000 >= 500) {
      last_proc = now;
      server.broadcast(processes_json(sup_coid));
    }
    if (coid < 0) {
      coid = name_open(ipc::kServiceName, 0);
      if (coid < 0) {
        server.poll(static_cast<int>(period_ms));
        continue;
      }
      std::fprintf(stderr, "sg-telemetryd: connected to %s\n", ipc::kServiceName);
    }
    const ipc::Header req{static_cast<std::uint16_t>(ipc::MsgType::GetSnapshot), 0};
    if (MsgSend(coid, &req, sizeof req, &snap, sizeof snap) == -1) {
      std::fprintf(stderr, "sg-telemetryd: controller gone (%s)\n", std::strerror(errno));
      name_close(coid);
      coid = -1;
      continue;
    }
    server.broadcast(snapshot_json(snap.snapshot, info));

    // Drain new events.
    for (int guard = 0; guard < 8; ++guard) {
      ipc::GetEventsRequest er{};
      er.hdr.type = static_cast<std::uint16_t>(ipc::MsgType::GetEvents);
      er.from_seq = next_event;
      if (MsgSend(coid, &er, sizeof er, &evs, sizeof evs) == -1) break;
      for (std::uint32_t k = 0; k < evs.count; ++k)
        server.broadcast(event_json(evs.events[k], evs.first_seq + k, snap.snapshot.source));
      next_event = evs.next_seq;
      if (evs.count < static_cast<std::uint32_t>(ipc::kMaxEventsPerReply)) break;
    }
    server.poll(static_cast<int>(period_ms));
  }
  if (coid >= 0) name_close(coid);
  if (sup_coid >= 0) name_close(sup_coid);
  return 0;
}
