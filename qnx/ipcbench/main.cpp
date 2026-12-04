// SPDX-License-Identifier: Apache-2.0
// sg-ipcbench: measures QNX message-passing latency to a running sg-controld.
//
//   sg-ipcbench [--n 20000] [--prio 20] [--policy fifo|rr|other] [--csv out.csv]
//
// Two request types, sent back to back from one thread at the given
// priority:
//   ping      empty MsgSend / MsgReply to the controller's server thread
//             (the kernel send-receive-reply path plus a context switch each
//             way; no lock, no copy of the core's state)
//   snapshot  GetSnapshot: what sg-telemetryd and sg-devd do, including the
//             controller mutex and the copy of a full Snapshot
// Times come from CLOCK_MONOTONIC; its resolution is printed with the
// result. Run it while the controller runs, idle and under sg-load, and
// label the result (VM or PI, docs/hardware/BENCHMARKING.md).
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <vector>

#include "sg_ipc.hpp"

namespace {
std::int64_t now_ns() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<std::int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

void report(const char* name, std::vector<std::int64_t>& v) {
  if (v.empty()) {
    std::printf("%-9s no samples\n", name);
    return;
  }
  std::sort(v.begin(), v.end());
  const auto q = [&](double p) { return v[std::min(v.size() - 1, static_cast<std::size_t>(p * static_cast<double>(v.size())))]; };
  double sum = 0;
  for (auto x : v) sum += static_cast<double>(x);
  std::printf("%-9s n=%zu  min %.2f  mean %.2f  p50 %.2f  p95 %.2f  p99 %.2f  max %.2f  (us)\n", name, v.size(),
              static_cast<double>(v.front()) / 1e3, sum / static_cast<double>(v.size()) / 1e3,
              static_cast<double>(q(0.50)) / 1e3, static_cast<double>(q(0.95)) / 1e3, static_cast<double>(q(0.99)) / 1e3,
              static_cast<double>(v.back()) / 1e3);
}
}  // namespace

int main(int argc, char** argv) {
  int n = 20000, prio = 20, policy = SCHED_FIFO;
  const char* csv = nullptr;
  for (int i = 1; i < argc; ++i) {
    const bool more = i + 1 < argc;
    if (!std::strcmp(argv[i], "--n") && more) n = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--prio") && more) prio = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--policy") && more) {
      const char* p = argv[++i];
      policy = !std::strcmp(p, "rr") ? SCHED_RR : !std::strcmp(p, "other") ? SCHED_OTHER : SCHED_FIFO;
    } else if (!std::strcmp(argv[i], "--csv") && more) csv = argv[++i];
    else {
      std::fprintf(stderr, "usage: sg-ipcbench [--n 20000] [--prio 20] [--policy fifo|rr|other] [--csv file]\n");
      return 2;
    }
  }
  sched_param sp{};
  sp.sched_priority = prio;
  if (pthread_setschedparam(pthread_self(), policy, &sp) != 0)
    std::fprintf(stderr, "sg-ipcbench: could not set priority %d (running unchanged)\n", prio);

  const int coid = name_open(sg::ipc::kServiceName, 0);
  if (coid < 0) {
    std::perror("sg-ipcbench: name_open stormguard/control (is sg-controld running?)");
    return 1;
  }
  timespec res{};
  clock_getres(CLOCK_MONOTONIC, &res);

  std::vector<std::int64_t> ping, snap;
  ping.reserve(static_cast<std::size_t>(n));
  snap.reserve(static_cast<std::size_t>(n));
  static sg::ipc::GetSnapshotReply reply;  // large: off the stack
  sg::ipc::Header ph{static_cast<std::uint16_t>(sg::ipc::MsgType::Ping), 0};
  sg::ipc::Header sh{static_cast<std::uint16_t>(sg::ipc::MsgType::GetSnapshot), 0};
  int errors = 0;
  for (int i = 0; i < n; ++i) {
    std::int64_t t0 = now_ns();
    if (MsgSend(coid, &ph, sizeof ph, nullptr, 0) == -1) ++errors;
    else ping.push_back(now_ns() - t0);
    t0 = now_ns();
    if (MsgSend(coid, &sh, sizeof sh, &reply, sizeof reply) == -1) ++errors;
    else snap.push_back(now_ns() - t0);
  }
  if (csv) {
    if (FILE* f = std::fopen(csv, "w")) {
      std::fprintf(f, "kind,rtt_ns\n");
      for (auto x : ping) std::fprintf(f, "ping,%lld\n", static_cast<long long>(x));
      for (auto x : snap) std::fprintf(f, "snapshot,%lld\n", static_cast<long long>(x));
      std::fclose(f);
    }
  }
  std::printf("sg-ipcbench: %d round trips each, client %s %d, CLOCK_MONOTONIC resolution %ld ns, %d errors\n", n,
              policy == SCHED_FIFO ? "fifo" : policy == SCHED_RR ? "rr" : "other", prio, static_cast<long>(res.tv_nsec),
              errors);
  std::printf("snapshot reply size %zu bytes\n", sizeof reply);
  report("ping", ping);
  report("snapshot", snap);
  return errors ? 1 : 0;
}
