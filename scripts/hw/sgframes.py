#!/usr/bin/env python3
"""Decode StormGuard link frames (protocol v3) for hardware bring-up.

Reads what the car Pico or the Roadside Weather Unit actually sent and
turns it into numbers you can check: raw line-sensor ADC values (for the
white/black calibration), encoder counts (counts per wheel turn), ToF range,
the E-stop / failsafe flags, link health, and the weather fields.

  sgframes.py csv     run.sglog -o frames.csv     every sensor frame as one CSV row
  sgframes.py summary run.sglog [--window 0 10]   link health, ranges, flag changes
                                                  (--window: only seconds A..B after the first frame)
  sgframes.py latency run.sglog events.csv        E-stop sense -> QNX E-STOP decision
  sgframes.py serial  COM5 [--seconds 10] [-o frames.csv]
                                                  live decode of a USB serial port
                                                  (the RWU Pico; needs: pip install pyserial)

Inputs:
  *.sglog  written by `sg-controld --record` (QNX) or `sg-sim --record`.
           'R' lines are bytes from the car Pico, 'C ... {"cmd":"rwu"}' lines
           are forwarded roadside-unit frames.
  events.csv  written by scripts/hw/telemetry_log.py.

Times: `t_host_us` is the receiving computer's clock (CLOCK_MONOTONIC on
QNX, the same clock as the events' `t`). `mcu_time_us` is the Pico's clock.
Standard library only, except `serial`, which needs pyserial.
"""
import csv
import json
import struct
import sys
import time

VERSION = 3
SENSOR_BODY = 2 + 4 + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 4 + 2 + 2 + 2 + 2 + (2 + 2 + 4 + 2 + 2 * 3 + 2 + 2)
SENSOR_FMT = "<HIHhHHhhHhihHHHHhihHHHHH"  # matches core/src/protocol.cpp encode_sensor()
assert struct.calcsize(SENSOR_FMT) == SENSOR_BODY

FIELDS = ["seq", "mcu_time_us", "flags", "air_temp_cC", "humidity_cPct", "pressure_dhPa", "surface_ir_cC",
          "surface_contact_cC", "wet_raw", "wheel_drpm", "encoder_count", "pwm_applied", "cmd_seq_echo",
          "cmd_age_us", "motor_current_mA", "flags2", "wheel_r_drpm", "encoder_count_r", "pwm_applied_r",
          "line_l", "line_c", "line_r", "tof_mm", "vbat_mV"]

FLAGS = {"bme_valid": 0, "ir_valid": 1, "contact_valid": 2, "wet_valid": 3, "encoder_valid": 4,
         "motor_power": 5, "mcu_failsafe": 6, "estop_sense": 7, "driver_fault": 12}
FLAGS2 = {"vehicle": 0, "rwu": 1, "line_valid": 3, "tof_valid": 4, "fresh_tof": 5}


def crc16_ccitt(data, crc=0xFFFF):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def cobs_decode(enc):
    out, i = bytearray(), 0
    while i < len(enc):
        code = enc[i]
        i += 1
        if code == 0 or i + code - 1 > len(enc):
            return None
        out += enc[i:i + code - 1]
        i += code - 1
        if code != 0xFF and i < len(enc):
            out.append(0)
    return bytes(out)


def decode(enc):
    """One COBS frame without its 0x00 delimiter -> (dict or None, error)."""
    raw = cobs_decode(enc)
    if raw is None:
        return None, "cobs"
    if len(raw) < 4:
        return None, "length"
    if crc16_ccitt(raw[:-2]) != raw[-2] | (raw[-1] << 8):
        return None, "crc"
    if raw[1] != VERSION:
        return None, "version"
    if raw[0] == 0x02:
        return {"type": "command"}, None
    if raw[0] != 0x01:
        return None, "type"
    body = raw[2:-2]
    if len(body) != SENSOR_BODY:
        return None, "length"
    f = dict(zip(FIELDS, struct.unpack(SENSOR_FMT, body)))
    f["type"] = "sensor"
    for k, bit in FLAGS.items():
        f[k] = (f["flags"] >> bit) & 1
    for k, bit in FLAGS2.items():
        f[k] = (f["flags2"] >> bit) & 1
    return f, None


class Splitter:
    """0x00-delimited byte stream -> frames; counts errors like the QNX decoder."""

    def __init__(self):
        self.buf = bytearray()
        self.errors = {}

    def push(self, data, t, out):
        for b in data:
            if b == 0:
                if self.buf:
                    f, err = decode(bytes(self.buf))
                    if err:
                        self.errors[err] = self.errors.get(err, 0) + 1
                    elif f["type"] == "sensor":
                        f["t_host_us"] = t
                        out.append(f)
                self.buf = bytearray()
            elif len(self.buf) < 256:
                self.buf.append(b)


