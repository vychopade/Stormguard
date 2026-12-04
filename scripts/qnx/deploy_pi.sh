#!/usr/bin/env bash
# Copy the QNX build to a Raspberry Pi running the QNX quick start image
# (QSTI), run the unit tests natively on QNX, and save their output.
#
#   scripts/qnx/deploy_pi.sh <pi-ip> [user]       # default user: qnxuser
#
# Binaries go to ~/stormguard/bin on the target (QSTI documents scp to the
# qnxuser home directory). Test output is saved to
# benchmarks/results/qnx-tests-<date>.txt so PROGRESS.md can cite it.
set -euo pipefail
host="${1:?usage: deploy_pi.sh <pi-ip> [user]}"; user="${2:-qnxuser}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
b="$root/build-qnx"
bins=("$b/qnx/sg-controld" "$b/qnx/sg-telemetryd" "$b/qnx/sg-load" "$b/tests/sg_tests")
for f in "${bins[@]}"; do [[ -x "$f" ]] || { echo "missing $f: run scripts/build_qnx.sh first" >&2; exit 1; }; done
ssh "$user@$host" 'mkdir -p stormguard/bin stormguard/runs stormguard/scenarios'
scp "${bins[@]}" "$user@$host:stormguard/bin/"
scp "$root"/scenarios/*.scn "$user@$host:stormguard/scenarios/"
mkdir -p "$root/benchmarks/results"
out="$root/benchmarks/results/qnx-tests-$(date +%Y%m%d-%H%M).txt"
{ echo "# target: $(ssh "$user@$host" 'uname -a')"; ssh "$user@$host" 'cd stormguard && bin/sg_tests'; } | tee "$out"
echo "saved $out"
