// SPDX-License-Identifier: Apache-2.0
// All tunable thresholds in one place. Defaults are chosen for the bench
// prototype (a road tile observed over minutes), not for a production vehicle;
// see docs/HAZARD_MODEL.md for the reasoning behind each value.
#pragma once

#include <array>
#include <cstdint>

#include "stormguard/types.hpp"

namespace sg {

struct ChannelLimits {
  float min = 0.0f;        ///< physically plausible range (inclusive)
  float max = 0.0f;
  float max_step = 0.0f;   ///< largest believable change between samples (spike gate), 0 = off
  Micros stale_after = 0;  ///< freshness budget
};

struct HazardConfig {
  // Surface temperature thresholds (degC).
  float freeze_margin_c = 1.0f;       ///< IcingPossible when surface <= this
  float ice_c = 0.0f;                 ///< IcingLikely when wet and surface <= this
  float clear_above_c = 3.0f;         ///< cold factor reaches 0 above this

  // Wetness: normalised 0..1, with hysteresis.
  float wet_on = 0.35f;
  float wet_off = 0.20f;
  float wet_ema_alpha = 0.15f;        ///< per sample at 50 Hz ~ 0.13 s time constant

  // Dew point proximity for frost risk (surface - dewpoint <= this).
  float dew_margin_c = 0.5f;

  // Redundant surface sensors must agree within this (degC).
  float surface_agreement_c = 2.5f;
  float ir_weight = 0.65f;            ///< IR sees the skin; contact probe lags

  // Contact-probe lag. Without the optional IR sensor (the car as built has
  // none) the surface temperature is a DS18B20 taped to the tile, which
  // trails the skin like a first-order lag. 12 s is an ESTIMATE (the value
  // the simulator uses for the taped probe); measure it on the real tile
  // with a step into the freezer (docs/CALIBRATION.md) and set it here.
  // 0 disables the compensation. The cap bounds the correction when the
  // fitted slope is steep or noisy.
  float contact_lag_tau_s = 12.0f;
  float contact_lag_max_c = 1.5f;

  // IR emissivity correction. The MLX90614 reports a blackbody-equivalent
  // temperature (factory emissivity 1.0, left unchanged in EEPROM). Water,
  // ice and glazed/stone tile are 0.90-0.97, so the sensor also sees a share
  // of radiation reflected from the surroundings; at 0 C under 20 C room air
  // that reads about +1 C warm, i.e. it hides ice. Corrected in software with
  // the air temperature as the reflected (background) temperature, so the
  // value is set once here and verified against an ice-water bath.
  float ir_emissivity = 0.95f;        ///< 1.0 disables the correction

  // Phase-change (film freeze) detection. A conductive wetness sensor reads
  // a frozen film as nearly dry, so a threshold-only model would *relax* at
  // the moment the water turns to ice. A freeze is inferred when a film that
  // was wet loses most of its conductivity while the surface is at or below
  // freeze_detect_max_c. Latched until the surface is clearly above
  // freezing for melt_clear_hold.
  float freeze_detect_max_c = 0.5f;
  float freeze_conductivity_drop = 0.5f;  ///< fraction of the wet peak that must be lost
  Micros freeze_lookback = from_seconds(180);
  float melt_clear_c = 1.5f;
  Micros melt_clear_hold = from_seconds(15);  ///< bench value, like recover_hold
  float plateau_max_slope_c_per_min = 0.15f;  ///< latent-heat plateau: |trend| below this near 0 C

  // Trend prediction.
  Micros trend_window = from_seconds(45);
  Micros trend_min_span = from_seconds(15);
  float prediction_horizon_s = 600.0f; ///< warn if 0 C crossing predicted within this
  float trend_min_slope_c_per_min = 0.05f;
  Micros prediction_clear_hold = from_seconds(10);

  // Forecast.
  Micros forecast_max_age = from_seconds(3 * 3600);
  float forecast_precip_prob_on = 0.5f;

