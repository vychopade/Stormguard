// SPDX-License-Identifier: Apache-2.0
// sg-simlink: the simulated car (SimWorld, with the same McuSafety code as the
// Pico firmware) behind a pseudo-terminal, in real time. sg-controld opens the
// pty's slave side as if it were /dev/ser1, so the real QNX daemon, threads,
// timer pulses and scheduling run unchanged against a simulated vehicle:
//
//   sg-simlink --vehicle --link /tmp/sg-link &        # prints the slave path
//   sg-controld -d "$(cat /tmp/sg-link)" --vehicle --cycle-csv run.csv
//
// With --rwu-to HOST:PORT the simulated Roadside Weather Unit frames are sent
// over TCP to sg-controld's --vehicle RWU listener (default port 7601),
// exactly as the dashboard bridge forwards them from the real RWU.
//
// --prio N runs the link at SCHED_FIFO N. The real car Pico is separate
// hardware that no QNX load can delay, so for timing runs give the link a
// priority above everything under test (e.g. 50 > rx 42 > control 40).
//
// This is a test harness: the physics is simulated, the timing of the QNX
// side is real. It is POSIX only (posix_openpt), for QNX and Linux.
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/socket.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "sim_world.hpp"
#include "stormguard/protocol.hpp"

namespace {

volatile sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

std::int64_t mono_ns() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<std::int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

void usage() {
  std::fprintf(stderr,
               "usage: sg-simlink [--vehicle] [--seed N] [--seconds S] [--link FILE] [--prio N]\n"
               "                  [--rwu-to HOST:PORT] [--set key=value]...\n");
}

int open_pty(std::string& slave) {
  const int fd = posix_openpt(O_RDWR | O_NOCTTY);
  if (fd < 0) return -1;
  if (grantpt(fd) != 0 || unlockpt(fd) != 0) {
    close(fd);
    return -1;
  }
  const char* name = ptsname(fd);
  if (!name) {
    close(fd);
    return -1;
  }
  slave = name;
  termios t{};
  if (tcgetattr(fd, &t) == 0) {  // raw bytes in both directions
    cfmakeraw(&t);
    tcsetattr(fd, TCSANOW, &t);
  }
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  return fd;
}

int connect_tcp(const std::string& hostport) {
  const auto colon = hostport.rfind(':');
  if (colon == std::string::npos) return -1;
  const std::string host = hostport.substr(0, colon);
  const int port = std::atoi(hostport.c_str() + colon + 1);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(static_cast<std::uint16_t>(port));
  if (inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) return -1;
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  if (connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
    close(fd);
    return -1;
  }
  const int one = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  return fd;
}

}  // namespace

int main(int argc, char** argv) {
  bool vehicle = false;
  std::uint64_t seed = 7;
  double seconds = 0;  // 0 = until SIGTERM/SIGINT
  int prio = 0;        // 0 = leave the inherited scheduling alone
  std::string link_file, rwu_to;
  std::vector<std::pair<std::string, double>> sets;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--vehicle") vehicle = true;
    else if (a == "--seed" && more) seed = std::strtoull(argv[++i], nullptr, 10);
    else if (a == "--seconds" && more) seconds = std::atof(argv[++i]);
    else if (a == "--link" && more) link_file = argv[++i];
    else if (a == "--rwu-to" && more) rwu_to = argv[++i];
    else if (a == "--prio" && more) prio = std::atoi(argv[++i]);
    else if (a == "--set" && more) {
      const std::string kv = argv[++i];
      const auto eq = kv.find('=');
      if (eq == std::string::npos) { usage(); return 2; }
      sets.emplace_back(kv.substr(0, eq), std::atof(kv.c_str() + eq + 1));
    } else { usage(); return 2; }
  }

  if (prio > 0) {
    sched_param sp{};
    sp.sched_priority = prio;
    const int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc != 0) std::fprintf(stderr, "sg-simlink: SCHED_FIFO %d: %s\n", prio, std::strerror(rc));
  }

  std::string slave;
  const int pty = open_pty(slave);
  if (pty < 0) {
    std::perror("sg-simlink: pty");
    return 1;
  }
  std::printf("%s\n", slave.c_str());
  std::fflush(stdout);
  if (!link_file.empty()) {
    if (FILE* f = std::fopen(link_file.c_str(), "w")) {
      std::fprintf(f, "%s\n", slave.c_str());
      std::fclose(f);
    }
  }
  signal(SIGINT, on_signal);
  signal(SIGTERM, on_signal);
  signal(SIGPIPE, SIG_IGN);

  sg::sim::SimWorld world(seed);
  if (vehicle) world.enable_vehicle();
  for (const auto& [k, v] : sets) {
    if (!world.set(k, v)) std::fprintf(stderr, "sg-simlink: unknown key %s\n", k.c_str());
  }

  int rwu_fd = -1;
  std::int64_t next_rwu_try = 0;
  std::uint64_t tx_bytes = 0, rx_bytes = 0, rwu_frames = 0, late_ticks = 0;

  const std::int64_t t0 = mono_ns();
  sg::Micros now = 0;
  timespec next{};
  clock_gettime(CLOCK_MONOTONIC, &next);
  while (!g_stop) {
    if (seconds > 0 && sg::to_seconds(now) >= seconds) break;
    // Advance the world to wall time in 1 ms steps (catching up if late).
    const sg::Micros target = (mono_ns() - t0) / 1000;
    if (target - now > 2 * sg::kMicrosPerMs) ++late_ticks;
    while (now <= target) {
      world.step(now);
      std::uint8_t buf[256];
      std::size_t n;
      while ((n = world.host_read(buf, sizeof buf, now)) > 0) {
        if (write(pty, buf, n) > 0) tx_bytes += n;  // dropped if the reader is gone
      }
      if (vehicle) {
        for (const auto& f : world.rwu_read(now)) {
          if (rwu_fd < 0) continue;
          std::uint8_t b[sg::proto::kMaxEncoded + 1];
          const std::size_t len = sg::proto::encode_sensor(f, b, sizeof b);
          if (write(rwu_fd, b, len) == static_cast<ssize_t>(len)) {
            ++rwu_frames;
          } else if (errno != EAGAIN) {
            close(rwu_fd);
            rwu_fd = -1;
          }
        }
      }
      now += sg::kMicrosPerMs;
    }
    std::uint8_t in[512];
    ssize_t r;
    while ((r = read(pty, in, sizeof in)) > 0) {
      world.host_write(in, static_cast<std::size_t>(r), now);
      rx_bytes += static_cast<std::uint64_t>(r);
    }
    if (!rwu_to.empty() && rwu_fd < 0 && now >= next_rwu_try) {
      rwu_fd = connect_tcp(rwu_to);
      next_rwu_try = now + sg::kMicrosPerSec;
    }
    next.tv_nsec += 1000000;
    if (next.tv_nsec >= 1000000000) {
      next.tv_nsec -= 1000000000;
      ++next.tv_sec;
    }
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, nullptr);
  }
  std::fprintf(stderr,
               "sg-simlink: %.1f s simulated, %llu bytes to controller, %llu from it, %llu RWU frames, "
               "%llu late wakeups (>2 ms)\n",
               sg::to_seconds(now), static_cast<unsigned long long>(tx_bytes),
               static_cast<unsigned long long>(rx_bytes), static_cast<unsigned long long>(rwu_frames),
               static_cast<unsigned long long>(late_ticks));
  if (rwu_fd >= 0) close(rwu_fd);
  close(pty);
  return 0;
}
