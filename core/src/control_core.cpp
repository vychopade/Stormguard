// SPDX-License-Identifier: Apache-2.0
#include "stormguard/control_core.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sg {

namespace {
proto::Lamp lamp_for(Mode m) {
  switch (m) {
    case Mode::Normal: return proto::Lamp::Green;
    case Mode::Caution: return proto::Lamp::Amber;
    case Mode::Restricted: return proto::Lamp::AmberFlash;
    case Mode::Degraded: return proto::Lamp::AmberFlash;
    case Mode::Severe: return proto::Lamp::Red;
    case Mode::SafeStop: return proto::Lamp::RedFlash;
    case Mode::EStop: return proto::Lamp::RedFlash;
    case Mode::Count: break;
  }
  return proto::Lamp::Off;
}
}  // namespace

ControlCore::ControlCore(const CoreConfig& cfg, DataSource source)
    : cfg_(cfg),
      source_(source),
      est_(cfg),
      hazard_(cfg),
      sup_(cfg.supervisor),
      ctl_(cfg.control),
      op_(cfg.op),
      guide_(cfg.vehicle),
      diff_(cfg.vehicle, cfg.control) {
  prev_health_.fill(Health::Missing);
}

void ControlCore::on_rwu_frame(const proto::SensorFrame& f, Micros rx) {
  if (have_rwu_ && f.seq != static_cast<std::uint16_t>(last_rwu_seq_ + 1)) ++rwu_.seq_gaps;
  have_rwu_ = true;
  last_rwu_seq_ = f.seq;
  rwu_.last_frame = rx;
  ++rwu_.frames;
  est_.ingest_weather(f, rx);
}

void ControlCore::on_sensor_frame(const proto::SensorFrame& f, Micros rx) {
  if ((f.flags2 & proto::kF2Rwu) != 0) {
    on_rwu_frame(f, rx);
    return;
  }
  if (have_frame_) {
    const auto expected = static_cast<std::uint16_t>(last_rx_seq_ + 1);
    if (f.seq != expected) ++link_.seq_gaps;
  }
  have_frame_ = true;
  last_rx_seq_ = f.seq;
  last_frame_rx_ = rx;
  link_.last_frame = rx;
  est_.ingest(f, rx);
  pending_rx_for_decision_ = rx;

  // Link round trip: the MCU echoes the last command it applied plus how long
  // it has held it, so rtt = rx - sent - hold (transport both ways + MCU
  // frame latency). Only measured once per new echo.
  if (f.cmd_seq_echo != last_echo_) {
    last_echo_ = f.cmd_seq_echo;
    const Sent& s = sent_at_[f.cmd_seq_echo % sent_at_.size()];
    if (s.seq == f.cmd_seq_echo && s.t > 0 && f.cmd_age_us < 0xFFFF) {
      const Micros rtt = rx - s.t - f.cmd_age_us;
      if (rtt >= 0 && rtt < from_seconds(1)) rtt_.record(rtt);
    }
  }
}

void ControlCore::on_decode_stats(const proto::StreamDecoder::Stats& s) {
  link_.frames_ok = s.frames_ok;
  link_.crc_errors = s.crc_errors;
  link_.framing_errors = s.framing_errors + s.overflows;
}

