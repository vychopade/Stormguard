#!/usr/bin/env bash
# Cross-compile the QNX runtime (sg-controld, sg-telemetryd, sg-load) for the
# Raspberry Pi with QNX SDP 8.0. Requires the SDP environment to be sourced:
#
#   source ~/qnx800/qnxsdp-env.sh
#   scripts/build_qnx.sh            # -> build-qnx/qnx/{sg-controld,sg-telemetryd,sg-load}
#
# Target: aarch64le (Raspberry Pi 4 / 5). Toolchain: qcc -Vgcc_ntoaarch64le.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
if [[ -z "${QNX_HOST:-}" || -z "${QNX_TARGET:-}" ]]; then
  echo "error: QNX_HOST/QNX_TARGET not set. Source qnxsdp-env.sh from QNX SDP 8.0 first." >&2
  exit 1
fi
command -v qcc >/dev/null || { echo "error: qcc not on PATH" >&2; exit 1; }
# Ninja when available (needed on a Windows host, where CMake would otherwise
# pick a Visual Studio generator); CMAKE_GENERATOR in the environment wins.
gen=()
if [[ -z "${CMAKE_GENERATOR:-}" ]] && command -v ninja >/dev/null; then gen=(-G Ninja); fi
cmake -S "$root" -B "$root/build-qnx" "${gen[@]}" \
  -DCMAKE_TOOLCHAIN_FILE="$root/qnx/cmake/qnx-aarch64le.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DSG_BUILD_TESTS=ON
cmake --build "$root/build-qnx" -j"$(nproc 2>/dev/null || echo 4)"
echo
echo "built:"
ls -l "$root/build-qnx/qnx/sg-controld" "$root/build-qnx/qnx/sg-telemetryd" "$root/build-qnx/qnx/sg-load"
if [[ -f "$root/build-qnx/tests/sg_tests" ]]; then echo "on-target tests: build-qnx/tests/sg_tests"; fi  # -f: no exec bit on Windows
