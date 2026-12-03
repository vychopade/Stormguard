#!/usr/bin/env bash
# Clones the firmware's two Arduino libraries into firmware/pico/.vendor for
# the `pico2_vendored` PlatformIO environment (no registry access needed).
set -euo pipefail
dir="$(cd "$(dirname "$0")/.." && pwd)/firmware/pico/.vendor"
mkdir -p "$dir" && cd "$dir"
[ -d OneWire ] || git -c advice.detachedHead=false clone -q --depth 1 -b v2.3.8 https://github.com/PaulStoffregen/OneWire.git
[ -d DallasTemperature ] || git -c advice.detachedHead=false clone -q --depth 1 -b v4.0.6 https://github.com/milesburton/Arduino-Temperature-Control-Library.git DallasTemperature
rm -f DallasTemperature/library.json  # its registry dependency on OneWire is satisfied locally
echo "vendored libraries in $dir"