void ControlCore::track_health_events(Micros now) {
  for (std::size_t i = 0; i < kChannelCount; ++i) {
    const Health h = est_.channel(static_cast<Channel>(i)).health;
    if (h != prev_health_[i]) {
      const bool worse = static_cast<int>(h) > static_cast<int>(prev_health_[i]);
      if (!(prev_health_[i] == Health::Missing && h == Health::Ok)) {
        log_.push(now, worse ? EventSeverity::Warning : EventSeverity::Info, "sensor",
                  "%s: %s -> %s", channel_name(static_cast<Channel>(i)),
                  health_name(prev_health_[i]), health_name(h));
      }
      prev_health_[i] = h;
    }
  }
  const auto& a = hazard_.last();
  if (a.hazard != prev_hazard_) {
    const bool worse = static_cast<int>(a.hazard) > static_cast<int>(prev_hazard_);
    log_.push(now, worse ? EventSeverity::Warning : EventSeverity::Info, "hazard", "%s -> %s: %s",
              hazard_name(prev_hazard_), hazard_name(a.hazard), a.explanation);
    prev_hazard_ = a.hazard;
  }
  if (a.icing_predicted != prev_predicted_) {
    if (a.icing_predicted) {
      log_.push(now, EventSeverity::Warning, "prediction",
                "Icing predicted in ~%.0f s (trend %.2f C/min)", a.time_to_freeze_s,
                a.trend_c_per_min);
    } else {
      log_.push(now, EventSeverity::Info, "prediction", "Icing prediction cleared");
    }
    prev_predicted_ = a.icing_predicted;
  }
  if (a.freeze_observed != prev_freeze_) {
    if (a.freeze_observed) {
      log_.push(now, EventSeverity::Warning, "freeze",
                "Film conductivity fell %.0f%% at %.1f C: film likely frozen", a.conductivity_drop * 100.0f,
                a.surface_c);
    } else {
      log_.push(now, EventSeverity::Info, "freeze", "Film-freeze latch cleared: surface held above melt threshold");
    }
    prev_freeze_ = a.freeze_observed;
  }
}

void ControlCore::track_vehicle_events(Micros now) {
  const Guidance& g = guidance_;
  if (g.line_lost != prev_line_lost_) {
    if (g.line_lost)
      log_.push(now, EventSeverity::Critical, "line", "Track line lost for %lld ms",
                static_cast<long long>(g.line_missing_for / kMicrosPerMs));
    else
      log_.push(now, EventSeverity::Info, "line", "Track line found again");
    prev_line_lost_ = g.line_lost;
  }
  if (g.obstacle_hold != prev_hold_) {
    if (g.obstacle_hold)
      log_.push(now, EventSeverity::Warning, "obstacle", "Holding: object %.2f m ahead (margin %.2f m)",
                static_cast<double>(g.free_m + cfg_.vehicle.obstacle_margin_m),
                static_cast<double>(cfg_.vehicle.obstacle_margin_m));
    else
      log_.push(now, EventSeverity::Info, "obstacle", "Path clear: resuming");
    prev_hold_ = g.obstacle_hold;
  }
  if (g.range_fallback != prev_range_fb_) {
    if (g.range_fallback)
      log_.push(now, EventSeverity::Warning, "range", "Range sensor unusable: speed capped at %.0f rpm",
                static_cast<double>(cfg_.vehicle.range_fail_cap_rpm));
    else
      log_.push(now, EventSeverity::Info, "range", "Range sensor back: obstacle governor active");
    prev_range_fb_ = g.range_fallback;
  }
  if (est_.motor_timeout() != prev_motor_timeout_) {
    prev_motor_timeout_ = est_.motor_timeout();
    if (prev_motor_timeout_)
      log_.push(now, EventSeverity::Critical, "motor_ctl", "Motor controller command timeout: motors coasting");
  }
  const bool rwu_alive = have_rwu_ && now - rwu_.last_frame <= from_seconds(2);
  if (rwu_.alive && !rwu_alive) {
    ++rwu_.losses;
    log_.push(now, EventSeverity::Warning, "rwu",
              "Roadside weather data lost: envelope treats the road as unknown");
  } else if (!rwu_.alive && rwu_alive) {
    log_.push(now, EventSeverity::Info, "rwu", "Roadside weather data received");
  }
  rwu_.alive = rwu_alive;
}

