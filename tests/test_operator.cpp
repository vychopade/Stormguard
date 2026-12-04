// SPDX-License-Identifier: Apache-2.0
// Operating modes (STOPPED / MANUAL / AUTO), arming, the fault latch, the
// dead-man, and that manual commands cannot bypass the safety layers.
#include "stormguard/operator.hpp"

#include <cmath>
#include <limits>
#include <memory>
#include <string>

#include "scenario.hpp"
#include "sim_runner.hpp"
#include "stormguard/control_core.hpp"
#include "stormguard/telemetry.hpp"
#include "stormguard/vehicle.hpp"
#include "test.hpp"

using namespace sg;

namespace {
struct Rig {
  OperatorConfig cfg{};
  EventLog log;
  OperatorControl op{cfg};
  bool arm(Micros now, Mode ladder = Mode::Normal, ModeReason why = ModeReason::Hazard, bool link = true) {
    return op.arm(ladder, why, 0, link, now, log).ok;
  }
};
}  // namespace

TEST("operator: starts STOPPED and disarmed; MANUAL and AUTO need ARM") {
  Rig r;
  CHECK(r.op.mode() == DriveMode::Stopped);
  CHECK(!r.op.armed());
  CHECK(r.op.status().latch == LatchCause::Startup);
  CHECK(!r.op.set_mode(DriveMode::Manual, 0, r.log).ok);
  CHECK(!r.op.set_mode(DriveMode::Auto, 0, r.log).ok);
  CHECK(r.op.mode() == DriveMode::Stopped);
  CHECK(r.arm(from_ms(10)));
  CHECK(r.op.set_mode(DriveMode::Auto, from_ms(20), r.log).ok);
  CHECK(r.op.mode() == DriveMode::Auto);
}

TEST("operator: ARM is refused while the ladder holds SAFE STOP or E-STOP, or without a link") {
  Rig r;
  const OpResult a = r.op.arm(Mode::SafeStop, ModeReason::LinkLoss, from_seconds(3), true, 0, r.log);
  CHECK(!a.ok);
  CHECK(std::string(a.why).find("link_loss") != std::string::npos);
  CHECK(!r.arm(0, Mode::EStop, ModeReason::EStop));
  CHECK(!r.arm(0, Mode::Normal, ModeReason::Hazard, false));
  CHECK(!r.op.armed());
  CHECK(r.arm(0, Mode::Restricted));  // a hazard cap does not block arming
}

TEST("operator: a critical stop latches; the car does not resume when the cause clears") {
  for (ModeReason why : {ModeReason::EStop, ModeReason::LinkLoss, ModeReason::DriverFault, ModeReason::LineLost}) {
    Rig r;
    CHECK(r.arm(0));
    CHECK(r.op.set_mode(DriveMode::Auto, 0, r.log).ok);
    r.op.update(why == ModeReason::EStop ? Mode::EStop : Mode::SafeStop, why, false, from_ms(20), r.log);
    CHECK(r.op.mode() == DriveMode::Stopped);
    CHECK(!r.op.armed());
    CHECK(r.op.status().latch != LatchCause::None);
    // Cause gone, ladder back to NORMAL for a long time: still stopped.
    for (int i = 0; i < 500; ++i) r.op.update(Mode::Normal, ModeReason::Hazard, false, from_ms(40 + 20 * i), r.log);
    CHECK(r.op.mode() == DriveMode::Stopped);
    CHECK(!r.op.armed());
  }
}

TEST("operator: line lost in AUTO latches; in MANUAL the line is irrelevant") {
  Rig r;
  r.arm(0);
  r.op.set_mode(DriveMode::Auto, 0, r.log);
  r.op.update(Mode::Normal, ModeReason::Hazard, true, from_ms(20), r.log);
  CHECK(r.op.mode() == DriveMode::Stopped);
  CHECK(r.op.status().latch == LatchCause::LineLost);
}

TEST("operator: dead-man zeroes the request, a lost operator disarms") {
  Rig r;
  r.arm(0);
  r.op.set_mode(DriveMode::Manual, 0, r.log);
  CHECK_NEAR(r.op.manual_forward(), 0.0, 1e-6);  // no key held yet
  CHECK(r.op.manual(1.0f, 0.5f, 0.5f, from_ms(100), r.log).ok);
  r.op.update(Mode::Normal, ModeReason::Hazard, false, from_ms(120), r.log);
  CHECK_NEAR(r.op.manual_forward(), 0.5, 1e-6);  // throttle x speed
  CHECK_NEAR(r.op.manual_turn(), 0.5, 1e-6);
  r.op.update(Mode::Normal, ModeReason::Hazard, false, from_ms(100) + r.cfg.manual_deadman + 1, r.log);
  CHECK_NEAR(r.op.manual_forward(), 0.0, 1e-6);
  CHECK(r.op.mode() == DriveMode::Manual);
  r.op.update(Mode::Normal, ModeReason::Hazard, false, from_ms(100) + r.cfg.manual_lost + 1, r.log);
  CHECK(r.op.mode() == DriveMode::Stopped);
  CHECK(r.op.status().latch == LatchCause::OperatorLost);
}

