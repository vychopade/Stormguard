#!/usr/bin/env bash
# Cross-compile the QNX runtime (sg-controld, sg-telemetryd, sg-load) for the
# Raspberry Pi with QNX SDP 8.0. Requires the SDP environment to be sourced:
#
#   source ~/qnx800/qnxsdp-env.sh
#   scripts/build_qnx.sh            # -> build-qnx/qnx/{sg-controld,sg-telemetryd,sg-load}
#   SG_QNX_ARCH=x86_64 scripts/build_qnx.sh   # -> build-qnx-x86_64/ for a QNX VM
#
# Target: aarch64le (Raspberry Pi 4 / 5) by default, or x86_64 (mkqnximage VM).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
arch="${SG_QNX_ARCH:-aarch64le}"
case "$arch" in
  aarch64le) build="$root/build-qnx" ;;
  x86_64) build="$root/build-qnx-x86_64" ;;
  *) echo "error: SG_QNX_ARCH must be aarch64le or x86_64" >&2; exit 1 ;;
esac
if [[ -z "${QNX_HOST:-}" || -z "${QNX_TARGET:-}" ]]; then
  echo "error: QNX_HOST/QNX_TARGET not set. Source qnxsdp-env.sh from QNX SDP 8.0 first." >&2
  exit 1
fi
command -v qcc >/dev/null || { echo "error: qcc not on PATH" >&2; exit 1; }
# Ninja when available (needed on a Windows host, where CMake would otherwise
# pick a Visual Studio generator); CMAKE_GENERATOR in the environment wins.
gen=()
if [[ -z "${CMAKE_GENERATOR:-}" ]] && command -v ninja >/dev/null; then gen=(-G Ninja); fi
cmake -S "$root" -B "$build" "${gen[@]}" \
  -DCMAKE_TOOLCHAIN_FILE="$root/qnx/cmake/qnx-$arch.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DSG_BUILD_TESTS=ON
cmake --build "$build" -j"$(nproc 2>/dev/null || echo 4)"
echo
echo "built ($arch):"
ls -l "$build/qnx/sg-controld" "$build/qnx/sg-telemetryd" "$build/qnx/sg-load" "$build/qnx/sg-devd" "$build/qnx/sg-supervisor" "$build/qnx/sg-ipcbench"
if [[ -f "$build/tests/sg_tests" ]]; then echo "on-target tests: ${build#$root/}/tests/sg_tests"; fi  # -f: no exec bit on Windows
