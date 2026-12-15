// SPDX-License-Identifier: Apache-2.0
// StormGuard car I/O + safety firmware, Raspberry Pi Pico 2 (RP2350),
// Arduino-Pico core (earlephilhower).
//
// Core 0 (safety, 1 kHz): command decode, two McuSafety instances (command
//   watchdog, slew/clamp, stall), both encoders, E-stop sense, lamps, the
//   motor driver, and 50 Hz protocol-v3 frames to QNX.
//
// Motor driver, chosen at build time:
//   default, SG_DRIVER_MOTORON=0 (env car, hardware revision 4 as ordered):
//     an L298N module driven directly by PWM. Both enable pins have 10 kOhm
//     pull-downs. If this firmware hangs, the RP2350 hardware watchdog (a
//     timer in silicon, not code) resets the chip after kWatchdogMs; on
//     reset every GPIO becomes a high-impedance input, the pull-downs take
//     ENA/ENB low and both bridges switch off.
//   SG_DRIVER_MOTORON=1 (env car_motoron): a Pololu Motoron M2T256 on I2C0
//     with its own 250 ms command timeout and a duty cap from its measured
//     VIN (not ordered for this build).
// Core 1 (perception): three line-sensor ADC channels and the VL53L1X ToF on
//   I2C1. Each core owns its own I2C controller, so a hung ToF cannot delay
//   the motor commands. Core 0 never blocks on core 1 (try-lock snapshot).
//
// Independent stop paths, outermost first: the E-stop opens the motor
// battery; the RP2350 hardware watchdog resets the chip if core 0 stalls
// for kWatchdogMs, and the L298N enable pull-downs (or the Motoron's own
// timeout) then turn the driver off; McuSafety ramps the wheels down if QNX
// is silent for 200 ms and cuts a stalled wheel after 0.5 s.
//
// Pin map: docs/hardware/WIRING_GUIDE.md (keep in sync).

#ifndef SG_DRIVER_MOTORON
#define SG_DRIVER_MOTORON 0
#endif

#include <Arduino.h>
#if SG_DRIVER_MOTORON
#include <Motoron.h>
#endif
#include <VL53L1X.h>
#include <Wire.h>
#include <pico/mutex.h>

#include <atomic>
#include <initializer_list>

#include "stormguard/mcu_safety.hpp"
#include "stormguard/protocol.hpp"

// ------------------------------------------------------------------ pins
// Hardware watchdog: core 0 feeds it every 1 ms tick. 250 ms leaves ample
// margin for the worst I2C transaction (bus timeout 3 ms) and matches the
// Motoron's command timeout.
constexpr uint32_t kWatchdogMs = 250;

constexpr uint8_t PIN_UART_TX = 0;     // -> Pi GPIO15 (RXD0)
constexpr uint8_t PIN_UART_RX = 1;     // <- Pi GPIO14 (TXD0)
constexpr uint8_t PIN_TOF_SDA = 2;     // I2C1 (core 1): VL53L1X
constexpr uint8_t PIN_TOF_SCL = 3;
#if SG_DRIVER_MOTORON
constexpr uint8_t PIN_MC_SDA = 4;      // I2C0 (core 0): Motoron M2T256
constexpr uint8_t PIN_MC_SCL = 5;
#else
// L298N: ENA/ENB carry the PWM (jumpers removed, 10k pull-downs to GND),
// IN1..IN4 the direction.
constexpr uint8_t PIN_EN[2] = {14, 17};   // ENA (left), ENB (right)
constexpr uint8_t PIN_IN_A[2] = {15, 18}; // IN1, IN3
constexpr uint8_t PIN_IN_B[2] = {16, 19}; // IN2, IN4
#endif
constexpr uint8_t PIN_LAMP_GREEN = 6;
constexpr uint8_t PIN_LAMP_AMBER = 7;
constexpr uint8_t PIN_LAMP_RED = 8;
constexpr uint8_t PIN_ENC_LA = 10;     // via 3.3k/4.7k dividers from the 5 V encoders
constexpr uint8_t PIN_ENC_LB = 11;
constexpr uint8_t PIN_ENC_RA = 12;
constexpr uint8_t PIN_ENC_RB = 13;
constexpr uint8_t PIN_MOTOR_PWR = 20;  // PC817: LOW = battery voltage present after the E-stop
constexpr uint8_t PIN_LINE[3] = {26, 27, 28};  // ADC0..2: left, centre, right

