#!/usr/bin/env python3
"""One Markdown page and one JSON file for a bench_suite.sh result folder.

    python3 scripts/bench/suite_report.py benchmarks/results/<suite-folder> [--label VM|PI]

Reads what the target wrote (nothing is recomputed or smoothed):
  manifest.txt          target, date, minutes per run
  sched/*.csv (+ .env)  per-cycle timing -> report.py statistics
  ipc/ipc_*.txt         sg-ipcbench result lines
  faults/faults.csv     fault-suite rows
  trace/trace_summary.txt
Writes suite.json and suite.md into the folder. A missing part is reported
as missing, never filled in.
"""
import csv
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import report  # noqa: E402

IPC_RE = re.compile(
    r"^(ping|snapshot)\s+n=(\d+)\s+min ([\d.]+)\s+mean ([\d.]+)\s+p50 ([\d.]+)\s+p95 ([\d.]+)\s+p99 ([\d.]+)\s+max ([\d.]+)"
)


def read_kv(path):
    out = {}
    if path.exists():
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                out[k.strip()] = v.strip()
    return out


def parse_ipc(path):
    rows = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        m = IPC_RE.match(line.strip())
        if m:
            keys = ("n", "min", "mean", "p50", "p95", "p99", "max")
            vals = [int(m.group(2))] + [float(x) for x in m.groups()[2:]]
            rows[m.group(1)] = dict(zip(keys, vals))
    return rows


def parse_faults(path):
    out = []
    with open(path, newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            v = r["value"]
            if v == "none":
                val = None
            else:
                try:
                    val = int(v) if re.fullmatch(r"-?\d+", v) else float(v)
                except ValueError:
                    val = v
            out.append({"test": r["test"], "metric": r["metric"], "value": val, "unit": r["unit"], "note": r["note"]})
    return out


def build(folder, period_ns=20_000_000, deadline_ns=5_000_000):
    d = Path(folder)
    suite = {"folder": d.name, "manifest": read_kv(d / "manifest.txt"), "sched": None, "ipc": None, "faults": None,
             "trace": None}
    sched = sorted((d / "sched").glob("*.csv")) if (d / "sched").is_dir() else []
    sched = [p for p in sched if p.name != "summary.csv"]
    if sched:
        suite["sched"] = {}
        for p in sched:
            r = report.load(p, period_ns, deadline_ns)
            r["env"] = report.read_env(p.with_suffix(".env"))
            suite["sched"][p.stem] = r
    ipc = sorted((d / "ipc").glob("ipc_*.txt")) if (d / "ipc").is_dir() else []
    if ipc:
        suite["ipc"] = {p.stem.replace("ipc_", ""): parse_ipc(p) for p in ipc}
    if (d / "faults" / "faults.csv").exists():
        suite["faults"] = parse_faults(d / "faults" / "faults.csv")
    if (d / "trace" / "trace_summary.txt").exists():
        suite["trace"] = read_kv(d / "trace" / "trace_summary.txt")
    return suite


def fmt(v, unit=""):
    if v is None:
        return "not measured"
    if isinstance(v, float):
        v = f"{v:.1f}" if v < 100 else f"{v:.0f}"
    return f"{v} {unit}".strip()


def markdown(suite, label):
    m = suite["manifest"]
    out = [f"# StormGuard QNX suite: {suite['folder']} ({label})", ""]
    out.append(f"Target: `{m.get('uname', 'unknown')}`, run {m.get('date', 'unknown')}, "
               f"{m.get('minutes_per_run', '?')} min per scheduling configuration.")
    out.append(f"Every number below is **{label}**. VM timing is the hypervisor's, not a Raspberry Pi's.")
    out.append("")
    out.append("## Scheduling (wake latency = release instant to control thread running)")
    if suite["sched"]:
        out.append("")
        out.append("| Config | Cycles | Wake p50 / p99 / max (µs) | Jitter p99 / max (µs) | Exec p99 (µs) | Deadline misses |")
        out.append("|---|---:|---:|---:|---:|---:|")
        for name, r in suite["sched"].items():
            w, j = r["wake_latency_us"], r["period_jitter_us"]
            out.append(f"| {name} | {r['cycles']} | {report.fmt(w['p50'])} / {report.fmt(w['p99'])} / {report.fmt(w['max'])} | "
                       f"{report.fmt(j['p99'])} / {report.fmt(j['max'])} | {report.fmt(r['exec_us']['p99'])} | {r['deadline_misses']} |")
    else:
        out += ["", "Missing (no sched/*.csv)."]
    out += ["", "## Message passing (sg-ipcbench round trips, µs)"]
    if suite["ipc"]:
        out += ["", "| Run | Request | n | p50 | p99 | max |", "|---|---|---:|---:|---:|---:|"]
        for run, rows in suite["ipc"].items():
            for kind, r in rows.items():
                out.append(f"| {run} | {kind} | {r['n']} | {r['p50']:.2f} | {r['p99']:.2f} | {r['max']:.2f} |")
    else:
        out += ["", "Missing (no ipc/ipc_*.txt)."]
    out += ["", "## Fault injection"]
    if suite["faults"]:
        out += ["", "| Test | Metric | Value | Note |", "|---|---|---:|---|"]
        for r in suite["faults"]:
            out.append(f"| {r['test']} | {r['metric']} | {fmt(r['value'], r['unit'])} | {r['note']} |")
    else:
        out += ["", "Missing (no faults/faults.csv)."]
    out += ["", "## Kernel trace"]
    if suite["trace"]:
        out += [""] + [f"- {k}: {v}" for k, v in suite["trace"].items()]
    else:
        out += ["", "Missing (no trace/trace_summary.txt)."]
    return "\n".join(out) + "\n"


def main(argv):
    if not argv:
        print(__doc__)
        return 2
    folder = Path(argv[0])
    label = "UNLABELLED"
    if "--label" in argv:
        label = argv[argv.index("--label") + 1]
    suite = build(folder)
    suite["label"] = label
    (folder / "suite.json").write_text(json.dumps(suite, indent=2) + "\n", encoding="utf-8")
    md = markdown(suite, label)
    (folder / "suite.md").write_text(md, encoding="utf-8")
    print(md)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
