#!/usr/bin/env bash
# One command to see StormGuard work without hardware: builds what is
# missing, runs the real control core against the simulated car and road
# weather, and serves the console.
#
#   scripts/demo.sh                      # car in freezing drizzle, looping
#   scripts/demo.sh obstacle             # any scenarios/vehicle_<name>.scn, or a path
#   scripts/demo.sh --interactive        # drive temperature, water and faults from the console
#   scripts/demo.sh --policy reactive    # the baseline the predictive envelope is compared with
#
# Options: --port N (console, default 8080), --speed X (sim time factor,
# default 4). Ctrl-C stops everything.
set -euo pipefail
cd "$(dirname "$0")/.."

scenario=scenarios/vehicle_freeze.scn
mode=(--realtime --loop)
policy=predictive
port=8080
speed=4
rt_port=7600

while [ $# -gt 0 ]; do
  case "$1" in
    --interactive) mode=(--interactive); scenario="" ;;
    --policy) policy="$2"; shift ;;
    --port) port="$2"; shift ;;
    --speed) speed="$2"; shift ;;
    -h|--help) sed -n '2,13p' "$0"; exit 0 ;;
    *.scn) scenario="$1" ;;
    *) scenario="scenarios/vehicle_$1.scn" ;;
  esac
  shift
done
if [ -n "$scenario" ] && [ ! -f "$scenario" ]; then
  echo "no such scenario: $scenario (have: $(ls scenarios | tr '\n' ' '))" >&2
  exit 2
fi

need() { command -v "$1" >/dev/null || { echo "demo.sh needs $1 ($2)" >&2; exit 1; }; }
need cmake "CMake >= 3.20"
need node "Node.js 22"

if [ ! -x build/sim/sg-sim ]; then
  echo "== building the C++ core and simulator"
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build build -j --target sg-sim
fi
if [ ! -f dashboard/dist/index.html ]; then
  echo "== building the console"
  (cd dashboard && npm ci --no-audit --no-fund && npm run build)
elif [ ! -d dashboard/node_modules ]; then
  (cd dashboard && npm ci --no-audit --no-fund)
fi

pids=()
cleanup() { for p in "${pids[@]}"; do kill "$p" 2>/dev/null || true; done; wait 2>/dev/null || true; }
trap cleanup EXIT INT TERM

sim_args=("${mode[@]}" --port "$rt_port" --policy "$policy" --quiet)
[ "${mode[0]}" = --realtime ] && sim_args+=(--speed "$speed")
echo "== simulated car: ${scenario:-interactive} (policy $policy)"
./build/sim/sg-sim ${scenario:+"$scenario"} "${sim_args[@]}" &
pids+=($!)
sleep 1
kill -0 "${pids[0]}" 2>/dev/null || { echo "sg-sim did not start" >&2; exit 1; }

node dashboard/bridge/server.mjs --runtime "127.0.0.1:$rt_port" --port "$port" &
pids+=($!)
echo "== console: http://localhost:$port  (the top bar shows SIMULATION; Ctrl-C to stop)"
wait -n "${pids[@]}"