#if SG_DRIVER_MOTORON
constexpr double kCountsPerRev = 48.0 * 46.85;  // Pololu 25D 47:1, 48 CPR, x4 decode
constexpr uint16_t kMotoronTimeoutMs = 250;
constexpr int16_t kMotoronMax = 800;            // Motoron speed range is -800..800
// FIT0450 is rated 6 V (DFRobot: 3-7.5 V). Six NiMH cells read up to ~8.4 V
// off the charger, so full demand is scaled to this average motor voltage.
constexpr uint32_t kMotorMaxAvgMv = 6000;
#else
// DFRobot FIT0450: 8 pulses per motor revolution per channel (DFRobot wiki),
// x4 quadrature decode, 120:1 gearbox. RobotShop's listing says 16 pulses:
// measure on the stand (docs/hardware/COMPONENT_TESTING.md T6b) and correct this if one wheel turn
// does not read ~3840 counts.
#ifndef SG_COUNTS_PER_REV
#define SG_COUNTS_PER_REV (8.0 * 4.0 * 120.0)
#endif
constexpr double kCountsPerRev = SG_COUNTS_PER_REV;
#endif
// Wheel 1 is the left motor (M1), wheel 2 the right (M2). Flip a wheel here
// if it turns backwards for a positive command (docs/hardware/WIRING_GUIDE.md section 4).
constexpr bool kMotorFlip[2] = {true, false};   // as wired 2026-12-12: positive PWM drove both wheels backward (T11), so both flipped
constexpr bool kEncFlip[2] = {false, true};

// ------------------------------------------------------------------ core 1 -> core 0 snapshot
struct Perception {
  uint16_t line[3] = {0, 0, 0};
  bool line_ok = false;
  uint16_t tof_mm = 0;
  bool tof_ok = false;
  uint32_t tof_seq = 0;
};
static Perception g_perc;
static mutex_t g_perc_mtx;
static std::atomic<uint32_t> g_core1_beat_ms{0};
constexpr uint32_t kCore1StallMs = 500;

