// SPDX-License-Identifier: Apache-2.0
#include "stormguard/vehicle.hpp"

#include <cmath>
#include <memory>

#include "stormguard/control_core.hpp"
#include "test.hpp"

using namespace sg;

namespace {
std::uint16_t lvl(float darkness, const LineCalibration& c, std::size_t i) {
  return static_cast<std::uint16_t>(c.white[i] + darkness * (c.black[i] - c.white[i]));
}
LineReading line_at(float l, float m, float r) {
  CoreConfig cfg;
  const auto& c = cfg.vehicle.line;
  const std::uint16_t raw[3] = {lvl(l, c, 0), lvl(m, c, 1), lvl(r, c, 2)};
  return read_line(raw, c, cfg.vehicle.line_seen);
}
GuidanceInputs drive(Micros now, LineReading line, float range_m = 3.0f, float speed = 80.0f) {
  GuidanceInputs in;
  in.now = now;
  in.driving = true;
  in.demand_rpm = 90.0f;
  in.line = line;
  in.range_usable = true;
  in.range_m = range_m;
  in.speed_rpm = speed;
  in.accel_rpm_s = 400.0f;
  return in;
}
}  // namespace

TEST("vehicle: line position is the darkness centroid, signed left -1 / right +1") {
  CHECK_NEAR(line_at(0, 1, 0).position, 0.0, 1e-3);
  CHECK_NEAR(line_at(1, 0, 0).position, -1.0, 1e-3);
  CHECK_NEAR(line_at(0, 0, 1).position, 1.0, 1e-3);
  CHECK_NEAR(line_at(0, 0.5f, 0.5f).position, 0.5, 2e-3);
  CHECK(line_at(0, 1, 0).seen);
  CHECK(!line_at(0.1f, 0.2f, 0.1f).seen);  // all white-ish: no line
  CHECK(!line_at(1, 1, 1).seen);           // lifted car (no reflection) or cross mark
}

TEST("vehicle: inverted sensor polarity (higher on white) reads the same line") {
  // DFRobot DFR0022 may read higher on white than on black tape; the
  // calibration handles it by swapping the end points (hardware rev 4).
  LineCalibration inv;
  inv.white = {{3300.0f, 3200.0f, 3400.0f}};
  inv.black = {{400.0f, 300.0f, 500.0f}};
  const auto at = [&](float l, float m, float r) {
    const std::uint16_t raw[3] = {lvl(l, inv, 0), lvl(m, inv, 1), lvl(r, inv, 2)};
    return read_line(raw, inv, 0.45f);
  };
  CHECK_NEAR(at(0, 1, 0).position, 0.0, 1e-3);
  CHECK_NEAR(at(1, 0, 0).position, -1.0, 1e-3);
  CHECK_NEAR(at(0, 0.5f, 0.5f).position, 0.5, 2e-3);
  CHECK(at(0, 1, 0).seen);
  CHECK(!at(0, 0, 0).seen);
  CHECK_NEAR(at(0, 1, 0).darkness[1], 1.0, 1e-3);
  CHECK_NEAR(at(0, 1, 0).darkness[0], 0.0, 1e-3);
}

TEST("vehicle: stopping distance and its inverse agree; zero free distance gives zero speed") {
  const float a = 1.2f, t = 0.12f;
  for (float v : {0.05f, 0.2f, 0.46f}) {
    const float d = stopping_distance_m(v, a, t);
    CHECK_NEAR(max_speed_for_distance(d, a, t), v, 1e-4);
  }
  CHECK_EQ(max_speed_for_distance(0.0f, a, t), 0.0f);
  CHECK_EQ(max_speed_for_distance(-0.1f, a, t), 0.0f);
  // Lower assumed deceleration (icy road) -> longer stop for the same speed.
  CHECK(stopping_distance_m(0.4f, 0.2f, t) > stopping_distance_m(0.4f, 1.6f, t));
}

TEST("vehicle: steering turns toward the line and slows in curves") {
  CoreConfig cfg;
  VehicleGuidance g(cfg.vehicle);
  const Guidance straight = g.update(drive(from_ms(20), line_at(0, 1, 0)));
  CHECK_NEAR(straight.steer_rpm, 0.0, 1e-3);
  CHECK_NEAR(straight.forward_demand_rpm, 90.0, 1e-3);
  const Guidance right = g.update(drive(from_ms(40), line_at(0, 0.5f, 0.5f)));
  CHECK(right.steer_rpm > 0.0f);  // line to the right -> left wheel faster
  CHECK(right.forward_demand_rpm < straight.forward_demand_rpm);
  CHECK(std::string(right.limiter) == "curve");
}

