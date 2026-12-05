#!/usr/bin/env bash
# Coverage-guided fuzzing with libFuzzer + ASan + UBSan (clang). Builds the
# targets in fuzz/ and runs each for N seconds (default 60). A crash or a
# broken invariant (abort) fails the script and leaves the input in
# build-fuzz/crashes/.
#
#   scripts/fuzz.sh [seconds]
#
# Needs clang with compiler-rt (Ubuntu: libclang-rt-18-dev).
set -euo pipefail
cd "$(dirname "$0")/.."
secs="${1:-60}"
cmake -S . -B build-fuzz -DSG_FUZZ=ON -DSG_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null
cmake --build build-fuzz -j --target fuzz_decoder fuzz_command fuzz_scenario fuzz_devtext
mkdir -p build-fuzz/crashes
fails=0
for t in decoder command scenario devtext; do
  corpus="build-fuzz/corpus/$t"
  mkdir -p "$corpus"
  seeds=()
  [ -d "fuzz/seeds/$t" ] && seeds+=("fuzz/seeds/$t")
  [ "$t" = scenario ] && seeds+=(scenarios)
  echo "== fuzz_$t for ${secs}s"
  if ! "build-fuzz/fuzz/fuzz_$t" -max_total_time="$secs" -print_final_stats=1 \
       -artifact_prefix="build-fuzz/crashes/$t-" "$corpus" "${seeds[@]}" 2> "build-fuzz/fuzz_$t.log"; then
    echo "FAIL fuzz_$t (log: build-fuzz/fuzz_$t.log)"; tail -20 "build-fuzz/fuzz_$t.log"; fails=$((fails + 1))
  else
    grep -E 'stat::number_of_executed_units|cov:' "build-fuzz/fuzz_$t.log" | tail -2 | sed 's/^/  /'
    echo "PASS fuzz_$t"
  fi
done
exit $fails
