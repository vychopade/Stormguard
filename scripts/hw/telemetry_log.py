#!/usr/bin/env python3
"""Record StormGuard telemetry to CSV for hardware tests and benchmarks.

Connects to sg-telemetryd (the car, TCP 7600) or sg-sim --port, and writes
three files into an output folder:

  telemetry.ndjson   everything received, unchanged (keep it as evidence)
  telemetry.csv      one row per telemetry record (10 Hz): mode, hazard,
                     envelope, wheels, line, range, link and timing summaries
  events.csv         one row per event: t, severity, code, text

  python scripts/hw/telemetry_log.py <pi-ip>:7600 --seconds 120 --out runs/estop-1
  python scripts/hw/telemetry_log.py --from telemetry.ndjson --out runs/x   # re-export a saved file

Works on Windows, macOS and Linux with the standard library only. The
`t` column is seconds on the car's CLOCK_MONOTONIC, the same clock as the
.sglog 't_host_us' (scripts/hw/sgframes.py), so the two can be lined up.
Run it while the dashboard bridge is also connected: sg-telemetryd serves
several clients.
"""
import csv
import json
import socket
import sys
import time
from pathlib import Path

COLS = [
    ("t", lambda d: d.get("t")),
    ("cycle", lambda d: d.get("cycle")),
    ("source", lambda d: d.get("source")),
    ("mode", lambda d: d["mode"]["active"]),
    ("reason", lambda d: d["mode"]["reason"]),
    ("hazard", lambda d: d["hazard"]["class"]),
    ("risk", lambda d: d["hazard"]["risk"]),
    ("confidence", lambda d: d["hazard"]["confidence"]),
    ("surface_c", lambda d: d["hazard"]["surface_c"]),
    ("wetness", lambda d: d["hazard"]["wetness"]),
    ("icing_predicted", lambda d: d["hazard"]["icing_predicted"]),
    ("time_to_freeze_s", lambda d: d["hazard"]["time_to_freeze_s"]),
    ("mu_assumed", lambda d: d["envelope"]["mu_assumed"]),
    ("env_cap_rpm", lambda d: d["envelope"]["cap_rpm"]),
    ("env_accel_rpm_s", lambda d: d["envelope"]["accel_rpm_s"]),
    ("env_driver", lambda d: d["envelope"]["driver"]),
    ("policy", lambda d: d["envelope"]["policy"]),
    ("demand_rpm", lambda d: d["vehicle"]["demand_rpm"]),
    ("estop", lambda d: d["vehicle"]["estop"]),
    ("mcu_failsafe", lambda d: d["vehicle"]["mcu_failsafe"]),
    ("motor_power", lambda d: d["vehicle"]["motor_power"]),
    ("left_rpm", lambda d: d["car"]["left_rpm"]),
    ("right_rpm", lambda d: d["car"]["right_rpm"]),
    ("pwm_left", lambda d: d["car"]["pwm_left"]),
    ("pwm_right", lambda d: d["car"]["pwm_right"]),
    ("pwm_applied_left", lambda d: d["car"]["pwm_applied_left"]),
    ("pwm_applied_right", lambda d: d["car"]["pwm_applied_right"]),
    ("speed_mps", lambda d: d["car"]["speed_mps"]),
    ("line_seen", lambda d: d["car"]["line"]["seen"]),
    ("line_position", lambda d: d["car"]["line"]["position"]),
    ("line_lost", lambda d: d["car"]["line"]["lost"]),
    ("dark_l", lambda d: d["car"]["line"]["darkness"][0]),
    ("dark_c", lambda d: d["car"]["line"]["darkness"][1]),
    ("dark_r", lambda d: d["car"]["line"]["darkness"][2]),
    ("range_m", lambda d: d["car"]["range_m"]),
    ("stop_distance_m", lambda d: d["car"]["stop_distance_m"]),
    ("obstacle_hold", lambda d: d["car"]["obstacle_hold"]),
    ("obstacle_cap_rpm", lambda d: d["car"]["obstacle_cap_rpm"]),
    ("limiter", lambda d: d["car"]["limiter"]),
    ("rwu_alive", lambda d: d["car"]["rwu"]["alive"]),
    ("rwu_age_ms", lambda d: d["car"]["rwu"]["age_ms"]),
    ("link_alive", lambda d: d["link"]["alive"]),
    ("link_crc_errors", lambda d: d["link"]["crc_errors"]),
    ("link_losses", lambda d: d["link"]["losses"]),
    ("link_last_loss_detect_ms", lambda d: d["link"]["last_loss_detect_ms"]),
    ("timing_measured", lambda d: d["timing"]["measured"]),
    ("timing_cycles", lambda d: d["timing"]["cycles"]),
    ("deadline_misses", lambda d: d["timing"]["deadline_misses"]),
    ("wake_p50_us", lambda d: d["timing"]["wake_latency_us"]["p50"]),
    ("wake_p99_us", lambda d: d["timing"]["wake_latency_us"]["p99"]),
    ("wake_max_us", lambda d: d["timing"]["wake_latency_us"]["max"]),
    ("sensor_to_decision_p99_us", lambda d: d["timing"]["sensor_to_decision_us"]["p99"]),
    ("decision_to_tx_p99_us", lambda d: d["timing"]["decision_to_tx_us"]["p99"]),
    ("link_rtt_p50_us", lambda d: d["timing"]["link_rtt_us"]["p50"]),
    ("link_rtt_p99_us", lambda d: d["timing"]["link_rtt_us"]["p99"]),
]


