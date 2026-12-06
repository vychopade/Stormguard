#!/bin/sh
# On-target check of the QNX-specific features: /dev/stormguard (sg-devd),
# sg-supervisor (restart and hang detection) and least privilege. Runs ON
# the target (QNX VM or Pi) as root, with the simulated car, so it needs no
# hardware:
#
#   cd /data/stormguard && sh qnx_features_test.sh [uid:gid]   # default 1000:1000
#
# Prints PASS/FAIL per check and a transcript; exit status = number of FAILs.
set -u
BIN=${SG_BIN:-./bin}
RUNAS=${1:-1000:1000}
FAILS=0
pass() { echo "PASS $*"; }
fail() { echo "FAIL $*"; FAILS=$((FAILS + 1)); }
show() { echo "\$ $*"; sh -c "$*" 2>&1 | sed 's/^/  /'; }
field() { grep "^$2" "$1" 2>/dev/null | head -1; }

rm -f /tmp/sg-link
"$BIN/sg-simlink" --prio 50 --vehicle --link /tmp/sg-link --rwu-to 127.0.0.1:7601 > /tmp/simlink.out 2>&1 &
SL=$!
sleep 1
[ -s /tmp/sg-link ] || { echo "sg-simlink did not start"; cat /tmp/simlink.out; exit 1; }
DEV=$(cat /tmp/sg-link)
# The pty must be usable by the unprivileged uid that sg-controld becomes;
# it is opened before the drop, so this is only for re-opens.
"$BIN/sg-supervisor" --run-as "$RUNAS" -- -d "$DEV" --vehicle > /tmp/sup.log 2>&1 &
SUP=$!
sleep 4

echo "== files"
show "ls -l /dev/stormguard"
[ -e /dev/stormguard/state ] && pass "/dev/stormguard/state exists" || fail "/dev/stormguard/state missing"
show "cat /dev/stormguard/state"
cat /dev/stormguard/state > /tmp/state.txt 2>&1
grep -q '^mode=' /tmp/state.txt && pass "state has mode=" || fail "state unreadable"
grep -q '^drive_mode=stopped' /tmp/state.txt && grep -q '^armed=0' /tmp/state.txt \
  && pass "car starts STOPPED and disarmed (drive_mode, armed in state)" || fail "state lacks drive_mode=stopped / armed=0"
show "cat /dev/stormguard/envelope"
show "cat /dev/stormguard/timing"
grep -q '^measured=1' /dev/stormguard/timing && pass "timing measured on QNX" || fail "timing not measured"
show "cat /dev/stormguard/processes"

echo "== writes"
show "echo 60 > /dev/stormguard/demand_rpm"
sleep 1
show "echo fast > /dev/stormguard/demand_rpm"
echo fast > /dev/stormguard/demand_rpm 2>/dev/null && fail "garbage demand accepted" || pass "garbage demand rejected"
echo 500 > /dev/stormguard/demand_rpm 2>/dev/null && fail "out-of-range demand accepted" || pass "out-of-range demand rejected"
show "echo 1 > /dev/stormguard/reset_timing"

echo "== event stream (cat blocks; 3 s sample)"
cat /dev/stormguard/events > /tmp/events.txt 2>&1 &
CAT=$!
sleep 3
kill -INT $CAT 2>/dev/null; sleep 1; kill -KILL $CAT 2>/dev/null
show "cat /tmp/events.txt"
[ -s /tmp/events.txt ] && pass "events stream readable" || fail "no events read"

echo "== least privilege"
show "pidin -f anpU | grep -E 'sg-|pid'"
show "cat /tmp/sup.log"
grep -q 'sg-controld: running as uid' /tmp/sup.log && pass "sg-controld dropped to uid" || fail "sg-controld did not report a uid drop"
grep -q 'sg-devd: running as uid' /tmp/sup.log && pass "sg-devd dropped to uid" || fail "sg-devd did not report a uid drop"

pid_of() { grep "^$1 " /dev/stormguard/processes | sed 's/.*pid=\([0-9]*\).*/\1/'; }

echo "== permission boundary on the control channel"
if [ -x "$BIN/sg-ctl" ]; then
  show "$BIN/sg-ctl cmd '{\"cmd\":\"reset_timing\"}'"
  "$BIN/sg-ctl" cmd '{"cmd":"reset_timing"}' > /dev/null 2>&1 && pass "root may send commands" || fail "root command refused"
  if command -v on > /dev/null; then
    # uid 2000 must reach the program: on the Pi QSTI the deploy folder is in
    # qnxuser's mode-710 home, so use a world-executable copy in /tmp.
    CTL2000=/tmp/sg-ctl-uid2000; cp "$BIN/sg-ctl" "$CTL2000" && chmod 755 "$CTL2000"
    show "on -u 2000:2000 $CTL2000 cmd '{\"cmd\":\"reset_timing\"}'"
    on -u 2000:2000 "$CTL2000" cmd '{"cmd":"reset_timing"}' > /tmp/ctl2000.txt 2>&1
    grep -q 'refused' /tmp/ctl2000.txt && pass "uid 2000 may not send commands" \
      || { cat /tmp/ctl2000.txt; fail "uid 2000 command not refused"; }
    on -u 2000:2000 cat /dev/stormguard/state > /dev/null 2>&1 && pass "uid 2000 may still read /dev/stormguard/state" \
      || fail "uid 2000 cannot read state"
  else
    echo "SKIP uid 2000 checks: no 'on' utility on this image"
  fi
else
  echo "SKIP permission boundary: $BIN/sg-ctl missing"
fi

echo "== crash: kill -9 sg-telemetryd"
T1=$(pid_of sg-telemetryd)
kill -9 "$T1"
sleep 2
T2=$(pid_of sg-telemetryd)
show "cat /dev/stormguard/processes"
[ -n "$T2" ] && [ "$T2" != "0" ] && [ "$T2" != "$T1" ] && pass "sg-telemetryd restarted ($T1 -> $T2)" || fail "sg-telemetryd not restarted"
grep '^sg-telemetryd ' /dev/stormguard/processes | grep -q 'recovery_ms=[0-9]' && pass "recovery time reported" || fail "no recovery_ms for sg-telemetryd"

echo "== hang: SIGSTOP sg-controld (loop stops, process stays)"
C1=$(pid_of sg-controld)
kill -STOP "$C1"
sleep 2
C2=$(pid_of sg-controld)
show "cat /dev/stormguard/processes"
show "tail -5 /tmp/sup.log"
grep -q 'hung: no heartbeat' /tmp/sup.log && pass "hang detected by heartbeat" || fail "hang not detected"
[ -n "$C2" ] && [ "$C2" != "0" ] && [ "$C2" != "$C1" ] && pass "sg-controld restarted after hang ($C1 -> $C2)" || fail "sg-controld not restarted after hang"
sleep 3
show "cat /dev/stormguard/state"

echo "== crash: kill -9 sg-controld"
C3=$(pid_of sg-controld)
kill -9 "$C3"
sleep 2
C4=$(pid_of sg-controld)
[ -n "$C4" ] && [ "$C4" != "0" ] && [ "$C4" != "$C3" ] && pass "sg-controld restarted after crash ($C3 -> $C4)" || fail "sg-controld not restarted after crash"
show "cat /dev/stormguard/processes"

echo "== shutdown"
kill -TERM $SUP; sleep 2
kill -TERM $SL 2>/dev/null
show "cat /tmp/sup.log"
echo "FAILS=$FAILS"
exit $FAILS
