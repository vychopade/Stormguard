// SPDX-License-Identifier: Apache-2.0
// Core value types shared by the hazard engine, supervisor and controller.
// Portable C++17: no OS calls, no heap allocation in the hot path.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace sg {

/// Monotonic time in microseconds. The origin is arbitrary (boot, sim start).
using Micros = std::int64_t;

constexpr Micros kMicrosPerMs = 1000;
constexpr Micros kMicrosPerSec = 1000000;

inline constexpr double to_seconds(Micros t) { return static_cast<double>(t) / 1e6; }
inline constexpr Micros from_seconds(double s) { return static_cast<Micros>(s * 1e6); }
inline constexpr Micros from_ms(double ms) { return static_cast<Micros>(ms * 1e3); }

/// A short label stored inline. Snapshots are copied byte for byte between
/// QNX processes (sg-controld -> sg-telemetryd / sg-devd), so they must not
/// hold pointers: a `const char*` to a string literal in one process is a
/// dangling address in another. Assigning truncates to 23 characters.
struct ShortName {
  char s[24] = {};
  ShortName() = default;
  ShortName(const char* v) { *this = v; }  // NOLINT: implicit by design
  ShortName& operator=(const char* v) {
    std::size_t i = 0;
    for (; v && v[i] && i + 1 < sizeof s; ++i) s[i] = v[i];
    for (; i < sizeof s; ++i) s[i] = 0;
    return *this;
  }
  operator const char*() const { return s; }  // NOLINT: implicit by design
};

/// Physical measurement channels the safety core reasons about.
enum class Channel : std::uint8_t {
  AirTemp = 0,      ///< degC, BME280
  Humidity,         ///< %RH, BME280
  Pressure,         ///< hPa, BME280
  SurfaceIr,        ///< degC, MLX90614 object temperature (non-contact)
  SurfaceContact,   ///< degC, DS18B20 bonded to the road tile
  Wetness,          ///< 0..1 normalised conductive surface-water sensor
  WheelSpeed,       ///< rpm at wheel, quadrature encoder (left wheel on the car)
  WheelSpeedR,      ///< rpm, right wheel (car only)
  Range,            ///< m, forward time-of-flight distance (car only)
  Count
};
constexpr std::size_t kChannelCount = static_cast<std::size_t>(Channel::Count);

const char* channel_name(Channel c);
const char* channel_unit(Channel c);

/// Health of one channel, ordered from best to worst.
enum class Health : std::uint8_t {
  Ok = 0,
  Suspect,    ///< recent spike rejected or disagreement with a redundant sensor
  Stale,      ///< no fresh sample within the channel's freshness budget
  Invalid,    ///< out of physical range or flagged invalid by the MCU
  Missing     ///< never received
};
const char* health_name(Health h);

/// Road-weather hazard classification. These are *inferred conditions*;
/// StormGuard never claims to measure friction directly.
enum class Hazard : std::uint8_t {
  Clear = 0,      ///< dry, above freezing margin
  Wet,            ///< water film detected, surface above freezing margin
  FrostRisk,      ///< surface at/below dew point and near/below 0 C (condensation can freeze)
  IcingPossible,  ///< wet (or precipitation expected) and surface within freezing margin
  IcingLikely,    ///< wet and surface at/below 0 C (sustained)
  Count
};
const char* hazard_name(Hazard h);

/// Vehicle operating modes. Order is by severity (higher = more restrictive).
enum class Mode : std::uint8_t {
  Normal = 0,
  Caution,     ///< reduced speed cap, gentler acceleration
  Restricted,  ///< strong speed cap
  Degraded,    ///< environmental awareness reduced: conservative cap + warning
  Severe,      ///< icing likely: crawl speed
  SafeStop,    ///< controlled ramp to standstill, motor held disabled
  EStop,       ///< hardware emergency stop asserted: motor power removed
  Count
};
const char* mode_name(Mode m);
inline constexpr int severity(Mode m) { return static_cast<int>(m); }

/// Where a piece of information came from. Displayed alongside every factor so
/// operators can tell measurements, forecasts and inferences apart.
enum class Provenance : std::uint8_t { Measured = 0, Derived, Forecast, System };
const char* provenance_name(Provenance p);

/// Data source for the whole runtime: shown prominently in the UI.
/// Simulation: host simulator (simulated time). Hardware: the real runtime
/// with the car Pico on the UART. SimulatedCar: the real runtime (real time,
/// real QNX processes) talking to sg-simlink's simulated car on a pty.
enum class DataSource : std::uint8_t { Simulation = 0, Hardware, Replay, SimulatedCar };
const char* data_source_name(DataSource s);

}  // namespace sg
