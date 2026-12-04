// SPDX-License-Identifier: Apache-2.0
#include "car_model.hpp"

#include <algorithm>
#include <cmath>

namespace sg::sim {
namespace {
constexpr double kPi = 3.14159265358979;
double wrap_pi(double a) {
  while (a > kPi) a -= 2 * kPi;
  while (a < -kPi) a += 2 * kPi;
  return a;
}
}  // namespace

CarModel::CarModel() { place(0.3); }

void CarModel::place(double s) {
  point_at(s, x_, y_, th_);
  v_ = 0;
  last_arc_ = arc(x_, y_);
  progress_ = 0;
  collided_ = false;
}

double CarModel::offset(double x, double y) const {
  const double h = geo_track_.straight_m / 2, r = geo_track_.radius_m;
  if (x > h) return std::hypot(x - h, y) - r;
  if (x < -h) return std::hypot(x + h, y) - r;
  return std::fabs(y) - r;
}

double CarModel::arc(double x, double y) const {
  const double L = geo_track_.straight_m, h = L / 2, r = geo_track_.radius_m;
  if (x > h) return L + (std::atan2(y, x - h) + kPi / 2) * r;
  if (x < -h) {
    double phi = std::atan2(y, x + h);
    if (phi < 0) phi += 2 * kPi;
    return 2 * L + kPi * r + (phi - kPi / 2) * r;
  }
  return y < 0 ? x + h : L + kPi * r + (h - x);
}

void CarModel::point_at(double s, double& x, double& y, double& heading) const {
  const double L = geo_track_.straight_m, h = L / 2, r = geo_track_.radius_m;
  s = std::fmod(s, geo_track_.length());
  if (s < 0) s += geo_track_.length();
  if (s < L) {
    x = -h + s; y = -r; heading = 0;
  } else if (s < L + kPi * r) {
    const double phi = (s - L) / r - kPi / 2;
    x = h + r * std::cos(phi); y = r * std::sin(phi); heading = phi + kPi / 2;
  } else if (s < 2 * L + kPi * r) {
    x = h - (s - L - kPi * r); y = r; heading = kPi;
  } else {
    const double phi = (s - 2 * L - kPi * r) / r + kPi / 2;
    x = -h + r * std::cos(phi); y = r * std::sin(phi); heading = phi + kPi / 2;
  }
  heading = wrap_pi(heading);
}

void CarModel::step(double dt, double rpm_left, double rpm_right) {
  const double k = kPi * geo_car_.wheel_d_m / 60.0;
  const double vl = rpm_left * k, vr = rpm_right * k;
  v_ = 0.5 * (vl + vr);
  if (lifted_) return;  // on the test stand: wheels turn, the car does not move
  const double w = (vr - vl) / geo_car_.track_w_m;
  if (collided_ && v_ > 0) {
    v_ = 0;  // pushed against the box: no further forward motion
  } else {
    x_ += v_ * std::cos(th_) * dt;
    y_ += v_ * std::sin(th_) * dt;
  }
  th_ = wrap_pi(th_ + w * dt);
  const double a = arc(x_, y_);
  double d = a - last_arc_;
  const double len = geo_track_.length();
  if (d > len / 2) d -= len;
  if (d < -len / 2) d += len;
  progress_ += d;
  last_arc_ = a;
  if (obstacle_ && gap() <= 0.0) collided_ = true;
}

std::array<double, 3> CarModel::darkness() const {
  std::array<double, 3> out{};
  if (lifted_) {
    out.fill(1.0);  // no reflected light reads as black on a QRE1113
    return out;
  }
  const double fx = std::cos(th_), fy = std::sin(th_);
  const double lx = -fy, ly = fx;  // left unit vector
  for (int i = 0; i < 3; ++i) {
    const double lateral = (1 - i) * geo_car_.sensor_pitch_m;  // i=0 left (+), 2 right (-)
    const double sx = x_ + fx * geo_car_.sensor_ahead_m + lx * lateral;
    const double sy = y_ + fy * geo_car_.sensor_ahead_m + ly * lateral;
    const double d = std::fabs(offset(sx, sy));
    const double cover = (geo_track_.tape_w_m / 2 + geo_car_.spot_m / 2 - d) / geo_car_.spot_m;
    out[static_cast<std::size_t>(i)] = std::clamp(cover, 0.0, 1.0);
  }
  return out;
}

void CarModel::obstacle_xy(double& x, double& y) const {
  double h;
  point_at(obstacle_s_, x, y, h);
}

double CarModel::gap() const {
  if (!obstacle_) return 1e9;
  double ox, oy;
  obstacle_xy(ox, oy);
  const double bx = x_ + std::cos(th_) * geo_car_.bumper_ahead_m;
  const double by = y_ + std::sin(th_) * geo_car_.bumper_ahead_m;
  return std::hypot(ox - bx, oy - by) - obstacle_r_;
}

double CarModel::tof(double max_m) const {
  if (!obstacle_ || lifted_) return max_m;
  double ox, oy;
  obstacle_xy(ox, oy);
  const double sx = x_ + std::cos(th_) * geo_car_.tof_ahead_m;
  const double sy = y_ + std::sin(th_) * geo_car_.tof_ahead_m;
  const double dx = ox - sx, dy = oy - sy;
  const double dist = std::hypot(dx, dy);
  if (dist <= obstacle_r_) return 0.0;
  const double bearing = std::fabs(wrap_pi(std::atan2(dy, dx) - th_));
  const double half = geo_car_.tof_half_fov_rad + std::asin(std::min(1.0, obstacle_r_ / dist));
  if (bearing > half) return max_m;
  return std::min(max_m, dist - obstacle_r_);
}

}  // namespace sg::sim
