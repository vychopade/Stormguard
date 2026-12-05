#!/bin/sh
# QNX kernel trace of the 50 Hz control loop. Runs ON THE TARGET as root,
# with the simulated car (no Pico needed):
#
#   cd ~/stormguard && sh trace_capture.sh [seconds] [out-dir]     # default 10 s
#
# Starts sg-simlink and `sg-controld --trace` (which inserts "cycle-start" /
# "cycle-end" user events, codes 100/101, around every control cycle with
# TraceEvent), adds a competing load of 4 x sg-load at SCHED_FIFO 30 for the
# second half of the capture, and records everything with tracelogger:
#
#   trace.kev       open in Momentics: System Profiler (timeline per CPU,
#                   thread states, the control thread preempting sg-load)
#   trace.txt       traceprinter's text dump, if traceprinter is on the image
#   cycles.csv      sg-controld's own per-cycle timing for the same run
#   trace_summary.txt  event counts, so a reader can check the capture
#
# tracelogger must run as root and needs the instrumented kernel, which is
# the one QNX ships. Only one tracelogger may run at a time.
set -u
cd "$(dirname "$0")" || exit 1
SECS=${1:-10}
OUT=${2:-./results/trace-$(date -u +%Y%m%dT%H%M%SZ)}
BIN=${SG_BIN:-./bin}
[ "$(id -u)" = 0 ] || { echo "run as root (tracelogger needs it)"; exit 1; }
command -v tracelogger > /dev/null || { echo "tracelogger not found on this image"; exit 1; }
for b in sg-simlink sg-controld sg-load; do [ -x "$BIN/$b" ] || { echo "missing $BIN/$b"; exit 1; }; done
if pidin -f an 2>/dev/null | grep -q '[s]g-controld'; then echo "stop the running StormGuard first"; exit 1; fi
mkdir -p "$OUT"

rm -f /tmp/sg-link
"$BIN/sg-simlink" --prio 50 --link /tmp/sg-link > "$OUT/simlink.log" 2>&1 &
SL=$!
i=0; while [ ! -s /tmp/sg-link ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
[ -s /tmp/sg-link ] || { echo "sg-simlink did not start"; kill $SL; exit 1; }
"$BIN/sg-controld" -d "$(cat /tmp/sg-link)" --trace --cycle-csv "$OUT/cycles.csv" > "$OUT/controld.log" 2>&1 &
CD=$!
sleep 2

HALF=$((SECS / 2))
tracelogger -n 0 -s "$SECS" -w -f "$OUT/trace.kev" > "$OUT/tracelogger.log" 2>&1 &
TL=$!
sleep "$HALF"
"$BIN/sg-load" --threads 4 --policy fifo --prio 30 --busy-us 900 --idle-us 100 --seconds $((SECS - HALF)) > "$OUT/load.log" 2>&1 &
LD=$!
wait $TL
wait $LD 2>/dev/null
kill -TERM $CD; wait $CD
kill -TERM $SL; wait $SL 2>/dev/null

{
  echo "date=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "uname=$(uname -a)"
  echo "seconds=$SECS (load from ${HALF} s)"
  ls -l "$OUT/trace.kev" 2>&1
} > "$OUT/trace_summary.txt"
if command -v traceprinter > /dev/null; then
  traceprinter -f "$OUT/trace.kev" > "$OUT/trace.txt" 2>&1
  echo "cycle_start_events=$(grep -c 'cycle-start' "$OUT/trace.txt")" >> "$OUT/trace_summary.txt"
  echo "cycle_end_events=$(grep -c 'cycle-end' "$OUT/trace.txt")" >> "$OUT/trace_summary.txt"
else
  echo "traceprinter not on this image: open trace.kev in System Profiler" >> "$OUT/trace_summary.txt"
fi
echo "cycles_in_csv=$(($(wc -l < "$OUT/cycles.csv") - 1))" >> "$OUT/trace_summary.txt"
cat "$OUT/trace_summary.txt"
echo "results: $OUT"
