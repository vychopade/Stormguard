#!/bin/sh
# Checks scripts/qnx/fault_lib.sh on hand-written logs (testdata/faults/;
# fixtures, not measured data). Run by ctest (bench_tools).
set -u
here=$(cd "$(dirname "$0")" && pwd)
. "$here/../qnx/fault_lib.sh"
d="$here/testdata/faults"
fails=0
check() {  # check NAME GOT WANT
  if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', want '$3'"; fails=$((fails + 1)); fi
}
T=101.990
check "weather lost after inject" "$(ms_between "$T" "$(ev_after "$T" rwu lost "$d/events.log")")" 1960
check "weather received after drop" "$(ev_after 106.990 rwu received "$d/events.log")" 107.040
check "received before inject ignored" "$(ev_after "$T" rwu received "$d/events.log")" 107.040
check "link lost" "$(ms_between 110.000 "$(ev_after 110.000 link lost "$d/events.log")")" 160
check "safe stop" "$(ev_after 110.000 mode safe_stop "$d/events.log")" 110.160
check "latch (any text)" "$(ev_after 110.000 latched "" "$d/events.log")" 110.180
check "no such event" "$(ev_after 110.000 estop "" "$d/events.log")" ""
check "ms_between empty" "$(ms_between 1.0 "")" ""
check "supervisor line" "$(sup_after 120.000 "sg-telemetryd started" "$d/supervisor.log")" 120.030
check "supervisor line before t0 skipped" "$(sup_after 125.000 "sg-controld started" "$d/supervisor.log")" 130.300
check "supervisor value" "$(sup_value 125.000 "sg-controld recovered" "$d/supervisor.log")" 83
check "kv" "$(kv "$d/timing.txt" cycles)" 500
check "kv missing" "$(kv "$d/timing.txt" nope)" ""
check "lat p99" "$(lat "$d/timing.txt" wake_latency p99)" 40
check "lat none" "$(lat "$d/timing.txt" exec p99)" ""
check "delta" "$(delta 3 10)" 7
tmp=$(mktemp -d)
CSV="$tmp/f.csv"
echo "test,metric,value,unit,note" > "$CSV"
row a detect_ms 160 ms "inject -> lost, limit 150 ms"
row a missing "" ms ""
check "csv row" "$(sed -n 2p "$CSV")" 'a,detect_ms,160,ms,"inject -> lost, limit 150 ms"'
check "csv none" "$(sed -n 3p "$CSV")" 'a,missing,none,ms,""'
csv_to_json "$CSV" "QNX x" > "$tmp/f.json"
if command -v python3 > /dev/null; then
  check "json parses" "$(python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(d["results"][0]["value"], d["results"][1]["value"], d["results"][0]["note"])' "$tmp/f.json")" "160 None inject -> lost, limit 150 ms"
fi
rm -rf "$tmp"
[ $fails -eq 0 ] && echo "fault_lib.sh: all checks passed"
exit $fails
