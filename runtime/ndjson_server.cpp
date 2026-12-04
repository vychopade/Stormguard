// SPDX-License-Identifier: Apache-2.0
#include "ndjson_server.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace sg::rt {
namespace {
constexpr std::size_t kMaxPending = 1u << 20;  // 1 MiB per client
void set_nonblock(int fd) { ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }
}  // namespace

NdjsonServer::~NdjsonServer() {
  for (auto& c : clients_) ::close(c.fd);
  if (listen_fd_ >= 0) ::close(listen_fd_);
}

bool NdjsonServer::listen(int port, bool loopback_only, std::string& err) {
  listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (listen_fd_ < 0) {
    err = std::strerror(errno);
    return false;
  }
  int one = 1;
  ::setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<std::uint16_t>(port));
  addr.sin_addr.s_addr = htonl(loopback_only ? INADDR_LOOPBACK : INADDR_ANY);
  if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0 ||
      ::listen(listen_fd_, 4) < 0) {
    err = std::strerror(errno);
    return false;
  }
  set_nonblock(listen_fd_);
  return true;
}

void NdjsonServer::close_client(std::size_t i) {
  ::close(clients_[i].fd);
  clients_.erase(clients_.begin() + static_cast<long>(i));
}

void NdjsonServer::flush(Client& c) {
  while (!c.out.empty()) {
    const ssize_t n = ::send(c.fd, c.out.data(), c.out.size(), MSG_NOSIGNAL);
    if (n <= 0) return;
    c.out.erase(0, static_cast<std::size_t>(n));
  }
}

void NdjsonServer::poll(int timeout_ms) {
  std::vector<pollfd> fds;
  fds.push_back({listen_fd_, POLLIN, 0});
  for (auto& c : clients_) {
    short ev = POLLIN;
    if (!c.out.empty()) ev = static_cast<short>(ev | POLLOUT);
    fds.push_back({c.fd, ev, 0});
  }
  if (::poll(fds.data(), static_cast<nfds_t>(fds.size()), timeout_ms) <= 0) return;
  if (fds[0].revents & POLLIN) {
    const int fd = ::accept(listen_fd_, nullptr, nullptr);
    if (fd >= 0) {
      set_nonblock(fd);
      clients_.push_back(Client{fd, {}, {}});
      if (on_connect) on_connect();
    }
  }
  for (std::size_t i = clients_.size(); i-- > 0;) {
    if (i + 1 >= fds.size()) continue;  // accepted during this poll
    const short re = fds[i + 1].revents;
    Client& c = clients_[i];
    if (re & (POLLERR | POLLHUP)) {
      close_client(i);
      continue;
    }
    if (re & POLLIN) {
      char buf[4096];
      const ssize_t n = ::recv(c.fd, buf, sizeof buf, 0);
      if (n <= 0) {
        close_client(i);
        continue;
      }
      c.in.append(buf, static_cast<std::size_t>(n));
      std::size_t pos;
      while ((pos = c.in.find('\n')) != std::string::npos) {
        std::string line = c.in.substr(0, pos);
        c.in.erase(0, pos + 1);
        if (!line.empty() && on_line) on_line(line);
      }
      if (c.in.size() > 65536) c.in.clear();  // garbage without newlines
    }
    if (re & POLLOUT) flush(c);
  }
}

void NdjsonServer::broadcast(const std::string& line) {
  for (std::size_t i = clients_.size(); i-- > 0;) {
    Client& c = clients_[i];
    if (c.out.size() > kMaxPending) {
      close_client(i);
      continue;
    }
    c.out += line;
    c.out += '\n';
    flush(c);
  }
}

}  // namespace sg::rt
