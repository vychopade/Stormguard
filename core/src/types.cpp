// SPDX-License-Identifier: Apache-2.0
#include "stormguard/types.hpp"

namespace sg {

const char* channel_name(Channel c) {
  switch (c) {
    case Channel::AirTemp: return "air_temp";
    case Channel::Humidity: return "humidity";
    case Channel::Pressure: return "pressure";
    case Channel::SurfaceIr: return "surface_ir";
    case Channel::SurfaceContact: return "surface_contact";
    case Channel::Wetness: return "wetness";
    case Channel::WheelSpeed: return "wheel_speed";
    case Channel::WheelSpeedR: return "wheel_speed_r";
    case Channel::Range: return "range";
    case Channel::Count: break;
  }
  return "?";
}

const char* channel_unit(Channel c) {
  switch (c) {
    case Channel::AirTemp:
    case Channel::SurfaceIr:
    case Channel::SurfaceContact: return "degC";
    case Channel::Humidity: return "%RH";
    case Channel::Pressure: return "hPa";
    case Channel::Wetness: return "index";
    case Channel::WheelSpeed:
    case Channel::WheelSpeedR: return "rpm";
    case Channel::Range: return "m";
    case Channel::Count: break;
  }
  return "";
}

const char* health_name(Health h) {
  switch (h) {
    case Health::Ok: return "ok";
    case Health::Suspect: return "suspect";
    case Health::Stale: return "stale";
    case Health::Invalid: return "invalid";
    case Health::Missing: return "missing";
  }
  return "?";
}

const char* hazard_name(Hazard h) {
  switch (h) {
    case Hazard::Clear: return "clear";
    case Hazard::Wet: return "wet";
    case Hazard::FrostRisk: return "frost_risk";
    case Hazard::IcingPossible: return "icing_possible";
    case Hazard::IcingLikely: return "icing_likely";
    case Hazard::Count: break;
  }
  return "?";
}

const char* mode_name(Mode m) {
  switch (m) {
    case Mode::Normal: return "normal";
    case Mode::Caution: return "caution";
    case Mode::Restricted: return "restricted";
    case Mode::Degraded: return "degraded";
    case Mode::Severe: return "severe";
    case Mode::SafeStop: return "safe_stop";
    case Mode::EStop: return "estop";
    case Mode::Count: break;
  }
  return "?";
}

const char* provenance_name(Provenance p) {
  switch (p) {
    case Provenance::Measured: return "measured";
    case Provenance::Derived: return "derived";
    case Provenance::Forecast: return "forecast";
    case Provenance::System: return "system";
  }
  return "?";
}

const char* data_source_name(DataSource s) {
  switch (s) {
    case DataSource::Simulation: return "simulation";
    case DataSource::Hardware: return "hardware";
    case DataSource::Replay: return "replay";
    case DataSource::SimulatedCar: return "simcar";
  }
  return "?";
}

}  // namespace sg
