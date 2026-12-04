// SPDX-License-Identifier: Apache-2.0
// Seeded fuzz tests (deterministic, run in every build and under ASan/UBSan):
// the frame decoder against random and mutated byte streams, the flat-JSON
// command parser and the operator command path against random text.
#include <cstdint>
#include <memory>
#include <random>
#include <string>

#include "stormguard/control_core.hpp"
#include "stormguard/protocol.hpp"
#include "stormguard/telemetry.hpp"
#include "test.hpp"

using namespace sg;

TEST("fuzz: stream decoder never crashes or over-reads on random bytes") {
  std::mt19937 rng(1234);
  proto::StreamDecoder dec;
  std::uint32_t ok = 0;
  for (int i = 0; i < 400000; ++i) {
    // Bias toward the delimiter so that many short "frames" are attempted.
    const std::uint8_t b = (rng() % 16 == 0) ? 0 : static_cast<std::uint8_t>(rng());
    proto::Decoded d;
    if (dec.push(b, d)) ++ok;
  }
  const auto& s = dec.stats();
  CHECK_EQ(s.frames_ok, ok);
  // Random data almost never forms a valid CRC-16 + version + length frame.
  CHECK(ok < 20u);
  CHECK(s.crc_errors + s.framing_errors + s.overflows > 1000u);
}

TEST("fuzz: every single-bit flip of a valid frame is rejected; the stream resynchronises") {
  proto::SensorFrame f{};
  f.seq = 77;
  f.wheel_drpm = 1234;
  f.flags = 0x1F;
  std::uint8_t enc[proto::kMaxEncoded + 1];
  const std::size_t n = proto::encode_sensor(f, enc, sizeof enc);
  CHECK(n > 4);
  std::uint32_t accepted_bad = 0;
  for (std::size_t byte = 0; byte + 1 < n; ++byte) {  // not the delimiter
    for (int bit = 0; bit < 8; ++bit) {
      std::uint8_t m[sizeof enc];
      for (std::size_t i = 0; i < n; ++i) m[i] = enc[i];
      m[byte] = static_cast<std::uint8_t>(m[byte] ^ (1u << bit));
      proto::StreamDecoder dec;
      proto::Decoded d;
      bool got = false;
      for (std::size_t i = 0; i < n; ++i) got = dec.push(m[i], d) || got;
      if (got && d.sensor.seq == f.seq && d.sensor.wheel_drpm != f.wheel_drpm) ++accepted_bad;
      if (got && (d.sensor.wheel_drpm != f.wheel_drpm || d.sensor.flags != f.flags)) ++accepted_bad;
      // The next clean frame always decodes.
      bool next = false;
      for (std::size_t i = 0; i < n; ++i) next = dec.push(enc[i], d) || next;
      CHECK(next);
    }
  }
  CHECK_EQ(accepted_bad, 0u);
}

TEST("fuzz: truncated, concatenated and oversized frames") {
  std::mt19937 rng(99);
  proto::CommandFrame c{};
  std::uint8_t enc[proto::kMaxEncoded + 1];
  proto::StreamDecoder dec;
  std::uint32_t good = 0, sent = 0;
  for (int i = 0; i < 20000; ++i) {
    c.seq = static_cast<std::uint16_t>(i);
    c.pwm = static_cast<std::int16_t>(static_cast<int>(rng() % 2001) - 1000);
    const std::size_t n = proto::encode_command(c, enc, sizeof enc);
    const int what = static_cast<int>(rng() % 4);
    proto::Decoded d;
    if (what == 0) {  // truncated: drop the tail before the delimiter
      const std::size_t cut = 1 + rng() % (n - 2);  // n-1 bytes would be the whole frame
      for (std::size_t k = 0; k < cut; ++k) good += dec.push(enc[k], d) ? 1u : 0u;
      good += dec.push(0, d) ? 1u : 0u;
    } else if (what == 1) {  // oversized garbage without a delimiter
      for (int k = 0; k < 300; ++k) good += dec.push(static_cast<std::uint8_t>(1 + rng() % 255), d) ? 1u : 0u;
      good += dec.push(0, d) ? 1u : 0u;
    } else {  // intact
      ++sent;
      for (std::size_t k = 0; k < n; ++k) {
        if (dec.push(enc[k], d)) {
          ++good;
          CHECK_EQ(d.command.seq, c.seq);
          CHECK_EQ(d.command.pwm, c.pwm);
        }
      }
    }
  }
  CHECK_EQ(good, sent);  // exactly the intact frames, nothing else
}

TEST("fuzz: command parser and operator commands survive random text") {
  std::mt19937 rng(7);
  CoreConfig cfg;
  apply_vehicle_profile(cfg);
  auto core = std::make_unique<ControlCore>(cfg, DataSource::Simulation);
  const char* alphabet = "{}[]\":,0123456789.-+eE truefalsnul\\cmdarmdrive_modemanualthrottleturnspeedauto";
  const std::size_t na = std::char_traits<char>::length(alphabet);
  int parsed = 0;
  for (int i = 0; i < 20000; ++i) {
    std::string s;
    const std::size_t len = rng() % 120;
    for (std::size_t k = 0; k < len; ++k) s += alphabet[rng() % na];
    if (i % 3 == 0) s = "{\"cmd\":\"manual\",\"throttle\":" + s + "}";
    if (auto j = parse_flat_json(s)) {
      ++parsed;
      std::string err;
      apply_operator_command(*core, *j, from_ms(20 * i), err);
    }
    core->tick(from_ms(20 * i));
  }
  // Random text never arms the car or puts it in a driving mode.
  CHECK(!core->op().armed());
  CHECK(core->op().mode() == DriveMode::Stopped);
  CHECK(parsed >= 0);
}
