#!/bin/sh
# Scheduling benchmark matrix. Runs ON THE QNX TARGET (POSIX sh / ksh).
#
#   cd /data/stormguard && sh run_matrix.sh [minutes-per-run]
#
# For each configuration it starts sg-controld with --cycle-csv, optionally a
# competing CPU load, and stops after the given duration. Output:
#   results/<config>.csv   per-cycle timings straight from the control thread
#   results/<config>.env   what was run (uname, args) so results are traceable
# Copy results/ back to the host and run scripts/bench/report.py on it.
#
# Configurations (the load threads run at priority 30 on every core):
#   fifo40_idle    control SCHED_FIFO 40, no load            (the correct setup)
#   fifo40_load    control SCHED_FIFO 40, 4 x FIFO 30 load    (correct setup under load)
#   other_idle     control SCHED_OTHER, no load
#   other_load     control SCHED_OTHER, 4 x FIFO 30 load      (the misconfiguration)
#   fifo20_load    control SCHED_FIFO 20, 4 x FIFO 30 load    (priority inversion by config)
set -u
MIN=${1:-20}
SECS=$((MIN * 60))
DEV=${SG_DEVICE:-/dev/ser1}
BIN=${SG_BIN:-./bin}
OUT=${SG_OUT:-./results}
mkdir -p "$OUT"

run() {
  name=$1; policy=$2; prio=$3; load=$4
  echo "== $name: policy=$policy prio=$prio load=$load for ${SECS}s"
  {
    echo "name=$name"; echo "policy=$policy"; echo "prio=$prio"; echo "load=$load"
    echo "seconds=$SECS"; echo "device=$DEV"; echo "uname=$(uname -a)"; echo "date=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  } > "$OUT/$name.env"
  if [ "$load" = yes ]; then
    "$BIN/sg-load" --threads 4 --policy fifo --prio 30 --busy-us 900 --idle-us 100 --seconds $((SECS + 5)) &
    LOADPID=$!
  fi
  "$BIN/sg-controld" -d "$DEV" --policy "$policy" --prio "$prio" --cycle-csv "$OUT/$name.csv" --demand 60 &
  CPID=$!
  sleep "$SECS"
  kill -TERM "$CPID"; wait "$CPID"
  if [ "$load" = yes ]; then kill -TERM "$LOADPID" 2>/dev/null; wait "$LOADPID" 2>/dev/null; fi
  sleep 2
}

run fifo40_idle fifo 40 no
run fifo40_load fifo 40 yes
run other_idle other 10 no
run other_load other 10 yes
run fifo20_load fifo 20 yes
echo "done: $(ls "$OUT")"
