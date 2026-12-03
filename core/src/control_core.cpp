// SPDX-License-Identifier: Apache-2.0
#include "stormguard/control_core.hpp"

#include <cmath>
#include <cstdlib>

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
      ctl_(cfg.control) {
  prev_health_.fill(Health::Missing);
}

void ControlCore::on_sensor_frame(const proto::SensorFrame& f, Micros rx) {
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
  SupervisorInputs in;
  in.recommended = a.recommended;
  in.link_alive = alive;
  in.estop = alive && (est_.estop_sense() || !est_.motor_power_present());
  in.driver_fault = alive && est_.driver_fault();
  in.mcu_failsafe = false;  // MCU failsafe is a consequence of link loss; reported, not an input
  const Mode mode = sup_.update(in, now, log_);
  track_health_events(now);

  // 4. Control.
  const auto& ws = est_.channel(Channel::WheelSpeed);
  const auto& ec = cfg_.envelope;
  env_ = compute_envelope(a, ec, cfg_.control,
                          ec.reactive_baseline ? EnvelopePolicy::Reactive : EnvelopePolicy::Predictive);
  last_out_ = ctl_.step(mode, demand_rpm_, ws.value, est_.usable(Channel::WheelSpeed), dt,
                        ec.enabled ? &env_ : nullptr);

  proto::CommandFrame c;
  c.seq = ++cmd_seq_;
  c.mode = static_cast<std::uint8_t>(mode);
  c.motor_enable = last_out_.motor_enable ? 1 : 0;
  c.pwm = static_cast<std::int16_t>(std::lround(last_out_.pwm));
  c.lamp = static_cast<std::uint8_t>(lamp_for(mode));
  return c;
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
  if (t.sent - t.release > cfg_.control_deadline) ++deadline_misses_;
}

void ControlCore::reset_timing() {
  period_err_.reset();
  wake_lat_.reset();
  exec_.reset();
  s2d_.reset();
  d2tx_.reset();
  rtt_.reset();
  deadline_misses_ = 0;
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
  s.forecast = forecast_;
  s.link = link_;
  s.timing.period_error = period_err_.summary();
  s.timing.wake_latency = wake_lat_.summary();
  s.timing.exec = exec_.summary();
  s.timing.sensor_to_decision = s2d_.summary();
  s.timing.decision_to_tx = d2tx_.summary();
  s.timing.link_rtt = rtt_.summary();
  s.timing.cycles = exec_.count();
  s.timing.deadline_misses = deadline_misses_;
  s.timing.deadline = cfg_.control_deadline;
  s.timing.measured = timing_measured_;
  s.event_next = log_.next_seq();
}

}  // namespace sg
