#!/usr/bin/env python3
"""Keeps the headline numbers in the docs honest.

  scripts/check_docs.py <sg_tests> <repo root>

Fails when
  * a "<N> unit test cases" claim in a headline doc differs from what
    sg_tests actually runs,
  * an "A → B" overspeed claim (rpm·s) quotes numbers that are not in
    benchmarks/policy_comparison.md (regenerate it with
    scripts/eval_policies.py ... --out benchmarks/policy_comparison.md),
  * a headline doc still carries a status phrase known to be stale.
"""
import re, subprocess, sys
from pathlib import Path

DOCS = ["README.md", "PROGRESS.md", "PROJECT_PLAN.md", "docs/JUDGING.md", "docs/DEVPOST.md", "docs/VEHICLE.md",
        "docs/QNX.md"]
STALE = [
    "local only",
    "not yet ordered",
    "not yet built with qnx sdp",
    "publishing waits",
    "motoron, e-stop",
    "parts are not\nordered",
    "nothing has been built, flashed or run on qnx",
]


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    tests, root = argv[1], Path(argv[2])
    out = subprocess.run([tests], capture_output=True, text=True).stdout
    m = re.search(r"(\d+) test cases, (\d+) failed", out)
    if not m:
        print("FAIL could not read the test count from sg_tests", file=sys.stderr)
        return 1
    n_cases = int(m.group(1))
    bench = (root / "benchmarks/policy_comparison.md").read_text(encoding="utf-8")
    bench_numbers = set(re.findall(r"\|\s*(\d+(?:\.\d+)?)\s*(?=\|)", bench))
    failures = []
    for rel in DOCS:
        path = root / rel
        if not path.exists():
            continue
        for lineno, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            where = f"{rel}:{lineno}"
            for c in re.findall(r"(\d+) unit test cases", line):
                if int(c) != n_cases:
                    failures.append(f"{where}: says {c} unit test cases, sg_tests runs {n_cases}")
            if "rpm·s" in line or "overspeed" in line.lower():
                for a, b in re.findall(r"(\d+(?:\.\d+)?) → (\d+(?:\.\d+)?)", line):
                    for v in (a, b):
                        if v not in bench_numbers:
                            failures.append(f"{where}: {a} → {b} is not in benchmarks/policy_comparison.md")
                            break
            low = line.lower()
            for phrase in STALE:
                if phrase in low:
                    failures.append(f"{where}: stale status phrase '{phrase}'")
    for f in failures:
        print("FAIL", f, file=sys.stderr)
    if not failures:
        print(f"docs consistent: {n_cases} unit test cases, A/B numbers match the benchmark table")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
