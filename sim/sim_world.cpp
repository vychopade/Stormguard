// SPDX-License-Identifier: Apache-2.0
#include "sim_world.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace sg::sim {
namespace {

constexpr double kCountsPerRev = 48.0 * 46.85;  // 48 CPR encoder on a 46.85:1 gearbox
constexpr double kNoLoadRpm = 155.0;            // at 12 V, light wheel load
constexpr Micros kUsPerByte = 87;               // 115200 baud, 8N1
constexpr Micros kDriverLatency = 300;          // UART FIFO + driver wake-up (model)
constexpr std::uint32_t kMcuClockOffset = 123456;

std::int16_t to_i16(double v) {
  return static_cast<std::int16_t>(std::lround(std::clamp(v, -32768.0, 32767.0)));
}
std::uint16_t to_u16(double v) {
  return static_cast<std::uint16_t>(std::lround(std::clamp(v, 0.0, 65535.0)));
}

}  // namespace

FaultKind fault_kind_from(const std::string& s) {
  if (s == "stale") return FaultKind::Stale;
  if (s == "invalid") return FaultKind::Invalid;
  if (s == "spike") return FaultKind::Spike;
  if (s == "stuck") return FaultKind::Stuck;
  if (s == "offset") return FaultKind::Offset;
  if (s == "disconnect") return FaultKind::Disconnect;
  return FaultKind::None;
}

const char* fault_kind_name(FaultKind k) {
  switch (k) {
    case FaultKind::None: return "none";
    case FaultKind::Stale: return "stale";
    case FaultKind::Invalid: return "invalid";
    case FaultKind::Spike: return "spike";
    case FaultKind::Stuck: return "stuck";
    case FaultKind::Offset: return "offset";
    case FaultKind::Disconnect: return "disconnect";
  }
  return "?";
}

SimWorld::SimWorld(std::uint64_t seed) : rng_(seed) { contact_c_ = truth_.surface_c; }

double* SimWorld::field(const std::string& key) {
  if (key == "air_temp") return &truth_.air_temp_c;
  if (key == "humidity") return &truth_.humidity_pct;
  if (key == "pressure") return &truth_.pressure_hpa;
  if (key == "surface_temp") return &truth_.surface_c;
  if (key == "wetness") return &truth_.wetness;
  if (key == "emissivity") return &truth_.emissivity;
  if (key == "freeze_model") return &truth_.freeze_model;
  return nullptr;
}

SimWorld::Ramp* SimWorld::ramp_for(const std::string& key) {
  if (key == "air_temp") return &r_air_;
  if (key == "humidity") return &r_rh_;
  if (key == "pressure") return &r_p_;
  if (key == "surface_temp") return &r_surf_;
  if (key == "wetness") return &r_wet_;
  return nullptr;
}

SensorFault* SimWorld::fault_for(const std::string& t) {
  if (t == "bme" || t == "air") return &f_bme_;
  if (t == "surface_ir" || t == "ir") return &f_ir_;
  if (t == "surface_contact" || t == "contact") return &f_contact_;
  if (t == "wetness" || t == "wet") return &f_wet_;
  if (t == "encoder") return &f_enc_;
  return nullptr;
}

bool SimWorld::set(const std::string& key, double value) {
  double* f = field(key);
  if (!f) return false;
  *f = value;
  if (Ramp* r = ramp_for(key)) r->active = false;  // emissivity/freeze_model are set-only
  if (key == "surface_temp") contact_c_ = truth_.skin_c = value;  // a "set" means already equilibrated
  return true;
}

bool SimWorld::ramp(const std::string& key, double target, double over_s, Micros now) {
  double* f = field(key);
  if (!f) return false;
  Ramp* r = ramp_for(key);
  r->active = true;
  r->from = *f;
  r->to = target;
  r->t0 = now;
  r->t1 = now + from_seconds(std::max(over_s, 0.001));
  return true;
}

bool SimWorld::fault(const std::string& target, FaultKind kind, double duration_s, double param,
                     Micros now) {
  if (target == "link") {
    if (kind == FaultKind::Stale || kind == FaultKind::Disconnect) {
      link_drop(duration_s, now);
      return true;
    }
    if (kind == FaultKind::Spike || kind == FaultKind::Invalid) {
      link_corrupt(param > 0 ? param : 0.02, duration_s, now);
      return true;
    }
    return false;
  }
  SensorFault* f = fault_for(target);
  if (!f || kind == FaultKind::None) return false;
  f->kind = kind;
  f->until = duration_s > 0 ? now + from_seconds(duration_s) : 0;
  f->offset = param;
  f->stuck_latched = false;
  return true;
}

