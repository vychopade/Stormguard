// SPDX-License-Identifier: Apache-2.0
// sg-controld: StormGuard real-time control process for QNX 8.0.
//
// Threads (priorities are defaults; all configurable for the scheduling
// experiments in benchmarks/):
//
//   rx       SCHED_FIFO 42  blocking read() on the MCU UART, decodes frames,
//                           timestamps them, hands them to the core.
//   control  SCHED_FIFO 40  released every 20 ms by a timer pulse
//                           (timer_create + SIGEV_PULSE on a private channel),
//                           runs one ControlCore cycle, writes the command.
//   server   inherits       name_attach("stormguard/control") server; answers
//                           snapshot/event/command messages. QNX runs it at the
//                           priority of the client that sent each message.
//   rwu      SCHED_OTHER    (--vehicle) TCP listener for Roadside Weather Unit
//                           frames forwarded by the laptop bridge. Weather is
//                           advisory: this thread is below every control thread
//                           and a silent or missing RWU only makes the envelope
//                           more conservative.
//   recorder SCHED_OTHER    drains SPSC rings of raw link bytes and RWU frames
//                           to disk.
//
// The ControlCore is shared under a priority-inheritance mutex; critical
// sections are a few microseconds (frame ingest, one control cycle, snapshot
// copy).
//
// Least privilege: with --run-as, sg-controld opens the UART, the RWU socket
// and its supervisor connection as root, then keeps only the procmgr
// abilities it needs (public_channel for name_attach; connection for the
// heartbeat to a root supervisor; priority/trace only when asked for), denies
// and locks the rest, and switches to an unprivileged uid before any thread
// starts (qnx/common/privilege.hpp).
//
// Heartbeat: with --heartbeat, the control thread sends sg-supervisor one
// pulse per completed cycle, so a hung loop (not just a dead process) is
// detected and restarted while the car Pico's own watchdog stops the wheels.
//
// Built with QNX SDP 8.0 and run in an x86_64 QNX VM (2026-12-04); not yet
// run on a Pi. See PLAN.md.

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <netinet/in.h>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/socket.h>
#include <sys/trace.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <vector>

#include "../common/affinity.hpp"
#include "../common/privilege.hpp"
#include "../common/sg_ipc.hpp"
#include "../common/spsc_ring.hpp"
#include "recorder.hpp"
#include "stormguard/hw_calibration.hpp"
#include "stormguard/telemetry.hpp"
#include "stormguard/timer_phase.hpp"

using namespace sg;

namespace {

// ------------------------------------------------------------------ options

struct Options {
  std::string device = "/dev/ser1";
  int baud = 115200;
  int control_prio = 40;
  int rx_prio = 42;
  int control_policy = SCHED_FIFO;
  int period_ms = 20;
  std::string record_path;
  std::string cycle_csv;
  bool trace = false;
  float demand_rpm = 0.0f;
  bool vehicle = false;  // car profile: guidance, two wheels, RWU input
  bool simcar = false;   // --simcar: the link is sg-simlink, so telemetry says "simcar", not "hardware"
  bool stand = false;    // --stand: wheels off the ground, line taken as centred (VehicleConfig::stand_test)
  int rwu_port = 7601;   // TCP port for forwarded RWU frames (0 = off)
  bool heartbeat = false;  // pulse sg-supervisor once per control cycle
  int cpu = -1;            // --cpu N: pin the rx and control threads to CPU N (-1: no pinning)
  sg::priv::RunAs run_as;  // drop to this uid/gid after setup
};

int parse_policy(const char* s) {
  if (std::strcmp(s, "fifo") == 0) return SCHED_FIFO;
  if (std::strcmp(s, "rr") == 0) return SCHED_RR;
  if (std::strcmp(s, "other") == 0) return SCHED_OTHER;
  return -1;
}
const char* policy_name(int p) {
  return p == SCHED_FIFO ? "fifo" : p == SCHED_RR ? "rr" : p == SCHED_OTHER ? "other" : "?";
}

void usage() {
  std::fprintf(stderr,
               "usage: sg-controld [-d /dev/ser1] [-b 115200] [--prio 40] [--rx-prio 42]\n"
               "                   [--policy fifo|rr|other] [--period-ms 20] [--demand RPM]\n"
               "                   [--record run.sglog] [--cycle-csv cycles.csv] [--trace]\n"
               "                   [--vehicle] [--stand] [--simcar] [--rwu-port 7601] [--heartbeat]\n"
               "                   [--run-as UID[:GID]] [--cpu N]\n"
               "  car calibration (docs/hardware/COMPONENT_TESTING.md):\n"
               "                   [--line-white L,C,R] [--line-black L,C,R] [--wheel-mm D]\n"
               "                   [--track-mm W] [--wet-raw DRY,FILM] [--envelope predictive|reactive]\n");
}

// ------------------------------------------------------------------ time

// CPU time consumed by the calling thread / the whole process (POSIX CPU-time
// clocks, supported by QNX). -1 if the clock is unavailable. The accuracy
// depends on the kernel's CPU-time accounting; exec_us (wall clock, same
// cycle) is the cross-check.
std::int64_t thread_cpu_ns() {
  timespec ts{};
  if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0) return -1;
  return static_cast<std::int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}
