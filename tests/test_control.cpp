// SPDX-License-Identifier: Apache-2.0
#include "stormguard/controller.hpp"
#include "stormguard/mcu_safety.hpp"
#include "stormguard/supervisor.hpp"
#include <string>

#include "test.hpp"

using namespace sg;

// ---------------------------------------------------------------- supervisor

TEST("supervisor: hazard escalation is debounced, E-stop and link loss are immediate") {
  SupervisorConfig cfg;
  Supervisor s(cfg);
  EventLog log;
  SupervisorInputs in;
  Micros t = 0;
  for (; t <= cfg.recover_hold + from_ms(20); t += from_ms(20)) s.update(in, t, log);
  CHECK(s.mode() == Mode::Normal);
  in.recommended = Mode::Severe;
  s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::Normal);  // single sample: not yet
  for (int i = 0; i < 10; ++i) s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::Severe);
  in.link_alive = false;
  s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::SafeStop);
  CHECK(s.reason() == ModeReason::LinkLoss);
  in.estop = true;
  s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::EStop);
}

TEST("supervisor: motor driver fault forces SafeStop immediately; E-stop still wins") {
  SupervisorConfig cfg;
  Supervisor s(cfg);
  EventLog log;
  SupervisorInputs in;
  Micros t = 0;
  for (; t <= cfg.recover_hold + from_ms(20); t += from_ms(20)) s.update(in, t, log);
  CHECK(s.mode() == Mode::Normal);
  in.driver_fault = true;
  s.update(in, t += from_ms(20), log);  // no debounce
  CHECK(s.mode() == Mode::SafeStop);
  CHECK(s.reason() == ModeReason::DriverFault);
  CHECK(std::string(mode_reason_name(ModeReason::DriverFault)) == "driver_fault");
  in.estop = true;
  s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::EStop);
  in.estop = false;
  in.driver_fault = false;
  // Fault cleared: recovery still needs the full hold.
  for (Micros end = t + cfg.estop_recover_hold - from_ms(100); t < end;) s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::EStop);
}

TEST("supervisor: recovery requires the lower target to hold continuously") {
  SupervisorConfig cfg;
  Supervisor s(cfg);
  EventLog log;
  SupervisorInputs in;
  in.recommended = Mode::Restricted;
  Micros t = 0;
  // Startup is SafeStop; reaching Restricted is itself a held recovery.
  for (Micros end = cfg.recover_hold + from_ms(100); t < end;) s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::Restricted);
  in.recommended = Mode::Normal;
  // Interrupted halfway: the hold restarts.
  for (Micros end = t + cfg.recover_hold / 2; t < end;) s.update(in, t += from_ms(20), log);
  in.recommended = Mode::Restricted;
  s.update(in, t += from_ms(20), log);
  in.recommended = Mode::Normal;
  for (Micros end = t + cfg.recover_hold - from_ms(100); t < end;) s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::Restricted);
  CHECK(s.recovery_remaining(t) > 0);
  for (int i = 0; i < 10; ++i) s.update(in, t += from_ms(20), log);
  CHECK(s.mode() == Mode::Normal);
  CHECK(log.next_seq() >= 2);
}

TEST("supervisor: event log ring keeps most recent entries") {
  EventLog log;
  for (int i = 0; i < 300; ++i) log.push(i, EventSeverity::Info, "x", "event %d", i);
  CHECK(log.get(0) == nullptr);
  CHECK(log.get(299) != nullptr);
  CHECK(log.get(300) == nullptr);
  const Event* e = log.get(299);
  CHECK(e && std::string(e->text) == "event 299");
}

// ---------------------------------------------------------------- controller

TEST("controller: mode caps speed and limits acceleration") {
  ControlConfig cfg;
  SpeedController c(cfg);
  ControlOutput o;
  for (int i = 0; i < 10; ++i) o = c.step(Mode::Caution, 150.0f, 0.0f, true, 0.02f);
  // 200 rpm/s * 0.2 s = 40 rpm after 10 steps.
  CHECK_NEAR(o.setpoint_rpm, 40.0, 1e-3);
  for (int i = 0; i < 200; ++i) o = c.step(Mode::Caution, 150.0f, o.setpoint_rpm, true, 0.02f);
  CHECK_NEAR(o.setpoint_rpm, cfg.max_rpm * 0.70f, 1e-3);
  CHECK_NEAR(o.cap_rpm, cfg.max_rpm * 0.70f, 1e-3);
  // Switching to Severe decelerates at >= the safe-stop rate.
  o = c.step(Mode::Severe, 150.0f, o.setpoint_rpm, true, 0.1f);
  CHECK_NEAR(o.setpoint_rpm, cfg.max_rpm * 0.70f - cfg.safe_stop_decel_rpm_s * 0.1f, 1e-3);
}

