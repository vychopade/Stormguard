#!/usr/bin/env bash
# Record a scenario, replay the log, and require identical decisions.
#   scripts/replay_check.sh <build-dir> <scenario.scn>
set -euo pipefail
build=$1; scn=$2
root="$(cd "$(dirname "$0")/.." && pwd)"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
"$build/sim/sg-sim" "$scn" --fast --quiet --record "$tmp/run.sglog" --out "$tmp/live.ndjson" >/dev/null
"$build/sim/sg-replay" "$tmp/run.sglog" --out "$tmp/replay.ndjson" 2>/dev/null
python3 "$root/scripts/compare_runs.py" "$tmp/live.ndjson" "$tmp/replay.ndjson"