// ------------------------------------------------------------------ encoders (core 0 ISRs)
static volatile int32_t g_enc[2] = {0, 0};
static volatile uint8_t g_enc_state[2] = {0, 0};
static const int8_t kQuad[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
static void enc_isr_l() {
  const uint8_t s = static_cast<uint8_t>((digitalRead(PIN_ENC_LA) << 1) | digitalRead(PIN_ENC_LB));
  g_enc[0] += kQuad[(g_enc_state[0] << 2) | s];
  g_enc_state[0] = s;
}
static void enc_isr_r() {
  const uint8_t s = static_cast<uint8_t>((digitalRead(PIN_ENC_RA) << 1) | digitalRead(PIN_ENC_RB));
  g_enc[1] += kQuad[(g_enc_state[1] << 2) | s];
  g_enc_state[1] = s;
}
static int32_t enc_count(int i) {
  noInterrupts();
  const int32_t c = g_enc[i];
  interrupts();
  return kEncFlip[i] ? -c : c;
}

// ------------------------------------------------------------------ core 0 state
// FIT0450 stall current is ~2.8 A at 6 V (DFRobot), above the L298's 2 A
// continuous rating per bridge (3 A non-repetitive peak, ST datasheet) and
// the Motoron M2T256's 1.8 A (car_motoron). Neither driver limits current
// in hardware, so a stalled wheel is cut after 0.5 s instead of the 1.5 s
// default; the 3 A time-lag fuse protects against short circuits.
static sg::McuSafetyConfig car_safety_config() {
  sg::McuSafetyConfig c;
  c.stall_us = 500000;
  return c;
}
static sg::McuSafety g_safety[2] = {sg::McuSafety(car_safety_config()), sg::McuSafety(car_safety_config())};
static sg::proto::StreamDecoder g_rx;
static uint8_t g_lamp = 0;
static uint16_t g_frame_seq = 0;
static uint32_t g_next_frame_us = 0;
static int32_t g_last_enc[2] = {0, 0};
static int16_t g_drpm[2] = {0, 0};
static uint32_t g_last_tof_seq = 0;

struct MotorCtl {
  bool ok = false;           ///< initialised and answering
  bool no_power = false;
  bool fault = false;
  bool timeout = false;
  uint16_t vin_mV = 0;
  bool vin_ok = false;
  uint32_t errors = 0;
  uint32_t bad_since_ms = 0;  ///< first failed transaction of the current error run (0 = none)
};
static MotorCtl g_mcs;

static bool motor_power_present() { return digitalRead(PIN_MOTOR_PWR) == LOW; }

#if SG_DRIVER_MOTORON
static MotoronI2C g_mc(16);

static bool motoron_init() {
  g_mc.reinitialize();
  g_mc.disableCrc();  // short wires on one board; the I2C layer already acks every byte
  g_mc.clearResetFlag();
  g_mc.setCommandTimeoutMilliseconds(kMotoronTimeoutMs);
  g_mc.setErrorResponse(MOTORON_ERROR_RESPONSE_COAST);
  // McuSafety already limits slew; keep the Motoron's own ramp permissive.
  for (uint8_t m = 1; m <= 2; ++m) {
    g_mc.setMaxAcceleration(m, 0);
    g_mc.setMaxDeceleration(m, 0);
  }
  g_mc.clearMotorFaultUnconditional();
  return g_mc.getLastError() == 0;
}

/// Sends both speeds in one transaction and tracks I2C health.
static void motoron_drive(const int16_t pwm[2], bool armed) {
  int16_t s[2];
  // Average-voltage cap: scale = kMotorMaxAvgMv / VIN when VIN is higher.
  int32_t scale = 1000;
  if (g_mcs.vin_ok && g_mcs.vin_mV > kMotorMaxAvgMv)
    scale = static_cast<int32_t>(kMotorMaxAvgMv * 1000u / g_mcs.vin_mV);
  for (int i = 0; i < 2; ++i) {
    const int32_t v = armed ? static_cast<int32_t>(pwm[i]) * kMotoronMax / 1000 * scale / 1000 : 0;
    s[i] = static_cast<int16_t>(kMotorFlip[i] ? -v : v);
  }
  g_mc.setAllSpeedsNow(s[0], s[1]);
  if (g_mc.getLastError() != 0) {
    ++g_mcs.errors;
    if (g_mcs.bad_since_ms == 0) g_mcs.bad_since_ms = millis() | 1;
    g_mcs.ok = false;
  } else {
    g_mcs.bad_since_ms = 0;
    g_mcs.ok = true;
  }
}

static void motoron_poll_status(bool read_vin) {
  const uint16_t st = g_mc.getStatusFlags();
  if (g_mc.getLastError() != 0) return;
  if (st & (1u << MOTORON_STATUS_FLAG_RESET)) {
    // The controller restarted (brown-out, glitch): configure it again before
    // it accepts motion. Until then its error mask keeps the motors off.
    motoron_init();
    return;
  }
  g_mcs.no_power = st & (1u << MOTORON_STATUS_FLAG_NO_POWER);
  g_mcs.fault = st & (1u << MOTORON_STATUS_FLAG_MOTOR_FAULTING);
  g_mcs.timeout = st & (1u << MOTORON_STATUS_FLAG_COMMAND_TIMEOUT);
  if (st & (1u << MOTORON_STATUS_FLAG_COMMAND_TIMEOUT_LATCHED))
    g_mc.clearLatchedStatusFlags(1u << MOTORON_STATUS_FLAG_COMMAND_TIMEOUT_LATCHED);
  if (read_vin) {
    const uint32_t mv = g_mc.getVinVoltageMv(3300, MotoronVinSenseType::Motoron256);
    g_mcs.vin_ok = g_mc.getLastError() == 0;
    if (g_mcs.vin_ok) g_mcs.vin_mV = static_cast<uint16_t>(mv > 65535 ? 65535 : mv);
  }
}

/// A Motoron that has not answered for 100 ms is reported as a driver fault,
/// so QNX enters SAFE STOP with a reason; the Motoron coasts on its own.
static bool motor_ctl_faulted() {
  const bool silent = g_mcs.bad_since_ms != 0 && millis() - g_mcs.bad_since_ms > 100;
  return g_mcs.fault || silent;
}
#else
/// L298N: EN carries |pwm|; IN1/IN2 set the direction. pwm 0 coasts (EN
/// low, IN1 = IN2 = low), armed or not. An earlier version braked with EN
/// held at 100 %: then a single IN leg losing contact in the breadboard
/// (the L298N reads a floating input as high) drove that wheel at full
/// power while the car was meant to be stopped (seen on the stand
/// 2026-12-11 and 12-12). With EN low at zero, a lost IN leg can only drive
/// at the commanded speed and stops with the command; a lost EN leg falls to
/// the 10k pull-down. The deceleration ramp comes from McuSafety's slew.
/// The L298N has no status outputs, so it never reports a fault, VIN or a
/// timeout.
static void l298n_drive(const int16_t pwm[2], bool armed) {
  for (int i = 0; i < 2; ++i) {
    const int16_t v = kMotorFlip[i] ? static_cast<int16_t>(-pwm[i]) : pwm[i];
    if (!armed) {
      analogWrite(PIN_EN[i], 0);
      digitalWrite(PIN_IN_A[i], LOW);
      digitalWrite(PIN_IN_B[i], LOW);
      continue;
    }
    digitalWrite(PIN_IN_A[i], v > 0 ? HIGH : LOW);
    digitalWrite(PIN_IN_B[i], v < 0 ? HIGH : LOW);
    analogWrite(PIN_EN[i], abs(v));  // analogWriteRange(1000); 0 = coast, never a full-EN brake
  }
  g_mcs.ok = true;
}
static bool motor_ctl_faulted() { return false; }
#endif

static void lamps(uint32_t now_ms) {
  using sg::proto::Lamp;
  const bool blink = (now_ms / 250) % 2;
  const auto l = static_cast<Lamp>(g_lamp);
  const bool failsafe = g_safety[0].failsafe();
  digitalWrite(PIN_LAMP_GREEN, !failsafe && l == Lamp::Green);
  digitalWrite(PIN_LAMP_AMBER, !failsafe && (l == Lamp::Amber || (l == Lamp::AmberFlash && blink)));
  digitalWrite(PIN_LAMP_RED, failsafe ? blink : (l == Lamp::Red || (l == Lamp::RedFlash && blink)));
}

static int16_t clamp16(double v) {
  if (v > 32767) return 32767;
  if (v < -32768) return -32768;
  return static_cast<int16_t>(lround(v));
}

static void send_frame(uint32_t now_us, bool power) {
  using namespace sg::proto;
  static Perception p;
  if (mutex_try_enter(&g_perc_mtx, nullptr)) {
    p = g_perc;
    mutex_exit(&g_perc_mtx);
  }
  const bool core1_alive = (millis() - g_core1_beat_ms.load(std::memory_order_relaxed)) < kCore1StallMs;
  SensorFrame f;
  f.seq = g_frame_seq++;
  f.mcu_time_us = now_us;
  uint16_t flags = kFlagEncoderValid;
  if (power) flags |= kFlagMotorPowerPresent;
  else flags |= kFlagEStopSense;
  if (g_safety[0].failsafe()) flags |= kFlagMcuFailsafe;
  if (motor_ctl_faulted()) flags |= kFlagDriverFault;
  f.flags = flags;
  uint16_t f2 = kF2Vehicle | kF2EncoderRValid;
  if (core1_alive && p.line_ok) f2 |= kF2LineValid;
  if (core1_alive && p.tof_ok) f2 |= kF2TofValid;
  if (core1_alive && p.tof_seq != g_last_tof_seq) {
    f2 |= kF2FreshTof;
    g_last_tof_seq = p.tof_seq;
  }
  if (g_mcs.vin_ok) f2 |= kF2VbatValid;
  if (g_mcs.no_power) f2 |= kF2MotorNoPower;
  if (g_mcs.timeout) f2 |= kF2MotorTimeout;
  f.flags2 = f2;
  f.wheel_drpm = g_drpm[0];
  f.wheel_r_drpm = g_drpm[1];
  f.encoder_count = enc_count(0);
  f.encoder_count_r = enc_count(1);
  f.pwm_applied = g_safety[0].applied();
  f.pwm_applied_r = g_safety[1].applied();
  for (int i = 0; i < 3; ++i) f.line_raw[i] = p.line[i];
  f.tof_mm = p.tof_mm;
  f.vbat_mV = g_mcs.vin_mV;
  f.cmd_seq_echo = g_safety[0].last_seq();
  const uint32_t age = g_safety[0].command_age_us(now_us);
  f.cmd_age_us = static_cast<uint16_t>(age > 0xFFFF ? 0xFFFF : age);
  uint8_t buf[kMaxEncoded + 1];
  Serial1.write(buf, encode_sensor(f, buf, sizeof buf));
}

void setup() {
  mutex_init(&g_perc_mtx);
  pinMode(PIN_LAMP_GREEN, OUTPUT);
  pinMode(PIN_LAMP_AMBER, OUTPUT);
  pinMode(PIN_LAMP_RED, OUTPUT);
  pinMode(PIN_MOTOR_PWR, INPUT_PULLUP);  // PC817 output is open-collector
  for (uint8_t pin : {PIN_ENC_LA, PIN_ENC_LB, PIN_ENC_RA, PIN_ENC_RB}) pinMode(pin, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_LA), enc_isr_l, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_LB), enc_isr_l, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_RA), enc_isr_r, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_RB), enc_isr_r, CHANGE);