def cell(fn, d):
    try:
        v = fn(d)
    except (KeyError, IndexError, TypeError):
        return ""
    if v is None:
        return ""
    if isinstance(v, bool):
        return int(v)
    return v


def lines_from_socket(addr, seconds):
    host, port = addr.rsplit(":", 1)
    t0 = time.monotonic()
    with socket.create_connection((host, int(port)), timeout=5) as s:
        s.settimeout(1.0)
        buf = b""
        while seconds <= 0 or time.monotonic() - t0 < seconds:
            try:
                chunk = s.recv(65536)
            except socket.timeout:
                continue
            if not chunk:
                print("connection closed by the car", file=sys.stderr)
                break
            buf += chunk
            *done, buf = buf.split(b"\n")
            for ln in done:
                if ln.strip():
                    yield ln.decode("utf-8", "replace")


def main(argv):
    src = None
    seconds, out, from_file = 0.0, None, None
    i = 1
    while i < len(argv):
        a = argv[i]
        if a == "--seconds":
            seconds = float(argv[i + 1]); i += 1
        elif a == "--out":
            out = Path(argv[i + 1]); i += 1
        elif a == "--from":
            from_file = argv[i + 1]; i += 1
        elif a in ("-h", "--help"):
            print(__doc__); return 0
        else:
            src = a
        i += 1
    if out is None or (src is None and from_file is None):
        print(__doc__)
        return 2
    out.mkdir(parents=True, exist_ok=True)
    lines = open(from_file, encoding="utf-8") if from_file else lines_from_socket(src, seconds)
    n_tel = n_ev = 0
    seen_ev = set()
    with open(out / "telemetry.ndjson", "w", encoding="utf-8") as raw, \
         open(out / "telemetry.csv", "w", newline="", encoding="utf-8") as tf, \
         open(out / "events.csv", "w", newline="", encoding="utf-8") as ef:
        tw = csv.writer(tf, lineterminator="\n")
        tw.writerow([c for c, _ in COLS])
        ew = csv.writer(ef, lineterminator="\n")
        ew.writerow(["seq", "t", "severity", "code", "text"])
        try:
            for ln in lines:
                ln = ln.strip()
                if not ln:
                    continue
                raw.write(ln + "\n")
                try:
                    d = json.loads(ln)
                except ValueError:
                    continue
                if d.get("type") == "telemetry":
                    tw.writerow([cell(fn, d) for _, fn in COLS])
                    n_tel += 1
                elif d.get("type") == "event" and d.get("seq") not in seen_ev:
                    seen_ev.add(d.get("seq"))
                    ew.writerow([d.get("seq"), d.get("t"), d.get("severity"), d.get("code"), d.get("text")])
                    n_ev += 1
                    print(f"event t={d.get('t')} {d.get('code')}: {d.get('text')}", flush=True)
        except KeyboardInterrupt:
            pass
    print(f"wrote {n_tel} telemetry rows and {n_ev} events to {out}")
    return 0 if n_tel else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