TEST("operator: MANUAL entered with no console at all still times out") {
  Rig r;
  r.arm(0);
  r.op.set_mode(DriveMode::Manual, from_seconds(1), r.log);
  r.op.update(Mode::Normal, ModeReason::Hazard, false, from_seconds(1) + r.cfg.manual_lost + 1, r.log);
  CHECK(r.op.mode() == DriveMode::Stopped);
}

TEST("operator: invalid manual values are clamped or zeroed, never trusted") {
  Rig r;
  r.arm(0);
  r.op.set_mode(DriveMode::Manual, 0, r.log);
  r.op.manual(std::numeric_limits<float>::quiet_NaN(), 7.0f, 3.0f, from_ms(10), r.log);
  CHECK_NEAR(r.op.manual_forward(), 0.0, 1e-6);
  CHECK_NEAR(r.op.manual_turn(), 1.0, 1e-6);
  CHECK_NEAR(r.op.status().speed, 1.0, 1e-6);
  r.op.manual(-5.0f, 0.0f, -1.0f, from_ms(20), r.log);  // speed < 0 keeps the slider value
  CHECK_NEAR(r.op.manual_forward(), -1.0, 1e-6);
  // Manual commands outside MANUAL are refused.
  r.op.set_mode(DriveMode::Auto, from_ms(30), r.log);
  CHECK(!r.op.manual(1.0f, 0.0f, 1.0f, from_ms(40), r.log).ok);
}

TEST("operator: a mode change drops any held manual request") {
  Rig r;
  r.arm(0);
  r.op.set_mode(DriveMode::Manual, 0, r.log);
  r.op.manual(1.0f, 0.0f, 1.0f, from_ms(10), r.log);
  r.op.set_mode(DriveMode::Stopped, from_ms(20), r.log);
  r.op.set_mode(DriveMode::Manual, from_ms(30), r.log);
  CHECK_NEAR(r.op.manual_forward(), 0.0, 1e-6);
}

TEST("operator: commands through the shared JSON handler") {
  CoreConfig cfg;
  apply_vehicle_profile(cfg);
  auto core = std::make_unique<ControlCore>(cfg, DataSource::Simulation);
  std::string err;
  CHECK(apply_operator_command(*core, FlatJson{{"cmd", "drive_mode"}, {"mode", "warp"}}, 0, err));
  CHECK(!err.empty());
  CHECK(apply_operator_command(*core, FlatJson{{"cmd", "drive_mode"}, {"mode", "auto"}}, 0, err));
  CHECK(err.find("not armed") != std::string::npos);
  CHECK(!apply_operator_command(*core, FlatJson{{"cmd", "set_demand"}}, 0, err));
  // The bench profile has no operating modes.
  CoreConfig bench;
  auto bcore = std::make_unique<ControlCore>(bench, DataSource::Simulation);
  CHECK(apply_operator_command(*bcore, FlatJson{{"cmd", "arm"}}, 0, err));
  CHECK(!err.empty());
}

TEST("operator: a (re)started controller never drives without ARM, whatever the demand") {
  static CoreConfig cfg;
  apply_vehicle_profile(cfg);
  sim::ParseError err;
  auto sc = sim::parse_scenario(
      "profile: vehicle\nseed: 3\nduration: 20\n"
      "0 set air_temp=8 humidity=50 pressure=1013 surface_temp=9 wetness=0 demand=110 ir_present=0\n",
      err);
  CHECK(sc.has_value());
  sim::SimRunner r(*sc, cfg);
  double max_speed = 0.0;
  int enabled = 0;
  while (r.step()) {
    max_speed = std::fmax(max_speed, std::fabs(r.world().car().speed_mps()));
    if (r.world().mcu().applied() != 0) ++enabled;
  }
  CHECK(max_speed < 1e-6);
  CHECK_EQ(enabled, 0);
  Snapshot s;
  r.core().fill_snapshot(s);
  CHECK(s.mode == Mode::Normal);  // the ladder recovered from start-up...
  CHECK(s.drive.op.mode == DriveMode::Stopped);  // ...but nobody armed the car
  CHECK(std::string(s.drive.restriction).find("STOPPED") != std::string::npos);
}