#if SG_DRIVER_MOTORON
  Wire.setSDA(PIN_MC_SDA);
  Wire.setSCL(PIN_MC_SCL);
  Wire.setClock(400000);       // Motoron: up to 400 kHz
  Wire.setTimeout(3, true);    // a stuck bus fails fast instead of blocking the safety loop
  Wire.begin();
  g_mc.setBus(&Wire);
  g_mcs.ok = motoron_init();
#else
  analogWriteFreq(20000);      // 20 kHz: inaudible (the L298N switches up to 40 kHz)
  analogWriteRange(1000);
  for (int i = 0; i < 2; ++i) {
    pinMode(PIN_IN_A[i], OUTPUT);
    pinMode(PIN_IN_B[i], OUTPUT);
    digitalWrite(PIN_IN_A[i], LOW);
    digitalWrite(PIN_IN_B[i], LOW);
    pinMode(PIN_EN[i], OUTPUT);
    analogWrite(PIN_EN[i], 0);  // off until QNX proves alive
  }
#endif

  Serial1.setTX(PIN_UART_TX);
  Serial1.setRX(PIN_UART_RX);
  Serial1.setFIFOSize(256);
  Serial1.begin(115200);
  Serial.begin(115200);  // USB: diagnostics only

  rp2040.wdt_begin(kWatchdogMs);
  g_next_frame_us = micros() + 20000;
}