bool SimWorld::clear_fault(const std::string& target) {
  if (target == "link") {
    link_drop_until_ = 0;
    corrupt_until_ = 0;
    return true;
  }
  if (target == "all") {
    for (auto* f : {&f_bme_, &f_ir_, &f_contact_, &f_wet_, &f_enc_}) *f = SensorFault{};
    link_drop_until_ = corrupt_until_ = 0;
    return true;
  }
  SensorFault* f = fault_for(target);
  if (!f) return false;
  *f = SensorFault{};
  return true;
}

std::string SimWorld::active_faults() const {
  std::ostringstream o;
  const std::pair<const char*, const SensorFault*> list[] = {
      {"bme", &f_bme_}, {"surface_ir", &f_ir_}, {"surface_contact", &f_contact_},
      {"wetness", &f_wet_}, {"encoder", &f_enc_}};
  for (const auto& [name, f] : list) {
    if (f->kind != FaultKind::None) o << name << ':' << fault_kind_name(f->kind) << ' ';
  }
  if (link_drop_until_ > last_step_) o << "link:drop ";
  if (corrupt_until_ > last_step_) o << "link:corrupt ";
  std::string s = o.str();
  if (!s.empty()) s.pop_back();
  return s;
}

void SimWorld::apply_ramps(Micros now) {
  const std::pair<Ramp*, double*> rs[] = {{&r_air_, &truth_.air_temp_c},
                                          {&r_rh_, &truth_.humidity_pct},
                                          {&r_p_, &truth_.pressure_hpa},
                                          {&r_surf_, &truth_.surface_c},
                                          {&r_wet_, &truth_.wetness}};
  for (const auto& [r, v] : rs) {
    if (!r->active) continue;
    if (now >= r->t1) {
      *v = r->to;
      r->active = false;
    } else {
      const double k = static_cast<double>(now - r->t0) / static_cast<double>(r->t1 - r->t0);
      *v = r->from + (r->to - r->from) * k;
    }
  }
}

void SimWorld::physics(double dt) {
  // Contact probe: first-order lag behind the surface (thermal mass + tape).
  // Film phase change (opt-in): freezing holds the skin at the freezing
  // point until the film is solid; melting likewise on the way up.
  double skin_target = truth_.surface_c;
  if (truth_.freeze_model > 0.5 && truth_.wetness > 0.15) {
    constexpr double kFreezeS = 40.0, kMeltS = 25.0, kPlateauC = -0.1;
    if (truth_.surface_c < 0.0) truth_.ice_fraction = std::min(1.0, truth_.ice_fraction + dt / kFreezeS);
    else if (truth_.surface_c > 0.3) truth_.ice_fraction = std::max(0.0, truth_.ice_fraction - dt / kMeltS);
    if (truth_.ice_fraction > 0.0 && truth_.ice_fraction < 1.0) {
      skin_target = truth_.surface_c < 0.0 ? std::max(truth_.surface_c, kPlateauC) : std::min(truth_.surface_c, 0.1);
    }
  } else if (truth_.wetness <= 0.15) {
    truth_.ice_fraction = 0.0;
  }
  if (truth_.freeze_model > 0.5) {
    // The film's skin relaxes toward the substrate once the latent heat is
    // spent, rather than jumping (film + tile thermal mass, ~8 s).
    truth_.skin_c += (skin_target - truth_.skin_c) * (1.0 - std::exp(-dt / 8.0));
  } else {
    truth_.skin_c = truth_.surface_c;
  }
  constexpr double kProbeTau = 12.0;
  contact_c_ += (truth_.skin_c - contact_c_) * (1.0 - std::exp(-dt / kProbeTau));

  // Wheel drive: first-order response to applied PWM; coasts when power is cut.
  const bool powered = !truth_.estop_pressed;
  const double target = powered ? kNoLoadRpm * safety_.applied() / 1000.0 : 0.0;
  const double tau = powered ? 0.12 : 0.45;
  motor_rpm_ += (target - motor_rpm_) * (1.0 - std::exp(-dt / tau));
  truth_.wheel_rpm = motor_rpm_;
  encoder_pos_ += motor_rpm_ / 60.0 * kCountsPerRev * dt;
}

