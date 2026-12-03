#!/usr/bin/env python3
"""Compare the decisions in two telemetry NDJSON files (e.g. a live run and its
replay). Fields that legitimately differ (source, runtime labels, timing) are
ignored; everything the controller decided must match exactly.

    scripts/compare_runs.py live.ndjson replay.ndjson
"""
import json
import sys

KEYS = ("t", "cycle", "mode", "hazard", "channels", "vehicle", "link")


def telemetry(path):
    with open(path) as f:
        for line in f:
            j = json.loads(line)
            if j.get("type") == "telemetry":
                yield {k: j[k] for k in KEYS}


def main(a, b):
    ta, tb = list(telemetry(a)), list(telemetry(b))
    if len(ta) != len(tb):
        print(f"telemetry count differs: {len(ta)} vs {len(tb)}")
        return 1
    for i, (x, y) in enumerate(zip(ta, tb)):
        if x != y:
            for k in KEYS:
                if x[k] != y[k]:
                    print(f"record {i} (t={x['t']}): field '{k}' differs")
                    break
            return 1
    print(f"{len(ta)} telemetry records identical in {', '.join(KEYS)}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    sys.exit(main(sys.argv[1], sys.argv[2]))