void loop() {
  static uint32_t last_tick_us = micros();
  [[maybe_unused]] static uint32_t tick = 0;
  const uint32_t now = micros();

  // Bench hang test (AC-4), USB console only: 'H' freezes this loop with the
  // motor pins still driven. The Motoron must coast within its 250 ms
  // timeout (Motoron) or the RP2350 watchdog reset at kWatchdogMs turns
  // the L298N off through its enable pull-downs.
  if (Serial.available() > 0 && Serial.read() == 'H') {
    for (;;) {
    }
  }

  while (Serial1.available() > 0) {
    sg::proto::Decoded d;
    if (g_rx.push(static_cast<uint8_t>(Serial1.read()), d) && d.type == sg::proto::MsgType::Command) {
      const auto& c = d.command;
      g_safety[0].on_command(c.seq, c.motor_enable != 0, c.pwm, micros());
      g_safety[1].on_command(c.seq, c.motor_enable != 0, c.pwm_r, micros());
      g_lamp = c.lamp;
    }
  }

  if (now - last_tick_us >= 1000) {
    last_tick_us = now;
    ++tick;
    const bool power = motor_power_present() && !g_mcs.no_power;
    int16_t pwm[2];
    for (int i = 0; i < 2; ++i) pwm[i] = g_safety[i].tick(now, !power, g_drpm[i]);
    // 200 Hz motor updates (well inside the 250 ms Motoron timeout); status
    // at 50 Hz, VIN at 10 Hz. Each I2C transaction is ~0.2 ms at 400 kHz.
    const bool armed = (!g_safety[0].failsafe() && !g_safety[1].failsafe()) || pwm[0] != 0 || pwm[1] != 0;
#if SG_DRIVER_MOTORON
    if (tick % 5 == 0) motoron_drive(pwm, armed && power);
    if (tick % 20 == 7) motoron_poll_status(tick % 100 == 7);
#else
    l298n_drive(pwm, armed && power);  // GPIO only: every 1 ms tick
#endif
    lamps(now / 1000);
    rp2040.wdt_reset();
  }

  if (static_cast<int32_t>(now - g_next_frame_us) >= 0) {
    g_next_frame_us += 20000;
    for (int i = 0; i < 2; ++i) {
      const int32_t c = enc_count(i);
      g_drpm[i] = clamp16((c - g_last_enc[i]) / kCountsPerRev / (0.020 / 60.0) * 10.0);
      g_last_enc[i] = c;
    }
    send_frame(now, motor_power_present());
  }
}