std::int64_t process_cpu_ns() {
  timespec ts{};
  if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) != 0) return -1;
  return static_cast<std::int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

Micros now_us() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<Micros>(ts.tv_sec) * 1000000 + ts.tv_nsec / 1000;
}
std::int64_t now_ns() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<std::int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

// ------------------------------------------------------------------ state

struct Shared {
  CoreConfig cfg;
  std::unique_ptr<ControlCore> core;
  pthread_mutex_t mtx;
  proto::StreamDecoder decoder;
  int fd = -1;
  std::atomic<bool> stop{false};
  // software fault injection (operator-triggered, logged as such)
  std::atomic<std::int64_t> drop_rx_until_us{0};
  std::atomic<std::int64_t> drop_rwu_until_us{0};  // injected stale weather (RWU frames ignored)
  // recording
  SpscRing<std::uint8_t, 1 << 16> rec_ring;
  std::atomic<std::uint64_t> rec_overflow{0};
  SpscRing<std::uint8_t, 1 << 14> rwu_ring;  // encoded RWU frames for the recorder
  SpscRing<std::uint8_t, 1 << 14> cmd_ring;  // operator commands (server thread) for the recorder
  int rwu_listen_fd = -1;
  // per-cycle log for benchmarks (preallocated; written on exit)
  std::vector<ipc::CycleRecord> cycles;
  std::atomic<std::size_t> cycle_count{0};
  std::atomic<std::uint64_t> stale_pulses{0};  // timer pulses for slots already skipped
  int hb_coid = -1;                              // to sg-supervisor (--heartbeat)
  std::atomic<std::uint64_t> hb_count{0};
  Options opt;
};

Shared* g = nullptr;

class Lock {
 public:
  explicit Lock(pthread_mutex_t& m) : m_(m) { pthread_mutex_lock(&m_); }
  ~Lock() { pthread_mutex_unlock(&m_); }
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;
 private:
  pthread_mutex_t& m_;
};

bool set_self_sched(int policy, int prio) {
  sched_param sp{};
  sp.sched_priority = prio;
  const int rc = pthread_setschedparam(pthread_self(), policy, &sp);
  if (rc != 0) {
    std::fprintf(stderr, "sg-controld: pthread_setschedparam(%s,%d): %s\n", policy_name(policy), prio,
                 std::strerror(rc));
    return false;
  }
  return true;
}

// --cpu N: pin the calling thread to one CPU (qnx/common/affinity.hpp).
void pin_if_asked(const char* who) {
  if (g->opt.cpu < 0) return;
  const int rc = affinity::pin_self(g->opt.cpu);
  if (rc != 0)
    std::fprintf(stderr, "sg-controld: %s: pinning to CPU %d failed: %s (running unpinned)\n", who, g->opt.cpu,
                 std::strerror(rc));
}

// ------------------------------------------------------------------ serial

// QNX 8.0 <termios.h> stops at B115200 (and B76800), but a QNX speed_t is the
// baud rate itself, so higher rates are passed as plain numbers.
speed_t baud_const(int b) {
  switch (b) {
    case 115200: return B115200;
    case 230400: return static_cast<speed_t>(230400);
    case 460800: return static_cast<speed_t>(460800);
    default: return B115200;
  }
}

int open_serial(const std::string& dev, int baud) {
  const int fd = open(dev.c_str(), O_RDWR | O_NOCTTY);
  if (fd < 0) return -1;
  termios t{};
  if (tcgetattr(fd, &t) != 0) {
    close(fd);
    return -1;
  }
  cfmakeraw(&t);
  t.c_cflag |= (CLOCAL | CREAD);
  t.c_cflag &= ~(CSTOPB | PARENB | IHFLOW | OHFLOW);  // 8N1, no hardware flow control
  t.c_cc[VMIN] = 1;
  t.c_cc[VTIME] = 0;
  cfsetispeed(&t, baud_const(baud));
  cfsetospeed(&t, baud_const(baud));
  if (tcsetattr(fd, TCSANOW, &t) != 0) {
    close(fd);
    return -1;
  }
  tcflush(fd, TCIOFLUSH);
  return fd;
}

// ------------------------------------------------------------------ threads

