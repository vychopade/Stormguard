#!/usr/bin/env python3
"""Forward Roadside Weather Unit frames from a USB serial port to the car.

The dashboard bridge's own forwarder (`--rwu`, dashboard/bridge/rwu.mjs)
opens the serial port as a file after `stty raw`, which works on Linux and
macOS but NOT on Windows. On a Windows laptop run this instead, next to the
bridge (start the bridge WITHOUT --rwu):

  python -m pip install pyserial                 # once
  python scripts/hw/rwu_forward.py COM5 <pi-ip>:7601
  python scripts/hw/rwu_forward.py /dev/ttyACM0 192.168.1.50:7601   # Linux/macOS also work

It does exactly what the bridge does: splits the byte stream at the 0x00
delimiters, forwards whole frames unchanged (sg-controld checks the CRC and
the RWU flag), reconnects to the car every 2 s when the connection drops,
and drops frames while the car is unreachable instead of queueing stale
weather. Prints a status line every 5 s. Ctrl-C stops it.
"""
import socket
import sys
import time


def main(argv):
    if len(argv) != 3 or ":" not in argv[2]:
        print(__doc__)
        return 2
    try:
        import serial  # pyserial
    except ImportError:
        print("needs pyserial: python -m pip install pyserial", file=sys.stderr)
        return 2
    port, target = argv[1], argv[2]
    host, tport = target.rsplit(":", 1)
    stats = {"frames_in": 0, "frames_sent": 0, "dropped": 0, "overflows": 0}
    sock, next_try, last_status = None, 0.0, time.monotonic()
    buf, discarding = bytearray(), False
    with serial.Serial(port, 115200, timeout=0.1) as ser:
        print(f"reading {port}, forwarding to {host}:{tport}", flush=True)
        try:
            while True:
                now = time.monotonic()
                if sock is None and now >= next_try:
                    try:
                        sock = socket.create_connection((host, int(tport)), timeout=2)
                        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                        print(f"connected to the car at {host}:{tport}", flush=True)
                    except OSError as e:
                        sock, next_try = None, now + 2.0
                        print(f"car not reachable ({e}); retrying in 2 s", flush=True)
                for b in ser.read(512):
                    if b == 0:
                        if buf and not discarding:
                            stats["frames_in"] += 1
                            frame = bytes(buf) + b"\x00"
                            if sock is None:
                                stats["dropped"] += 1
                            else:
                                try:
                                    sock.sendall(frame)
                                    stats["frames_sent"] += 1
                                except OSError as e:
                                    print(f"lost the car ({e})", flush=True)
                                    sock.close()
                                    sock, next_try = None, time.monotonic() + 2.0
                                    stats["dropped"] += 1
                        buf, discarding = bytearray(), False
                    elif discarding:
                        pass
                    elif len(buf) >= 256:
                        stats["overflows"] += 1
                        buf, discarding = bytearray(), True
                    else:
                        buf.append(b)
                if now - last_status >= 5.0:
                    last_status = now
                    print(f"status: in {stats['frames_in']}  sent {stats['frames_sent']}  dropped {stats['dropped']}  "
                          f"overflows {stats['overflows']}  car {'connected' if sock else 'not connected'}", flush=True)
        except KeyboardInterrupt:
            pass
    print(f"stopped: {stats}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
