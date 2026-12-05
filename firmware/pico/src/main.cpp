// SPDX-License-Identifier: Apache-2.0
// StormGuard I/O + safety firmware for Raspberry Pi Pico 2 (RP2350),
// Arduino-Pico core (earlephilhower). BENCH build (env pico2): one wheel
// with a DRV8874 and the weather sensors on one board (hardware revision 2).
// The car uses car.cpp, the Roadside Weather Unit rwu.cpp.
//
// Core 0: safety-critical loop at 1 kHz: command decode, McuSafety (command
//         watchdog, slew/clamp, stall), motor PWM, encoder speed, E-stop sense,
//         50 Hz sensor frames to the QNX host.
// Core 1: slow sensor acquisition (I2C, 1-Wire, ADC). A hung sensor bus can
//         delay only core 1; core 0 keeps enforcing the safety limits.
//
// The protocol and McuSafety sources are the same files the QNX build and the
// simulator use (core/src), compiled in via platformio.ini.
//
// Pin map: docs/hardware/WIRING_GUIDE.md (keep in sync).

#include <Arduino.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include <Wire.h>
#include <pico/mutex.h>

#include <atomic>

#include "stormguard/mcu_safety.hpp"
#include "stormguard/protocol.hpp"
#include "weather_sensors.hpp"

// ------------------------------------------------------------------ pins
constexpr uint8_t PIN_UART_TX = 0;     // -> Pi GPIO15 (RXD0), physical pin 10
constexpr uint8_t PIN_UART_RX = 1;     // <- Pi GPIO14 (TXD0), physical pin 8
constexpr uint8_t PIN_I2C_SDA = 4;     // BME280 + MLX90614 or MLX90632
constexpr uint8_t PIN_I2C_SCL = 5;
constexpr uint8_t PIN_ENC_A = 10;      // via 10k/20k divider from 5 V encoder
constexpr uint8_t PIN_ENC_B = 11;
constexpr uint8_t PIN_LAMP_GREEN = 13;
constexpr uint8_t PIN_LAMP_AMBER = 14;
constexpr uint8_t PIN_LAMP_RED = 15;
// Motor driver: Pololu #4035 DRV8874 carrier in PH/EN mode (PMODE tied to GND).
constexpr uint8_t PIN_DRV_EN = 16;     // EN: PWM duty
constexpr uint8_t PIN_DRV_PH = 17;     // PH: direction
constexpr uint8_t PIN_DRV_SLEEP = 19;  // SLEEP (active low): low = outputs off. Also feeds VREF on the carrier.
constexpr uint8_t PIN_MOTOR_PWR = 20;  // digital in, pull-up: LOW = 12 V present after the E-stop (PC817 optocoupler)
constexpr uint8_t PIN_WET_EXCITE = 21; // powers the rain plate module only while sampling
constexpr uint8_t PIN_ONEWIRE = 22;    // DS18B20, 4.7k pull-up to 3V3
constexpr uint8_t PIN_WET_ADC = 26;    // ADC0 <- rain module AO
constexpr uint8_t PIN_DRV_CS = 27;     // ADC1 <- DRV8874 CS (carrier 2.49k to GND: ~1.13 V/A)
constexpr uint8_t PIN_DRV_FAULT = 28;  // digital in, pull-up: FAULT is open-drain, active low


// DRV8874 IPROPI gain 455 uA/A into the carrier's 2.49k CS resistor.
constexpr float kCsVoltsPerAmp = 455e-6f * 2490.0f;  // ~1.133 V/A
constexpr double kCountsPerRev = 48.0 * 46.85;  // Pololu 25D 47:1 with 48 CPR encoder

// ------------------------------------------------------------------ shared sensor state (core1 -> core0)
struct SensorState {
  float air_c = 0, rh = 0, p_hpa = 0;
  float ir_c = 0;
  float contact_c = 0;
  uint16_t wet_raw = 0;
  uint16_t motor_mA = 0;
  bool current_ok = false;
  bool bme_ok = false, ir_ok = false, contact_ok = false, wet_ok = false;
  uint32_t bme_seq = 0, ir_seq = 0, contact_seq = 0, wet_seq = 0;
};
static SensorState g_sensors;
static mutex_t g_sensor_mtx;
// Core 1 writes this at the end of every loop1() pass. Core 0 uses it to tell
// a stalled sensor core from a quiet one (32-bit aligned: atomic on Cortex-M33).
static std::atomic<uint32_t> g_core1_beat_ms{0};
constexpr uint32_t kCore1StallMs = 1000;