void* rx_thread(void*) {
  set_self_sched(SCHED_FIFO, g->opt.rx_prio);
  pthread_setname_np(pthread_self(), "sg-rx");
  pin_if_asked("rx");
  std::uint8_t buf[128];
  while (!g->stop.load(std::memory_order_relaxed)) {
    const ssize_t n = read(g->fd, buf, sizeof buf);
    if (n <= 0) {
      if (n < 0 && errno == EINTR) continue;
      continue;
    }
    const Micros t = now_us();
    if (t < g->drop_rx_until_us.load(std::memory_order_relaxed)) continue;  // injected link loss
    if (!g->opt.record_path.empty()) {
      // Record timestamp + bytes without blocking; overflow is counted.
      if (!g->rec_ring.push_block(reinterpret_cast<const std::uint8_t*>(&t), sizeof t,
                                  static_cast<std::uint8_t>(n), buf)) {
        g->rec_overflow.fetch_add(1, std::memory_order_relaxed);
      }
    }
    Lock l(g->mtx);
    for (ssize_t i = 0; i < n; ++i) {
      proto::Decoded d;
      if (g->decoder.push(buf[i], d) && d.type == proto::MsgType::Sensor) {
        g->core->on_sensor_frame(d.sensor, t);
      }
    }
    g->core->on_decode_stats(g->decoder.stats());
  }
  return nullptr;
}

void* control_thread(void*) {
  set_self_sched(g->opt.control_policy, g->opt.control_prio);
  pthread_setname_np(pthread_self(), "sg-control");
  pin_if_asked("control");

  // Private channel that only receives our timer pulses.
  const int chid = ChannelCreate(_NTO_CHF_PRIVATE);
  const int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
  if (chid < 0 || coid < 0) {
    std::perror("sg-controld: channel");
    g->stop = true;
    return nullptr;
  }
  sigevent ev{};
  SIGEV_PULSE_INIT(&ev, coid, static_cast<short>(g->opt.control_prio), ipc::kPulseTimer, 0);
  timer_t timer{};
  if (timer_create(CLOCK_MONOTONIC, &ev, &timer) != 0) {
    std::perror("sg-controld: timer_create");
    g->stop = true;
    return nullptr;
  }
  const std::int64_t period_ns = static_cast<std::int64_t>(g->opt.period_ms) * 1000000LL;
  // Absolute, aligned start so release times form an exact grid.
  const auto arm = [&](std::int64_t first_ns) {
    itimerspec its{};
    its.it_value.tv_sec = first_ns / 1000000000LL;
    its.it_value.tv_nsec = first_ns % 1000000000LL;
    its.it_interval.tv_sec = period_ns / 1000000000LL;
    its.it_interval.tv_nsec = period_ns % 1000000000LL;
    return timer_settime(timer, TIMER_ABSTIME, &its, nullptr) == 0;
  };
  const std::int64_t first = next_grid_release(now_ns(), period_ns);
  arm(first);
  // Re-arms the timer if its pulses settle at a constant offset behind the
  // grid (see timer_phase.hpp; seen once in a QNX VM after a host stall).
  TimerPhaseGuard phase(period_ns, static_cast<std::int64_t>(g->cfg.control_deadline) * 1000,
                        g->cfg.timer_rephase_cycles);

  std::int64_t release = first;
  std::int64_t cpu_window_ns = now_ns(), proc_cpu_prev = process_cpu_ns();
  std::uint8_t out[proto::kMaxEncoded + 1];
  while (!g->stop.load(std::memory_order_relaxed)) {
    _pulse pulse{};
    if (MsgReceivePulse(chid, &pulse, sizeof pulse, nullptr) < 0) continue;
    if (pulse.code == ipc::kPulseStop) break;
    if (pulse.code != ipc::kPulseTimer) continue;

    const std::int64_t wake_ns = now_ns();
    // A pulse that arrives before its release time belongs to a slot that was
    // already skipped: after a stall, the timer's queued pulses are delivered
    // back to back. Running a cycle for each would burst stale commands and
    // push `release` ahead of real time (negative wake latency, first seen in
    // a QNX VM under CPU starvation). Drop them and count them.
    if (wake_ns < release) {
      g->stale_pulses.fetch_add(1, std::memory_order_relaxed);
      continue;
    }
    // If we overran by whole periods, skip to the current slot. Each skipped
    // slot produced no command, so it is reported as a deadline miss.
    std::uint64_t skipped = 0;
    while (wake_ns - release >= period_ns) {
      release += period_ns;
      ++skipped;
    }
    const std::int64_t cpu0 = thread_cpu_ns();
    if (g->opt.trace) TraceEvent(_NTO_TRACE_INSERTUSRSTREVENT, 100, "cycle-start");

    proto::CommandFrame cmd;
    std::int64_t decided_ns;
    {
      Lock l(g->mtx);
      cmd = g->core->tick(wake_ns / 1000);
      decided_ns = now_ns();
    }
    const std::size_t len = proto::encode_command(cmd, out, sizeof out);
    // write() is a message to the serial driver; QNX runs the driver's handling
    // at our priority, so transmission is not delayed by lower-priority work.
    const ssize_t w = write(g->fd, out, len);
    const std::int64_t sent_ns = now_ns();
    const std::int64_t cpu1 = thread_cpu_ns();
    {
      Lock l(g->mtx);
      g->core->note_sent(cmd.seq, sent_ns / 1000);
      CycleTiming ct{release / 1000, wake_ns / 1000, decided_ns / 1000, sent_ns / 1000};
      ct.cpu = (cpu0 >= 0 && cpu1 >= cpu0) ? (cpu1 - cpu0) / 1000 : -1;
      g->core->record_timing(ct);
      if (skipped) g->core->note_skipped_slots(skipped);
      // Process CPU (all threads of sg-controld), once a second.
      if (sent_ns - cpu_window_ns >= 1000000000LL) {
        const std::int64_t p = process_cpu_ns();
        if (p >= 0 && proc_cpu_prev >= 0)
          g->core->set_process_cpu(static_cast<float>(100.0 * static_cast<double>(p - proc_cpu_prev) /
                                                      static_cast<double>(sent_ns - cpu_window_ns)));
        proc_cpu_prev = p;
        cpu_window_ns = sent_ns;
      }
    }
    if (g->opt.trace) TraceEvent(_NTO_TRACE_INSERTUSRSTREVENT, 101, "cycle-end");
    // Proof of life for sg-supervisor, sent only after a complete cycle. A
    // pulse never blocks the sender; kHeartbeatPrio keeps the supervisor's
    // handling of it below every control thread.
    if (g->hb_coid >= 0) {
      const std::uint64_t c = g->hb_count.fetch_add(1, std::memory_order_relaxed);
      MsgSendPulse(g->hb_coid, ipc::kHeartbeatPrio, ipc::kPulseHeartbeat, static_cast<int>(c & 0x7fffffff));
    }

    const std::size_t i = g->cycle_count.load(std::memory_order_relaxed);
    if (i < g->cycles.size()) {
      auto& r = g->cycles[i];
      r.release_ns = release;
      r.wake_latency_ns = static_cast<std::int32_t>(wake_ns - release);
      r.exec_ns = static_cast<std::int32_t>(decided_ns - wake_ns);
      r.tx_ns = static_cast<std::int32_t>(sent_ns - decided_ns);
      r.mode = cmd.mode;
      r.deadline_miss = (sent_ns - release) > g->cfg.control_deadline * 1000 ? 1 : 0;
      g->cycle_count.store(i + 1, std::memory_order_release);
    }
    (void)w;
    release += period_ns;
    if (phase.update(wake_ns - (release - period_ns))) {
      // Fresh absolute grid. A pulse already queued by the old phase arrives
      // before the new release and is dropped as stale above.
      const std::int64_t next = next_grid_release(now_ns(), period_ns);
      if (arm(next)) {
        release = next;
        Lock l(g->mtx);
        g->core->note_timer_rephase();
      }
    }
  }
  timer_delete(timer);
  return nullptr;
}

