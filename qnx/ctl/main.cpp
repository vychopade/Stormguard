// SPDX-License-Identifier: Apache-2.0
// sg-ctl: small on-target helper for scripts/qnx/fault_suite.sh.
//
//   sg-ctl now                  print CLOCK_MONOTONIC in seconds (ms resolution),
//                               the clock sg-controld's events and sg-supervisor's
//                               log lines are stamped with
//   sg-ctl kill SIG PID         read the clock, then kill(PID, SIG) (SIG: KILL,
//                               STOP, CONT, TERM, SEGV, ABRT or a number); prints the
//                               time, so a fault's start is known to the ms
//   sg-ctl cmd JSON             send one operator command to sg-controld over
//                               QNX message passing (the same Command message
//                               sg-telemetryd and sg-devd send); prints the time
//                               it was sent and the controller's answer
//
// Output is one "key=value" line per call so a POSIX sh script can parse it.
// Exit status: 0 ok, 1 refused or failed, 2 usage.
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>

#include "sg_ipc.hpp"

namespace {
double now_s() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) / 1e9;
}

// "KILL", "-KILL", "SIGKILL", "9" -> signal number (names avoid the numbers,
// which differ between QNX and other systems: SIGSTOP is 23 on QNX).
int parse_signal(const char* s) {
  if (*s == '-') ++s;
  if (!std::strncmp(s, "SIG", 3)) s += 3;
  struct Named { const char* name; int sig; };
  static const Named names[] = {{"KILL", SIGKILL}, {"STOP", SIGSTOP}, {"CONT", SIGCONT},
                                {"TERM", SIGTERM}, {"SEGV", SIGSEGV}, {"ABRT", SIGABRT}};
  for (const auto& n : names)
    if (!std::strcmp(s, n.name)) return n.sig;
  char* end = nullptr;
  const long v = std::strtol(s, &end, 10);
  return (end != s && *end == '\0' && v > 0 && v < 64) ? static_cast<int>(v) : -1;
}

int usage() {
  std::fprintf(stderr, "usage: sg-ctl now | sg-ctl kill SIG PID | sg-ctl cmd JSON\n");
  return 2;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return usage();
  if (!std::strcmp(argv[1], "now") && argc == 2) {
    std::printf("t=%.3f\n", now_s());
    return 0;
  }
  if (!std::strcmp(argv[1], "kill") && argc == 4) {
    const int sig = parse_signal(argv[2]);
    const long pid = std::strtol(argv[3], nullptr, 10);
    if (sig <= 0 || pid <= 0) return usage();
    const double t = now_s();
    if (kill(static_cast<pid_t>(pid), sig) != 0) {
      std::printf("t=%.3f error=%s\n", t, std::strerror(errno));
      return 1;
    }
    std::printf("t=%.3f\n", t);
    return 0;
  }
  if (!std::strcmp(argv[1], "cmd") && argc == 3) {
    const int coid = name_open(sg::ipc::kServiceName, 0);
    if (coid < 0) {
      std::printf("t=%.3f error=sg-controld not reachable: %s\n", now_s(), std::strerror(errno));
      return 1;
    }
    static sg::ipc::CommandRequest req;
    std::memset(&req, 0, sizeof req);
    req.hdr.type = static_cast<std::uint16_t>(sg::ipc::MsgType::Command);
    if (std::strlen(argv[2]) >= sizeof req.json) {
      std::printf("error=command too long\n");
      return 2;
    }
    std::snprintf(req.json, sizeof req.json, "%s", argv[2]);
    sg::ipc::CommandReply rep{};
    const double t = now_s();
    if (MsgSend(coid, &req, sizeof req, &rep, sizeof rep) == -1) {
      std::printf("t=%.3f error=%s\n", t, std::strerror(errno));
      name_close(coid);
      return 1;
    }
    name_close(coid);
    rep.error[sizeof rep.error - 1] = '\0';
    if (rep.status != 0) {
      std::printf("t=%.3f status=%d error=%s\n", t, static_cast<int>(rep.status), rep.error);
      return 1;
    }
    std::printf("t=%.3f status=0\n", t);
    return 0;
  }
  return usage();
}
