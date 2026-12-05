#!/usr/bin/env bash
# Type-checks qnx/ sources on a non-QNX host using stub headers.
# This catches compile errors early; it is NOT a QNX build. Real verification
# is `scripts/build_qnx.sh` with the QNX SDP 8.0 toolchain.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cxx="${CXX:-g++}"
flags=(-std=c++17 -fsyntax-only -D__QNX__ -D_QNX_SOURCE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion -Werror -Wno-missing-field-initializers
       -I"$root/qnx/tools/stubs" -I"$root/core/include" -I"$root/runtime" -I"$root/qnx/common")
for f in "$root"/qnx/controld/main.cpp "$root"/qnx/telemetryd/main.cpp "$root"/qnx/loadgen/main.cpp \
         "$root"/qnx/devd/main.cpp "$root"/qnx/supervisor/main.cpp "$root"/qnx/ipcbench/main.cpp \
         "$root"/qnx/ctl/main.cpp; do
  echo "checking ${f#$root/}"
  "$cxx" "${flags[@]}" "$f"
done
echo "stub type-check passed (not a QNX build)"
