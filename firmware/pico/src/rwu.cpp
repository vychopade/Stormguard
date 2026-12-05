// SPDX-License-Identifier: Apache-2.0
// StormGuard Roadside Weather Unit (RWU) firmware, Raspberry Pi Pico 2.
//
// A stationary unit beside the road tile: BME280 (air), DS18B20 (contact
// surface temperature), the conductive film probe and, optionally, an
// MLX90614 IR thermometer. The revision-4 unit is built without the IR
// sensor: it is detected at boot and re-probed every 5 s, and while absent
// the frame never marks the IR channel valid or fresh, so the car's core
// uses the contact probe with its lag compensation (HazardConfig). It sends one
// protocol-v3 SensorFrame with kF2Rwu every 100 ms over USB serial to the
// laptop, whose bridge forwards it to the car over the network. It drives
// nothing, so it has no safety loop; the car treats its data as remote and
// fallible (docs/VEHICLE.md, D20).
//
// Pin map: docs/hardware/WIRING_GUIDE.md section 7.

#include <Arduino.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include <Wire.h>

#include "stormguard/protocol.hpp"
#include "weather_sensors.hpp"

constexpr uint8_t PIN_I2C_SDA = 4;
constexpr uint8_t PIN_I2C_SCL = 5;
constexpr uint8_t PIN_WET_EXCITE = 21;
constexpr uint8_t PIN_ONEWIRE = 22;
constexpr uint8_t PIN_WET_ADC = 26;

static OneWire g_ow(PIN_ONEWIRE);
static DallasTemperature g_ds(&g_ow);
static Bme280 g_bme;

struct Latest {
  float air_c = 0, rh = 0, p_hpa = 0, ir_c = 0, contact_c = 0;
  uint16_t wet_raw = 0;
  bool bme_ok = false, ir_ok = false, contact_ok = false, wet_ok = false;
  uint16_t fresh = 0;  ///< kFlagFresh* bits since the last frame
};
static Latest g;
static bool g_ir_fitted = false;  ///< an IR thermometer answered on the bus
static uint16_t g_seq = 0;

static int16_t clamp16(double v) {
  if (v > 32767) return 32767;
  if (v < -32768) return -32768;
  return static_cast<int16_t>(lround(v));
}

static void send_frame(uint32_t now_us) {
  using namespace sg::proto;
  SensorFrame f;
  f.seq = g_seq++;
  f.mcu_time_us = now_us;
  f.flags2 = kF2Rwu;
  uint16_t flags = g.fresh;
  if (g.bme_ok) flags |= kFlagBmeValid;
  if (g.ir_ok) flags |= kFlagIrValid;
  if (g.contact_ok) flags |= kFlagContactValid;
  if (g.wet_ok) flags |= kFlagWetValid;
  f.flags = flags;
  g.fresh = 0;
  f.air_temp_cC = clamp16(g.air_c * 100.0);
  f.humidity_cPct = static_cast<uint16_t>(constrain(g.rh * 100.0f, 0.0f, 10000.0f));
  f.pressure_dhPa = static_cast<uint16_t>(constrain(g.p_hpa * 10.0f, 0.0f, 65535.0f));
  f.surface_ir_cC = clamp16(g.ir_c * 100.0);
  f.surface_contact_cC = clamp16(g.contact_c * 100.0);
  f.wet_raw = g.wet_raw;
  uint8_t buf[kMaxEncoded + 1];
  const size_t n = encode_sensor(f, buf, sizeof buf);
  if (Serial) Serial.write(buf, n);  // drop frames while no host has the port open
}

void setup() {
  Serial.begin(115200);  // USB CDC to the laptop bridge
  Wire.setSDA(PIN_I2C_SDA);
  Wire.setSCL(PIN_I2C_SCL);
  Wire.setClock(100000);      // MLX90614 SMBus maximum
  Wire.setTimeout(25, true);  // bus hang -> error, reset bus
  Wire.begin();
  pinMode(PIN_WET_EXCITE, OUTPUT);
  digitalWrite(PIN_WET_EXCITE, LOW);
  pinMode(LED_BUILTIN, OUTPUT);
  analogReadResolution(12);
  g_ds.begin();
  g_ds.setResolution(12);
  g_ds.setWaitForConversion(false);
  g_ds.requestTemperatures();
  g_bme.begin();
  ir_begin();
  g_ir_fitted = ir_detect();
  rp2040.wdt_begin(2000);  // a hung bus resets the unit; the car sees the gap as stale data
}

void loop() {
  using namespace sg::proto;
  static uint32_t next_fast = 0, next_bme = 0, next_ds = 800, next_ir_probe = 5000;
  const uint32_t now = millis();

  if (static_cast<int32_t>(now - next_fast) >= 0) {  // 10 Hz: IR + film, then one frame
    next_fast = now + 100;
    if (g_ir_fitted) {
      float ir = 0;
      const int ir_res = ir_poll(ir);
      if (ir_res != 0) {
        g.ir_ok = ir_res > 0;
        if (ir_res > 0) g.ir_c = ir;
        g.fresh |= kFlagFreshIr;
      }
    } else if (static_cast<int32_t>(now - next_ir_probe) >= 0) {
      next_ir_probe = now + 5000;  // not fitted: no polling (no bus timeouts), re-probe slowly
      g_ir_fitted = ir_detect();
      g.ir_ok = false;
    }
    // Pulsed excitation limits electrolysis of the probe.
    digitalWrite(PIN_WET_EXCITE, HIGH);
    delayMicroseconds(2000);
    const int raw = analogRead(PIN_WET_ADC);
    digitalWrite(PIN_WET_EXCITE, LOW);
    g.wet_raw = static_cast<uint16_t>(4095 - constrain(raw, 0, 4095));  // higher = more water
    g.wet_ok = true;
    g.fresh |= kFlagFreshWet;
    send_frame(micros());
    digitalWrite(LED_BUILTIN, (now / 500) % 2);
  }
  if (static_cast<int32_t>(now - next_bme) >= 0) {  // 1 Hz
    next_bme = now + 1000;
    float t = 0, rh = 0, p = 0;
    const bool ok = g_bme.ok && g_bme.read(t, rh, p);
    if (!ok) g_bme.begin();
    g.bme_ok = ok;
    if (ok) { g.air_c = t; g.rh = rh; g.p_hpa = p; }
    g.fresh |= kFlagFreshBme;
  }
  if (static_cast<int32_t>(now - next_ds) >= 0) {  // 1 Hz, 750 ms conversion
    next_ds = now + 1000;
    const float c = g_ds.getTempCByIndex(0);
    const bool ok = c != DEVICE_DISCONNECTED_C && c > -55.0f && c < 125.0f && c != 85.0f;
    g_ds.requestTemperatures();
    g.contact_ok = ok;
    if (ok) g.contact_c = c;
    g.fresh |= kFlagFreshContact;
  }
  rp2040.wdt_reset();
}