TEST("vehicle: line lost only after the timeout, and recovers when seen") {
  CoreConfig cfg;
  VehicleGuidance g(cfg.vehicle);
  g.update(drive(from_ms(20), line_at(0, 1, 0)));
  const LineReading none = line_at(0, 0, 0);
  const Guidance coast = g.update(drive(from_ms(120), none));
  CHECK(!coast.line_lost);
  CHECK(!coast.line_search);  // a short gap (tape joint) is coasted through
  const Guidance search = g.update(drive(from_ms(400), none));
  CHECK(!search.line_lost);
  CHECK(search.line_search);
  CHECK(search.forward_demand_rpm <= cfg.vehicle.line_search_rpm + 1e-3f);
  CHECK(std::string(search.limiter) == "line_search");
  CHECK(g.update(drive(from_ms(20) + cfg.vehicle.line_lost_timeout + from_ms(20), none)).line_lost);
  const Guidance back = g.update(drive(from_ms(1200), line_at(0, 1, 0)));
  CHECK(!back.line_lost);
  CHECK(!back.line_search);
}

TEST("vehicle: stand test takes the line as centred, so AUTO drives straight without a line") {
  CoreConfig cfg;
  cfg.vehicle.stand_test = true;
  VehicleGuidance g(cfg.vehicle);
  const LineReading none = line_at(0, 0, 0);
  for (int ms = 20; ms <= 5000; ms += 20) {
    const Guidance s = g.update(drive(from_ms(ms), none));
    CHECK(!s.line_lost);
    CHECK(!s.line_search);
    CHECK_NEAR(s.steer_rpm, 0.0, 1e-3);
  }
  CHECK_NEAR(g.update(drive(from_ms(5020), none)).forward_demand_rpm, 90.0, 1e-3);
  // The obstacle governor still applies.
  CHECK(g.update(drive(from_ms(5040), none, 0.10f)).obstacle_hold);
}

TEST("vehicle: obstacle governor caps speed to the stopping distance, holds, then resumes") {
  CoreConfig cfg;
  VehicleGuidance g(cfg.vehicle);
  const LineReading on = line_at(0, 1, 0);
  // Far: no constraint below the demand.
  CHECK_NEAR(g.update(drive(from_ms(20), on, 3.0f)).forward_demand_rpm, 90.0, 1e-3);
  // Close: cap equals the speed that stops inside (range - margin).
  const Guidance near = g.update(drive(from_ms(40), on, 0.17f));
  const float a = rpm_to_mps(400.0f, cfg.vehicle.wheel_diameter_m);
  const float vmax = max_speed_for_distance(0.17f - cfg.vehicle.obstacle_margin_m, a, cfg.vehicle.obstacle_latency_s);
  CHECK_NEAR(near.forward_demand_rpm, mps_to_rpm(vmax, cfg.vehicle.wheel_diameter_m), 1e-2);
  CHECK(std::string(near.limiter) == "obstacle");
  // Inside the margin: hold.
  CHECK(g.update(drive(from_ms(60), on, 0.10f)).obstacle_hold);
  // Cleared but not yet for the hold time: still holding.
  CHECK(g.update(drive(from_ms(80), on, 1.0f)).obstacle_hold);
  CHECK(g.update(drive(from_ms(900), on, 1.0f)).obstacle_hold);
  CHECK(!g.update(drive(from_ms(1100), on, 1.0f)).obstacle_hold);
}

TEST("vehicle: a lower envelope deceleration makes the obstacle cap stricter") {
  CoreConfig cfg;
  VehicleGuidance dry(cfg.vehicle), ice(cfg.vehicle);
  auto in = drive(from_ms(20), line_at(0, 1, 0), 0.5f);
  const float dry_cap = dry.update(in).obstacle_cap_rpm;
  in.accel_rpm_s = 50.0f;
  const float ice_cap = ice.update(in).obstacle_cap_rpm;
  CHECK(ice_cap < dry_cap);
}

TEST("vehicle: unusable range sensor falls back to a fixed low cap") {
  CoreConfig cfg;
  VehicleGuidance g(cfg.vehicle);
  auto in = drive(from_ms(20), line_at(0, 1, 0));
  in.range_usable = false;
  const Guidance o = g.update(in);
  CHECK(o.range_fallback);
  CHECK_NEAR(o.forward_demand_rpm, cfg.vehicle.range_fail_cap_rpm, 1e-3);
}

TEST("vehicle: differential loop splits forward PWM symmetrically and corrects a speed difference") {
  CoreConfig cfg;
  DifferentialLoop d(cfg.vehicle, cfg.control);
  const WheelPwm s = d.step(500.0f, 0.0f, 80.0f, 80.0f, true, 0.02f, true);
  CHECK_NEAR(s.left, 500.0, 1e-3);
  CHECK_NEAR(s.right, 500.0, 1e-3);
  // Right wheel slower than left with no steer request -> right gets more PWM.
  const WheelPwm c = d.step(500.0f, 0.0f, 85.0f, 75.0f, true, 0.02f, true);
  CHECK(c.right > c.left);
  // Disabled: both wheels get the forward value, integral cleared.
  const WheelPwm off = d.step(0.0f, 20.0f, 0.0f, 0.0f, true, 0.02f, false);
  CHECK_EQ(off.left, 0.0f);
  CHECK_EQ(off.right, 0.0f);
}

