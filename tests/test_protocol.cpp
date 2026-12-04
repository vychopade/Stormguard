// SPDX-License-Identifier: Apache-2.0
#include <cstring>
#include <vector>

#include "stormguard/protocol.hpp"
#include "test.hpp"

using namespace sg::proto;

namespace {
SensorFrame sample_sensor() {
  SensorFrame f;
  f.seq = 0xBEEF;
  f.mcu_time_us = 0x00010203;  // contains zero bytes on purpose
  f.flags = kFlagBmeValid | kFlagIrValid | kFlagFreshIr | kFlagMotorPowerPresent;
  f.air_temp_cC = -1234;
  f.humidity_cPct = 8765;
  f.pressure_dhPa = 10123;
  f.surface_ir_cC = -50;
  f.surface_contact_cC = 0;
  f.wet_raw = 4095;
  f.wheel_drpm = -1500;
  f.encoder_count = -123456789;
  f.pwm_applied = -1000;
  f.cmd_seq_echo = 65535;
  f.cmd_age_us = 1234;
  f.motor_current_mA = 1470;
  f.flags2 = kF2Vehicle | kF2LineValid | kF2TofValid | kF2MotorNoPower;
  f.wheel_r_drpm = 1234;
  f.encoder_count_r = 987654321;
  f.pwm_applied_r = 999;
  f.line_raw[0] = 0;
  f.line_raw[1] = 4095;
  f.line_raw[2] = 2048;
  f.tof_mm = 65535;
  f.vbat_mV = 9600;
  return f;
}
bool same(const SensorFrame& a, const SensorFrame& b) {
  return a.seq == b.seq && a.mcu_time_us == b.mcu_time_us && a.flags == b.flags &&
         a.air_temp_cC == b.air_temp_cC && a.humidity_cPct == b.humidity_cPct &&
         a.pressure_dhPa == b.pressure_dhPa && a.surface_ir_cC == b.surface_ir_cC &&
         a.surface_contact_cC == b.surface_contact_cC && a.wet_raw == b.wet_raw &&
         a.wheel_drpm == b.wheel_drpm && a.encoder_count == b.encoder_count &&
         a.pwm_applied == b.pwm_applied && a.cmd_seq_echo == b.cmd_seq_echo &&
         a.cmd_age_us == b.cmd_age_us && a.motor_current_mA == b.motor_current_mA &&
         a.flags2 == b.flags2 && a.wheel_r_drpm == b.wheel_r_drpm &&
         a.encoder_count_r == b.encoder_count_r && a.pwm_applied_r == b.pwm_applied_r &&
         a.line_raw[0] == b.line_raw[0] && a.line_raw[1] == b.line_raw[1] &&
         a.line_raw[2] == b.line_raw[2] && a.tof_mm == b.tof_mm && a.vbat_mV == b.vbat_mV;
}
}  // namespace

TEST("protocol: CRC-16/CCITT-FALSE check value") {
  const char* s = "123456789";
  CHECK_EQ(crc16_ccitt(reinterpret_cast<const std::uint8_t*>(s), 9), 0x29B1);
}

TEST("protocol: COBS round trip incl. zeros and 254-byte runs") {
  for (std::size_t len : {0u, 1u, 2u, 253u, 254u, 255u, 300u}) {
    std::vector<std::uint8_t> in(len);
    for (std::size_t i = 0; i < len; ++i) in[i] = static_cast<std::uint8_t>(i % 7 == 0 ? 0 : i);
    std::vector<std::uint8_t> enc(len + len / 254 + 2), dec(len + 1);
    const std::size_t n = cobs_encode(in.data(), len, enc.data(), enc.size());
    CHECK(n > 0);
    for (std::size_t i = 0; i < n; ++i) CHECK(enc[i] != 0);
    const std::size_t m = cobs_decode(enc.data(), n, dec.data(), dec.size());
    CHECK_EQ(m, len);
    CHECK(std::memcmp(in.data(), dec.data(), len) == 0);
  }
}

TEST("protocol: COBS rejects embedded zero and too-small output") {
  const std::uint8_t bad[] = {0x03, 0x11, 0x00, 0x22};
  std::uint8_t out[8];
  CHECK_EQ(cobs_decode(bad, sizeof bad, out, sizeof out), 0u);
  const std::uint8_t in[] = {1, 2, 3, 4};
  std::uint8_t small[3];
  CHECK_EQ(cobs_encode(in, sizeof in, small, sizeof small), 0u);
}

