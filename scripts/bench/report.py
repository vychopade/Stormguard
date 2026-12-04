#!/usr/bin/env python3
"""Summarise sg-controld --cycle-csv files into JSON + a Markdown table.

    scripts/bench/report.py benchmarks/results/ [--period-ms 20] [--deadline-us 5000]

Writes summary.json, summary.md and summary.csv into the same folder.
Per configuration it reports n, median, p95, p99 and max for:
  wake_latency  time from the ideal release instant to the control thread running
  period_jitter |(wake[i] - wake[i-1]) - period|
  exec          hazard + supervisor + control computation
  tx            command computed to UART write returned
plus deadline misses (wake latency + exec above the deadline).

Quantiles are nearest-rank, matching core/src/stats.cpp. No smoothing, no
outlier removal: max is the true maximum observed.
"""
import csv
import json
import math
import sys
from pathlib import Path


def nearest_rank(sorted_vals, q):
    if not sorted_vals:
        return None
    k = max(1, math.ceil(q * len(sorted_vals)))
    return sorted_vals[k - 1]


def summarise(vals):
    s = sorted(vals)
    return {
        "n": len(s),
        "p50": nearest_rank(s, 0.50),
        "p95": nearest_rank(s, 0.95),
        "p99": nearest_rank(s, 0.99),
        "max": s[-1] if s else None,
    }


def load(path, period_ns, deadline_ns):
    wake, lat, exe, tx = [], [], [], []
    misses = 0
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            rel = int(row["release_ns"])
            wl = int(row["wake_latency_ns"])
            ex = int(row["exec_ns"])
            wake.append(rel + wl)
            lat.append(wl / 1000.0)
            exe.append(ex / 1000.0)
            tx.append(int(row["tx_ns"]) / 1000.0)
            if wl + ex > deadline_ns or int(row["deadline_miss"]):
                misses += 1
    jitter = [abs((b - a) - period_ns) / 1000.0 for a, b in zip(wake, wake[1:])]
    return {
        "cycles": len(lat),
        "deadline_misses": misses,
        "wake_latency_us": summarise(lat),
        "period_jitter_us": summarise(jitter),
        "exec_us": summarise(exe),
        "tx_us": summarise(tx),
    }


def read_env(path):
    env = {}
    if path.exists():
        for line in path.read_text().splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                env[k] = v
    return env


def fmt(v):
    return "-" if v is None else (f"{v:.1f}" if v < 100 else f"{v:.0f}")


def write_summary_csv(path, results):
    """One row per configuration and metric: easy to paste into a spreadsheet."""
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["config", "metric", "n", "p50_us", "p95_us", "p99_us", "max_us", "cycles", "deadline_misses"])
        for name, r in results.items():
            for metric in ("wake_latency_us", "period_jitter_us", "exec_us", "tx_us"):
                m = r[metric]
                w.writerow([name, metric, m["n"], m["p50"], m["p95"], m["p99"], m["max"], r["cycles"], r["deadline_misses"]])


def main(argv):
    args, opts, i = [], {}, 0
    while i < len(argv):
        if argv[i].startswith("--") and i + 1 < len(argv):
            opts[argv[i]] = argv[i + 1]
            i += 2
        else:
            args.append(argv[i])
            i += 1
    period_ns = int(float(opts.get("--period-ms", 20)) * 1e6)
    deadline_ns = int(float(opts.get("--deadline-us", 5000)) * 1e3)
    if not args:
        print(__doc__)
        return 2
    d = Path(args[0])
    files = sorted(d.glob("*.csv"))
    if not files:
        print(f"no *.csv in {d}", file=sys.stderr)
        return 1
    results = {}
    for p in files:
        r = load(p, period_ns, deadline_ns)
        r["env"] = read_env(p.with_suffix(".env"))
        results[p.stem] = r
    (d / "summary.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    lines = [
        "| Config | Cycles | Wake latency p50 / p99 / max (µs) | Period jitter p50 / p99 / max (µs) | Exec p99 (µs) | Deadline misses |",
        "|---|---:|---:|---:|---:|---:|",
    ]
    for name, r in results.items():
        w, j = r["wake_latency_us"], r["period_jitter_us"]
        lines.append(
            f"| {name} | {r['cycles']} | {fmt(w['p50'])} / {fmt(w['p99'])} / {fmt(w['max'])} | "
            f"{fmt(j['p50'])} / {fmt(j['p99'])} / {fmt(j['max'])} | {fmt(r['exec_us']['p99'])} | {r['deadline_misses']} |"
        )
    (d / "summary.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    write_summary_csv(d / "summary.csv", results)
    print("\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
