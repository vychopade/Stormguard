// SPDX-License-Identifier: Apache-2.0
// sg-supervisor: starts StormGuard's QNX processes, watches them, and
// restarts them. The microkernel makes this cheap: every service is an
// ordinary process, so a crash is contained to that process and a restart is
// a posix_spawn.
//
//   sg-controld    critical. Sends a heartbeat pulse every control cycle
//                  (--heartbeat). No beat for --hang-ms (default 250 ms):
//                  the loop is hung, so it is killed and restarted. Meanwhile
//                  the car Pico's own 200 ms command watchdog has already
//                  ramped the wheels to zero, and a restarted controller
//                  comes up in SAFE STOP (startup) and only moves again
//                  after the supervisor's recovery hold with a live link.
//   sg-telemetryd  restarted with back-off; the console reconnects by itself.
//   sg-devd        restarted with back-off; /dev/stormguard reappears.
//
// Back-off: the first restart is immediate (next 20 ms tick), then 0.5 s,
// doubling to 8 s; reset after a run of 30 s or more. A restarted controller
// always comes up STOPPED and disarmed, so restarting it at once is safe and
// shortens the time the car spends without a controller.
//
// Recovery time: from the moment a failure is detected (exit reaped, or the
// hang kill sent) to the moment the service is back: for sg-controld its
// first heartbeat, i.e. its first completed control cycle; for the others
// the respawn. Logged ("recovered in N ms") and reported in the status
// (/dev/stormguard/processes recovery_ms=), so scripts/qnx/fault_suite.sh
// can measure it on the target.
// Status for /dev/stormguard/processes: MsgSend GetSupervisorStatus to
// "stormguard/supervisor".
//
// Privileges: it stays root so that each restarted service can do its own
// privileged setup and then drop itself (--run-as is passed through), but it
// keeps only the abilities supervision needs (spawn, wait, signal,
// public_channel); every other ability is denied and locked.

#include <cerrno>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <spawn.h>
#include <string>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/procmgr.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <vector>

#include "../common/privilege.hpp"
#include "../common/sg_ipc.hpp"

extern char** environ;

using namespace sg;