proto::CommandFrame ControlCore::tick(Micros now) {
  const float dt = last_tick_ ? static_cast<float>(to_seconds(now - last_tick_))
                              : static_cast<float>(to_seconds(cfg_.control_period));
  last_tick_ = now;
  ++cycle_;

  // 1. Link supervision.
  const bool alive = have_frame_ && (now - last_frame_rx_) <= cfg_.supervisor.link_timeout;
  if (link_.alive && !alive) {
    ++link_.link_losses;
    link_lost_at_ = now;
    link_.last_loss_detect_ms = (now - last_frame_rx_) / kMicrosPerMs;
    log_.push(now, EventSeverity::Critical, "link",
              "Sensor link lost: no valid frame for %lld ms",
              static_cast<long long>(link_.last_loss_detect_ms));
  } else if (!link_.alive && alive && link_lost_at_ != 0) {
    log_.push(now, EventSeverity::Info, "link", "Sensor link restored after %lld ms",
              static_cast<long long>((now - link_lost_at_) / kMicrosPerMs));
  }
  link_.alive = alive;

  // 2. Perception and assessment.
  est_.refresh(now);
  const Assessment& a = hazard_.update(est_, forecast_, now);

  // 3. Mode supervision.
  const auto& ec = cfg_.envelope;
  env_ = compute_envelope(a, ec, cfg_.control,
                          ec.reactive_baseline ? EnvelopePolicy::Reactive : EnvelopePolicy::Predictive);
  const bool car = cfg_.vehicle.enabled;
  const bool wl_ok = est_.usable(Channel::WheelSpeed);
  const bool wr_ok = est_.usable(Channel::WheelSpeedR);
  const float wl = est_.channel(Channel::WheelSpeed).value;
  const float wr = est_.channel(Channel::WheelSpeedR).value;
  if (car) {
    // Guidance first: its line-lost flag is a supervisor input. "Driving"
    // uses the mode of the previous cycle (one tick of lag, 20 ms).
    line_ = est_.line_valid() && now - est_.line_updated() <= from_ms(100)
                ? read_line(est_.line_raw(), cfg_.vehicle.line, cfg_.vehicle.line_seen)
                : LineReading{};
    GuidanceInputs gi;
    gi.now = now;
    gi.driving = sup_.mode() != Mode::SafeStop && sup_.mode() != Mode::EStop &&
                 op_.mode() != DriveMode::Stopped;
    gi.demand_rpm = demand_rpm_;
    gi.manual = op_.mode() == DriveMode::Manual;
    gi.manual_forward = op_.manual_forward();
    gi.manual_turn = op_.manual_turn();
    gi.max_rpm = cfg_.control.max_rpm;
    // Lateral grip scales like the traction-limited acceleration: with the
    // envelope, mu_assumed / mu_dry; without it, the mode's accel ratio.
    const float lat_scale =
        ec.enabled ? env_.accel_scale
                   : cfg_.control.limits[static_cast<std::size_t>(sup_.mode())].accel_rpm_s /
                         std::fmax(cfg_.control.limits[0].accel_rpm_s, 1.0f);
    gi.lat_accel_max_mps2 = cfg_.vehicle.lat_accel_dry_mps2 * lat_scale;
    gi.line = line_;
    gi.range_usable = est_.usable(Channel::Range);
    gi.range_m = est_.channel(Channel::Range).value;
    gi.speed_rpm = wl_ok && wr_ok ? 0.5f * (wl + wr) : 0.0f;
    gi.accel_rpm_s = ec.enabled ? env_.accel_rpm_s : cfg_.control.limits[0].accel_rpm_s;
    guidance_ = guide_.update(gi);
  }

  SupervisorInputs in;
  in.recommended = a.recommended;
  in.link_alive = alive;
  in.estop = alive && (est_.estop_sense() || !est_.motor_power_present() || (car && est_.motor_no_power()));
  in.driver_fault = alive && est_.driver_fault();
  in.line_lost = car && op_.mode() == DriveMode::Auto && guidance_.line_lost;
  // The MCU reports its own failsafe (its command watchdog tripped, e.g.
  // because this process stalled or its frames stopped arriving). The host
  // treats that as a link loss: SAFE STOP, which latches the operating mode
  // and sends motor_enable clear, the only thing that re-arms the MCU.
  in.mcu_failsafe = alive && est_.mcu_failsafe();
  const Mode mode = sup_.update(in, now, log_);
  if (car) op_.update(mode, sup_.reason(), in.line_lost, now, log_);
  track_health_events(now);

  // 4. Control.
  proto::CommandFrame c;
  if (car) {
    track_vehicle_events(now);
    const bool both = wl_ok && wr_ok;
    // STOPPED (or just latched this cycle) brakes like SAFE STOP and then
    // de-energises the motors; the safety ladder itself is unchanged.
    const bool stopped = op_.mode() == DriveMode::Stopped;
    const Mode ctl_mode = stopped && severity(mode) < severity(Mode::SafeStop) ? Mode::SafeStop : mode;
    const bool halt = ctl_mode == Mode::SafeStop || ctl_mode == Mode::EStop;
    const float fwd_demand = halt ? 0.0f : guidance_.forward_demand_rpm;
    last_out_ = ctl_.step(ctl_mode, fwd_demand, both ? 0.5f * (wl + wr) : 0.0f, both, dt,
                          ec.enabled ? &env_ : nullptr);
    last_out_.demand_rpm = guidance_.requested_rpm;
    const float steer = halt ? 0.0f : guidance_.steer_rpm;
    wheels_ = diff_.step(last_out_.pwm, steer, wl, wr, both, dt, last_out_.motor_enable);
    if (both) odometer_m_ += std::fabs(rpm_to_mps(0.5f * (wl + wr), cfg_.vehicle.wheel_diameter_m)) * dt;
    c.pwm = static_cast<std::int16_t>(std::lround(wheels_.left));
    c.pwm_r = static_cast<std::int16_t>(std::lround(wheels_.right));
    explain_restriction(mode);
  } else {
    const auto& ws = est_.channel(Channel::WheelSpeed);
    last_out_ = ctl_.step(mode, demand_rpm_, ws.value, wl_ok, dt, ec.enabled ? &env_ : nullptr);
    c.pwm = static_cast<std::int16_t>(std::lround(last_out_.pwm));
  }
  c.seq = ++cmd_seq_;
  c.mode = static_cast<std::uint8_t>(mode);
  c.motor_enable = last_out_.motor_enable ? 1 : 0;
  c.lamp = static_cast<std::uint8_t>(lamp_for(mode));
  return c;
}

