// SPDX-License-Identifier: Apache-2.0
// Per-car calibration given on the sg-controld command line, so values
// measured on the real car (line-sensor white/black, wheel diameter, track
// width, film-probe end points) do not have to replace the defaults in
// config.hpp, which the simulator and its deterministic scenarios rely on.
// Procedure: docs/hardware/COMPONENT_TESTING.md (T5, T6, T11, R3).
#pragma once

#include <cerrno>
#include <cstdlib>
#include <cstring>

#include "stormguard/config.hpp"

namespace sg {

enum class CalibrationResult { NotMine, Applied, BadValue };

namespace detail {
/// Parses exactly `n` comma-separated numbers into out[]. No heap.
inline bool parse_floats(const char* s, float* out, int n) {
  if (s == nullptr) return false;
  for (int i = 0; i < n; ++i) {
    char* end = nullptr;
    errno = 0;
    const float v = std::strtof(s, &end);
    if (end == s || errno != 0) return false;
    out[i] = v;
    s = end;
    if (i + 1 < n) {
      if (*s != ',') return false;
      ++s;
    }
  }
  return *s == '\0';
}
}  // namespace detail

/// Applies one calibration option. `name` is the option without its value,
/// e.g. "--line-white"; `value` is the next argument.
///   --line-white L,C,R   raw 12-bit ADC over white floor (0..4095)
///   --line-black L,C,R   raw ADC over the tape; each channel must differ
///                        from white by at least 200 counts (either polarity)
///   --wheel-mm D         wheel diameter, 40..120 mm
///   --track-mm W         tyre centre to centre, 80..300 mm
///   --wet-raw DRY,FILM   film-probe ADC dry and with a water film, DRY < FILM
///   --envelope predictive|reactive
///                        envelope policy; reactive is the baseline for the
///                        hardware A/B run (AC-13), predictive the default
/// Returns NotMine for any other option, BadValue (and leaves cfg unchanged)
/// for an out-of-range or malformed value.
inline CalibrationResult apply_calibration_option(CoreConfig& cfg, const char* name, const char* value) {
  float v[3] = {0, 0, 0};
  const bool white = std::strcmp(name, "--line-white") == 0;
  const bool black = std::strcmp(name, "--line-black") == 0;
  if (white || black) {
    if (!detail::parse_floats(value, v, 3)) return CalibrationResult::BadValue;
    LineCalibration next = cfg.vehicle.line;
    for (int i = 0; i < 3; ++i) {
      if (v[i] < 0.0f || v[i] > 4095.0f) return CalibrationResult::BadValue;
      (white ? next.white : next.black)[static_cast<std::size_t>(i)] = v[i];
    }
    cfg.vehicle.line = next;
    return CalibrationResult::Applied;
  }
  if (std::strcmp(name, "--wheel-mm") == 0) {
    if (!detail::parse_floats(value, v, 1) || v[0] < 40.0f || v[0] > 120.0f) return CalibrationResult::BadValue;
    cfg.vehicle.wheel_diameter_m = v[0] / 1000.0f;
    return CalibrationResult::Applied;
  }
  if (std::strcmp(name, "--track-mm") == 0) {
    if (!detail::parse_floats(value, v, 1) || v[0] < 80.0f || v[0] > 300.0f) return CalibrationResult::BadValue;
    cfg.vehicle.track_width_m = v[0] / 1000.0f;
    return CalibrationResult::Applied;
  }
  if (std::strcmp(name, "--wet-raw") == 0) {
    if (!detail::parse_floats(value, v, 2) || v[0] < 0.0f || v[1] > 4095.0f || v[0] >= v[1])
      return CalibrationResult::BadValue;
    cfg.wet.dry_raw = v[0];
    cfg.wet.wet_raw = v[1];
    return CalibrationResult::Applied;
  }
  if (std::strcmp(name, "--envelope") == 0) {
    if (value != nullptr && std::strcmp(value, "predictive") == 0) cfg.envelope.reactive_baseline = false;
    else if (value != nullptr && std::strcmp(value, "reactive") == 0) cfg.envelope.reactive_baseline = true;
    else return CalibrationResult::BadValue;
    return CalibrationResult::Applied;
  }
  return CalibrationResult::NotMine;
}

/// After all options: every line channel needs a usable white/black span.
inline bool line_calibration_usable(const LineCalibration& c) {
  for (std::size_t i = 0; i < 3; ++i) {
    const float span = c.black[i] - c.white[i];
    if (span < 200.0f && span > -200.0f) return false;
  }
  return true;
}

}  // namespace sg
