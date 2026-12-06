#!/bin/sh
# Fault-injection suite. Runs ON THE QNX TARGET (Raspberry Pi 5 with QNX 8.0,
# or the x86_64 QNX VM) as root, with the SIMULATED car only:
#
#   cd ~/stormguard && sh fault_suite.sh [out-dir]
#
# It starts sg-simlink (the car Pico simulated behind a pty) and the normal
# supervised runtime (sg-supervisor -> sg-controld --heartbeat, sg-telemetryd,
# sg-devd, all at uid 1000), injects one fault at a time and measures the
# response from the system's own timestamps:
#
#   baseline        control-loop timing with nothing wrong (10 s)
#   stale_weather   RWU frames ignored for 5 s (inject_rwu_drop): time until the
#                   controller declares the weather lost; envelope before/during
#   comm_loss       sensor link ignored for 1 s (inject_link_drop) while driving
#                   in AUTO: detection time, time to SAFE STOP, latch
#   cpu_saturation  4 x sg-load at SCHED_FIFO 30 on every core for 20 s, control
#                   at FIFO 40: wake latency, deadline misses, skipped slots
#   telemetry_crash kill -9 sg-telemetryd: restart time, and whether control
#                   noticed (same pid, deadline misses during the outage)
#   devd_crash      kill -9 sg-devd: /dev/stormguard back
#   controld_hang   SIGSTOP sg-controld: heartbeat detection, kill, restart,
#                   first control cycle of the new process; safe state after
#   controld_crash  kill -9 sg-controld: the same without the hang detection
#
# Output in out-dir (default results/faults-<UTC time>):
#   faults.csv      test,metric,value,unit,note   (value "none" = not measured)
#   faults.json     the same rows as JSON, with the target's uname
#   events.log, supervisor.log, marks.txt, *.txt   raw evidence for every number
# Copy the folder back to benchmarks/results/ and label it VM or PI
# (docs/hardware/BENCHMARKING.md). Nothing here moves a real car: the suite
# refuses to start if StormGuard is already running, and it always uses the
# simulated link.
set -u
cd "$(dirname "$0")" || exit 1
BIN=${SG_BIN:-./bin}
RUNAS=${SG_RUNAS:-1000:1000}
LOAD_SECS=${SG_LOAD_SECS:-20}
OUT=${1:-./results/faults-$(date -u +%Y%m%dT%H%M%SZ)}
. ./fault_lib.sh

[ "$(id -u)" = 0 ] || { echo "run as root (the services start as root and drop to uid ${RUNAS%%:*})"; exit 1; }
for b in sg-simlink sg-supervisor sg-controld sg-telemetryd sg-devd sg-ctl sg-load; do
  [ -x "$BIN/$b" ] || { echo "missing $BIN/$b (scripts/qnx/deploy_pi.sh copies it)"; exit 1; }
done
if pidin -f an 2>/dev/null | grep -q -e '[s]g-supervisor' -e '[s]g-controld'; then
  echo "StormGuard is already running: stop it first (sh start_stormguard.sh --stop)"; exit 1
fi
mkdir -p "$OUT"
CSV="$OUT/faults.csv"
echo "test,metric,value,unit,note" > "$CSV"
: > "$OUT/marks.txt"

now() { "$BIN/sg-ctl" now | sed 's/^t=//'; }
mark() { echo "$1 $2" >> "$OUT/marks.txt"; }
t_of() { sed -n 's/^t=\([0-9.]*\).*/\1/p'; }   # time from sg-ctl output
cmd() { "$BIN/sg-ctl" cmd "$1"; }
pid_of() { grep "^$1 " /dev/stormguard/processes 2>/dev/null | sed 's/.*pid=\([0-9]*\).*/\1/'; }
snap() { cat "/dev/stormguard/$1" > "$OUT/$2.txt" 2>&1; }
log() { echo "[$(now)] $*"; }

{
  echo "uname=$(uname -a)"
  echo "date=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "run_as=$RUNAS"
  echo "load_secs=$LOAD_SECS"
  pidin info 2>/dev/null | head -6
} > "$OUT/system.txt"