namespace {
OpResult bench_refusal() {
  OpResult r;
  r.ok = false;
  std::snprintf(r.why, sizeof r.why, "operating modes need the vehicle profile");
  return r;
}
void log_refusal(EventLog& log, Micros now, const OpResult& r) {
  if (!r.ok) log.push(now, EventSeverity::Warning, "op_refused", "%s", r.why);
}
}  // namespace

OpResult ControlCore::op_arm(Micros now) {
  if (!cfg_.vehicle.enabled) return bench_refusal();
  const OpResult r = op_.arm(sup_.mode(), sup_.reason(), sup_.recovery_remaining(now), link_.alive, now, log_);
  log_refusal(log_, now, r);
  return r;
}

OpResult ControlCore::op_disarm(Micros now) {
  if (!cfg_.vehicle.enabled) return bench_refusal();
  return op_.disarm(now, log_);
}

OpResult ControlCore::op_set_mode(DriveMode m, Micros now) {
  if (!cfg_.vehicle.enabled) return bench_refusal();
  const DriveMode before = op_.mode();
  const OpResult r = op_.set_mode(m, now, log_);
  log_refusal(log_, now, r);
  // Entering AUTO restarts the line timer (a fresh grace period) and the
  // obstacle hold; the differential loop starts from zero.
  if (r.ok && m != before && m == DriveMode::Auto) {
    guide_.reset();
    diff_.reset();
  }
  return r;
}

OpResult ControlCore::op_manual(float throttle, float turn, float speed, Micros now) {
  if (!cfg_.vehicle.enabled) return bench_refusal();
  return op_.manual(throttle, turn, speed, now, log_);
}

namespace {
const char* envelope_phrase(const Envelope& e) {
  const char* d = e.driver;
  if (std::strcmp(d, "film_frozen") == 0) return "surface film inferred frozen";
  if (std::strcmp(d, "freeze_predicted") == 0) return "elevated icing risk: surface predicted to reach 0 C";
  if (std::strcmp(d, "moisture_cold") == 0) return "moisture on a near-freezing surface";
  if (std::strcmp(d, "moisture") == 0) return "moisture on the surface";
  if (std::strcmp(d, "low_confidence") == 0) return "road weather stale or uncertain";
  if (std::strcmp(d, "wet_below_zero") == 0) return "wet surface below 0 C";
  if (std::strcmp(d, "wet") == 0) return "wet surface";
  return "road state";
}
}  // namespace

