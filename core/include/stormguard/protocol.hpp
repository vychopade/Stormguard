// SPDX-License-Identifier: Apache-2.0
// StormGuard serial link protocol between the QNX safety computer and the
// I/O + safety microcontroller (Raspberry Pi Pico 2).
//
// This header is shared verbatim by the host/QNX build and the RP2350
// firmware, so it must stay freestanding: no heap, no exceptions, no iostreams.
//
// Wire format (see docs/PROTOCOL.md):
//   COBS( type:u8 | version:u8 | body... | crc16:u16le ) 0x00
// CRC is CRC-16/CCITT-FALSE over type..body. Little-endian fields.
#pragma once

#include <cstddef>
#include <cstdint>

namespace sg::proto {

constexpr std::uint8_t kVersion = 3;  // v3: vehicle fields (second wheel, line, ToF, battery), RWU frames
constexpr std::size_t kMaxFrame = 64;        // decoded bytes, including CRC
constexpr std::size_t kMaxEncoded = kMaxFrame + kMaxFrame / 254 + 2;

enum class MsgType : std::uint8_t {
  Sensor = 0x01,   ///< MCU -> host, 50 Hz (also RWU -> bridge -> host, 10 Hz, kF2Rwu set)
  Command = 0x02,  ///< host -> MCU, 50 Hz (also the heartbeat)
};

/// Status bits reported by the MCU in SensorFrame::flags.
enum SensorFlag : std::uint16_t {
  kFlagBmeValid = 1u << 0,
  kFlagIrValid = 1u << 1,
  kFlagContactValid = 1u << 2,
  kFlagWetValid = 1u << 3,
  kFlagEncoderValid = 1u << 4,
  kFlagMotorPowerPresent = 1u << 5,  ///< 12 V present after the E-stop contact
  kFlagMcuFailsafe = 1u << 6,        ///< MCU command watchdog has tripped
  kFlagEStopSense = 1u << 7,         ///< E-stop contact open (sense line)
  kFlagFreshBme = 1u << 8,           ///< BME sample in this frame is new
  kFlagFreshIr = 1u << 9,
  kFlagFreshContact = 1u << 10,
  kFlagFreshWet = 1u << 11,
  kFlagDriverFault = 1u << 12,       ///< motor driver FAULT output asserted (DRV8874 nFAULT low)
  kFlagCurrentValid = 1u << 13,      ///< motor_current_mA holds a real CS measurement
};

/// Second status word (v3), SensorFrame::flags2.
enum SensorFlag2 : std::uint16_t {
  kF2Vehicle = 1u << 0,          ///< frame from the car MCU: vehicle fields are meaningful
  kF2Rwu = 1u << 1,              ///< frame from the Roadside Weather Unit: only weather fields are meaningful
  kF2EncoderRValid = 1u << 2,
  kF2LineValid = 1u << 3,        ///< line_raw holds fresh ADC readings
  kF2TofValid = 1u << 4,         ///< tof_mm is a valid range (0 = target closer than the sensor can measure)
  kF2FreshTof = 1u << 5,         ///< new ToF measurement in this frame
  kF2VbatValid = 1u << 6,
  kF2MotorNoPower = 1u << 7,     ///< motor controller reports no motor supply (second, independent E-stop sense)
  kF2MotorTimeout = 1u << 8,     ///< motor controller's own command timeout has tripped
};

constexpr std::size_t kLineChannels = 3;

/// MCU -> host. All temperatures in centi-degC, humidity in centi-%RH,
/// pressure in deci-hPa, wheel speed in deci-rpm.
struct SensorFrame {
  std::uint16_t seq = 0;
  std::uint32_t mcu_time_us = 0;
  std::uint16_t flags = 0;
  std::int16_t air_temp_cC = 0;
  std::uint16_t humidity_cPct = 0;
  std::uint16_t pressure_dhPa = 0;
  std::int16_t surface_ir_cC = 0;
  std::int16_t surface_contact_cC = 0;
  std::uint16_t wet_raw = 0;          ///< 12-bit ADC, higher = more conductive
  std::int16_t wheel_drpm = 0;
  std::int32_t encoder_count = 0;
  std::int16_t pwm_applied = 0;       ///< -1000..1000 after MCU limits
  std::uint16_t cmd_seq_echo = 0;     ///< seq of the last valid command applied
  std::uint16_t cmd_age_us = 0;       ///< time since that command arrived (saturates)
  std::uint16_t motor_current_mA = 0; ///< driver current-sense reading (magnitude; see kFlagCurrentValid)
  // ---- v3 vehicle fields. Left wheel = wheel_drpm / encoder_count / pwm_applied above.
  std::uint16_t flags2 = 0;            ///< SensorFlag2
  std::int16_t wheel_r_drpm = 0;       ///< right wheel, deci-rpm
  std::int32_t encoder_count_r = 0;
  std::int16_t pwm_applied_r = 0;
  std::uint16_t line_raw[kLineChannels] = {};  ///< 12-bit ADC, left/centre/right; polarity per LineCalibration
  std::uint16_t tof_mm = 0;            ///< forward range
  std::uint16_t vbat_mV = 0;           ///< motor battery after the E-stop
};
constexpr std::size_t kSensorBodySize =
    2 + 4 + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 4 + 2 + 2 + 2 + 2 + (2 + 2 + 4 + 2 + 2 * kLineChannels + 2 + 2);

/// Lamp pattern requested by the host; rendered on the MCU's indicator LEDs.
enum class Lamp : std::uint8_t { Off = 0, Green, Amber, AmberFlash, Red, RedFlash };

/// Host -> MCU.
struct CommandFrame {
  std::uint16_t seq = 0;
  std::uint8_t mode = 0;        ///< sg::Mode, for the MCU display only
  std::uint8_t motor_enable = 0;
  std::int16_t pwm = 0;         ///< -1000..1000 requested duty
  std::uint8_t lamp = 0;        ///< Lamp
  std::uint8_t reserved = 0;
  std::int16_t pwm_r = 0;       ///< v3: right wheel duty (vehicle); 0 on the bench
};
constexpr std::size_t kCommandBodySize = 2 + 1 + 1 + 2 + 1 + 1 + 2;

// ---- primitives --------------------------------------------------------

std::uint16_t crc16_ccitt(const std::uint8_t* data, std::size_t len,
                          std::uint16_t crc = 0xFFFF);

/// COBS-encodes `len` bytes. Returns encoded length (no trailing 0x00), or 0
/// if `out_cap` is too small.
std::size_t cobs_encode(const std::uint8_t* in, std::size_t len, std::uint8_t* out,
                        std::size_t out_cap);
/// COBS-decodes (input must not contain the 0x00 delimiter). Returns decoded
/// length, or 0 on malformed input / insufficient capacity.
std::size_t cobs_decode(const std::uint8_t* in, std::size_t len, std::uint8_t* out,
                        std::size_t out_cap);

// ---- whole frames ------------------------------------------------------

/// Encodes a frame including the trailing 0x00 delimiter. Returns bytes
/// written or 0 if `cap` is too small.
std::size_t encode_sensor(const SensorFrame& f, std::uint8_t* out, std::size_t cap);
std::size_t encode_command(const CommandFrame& f, std::uint8_t* out, std::size_t cap);

enum class DecodeError : std::uint8_t { None = 0, Cobs, Length, Crc, Version, Type };
const char* decode_error_name(DecodeError e);

struct Decoded {
  MsgType type = MsgType::Sensor;
  DecodeError error = DecodeError::None;
  SensorFrame sensor{};
  CommandFrame command{};
};

/// Decodes one COBS frame (without delimiter).
Decoded decode_frame(const std::uint8_t* cobs, std::size_t len);

/// Incremental byte-stream parser. Feed bytes as they arrive; complete frames
/// are reported through the callback. Never allocates.
class StreamDecoder {
 public:
  struct Stats {
    std::uint32_t frames_ok = 0;
    std::uint32_t crc_errors = 0;
    std::uint32_t framing_errors = 0;  ///< COBS/length/version/type errors
    std::uint32_t overflows = 0;       ///< frame longer than kMaxEncoded
  };

  /// Returns true and fills `out` when `byte` completes a valid frame.
  bool push(std::uint8_t byte, Decoded& out);
  const Stats& stats() const { return stats_; }
  void reset_stats() { stats_ = Stats{}; }

 private:
  std::uint8_t buf_[kMaxEncoded]{};
  std::size_t len_ = 0;
  bool overflowed_ = false;
  Stats stats_{};
};

}  // namespace sg::proto