  // Confidence below this forces Degraded.
  float min_confidence = 0.5f;
  // With neither surface temperature nor film data: true on the bench (the
  // sensors are local, so losing all of them is a failure: SAFE STOP); false
  // on the car, where road weather is remote, advisory V2I data and its loss
  // is handled by DEGRADED plus the envelope's uncertainty penalty.
  bool no_awareness_stops = true;
};

struct SupervisorConfig {
  Micros escalate_debounce = from_ms(200);
  Micros recover_hold = from_seconds(5);      ///< bench value; production would be minutes
  Micros estop_recover_hold = from_seconds(2);
  Micros link_timeout = from_ms(150);         ///< ~7 missed 50 Hz frames
};

struct ModeLimits {
  float speed_cap = 1.0f;     ///< fraction of operator demand
  float accel_rpm_s = 400.0f; ///< setpoint slew limit
};

struct ControlConfig {
  float max_rpm = 150.0f;         ///< wheel rpm at full demand (47:1 25D motor: 160 rpm no-load @12 V)
  float kp = 2.0f;                ///< pwm per rpm error
  float ki = 6.0f;                ///< pwm per rpm*s
  float kff = 6.2f;               ///< feed-forward pwm per rpm
  float pwm_limit = 1000.0f;
  float safe_stop_decel_rpm_s = 120.0f;
  std::array<ModeLimits, static_cast<std::size_t>(Mode::Count)> limits{{
      {1.00f, 400.0f},  // Normal
      {0.70f, 200.0f},  // Caution
      {0.45f, 120.0f},  // Restricted
      {0.35f, 100.0f},  // Degraded
      {0.25f, 80.0f},   // Severe
      {0.00f, 120.0f},  // SafeStop
      {0.00f, 1000.0f}, // EStop (motor power is physically removed)
  }};
};

/// Adaptive safety envelope (see envelope.hpp). The mu values are assumed
/// class values within published ranges for asphalt (dry ~0.7-0.9, wet
/// ~0.4-0.6, ice ~0.05-0.15), not measurements.
struct EnvelopeConfig {
  float mu_dry = 0.8f;
  float mu_wet = 0.5f;
  float mu_ice = 0.1f;
  float film_evidence_full = 0.6f;     ///< moisture evidence treated as a full film (wet itself always is)
  float lookahead_s = 600.0f;          ///< same horizon as the icing prediction
  float uncertainty_weight = 0.6f;     ///< 0 ignores confidence, 1 = full lean to worst case at zero confidence
  float nominal_accel_rpm_s = 400.0f;  ///< dry-road acceleration limit
  float min_accel_rpm_s = 40.0f;
  bool enabled = true;                 ///< false: fixed per-mode caps only (the original behaviour)
  bool reactive_baseline = false;      ///< true: run the reactive baseline policy (for A/B comparison)
};

/// Per-channel reflectance calibration for the 3-channel line sensor
/// (12-bit ADC). Either polarity works: QRE1113 reads higher on black, other
/// sensors may read higher on white (the car uses TCRT5000 boards). Measured on the real
/// track surface; the defaults are the QRE1113 values used by the simulator.
struct LineCalibration {
  std::array<float, 3> white{{350.0f, 350.0f, 350.0f}};
  std::array<float, 3> black{{3300.0f, 3300.0f, 3300.0f}};
};

/// The two-wheel car (docs/VEHICLE.md). Disabled for the single-wheel bench
/// configuration, which all bench scenarios use.
struct VehicleConfig {
  bool enabled = false;
  // Stand test (sg-controld --stand): the car is on blocks with no line
  // under the sensors. AUTO then drives straight at the line-following
  // speed with the line taken as centred, so the wheel, encoder, watchdog
  // and timing tests (docs/hardware) can run for minutes without a held key.
  // Everything else is unchanged: ARM and a mode select are still needed,
  // and the envelope, obstacle governor and MCU limits still apply.
  // Never use it off the stand: the car does not follow a line.
  bool stand_test = false;
  float wheel_diameter_m = 0.066f;   ///< TT wheel, ~65-66 mm (estimate); measure the kit wheel
  float track_width_m = 0.15f;       ///< estimate for the home-made two-plate chassis; measure tyre centres after assembly
  // Line following.
  LineCalibration line{};
  float line_seen = 0.45f;           ///< normalised darkness on any channel that counts as "line seen"
  float steer_kp_rpm = 30.0f;        ///< wheel-speed difference (rpm, each side) per unit of line position
  float steer_kd_rpm_s = 1.5f;       ///< per unit of position change per second
  float steer_max_rpm = 45.0f;
  float steer_ki = 3.0f;             ///< differential-loop PI gains (pwm per rpm, per rpm*s)
  float steer_kp = 2.0f;
  float curve_slowdown = 0.45f;      ///< forward speed scale at |position| = 1 is 1 - this
  // Line loss: a short gap (tape joint, glare) is coasted through; after
  // line_search_after the car searches at crawl speed, steering toward the
  // side the line was last seen on; after line_lost_timeout in total it
  // stops (AUTO -> STOPPED, latched). Bounded: at line_search_rpm (0.09 m/s
  // with 66 mm wheels) the search covers at most ~6 cm.
  Micros line_lost_timeout = from_ms(900);
  Micros line_search_after = from_ms(150);
  float line_search_rpm = 25.0f;
  float line_search_steer = 0.8f;    ///< fraction of steer_max_rpm toward the last-seen side
  // Lateral acceleration limit a_lat = v * omega, omega = (v_l - v_r) / track.
  // 0.8 m/s^2 on a dry surface is an ESTIMATE for this table-top car (TT
  // tyres on poster board), chosen so a 0.25 m radius curve is allowed at
  // the 0.38 m/s cap (v^2/r = 0.58 m/s^2). It scales with mu_assumed/mu_dry
  // (traction-limited, like the acceleration limit), so on assumed ice the
  // car turns ~8x more gently. Validate in the track tests (AC-7).
  float lat_accel_dry_mps2 = 0.8f;
  // Manual driving.
  float manual_steer_rpm = 35.0f;    ///< wheel-speed difference (each side) at full turn
  float manual_pivot_scale = 0.5f;   ///< turn authority at standstill (pivot), 0..1
  float reverse_max_rpm = 30.0f;     ///< 0.10 m/s: the ToF only looks forward, so reverse stays slow
  // Obstacle governor.
  float obstacle_margin_m = 0.12f;   ///< stop this far short of the object
  float obstacle_latency_s = 0.12f;  ///< sensing + control + actuation, used in the stopping distance
  float obstacle_resume_m = 0.10f;   ///< extra clearance needed before driving off again
  Micros obstacle_clear_hold = from_seconds(1);
  float range_fail_cap_rpm = 40.0f;  ///< speed cap while the range sensor is unusable
};

/// Operating modes and arming (operator.hpp, docs/OPERATING_MODES.md).
struct OperatorConfig {
  // The console streams manual commands at 20 Hz while a key/button is held
  // (dashboard Drive panel). 300 ms is 6 missed commands: the request drops
  // to zero (dead-man). 1.5 s without any command means the operator or the
  // network is gone: STOPPED and disarmed.
  Micros manual_deadman = from_ms(300);
  Micros manual_lost = from_ms(1500);
};

struct WetCalibration {
  float dry_raw = 300.0f;   ///< ADC counts with the plate dry
  float wet_raw = 2600.0f;  ///< ADC counts with a continuous water film
};

struct CoreConfig {
  std::array<ChannelLimits, kChannelCount> channels{{
      {-40.0f, 60.0f, 3.0f, from_seconds(3)},     // AirTemp (BME280 updated ~1 Hz)
      {0.0f, 100.0f, 15.0f, from_seconds(3)},     // Humidity
      {800.0f, 1100.0f, 5.0f, from_seconds(3)},   // Pressure
      {-40.0f, 60.0f, 4.0f, from_ms(600)},        // SurfaceIr (~10 Hz)
      {-40.0f, 60.0f, 2.0f, from_seconds(3)},     // SurfaceContact (DS18B20 ~1 Hz)
      {0.0f, 1.2f, 0.0f, from_ms(600)},           // Wetness (~10 Hz)
      {-400.0f, 400.0f, 0.0f, from_ms(150)},      // WheelSpeed (every frame)
      {-400.0f, 400.0f, 0.0f, from_ms(150)},      // WheelSpeedR (car, every frame)
      {0.0f, 4.5f, 0.0f, from_ms(500)},           // Range (VL53L1X ~20-50 Hz; 4 m max)
  }};
  HazardConfig hazard{};
  EnvelopeConfig envelope{};
  SupervisorConfig supervisor{};
  ControlConfig control{};
  VehicleConfig vehicle{};
  OperatorConfig op{};
  WetCalibration wet{};
  Micros control_period = from_ms(20);  ///< 50 Hz
  Micros control_deadline = from_ms(5); ///< release -> command written
  /// Consecutive cycles whose wake latency sits above the deadline but under
  /// one period before sg-controld re-arms its timer onto a fresh grid
  /// (TimerPhaseGuard). 25 cycles = 0.5 s at 50 Hz: long enough that a
  /// burst of real overload does not trigger it, short enough that a timer
  /// that lost phase (QNX VM, 2026-12-05: 1941 of 2200 cycles late) recovers
  /// within a second.
  std::uint32_t timer_rephase_cycles = 25;
};

/// Turns a bench config into the car config: vehicle on, network-fed weather
/// channels get a 2 s freshness budget (RWU frames arrive at 10 Hz over
/// Wi-Fi), and the speed range suits a table-top track.
inline void apply_vehicle_profile(CoreConfig& c) {
  c.vehicle.enabled = true;
  for (Channel ch : {Channel::SurfaceIr, Channel::Wetness})
    c.channels[static_cast<std::size_t>(ch)].stale_after = from_seconds(2);
  c.control.max_rpm = 110.0f;  // 0.38 m/s with 66 mm wheels; FIT0450 160 rpm no-load at 6 V
  c.hazard.no_awareness_stops = false;
}

}  // namespace sg