// ------------------------------------------------------------------ encoder (core 0 ISR)
static volatile int32_t g_enc = 0;
static volatile uint8_t g_enc_state = 0;
static void enc_isr() {
  // Full quadrature decode: 4 counts per encoder cycle (48 CPR => 48 counts/rev of motor).
  static const int8_t table[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  const uint8_t s = static_cast<uint8_t>((digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B));
  g_enc += table[(g_enc_state << 2) | s];
  g_enc_state = s;
}

// ------------------------------------------------------------------ core 0 state
static sg::McuSafety g_safety;
static sg::proto::StreamDecoder g_rx;
static uint8_t g_lamp = 0;
static uint16_t g_frame_seq = 0;
static uint32_t g_next_frame_us = 0;
static int32_t g_last_enc = 0;
static int16_t g_wheel_drpm = 0;
static uint32_t g_last_seen[4] = {0, 0, 0, 0};  // last forwarded sensor seq numbers

static bool motor_power_present() { return digitalRead(PIN_MOTOR_PWR) == LOW; }  // optocoupler pulls low
static bool driver_fault() { return digitalRead(PIN_DRV_FAULT) == LOW; }

/// DRV8874 PH/EN: EN low brakes (both low-side FETs on), so pwm 0 actively
/// stops the wheel. SLEEP is held high only while the MCU is armed (or still
/// ramping down after a failsafe trip) and motor power is present; otherwise
/// the bridge is off (Hi-Z).
/// SLEEP also sets VREF (carrier 10k pull-up plus our 10k to GND = SLEEP/2),
/// so the hardware current limit exists only while the driver is awake.
static void motor_apply(int16_t pwm, bool armed, bool power_present) {
  const bool awake = armed && power_present;
  if (!awake || pwm == 0) analogWrite(PIN_DRV_EN, 0);
  digitalWrite(PIN_DRV_SLEEP, awake ? HIGH : LOW);
  if (!awake || pwm == 0) return;
  digitalWrite(PIN_DRV_PH, pwm > 0 ? HIGH : LOW);
  analogWrite(PIN_DRV_EN, abs(pwm));  // analogWriteRange set to 1000
}

static void lamps(uint32_t now_ms) {
  using sg::proto::Lamp;
  const bool blink = (now_ms / 250) % 2;
  const auto l = static_cast<Lamp>(g_lamp);
  const bool failsafe = g_safety.failsafe();
  // In failsafe the MCU shows red flashing regardless of what the host asked.
  digitalWrite(PIN_LAMP_GREEN, !failsafe && l == Lamp::Green);
  digitalWrite(PIN_LAMP_AMBER, !failsafe && (l == Lamp::Amber || (l == Lamp::AmberFlash && blink)));
  digitalWrite(PIN_LAMP_RED, failsafe ? blink : (l == Lamp::Red || (l == Lamp::RedFlash && blink)));
}

static int16_t clamp16(double v) {
  if (v > 32767) return 32767;
  if (v < -32768) return -32768;
  return static_cast<int16_t>(lround(v));
}

static void send_frame(uint32_t now_us, bool power_present) {
  using namespace sg::proto;
  SensorFrame f;
  f.seq = g_frame_seq++;
  f.mcu_time_us = now_us;
  // Never block the safety core on core 1: if the snapshot lock is busy, send
  // the previous snapshot (its fresh bits are then not set again, so the host
  // still sees true sample ages).
  static SensorState s;
  if (mutex_try_enter(&g_sensor_mtx, nullptr)) {
    s = g_sensors;
    mutex_exit(&g_sensor_mtx);
  }
  // A stalled core 1 (hung bus, driver bug) must not leave old values marked
  // valid: after kCore1StallMs every sensor is reported invalid.
  // Both sides use millis(): mixing micros()/1000 (wraps every ~71.6 min)
  // with millis() (wraps every ~49.7 days) would declare core 1 dead after
  // the first micros() wrap.
  const bool core1_alive = (millis() - g_core1_beat_ms.load(std::memory_order_relaxed)) < kCore1StallMs;
  if (!core1_alive) s.bme_ok = s.ir_ok = s.contact_ok = s.wet_ok = s.current_ok = false;
  uint16_t flags = 0;
  if (s.bme_ok) flags |= kFlagBmeValid;
  if (s.ir_ok) flags |= kFlagIrValid;
  if (s.contact_ok) flags |= kFlagContactValid;
  if (s.wet_ok) flags |= kFlagWetValid;
  flags |= kFlagEncoderValid;
  if (power_present) flags |= kFlagMotorPowerPresent;
  else flags |= kFlagEStopSense;
  if (g_safety.failsafe()) flags |= kFlagMcuFailsafe;
  if (driver_fault()) flags |= kFlagDriverFault;
  if (s.current_ok) flags |= kFlagCurrentValid;
  if (s.bme_seq != g_last_seen[0]) { flags |= kFlagFreshBme; g_last_seen[0] = s.bme_seq; }
  if (s.ir_seq != g_last_seen[1]) { flags |= kFlagFreshIr; g_last_seen[1] = s.ir_seq; }
  if (s.contact_seq != g_last_seen[2]) { flags |= kFlagFreshContact; g_last_seen[2] = s.contact_seq; }
  if (s.wet_seq != g_last_seen[3]) { flags |= kFlagFreshWet; g_last_seen[3] = s.wet_seq; }
  f.flags = flags;
  f.air_temp_cC = clamp16(s.air_c * 100.0);
  f.humidity_cPct = static_cast<uint16_t>(constrain(s.rh * 100.0f, 0.0f, 10000.0f));
  f.pressure_dhPa = static_cast<uint16_t>(constrain(s.p_hpa * 10.0f, 0.0f, 65535.0f));
  f.surface_ir_cC = clamp16(s.ir_c * 100.0);
  f.surface_contact_cC = clamp16(s.contact_c * 100.0);
  f.wet_raw = s.wet_raw;
  f.wheel_drpm = g_wheel_drpm;
  noInterrupts();
  f.encoder_count = g_enc;
  interrupts();
  f.pwm_applied = g_safety.applied();
  f.cmd_seq_echo = g_safety.last_seq();
  const uint32_t age = g_safety.command_age_us(now_us);
  f.cmd_age_us = static_cast<uint16_t>(age > 0xFFFF ? 0xFFFF : age);
  f.motor_current_mA = s.motor_mA;
  uint8_t buf[kMaxEncoded + 1];
  const size_t n = encode_sensor(f, buf, sizeof buf);
  Serial1.write(buf, n);
}

// ------------------------------------------------------------------ core 0
void setup() {
  mutex_init(&g_sensor_mtx);
  pinMode(PIN_DRV_SLEEP, OUTPUT);
  digitalWrite(PIN_DRV_SLEEP, LOW);  // bridge off until the host proves alive (carrier also pulls SLEEP low)
  pinMode(PIN_DRV_PH, OUTPUT);
  digitalWrite(PIN_DRV_PH, LOW);
  pinMode(PIN_DRV_EN, OUTPUT);
  analogWriteFreq(20000);       // 20 kHz: inaudible, within the DRV8874's 100 kHz PWM limit
  analogWriteRange(1000);
  analogWrite(PIN_DRV_EN, 0);
  pinMode(PIN_DRV_FAULT, INPUT_PULLUP);
  pinMode(PIN_LAMP_GREEN, OUTPUT);
  pinMode(PIN_LAMP_AMBER, OUTPUT);
  pinMode(PIN_LAMP_RED, OUTPUT);
  pinMode(PIN_MOTOR_PWR, INPUT_PULLUP);  // optocoupler output is open-collector
  pinMode(PIN_ENC_A, INPUT);
  pinMode(PIN_ENC_B, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), enc_isr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), enc_isr, CHANGE);

  Serial1.setTX(PIN_UART_TX);
  Serial1.setRX(PIN_UART_RX);
  Serial1.setFIFOSize(256);
  Serial1.begin(115200);
  Serial.begin(115200);  // USB: diagnostics only

  rp2040.wdt_begin(500);  // hardware watchdog: firmware hang => reset => SLEEP low (bridge off)
  g_next_frame_us = micros() + 20000;
}

