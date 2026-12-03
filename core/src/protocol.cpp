// SPDX-License-Identifier: Apache-2.0
#include "stormguard/protocol.hpp"

#include <cstring>

namespace sg::proto {
namespace {

class Writer {
 public:
  Writer(std::uint8_t* buf, std::size_t cap) : buf_(buf), cap_(cap) {}
  void u8(std::uint8_t v) {
    if (pos_ < cap_) buf_[pos_] = v;
    ++pos_;
  }
  void u16(std::uint16_t v) {
    u8(static_cast<std::uint8_t>(v & 0xFF));
    u8(static_cast<std::uint8_t>(v >> 8));
  }
  void i16(std::int16_t v) { u16(static_cast<std::uint16_t>(v)); }
  void u32(std::uint32_t v) {
    u16(static_cast<std::uint16_t>(v & 0xFFFF));
    u16(static_cast<std::uint16_t>(v >> 16));
  }
  void i32(std::int32_t v) { u32(static_cast<std::uint32_t>(v)); }
  std::size_t size() const { return pos_; }
  bool ok() const { return pos_ <= cap_; }

 private:
  std::uint8_t* buf_;
  std::size_t cap_;
  std::size_t pos_ = 0;
};

class Reader {
 public:
  Reader(const std::uint8_t* buf, std::size_t len) : buf_(buf), len_(len) {}
  std::uint8_t u8() {
    if (pos_ < len_) return buf_[pos_++];
    ++pos_;
    return 0;
  }
  std::uint16_t u16() {
    const std::uint16_t lo = u8();
    const std::uint16_t hi = u8();
    return static_cast<std::uint16_t>(lo | (hi << 8));
  }
  std::int16_t i16() { return static_cast<std::int16_t>(u16()); }
  std::uint32_t u32() {
    const std::uint32_t lo = u16();
    const std::uint32_t hi = u16();
    return lo | (hi << 16);
  }
  std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
  bool ok() const { return pos_ <= len_; }