// Roadside Weather Unit frames arrive over TCP from the laptop bridge
// (dashboard/bridge), framed exactly as on the UART (COBS + CRC-16, 0x00
// delimited). One client at a time; a new connection replaces nothing until
// the previous one closes. Frames without kF2Rwu are ignored.
void* rwu_thread(void*) {
  pthread_setname_np(pthread_self(), "sg-rwu");
  // QNX reserves priority 0 for the idle thread (EINVAL); 10 is the default
  // for ordinary processes and well below rx (42) and control (40).
  set_self_sched(SCHED_OTHER, 10);
  const int lfd = g->rwu_listen_fd;
  std::uint8_t buf[256];
  while (!g->stop.load(std::memory_order_relaxed)) {
    const int cfd = accept(lfd, nullptr, nullptr);
    if (cfd < 0) {
      if (errno == EINTR) continue;
      if (g->stop.load()) break;
      usleep(100000);
      continue;
    }
    {
      Lock l(g->mtx);
      g->core->events().push(now_us(), EventSeverity::Info, "rwu_connected",
                             "Roadside Weather Unit bridge connected");
    }
    proto::StreamDecoder dec;
    while (!g->stop.load(std::memory_order_relaxed)) {
      const ssize_t n = read(cfd, buf, sizeof buf);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) break;
      const Micros t = now_us();
      for (ssize_t i = 0; i < n; ++i) {
        proto::Decoded d;
        if (!dec.push(buf[i], d) || d.type != proto::MsgType::Sensor) continue;
        if ((d.sensor.flags2 & proto::kF2Rwu) == 0) continue;
        // Injected stale weather: drop before recording, so a replay sees
        // exactly what the controller saw.
        if (t < g->drop_rwu_until_us.load(std::memory_order_relaxed)) continue;
        if (!g->opt.record_path.empty()) {
          std::uint8_t enc[proto::kMaxEncoded + 1];
          const std::size_t len = proto::encode_sensor(d.sensor, enc, sizeof enc);
          if (len > 1 && len - 1 <= 255 &&
              !g->rwu_ring.push_block(reinterpret_cast<const std::uint8_t*>(&t), sizeof t,
                                      static_cast<std::uint8_t>(len - 1), enc)) {
            g->rec_overflow.fetch_add(1, std::memory_order_relaxed);
          }
        }
        Lock l(g->mtx);
        g->core->on_rwu_frame(d.sensor, t);
      }
    }
    close(cfd);
    Lock l(g->mtx);
    g->core->events().push(now_us(), EventSeverity::Warning, "rwu_disconnected",
                           "Roadside Weather Unit bridge disconnected");
  }
  return nullptr;
}

