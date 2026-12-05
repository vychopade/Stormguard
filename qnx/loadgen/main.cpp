// SPDX-License-Identifier: Apache-2.0
// sg-load: reproducible CPU load for scheduling experiments.
//
//   sg-load --threads 4 --policy rr --prio 10 --seconds 60
//
// Each thread spins on arithmetic (no syscalls) for `--busy-us` then
// optionally sleeps `--idle-us`, at the requested policy/priority. Used to
// show that sg-controld at FIFO/40 keeps its timing while a misconfigured
// controller (same priority as the load, or below it) does not.
// With --cpus a,b,c (QNX only), thread i is pinned to CPU list[i % n], so a
// benchmark can load some cores and leave the control loop's core alone.
// Portable POSIX; on Linux it needs CAP_SYS_NICE for real-time policies.

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <time.h>
#include <unistd.h>
#include <vector>
#ifdef __QNX__
#include "../common/affinity.hpp"
#endif

namespace {
std::atomic<bool> g_stop{false};
struct Cfg {
  int threads = 4, policy = SCHED_RR, prio = 10;
  long busy_us = 1000000, idle_us = 0;
  double seconds = 60;
  std::vector<int> cpus;  // --cpus: pin thread i to cpus[i % n]
};
Cfg cfg;

long long now_us() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<long long>(ts.tv_sec) * 1000000LL + ts.tv_nsec / 1000;
}

void* worker(void* arg) {
  const auto index = reinterpret_cast<std::uintptr_t>(arg);
  if (!cfg.cpus.empty()) {
#ifdef __QNX__
    const int cpu = cfg.cpus[index % cfg.cpus.size()];
    const int rc = sg::affinity::pin_self(cpu);
    if (rc != 0) std::fprintf(stderr, "sg-load: pin to CPU %d: %s\n", cpu, std::strerror(rc));
#endif
  }
  sched_param sp{};
  sp.sched_priority = cfg.prio;
  if (cfg.policy != SCHED_OTHER) {
    const int rc = pthread_setschedparam(pthread_self(), cfg.policy, &sp);
    if (rc != 0) std::fprintf(stderr, "sg-load: setschedparam: %s\n", std::strerror(rc));
  }
  volatile double x = 1.0;
  while (!g_stop.load(std::memory_order_relaxed)) {
    const long long end = now_us() + cfg.busy_us;
    while (now_us() < end && !g_stop.load(std::memory_order_relaxed)) {
      for (int i = 0; i < 1000; ++i) x = x * 1.0000001 + 0.0000001;
    }
    if (cfg.idle_us > 0) usleep(static_cast<useconds_t>(cfg.idle_us));
  }
  return nullptr;
}
}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--threads" && more) cfg.threads = std::atoi(argv[++i]);
    else if (a == "--prio" && more) cfg.prio = std::atoi(argv[++i]);
    else if (a == "--busy-us" && more) cfg.busy_us = std::atol(argv[++i]);
    else if (a == "--idle-us" && more) cfg.idle_us = std::atol(argv[++i]);
    else if (a == "--seconds" && more) cfg.seconds = std::atof(argv[++i]);
    else if (a == "--cpus" && more) {
#ifdef __QNX__
      cfg.cpus = sg::affinity::parse_cpu_list(argv[++i]);
      if (cfg.cpus.empty()) {
        std::fprintf(stderr, "sg-load: bad --cpus list\n");
        return 2;
      }
#else
      std::fprintf(stderr, "sg-load: --cpus is QNX only\n");
      return 2;
#endif
    }
    else if (a == "--policy" && more) {
      const std::string p = argv[++i];
      cfg.policy = p == "fifo" ? SCHED_FIFO : p == "rr" ? SCHED_RR : SCHED_OTHER;
    } else {
      std::fprintf(stderr,
                   "usage: sg-load [--threads N] [--policy fifo|rr|other] [--prio P]\n"
                   "               [--busy-us U] [--idle-us U] [--seconds S] [--cpus 0,1,2]\n");
      return 2;
    }
  }
  std::vector<pthread_t> t(static_cast<std::size_t>(cfg.threads));
  for (std::size_t k = 0; k < t.size(); ++k)
    pthread_create(&t[k], nullptr, worker, reinterpret_cast<void*>(static_cast<std::uintptr_t>(k)));
  std::fprintf(stderr, "sg-load: %d threads, policy %d prio %d, %.0f s\n", cfg.threads, cfg.policy,
               cfg.prio, cfg.seconds);
  usleep(static_cast<useconds_t>(cfg.seconds * 1e6));
  g_stop = true;
  for (auto& th : t) pthread_join(th, nullptr);
  return 0;
}