def read_sglog(path):
    """-> (car frames, rwu frames, errors, header)."""
    car, rwu, header = [], [], ""
    link, fwd = Splitter(), Splitter()
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            line = line.rstrip("\n")
            if line.startswith("#"):
                header = line[1:].strip()
            elif line.startswith("R "):
                _, t, hx = line.split(" ", 2)
                link.push(bytes.fromhex(hx), int(t), car)
            elif line.startswith("C ") and '"rwu"' in line:
                _, t, js = line.split(" ", 2)
                try:
                    hx = json.loads(js).get("hex", "")
                    fwd.push(bytes.fromhex(hx) + b"\x00", int(t), rwu)
                except ValueError:
                    fwd.errors["json"] = fwd.errors.get("json", 0) + 1
    errors = {f"link_{k}": v for k, v in link.errors.items()}
    errors.update({f"rwu_{k}": v for k, v in fwd.errors.items()})
    return car, rwu, errors, header


def quantiles(vals):
    s = sorted(vals)
    if not s:
        return None
    pick = lambda q: s[max(0, min(len(s) - 1, int(round(q * (len(s) - 1)))))]
    return {"min": s[0], "p05": pick(0.05), "p50": pick(0.5), "p95": pick(0.95), "max": s[-1], "n": len(s)}


def write_csv(frames, out):
    cols = ["t_host_us"] + FIELDS + list(FLAGS) + list(FLAGS2)
    w = csv.DictWriter(out, fieldnames=cols, extrasaction="ignore", lineterminator="\n")
    w.writeheader()
    for f in frames:
        w.writerow(f)


def transitions(frames, key):
    out, prev = [], None
    for f in frames:
        if f[key] != prev:
            if prev is not None:
                out.append((f["t_host_us"], prev, f[key]))
            prev = f[key]
    return out


def summary(frames, rwu, errors, header):
    print(f"log: {header or '(no header)'}")
    print(f"car frames: {len(frames)}   roadside-unit frames: {len(rwu)}   decode errors: {errors or 'none'}")
    if frames:
        dt = [(b["t_host_us"] - a["t_host_us"]) / 1000.0 for a, b in zip(frames, frames[1:])]
        gaps = sum(1 for a, b in zip(frames, frames[1:]) if (b["seq"] - a["seq"]) & 0xFFFF != 1)
        span = (frames[-1]["t_host_us"] - frames[0]["t_host_us"]) / 1e6
        print(f"span {span:.1f} s, rate {len(frames) / span if span > 0 else 0:.1f} frames/s (expect 50), seq gaps {gaps}")
        q = quantiles(dt)
        if q:
            print(f"frame interval ms: p50 {q['p50']:.1f}  p95 {q['p95']:.1f}  max {q['max']:.1f}  (bytes arrive in chunks; judge p50)")
        print("\nline sensors, raw 12-bit ADC (only frames with line_valid):")
        lv = [f for f in frames if f["line_valid"]]
        for ch in ("line_l", "line_c", "line_r"):
            q = quantiles([f[ch] for f in lv])
            if q:
                print(f"  {ch}: min {q['min']}  p05 {q['p05']}  median {q['p50']}  p95 {q['p95']}  max {q['max']}")
        print("  -> hold each sensor over white, then over tape; use the two medians as white/black"
              " (LineCalibration in core/include/stormguard/config.hpp)")
        tv = [f["tof_mm"] for f in frames if f["tof_valid"]]
        q = quantiles(tv)
        print(f"\nToF mm (valid frames {len(tv)} of {len(frames)}): "
              + (f"min {q['min']}  median {q['p50']}  max {q['max']}" if q else "none valid"))
        for side, k in (("left", "encoder_count"), ("right", "encoder_count_r")):
            print(f"encoder {side}: first {frames[0][k]}  last {frames[-1][k]}  change {frames[-1][k] - frames[0][k]}")
        print("\nflag changes (t_host_us: old -> new):")
        for key in ("estop_sense", "motor_power", "mcu_failsafe", "line_valid", "tof_valid"):
            tr = transitions(frames, key)
            shown = ", ".join(f"{t}: {a}->{b}" for t, a, b in tr[:12])
            print(f"  {key}: {shown or 'no change'}{' ...' if len(tr) > 12 else ''}")
    if rwu:
        last = rwu[-1]
        print("\nroadside unit, last frame:")
        print(f"  air {last['air_temp_cC'] / 100:.2f} C  RH {last['humidity_cPct'] / 100:.1f} %  "
              f"p {last['pressure_dhPa'] / 10:.1f} hPa  (bme_valid {last['bme_valid']})")
        print(f"  surface contact {last['surface_contact_cC'] / 100:.2f} C (valid {last['contact_valid']})  "
              f"IR valid {last['ir_valid']}  wet_raw {last['wet_raw']} (valid {last['wet_valid']})")