int open_rwu_listener(int port) {
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  const int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(static_cast<std::uint16_t>(port));
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(fd, 1) != 0) {
    close(fd);
    return -1;
  }
  return fd;
}

// Commands that change the controller's decisions are recorded with the
// time they were applied, so sg-replay reproduces a hardware run exactly.
void record_command(Micros t, const char* json) {
  if (g->opt.record_path.empty()) return;
  const std::size_t n = std::strlen(json);
  if (n == 0 || n > 255 ||
      !g->cmd_ring.push_block(reinterpret_cast<const std::uint8_t*>(&t), sizeof t, static_cast<std::uint8_t>(n),
                              reinterpret_cast<const std::uint8_t*>(json)))
    g->rec_overflow.fetch_add(1, std::memory_order_relaxed);
}

std::string handle_command(const char* json) {
  auto j = parse_flat_json(json);
  if (!j) return "malformed json";
  const std::string c = json_string(*j, "cmd");
  Lock l(g->mtx);
  const Micros t = now_us();
  // Operator commands: arm, disarm/stop, drive_mode, manual. The core
  // enforces every rule (arming preconditions, dead-man, latch); this
  // process only forwards them. Bounded work under the lock.
  std::string err;
  if (apply_operator_command(*g->core, *j, t, err)) {
    record_command(t, json);
    return err;
  }
  if (c == "set_demand" || c == "forecast") record_command(t, json);
  if (c == "set_demand") {
    g->core->set_demand_rpm(static_cast<float>(json_number(*j, "rpm", 0)));
  } else if (c == "forecast") {
    g->core->on_forecast(forecast_from_json(*j, now_us()));
  } else if (c == "reset_timing") {
    g->core->reset_timing();
  } else if (c == "inject_link_drop") {
    // Software-injected fault: ignore received bytes for duration_ms. Logged as
    // injected so it is never confused with a real failure.
    const double ms = json_number(*j, "duration_ms", 1000);
    g->drop_rx_until_us = now_us() + static_cast<Micros>(ms * 1000);
    g->core->events().push(now_us(), EventSeverity::Warning, "fault_injected",
                           "Operator-injected link drop for %.0f ms", ms);
  } else if (c == "inject_rwu_drop") {
    // Software-injected stale weather: ignore Roadside Weather Unit frames for
    // duration_ms. The envelope must turn conservative once the data ages
    // past 2 s; control itself never waits for weather.
    double ms = json_number(*j, "duration_ms", 5000);
    if (!(ms >= 0.0)) ms = 0.0;
    if (ms > 60000.0) ms = 60000.0;
    g->drop_rwu_until_us = now_us() + static_cast<Micros>(ms * 1000);
    g->core->events().push(now_us(), EventSeverity::Warning, "fault_injected",
                           "Operator-injected weather drop for %.0f ms", ms);
  } else {
    return "unknown command";
  }
  return "";
}

// Permission boundary on the control channel. "stormguard/control" is a
// public name, so any local process can connect and read snapshots (that is
// what sg-telemetryd, sg-devd and sg-ipcbench do). Commands change what the
// car does, so once sg-controld runs as a service uid (--run-as), the kernel's
// record of each client's credentials decides: only root and the service uid
// may send them. Without --run-as (development, the VM benchmark) every
// client may. Fail closed: if the credentials cannot be read, the command is
// refused.
uid_t euid_of(const _cred_info& c) { return c.euid; }
[[maybe_unused]] uid_t euid_of(const _cred_info* c) { return c ? c->euid : static_cast<uid_t>(-1); }

bool command_allowed(int scoid, uid_t& who) {
  who = static_cast<uid_t>(-1);
  if (!g->opt.run_as.enabled) return true;
  _client_info ci{};
  if (ConnectClientInfo(scoid, &ci, 0) == -1) return false;
  who = euid_of(ci.cred);
  return who == 0 || who == g->opt.run_as.uid;
}