void loop() {
  static uint32_t last_tick_us = micros();
  const uint32_t now = micros();

  while (Serial1.available() > 0) {
    sg::proto::Decoded d;
    if (g_rx.push(static_cast<uint8_t>(Serial1.read()), d) && d.type == sg::proto::MsgType::Command) {
      g_safety.on_command(d.command.seq, d.command.motor_enable != 0, d.command.pwm, micros());
      g_lamp = d.command.lamp;
    }
  }

  if (now - last_tick_us >= 1000) {
    last_tick_us = now;
    const bool power = motor_power_present();
    const int16_t pwm = g_safety.tick(now, !power, g_wheel_drpm);
    // In failsafe McuSafety ramps the duty down first; the bridge sleeps once it reaches zero.
    motor_apply(pwm, !g_safety.failsafe() || pwm != 0, power);
    lamps(now / 1000);
    rp2040.wdt_reset();
  }

  if (static_cast<int32_t>(now - g_next_frame_us) >= 0) {
    g_next_frame_us += 20000;
    noInterrupts();
    const int32_t enc = g_enc;
    interrupts();
    const int32_t delta = enc - g_last_enc;
    g_last_enc = enc;
    g_wheel_drpm = clamp16(delta / kCountsPerRev / (0.020 / 60.0) * 10.0);
    send_frame(now, motor_power_present());
  }
}

