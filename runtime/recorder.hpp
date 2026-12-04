// SPDX-License-Identifier: Apache-2.0
// Session recorder / reader for scenario replay. Text format, one record per
// line, so logs are diffable and greppable:
//   # {"format":"sglog/1","source":"hardware","label":"..."}
//   R <t_us> <hex bytes>     bytes received from the MCU link
//   C <t_us> <json>          operator/gateway command applied at t_us
// Recording happens off the control thread (buffered ofstream).
#pragma once

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace sg::rt {

class Recorder {
 public:
  bool open(const std::string& path, const std::string& source, const std::string& label,
            std::string& err, const std::string& profile = "bench");
  void rx(std::int64_t t_us, const std::uint8_t* b, std::size_t n);
  void command(std::int64_t t_us, const std::string& json);

 private:
  std::ofstream f_;
};

struct LogRecord {
  char kind = 'R';
  std::int64_t t_us = 0;
  std::vector<std::uint8_t> bytes;
  std::string json;
};

/// Reads a whole log. Returns false with `err` set on malformed input.
bool read_log(const std::string& path, std::vector<LogRecord>& out, std::string& header,
              std::string& err);

}  // namespace sg::rt