 private:
  const std::uint8_t* buf_;
  std::size_t len_;
  std::size_t pos_ = 0;
};

std::size_t finish_frame(std::uint8_t* raw, std::size_t raw_len, std::uint8_t* out,
                         std::size_t cap) {
  const std::uint16_t crc = crc16_ccitt(raw, raw_len);
  raw[raw_len++] = static_cast<std::uint8_t>(crc & 0xFF);
  raw[raw_len++] = static_cast<std::uint8_t>(crc >> 8);
  if (cap < 1) return 0;
  const std::size_t n = cobs_encode(raw, raw_len, out, cap - 1);
  if (n == 0) return 0;
  out[n] = 0x00;
  return n + 1;
}

}  // namespace

std::uint16_t crc16_ccitt(const std::uint8_t* data, std::size_t len, std::uint16_t crc) {
  for (std::size_t i = 0; i < len; ++i) {
    crc = static_cast<std::uint16_t>(crc ^ (static_cast<std::uint16_t>(data[i]) << 8));
    for (int b = 0; b < 8; ++b) {
      crc = (crc & 0x8000) ? static_cast<std::uint16_t>((crc << 1) ^ 0x1021)
                           : static_cast<std::uint16_t>(crc << 1);
    }
  }
  return crc;
}

std::size_t cobs_encode(const std::uint8_t* in, std::size_t len, std::uint8_t* out,
                        std::size_t out_cap) {
  if (out_cap == 0) return 0;
  std::size_t read = 0;
  std::size_t write = 1;
  std::size_t code_idx = 0;
  std::uint8_t code = 1;
  while (read < len) {
    if (write >= out_cap) return 0;
    if (in[read] == 0) {
      out[code_idx] = code;
      code = 1;
      code_idx = write++;
      ++read;
    } else {
      out[write++] = in[read++];
      ++code;
      if (code == 0xFF) {
        out[code_idx] = code;
        code = 1;
        if (write >= out_cap) return 0;
        code_idx = write++;
      }
    }
  }
  out[code_idx] = code;
  return write;
}

std::size_t cobs_decode(const std::uint8_t* in, std::size_t len, std::uint8_t* out,
                        std::size_t out_cap) {
  std::size_t read = 0;
  std::size_t write = 0;
  while (read < len) {
    const std::uint8_t code = in[read++];
    if (code == 0) return 0;
    for (std::uint8_t i = 1; i < code; ++i) {
      if (read >= len || in[read] == 0 || write >= out_cap) return 0;
      out[write++] = in[read++];
    }
    if (code != 0xFF && read < len) {
      if (write >= out_cap) return 0;
      out[write++] = 0;
    }
  }
  return write;
}

std::size_t encode_sensor(const SensorFrame& f, std::uint8_t* out, std::size_t cap) {
  std::uint8_t raw[kMaxFrame];
  Writer w(raw, sizeof raw - 2);
  w.u8(static_cast<std::uint8_t>(MsgType::Sensor));
  w.u8(kVersion);
  w.u16(f.seq);
  w.u32(f.mcu_time_us);
  w.u16(f.flags);
  w.i16(f.air_temp_cC);
  w.u16(f.humidity_cPct);
  w.u16(f.pressure_dhPa);
  w.i16(f.surface_ir_cC);
  w.i16(f.surface_contact_cC);
  w.u16(f.wet_raw);
  w.i16(f.wheel_drpm);
  w.i32(f.encoder_count);
  w.i16(f.pwm_applied);
  w.u16(f.cmd_seq_echo);
  w.u16(f.cmd_age_us);
  w.u16(f.motor_current_mA);
  w.u16(f.flags2);
  w.i16(f.wheel_r_drpm);
  w.i32(f.encoder_count_r);
  w.i16(f.pwm_applied_r);
  for (std::size_t i = 0; i < kLineChannels; ++i) w.u16(f.line_raw[i]);
  w.u16(f.tof_mm);
  w.u16(f.vbat_mV);
  if (!w.ok()) return 0;
  return finish_frame(raw, w.size(), out, cap);
}

std::size_t encode_command(const CommandFrame& f, std::uint8_t* out, std::size_t cap) {
  std::uint8_t raw[kMaxFrame];
  Writer w(raw, sizeof raw - 2);
  w.u8(static_cast<std::uint8_t>(MsgType::Command));
  w.u8(kVersion);
  w.u16(f.seq);
  w.u8(f.mode);
  w.u8(f.motor_enable);
  w.i16(f.pwm);
  w.u8(f.lamp);
  w.u8(f.reserved);
  w.i16(f.pwm_r);
  if (!w.ok()) return 0;
  return finish_frame(raw, w.size(), out, cap);
}

const char* decode_error_name(DecodeError e) {
  switch (e) {
    case DecodeError::None: return "none";
    case DecodeError::Cobs: return "cobs";
    case DecodeError::Length: return "length";
    case DecodeError::Crc: return "crc";
    case DecodeError::Version: return "version";
    case DecodeError::Type: return "type";
  }
  return "?";
}

Decoded decode_frame(const std::uint8_t* cobs, std::size_t len) {
  Decoded d;
  std::uint8_t raw[kMaxFrame];
  const std::size_t n = cobs_decode(cobs, len, raw, sizeof raw);
  if (n == 0) {
    d.error = DecodeError::Cobs;
    return d;
  }
  if (n < 4) {
    d.error = DecodeError::Length;
    return d;
  }
  const std::uint16_t got = static_cast<std::uint16_t>(raw[n - 2] | (raw[n - 1] << 8));
  if (crc16_ccitt(raw, n - 2) != got) {
    d.error = DecodeError::Crc;
    return d;
  }
  const std::size_t body = n - 4;  // minus type, version, crc
  if (raw[1] != kVersion) {
    d.error = DecodeError::Version;
    return d;
  }
  Reader r(raw + 2, body);
  switch (static_cast<MsgType>(raw[0])) {
    case MsgType::Sensor: {
      if (body != kSensorBodySize) {
        d.error = DecodeError::Length;
        return d;
      }
      d.type = MsgType::Sensor;
      auto& s = d.sensor;
      s.seq = r.u16();
      s.mcu_time_us = r.u32();
      s.flags = r.u16();
      s.air_temp_cC = r.i16();
      s.humidity_cPct = r.u16();
      s.pressure_dhPa = r.u16();
      s.surface_ir_cC = r.i16();
      s.surface_contact_cC = r.i16();
      s.wet_raw = r.u16();
      s.wheel_drpm = r.i16();
      s.encoder_count = r.i32();
      s.pwm_applied = r.i16();
      s.cmd_seq_echo = r.u16();
      s.cmd_age_us = r.u16();
      s.motor_current_mA = r.u16();
      s.flags2 = r.u16();
      s.wheel_r_drpm = r.i16();
      s.encoder_count_r = r.i32();
      s.pwm_applied_r = r.i16();
      for (std::size_t i = 0; i < kLineChannels; ++i) s.line_raw[i] = r.u16();
      s.tof_mm = r.u16();
      s.vbat_mV = r.u16();
      break;
    }
    case MsgType::Command: {
      if (body != kCommandBodySize) {
        d.error = DecodeError::Length;
        return d;
      }
      d.type = MsgType::Command;
      auto& c = d.command;
      c.seq = r.u16();
      c.mode = r.u8();
      c.motor_enable = r.u8();
      c.pwm = r.i16();
      c.lamp = r.u8();
      c.reserved = r.u8();
      c.pwm_r = r.i16();
      break;
    }
    default:
      d.error = DecodeError::Type;
      return d;
  }
  return d;
}

bool StreamDecoder::push(std::uint8_t byte, Decoded& out) {
  if (byte != 0x00) {
    if (len_ < sizeof buf_) {
      buf_[len_++] = byte;
    } else if (!overflowed_) {
      overflowed_ = true;
      ++stats_.overflows;
    }
    return false;
  }
  // Delimiter: try to decode what we have.
  const bool had_data = len_ > 0;
  const bool was_overflow = overflowed_;
  const std::size_t n = len_;
  len_ = 0;
  overflowed_ = false;
  if (!had_data || was_overflow) return false;
  out = decode_frame(buf_, n);
  if (out.error == DecodeError::None) {
    ++stats_.frames_ok;
    return true;
  }
  if (out.error == DecodeError::Crc) {
    ++stats_.crc_errors;
  } else {
    ++stats_.framing_errors;
  }
  return false;
}

}  // namespace sg::proto
