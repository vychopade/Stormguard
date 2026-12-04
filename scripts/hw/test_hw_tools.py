#!/usr/bin/env python3
"""Checks the hardware tools against a simulator recording (not measured data).

  scripts/hw/test_hw_tools.py <sg-sim binary> <repo root>
"""
import csv
import subprocess
import sys
import tempfile
from pathlib import Path

sim, root = sys.argv[1], Path(sys.argv[2])
sys.path.insert(0, str(root / "scripts" / "hw"))
import sgframes  # noqa: E402

with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    log, tel = d / "run.sglog", d / "run.ndjson"
    subprocess.run([sim, str(root / "scenarios/vehicle_faults.scn"), "--fast", "--quiet",
                    "--record", str(log), "--out", str(tel)], check=True, capture_output=True)
    car, rwu, errors, header = sgframes.read_sglog(str(log))
    assert not errors, errors
    assert len(car) > 5000 and len(rwu) > 500, (len(car), len(rwu))
    assert all(f["vehicle"] for f in car) and all(f["rwu"] for f in rwu)
    # the scenario presses the E-stop at 70 s and releases it at 75 s
    tr = sgframes.transitions(car, "estop_sense")
    assert [(round(t / 1e6), a, b) for t, a, b in tr] == [(70, 0, 1), (75, 1, 0)], tr
    out = d / "tel"
    subprocess.run([sys.executable, str(root / "scripts/hw/telemetry_log.py"), "--from", str(tel), "--out", str(out)],
                   check=True, capture_output=True)
    rows = list(csv.DictReader(open(out / "events.csv", encoding="utf-8")))
    assert any(r["code"] == "mode" and "-> estop" in r["text"] for r in rows)
    lat = subprocess.run([sys.executable, str(root / "scripts/hw/sgframes.py"), "latency", str(log), str(out / "events.csv")],
                         check=True, capture_output=True, text=True).stdout.splitlines()
    assert lat[0] == "estop_frame_t_host_us,qnx_estop_after_ms" and len(lat) == 2, lat
    assert 0 <= float(lat[1].split(",")[1]) <= 25, lat
    # a corrupted byte is counted as a CRC error, not decoded
    good = bytes.fromhex(open(log, encoding="utf-8").read().split('"hex":"')[1].split('"')[0])
    bad = bytearray(good); bad[5] ^= 0x10
    sp, frames = sgframes.Splitter(), []
    sp.push(good + b"\x00" + bytes(bad) + b"\x00", 0, frames)
    assert len(frames) == 1 and sp.errors == {"crc": 1}, sp.errors
print("hardware tools: all checks passed")