void ControlCore::explain_restriction(Mode mode) {
  DriveState& d = drive_;
  d.op = op_.status();
  const float maxr = std::fmax(cfg_.control.max_rpm, 1.0f);
  const Guidance& g = guidance_;
  d.requested_rpm = g.requested_rpm;
  const float req = std::fabs(g.requested_rpm);
  const bool manual = op_.mode() == DriveMode::Manual;

  // Each candidate limit, in rpm of forward speed magnitude.
  float permitted = req;
  ShortName binding = "none";
  const auto take = [&](float cap, const char* name) {
    if (cap >= 0.0f && cap < permitted - 0.25f) {
      permitted = cap;
      binding = name;
    }
  };
  const bool halt_ladder = mode == Mode::SafeStop || mode == Mode::EStop;
  const bool stopped = op_.mode() == DriveMode::Stopped;
  if (halt_ladder) take(0.0f, "safety_stop");
  else if (stopped) take(0.0f, "stopped");
  else {
    take(last_out_.cap_rpm, cfg_.envelope.enabled ? "envelope" : "mode_cap");
    // Guidance limits (obstacle, curve, line search, lateral, reverse): its
    // output already is the minimum, and its limiter names the binding one.
    if (std::strcmp(g.limiter, "demand") != 0) {
      const char* name = g.limiter;
      if (std::strcmp(name, "obstacle_hold") == 0) name = "obstacle";
      take(std::fabs(g.forward_demand_rpm), name);
    }
  }
  d.permitted_rpm = permitted;
  d.binding = binding;
  d.requested_pct = 100.0f * req / maxr;
  d.permitted_pct = 100.0f * permitted / maxr;

  char why[160] = {};
  const char* b = binding;
  if (std::strcmp(b, "safety_stop") == 0) {
    std::snprintf(why, sizeof why, "%s (%s)", mode_name(mode), mode_reason_name(sup_.reason()));
  } else if (std::strcmp(b, "stopped") == 0) {
    std::snprintf(why, sizeof why, "STOPPED, %s (last stop: %s)", op_.armed() ? "armed" : "not armed",
                  latch_cause_name(op_.status().latch));
  } else if (std::strcmp(b, "envelope") == 0) {
    std::snprintf(why, sizeof why, "%s; assumed mu %.2f, estimated braking %.0f%% of dry", envelope_phrase(env_),
                  // Rounded half-up like the console's toFixed(2), so both show the same μ.
                  std::round(static_cast<double>(env_.mu_assumed) * 100.0) / 100.0,
                  static_cast<double>(env_.accel_scale * 100.0f));
  } else if (std::strcmp(b, "mode_cap") == 0) {
    std::snprintf(why, sizeof why, "%s speed cap", mode_name(mode));
  } else if (std::strcmp(b, "obstacle") == 0) {
    std::snprintf(why, sizeof why, "%s %.2f m ahead; must stop within %.2f m at the envelope's braking",
                  g.obstacle_hold ? "holding: object" : "object",
                  static_cast<double>(g.free_m + cfg_.vehicle.obstacle_margin_m),
                  static_cast<double>(std::fmax(g.free_m, 0.0f)));
  } else if (std::strcmp(b, "range_sensor") == 0) {
    std::snprintf(why, sizeof why, "range sensor unusable: fixed low cap");
  } else if (std::strcmp(b, "curve") == 0) {
    std::snprintf(why, sizeof why, "curve slow-down (line offset %.2f)", static_cast<double>(line_.position));
  } else if (std::strcmp(b, "line_search") == 0) {
    std::snprintf(why, sizeof why, "line missing for %lld ms: searching at crawl speed",
                  static_cast<long long>(g.line_missing_for / kMicrosPerMs));
  } else if (std::strcmp(b, "lateral") == 0) {
    std::snprintf(why, sizeof why, "turn limited to %.2f m/s2 lateral (scaled by assumed grip)",
                  static_cast<double>(g.lat_limit_mps2));
  } else if (std::strcmp(b, "reverse_cap") == 0) {
    std::snprintf(why, sizeof why, "reverse limited: no rear obstacle sensor");
  } else if (manual && op_.status().deadman_released) {
    std::snprintf(why, sizeof why, "none (dead-man released: no drive key held)");
  } else {
    std::snprintf(why, sizeof why, "none");
  }
  std::snprintf(d.restriction, sizeof d.restriction, "Requested %.0f%%. Permitted %.0f%%. Restriction: %s.",
                static_cast<double>(d.requested_pct), static_cast<double>(d.permitted_pct), why);
}

