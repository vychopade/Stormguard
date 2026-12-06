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
#
# CPU affinity (QNX runmasks), only when SG_CPU is set, e.g. on a Pi 5:
#   SG_CPU=3 SG_LOAD_CPUS=0,1,2 sh run_matrix.sh 20
#   fifo40_load_pinned   control FIFO 40 pinned to CPU $SG_CPU, load pinned to $SG_LOAD_CPUS
#                        (does pinning improve on priorities alone? compare with fifo40_load)
#   other_load_isolated  control SCHED_OTHER pinned to CPU $SG_CPU, load pinned to $SG_LOAD_CPUS
#                        (isolation by affinity instead of priority; compare with other_load)
# QNX pins a thread to one CPU (single-CPU clusters), so each load thread is
# pinned to one CPU of the list in turn (qnx/common/affinity.hpp).
#
# SG_CONFIGS="fifo40_idle other_load" runs only the named configurations.
# SG_LOAD_IDLE_US (default 100): each load thread spins 900 us, then sleeps this
# long. 0 keeps every load CPU busy all the time (worst case: lower-priority
# work, including SCHED_OTHER control, sshd and the network stack, waits
# until the load ends).
set -u
MIN=${1:-20}
SECS=$((MIN * 60))
DEV=${SG_DEVICE:-/dev/ser1}
BIN=${SG_BIN:-./bin}
OUT=${SG_OUT:-./results}
mkdir -p "$OUT"

SG_CPU=${SG_CPU:-}
SG_LOAD_CPUS=${SG_LOAD_CPUS:-}
SG_CONFIGS=${SG_CONFIGS:-}
IDLE_US=${SG_LOAD_IDLE_US:-100}

wanted() {
  [ -z "$SG_CONFIGS" ] && return 0
  for c in $SG_CONFIGS; do [ "$c" = "$1" ] && return 0; done
  return 1
}

# run NAME POLICY PRIO LOAD [CONTROL_CPU LOAD_CPUS]
run() {
  name=$1; policy=$2; prio=$3; load=$4; ccpu=${5:-}; lcpus=${6:-}
  wanted "$name" || return 0
  echo "== $name: policy=$policy prio=$prio load=$load cpu=${ccpu:-any} load_cpus=${lcpus:-any} for ${SECS}s"
  {
    echo "name=$name"; echo "policy=$policy"; echo "prio=$prio"; echo "load=$load"
    echo "control_cpu=${ccpu:-any}"; echo "load_cpus=${lcpus:-any}"; echo "load_busy_idle_us=900/$IDLE_US"
    echo "seconds=$SECS"; echo "device=$DEV"; echo "uname=$(uname -a)"; echo "date=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  } > "$OUT/$name.env"
  if [ "$load" = yes ]; then
    if [ -n "$lcpus" ]; then
      "$BIN/sg-load" --threads 4 --policy fifo --prio 30 --busy-us 900 --idle-us "$IDLE_US" --seconds $((SECS + 5)) --cpus "$lcpus" &
    else
      "$BIN/sg-load" --threads 4 --policy fifo --prio 30 --busy-us 900 --idle-us "$IDLE_US" --seconds $((SECS + 5)) &
    fi
    LOADPID=$!
  fi
  pin=""
  [ -n "$ccpu" ] && pin="--cpu $ccpu"
  # shellcheck disable=SC2086  # $pin is empty or two words on purpose
  "$BIN/sg-controld" -d "$DEV" --policy "$policy" --prio "$prio" --cycle-csv "$OUT/$name.csv" --demand 60 $pin &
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
if [ -n "$SG_CPU" ]; then
  [ -n "$SG_LOAD_CPUS" ] || { echo "SG_CPU needs SG_LOAD_CPUS (e.g. SG_CPU=3 SG_LOAD_CPUS=0,1,2)" >&2; exit 2; }
  run fifo40_load_pinned fifo 40 yes "$SG_CPU" "$SG_LOAD_CPUS"
  run other_load_isolated other 10 yes "$SG_CPU" "$SG_LOAD_CPUS"
fi
echo "done: $(ls "$OUT")"
