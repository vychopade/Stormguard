#!/usr/bin/env python3
"""Checks report.py arithmetic on a hand-written 4-cycle fixture (not measured data)."""
import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import report  # noqa: E402

here = Path(__file__).parent
r = report.load(here / "testdata" / "fixture.csv", 20_000_000, 5_000_000)
assert r["cycles"] == 4
assert r["wake_latency_us"]["p50"] == 20.0, r          # sorted 10,20,30,5000 -> rank 2
assert r["wake_latency_us"]["max"] == 5000.0
# wake times 10us, 20.03ms, 40.02ms, 65ms -> jitters 20, 10, 4980 us
assert r["period_jitter_us"]["n"] == 3
assert r["period_jitter_us"]["max"] == 4980.0
assert r["period_jitter_us"]["p50"] == 20.0
assert r["deadline_misses"] == 1   # 5000 + 130 us > 5000 us
with tempfile.TemporaryDirectory() as d:
    shutil.copy(here / "testdata" / "fixture.csv", Path(d) / "x.csv")
    assert report.main([d]) == 0
    assert (Path(d) / "summary.json").exists()
print("report.py: all checks passed")

# suite_report.py on a hand-written suite folder (fixture, not measured data).
import suite_report  # noqa: E402

s = suite_report.build(here / "testdata" / "suite")
assert s["manifest"]["uname"] == "QNX fixture 8.0.0"
assert s["sched"]["fifo40_idle"]["cycles"] == 4
assert s["ipc"]["idle"]["ping"]["p50"] == 12.0 and s["ipc"]["idle"]["snapshot"]["max"] == 60.0
assert s["faults"][0]["value"] == 160 and s["faults"][1]["value"] is None
assert s["trace"] is None
md = suite_report.markdown(s, "VM")
assert "not measured" in md and "Missing (no trace" in md and "**VM**" in md
with tempfile.TemporaryDirectory() as d:
    shutil.copytree(here / "testdata" / "suite", Path(d) / "s")
    assert suite_report.main([str(Path(d) / "s"), "--label", "VM"]) == 0
    assert (Path(d) / "s" / "suite.json").exists()
print("suite_report.py: all checks passed")
