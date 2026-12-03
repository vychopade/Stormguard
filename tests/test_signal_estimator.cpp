// SPDX-License-Identifier: Apache-2.0
#include "stormguard/estimator.hpp"
#include "stormguard/signal.hpp"
#include "stormguard/stats.hpp"
#include "test.hpp"

using namespace sg;

TEST("signal: dew point matches reference values") {
  // Reference: Magnus (Alduchov-Eskridge) 20 C / 50 % -> 9.26 C; 0 C / 100 % -> 0 C.
  CHECK_NEAR(dew_point_c(20.0f, 50.0f), 9.26, 0.05);
  CHECK_NEAR(dew_point_c(0.0f, 100.0f), 0.0, 0.01);
  CHECK_NEAR(dew_point_c(-5.0f, 80.0f), -7.9, 0.15);
  // Frost point is above the dew point below 0 C.
  CHECK(frost_point_c(-5.0f, 80.0f) > dew_point_c(-5.0f, 80.0f));
}

TEST("signal: trend estimator recovers exact slope and evicts old data") {
  TrendEstimator t(from_seconds(30), from_ms(100));
  for (int i = 0; i <= 600; ++i) {  // 60 s at 10 Hz, slope -0.5 C/min
    const Micros now = from_ms(i * 100);
    t.add(now, 3.0f - 0.5f * static_cast<float>(i) * 0.1f / 60.0f);
  }
  auto f = t.fit(from_seconds(10));
  CHECK(f.has_value());
  if (f) {
    CHECK_NEAR(f->slope_per_s * 60.0, -0.5, 1e-3);
    CHECK(f->span <= from_seconds(30));
    CHECK_NEAR(f->intercept, 3.0 - 0.5, 1e-3);
  }
  TrendEstimator short_t(from_seconds(30), from_ms(100));
  short_t.add(0, 1.0f);
  short_t.add(from_ms(200), 1.0f);
  CHECK(!short_t.fit(from_seconds(1)).has_value());
}

TEST("signal: ramp and clamp boundaries") {
  CHECK_NEAR(ramp(3.0f, 3.0f, 0.0f), 0.0, 1e-6);
  CHECK_NEAR(ramp(0.0f, 3.0f, 0.0f), 1.0, 1e-6);
  CHECK_NEAR(ramp(1.5f, 3.0f, 0.0f), 0.5, 1e-6);
  CHECK_NEAR(ramp(-10.0f, 3.0f, 0.0f), 1.0, 1e-6);
}

namespace {
proto::SensorFrame frame_with_ir(float ir_c, bool valid = true, bool fresh = true) {
  proto::SensorFrame f;
  f.flags = proto::kFlagEncoderValid | proto::kFlagMotorPowerPresent;
  if (valid) f.flags |= proto::kFlagIrValid;
  if (fresh) f.flags |= proto::kFlagFreshIr;
  f.surface_ir_cC = static_cast<std::int16_t>(ir_c * 100);
  return f;
}
}  // namespace

TEST("estimator: stale after freshness budget, recovers on new data") {
  static CoreConfig cfg;
  Estimator e(cfg);
  e.ingest(frame_with_ir(2.0f), from_ms(0));
  e.refresh(from_ms(100));
  CHECK(e.channel(Channel::SurfaceIr).health == Health::Ok);
  // Frames keep arriving but carry no fresh IR sample.
  for (int i = 1; i <= 40; ++i) e.ingest(frame_with_ir(9.9f, true, false), from_ms(i * 20));
  e.refresh(from_ms(800));
  CHECK(e.channel(Channel::SurfaceIr).health == Health::Stale);
  CHECK_NEAR(e.channel(Channel::SurfaceIr).value, 2.0, 1e-6);  // stale value not overwritten
  e.ingest(frame_with_ir(2.1f), from_ms(820));
  e.refresh(from_ms(830));
  CHECK(e.channel(Channel::SurfaceIr).health == Health::Ok);
}

TEST("estimator: range check and MCU invalid flag") {
  static CoreConfig cfg;
  Estimator e(cfg);
  e.ingest(frame_with_ir(75.0f), 0);  // above 60 C limit
  CHECK(e.channel(Channel::SurfaceIr).health == Health::Invalid);
  CHECK_EQ(e.channel(Channel::SurfaceIr).rejected_range, 1u);
  e.ingest(frame_with_ir(1.0f, false), from_ms(100));
  CHECK(e.channel(Channel::SurfaceIr).health == Health::Invalid);
  CHECK_EQ(e.channel(Channel::SurfaceIr).invalid_flagged, 1u);
  e.ingest(frame_with_ir(1.0f), from_ms(200));
  CHECK(e.channel(Channel::SurfaceIr).health == Health::Ok);
}

TEST("estimator: single spike rejected, persistent step accepted") {
  static CoreConfig cfg;
  Estimator e(cfg);
  Micros t = 0;
  for (int i = 0; i < 5; ++i) e.ingest(frame_with_ir(2.0f), t += from_ms(100));
  e.ingest(frame_with_ir(18.0f), t += from_ms(100));  // spike
  CHECK_NEAR(e.channel(Channel::SurfaceIr).value, 2.0, 1e-6);
  CHECK(e.channel(Channel::SurfaceIr).health == Health::Suspect);
  CHECK_EQ(e.channel(Channel::SurfaceIr).rejected_spike, 1u);
  e.ingest(frame_with_ir(2.05f), t += from_ms(100));  // back to normal
  CHECK_NEAR(e.channel(Channel::SurfaceIr).value, 2.05, 1e-6);
  // A genuine step (e.g. sensor re-aimed) persists for 5 samples, then is accepted.
  for (int i = 0; i < 4; ++i) e.ingest(frame_with_ir(12.0f), t += from_ms(100));
  CHECK_NEAR(e.channel(Channel::SurfaceIr).value, 2.05, 1e-6);
  e.ingest(frame_with_ir(12.0f), t += from_ms(100));
  CHECK_NEAR(e.channel(Channel::SurfaceIr).value, 12.0, 1e-6);
}

TEST("estimator: wetness normalisation clamps") {
  WetCalibration cal;
  CHECK_NEAR(normalise_wetness(0, cal), 0.0, 1e-6);
  CHECK_NEAR(normalise_wetness(static_cast<std::uint16_t>(cal.wet_raw), cal), 1.0, 1e-6);
  CHECK_NEAR(normalise_wetness(4095, cal), 1.2, 1e-6);
}

TEST("stats: nearest-rank percentiles and overflow") {
  static LatencyStats s;
  s.reset();
  for (int i = 1; i <= 100; ++i) s.record(i);
  CHECK_EQ(s.quantile(0.5), 50);
  CHECK_EQ(s.quantile(0.95), 95);
  CHECK_EQ(s.quantile(0.99), 99);
  CHECK_EQ(s.max(), 100);
  CHECK_EQ(s.min(), 1);
  CHECK_EQ(s.over(90), 10u);
  s.record(1000000);  // 1 s: overflow bucket, true max kept
  CHECK_EQ(s.max(), 1000000);
  CHECK_EQ(s.quantile(1.0), 1000000);
  CHECK_EQ(s.over(LatencyStats::kMaxUs), 1u);
}
