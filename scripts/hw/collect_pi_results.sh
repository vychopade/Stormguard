#!/usr/bin/env bash
# Copy benchmark results and recorded runs back from the Pi and summarise
# them. Runs on the development computer (Git Bash on Windows, Linux, macOS).
#
#   scripts/hw/collect_pi_results.sh <pi-ip> [user]        # default user: qnxuser
#
# Copies ~/stormguard/results (run_matrix.sh output) and ~/stormguard/runs
# (*.sglog from --record) into benchmarks/results/pi-<date>-<time>/, then
#   * runs scripts/bench/report.py  -> summary.json, summary.md, summary.csv
#   * decodes every .sglog with scripts/hw/sgframes.py -> <name>.frames.csv
#   * writes system.txt (uname, pidin info) from the Pi
# Nothing is deleted on the Pi. SG_SSH_OPTS works as in scripts/qnx/deploy_pi.sh
# (Windows OpenSSH may need SG_SSH_OPTS="-o MACs=hmac-sha2-256").
set -euo pipefail
read -r -a o <<< "${SG_SSH_OPTS:-}"
host="${1:?usage: collect_pi_results.sh <pi-ip> [user]}"; user="${2:-qnxuser}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
py="$(command -v python3 || command -v python)"
dest="$root/benchmarks/results/pi-$(date +%Y-%m-%d-%H%M)"
mkdir -p "$dest"
ssh "${o[@]}" "$user@$host" 'uname -a; echo; pidin info' > "$dest/system.txt" 2>&1 || true
if ssh "${o[@]}" "$user@$host" 'ls stormguard/results/*.csv' >/dev/null 2>&1; then
  scp "${o[@]}" "$user@$host:stormguard/results/*" "$dest/"
  "$py" "$root/scripts/bench/report.py" "$dest"
else
  echo "no stormguard/results/*.csv on the Pi (run_matrix.sh not run yet)"
fi
if ssh "${o[@]}" "$user@$host" 'ls stormguard/runs/*.sglog' >/dev/null 2>&1; then
  mkdir -p "$dest/runs"
  scp "${o[@]}" "$user@$host:stormguard/runs/*.sglog" "$dest/runs/"
  for f in "$dest"/runs/*.sglog; do
    "$py" "$root/scripts/hw/sgframes.py" csv "$f" -o "${f%.sglog}.frames.csv"
    "$py" "$root/scripts/hw/sgframes.py" summary "$f" > "${f%.sglog}.summary.txt"
  done
fi
echo "saved in $dest. Label it (Pi, bench or track) in docs/BENCHMARKS.md before quoting any number."
