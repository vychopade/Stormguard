// SPDX-License-Identifier: Apache-2.0
// Simulated car on a taped oval: differential-drive kinematics, three
// reflectance sensors over 19 mm tape, a forward ToF beam and one box
// obstacle. Geometry matches docs/VEHICLE.md and hardware/WIRING.md.
//
// Model limits (stated, not hidden): no wheel slip, no inertia beyond the
// motor's first-order lag, flat floor, ideal tape contrast plus noise.
#pragma once

#include <array>
#include <random>

namespace sg::sim {

struct TrackGeometry {
  double straight_m = 1.5;   ///< length of each straight
  double radius_m = 0.5;     ///< curve radius (to the tape centre)
  double tape_w_m = 0.019;
  double length() const { return 2.0 * straight_m + 2.0 * 3.14159265358979 * radius_m; }
};

struct CarGeometry {
  double wheel_d_m = 0.080;
  double track_w_m = 0.17;
  double sensor_ahead_m = 0.085;   ///< line-sensor row ahead of the axle
  double sensor_pitch_m = 0.015;   ///< spacing between adjacent sensors
  double spot_m = 0.006;           ///< effective sensing spot width
  double tof_ahead_m = 0.10;
  double bumper_ahead_m = 0.11;
  double tof_half_fov_rad = 13.5 * 3.14159265358979 / 180.0;  ///< VL53L1X 27 deg FoV
};

class CarModel {
 public:
  CarModel();

  /// Places the car on the tape centre at arc position `s` (m), facing along the track.
  void place(double s);
  /// Advances the kinematics by `dt` with wheel speeds in rpm.
  void step(double dt, double rpm_left, double rpm_right);

  /// Signed distance of a point from the tape centre: + outside the oval.
  double offset(double x, double y) const;
  /// Arc position (0..length) of the nearest centreline point. Counter-clockwise.
  double arc(double x, double y) const;
  void point_at(double s, double& x, double& y, double& heading) const;

  /// Normalised darkness 0..1 of the left, centre and right sensors.
  std::array<double, 3> darkness() const;
  /// Forward range to the obstacle surface (m), or `max_m` when nothing is in the beam.
  double tof(double max_m) const;
  /// True distance from the bumper to the obstacle surface (m); large if none.
  double gap() const;

  void set_obstacle(bool on, double s) { obstacle_ = on; obstacle_s_ = s; }
  bool obstacle() const { return obstacle_; }
  void set_lifted(bool l) { lifted_ = l; }
  bool lifted() const { return lifted_; }

  double x() const { return x_; }
  double y() const { return y_; }
  double heading() const { return th_; }
  double speed_mps() const { return v_; }
  double laps() const { return progress_ / geo_track_.length(); }
  double lateral_error() const { return offset(x_, y_); }
  bool collided() const { return collided_; }
  const TrackGeometry& track() const { return geo_track_; }
  const CarGeometry& car() const { return geo_car_; }

 private:
  void obstacle_xy(double& x, double& y) const;

  TrackGeometry geo_track_{};
  CarGeometry geo_car_{};
  double x_ = 0, y_ = 0, th_ = 0, v_ = 0;
  double last_arc_ = 0, progress_ = 0;
  bool obstacle_ = false;
  double obstacle_s_ = 0.0;
  double obstacle_r_ = 0.04;  ///< box approximated by a 8 cm cylinder
  bool lifted_ = false;
  bool collided_ = false;
};

}  // namespace sg::sim