TEST("vehicle: RWU frames feed weather channels only; car frames never overwrite weather") {
  CoreConfig cfg;
  apply_vehicle_profile(cfg);
  // ~1.2 MB: on the heap, because the QNX main-thread stack is far smaller than Linux's 8 MB.
  auto core_owner = std::make_unique<ControlCore>(cfg, DataSource::Simulation);
  ControlCore& core = *core_owner;
  proto::SensorFrame rwu;
  rwu.flags2 = proto::kF2Rwu;
  rwu.flags = proto::kFlagIrValid | proto::kFlagFreshIr;
  rwu.surface_ir_cC = -150;
  core.on_sensor_frame(rwu, from_ms(10));  // routed by the kF2Rwu flag
  proto::SensorFrame car;
  car.flags2 = proto::kF2Vehicle | proto::kF2EncoderRValid;
  car.flags = proto::kFlagEncoderValid | proto::kFlagMotorPowerPresent;
  car.surface_ir_cC = 2500;  // garbage in a car frame: not fresh, must be ignored
  core.on_sensor_frame(car, from_ms(20));
  core.tick(from_ms(30));
  Snapshot s;
  core.fill_snapshot(s);
  CHECK_NEAR(s.channels[static_cast<std::size_t>(Channel::SurfaceIr)].value, -1.5, 1e-3);
  CHECK_EQ(s.car.rwu.frames, 1u);
  CHECK(s.link.alive);
}

#include "stormguard/hw_calibration.hpp"

TEST("calibration options: measured car values override the defaults, bad values are refused") {
  CoreConfig c;
  CHECK(apply_calibration_option(c, "--line-white", "3100,3050,2990") == CalibrationResult::Applied);
  CHECK(apply_calibration_option(c, "--line-black", "420,380,455") == CalibrationResult::Applied);
  CHECK_NEAR(c.vehicle.line.white[1], 3050.0, 1e-3);
  CHECK_NEAR(c.vehicle.line.black[2], 455.0, 1e-3);
  CHECK(line_calibration_usable(c.vehicle.line));  // TCRT5000 polarity: white above black is fine
  CHECK(apply_calibration_option(c, "--wheel-mm", "65.5") == CalibrationResult::Applied);
  CHECK_NEAR(c.vehicle.wheel_diameter_m, 0.0655, 1e-6);
  CHECK(apply_calibration_option(c, "--track-mm", "178") == CalibrationResult::Applied);
  CHECK_NEAR(c.vehicle.track_width_m, 0.178, 1e-6);
  CHECK(apply_calibration_option(c, "--wet-raw", "150,2400") == CalibrationResult::Applied);
  CHECK_NEAR(c.wet.dry_raw, 150.0, 1e-3);
  CHECK_NEAR(c.wet.wet_raw, 2400.0, 1e-3);

  const CoreConfig before = c;
  CHECK(apply_calibration_option(c, "--line-white", "3100,3050") == CalibrationResult::BadValue);
  CHECK(apply_calibration_option(c, "--line-white", "3100,3050,5000") == CalibrationResult::BadValue);
  CHECK(apply_calibration_option(c, "--line-black", "1,2,x") == CalibrationResult::BadValue);
  CHECK(apply_calibration_option(c, "--wheel-mm", "6.5") == CalibrationResult::BadValue);  // cm, not mm
  CHECK(apply_calibration_option(c, "--track-mm", "") == CalibrationResult::BadValue);
  CHECK(apply_calibration_option(c, "--wet-raw", "2400,150") == CalibrationResult::BadValue);
  CHECK_NEAR(c.vehicle.line.white[2], before.vehicle.line.white[2], 1e-6);
  CHECK_NEAR(c.vehicle.wheel_diameter_m, before.vehicle.wheel_diameter_m, 1e-9);
  CHECK(apply_calibration_option(c, "--vehicle", "x") == CalibrationResult::NotMine);
  CHECK(apply_calibration_option(c, "--envelope", "reactive") == CalibrationResult::Applied);
  CHECK(c.envelope.reactive_baseline);
  CHECK(apply_calibration_option(c, "--envelope", "fast") == CalibrationResult::BadValue);
  CHECK(c.envelope.reactive_baseline);
  CHECK(apply_calibration_option(c, "--envelope", "predictive") == CalibrationResult::Applied);
  CHECK(!c.envelope.reactive_baseline);

  LineCalibration flat;
  flat.white = {{1000.0f, 1000.0f, 1000.0f}};
  flat.black = {{1100.0f, 3000.0f, 3000.0f}};  // left channel: only 100 counts apart
  CHECK(!line_calibration_usable(flat));

  // The calibrated values reach the line reader: white reads 0, tape reads 1.
  const std::uint16_t on_white[3] = {3100, 3050, 2990};
  const std::uint16_t on_tape[3] = {420, 380, 455};
  CHECK_NEAR(read_line(on_white, c.vehicle.line, c.vehicle.line_seen).darkness[0], 0.0, 1e-3);
  CHECK_NEAR(read_line(on_tape, c.vehicle.line, c.vehicle.line_seen).darkness[1], 1.0, 1e-3);
}
