#!/usr/bin/env bash
# One command for every check that can run without the car or a QNX target.
#
#   scripts/validate_all.sh            # build, tests, sanitizers, clang, QNX stub check, dashboard
#   scripts/validate_all.sh --quick    # Release build + ctest only
#   scripts/validate_all.sh --firmware # also build both Pico firmware envs (needs PlatformIO)
#   scripts/validate_all.sh --tidy     # also clang-tidy on core/ (bugprone, clang-analyzer)
#
# What it does NOT do: build with qcc or run anything on QNX (use
# scripts/build_qnx.sh and scripts/qnx/qnx_features_test.sh on a QNX system),
# or touch hardware. Each step prints PASS, FAIL or SKIP; the script exits
# non-zero if any step failed. Build trees: build-val-*/ (git-ignored).
set -u
cd "$(dirname "$0")/.."
QUICK=0 FIRMWARE=0 TIDY=0
for a in "$@"; do
  case "$a" in
    --quick) QUICK=1 ;;
    --firmware) FIRMWARE=1 ;;
    --tidy) TIDY=1 ;;
    -h|--help) sed -n '2,13p' "$0"; exit 0 ;;
    *) echo "unknown option $a"; exit 2 ;;
  esac
done
JOBS=$(nproc 2>/dev/null || echo 4)
declare -a NAMES RESULTS
step() {  # step NAME CMD...
  local name=$1; shift
  echo; echo "=== $name"
  local t0=$SECONDS
  if "$@"; then RESULTS+=("PASS"); else RESULTS+=("FAIL"); fi
  NAMES+=("$name ($((SECONDS - t0)) s)")
}
skip() { NAMES+=("$1"); RESULTS+=("SKIP: $2"); }

cmake_suite() {  # dir flags...
  local dir=$1; shift
  cmake -S . -B "$dir" "$@" >/dev/null || return 1
  local log; log=$(cmake --build "$dir" -j"$JOBS" 2>&1) || { echo "$log" | tail -40; return 1; }
  ctest --test-dir "$dir" --output-on-failure -j"$JOBS" | tail -8; return "${PIPESTATUS[0]}"
}

step "Release build + ctest (unit, scenarios, exact replays, A/B, docs, hw tools)" \
  cmake_suite build-val-release -DCMAKE_BUILD_TYPE=Release
if [ "$QUICK" = 0 ]; then
  step "ASan + UBSan build + ctest" cmake_suite build-val-asan -DCMAKE_BUILD_TYPE=Debug -DSG_SANITIZE=ON
  if command -v clang++ >/dev/null; then
    step "clang build (-Werror) + ctest" cmake_suite build-val-clang -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang
  else skip "clang build" "clang++ not installed"; fi
  step "QNX sources type-check (stub headers, NOT a QNX build)" scripts/check_qnx_syntax.sh
  if command -v npm >/dev/null; then
    step "Dashboard: npm ci, tests, type-check + build" bash -c 'cd dashboard && npm ci --silent && npm test && npm run build'
  else skip "Dashboard" "npm not installed"; fi
fi
if [ "$TIDY" = 1 ]; then
  if command -v clang-tidy >/dev/null; then
    step "clang-tidy core/ (bugprone-*, clang-analyzer-*)" bash -c \
      'cmake -S . -B build-val-release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON >/dev/null &&
       clang-tidy -p build-val-release --quiet --warnings-as-errors="*" \
         -checks="-*,bugprone-*,clang-analyzer-*,-bugprone-easily-swappable-parameters,-bugprone-narrowing-conversions,-bugprone-implicit-widening-of-multiplication-result,-bugprone-branch-clone,-clang-analyzer-valist.Uninitialized" \
         core/src/*.cpp'
  else skip "clang-tidy" "not installed"; fi
fi
if [ "$FIRMWARE" = 1 ]; then
  if command -v pio >/dev/null; then
    step "Firmware: car + rwu (vendored libs)" bash -c 'scripts/fetch_firmware_libs.sh && cd firmware/pico && pio run -e car_vendored -e rwu_vendored'
  else skip "Firmware" "PlatformIO (pio) not installed"; fi
fi

echo; echo "=== Summary ($(date -u +%Y-%m-%dT%H:%MZ), $(uname -sm))"
fail=0
for i in "${!NAMES[@]}"; do
  r=${RESULTS[$i]}
  if [ "${r#SKIP}" != "$r" ]; then printf '%-6s %s (%s)\n' SKIP "${NAMES[$i]}" "${r#SKIP: }"
  else printf '%-6s %s\n' "$r" "${NAMES[$i]}"; fi
  [ "$r" = FAIL ] && fail=1
done
exit $fail