TEST("protocol: sensor frame round trip through stream decoder") {
  std::uint8_t buf[kMaxEncoded + 1];
  const SensorFrame f = sample_sensor();
  const std::size_t n = encode_sensor(f, buf, sizeof buf);
  CHECK(n > 0 && n <= sizeof buf);
  CHECK_EQ(buf[n - 1], 0);
  StreamDecoder d;
  Decoded out;
  int frames = 0;
  for (std::size_t i = 0; i < n; ++i)
    if (d.push(buf[i], out)) ++frames;
  CHECK_EQ(frames, 1);
  CHECK(out.type == MsgType::Sensor);
  CHECK(same(out.sensor, f));
}

TEST("protocol: command frame round trip") {
  CommandFrame c;
  c.seq = 7;
  c.mode = 4;
  c.motor_enable = 1;
  c.pwm = -321;
  c.pwm_r = 654;
  c.lamp = static_cast<std::uint8_t>(Lamp::RedFlash);
  std::uint8_t buf[kMaxEncoded + 1];
  const std::size_t n = encode_command(c, buf, sizeof buf);
  const Decoded d = decode_frame(buf, n - 1);
  CHECK(d.error == DecodeError::None);
  CHECK(d.type == MsgType::Command);
  CHECK_EQ(d.command.seq, 7);
  CHECK_EQ(d.command.pwm, -321);
  CHECK_EQ(d.command.pwm_r, 654);
  CHECK_EQ(d.command.mode, 4);
  CHECK_EQ(d.command.lamp, static_cast<std::uint8_t>(Lamp::RedFlash));
}

TEST("protocol: every single-bit corruption is rejected") {
  std::uint8_t buf[kMaxEncoded + 1];
  const std::size_t n = encode_sensor(sample_sensor(), buf, sizeof buf);
  int accepted = 0;
  for (std::size_t byte = 0; byte + 1 < n; ++byte) {
    for (int bit = 0; bit < 8; ++bit) {
      std::uint8_t copy[kMaxEncoded + 1];
      std::memcpy(copy, buf, n);
      copy[byte] ^= static_cast<std::uint8_t>(1u << bit);
      StreamDecoder d;
      Decoded out;
      for (std::size_t i = 0; i < n; ++i)
        if (d.push(copy[i], out)) ++accepted;
      // A flipped byte that becomes 0x00 splits the frame; the pieces must fail too.
    }
  }
  CHECK_EQ(accepted, 0);
}

TEST("protocol: decoder resynchronises after garbage and truncation") {
  std::uint8_t frame[kMaxEncoded + 1];
  const std::size_t n = encode_sensor(sample_sensor(), frame, sizeof frame);
  std::vector<std::uint8_t> stream = {0x13, 0x37, 0xFF, 0x00};      // garbage + delimiter
  stream.insert(stream.end(), frame, frame + n / 2);                 // truncated frame
  stream.push_back(0x00);                                            // premature delimiter
  stream.insert(stream.end(), frame, frame + n);                     // good frame
  stream.insert(stream.end(), frame, frame + n);                     // good frame
  StreamDecoder d;
  Decoded out;
  int good = 0;
  for (auto b : stream)
    if (d.push(b, out)) ++good;
  CHECK_EQ(good, 2);
  CHECK(d.stats().crc_errors + d.stats().framing_errors >= 2);
}

TEST("protocol: overlong frame counted as overflow, decoder recovers") {
  StreamDecoder d;
  Decoded out;
  for (int i = 0; i < 500; ++i) d.push(0x55, out);
  d.push(0x00, out);
  CHECK_EQ(d.stats().overflows, 1u);
  std::uint8_t frame[kMaxEncoded + 1];
  const std::size_t n = encode_sensor(sample_sensor(), frame, sizeof frame);
  int good = 0;
  for (std::size_t i = 0; i < n; ++i)
    if (d.push(frame[i], out)) ++good;
  CHECK_EQ(good, 1);
}

TEST("protocol: wrong version and wrong length rejected") {
  // Hand-build a raw frame with a version this build does not speak (v1, the pre-current-sense format).
  std::uint8_t raw[8] = {static_cast<std::uint8_t>(MsgType::Command), static_cast<std::uint8_t>(kVersion - 1), 1, 0, 0, 0};
  const std::uint16_t crc = crc16_ccitt(raw, 6);
  raw[6] = static_cast<std::uint8_t>(crc & 0xFF);
  raw[7] = static_cast<std::uint8_t>(crc >> 8);
  std::uint8_t enc[16];
  std::size_t n = cobs_encode(raw, 8, enc, sizeof enc);
  CHECK(decode_frame(enc, n).error == DecodeError::Version);
  raw[1] = kVersion;  // right version, but body too short for a Command
  const std::uint16_t crc2 = crc16_ccitt(raw, 6);
  raw[6] = static_cast<std::uint8_t>(crc2 & 0xFF);
  raw[7] = static_cast<std::uint8_t>(crc2 >> 8);
  n = cobs_encode(raw, 8, enc, sizeof enc);
  CHECK(decode_frame(enc, n).error == DecodeError::Length);
}