def latency(frames, events_csv):
    """For each E-stop sense rising edge: time to the next 'mode ... -> estop' event."""
    ev = []
    with open(events_csv, newline="", encoding="utf-8") as fh:
        for r in csv.DictReader(fh):
            if r.get("code") == "mode" and "-> estop" in r.get("text", ""):
                ev.append(float(r["t"]) * 1e6)
    rows = []
    for t, old, new in transitions(frames, "estop_sense"):
        if old == 0 and new == 1:
            nxt = [e for e in ev if e >= t - 1000]
            rows.append((t, (nxt[0] - t) / 1000.0 if nxt else None))
    print("estop_frame_t_host_us,qnx_estop_after_ms")
    for t, d in rows:
        print(f"{t},{'' if d is None else f'{d:.1f}'}")
    print("# event times have 1 ms resolution (telemetry 't' has 3 decimals); add up to one 20 ms "
          "frame period for the Pico's own sampling of the PC817.", file=sys.stderr)
    return 0 if rows else 1


def serial_live(port, seconds, out_path):
    try:
        import serial  # pyserial
    except ImportError:
        print("needs pyserial: python -m pip install pyserial", file=sys.stderr)
        return 2
    sp = Splitter()
    frames = []
    with serial.Serial(port, 115200, timeout=0.2) as s:
        t0 = time.monotonic()
        last_print = 0.0
        while seconds <= 0 or time.monotonic() - t0 < seconds:
            data = s.read(256)
            now_us = int((time.monotonic() - t0) * 1e6)
            n0 = len(frames)
            sp.push(data, now_us, frames)
            if len(frames) > n0 and time.monotonic() - last_print > 1.0:
                last_print = time.monotonic()
                f = frames[-1]
                if f["rwu"]:
                    print(f"[{now_us / 1e6:6.1f} s] RWU air {f['air_temp_cC'] / 100:6.2f} C bme={f['bme_valid']}  "
                          f"RH {f['humidity_cPct'] / 100:5.1f} %  surface {f['surface_contact_cC'] / 100:6.2f} C "
                          f"ds18b20={f['contact_valid']}  wet_raw {f['wet_raw']:4d}  frames {len(frames)} "
                          f"errors {sp.errors or 0}", flush=True)
                else:
                    print(f"[{now_us / 1e6:6.1f} s] car line {f['line_l']} {f['line_c']} {f['line_r']}  tof {f['tof_mm']} "
                          f"enc {f['encoder_count']} {f['encoder_count_r']}  estop={f['estop_sense']} "
                          f"failsafe={f['mcu_failsafe']}", flush=True)
    if out_path:
        with open(out_path, "w", newline="", encoding="utf-8") as fh:
            write_csv(frames, fh)
        print(f"wrote {len(frames)} frames to {out_path}")
    return 0 if frames else 1


def main(argv):
    if len(argv) < 3 or argv[1] not in ("csv", "summary", "latency", "serial"):
        print(__doc__)
        return 2
    cmd, src = argv[1], argv[2]
    opts = argv[3:]
    out_path = opts[opts.index("-o") + 1] if "-o" in opts else None
    if cmd == "serial":
        secs = float(opts[opts.index("--seconds") + 1]) if "--seconds" in opts else 0
        return serial_live(src, secs, out_path)
    frames, rwu, errors, header = read_sglog(src)
    if "--window" in opts:
        k = opts.index("--window")
        a, b = float(opts[k + 1]), float(opts[k + 2])
        t0 = frames[0]["t_host_us"] if frames else (rwu[0]["t_host_us"] if rwu else 0)
        keep = lambda f: a <= (f["t_host_us"] - t0) / 1e6 <= b
        frames, rwu = [f for f in frames if keep(f)], [f for f in rwu if keep(f)]
    if cmd == "csv":
        which = rwu if "--rwu" in opts else frames
        if out_path:
            with open(out_path, "w", newline="", encoding="utf-8") as fh:
                write_csv(which, fh)
            print(f"wrote {len(which)} frames to {out_path}")
        else:
            write_csv(which, sys.stdout)
        return 0
    if cmd == "summary":
        summary(frames, rwu, errors, header)
        return 0
    if len(argv) < 4:
        print("latency needs the events.csv from scripts/hw/telemetry_log.py", file=sys.stderr)
        return 2
    return latency(frames, argv[3])


if __name__ == "__main__":
    sys.exit(main(sys.argv))