TEST("controller: PWM bounded and integrator does not wind up") {
  ControlConfig cfg;
  SpeedController c(cfg);
  ControlOutput o;
  // Wheel blocked: measured stays 0 for 5 s at full demand.
  for (int i = 0; i < 250; ++i) o = c.step(Mode::Normal, 150.0f, 0.0f, true, 0.02f);
  CHECK(o.pwm <= cfg.pwm_limit);
  // Release: when measured overshoots, PWM must fall promptly (no large stored integral).
  o = c.step(Mode::Normal, 150.0f, 200.0f, true, 0.02f);
  CHECK(o.pwm < cfg.pwm_limit);
}

TEST("controller: E-stop zeroes output; SafeStop ramps to zero then disables") {
  ControlConfig cfg;
  SpeedController c(cfg);
  ControlOutput o;
  for (int i = 0; i < 100; ++i) o = c.step(Mode::Normal, 100.0f, o.setpoint_rpm, true, 0.02f);
  o = c.step(Mode::EStop, 100.0f, 100.0f, true, 0.02f);
  CHECK_NEAR(o.pwm, 0.0, 1e-6);
  CHECK(!o.motor_enable);
  CHECK_NEAR(c.setpoint(), 0.0, 1e-6);
  for (int i = 0; i < 100; ++i) o = c.step(Mode::Normal, 100.0f, o.setpoint_rpm, true, 0.02f);
  float meas = o.setpoint_rpm;
  int steps = 0;
  while (o.motor_enable && steps < 500) {
    o = c.step(Mode::SafeStop, 100.0f, meas, true, 0.02f);
    meas = o.setpoint_rpm;
    ++steps;
  }
  CHECK(!o.motor_enable);
  // 100 rpm at 120 rpm/s -> ~0.83 s -> ~42 steps.
  CHECK(steps >= 40 && steps <= 50);
}

TEST("controller: no speed feedback -> open loop, capped at Degraded speed") {
  ControlConfig cfg;
  SpeedController c(cfg);
  ControlOutput o;
  for (int i = 0; i < 300; ++i) o = c.step(Mode::Normal, 150.0f, 0.0f, false, 0.02f);
  const float cap = cfg.max_rpm * cfg.limits[static_cast<int>(Mode::Degraded)].speed_cap;
  CHECK_NEAR(o.pwm, cfg.kff * cap, 1.0);
}

// ---------------------------------------------------------------- MCU safety

namespace {
// Leaves the MCU's start-up failsafe the way the host does: five in-order
// zero-drive commands ending at sequence `last` (STOPPED at start-up).
void prime(McuSafety& m, std::uint32_t& t, std::uint16_t last = 0) {
  for (int i = 4; i >= 0; --i) {
    m.on_command(static_cast<std::uint16_t>(last - i), false, 0, t += 20000);
    m.tick(t, false, 0);
  }
}
}  // namespace

TEST("mcu: starts in failsafe and re-arms only after consecutive zero-drive commands") {
  McuSafety m;
  std::uint32_t t = 0;
  CHECK(m.failsafe());
  // A host that asks for drive straight away is never accepted.
  for (std::uint16_t s = 1; s <= 20; ++s) {
    m.on_command(s, true, 500, t += 20000);
    m.tick(t, false, 0);
  }
  CHECK(m.failsafe());
  CHECK_EQ(m.applied(), 0);
  for (std::uint16_t s = 21; s <= 24; ++s) {
    m.on_command(s, false, 0, t += 20000);
    m.tick(t, false, 0);
  }
  CHECK(m.failsafe());
  m.on_command(25, false, 0, t += 20000);
  m.tick(t, false, 0);
  CHECK(!m.failsafe());
  m.on_command(26, true, 500, t += 20000);
  m.tick(t + 1000, false, 0);
  CHECK(m.applied() > 0);
}

TEST("mcu: command watchdog trips at 200 ms and ramps PWM down") {
  McuSafety m;
  std::uint32_t t = 0;
  prime(m, t);
  std::uint16_t s = 0;
  for (int i = 0; i < 100; ++i) {  // 1 s of 50 Hz commands, 1 kHz ticks
    if (i % 1 == 0) m.on_command(++s, true, 800, t);
    for (int k = 0; k < 20; ++k) m.tick(t += 1000, false, 800);
  }
  CHECK_EQ(m.applied(), 800);
  const std::uint32_t last_cmd = t - 20000;
  (void)last_cmd;
  // Host goes silent.
  int trip_ms = -1;
  for (int ms = 1; ms <= 1000; ++ms) {
    m.tick(t += 1000, false, 800);
    if (m.failsafe() && trip_ms < 0) trip_ms = ms;
  }
  CHECK(trip_ms > 150 && trip_ms <= 201);
  CHECK_EQ(m.applied(), 0);
  CHECK_EQ(m.failsafe_trips(), 1u);
}

TEST("mcu: duplicated sequence numbers do not feed the watchdog") {
  McuSafety m;
  std::uint32_t t = 0;
  prime(m, t);
  for (std::uint16_t s = 1; s <= 10; ++s) {
    m.on_command(s, true, 300, t += 20000);
    m.tick(t, false, 300);
  }
  CHECK(!m.failsafe());
  for (int i = 0; i < 20; ++i) {
    m.on_command(10, true, 300, t += 20000);  // stuck host repeating the same frame
    m.tick(t, false, 300);
  }
  CHECK(m.failsafe());
}

