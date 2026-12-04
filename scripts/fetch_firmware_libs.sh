#!/usr/bin/env bash
# Clones the firmware's Arduino libraries into firmware/pico/.vendor for
# the `pico2_vendored` PlatformIO environment (no registry access needed).
set -euo pipefail
dir="$(cd "$(dirname "$0")/.." && pwd)/firmware/pico/.vendor"
mkdir -p "$dir" && cd "$dir"
[ -d OneWire ] || git -c advice.detachedHead=false clone -q --depth 1 -b v2.3.8 https://github.com/PaulStoffregen/OneWire.git
[ -d DallasTemperature ] || git -c advice.detachedHead=false clone -q --depth 1 -b v4.0.6 https://github.com/milesburton/Arduino-Temperature-Control-Library.git DallasTemperature
# Car firmware (env car_vendored): Pololu's Motoron and VL53L1X libraries.
[ -d Motoron ] || git -c advice.detachedHead=false clone -q --depth 1 -b 1.5.0 https://github.com/pololu/motoron-arduino.git Motoron
[ -d VL53L1X ] || git -c advice.detachedHead=false clone -q --depth 1 -b 1.3.1 https://github.com/pololu/vl53l1x-arduino.git VL53L1X
# Only needed for the MLX90632 variant (env pico2_mlx90632_vendored).
[ -d Adafruit_BusIO ] || git -c advice.detachedHead=false clone -q --depth 1 -b 1.17.4 https://github.com/adafruit/Adafruit_BusIO.git
if [ ! -d Adafruit_MLX90632 ]; then
  git clone -q https://github.com/adafruit/Adafruit_MLX90632.git
  git -C Adafruit_MLX90632 -c advice.detachedHead=false checkout -q d46ad33cd1a6d67b32ee415adb8522457b0bcb53
fi
rm -f DallasTemperature/library.json  # its registry dependency on OneWire is satisfied locally
echo "vendored libraries in $dir"