namespace {

volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

std::int64_t now_ms() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<std::int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

struct Child {
  std::string name;
  std::vector<std::string> argv;
  bool critical = false;
  bool heartbeat = false;
  pid_t pid = 0;
  std::int64_t started_ms = 0;
  std::int64_t last_beat_ms = 0;  ///< for heartbeat children: start time until the first beat
  bool beating = false;           ///< at least one beat since this start
  std::int64_t restart_at_ms = 0;
  std::int64_t backoff_ms = 0;     ///< next restart delay; 0 = at the next tick
  std::int64_t failed_at_ms = -1;  ///< failure detected, not yet recovered
  std::int32_t last_recovery_ms = -1;
  std::uint32_t restarts = 0;
  std::uint32_t hangs = 0;
  std::string last_exit;
  bool kill_sent = false;
};

std::vector<Child> g_children;
std::int64_t g_hang_ms = 250;
std::int64_t g_start_grace_ms = 3000;  ///< time allowed before the first heartbeat
int g_run_as_uid = -1;

void log_line(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void log_line(const char* fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  std::fprintf(stderr, "sg-supervisor: [%.3f] %s\n", static_cast<double>(now_ms()) / 1000.0, buf);
}

constexpr std::int64_t kFirstBackoffMs = 0;
constexpr std::int64_t kSecondBackoffMs = 500;
constexpr std::int64_t kMaxBackoffMs = 8000;
constexpr std::int64_t kTickMs = 20;

void next_backoff(Child& c) {
  c.backoff_ms = c.backoff_ms == 0 ? kSecondBackoffMs : (c.backoff_ms * 2 > kMaxBackoffMs ? kMaxBackoffMs : c.backoff_ms * 2);
}

void note_recovered(Child& c, std::int64_t now, const char* what) {
  if (c.failed_at_ms < 0) return;
  c.last_recovery_ms = static_cast<std::int32_t>(now - c.failed_at_ms);
  c.failed_at_ms = -1;
  log_line("%s recovered in %d ms (%s)", c.name.c_str(), c.last_recovery_ms, what);
}

void start(Child& c) {
  std::vector<char*> av;
  for (auto& a : c.argv) av.push_back(const_cast<char*>(a.c_str()));
  av.push_back(nullptr);
  pid_t pid = 0;
  const int r = posix_spawn(&pid, av[0], nullptr, nullptr, av.data(), environ);
  const std::int64_t now = now_ms();
  if (r != 0) {
    c.last_exit = std::string("spawn failed: ") + std::strerror(r);
    c.restart_at_ms = now + c.backoff_ms;
    next_backoff(c);
    log_line("%s: %s", c.name.c_str(), c.last_exit.c_str());
    return;
  }
  c.pid = pid;
  c.started_ms = now;
  c.last_beat_ms = now;
  c.beating = false;
  c.kill_sent = false;
  log_line("%s started, pid %d", c.name.c_str(), static_cast<int>(pid));
  if (!c.heartbeat) note_recovered(c, now, "respawned");
}

void describe_exit(int status, std::string& out) {
  char buf[48];
  if (WIFEXITED(status)) std::snprintf(buf, sizeof buf, "exit %d", WEXITSTATUS(status));
  else if (WIFSIGNALED(status)) {
    const int sig = WTERMSIG(status);
    const char* n = sig == SIGSEGV ? " (SIGSEGV)" : sig == SIGKILL ? " (SIGKILL)" : sig == SIGTERM ? " (SIGTERM)"
                    : sig == SIGABRT ? " (SIGABRT)" : sig == SIGBUS ? " (SIGBUS)" : "";
    std::snprintf(buf, sizeof buf, "signal %d%s", sig, n);
  } else {
    std::snprintf(buf, sizeof buf, "status 0x%x", status);
  }
  // A kill for a missed heartbeat keeps its more useful reason.
  if (out.rfind("hung", 0) != 0) out = buf;
}

void reap() {
  for (;;) {
    int status = 0;
    const pid_t pid = waitpid(-1, &status, WNOHANG);
    if (pid <= 0) return;
    for (auto& c : g_children) {
      if (c.pid != pid) continue;
      const std::int64_t now = now_ms();
      if (!c.kill_sent) c.last_exit.clear();
      describe_exit(status, c.last_exit);
      if (now - c.started_ms >= 30000) c.backoff_ms = kFirstBackoffMs;  // it had been healthy
      if (c.failed_at_ms < 0) c.failed_at_ms = now;  // a hang kill already set it
      c.pid = 0;
      c.restart_at_ms = now + c.backoff_ms;
      log_line("%s (pid %d) ended: %s; restart in %lld ms", c.name.c_str(), static_cast<int>(pid),
               c.last_exit.c_str(), static_cast<long long>(c.backoff_ms));
      next_backoff(c);
      ++c.restarts;
    }
  }
}

void check_heartbeats() {
  const std::int64_t now = now_ms();
  for (auto& c : g_children) {
    if (!c.heartbeat || c.pid <= 0 || c.kill_sent) continue;
    const std::int64_t limit = c.beating ? g_hang_ms : g_start_grace_ms;
    const std::int64_t age = now - c.last_beat_ms;
    if (age <= limit) continue;
    char why[48];
    std::snprintf(why, sizeof why, "hung: no heartbeat for %lld ms", static_cast<long long>(age));
    c.last_exit = why;
    ++c.hangs;
    c.kill_sent = true;
    c.failed_at_ms = now;
    log_line("%s (pid %d) %s; killing", c.name.c_str(), static_cast<int>(c.pid), why);
    kill(c.pid, SIGKILL);
  }
}

void restart_due() {
  const std::int64_t now = now_ms();
  for (auto& c : g_children)
    if (c.pid == 0 && now >= c.restart_at_ms) start(c);
}

void fill_status(ipc::SupervisorStatusReply& r) {
  std::memset(&r, 0, sizeof r);
  r.status = 0;
  r.now_ms = now_ms();
  r.run_as_uid = g_run_as_uid;
  int n = 0;
  for (auto& c : g_children) {
    if (n >= ipc::kMaxProcs) break;
    ipc::ProcStatus& p = r.procs[n++];
    std::snprintf(p.name, sizeof p.name, "%s", c.name.c_str());
    p.pid = static_cast<std::int32_t>(c.pid);
    p.restarts = c.restarts;
    p.hangs = c.hangs;
    p.up_since_ms = c.started_ms;
    p.last_beat_ms = c.heartbeat ? c.last_beat_ms : -1;
    std::snprintf(p.last_exit, sizeof p.last_exit, "%s", c.last_exit.c_str());
    p.critical = c.critical ? 1 : 0;
    p.last_recovery_ms = c.last_recovery_ms;
  }
  r.count = n;
}

void stop_all() {
  for (auto& c : g_children)
    if (c.pid > 0) kill(c.pid, SIGTERM);
  const std::int64_t deadline = now_ms() + 1500;
  for (;;) {
    bool any = false;
    for (auto& c : g_children) {
      if (c.pid <= 0) continue;
      int st = 0;
      if (waitpid(c.pid, &st, WNOHANG) == c.pid) c.pid = 0;
      else any = true;
    }
    if (!any) return;
    if (now_ms() > deadline) break;
    usleep(50000);
  }
  for (auto& c : g_children)
    if (c.pid > 0) kill(c.pid, SIGKILL);
}

void usage() {
  std::fprintf(stderr,
               "usage: sg-supervisor [--bin-dir DIR] [--run-as UID[:GID]] [--hang-ms 250]\n"
               "                     [--no-telemetryd] [--no-devd] [--read-only-dev]\n"
               "                     [-- sg-controld args...]\n"
               "  Starts sg-controld --heartbeat, sg-telemetryd and sg-devd from DIR (default:\n"
               "  the directory of this program) and restarts them when they exit or hang.\n");
}

}  // namespace

int main(int argc, char** argv) {
  // The supervised processes share one log; line-buffer stderr so each line
  // reaches it in one write instead of interleaving character by character.
  std::setvbuf(stderr, nullptr, _IOLBF, BUFSIZ);
  std::string bin_dir;
  {
    const std::string self = argv[0];
    const auto slash = self.rfind('/');
    bin_dir = slash == std::string::npos ? "." : self.substr(0, slash);
  }
  std::string run_as_arg;
  bool telemetryd = true, devd = true, devd_read_only = false;
  std::vector<std::string> controld_args;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--bin-dir" && more) bin_dir = argv[++i];
    else if (a == "--run-as" && more) {
      run_as_arg = argv[++i];
      priv::RunAs check;
      if (!priv::parse_run_as(run_as_arg.c_str(), check)) { usage(); return 2; }
      g_run_as_uid = static_cast<int>(check.uid);
    } else if (a == "--hang-ms" && more) g_hang_ms = std::atol(argv[++i]);
    else if (a == "--no-telemetryd") telemetryd = false;
    else if (a == "--no-devd") devd = false;
    else if (a == "--read-only-dev") devd_read_only = true;
    else if (a == "--") {
      for (++i; i < argc; ++i) controld_args.push_back(argv[i]);
    } else { usage(); return 2; }
  }
  if (g_hang_ms < 60) g_hang_ms = 60;  // three 20 ms cycles is the floor

