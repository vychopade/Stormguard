// SPDX-License-Identifier: Apache-2.0
// StormGuard I/O + safety firmware for Raspberry Pi Pico 2 (RP2350),
// Arduino-Pico core (earlephilhower).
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
// Pin map: hardware/WIRING.md (keep in sync).

#include <Arduino.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include <Wire.h>
#include <pico/mutex.h>

#include <atomic>

#include "stormguard/mcu_safety.hpp"
#include "stormguard/protocol.hpp"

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

constexpr uint8_t ADDR_BME280 = 0x77;  // Adafruit default (0x76 if SDO low / Pimoroni)
constexpr uint8_t ADDR_MLX90614 = 0x5A;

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

[[maybe_unused]] static uint8_t crc8_smbus(const uint8_t* d, size_t n) {
  uint8_t c = 0;
  for (size_t i = 0; i < n; ++i) {
    c ^= d[i];
    for (int b = 0; b < 8; ++b) c = (c & 0x80) ? static_cast<uint8_t>((c << 1) ^ 0x07) : static_cast<uint8_t>(c << 1);
  }
  return c;
}

#if SG_IR_MLX90632
// Adafruit MLX90632 breakout (PiShop.ca stocks it; MLX90614 boards are hard to
// source in Canada). The library applies the factory EEPROM calibration.
#include <Adafruit_MLX90632.h>
static Adafruit_MLX90632 g_mlx;
static bool g_mlx_ok = false;

static void ir_begin() {
  g_mlx_ok = g_mlx.begin(MLX90632_DEFAULT_ADDR, &Wire) && g_mlx.reset() &&
             g_mlx.setMeasurementSelect(MLX90632_MEAS_MEDICAL);
  // Refresh rate lives in sensor EEPROM: write it only if it differs, so a
  // reboot never wears the EEPROM.
  if (g_mlx_ok && g_mlx.getRefreshRate() != MLX90632_REFRESH_8HZ) g_mlx_ok = g_mlx.setRefreshRate(MLX90632_REFRESH_8HZ);
  if (g_mlx_ok) g_mlx_ok = g_mlx.setMode(MLX90632_MODE_CONTINUOUS) && g_mlx.resetNewData();
}

/// 1 = new valid sample, 0 = no new sample yet, -1 = error.
static int ir_poll(float& out_c) {
  if (!g_mlx_ok) {
    ir_begin();  // retry after a disconnect
    return -1;
  }
  if (!g_mlx.isNewData()) return 0;
  g_mlx.getAmbientTemperature();  // object computation uses the ambient term
  const double obj = g_mlx.getObjectTemperature();
  g_mlx.resetNewData();
  if (isnan(obj)) return -1;
  out_c = static_cast<float>(obj);
  return 1;
}
#else
/// MLX90614 RAM read with PEC verification. Returns false on bus error, bad
/// PEC or the sensor's error flag.
static bool mlx_read(uint8_t reg, float& out_c) {
  Wire.beginTransmission(ADDR_MLX90614);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(ADDR_MLX90614, static_cast<uint8_t>(3)) != 3) return false;
  const uint8_t lo = Wire.read(), hi = Wire.read(), pec = Wire.read();
  const uint8_t buf[5] = {static_cast<uint8_t>(ADDR_MLX90614 << 1), reg,
                          static_cast<uint8_t>((ADDR_MLX90614 << 1) | 1), lo, hi};
  if (crc8_smbus(buf, 5) != pec) return false;
  const uint16_t raw = static_cast<uint16_t>(lo | (hi << 8));
  if (raw & 0x8000) return false;
  out_c = raw * 0.02f - 273.15f;
  return true;
}
static void ir_begin() {}
static int ir_poll(float& out_c) { return mlx_read(0x07, out_c) ? 1 : -1; }
#endif

// Minimal BME280 driver (forced mode not needed; normal mode, 1 Hz reads).
struct Bme280 {
  uint16_t T1; int16_t T2, T3;
  uint16_t P1; int16_t P2, P3, P4, P5, P6, P7, P8, P9;
  uint8_t H1, H3; int16_t H2, H4, H5; int8_t H6;
  bool ok = false;