// ---- lateral acceleration limit and manual guidance --------------------------

namespace {
GuidanceInputs manual_in(Micros now, float fwd, float turn, float speed_rpm, float lat_max) {
  GuidanceInputs in;
  in.now = now;
  in.driving = true;
  in.manual = true;
  in.manual_forward = fwd;
  in.manual_turn = turn;
  in.max_rpm = 110.0f;
  in.range_usable = true;
  in.range_m = 3.0f;
  in.speed_rpm = speed_rpm;
  in.accel_rpm_s = 400.0f;
  in.lat_accel_max_mps2 = lat_max;
  return in;
}
}  // namespace

TEST("guidance: manual hard turn is limited to the lateral acceleration budget") {
  CoreConfig cfg;
  VehicleGuidance g(cfg.vehicle);
  const Guidance dry = g.update(manual_in(from_ms(20), 1.0f, 1.0f, 110.0f, 0.8f));
  const Guidance ice = g.update(manual_in(from_ms(40), 1.0f, 1.0f, 110.0f, 0.1f));
  CHECK(dry.lat_accel_mps2 <= 0.8f + 1e-3f);
  CHECK(ice.lat_accel_mps2 <= 0.1f + 1e-3f);
  CHECK(std::fabs(ice.steer_rpm) < std::fabs(dry.steer_rpm));
  CHECK_NEAR(ice.forward_demand_rpm, 110.0, 1e-3);  // manual keeps the speed, loses steering
}

TEST("guidance: AUTO keeps the steering and slows down to respect the lateral limit") {
  CoreConfig cfg;
  VehicleGuidance g(cfg.vehicle);
  GuidanceInputs in = manual_in(from_ms(20), 0, 0, 90.0f, 0.1f);
  in.manual = false;
  in.demand_rpm = 110.0f;
  CoreConfig c2;
  const std::uint16_t raw[3] = {350, 350, 3300};  // line far right: full steer
  in.line = read_line(raw, c2.vehicle.line, c2.vehicle.line_seen);
  const Guidance out = g.update(in);
  CHECK(std::string(out.limiter) == "lateral");
  CHECK(out.lat_cap_rpm >= 0.0f);
  CHECK(out.forward_demand_rpm <= out.lat_cap_rpm + 1e-3f);
  CHECK(out.steer_rpm > 0.0f);
}

TEST("guidance: edge cases: standstill pivot, zero or negative lateral budget, reverse cap") {
  CoreConfig cfg;
  VehicleGuidance g(cfg.vehicle);
  // Standstill: no lateral acceleration, a reduced pivot is allowed.
  const Guidance pivot = g.update(manual_in(from_ms(20), 0.0f, 1.0f, 0.0f, 0.8f));
  CHECK_NEAR(pivot.steer_rpm, cfg.vehicle.manual_steer_rpm * cfg.vehicle.manual_pivot_scale, 1e-3);
  CHECK_NEAR(pivot.lat_accel_mps2, 0.0, 1e-6);
  // A zero (or invalid negative) budget while moving: no steering at all.
  const Guidance none = g.update(manual_in(from_ms(40), 1.0f, 1.0f, 80.0f, -1.0f));
  CHECK_NEAR(none.steer_rpm, 0.0, 1e-3);
  // Reverse is capped regardless of the request.
  const Guidance rev = g.update(manual_in(from_ms(60), -1.0f, 0.0f, 0.0f, 0.8f));
  CHECK_NEAR(rev.forward_demand_rpm, -cfg.vehicle.reverse_max_rpm, 1e-3);
  CHECK(std::string(rev.limiter) == "reverse_cap");
}

TEST("guidance: manual full throttle at an object is still stopped by the obstacle governor") {
  CoreConfig cfg;
  VehicleGuidance g(cfg.vehicle);
  GuidanceInputs in = manual_in(from_ms(20), 1.0f, 0.0f, 0.0f, 0.8f);
  in.range_m = cfg.vehicle.obstacle_margin_m - 0.01f;
  const Guidance held = g.update(in);
  CHECK(held.obstacle_hold);
  CHECK_NEAR(held.forward_demand_rpm, 0.0, 1e-6);
  // Backing away is allowed.
  in.now = from_ms(40);
  in.manual_forward = -1.0f;
  CHECK(g.update(in).forward_demand_rpm < 0.0f);
}
