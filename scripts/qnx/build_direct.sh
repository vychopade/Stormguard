#!/usr/bin/env bash
# Cross-compile the QNX runtime and on-target tests with q++ directly, using
# the same flags as the CMake build (C++17, Release, -Werror warning set).
# For hosts without CMake, e.g. Windows + Git Bash with QNX SDP 8.0:
#
#   export QNX_BASE=C:/Users/<you>/qnx800        # Git Bash; or run qnxsdp-env.bat/.sh first
#   scripts/qnx/build_direct.sh                   # -> build-qnx-direct/{sg-controld,sg-telemetryd,sg-load,sg_tests}
#
# scripts/build_qnx.sh (CMake) remains the primary build; keep the two in step.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
if [[ -n "${QNX_BASE:-}" && -z "${QNX_HOST:-}" ]]; then
  # Mirror qnxsdp-env for a Windows SDP when only QNX_BASE is given.
  export QNX_TARGET="$QNX_BASE/target/qnx" QNX_HOST="$QNX_BASE/host/win64/x86_64"
  export QNX_CONFIGURATION_EXCLUSIVE="${QNX_CONFIGURATION_EXCLUSIVE:-$HOME/.qnx}"
  export QNX_CONFIGURATION="$QNX_CONFIGURATION_EXCLUSIVE"
  bin="$QNX_HOST/usr/bin" common="$QNX_BASE/host/common/bin"
  if command -v cygpath >/dev/null; then bin="$(cygpath -u "$bin")"; common="$(cygpath -u "$common")"; fi
  # Appended, not prepended: the Windows SDP ships its own mkdir/rm/ls, which
  # do not understand Git Bash /c/... paths.
  export PATH="$PATH:$bin:$common"
fi
[[ -n "${QNX_HOST:-}" && -n "${QNX_TARGET:-}" ]] || { echo "error: set QNX_BASE or source qnxsdp-env first" >&2; exit 1; }
command -v q++ >/dev/null || { echo "error: q++ not on PATH" >&2; exit 1; }

out="$root/build-qnx-direct"
mkdir -p "$out/obj"
cxx=(q++ -Vgcc_ntoaarch64le -std=c++17 -O2 -DNDEBUG -D_QNX_SOURCE
     -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
     -Wformat=2 -Wnull-dereference -Werror)
inc=(-I"$root/core/include" -I"$root/runtime" -I"$root/qnx/common" -I"$root/sim")

obj() {  # obj <relative source> [extra flags...] -> prints object path
  local src="$1"; shift
  local o="$out/obj/${src//\//_}.o"
  echo "  $src" >&2
  "${cxx[@]}" "$@" "${inc[@]}" -c "$root/$src" -o "$o"
  echo "$o"
}

echo "compiling" >&2
core=()
for f in types protocol signal estimator hazard supervisor controller envelope vehicle operator \
         mcu_safety stats control_core telemetry; do
  core+=("$(obj core/src/$f.cpp)")
done
rm -f "$out/libsg_core.a"
ntoaarch64-ar rcs "$out/libsg_core.a" "${core[@]}"

rec="$(obj runtime/recorder.cpp)"
ndj="$(obj runtime/ndjson_server.cpp)"
"${cxx[@]}" -o "$out/sg-controld" "$(obj qnx/controld/main.cpp)" "$rec" "$out/libsg_core.a" -lsocket
"${cxx[@]}" -o "$out/sg-telemetryd" "$(obj qnx/telemetryd/main.cpp)" "$rec" "$ndj" "$out/libsg_core.a" -lsocket
"${cxx[@]}" -o "$out/sg-load" "$(obj qnx/loadgen/main.cpp)"
dtx="$(obj runtime/devtext.cpp)"
"${cxx[@]}" -o "$out/sg-devd" "$(obj qnx/devd/main.cpp)" "$dtx" "$out/libsg_core.a"
"${cxx[@]}" -o "$out/sg-supervisor" "$(obj qnx/supervisor/main.cpp)" "$out/libsg_core.a"
"${cxx[@]}" -o "$out/sg-ipcbench" "$(obj qnx/ipcbench/main.cpp)" "$out/libsg_core.a"
"${cxx[@]}" -o "$out/sg-ctl" "$(obj qnx/ctl/main.cpp)" "$out/libsg_core.a"

tests=()
for f in sim/scenario.cpp sim/car_model.cpp sim/sim_runner.cpp sim/safety_metrics.cpp; do
  tests+=("$(obj "$f")")
done
# gcc 12.2 false -Wnull-dereference inside libc++ deque (same as sim/CMakeLists.txt).
tests+=("$(obj sim/sim_world.cpp -Wno-null-dereference)")
for f in main protocol signal_estimator hazard envelope vehicle control system spsc devtext operator fuzz; do
  tests+=("$(obj tests/test_$f.cpp)")
done
"${cxx[@]}" -o "$out/sg_tests" "${tests[@]}" "$rec" "$ndj" "$dtx" "$out/libsg_core.a" -lsocket

echo
echo "built (aarch64le, not yet run on a target):"
for b in sg-controld sg-telemetryd sg-load sg-devd sg-supervisor sg-ipcbench sg-ctl sg_tests; do echo "  build-qnx-direct/$b"; done
