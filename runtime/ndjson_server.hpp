// SPDX-License-Identifier: Apache-2.0
// Minimal non-blocking NDJSON-over-TCP server (POSIX sockets + poll). Used by
// the simulator and by the QNX telemetry process. Never used from a
// real-time thread.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace sg::rt {

class NdjsonServer {
 public:
  ~NdjsonServer();
  /// Binds 0.0.0.0:port (or 127.0.0.1 when `loopback_only`). Returns false on error.
  bool listen(int port, bool loopback_only, std::string& err);
  /// Accepts clients and reads complete lines; waits at most `timeout_ms`.
  void poll(int timeout_ms);
  /// Sends one line (newline appended) to every client; slow clients are dropped
  /// once their pending output exceeds a bound, so the server never blocks.
  void broadcast(const std::string& line);
  std::size_t clients() const { return clients_.size(); }

  std::function<void(const std::string& line)> on_line;
  std::function<void()> on_connect;

 private:
  struct Client {
    int fd = -1;
    std::string in;
    std::string out;
  };
  void flush(Client& c);
  void close_client(std::size_t i);
  int listen_fd_ = -1;
  std::vector<Client> clients_;
};

}  // namespace sg::rt
