// SPDX-License-Identifier: Apache-2.0
#include "recorder.hpp"

#include <cstdio>
#include <sstream>

namespace sg::rt {

bool Recorder::open(const std::string& path, const std::string& source, const std::string& label,
                    std::string& err, const std::string& profile) {
  f_.open(path, std::ios::out | std::ios::trunc);
  if (!f_) {
    err = "cannot open " + path;
    return false;
  }
  f_ << "# {\"format\":\"sglog/1\",\"source\":\"" << source << "\",\"label\":\"" << label
     << "\",\"profile\":\"" << profile << "\"}\n";
  return true;
}

void Recorder::rx(std::int64_t t_us, const std::uint8_t* b, std::size_t n) {
  static const char* hex = "0123456789abcdef";
  std::string line = "R " + std::to_string(t_us) + ' ';
  line.reserve(line.size() + 2 * n + 1);
  for (std::size_t i = 0; i < n; ++i) {
    line += hex[b[i] >> 4];
    line += hex[b[i] & 15];
  }
  line += '\n';
  f_ << line;
}

void Recorder::command(std::int64_t t_us, const std::string& json) {
  f_ << "C " << t_us << ' ' << json << '\n';
}

bool read_log(const std::string& path, std::vector<LogRecord>& out, std::string& header,
              std::string& err) {
  std::ifstream f(path);
  if (!f) {
    err = "cannot open " + path;
    return false;
  }
  std::string line;
  int no = 0;
  const auto nib = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  while (std::getline(f, line)) {
    ++no;
    if (line.empty()) continue;
    if (line[0] == '#') {
      if (header.empty()) header = line.substr(1);
      continue;
    }
    std::istringstream ls(line);
    LogRecord r;
    std::string payload;
    if (!(ls >> r.kind >> r.t_us)) {
      err = "line " + std::to_string(no) + ": malformed";
      return false;
    }
    std::getline(ls, payload);
    if (!payload.empty() && payload[0] == ' ') payload.erase(0, 1);
    if (r.kind == 'R') {
      if (payload.size() % 2) {
        err = "line " + std::to_string(no) + ": odd hex length";
        return false;
      }
      for (std::size_t i = 0; i < payload.size(); i += 2) {
        const int hi = nib(payload[i]), lo = nib(payload[i + 1]);
        if (hi < 0 || lo < 0) {
          err = "line " + std::to_string(no) + ": bad hex";
          return false;
        }
        r.bytes.push_back(static_cast<std::uint8_t>(hi << 4 | lo));
      }
    } else if (r.kind == 'C') {
      r.json = payload;
    } else {
      err = "line " + std::to_string(no) + ": unknown record kind";
      return false;
    }
    out.push_back(std::move(r));
  }
  return true;
}

}  // namespace sg::rt
