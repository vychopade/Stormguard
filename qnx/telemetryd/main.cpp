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
  while (!g_stop) {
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
        server.broadcast(event_json(evs.events[k], evs.first_seq + k, DataSource::Hardware));
      next_event = evs.next_seq;
      if (evs.count < static_cast<std::uint32_t>(ipc::kMaxEventsPerReply)) break;
    }
    server.poll(static_cast<int>(period_ms));
  }
  if (coid >= 0) name_close(coid);
  return 0;
}