# ---------------------------------------------------------------- start
rm -f /tmp/sg-link
"$BIN/sg-simlink" --prio 50 --vehicle --link /tmp/sg-link --rwu-to 127.0.0.1:7601 > "$OUT/simlink.log" 2>&1 &
SL=$!
i=0; while [ ! -s /tmp/sg-link ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
[ -s /tmp/sg-link ] || { echo "sg-simlink did not start"; cat "$OUT/simlink.log"; exit 1; }
DEV=$(cat /tmp/sg-link)
"$BIN/sg-supervisor" --run-as "$RUNAS" -- -d "$DEV" --vehicle > "$OUT/supervisor.log" 2>&1 &
SUP=$!
i=0; while [ ! -e /dev/stormguard/state ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
[ -e /dev/stormguard/state ] || { echo "runtime did not come up"; cat "$OUT/supervisor.log"; kill $SL $SUP; exit 1; }
sleep 4   # RWU frames flowing, link up, statistics settled

# Event stream: one reader for as long as sg-controld lives; the crash tests
# come last and restart it (a new controller starts a new event sequence).
cat /dev/stormguard/events > "$OUT/events.log" 2>&1 &
EVCAT=$!

finish() {
  kill $EVCAT 2>/dev/null
  kill -TERM $SUP 2>/dev/null; sleep 2
  kill -TERM $SL 2>/dev/null
  wait 2>/dev/null
}
trap finish EXIT

# ---------------------------------------------------------------- baseline
log "baseline: 10 s"
cmd '{"cmd":"reset_timing"}' > /dev/null
sleep 10
snap timing baseline_timing
snap state baseline_state
row baseline cycles "$(kv "$OUT/baseline_timing.txt" cycles)" count "10 s, 50 Hz expected ~500"
row baseline deadline_misses "$(kv "$OUT/baseline_timing.txt" deadline_misses)" count ""
row baseline skipped_slots "$(kv "$OUT/baseline_timing.txt" skipped_slots)" count ""
for f in p50 p99 max; do row baseline "wake_latency_$f" "$(lat "$OUT/baseline_timing.txt" wake_latency $f)" us ""; done
row baseline exec_p99 "$(lat "$OUT/baseline_timing.txt" exec p99)" us "one control cycle"
row baseline cpu_p99 "$(lat "$OUT/baseline_timing.txt" cpu p99)" us "thread CPU time per cycle"
row baseline process_cpu_pct "$(kv "$OUT/baseline_timing.txt" process_cpu_pct)" pct "all sg-controld threads"

# ---------------------------------------------------------------- stale weather
log "stale_weather: RWU frames ignored for 5 s"
snap envelope weather_envelope_before
T=$(cmd '{"cmd":"inject_rwu_drop","duration_ms":5000}' | t_of); mark stale_weather_inject "$T"
sleep 3
snap envelope weather_envelope_during
snap state weather_state_during
sleep 4
snap envelope weather_envelope_after
LOST=$(ev_after "$T" rwu "lost" "$OUT/events.log")
BACK=$(ev_after "$T" rwu "received" "$OUT/events.log")
row stale_weather detect_ms "$(ms_between "$T" "$LOST")" ms "inject -> 'weather data lost' (threshold 2 s after the last frame)"
row stale_weather restored_after_drop_ms "$(ms_between "$(awk -v t="$T" 'BEGIN{printf "%.3f", t + 5}')" "$BACK")" ms "end of the 5 s drop -> 'weather data received'"
row stale_weather cap_rpm_before "$(kv "$OUT/weather_envelope_before.txt" cap_rpm)" rpm ""
row stale_weather cap_rpm_during "$(kv "$OUT/weather_envelope_during.txt" cap_rpm)" rpm "must not be higher than before"
row stale_weather envelope_not_relaxed "$(awk -v a="$(kv "$OUT/weather_envelope_before.txt" cap_rpm)" -v b="$(kv "$OUT/weather_envelope_during.txt" cap_rpm)" 'BEGIN { print (a != "" && b != "" && b + 0 <= a + 0) ? 1 : 0 }')" bool "cap during <= cap before"
row stale_weather uncertainty_penalty_during "$(kv "$OUT/weather_envelope_during.txt" uncertainty_penalty)" ratio ""
row stale_weather control_continued "$( [ "$(kv "$OUT/weather_state_during.txt" link)" = alive ] && echo 1 || echo 0)" bool "link alive, loop running while weather is stale"

# ---------------------------------------------------------------- comm loss
log "comm_loss: arm, AUTO, then the link ignored for 1 s"
cmd '{"cmd":"arm"}' > "$OUT/comm_arm.txt" 2>&1
cmd '{"cmd":"drive_mode","mode":"auto"}' >> "$OUT/comm_arm.txt" 2>&1
sleep 2
snap state comm_state_before
T=$(cmd '{"cmd":"inject_link_drop","duration_ms":1000}' | t_of); mark comm_loss_inject "$T"
sleep 3
snap state comm_state_after
DET=$(ev_after "$T" link "lost" "$OUT/events.log")
SAFE=$(ev_after "$T" mode "safe_stop" "$OUT/events.log")
LATCH=$(ev_after "$T" latched "" "$OUT/events.log")
REST=$(ev_after "$T" link "restored" "$OUT/events.log")
row comm_loss was_driving "$( [ "$(kv "$OUT/comm_state_before.txt" drive_mode)" = auto ] && echo 1 || echo 0)" bool "AUTO and armed before the fault (comm_arm.txt if 0)"
row comm_loss detect_ms "$(ms_between "$T" "$DET")" ms "inject -> 'Sensor link lost' (link timeout 150 ms)"
row comm_loss safe_stop_ms "$(ms_between "$T" "$SAFE")" ms "inject -> mode safe_stop"
row comm_loss latch_ms "$(ms_between "$T" "$LATCH")" ms "inject -> stopped and disarmed (latched)"
row comm_loss link_restored_ms "$(ms_between "$T" "$REST")" ms "inject -> link restored (drop lasts 1000 ms)"
row comm_loss stays_stopped "$( [ "$(kv "$OUT/comm_state_after.txt" drive_mode)" = stopped ] && [ "$(kv "$OUT/comm_state_after.txt" armed)" = 0 ] && echo 1 || echo 0)" bool "latched: STOPPED and disarmed after the link came back"

# ---------------------------------------------------------------- CPU saturation
log "cpu_saturation: 4 x FIFO 30 busy threads for ${LOAD_SECS} s"
cmd '{"cmd":"reset_timing"}' > /dev/null
"$BIN/sg-load" --threads 4 --policy fifo --prio 30 --busy-us 900 --idle-us 100 --seconds "$LOAD_SECS" > "$OUT/load.log" 2>&1
snap timing cpu_timing
row cpu_saturation cycles "$(kv "$OUT/cpu_timing.txt" cycles)" count "${LOAD_SECS} s under load"
row cpu_saturation deadline_misses "$(kv "$OUT/cpu_timing.txt" deadline_misses)" count "control FIFO 40 above the load"
row cpu_saturation skipped_slots "$(kv "$OUT/cpu_timing.txt" skipped_slots)" count ""
for f in p50 p99 max; do row cpu_saturation "wake_latency_$f" "$(lat "$OUT/cpu_timing.txt" wake_latency $f)" us ""; done
row cpu_saturation exec_p99 "$(lat "$OUT/cpu_timing.txt" exec p99)" us ""

# ---------------------------------------------------------------- telemetry crash
log "telemetry_crash: kill -9 sg-telemetryd"
C0=$(pid_of sg-controld)
cmd '{"cmd":"reset_timing"}' > /dev/null
P=$(pid_of sg-telemetryd)
T=$("$BIN/sg-ctl" kill KILL "$P" | t_of); mark telemetry_kill "$T"
sleep 3
snap timing telemetry_timing
snap processes telemetry_processes
# A "(" inside a quoted string inside $( ) breaks the QNX ksh parser
# (/bin/sh on the QSTI): keep these patterns in variables.
REAPED_TELEMETRYD="sg-telemetryd (pid"
REAPED_CONTROLD="sg-controld (pid"
row telemetry_crash detect_ms "$(ms_between "$T" "$(sup_after "$T" "$REAPED_TELEMETRYD" "$OUT/supervisor.log")")" ms "kill -> supervisor reaps it (20 ms tick)"
row telemetry_crash restart_ms "$(ms_between "$T" "$(sup_after "$T" "sg-telemetryd started" "$OUT/supervisor.log")")" ms "kill -> new process spawned"
row telemetry_crash control_pid_unchanged "$( [ "$(pid_of sg-controld)" = "$C0" ] && echo 1 || echo 0)" bool "sg-controld kept running"
row telemetry_crash control_deadline_misses "$(kv "$OUT/telemetry_timing.txt" deadline_misses)" count "control loop during the 3 s around the crash"
row telemetry_crash control_wake_latency_max "$(lat "$OUT/telemetry_timing.txt" wake_latency max)" us ""

# ---------------------------------------------------------------- devd crash
log "devd_crash: kill -9 sg-devd"
P=$(pid_of sg-devd)
T=$("$BIN/sg-ctl" kill KILL "$P" | t_of); mark devd_kill "$T"
i=0; while [ ! -e /dev/stormguard/state ] && [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done
sleep 1
row devd_crash restart_ms "$(ms_between "$T" "$(sup_after "$T" "sg-devd started" "$OUT/supervisor.log")")" ms "kill -> new resource manager spawned"
row devd_crash dev_back "$( cat /dev/stormguard/state > /dev/null 2>&1 && echo 1 || echo 0)" bool "/dev/stormguard/state readable again"
# The event reader was served by the old sg-devd.
kill $EVCAT 2>/dev/null
cat /dev/stormguard/events >> "$OUT/events.log" 2>&1 &
EVCAT=$!

# ---------------------------------------------------------------- controld hang
log "controld_hang: SIGSTOP sg-controld"
P=$(pid_of sg-controld)
T=$("$BIN/sg-ctl" kill STOP "$P" | t_of); mark controld_stop "$T"
sleep 4
snap state hang_state_after
snap processes hang_processes
HUNG=$(sup_after "$T" "hung: no heartbeat" "$OUT/supervisor.log")
row controld_hang detect_ms "$(ms_between "$T" "$HUNG")" ms "SIGSTOP -> supervisor sees no heartbeat (limit 250 ms)"
row controld_hang restart_ms "$(ms_between "$T" "$(sup_after "$T" "sg-controld started" "$OUT/supervisor.log")")" ms "SIGSTOP -> new sg-controld spawned"
row controld_hang first_cycle_ms "$(ms_between "$T" "$(sup_after "$T" "sg-controld recovered" "$OUT/supervisor.log")")" ms "SIGSTOP -> first control cycle of the new process"
row controld_hang recovery_ms "$(sup_value "$T" "sg-controld recovered" "$OUT/supervisor.log")" ms "detected -> first control cycle (supervisor)"
row controld_hang safe_state_after "$( [ "$(kv "$OUT/hang_state_after.txt" drive_mode)" = stopped ] && [ "$(kv "$OUT/hang_state_after.txt" armed)" = 0 ] && echo 1 || echo 0)" bool "new controller STOPPED and disarmed"

# ---------------------------------------------------------------- controld crash
# A process that fails again within 30 s of a restart waits 0.5 s (back-off);
# wait that out so the crash measures the first-restart path too.
SETTLE=${SG_SETTLE:-32}
log "controld_crash: waiting ${SETTLE} s for the restart back-off to reset"
sleep "$SETTLE"
log "controld_crash: kill -9 sg-controld"
P=$(pid_of sg-controld)
T=$("$BIN/sg-ctl" kill KILL "$P" | t_of); mark controld_kill "$T"
sleep 3
snap state crash_state_after
snap processes crash_processes
row controld_crash detect_ms "$(ms_between "$T" "$(sup_after "$T" "$REAPED_CONTROLD" "$OUT/supervisor.log")")" ms "kill -> supervisor reaps it (20 ms tick)"
row controld_crash restart_ms "$(ms_between "$T" "$(sup_after "$T" "sg-controld started" "$OUT/supervisor.log")")" ms "kill -> new sg-controld spawned"
row controld_crash first_cycle_ms "$(ms_between "$T" "$(sup_after "$T" "sg-controld recovered" "$OUT/supervisor.log")")" ms "kill -> first control cycle of the new process"
row controld_crash recovery_ms "$(sup_value "$T" "sg-controld recovered" "$OUT/supervisor.log")" ms "detected -> first control cycle (supervisor)"
row controld_crash safe_state_after "$( [ "$(kv "$OUT/crash_state_after.txt" drive_mode)" = stopped ] && [ "$(kv "$OUT/crash_state_after.txt" armed)" = 0 ] && echo 1 || echo 0)" bool "new controller STOPPED and disarmed"

# ---------------------------------------------------------------- results
trap - EXIT
finish
csv_to_json "$CSV" "$(uname -a)" > "$OUT/faults.json"
echo
cat "$CSV"
echo
echo "results: $OUT (faults.csv, faults.json, raw logs). Label them VM or PI before quoting."
