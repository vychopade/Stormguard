// SPDX-License-Identifier: Apache-2.0
// Weather sensor drivers shared by the bench firmware (main.cpp) and the
// Roadside Weather Unit (rwu.cpp): MLX90614 (or MLX90632) IR thermometer and
// BME280. Call only from the core that owns `Wire`.
#pragma once

#include <Arduino.h>
#include <Wire.h>

#ifndef SG_ADDR_BME280
#define SG_ADDR_BME280 0x77  // Adafruit default (0x76 if SDO low / Pimoroni)
#endif
constexpr uint8_t ADDR_BME280 = SG_ADDR_BME280;
constexpr uint8_t ADDR_MLX90614 = 0x5A;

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

/// The IR thermometer is optional (the revision-4 roadside unit has none).
/// True if one answers on the bus. Cheap: one address probe.
[[maybe_unused]] static bool ir_detect() {
#if SG_IR_MLX90632
  ir_begin();
  return g_mlx_ok;
#else
  Wire.beginTransmission(ADDR_MLX90614);
  return Wire.endTransmission() == 0;
#endif
}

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
