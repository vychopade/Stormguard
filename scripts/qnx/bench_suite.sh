#!/bin/sh
# The whole reproducible QNX benchmark and fault-injection suite in one
# command. Runs ON THE TARGET (Raspberry Pi 5 with QNX 8.0, or the x86_64
# QNX VM) as root, against the simulated car, so it needs no Pico:
#
#   cd ~/stormguard && sh bench_suite.sh [minutes-per-scheduling-run]   # default 2
#
# Steps, each writing into results/suite-<UTC time>/:
#   1. sched/    scheduling matrix (vm_bench.sh -> run_matrix.sh): SCHED_FIFO 40
#                vs SCHED_OTHER vs FIFO 20, idle and under 4 x FIFO 30 load,
#                one CSV row per control cycle. With SG_CPU set (e.g.
#                SG_CPU=3 SG_LOAD_CPUS=0,1,2 on a 4-core Pi) also the CPU
#                affinity configurations.
#   2. ipc/      sg-ipcbench: MsgSend round trips (ping, GetSnapshot) to a
#                running sg-controld, idle and under load; CSV of every sample
#   3. faults/   fault_suite.sh: baseline, stale weather, comm loss, CPU
#                saturation, telemetry / devd / controller crash and hang,
#                with detection and recovery times (faults.csv, faults.json)
#   4. trace/    trace_capture.sh: tracelogger .kev of the control loop
#                (skipped if tracelogger is not on the image)
#
# Total time is about 5 x minutes (+2 x minutes with SG_CPU) + 4 minutes.
# Copy the folder back, then on the host:
#   python3 scripts/bench/report.py <folder>/sched        # summary.json/.csv/.md
#   python3 scripts/bench/suite_report.py <folder>        # one Markdown page
# and label every number VM or PI (docs/hardware/BENCHMARKING.md).
set -u
cd "$(dirname "$0")" || exit 1
MIN=${1:-2}
BIN=${SG_BIN:-./bin}
ROOT=./results/suite-$(date -u +%Y%m%dT%H%M%SZ)
[ "$(id -u)" = 0 ] || { echo "run as root"; exit 1; }
mkdir -p "$ROOT/sched" "$ROOT/ipc"
{
  echo "date=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "uname=$(uname -a)"
  echo "minutes_per_run=$MIN"
  echo "sg_cpu=${SG_CPU:-}"
  echo "sg_load_cpus=${SG_LOAD_CPUS:-}"
  pidin info 2>/dev/null | head -6
} > "$ROOT/manifest.txt"

echo "== 1/4 scheduling matrix (${MIN} min per configuration)"
SG_OUT="$ROOT/sched" SG_BIN="$BIN" sh ./vm_bench.sh "$MIN"

echo "== 2/4 message-passing latency"
rm -f /tmp/sg-link
"$BIN/sg-simlink" --prio 50 --link /tmp/sg-link > "$ROOT/ipc/simlink.log" 2>&1 &
SL=$!
i=0; while [ ! -s /tmp/sg-link ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
"$BIN/sg-controld" -d "$(cat /tmp/sg-link)" > "$ROOT/ipc/controld.log" 2>&1 &
CD=$!
sleep 2
"$BIN/sg-ipcbench" --n 20000 --prio 20 --csv "$ROOT/ipc/ipc_idle.csv" > "$ROOT/ipc/ipc_idle.txt" 2>&1
"$BIN/sg-load" --threads 4 --policy fifo --prio 30 --busy-us 900 --idle-us 100 --seconds 60 > /dev/null 2>&1 &
LD=$!
sleep 1
# Client at 35: above the load (30), below control (40), like a well-placed
# telemetry client. The server thread runs at the client's priority.
"$BIN/sg-ipcbench" --n 20000 --prio 35 --csv "$ROOT/ipc/ipc_load.csv" > "$ROOT/ipc/ipc_load.txt" 2>&1
kill -TERM $LD 2>/dev/null; wait $LD 2>/dev/null
kill -TERM $CD; wait $CD
kill -TERM $SL; wait $SL 2>/dev/null
cat "$ROOT/ipc/ipc_idle.txt" "$ROOT/ipc/ipc_load.txt"

echo "== 3/4 fault injection"
sh ./fault_suite.sh "$ROOT/faults"

echo "== 4/4 kernel trace"
if command -v tracelogger > /dev/null; then
  sh ./trace_capture.sh 10 "$ROOT/trace"
else
  echo "tracelogger not on this image: skipped" | tee "$ROOT/trace-skipped.txt"
fi

echo
echo "suite done: $ROOT"
ls -R "$ROOT" | head -60