bool SimWorld::sample_channel(SensorFault& f, double truth_value, double sigma, double& out,
                              bool& valid, Micros now) {
  if (f.kind != FaultKind::None && f.until != 0 && now >= f.until) f = SensorFault{};
  valid = true;
  double v = truth_value + noise(sigma);
  switch (f.kind) {
    case FaultKind::None: break;
    case FaultKind::Stale: return false;  // no new sample produced
    case FaultKind::Invalid:
    case FaultKind::Disconnect: valid = false; break;
    case FaultKind::Spike:
      if (std::uniform_real_distribution<double>(0, 1)(rng_) < 0.25) {
        v += (std::uniform_real_distribution<double>(0, 1)(rng_) < 0.5 ? -1 : 1) *
             (f.offset != 0 ? f.offset : 15.0);
      }
      break;
    case FaultKind::Stuck:
      if (!f.stuck_latched) {
        f.stuck_value = v;
        f.stuck_latched = true;
      }
      v = f.stuck_value;
      break;
    case FaultKind::Offset: v += f.offset; break;
  }
  out = v;
  return true;
}

void SimWorld::emit_frame(Micros now) {
  using namespace proto;
  cur_.seq = frame_seq_++;
  cur_.mcu_time_us = static_cast<std::uint32_t>(now) + kMcuClockOffset;
  // Fresh bits are per-frame; validity bits persist from the last sample.
  cur_.flags &= static_cast<std::uint16_t>(~(kFlagFreshBme | kFlagFreshIr | kFlagFreshContact | kFlagFreshWet));
  const auto set_flag = [&](std::uint16_t bit, bool on) {
    cur_.flags = static_cast<std::uint16_t>(on ? (cur_.flags | bit) : (cur_.flags & ~bit));
  };
  double v = 0;
  bool valid = true;
  if (now >= next_bme_) {
    next_bme_ = now + from_ms(1000);
    double t = 0, h = 0, p = 0;
    bool vt = true, vh = true, vp = true;
    const bool f1 = sample_channel(f_bme_, truth_.air_temp_c, 0.05, t, vt, now);
    // Humidity and pressure share the BME280 fault state but not spikes.
    h = std::clamp(truth_.humidity_pct + noise(0.4), 0.0, 100.0);
    p = truth_.pressure_hpa + noise(0.08);
    vh = vp = vt;
    if (f1) {
      cur_.air_temp_cC = to_i16(t * 100);
      cur_.humidity_cPct = to_u16(h * 100);
      cur_.pressure_dhPa = to_u16(p * 10);
      set_flag(kFlagBmeValid, vt && vh && vp);
      set_flag(kFlagFreshBme, true);
    }
  }
  if (now >= next_ir_) {
    next_ir_ = now + from_ms(100);
    // Blackbody-equivalent reading: eps*T_s^4 + (1-eps)*T_air^4 (kelvin).
    const double ts = truth_.skin_c + 273.15, tb = truth_.air_temp_c + 273.15;
    const double e = std::clamp(truth_.emissivity, 0.5, 1.0);
    const double read_c = std::sqrt(std::sqrt(e * ts * ts * ts * ts + (1.0 - e) * tb * tb * tb * tb)) - 273.15;
    if (sample_channel(f_ir_, read_c, 0.08, v, valid, now)) {
      cur_.surface_ir_cC = to_i16(v * 100);
      set_flag(kFlagIrValid, valid);
      set_flag(kFlagFreshIr, true);
    }
  }
  if (now >= next_contact_) {
    next_contact_ = now + from_ms(1000);
    if (sample_channel(f_contact_, contact_c_, 0.03, v, valid, now)) {
      v = std::round(v * 16.0) / 16.0;  // DS18B20 12-bit resolution, 0.0625 C
      cur_.surface_contact_cC = to_i16(v * 100);
      set_flag(kFlagContactValid, valid);
      set_flag(kFlagFreshContact, true);
    }
  }
  if (now >= next_wet_) {
    next_wet_ = now + from_ms(100);
    // Ice conducts far less than liquid water: a frozen film reads nearly dry.
    const double conductive = truth_.wetness * (1.0 - 0.85 * truth_.ice_fraction);
    if (sample_channel(f_wet_, 300.0 + 2300.0 * conductive, 25.0, v, valid, now)) {
      cur_.wet_raw = to_u16(std::clamp(v, 0.0, 4095.0));
      set_flag(kFlagWetValid, valid);
      set_flag(kFlagFreshWet, true);
    }
  }
  // Encoder: speed from count delta over the frame interval (20 ms).
  const auto count = static_cast<std::int32_t>(std::floor(encoder_pos_));
  const std::int32_t delta = count - last_enc_count_;
  last_enc_count_ = count;
  double rpm = delta / kCountsPerRev / (0.020 / 60.0);
  bool enc_valid = true;
  double rpm_out = rpm;
  if (!sample_channel(f_enc_, rpm, 0.0, rpm_out, enc_valid, now)) {
    rpm_out = 0;  // stale encoder reads as stopped
  }
  cur_.wheel_drpm = to_i16(rpm_out * 10);
  cur_.encoder_count = count;
  set_flag(kFlagEncoderValid, enc_valid);

  set_flag(kFlagMotorPowerPresent, !truth_.estop_pressed);
  set_flag(kFlagEStopSense, truth_.estop_pressed);
  set_flag(kFlagMcuFailsafe, safety_.failsafe());
  const std::uint32_t mcu_now = static_cast<std::uint32_t>(now) + kMcuClockOffset;
  cur_.pwm_applied = safety_.applied();
  cur_.cmd_seq_echo = safety_.last_seq();
  const std::uint32_t age = safety_.command_age_us(mcu_now);
  cur_.cmd_age_us = static_cast<std::uint16_t>(std::min<std::uint32_t>(age, 0xFFFF));
  // Armature model for the Pololu #4865 (12 V, 1.8 A stall, 0.10 A / 170 rpm
  // no-load): I = (V*duty - Ke*w) / R, clamped at the DRV8874 current limit
  // set on the bench (about 1.47 A). Deterministic: no noise term, so the
  // seeded scenarios and their exact replays are unaffected.
  {
    constexpr double kR = 12.0 / 1.8, kKe = (12.0 - 0.10 * kR) / 170.0, kLimit = 1.47;
    const double volts = std::abs(safety_.applied()) / 1000.0 * 12.0;
    double i = truth_.estop_pressed ? 0.0 : std::max(0.0, (volts - kKe * std::abs(motor_rpm_)) / kR);
    if (volts > 0 && !truth_.estop_pressed) i = std::max(i, 0.10 * volts / 12.0);
    cur_.motor_current_mA = static_cast<std::uint16_t>(std::lround(std::min(i, kLimit) * 1000.0));
    set_flag(kFlagCurrentValid, true);
  }

  std::uint8_t buf[kMaxEncoded + 1];
  const std::size_t n = encode_sensor(cur_, buf, sizeof buf);
  push_bytes(to_host_, buf, n, now, true);
}