// ------------------------------------------------------------------ core 1: sensors
static OneWire g_ow(PIN_ONEWIRE);
static DallasTemperature g_ds(&g_ow);

static Bme280 g_bme;

void setup1() {
  Wire.setSDA(PIN_I2C_SDA);
  Wire.setSCL(PIN_I2C_SCL);
  Wire.setClock(100000);   // MLX90614 SMBus maximum
  Wire.setTimeout(25, true);  // bus hang -> error, reset bus
  Wire.begin();
  pinMode(PIN_WET_EXCITE, OUTPUT);
  digitalWrite(PIN_WET_EXCITE, LOW);
  analogReadResolution(12);
  g_ds.begin();
  g_ds.setResolution(12);
  g_ds.setWaitForConversion(false);
  g_ds.requestTemperatures();
  g_bme.begin();
  ir_begin();
}

void loop1() {
  static uint32_t next_fast = 0, next_bme = 0, next_ds = 800;
  const uint32_t now = millis();

  if (static_cast<int32_t>(now - next_fast) >= 0) {  // 10 Hz: IR + wetness
    next_fast = now + 100;
    float ir = 0;
    const int ir_res = ir_poll(ir);
    // Pulse excitation limits electrolysis/corrosion of the conductive plate.
    digitalWrite(PIN_WET_EXCITE, HIGH);
    delayMicroseconds(2000);
    const int raw = analogRead(PIN_WET_ADC);
    digitalWrite(PIN_WET_EXCITE, LOW);
    // Typical rain modules read *lower* voltage when wet; invert so that a
    // higher number means more water, matching the protocol definition.
    const uint16_t wet = static_cast<uint16_t>(4095 - constrain(raw, 0, 4095));
    // Motor current: average 8 CS samples. The ADC is owned by core 1 only
    // (analogRead is not safe to call from both cores at once).
    uint32_t cs_sum = 0;
    for (int k = 0; k < 8; ++k) cs_sum += static_cast<uint32_t>(analogRead(PIN_DRV_CS));
    const float cs_v = static_cast<float>(cs_sum) / 8.0f * (3.3f / 4095.0f);
    const uint16_t motor_mA = static_cast<uint16_t>(constrain(cs_v / kCsVoltsPerAmp * 1000.0f, 0.0f, 65535.0f));
    mutex_enter_blocking(&g_sensor_mtx);
    if (ir_res != 0) {  // 0 = sensor has no new sample yet; keep the last one
      g_sensors.ir_ok = ir_res > 0;
      if (ir_res > 0) g_sensors.ir_c = ir;
      g_sensors.ir_seq++;
    }
    g_sensors.wet_raw = wet;
    g_sensors.wet_ok = true;  // ADC itself cannot fail; disconnection shows as dry (documented)
    g_sensors.wet_seq++;
    g_sensors.motor_mA = motor_mA;
    g_sensors.current_ok = true;
    mutex_exit(&g_sensor_mtx);
  }

  if (static_cast<int32_t>(now - next_bme) >= 0) {  // 1 Hz
    next_bme = now + 1000;
    float t = 0, rh = 0, p = 0;
    bool ok = g_bme.ok && g_bme.read(t, rh, p);
    if (!ok) g_bme.begin();  // try to recover after a disconnect
    mutex_enter_blocking(&g_sensor_mtx);
    g_sensors.bme_ok = ok;
    if (ok) { g_sensors.air_c = t; g_sensors.rh = rh; g_sensors.p_hpa = p; }
    g_sensors.bme_seq++;
    mutex_exit(&g_sensor_mtx);
  }

  if (static_cast<int32_t>(now - next_ds) >= 0) {  // 1 Hz, 750 ms conversion
    next_ds = now + 1000;
    const float c = g_ds.getTempCByIndex(0);
    const bool ok = c != DEVICE_DISCONNECTED_C && c > -55.0f && c < 125.0f && c != 85.0f;
    g_ds.requestTemperatures();
    mutex_enter_blocking(&g_sensor_mtx);
    g_sensors.contact_ok = ok;
    if (ok) g_sensors.contact_c = c;
    g_sensors.contact_seq++;
    mutex_exit(&g_sensor_mtx);
  }
  g_core1_beat_ms.store(millis(), std::memory_order_relaxed);
}
