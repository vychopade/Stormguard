# Helpers for fault_suite.sh: pull timestamps out of the logs and write the
# results as CSV and JSON. POSIX sh + awk, so they run on the QNX target and
# are tested on the host (scripts/bench/test_fault_lib.sh, ctest bench_tools).
#
# Clock: sg-controld stamps events with CLOCK_MONOTONIC (seconds, 3 decimals
# in /dev/stormguard/events), sg-supervisor stamps its log lines with the same
# clock, and `sg-ctl now|kill|cmd` prints it too, so times from all three can
# be subtracted directly. Resolution is 1 ms.

# ev_after T0 CODE TEXT FILE -> time of the first event at or after T0 whose
# code is CODE and whose line contains TEXT ("" matches any). Event lines:
#   <seq> <t> <severity> <code> <text...>
ev_after() {
  awk -v t0="$1" -v code="$2" -v pat="$3" \
    '($2 + 0) >= (t0 + 0) && $4 == code && (pat == "" || index($0, pat)) { print $2; exit }' "$4"
}

# sup_after T0 TEXT FILE -> time of the first supervisor log line at or after
# T0 that contains TEXT. Lines: "sg-supervisor: [<t>] <message>".
sup_after() {
  awk -v t0="$1" -v pat="$2" '
    $1 == "sg-supervisor:" && index($0, pat) {
      ts = $2; gsub(/[][]/, "", ts)
      if ((ts + 0) >= (t0 + 0)) { print ts; exit }
    }' "$3"
}

# sup_value T0 TEXT FILE -> the integer after "in " on that line, e.g. the N of
# "sg-controld recovered in N ms (first control cycle)".
sup_value() {
  awk -v t0="$1" -v pat="$2" '
    $1 == "sg-supervisor:" && index($0, pat) {
      ts = $2; gsub(/[][]/, "", ts)
      if ((ts + 0) >= (t0 + 0)) {
        for (i = 3; i < NF; i++) if ($i == "in") { print $(i + 1) + 0; exit }
      }
    }' "$3"
}

# ms_between A B -> (B - A) in whole milliseconds; empty if either is empty.
ms_between() {
  [ -n "$1" ] && [ -n "$2" ] || { echo ""; return; }
  awk -v a="$1" -v b="$2" 'BEGIN { printf "%.0f\n", (b - a) * 1000 }'
}

# kv FILE KEY -> value of "KEY=value" (first match).
kv() {
  awk -v k="$2" 'index($0, k "=") == 1 { print substr($0, length(k) + 2); exit }' "$1" 2>/dev/null
}

# lat FILE KEY FIELD -> one field of a timing row such as
#   wake_latency_us=p50:12 p99:40 max:95 n:500
# e.g. lat timing.txt wake_latency p99 -> 40
lat() {
  kv "$1" "$2_us" | tr ' ' '\n' | awk -F: -v f="$3" '$1 == f { print $2; exit }'
}

# delta A B -> B - A for integer counters; empty if either is empty.
delta() {
  [ -n "$1" ] && [ -n "$2" ] || { echo ""; return; }
  echo $(( $2 - $1 ))
}

# row TEST METRIC VALUE UNIT NOTE -> appends one CSV row to $CSV. An empty
# VALUE is written as "none" (not measured), never as 0.
row() {
  v=$3
  [ -n "$v" ] || v=none
  printf '%s,%s,%s,%s,"%s"\n' "$1" "$2" "$v" "$4" "$5" >> "$CSV"
}

# csv_to_json CSV LABEL -> JSON document on stdout:
#   {"label": ..., "results": [{"test":..,"metric":..,"value":..,"unit":..,"note":..}, ...]}
# Numeric values stay numbers, "none" becomes null.
csv_to_json() {
  awk -v label="$2" '
    function esc(s) { gsub(/\\/, "\\\\", s); gsub(/"/, "\\\"", s); return s }
    NR == 1 { next }
    {
      line = $0
      q = index(line, ",\"")
      note = substr(line, q + 2); sub(/"$/, "", note)
      split(substr(line, 1, q - 1), f, ",")
      if (f[3] == "none") val = "null"
      else if (f[3] ~ /^-?[0-9]+(\.[0-9]+)?$/) val = f[3]
      else val = "\"" esc(f[3]) "\""
      out[n++] = sprintf("    {\"test\": \"%s\", \"metric\": \"%s\", \"value\": %s, \"unit\": \"%s\", \"note\": \"%s\"}",
                         esc(f[1]), esc(f[2]), val, esc(f[4]), esc(note))
    }
    END {
      printf "{\n  \"label\": \"%s\",\n  \"results\": [\n", esc(label)
      for (i = 0; i < n; i++) printf "%s%s\n", out[i], (i < n - 1 ? "," : "")
      printf "  ]\n}\n"
    }' "$1"
}