  const auto with_run_as = [&](std::vector<std::string> v) {
    if (!run_as_arg.empty()) {
      v.push_back("--run-as");
      v.push_back(run_as_arg);
    }
    return v;
  };
  {
    Child c;
    c.name = "sg-controld";
    c.critical = true;
    c.heartbeat = true;
    c.argv = with_run_as({bin_dir + "/sg-controld", "--heartbeat"});
    c.argv.insert(c.argv.end(), controld_args.begin(), controld_args.end());
    g_children.push_back(c);
  }
  if (telemetryd) {
    Child c;
    c.name = "sg-telemetryd";
    c.argv = with_run_as({bin_dir + "/sg-telemetryd"});
    g_children.push_back(c);
  }
  if (devd) {
    Child c;
    c.name = "sg-devd";
    c.argv = with_run_as({bin_dir + "/sg-devd"});
    if (devd_read_only) c.argv.push_back("--read-only");
    g_children.push_back(c);
  }

  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);

  // Our channel: heartbeats, status requests, and our own 20 ms tick.
  name_attach_t* att = name_attach(nullptr, ipc::kSupervisorName, 0);
  if (!att) {
    std::perror("sg-supervisor: name_attach");
    return 1;
  }
  const int self_coid = ConnectAttach(0, 0, att->chid, _NTO_SIDE_CHANNEL, 0);
  sigevent ev{};
  SIGEV_PULSE_INIT(&ev, self_coid, ipc::kHeartbeatPrio, ipc::kPulseTick, 0);
  timer_t timer{};
  if (self_coid < 0 || timer_create(CLOCK_MONOTONIC, &ev, &timer) != 0) {
    std::perror("sg-supervisor: tick timer");
    return 1;
  }
  itimerspec its{};
  its.it_value.tv_nsec = kTickMs * 1000 * 1000;
  its.it_interval.tv_nsec = kTickMs * 1000 * 1000;
  timer_settime(timer, 0, &its, nullptr);

  {
    const unsigned keep[] = {PROCMGR_AID_SPAWN, PROCMGR_AID_WAIT, PROCMGR_AID_SIGNAL, PROCMGR_AID_PUBLIC_CHANNEL};
    std::string err;
    priv::RunAs stay_root;  // services drop themselves; see the header comment
    if (!priv::drop_privileges(stay_root, keep, sizeof keep / sizeof keep[0], err)) {
      std::fprintf(stderr, "sg-supervisor: %s\n", err.c_str());
      return 1;
    }
    priv::log_privileges("sg-supervisor", stay_root, "spawn, wait, signal, public_channel");
  }

  for (auto& c : g_children) start(c);

  union {
    ipc::Header hdr;
    _pulse pulse;
    char raw[64];
  } msg;
  static ipc::SupervisorStatusReply status;
  while (!g_stop) {
    const rcvid_t rcvid = MsgReceive(att->chid, &msg, sizeof msg, nullptr);
    if (rcvid == -1) {
      if (errno == EINTR) continue;
      std::perror("sg-supervisor: MsgReceive");
      break;
    }
    if (rcvid == 0) {
      switch (msg.pulse.code) {
        case ipc::kPulseHeartbeat:
          for (auto& c : g_children)
            if (c.heartbeat && c.pid > 0) {
              c.last_beat_ms = now_ms();
              if (!c.beating) note_recovered(c, c.last_beat_ms, "first control cycle");
              c.beating = true;
            }
          break;
        case ipc::kPulseTick:
          reap();
          check_heartbeats();
          restart_due();
          break;
        case _PULSE_CODE_DISCONNECT:
          ConnectDetach(msg.pulse.scoid);
          break;
        default:
          break;
      }
      continue;
    }
    if (msg.hdr.type == _IO_CONNECT) {  // name_open() from a client
      MsgReply(rcvid, EOK, nullptr, 0);
      continue;
    }
    if (msg.hdr.type == static_cast<std::uint16_t>(ipc::MsgType::GetSupervisorStatus)) {
      fill_status(status);
      MsgReply(rcvid, EOK, &status, sizeof status);
      continue;
    }
    MsgError(rcvid, ENOSYS);
  }
  log_line("stopping");
  stop_all();
  timer_delete(timer);
  name_detach(att, 0);
  return 0;
}