void* server_thread(void*) {
  pthread_setname_np(pthread_self(), "sg-server");
  name_attach_t* att = name_attach(nullptr, ipc::kServiceName, 0);
  if (!att) {
    std::perror("sg-controld: name_attach");
    return nullptr;
  }
  union {
    ipc::Header hdr;
    ipc::GetEventsRequest events;
    ipc::CommandRequest command;
    _pulse pulse;
  } msg;
  static ipc::GetSnapshotReply snap_reply;  // large: keep off the stack
  static ipc::GetEventsReply ev_reply;
  while (!g->stop.load(std::memory_order_relaxed)) {
    _msg_info info{};
    const rcvid_t rcvid = MsgReceive(att->chid, &msg, sizeof msg, &info);
    if (rcvid < 0) continue;
    if (rcvid == 0) {  // pulse (e.g. client disconnect)
      if (msg.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(msg.pulse.scoid);
      continue;
    }
    if (msg.hdr.type == _IO_CONNECT) {  // name_open() handshake
      MsgReply(rcvid, EOK, nullptr, 0);
      continue;
    }
    switch (static_cast<ipc::MsgType>(msg.hdr.type)) {
      case ipc::MsgType::Ping:  // no lock, no core access: measures the kernel path only
        MsgReply(rcvid, EOK, nullptr, 0);
        break;
      case ipc::MsgType::GetSnapshot: {
        {
          Lock l(g->mtx);
          g->core->fill_snapshot(snap_reply.snapshot);
        }
        snap_reply.status = 0;
        MsgReply(rcvid, EOK, &snap_reply, sizeof snap_reply);
        break;
      }
      case ipc::MsgType::GetEvents: {
        ev_reply = ipc::GetEventsReply{};
        {
          Lock l(g->mtx);
          const EventLog& log = g->core->events();
          std::uint64_t seq = msg.events.from_seq;
          if (log.next_seq() > EventLog::kCapacity && seq < log.next_seq() - EventLog::kCapacity)
            seq = log.next_seq() - EventLog::kCapacity;
          ev_reply.first_seq = seq;
          while (seq < log.next_seq() && ev_reply.count < ipc::kMaxEventsPerReply) {
            if (const Event* e = log.get(seq)) ev_reply.events[ev_reply.count++] = *e;
            ++seq;
          }
          ev_reply.next_seq = seq;
        }
        MsgReply(rcvid, EOK, &ev_reply, sizeof ev_reply);
        break;
      }
      case ipc::MsgType::Command: {
        msg.command.json[sizeof msg.command.json - 1] = '\0';
        ipc::CommandReply r{};
        uid_t who;
        if (!command_allowed(info.scoid, who)) {
          r.status = EPERM;
          std::snprintf(r.error, sizeof r.error, "command refused: uid %d may only read", static_cast<int>(who));
          {
            Lock l(g->mtx);
            g->core->events().push(now_us(), EventSeverity::Warning, "cmd_refused",
                                   "Command from uid %d refused (only root or the service uid)", static_cast<int>(who));
          }
          MsgReply(rcvid, EOK, &r, sizeof r);
          break;
        }
        const std::string err = handle_command(msg.command.json);
        r.status = err.empty() ? 0 : EINVAL;
        std::snprintf(r.error, sizeof r.error, "%s", err.c_str());
        MsgReply(rcvid, EOK, &r, sizeof r);
        break;
      }
      default:
        MsgError(rcvid, ENOSYS);
    }
  }
  name_detach(att, 0);
  return nullptr;
}

void* recorder_thread(void*) {
  pthread_setname_np(pthread_self(), "sg-recorder");
  rt::Recorder rec;
  std::string err;
  if (!rec.open(g->opt.record_path, "hardware", "sg-controld", err, g->opt.vehicle ? "vehicle" : "bench")) {
    std::fprintf(stderr, "sg-controld: record: %s\n", err.c_str());
    return nullptr;
  }
  std::uint8_t ts[sizeof(Micros)];
  std::uint8_t data[256];
  std::uint8_t n = 0;
  static const char* hex = "0123456789abcdef";
  while (!g->stop.load(std::memory_order_relaxed)) {
    bool any = false;
    if (g->rec_ring.pop_block(ts, sizeof ts, n, data)) {
      Micros t;
      std::memcpy(&t, ts, sizeof t);
      rec.rx(t, data, n);
      any = true;
    }
    if (g->rwu_ring.pop_block(ts, sizeof ts, n, data)) {
      // Same line format as sg-sim, so sg-replay reproduces RWU input.
      Micros t;
      std::memcpy(&t, ts, sizeof t);
      std::string line = "{\"cmd\":\"rwu\",\"hex\":\"";
      for (std::uint8_t i = 0; i < n; ++i) {
        line += hex[data[i] >> 4];
        line += hex[data[i] & 15];
      }
      rec.command(t, line + "\"}");
      any = true;
    }
    if (g->cmd_ring.pop_block(ts, sizeof ts, n, data)) {
      Micros t;
      std::memcpy(&t, ts, sizeof t);
      rec.command(t, std::string(reinterpret_cast<const char*>(data), n));
      any = true;
    }
    if (!any) usleep(5000);
  }
  return nullptr;
}

void on_signal(int) {
  if (g) g->stop = true;
}

void write_cycle_csv() {
  if (g->opt.cycle_csv.empty()) return;
  FILE* f = std::fopen(g->opt.cycle_csv.c_str(), "w");
  if (!f) return;
  std::fprintf(f, "release_ns,wake_latency_ns,exec_ns,tx_ns,mode,deadline_miss\n");
  const std::size_t n = g->cycle_count.load(std::memory_order_acquire);
  for (std::size_t i = 0; i < n; ++i) {
    const auto& r = g->cycles[i];
    std::fprintf(f, "%lld,%d,%d,%d,%s,%d\n", static_cast<long long>(r.release_ns), r.wake_latency_ns,
                 r.exec_ns, r.tx_ns, mode_name(static_cast<Mode>(r.mode)), r.deadline_miss);
  }
  std::fclose(f);
  std::fprintf(stderr, "sg-controld: wrote %zu cycles to %s (%llu stale timer pulses dropped)\n", n,
               g->opt.cycle_csv.c_str(),
               static_cast<unsigned long long>(g->stale_pulses.load(std::memory_order_relaxed)));
}

}  // namespace