// ------------------------------------------------------------------ core 1: line sensors + ToF
static VL53L1X g_tof;
static bool g_tof_up = false;

static bool tof_begin() {
  g_tof.setBus(&Wire1);
  g_tof.setTimeout(50);
  if (!g_tof.init()) return false;
  g_tof.setDistanceMode(VL53L1X::Long);          // up to ~4 m
  g_tof.setMeasurementTimingBudget(33000);       // 33 ms budget
  g_tof.startContinuous(40);                     // 25 Hz
  return true;
}

void setup1() {
  Wire1.setSDA(PIN_TOF_SDA);
  Wire1.setSCL(PIN_TOF_SCL);
  Wire1.setClock(400000);
  Wire1.setTimeout(10, true);
  Wire1.begin();
  analogReadResolution(12);
  g_tof_up = tof_begin();
}

void loop1() {
  static uint32_t next_line_us = 0, next_retry_ms = 0;
  const uint32_t now_us = micros();
  if (static_cast<int32_t>(now_us - next_line_us) >= 0) {  // 500 Hz, 4-sample average per channel
    next_line_us = now_us + 2000;
    uint16_t v[3];
    for (int i = 0; i < 3; ++i) {
      uint32_t sum = 0;
      for (int k = 0; k < 4; ++k) sum += static_cast<uint32_t>(analogRead(PIN_LINE[i]));
      v[i] = static_cast<uint16_t>(sum / 4);
    }
    mutex_enter_blocking(&g_perc_mtx);
    for (int i = 0; i < 3; ++i) g_perc.line[i] = v[i];
    g_perc.line_ok = true;
    mutex_exit(&g_perc_mtx);
  }

  static uint32_t tof_last_data_ms = millis();
  if (g_tof_up) {
    // A ToF that stops answering (wire knocked, sensor browned out) used to
    // leave dataReady() false forever with no timeout flag, so the range went
    // stale until the Pico was power-cycled (seen 2026-12-12). After 300 ms
    // without a sample (budget 33 ms, period 40 ms) re-initialise it.
    if (static_cast<int32_t>(millis() - tof_last_data_ms) > 300) {
      g_tof_up = false;
      next_retry_ms = millis();
    } else if (g_tof.dataReady()) {
      tof_last_data_ms = millis();
      const uint16_t mm = g_tof.read(false);
      const bool bus_ok = !g_tof.timeoutOccurred();
      const auto st = g_tof.ranging_data.range_status;
      // "Nothing in range" (out of bounds) is not a failure: report the 4 m
      // maximum as valid. A weak or noisy return (signal/sigma fail) could be
      // a dark object, so it is reported invalid; if that persists QNX falls
      // back to the fixed low speed cap. Checked on the real track (AC-8).
      //
      // "No echo" (SignalFail: the return stayed below the sensor's own
      // signal threshold) is what open space gives on the real track
      // (2026-12-14: an indoor room read "range unusable" whenever nothing
      // was near, so the car sat at the 40 rpm range-fallback cap). It is
      // reported as clear for kNoEchoClearMm only, not as the 4 m maximum:
      // an ESTIMATE of the distance within which the sensor still returns a
      // valid range from a dark object indoors, kept short on purpose. At
      // 1 m the obstacle governor allows more than the 110 rpm car cap even
      // at the minimum acceleration (40 rpm/s), so open-space laps are not
      // throttled, while anything that does reflect inside 1 m is ranged
      // normally. Trade-off (owner's decision, 2026-12-14): a lens that is
      // covered or dirty now reads "clear to 1 m" instead of "unusable".
      // Sigma fail (a noisy return from a real target) stays invalid.
      constexpr uint16_t kNoEchoClearMm = 1000;
      const bool no_echo = st == VL53L1X::SignalFail;
      const bool valid = bus_ok && (st == VL53L1X::RangeValid || st == VL53L1X::OutOfBoundsFail ||
                                    st == VL53L1X::RangeValidMinRangeClipped || no_echo);
      const uint16_t out = st == VL53L1X::OutOfBoundsFail ? 4000 : no_echo ? kNoEchoClearMm : mm;
      // Debounce single weak returns (signal/sigma fail): an isolated one
      // was flipping QNX into "range unusable" several times a minute on
      // the car (2026-12-12). Such a sample is withheld (no fresh flag, QNX
      // keeps the last value) until kTofBadConfirm arrive in a row (~200 ms
      // at 25 Hz), then reported invalid as before. A bus error is reported
      // at once.
      static uint8_t bad_run = 0;
      constexpr uint8_t kTofBadConfirm = 5;
      bad_run = valid ? 0 : static_cast<uint8_t>(bad_run < 255 ? bad_run + 1 : 255);
      const bool publish = valid || !bus_ok || bad_run >= kTofBadConfirm;
      mutex_enter_blocking(&g_perc_mtx);
      if (publish) {
        g_perc.tof_ok = valid;
        if (valid) g_perc.tof_mm = out;
        g_perc.tof_seq++;
      }
      mutex_exit(&g_perc_mtx);
      if (!bus_ok) g_tof_up = false;
    }
  } else if (static_cast<int32_t>(millis() - next_retry_ms) >= 0) {
    next_retry_ms = millis() + 500;
    mutex_enter_blocking(&g_perc_mtx);
    g_perc.tof_ok = false;
    mutex_exit(&g_perc_mtx);
    g_tof_up = tof_begin();
    if (g_tof_up) tof_last_data_ms = millis();
  }
  g_core1_beat_ms.store(millis(), std::memory_order_relaxed);
}
