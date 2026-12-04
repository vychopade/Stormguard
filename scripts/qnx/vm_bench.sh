#!/bin/sh
# Scheduling benchmark against the simulated car, for a QNX target with no
# Pico attached (an SDP 8.0 x86_64 VM from mkqnximage, or a bare Pi).
# Runs ON THE TARGET:
#
#   cd /data/stormguard && sh vm_bench.sh [minutes-per-run]
#
# sg-simlink plays the car Pico behind a pty at SCHED_FIFO 50 (the real Pico
# is separate hardware that no QNX load can delay), then run_matrix.sh runs
# its five configurations against that pty. The physics is simulated; the
# QNX timer pulses, threads, scheduling and pty I/O are real. Results from a
# VM measure the VM (a hypervisor sits under QNX), not a Raspberry Pi.
set -u
MIN=${1:-2}
BIN=${SG_BIN:-./bin}
OUT=${SG_OUT:-./results}
mkdir -p "$OUT"
rm -f /tmp/sg-link
"$BIN/sg-simlink" --prio 50 --link /tmp/sg-link > "$OUT/simlink.out" 2> "$OUT/simlink.err" &
SLPID=$!
sleep 1
[ -s /tmp/sg-link ] || { echo "sg-simlink did not start" >&2; cat "$OUT/simlink.err" >&2; exit 1; }
SG_DEVICE=$(cat /tmp/sg-link) SG_BIN="$BIN" SG_OUT="$OUT" sh ./run_matrix.sh "$MIN"
kill -TERM "$SLPID"; wait "$SLPID"
{ echo "host=$(uname -a)"; pidin info | head -4; } > "$OUT/system.txt"
cat "$OUT/simlink.err"