TEST("mcu: old, reordered and out-of-window frames are ignored while driving") {
  McuSafety m;
  std::uint32_t t = 0;
  prime(m, t);
  for (std::uint16_t s = 1; s <= 10; ++s) {
    m.on_command(s, true, 300, t += 20000);
    m.tick(t, false, 300);
  }
  CHECK(!m.failsafe());
  m.on_command(7, true, 900, t += 20000);    // delayed/reordered older frame
  m.on_command(500, true, 900, t += 1000);   // wild jump (another sender)
  m.tick(t, false, 300);
  CHECK_EQ(m.last_seq(), 10);
  CHECK_EQ(m.rejected(), 2u);
  // A host stuck replaying old driving frames trips the watchdog and can
  // never re-arm, even though the replayed frames are in order.
  for (int i = 0; i < 100; ++i) {
    m.on_command(static_cast<std::uint16_t>(3 + (i % 5)), true, 900, t += 20000);
    m.tick(t, false, 300);
  }
  CHECK(m.failsafe());
  CHECK_EQ(m.applied(), 0);
  // Lost frames are fine: a gap inside the window is accepted.
  McuSafety n;
  t = 0;
  prime(n, t);
  for (std::uint16_t s = 1; s <= 5; ++s) n.on_command(s, true, 300, t += 20000);
  n.tick(t, false, 0);
  n.on_command(9, true, 300, t += 20000);
  CHECK_EQ(n.last_seq(), 9);
}

TEST("mcu: sequence wraps around 65535 -> 0") {
  McuSafety m;
  std::uint32_t t = 0;
  prime(m, t, 65529);
  std::uint16_t s = 65530;
  for (int i = 0; i < 12; ++i) {
    m.on_command(s++, true, 300, t += 20000);
    m.tick(t, false, 300);
  }
  CHECK(!m.failsafe());
  CHECK_EQ(m.last_seq(), 5);
  CHECK_EQ(m.rejected(), 0u);
}

TEST("mcu: a restarted host resynchronises only through failsafe, with in-order frames") {
  McuSafety m;
  std::uint32_t t = 0;
  prime(m, t);
  for (std::uint16_t s = 1; s <= 200; ++s) {
    m.on_command(s, true, 300, t += 20000);
    m.tick(t, false, 300);
  }
  // Host restarts and begins again at 1 while the MCU is still running: ignored.
  m.on_command(1, true, 300, t += 20000);
  CHECK_EQ(m.last_seq(), 200);
  // No accepted frame for 200 ms: failsafe. Then the new stream is taken,
  // but a reordered frame restarts the count of in-order frames.
  for (int ms = 0; ms < 250; ++ms) m.tick(t += 1000, false, 0);
  CHECK(m.failsafe());
  for (int s : {1, 2, 3, 2, 4, 5, 6, 7}) {
    m.on_command(static_cast<std::uint16_t>(s), false, 0, t += 20000);
    m.tick(t, false, 0);
  }
  CHECK(m.failsafe());  // 2 after 3, then the skip to 4, restart the count: 4,5,6,7 is 4 in order
  m.on_command(8, false, 0, t += 20000);
  m.tick(t, false, 0);
  CHECK(!m.failsafe());
}

TEST("mcu: slew limit, clamp and E-stop") {
  McuSafety m;
  std::uint32_t t = 0;
  prime(m, t);
  for (std::uint16_t s = 1; s <= 6; ++s) {
    m.on_command(s, true, 0, t += 1000);
    m.tick(t, false, 0);
  }
  m.on_command(7, true, 30000, t += 1000);  // absurd request
  m.tick(t, false, 0);
  m.tick(t += 10000, false, 0);              // 10 ms later
  CHECK_EQ(m.applied(), 88);                 // 8 per ms over 1 + 10 ms
  for (int i = 0; i < 150; ++i) m.tick(t += 1000, false, 500);  // < watchdog
  CHECK_EQ(m.applied(), 1000);               // clamped to limit
  m.tick(t += 1000, true, 500);
  CHECK_EQ(m.applied(), 0);                  // E-stop: immediate
}

TEST("mcu: stall protection cuts drive until host releases") {
  McuSafety m;
  std::uint32_t t = 0;
  prime(m, t);
  std::uint16_t s = 0;
  for (int i = 0; i < 6; ++i) {
    m.on_command(++s, true, 900, t += 20000);
    m.tick(t, false, 500);
  }
  for (int ms = 0; ms < 2000; ++ms) {
    if (ms % 20 == 0) m.on_command(++s, true, 900, t);
    m.tick(t += 1000, false, 0);  // wheel blocked
  }
  CHECK(m.stalled());
  CHECK_EQ(m.applied(), 0);
  m.on_command(++s, true, 0, t += 1000);
  CHECK(!m.stalled());
}