void SimWorld::mcu_step(Micros now) {
  const std::uint32_t mcu_now = static_cast<std::uint32_t>(now) + kMcuClockOffset;
  while (!to_mcu_.empty() && to_mcu_.front().first <= now) {
    proto::Decoded d;
    if (mcu_rx_.push(to_mcu_.front().second, d) && d.type == proto::MsgType::Command) {
      safety_.on_command(d.command.seq, d.command.motor_enable != 0, d.command.pwm, mcu_now);
    }
    to_mcu_.pop_front();
  }
  safety_.tick(mcu_now, truth_.estop_pressed, static_cast<std::int16_t>(cur_.wheel_drpm));
  if (now >= next_frame_) {
    next_frame_ += from_ms(20);
    if (next_frame_ <= now) next_frame_ = now + from_ms(20);
    emit_frame(now);
  }
}

void SimWorld::step(Micros now) {
  const double dt = last_step_ ? to_seconds(now - last_step_) : 0.001;
  last_step_ = now;
  apply_ramps(now);
  physics(dt);
  mcu_step(now);
}

void SimWorld::push_bytes(std::deque<std::pair<Micros, std::uint8_t>>& q, const std::uint8_t* b,
                          std::size_t n, Micros now, bool to_host) {
  if (now < link_drop_until_) return;  // cable effectively disconnected
  Micros& free_at = to_host ? tx_free_host_ : tx_free_mcu_;
  Micros t = std::max(now, free_at);
  const bool corrupt = now < corrupt_until_;
  for (std::size_t i = 0; i < n; ++i) {
    t += kUsPerByte;
    std::uint8_t byte = b[i];
    if (corrupt && std::uniform_real_distribution<double>(0, 1)(rng_) < corrupt_rate_) {
      byte ^= static_cast<std::uint8_t>(1u << std::uniform_int_distribution<int>(0, 7)(rng_));
    }
    q.emplace_back(t + kDriverLatency, byte);
  }
  free_at = t;
}

std::size_t SimWorld::host_read(std::uint8_t* buf, std::size_t cap, Micros now) {
  std::size_t n = 0;
  while (n < cap && !to_host_.empty() && to_host_.front().first <= now) {
    buf[n++] = to_host_.front().second;
    to_host_.pop_front();
  }
  return n;
}

void SimWorld::host_write(const std::uint8_t* buf, std::size_t n, Micros now) {
  push_bytes(to_mcu_, buf, n, now, false);
}

}  // namespace sg::sim