void ControlCore::record_timing(const CycleTiming& t) {
  if (last_wake_ != 0) {
    // Jitter: deviation of the actual activation period from nominal.
    period_err_.record(std::llabs((t.wake - last_wake_) - cfg_.control_period));
  }
  last_wake_ = t.wake;
  wake_lat_.record(t.wake - t.release);
  exec_.record(t.decided - t.wake);
  d2tx_.record(t.sent - t.decided);
  if (pending_rx_for_decision_ >= 0) {
    s2d_.record(t.decided - pending_rx_for_decision_);
    pending_rx_for_decision_ = -1;
  }
  if (t.cpu >= 0) cpu_.record(t.cpu);
  if (t.sent - t.release > cfg_.control_deadline) ++deadline_misses_;
}

void ControlCore::reset_timing() {
  period_err_.reset();
  wake_lat_.reset();
  exec_.reset();
  s2d_.reset();
  d2tx_.reset();
  rtt_.reset();
  cpu_.reset();
  deadline_misses_ = 0;
  skipped_slots_ = 0;
  timer_rephases_ = 0;
}

void ControlCore::fill_snapshot(Snapshot& s) const {
  s.t = last_tick_;
  s.source = source_;
  s.cycle = cycle_;
  s.mode = sup_.mode();
  s.reason = sup_.reason();
  s.mode_since = sup_.mode_since();
  s.pending = sup_.pending_target();
  s.recovery_remaining = sup_.recovery_remaining(last_tick_);
  s.assessment = hazard_.last();
  for (std::size_t i = 0; i < kChannelCount; ++i) s.channels[i] = est_.channel(static_cast<Channel>(i));
  s.control = last_out_;
  s.pwm_applied = est_.pwm_applied();
  s.motor_power = est_.motor_power_present();
  s.estop = est_.estop_sense() || (link_.alive && !est_.motor_power_present());
  s.mcu_failsafe = est_.mcu_failsafe();
  s.driver_fault = est_.driver_fault();
  s.motor_current_a = est_.motor_current_a();
  s.envelope_enabled = cfg_.envelope.enabled;
  s.envelope = env_;
  s.car.enabled = cfg_.vehicle.enabled;
  s.car.stand_test = cfg_.vehicle.enabled && cfg_.vehicle.stand_test;
  if (s.car.enabled) {
    s.car.line = line_;
    s.car.guidance = guidance_;
    s.car.wheels = wheels_;
    s.car.left_rpm = est_.channel(Channel::WheelSpeed).value;
    s.car.right_rpm = est_.channel(Channel::WheelSpeedR).value;
    s.car.speed_mps = rpm_to_mps(0.5f * (s.car.left_rpm + s.car.right_rpm), cfg_.vehicle.wheel_diameter_m);
    s.car.odometer_m = odometer_m_;
    s.car.range_m = est_.usable(Channel::Range) ? est_.channel(Channel::Range).value : -1.0;
    s.car.pwm_applied_l = est_.pwm_applied();
    s.car.pwm_applied_r = est_.pwm_applied_r();
    s.car.motor_no_power = est_.motor_no_power();
    s.car.motor_timeout = est_.motor_timeout();
    s.car.vbat_v = est_.vbat_v();
    s.car.rwu = rwu_;
    s.drive = drive_;
    s.drive.op = op_.status_at(last_tick_);
  }
  s.forecast = forecast_;
  s.link = link_;
  s.timing.period_error = period_err_.summary();
  s.timing.wake_latency = wake_lat_.summary();
  s.timing.exec = exec_.summary();
  s.timing.sensor_to_decision = s2d_.summary();
  s.timing.decision_to_tx = d2tx_.summary();
  s.timing.link_rtt = rtt_.summary();
  s.timing.cycles = exec_.count();
  s.timing.cpu = cpu_.summary();
  s.timing.deadline_misses = deadline_misses_;
  s.timing.skipped_slots = skipped_slots_;
  s.timing.timer_rephases = timer_rephases_;
  s.timing.process_cpu_pct = process_cpu_pct_;
  s.timing.deadline = cfg_.control_deadline;
  s.timing.measured = timing_measured_;
  s.event_next = log_.next_seq();
}

}  // namespace sg