  static bool rd(uint8_t reg, uint8_t* b, size_t n) {
    Wire.beginTransmission(ADDR_BME280);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(ADDR_BME280, static_cast<uint8_t>(n)) != n) return false;
    for (size_t i = 0; i < n; ++i) b[i] = static_cast<uint8_t>(Wire.read());
    return true;
  }
  static bool wr(uint8_t reg, uint8_t v) {
    Wire.beginTransmission(ADDR_BME280);
    Wire.write(reg);
    Wire.write(v);
    return Wire.endTransmission() == 0;
  }
  bool begin() {
    uint8_t id = 0;
    ok = false;
    if (!rd(0xD0, &id, 1) || id != 0x60) return false;
    uint8_t c[26], h[7];
    if (!rd(0x88, c, 26) || !rd(0xE1, h, 7)) return false;
    T1 = static_cast<uint16_t>(c[0] | c[1] << 8); T2 = static_cast<int16_t>(c[2] | c[3] << 8); T3 = static_cast<int16_t>(c[4] | c[5] << 8);
    P1 = static_cast<uint16_t>(c[6] | c[7] << 8); P2 = static_cast<int16_t>(c[8] | c[9] << 8); P3 = static_cast<int16_t>(c[10] | c[11] << 8);
    P4 = static_cast<int16_t>(c[12] | c[13] << 8); P5 = static_cast<int16_t>(c[14] | c[15] << 8); P6 = static_cast<int16_t>(c[16] | c[17] << 8);
    P7 = static_cast<int16_t>(c[18] | c[19] << 8); P8 = static_cast<int16_t>(c[20] | c[21] << 8); P9 = static_cast<int16_t>(c[22] | c[23] << 8);
    H1 = c[25];
    H2 = static_cast<int16_t>(h[0] | h[1] << 8); H3 = h[2];
    H4 = static_cast<int16_t>((static_cast<int8_t>(h[3]) << 4) | (h[4] & 0x0F));
    H5 = static_cast<int16_t>((static_cast<int8_t>(h[5]) << 4) | (h[4] >> 4));
    H6 = static_cast<int8_t>(h[6]);
    // humidity x1, then temp x2 / press x4, normal mode, standby 125 ms, IIR filter 4
    if (!wr(0xF2, 0x01) || !wr(0xF5, (0x02 << 5) | (0x02 << 2)) || !wr(0xF4, (0x02 << 5) | (0x03 << 2) | 0x03)) return false;
    ok = true;
    return true;
  }
  /// Bosch reference compensation (datasheet section 4.2.3, double precision variant).
  bool read(float& t_c, float& rh, float& p_hpa) {
    uint8_t id = 0, d[8];
    if (!rd(0xD0, &id, 1) || id != 0x60 || !rd(0xF7, d, 8)) { ok = false; return false; }
    const int32_t adc_p = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4);
    const int32_t adc_t = (d[3] << 12) | (d[4] << 4) | (d[5] >> 4);
    const int32_t adc_h = (d[6] << 8) | d[7];
    if (adc_t == 0x80000 || adc_p == 0x80000) return false;  // measurement skipped
    double v1 = (adc_t / 16384.0 - T1 / 1024.0) * T2;
    double v2 = (adc_t / 131072.0 - T1 / 8192.0) * (adc_t / 131072.0 - T1 / 8192.0) * T3;
    const double t_fine = v1 + v2;
    t_c = static_cast<float>(t_fine / 5120.0);
    v1 = t_fine / 2.0 - 64000.0;
    v2 = v1 * v1 * P6 / 32768.0 + v1 * P5 * 2.0;
    v2 = v2 / 4.0 + P4 * 65536.0;
    v1 = (P3 * v1 * v1 / 524288.0 + P2 * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * P1;
    if (v1 == 0.0) return false;
    double p = 1048576.0 - adc_p;
    p = (p - v2 / 4096.0) * 6250.0 / v1;
    v1 = P9 * p * p / 2147483648.0;
    v2 = p * P8 / 32768.0;
    p = p + (v1 + v2 + P7) / 16.0;
    p_hpa = static_cast<float>(p / 100.0);
    double h = t_fine - 76800.0;
    h = (adc_h - (H4 * 64.0 + H5 / 16384.0 * h)) *
        (H2 / 65536.0 * (1.0 + H6 / 67108864.0 * h * (1.0 + H3 / 67108864.0 * h)));
    h = h * (1.0 - H1 * h / 524288.0);
    rh = static_cast<float>(constrain(h, 0.0, 100.0));
    return true;
  }
};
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