int main(int argc, char** argv) {
  // The supervised processes share one log; line-buffer stderr so each line
  // reaches it in one write instead of interleaving character by character.
  std::setvbuf(stderr, nullptr, _IOLBF, BUFSIZ);
  static Shared shared;
  g = &shared;
  Options& o = shared.opt;
  CoreConfig calib;  // calibration options collect here, applied after the profile
  bool calibrated = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if ((a == "-d" || a == "--device") && more) o.device = argv[++i];
    else if ((a == "-b" || a == "--baud") && more) o.baud = std::atoi(argv[++i]);
    else if (a == "--prio" && more) o.control_prio = std::atoi(argv[++i]);
    else if (a == "--rx-prio" && more) o.rx_prio = std::atoi(argv[++i]);
    else if (a == "--policy" && more) o.control_policy = parse_policy(argv[++i]);
    else if (a == "--period-ms" && more) o.period_ms = std::atoi(argv[++i]);
    else if (a == "--record" && more) o.record_path = argv[++i];
    else if (a == "--cycle-csv" && more) o.cycle_csv = argv[++i];
    else if (a == "--demand" && more) o.demand_rpm = static_cast<float>(std::atof(argv[++i]));
    else if (a == "--trace") o.trace = true;
    else if (a == "--vehicle") o.vehicle = true;
    else if (a == "--stand") o.stand = true;
    else if (a == "--simcar") o.simcar = true;
    else if (a == "--rwu-port" && more) o.rwu_port = std::atoi(argv[++i]);
    else if (a == "--heartbeat") o.heartbeat = true;
    else if (a == "--cpu" && more) {
      o.cpu = affinity::parse_cpu(argv[++i]);
      if (o.cpu < 0) { usage(); return 2; }
    }
    else if (a == "--run-as" && more) {
      if (!priv::parse_run_as(argv[++i], o.run_as)) { usage(); return 2; }
    }
    else {
      const CalibrationResult c = more ? apply_calibration_option(calib, a.c_str(), argv[i + 1])
                                       : CalibrationResult::NotMine;
      if (c == CalibrationResult::NotMine) { usage(); return 2; }
      if (c == CalibrationResult::BadValue) {
        std::fprintf(stderr, "sg-controld: bad value for %s: %s\n", a.c_str(), argv[i + 1]);
        return 2;
      }
      calibrated = true;
      ++i;
    }
  }
  if (o.control_policy < 0 || o.period_ms <= 0) {
    usage();
    return 2;
  }

  if (o.vehicle) apply_vehicle_profile(shared.cfg);
  if (o.stand) {
    if (!o.vehicle) {
      std::fprintf(stderr, "sg-controld: --stand needs --vehicle\n");
      return 2;
    }
    shared.cfg.vehicle.stand_test = true;
    std::fprintf(stderr, "sg-controld: STAND TEST: line taken as centred, AUTO drives straight. Wheels off the ground only.\n");
  }
  if (calibrated) {
    if (!line_calibration_usable(calib.vehicle.line)) {
      std::fprintf(stderr, "sg-controld: line white/black must differ by >= 200 counts on every channel\n");
      return 2;
    }
    shared.cfg.vehicle.line = calib.vehicle.line;
    shared.cfg.vehicle.wheel_diameter_m = calib.vehicle.wheel_diameter_m;
    shared.cfg.vehicle.track_width_m = calib.vehicle.track_width_m;
    shared.cfg.wet = calib.wet;
    shared.cfg.envelope.reactive_baseline = calib.envelope.reactive_baseline;
    const auto& l = shared.cfg.vehicle.line;
    std::fprintf(stderr,
                 "sg-controld: calibration white %.0f,%.0f,%.0f black %.0f,%.0f,%.0f wheel %.1f mm track %.1f mm "
                 "wet %.0f..%.0f envelope %s\n",
                 static_cast<double>(l.white[0]), static_cast<double>(l.white[1]), static_cast<double>(l.white[2]),
                 static_cast<double>(l.black[0]), static_cast<double>(l.black[1]), static_cast<double>(l.black[2]),
                 static_cast<double>(shared.cfg.vehicle.wheel_diameter_m * 1000.0f),
                 static_cast<double>(shared.cfg.vehicle.track_width_m * 1000.0f),
                 static_cast<double>(shared.cfg.wet.dry_raw), static_cast<double>(shared.cfg.wet.wet_raw),
                 shared.cfg.envelope.reactive_baseline ? "reactive" : "predictive");
  }
  shared.cfg.control_period = from_ms(o.period_ms);
  shared.core = std::make_unique<ControlCore>(shared.cfg, o.simcar ? DataSource::SimulatedCar : DataSource::Hardware);
  shared.core->set_timing_measured(true);
  // --demand is the AUTO cruise speed. It never moves the car by itself:
  // the controller starts STOPPED and disarmed (operator.hpp), also after a
  // restart by sg-supervisor.
  shared.core->set_demand_rpm(o.demand_rpm);
  shared.cycles.resize(o.cycle_csv.empty() ? 0 : 200000);  // ~66 min at 50 Hz

  pthread_mutexattr_t ma;
  pthread_mutexattr_init(&ma);
  pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);  // QNX default; explicit for clarity
  pthread_mutex_init(&shared.mtx, &ma);

  shared.fd = open_serial(o.device, o.baud);
  if (shared.fd < 0) {
    std::fprintf(stderr, "sg-controld: cannot open %s: %s\n", o.device.c_str(), std::strerror(errno));
    return 1;
  }
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);

  std::fprintf(stderr, "sg-controld: %s @%d, control %s/%d every %d ms, rx fifo/%d, cpu %s\n", o.device.c_str(),
               o.baud, policy_name(o.control_policy), o.control_prio, o.period_ms, o.rx_prio,
               o.cpu < 0 ? "any" : std::to_string(o.cpu).c_str());

  if (o.vehicle && o.rwu_port > 0) {
    shared.rwu_listen_fd = open_rwu_listener(o.rwu_port);
    if (shared.rwu_listen_fd < 0) {
      // Not fatal: without RWU data the envelope stays conservative.
      std::fprintf(stderr, "sg-controld: RWU listener on :%d failed: %s (continuing)\n", o.rwu_port,
                   std::strerror(errno));
    }
  }
  if (o.heartbeat) {
    shared.hb_coid = name_open(ipc::kSupervisorName, 0);
    if (shared.hb_coid < 0)
      std::fprintf(stderr, "sg-controld: no supervisor (%s); running without heartbeat\n", std::strerror(errno));
  }
  {
    // Everything privileged is open. Keep only what the threads still need.
    unsigned keep[4];
    std::size_t n = 0;
    std::string kept = "public_channel";
    keep[n++] = PROCMGR_AID_PUBLIC_CHANNEL;  // name_attach in the server thread
    if (shared.hb_coid >= 0) {
      keep[n++] = PROCMGR_AID_CONNECTION;  // pulses to a supervisor with another uid
      kept += ", connection";
    }
    if (o.control_prio > 63 || o.rx_prio > 63) {
      keep[n++] = PROCMGR_AID_PRIORITY;  // above the usual unprivileged maximum (procnto -P)
      kept += ", priority";
    }
    if (o.trace) {
      keep[n++] = PROCMGR_AID_TRACE;
      kept += ", trace";
    }
    std::string err;
    if (!priv::drop_privileges(o.run_as, keep, n, err)) {
      std::fprintf(stderr, "sg-controld: %s\n", err.c_str());
      return 1;
    }
    priv::log_privileges("sg-controld", o.run_as, kept.c_str());
  }

  pthread_t rx, ctl, srv, rec;
  {
    // The start-up cruise demand, so a replay of this recording starts alike.
    char dem[64];
    std::snprintf(dem, sizeof dem, "{\"cmd\":\"set_demand\",\"rpm\":%.3f}", static_cast<double>(o.demand_rpm));
    record_command(now_us(), dem);
  }
  pthread_create(&rx, nullptr, rx_thread, nullptr);
  pthread_create(&ctl, nullptr, control_thread, nullptr);
  pthread_create(&srv, nullptr, server_thread, nullptr);
  const bool recording = !o.record_path.empty();
  if (recording) pthread_create(&rec, nullptr, recorder_thread, nullptr);
  pthread_t rwu{};
  if (shared.rwu_listen_fd >= 0) {
    pthread_create(&rwu, nullptr, rwu_thread, nullptr);
    std::fprintf(stderr, "sg-controld: vehicle profile, RWU frames on tcp :%d\n", o.rwu_port);
  }

  while (!shared.stop.load()) pause();

  // Unblock threads: closing the fd ends read(); detach-on-exit for the rest.
  close(shared.fd);
  if (shared.rwu_listen_fd >= 0) shutdown(shared.rwu_listen_fd, SHUT_RDWR);
  pthread_join(ctl, nullptr);
  write_cycle_csv();
  if (shared.rec_overflow.load()) {
    std::fprintf(stderr, "sg-controld: recorder dropped %llu blocks\n",
                 static_cast<unsigned long long>(shared.rec_overflow.load()));
  }
  (void)rx;
  (void)srv;
  (void)rec;
  (void)rwu;
  return 0;
}
