// SPDX-License-Identifier: Apache-2.0
// CPU affinity (runmask) for StormGuard's QNX threads.
//
// QNX 8.0 binds a thread to a *cluster* of processors. Every processor is a
// predefined single-CPU cluster, and an arbitrary set of CPUs is accepted only
// if the startup program defined it as a cluster (otherwise ThreadCtl fails
// with EINVAL). So StormGuard only ever pins a thread to ONE CPU: the
// control/rx threads to the CPU given by `sg-controld --cpu N`, and each
// sg-load thread to one CPU of `--cpus a,b,c`.
//
// Affinity is opt-in. SCHED_FIFO priorities already guarantee that the
// control loop preempts every lower-priority thread on any core; pinning is
// measured separately by scripts/bench/run_matrix.sh (configurations
// *_pinned / other_load_isolated) and only claimed where that run shows a
// difference. API: ThreadCtl(_NTO_TCTL_RUNMASK, runmask) acts on the calling
// thread only (QNX 8.0 C library reference, ThreadCtl()).
#pragma once

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/neutrino.h>
#include <vector>

namespace sg::affinity {

/// Highest CPU index accepted (runmask bit). QNX 8.0 supports up to 64 CPUs.
constexpr int kMaxCpu = 63;

/// Parses "N" (0..kMaxCpu). Returns -1 on error.
inline int parse_cpu(const char* s) {
  char* end = nullptr;
  const long v = std::strtol(s, &end, 10);
  if (end == s || *end != '\0' || v < 0 || v > kMaxCpu) return -1;
  return static_cast<int>(v);
}

/// Parses "0,1,2". Empty vector on error.
inline std::vector<int> parse_cpu_list(const char* s) {
  std::vector<int> out;
  const char* p = s;
  while (*p) {
    char* end = nullptr;
    const long v = std::strtol(p, &end, 10);
    if (end == p || v < 0 || v > kMaxCpu) return {};
    out.push_back(static_cast<int>(v));
    if (*end == ',') p = end + 1;
    else if (*end == '\0') p = end;
    else return {};
  }
  return out;
}

/// Pins the calling thread to one CPU. Returns 0 or an errno value.
inline int pin_self(int cpu) {
  const std::uint64_t mask = std::uint64_t{1} << cpu;
  if (ThreadCtl(_NTO_TCTL_RUNMASK, reinterpret_cast<void*>(static_cast<std::uintptr_t>(mask))) == -1) return errno;
  return 0;
}

}  // namespace sg::affinity
