#!/usr/bin/env bash
# Copy the QNX build to a Raspberry Pi running the QNX quick start image
# (QSTI), run the unit tests natively on QNX, and save their output.
#
#   scripts/qnx/deploy_pi.sh <pi-ip> [user]       # default user: qnxuser
#
# Binaries go to ~/stormguard/bin on the target (QSTI documents scp to the
# qnxuser home directory), the benchmark scripts to ~/stormguard. Test output
# is saved to benchmarks/results/qnx-tests-<date>.txt so docs/VERIFICATION.md
# can cite it. Works from Linux or from Git Bash on Windows (build with
# scripts/build_qnx.sh first; the default arch is the Pi's aarch64le).
#
# Then, for AC-12 (on the Pi, in ~/stormguard):
#   sh bench_suite.sh 20     # everything (scheduling, IPC, faults, trace), simulated car
#   sh vm_bench.sh 20        # before the Pico is wired: simulated car on a pty
#   sh run_matrix.sh 20      # with the car Pico on /dev/ser1 (docs/QNX.md)
# and copy results/ back: scp -r qnxuser@<pi-ip>:stormguard/results benchmarks/results/pi-<date>
set -euo pipefail
# SG_SSH_OPTS: extra ssh/scp options, e.g. "-i build-vm/keys/id_ed25519" for the VM.
read -r -a o <<< "${SG_SSH_OPTS:-}"
host="${1:?usage: deploy_pi.sh <pi-ip> [user]}"; user="${2:-qnxuser}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
b="${SG_BUILD_DIR:-$root/build-qnx}"   # SG_BUILD_DIR=build-qnx-x86_64 for the QNX VM
bins=("$b/qnx/sg-controld" "$b/qnx/sg-telemetryd" "$b/qnx/sg-load" "$b/qnx/sg-devd" "$b/qnx/sg-supervisor" "$b/qnx/sg-ipcbench"
      "$b/qnx/sg-ctl"
      "$b/tests/sg_tests" "$b/sim/sg-simlink")
# -f, not -x: a Windows build host has no exec bit to carry over (chmod below).
for f in "${bins[@]}"; do [[ -f "$f" ]] || { echo "missing $f: run scripts/build_qnx.sh first" >&2; exit 1; }; done

# Shell scripts from git, not the working tree: a Windows checkout has CRLF
# line endings, which break sh on the target.
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
for s in scripts/bench/run_matrix.sh scripts/qnx/vm_bench.sh scripts/qnx/qnx_features_test.sh scripts/qnx/start_stormguard.sh scripts/qnx/start_uart_rpi5.sh scripts/qnx/wifi_setup.sh \
         scripts/qnx/bench_suite.sh scripts/qnx/fault_suite.sh scripts/qnx/fault_lib.sh scripts/qnx/trace_capture.sh; do
  git -C "$root" show "HEAD:$s" > "$stage/$(basename "$s")"
done

ssh "${o[@]}" "$user@$host" 'mkdir -p stormguard/bin stormguard/runs stormguard/scenarios stormguard/results'
scp "${o[@]}" "${bins[@]}" "$user@$host:stormguard/bin/"
scp "${o[@]}" "$stage"/*.sh "$user@$host:stormguard/"
scp "${o[@]}" "$root"/scenarios/*.scn "$user@$host:stormguard/scenarios/"
ssh "${o[@]}" "$user@$host" 'chmod +x stormguard/bin/*'
mkdir -p "$root/benchmarks/results"
out="$root/benchmarks/results/qnx-tests-$(date +%Y%m%d-%H%M).txt"
{ echo "# target: $(ssh "${o[@]}" "$user@$host" 'uname -a')"; ssh "${o[@]}" "$user@$host" 'cd stormguard && bin/sg_tests'; } | tee "$out"
echo "saved $out"
