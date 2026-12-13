# Troubleshooting

Find the symptom, work down the causes in order (most likely first). When
power is involved: **press the E-stop, take a cell out, unplug USB** before
changing any wire. If something is hot or smells, do that first and think
second.

## 0. Diagnostic decision tree

```
START: what is wrong?
│
├─ Nothing lights / no power anywhere ─────────────────────────► §7 Power
│
├─ Pi problem?
│   ├─ no boot, no network ───────────────────────────────────► §1 Pi boot
│   └─ boots, but deploy / start fails ───────────────────────► §2 QNX deploy
│
├─ A Pico problem?
│   ├─ no RP2350 drive / no COM port ─────────────────────────► §3 Pico not detected
│   ├─ CAR red lamp flashes forever while StormGuard runs ─────► §4 Serial link
│   └─ RWU frames missing or invalid ─────────────────────────► §4, §5
│
├─ Console problem?
│   ├─ "runtime disconnected" / blank page ───────────────────► §10 Dashboard
│   ├─ a sensor reads wrong or "stale" ───────────────────────► §5 Sensors
│   └─ E-STOP shown with the button released ─────────────────► §7 Power (VBAT_SW, fuse, PC817)
│
└─ Motion problem? (car on the stand!)
    ├─ wheels never move ─────────────────────────────────────► §6a
    ├─ one wheel backwards / negative speed ──────────────────► §6b
    ├─ wheels stop on their own ──────────────────────────────► §8 Watchdogs / stall
    └─ Pico or Pi resets when motors start ───────────────────► §7 Power
```

Before any deep dive, two quick checks catch most faults:

1. `cat /dev/stormguard/state` on the Pi: the `reason=` line names why the
   car is not driving (`estop`, `link`, `line_lost`, `obstacle`, …).
2. The console's **Events** view: the last few lines say what changed.

---

## 1. Raspberry Pi fails to boot (QNX)

| Symptom | Likely cause | Fix |
|---|---|---|
| No LEDs at all | No power | Kit supply firmly in the USB-C port; try the power bank |
| Red LED only, no green activity | SD card not readable: wrong image, bad write, card not fully in | Re-flash with Raspberry Pi Imager (**Use custom**, "Use OS customisation?" **No**); try another card |
| Green activity, but `qnxpi.local` never answers | Wi-Fi not configured or wrong password | Check `wpa_supplicant.conf` on the boot partition: exact file name, quotes around SSID and password, LF line endings, WPA2-PSK network (not eduroam) |
| Same, network is fine | mDNS name not resolving on Windows | Look up the IP in the router/hotspot client list; `ssh … qnxuser@<ip>` |
| SSH: "no matching MAC found" | Windows OpenSSH vs QNX sshd | `ssh -m hmac-sha2-256 …` (QNX's guide) or the `~/.ssh/config` entry in `QNX_DEPLOYMENT.md` §4 |
| Boots once, then not | Power bank cuts out, or card corrupted by pulling power | Use the kit supply to check; shut down with `shutdown` |
| Still nothing on the **1 GB** Pi 5 | The QSTI may not support the 1 GB model (not stated by QNX) | Ask: the plan's fallback is the QNX VM (end of Dec 8) |

To see what the Pi itself says, a monitor on micro-HDMI shows the QNX
screen (the QSTI has a desktop) without any serial adapter.

## 2. QNX deployment failures

| Symptom | Likely cause | Fix |
|---|---|---|
| `build_qnx.sh`: "QNX_HOST/QNX_TARGET not set" | SDP environment not loaded in this window | `call C:\Users\Varun\qnx800\qnxsdp-env.bat` first, then `bash scripts/build_qnx.sh` in the same cmd window |
| CMake picks Visual Studio, `qcc` errors | Ninja not on PATH | Install Ninja; `ninja --version` |
| Build stops on a warning | `-Werror` (on purpose) | Read the first warning; if it is in code you did not change, check the compiler version against the README |
| `deploy_pi.sh`: `missing …/sg-simlink` | Built with `build_direct.sh` | Use `build_qnx.sh` (CMake), which builds `sg-simlink` |
| `deploy_pi.sh`: permission denied (publickey/password) | Wrong user or password | Default user `qnxuser`; you changed the password in §4 |
| `sh: …\r: not found` on the Pi | Script copied from a Windows checkout (CRLF) | Use `deploy_pi.sh`, which copies scripts from git with LF |
| `sg_tests` fails on the Pi but passes on the PC | A real platform difference | Save the transcript (`benchmarks/results/qnx-tests-*.txt`), send it; do not edit the tests |
| `sg-supervisor`: permission errors | Not started as root | `su` first; the daemons drop to `--run-as` themselves |
| `sg-controld: cannot open /dev/ser1` | UART driver not running, or the device is used by a console | `QNX_DEPLOYMENT.md` §5 |
| `sg-controld: bad value for --line-white` | Value out of range or not three numbers | `L,C,R` with commas, no spaces, 0–4095 |

## 3. Microcontroller not detected

| Symptom | Likely cause | Fix |
|---|---|---|
| No `RP2350` drive in BOOTSEL mode | Charge-only cable; BOOTSEL released too early; USB hub | Data cable, hold BOOTSEL until the drive appears, plug directly into the laptop |
| Drive appears, copying the `.uf2` does nothing | Wrong file (e.g. `firmware.bin`) | Copy `firmware.uf2` |
| No COM port after flashing | Firmware not running (wrong file), or Windows still installing the driver | Wait 30 s; re-flash; Device Manager → Ports |
| COM port number keeps changing | Normal on Windows after a reset or a different USB socket | Check Device Manager each time; always use the same socket |
| `could not open port 'COM6': PermissionError` | Another program has it open (forwarder, serial monitor, previous run) | Close the other program |
| Pico on the Pi not powered | Pi USB port off (Pi not booted) or bad cable | Pico power comes from the Pi only after boot |

## 4. Serial communication failures

**Car link (Pi ↔ CAR Pico, UART):**

| Symptom | Likely cause | Fix |
|---|---|---|
| Link never `alive`, red lamp flashing | TX/RX not crossed | Pico pin 1 (GP0) → Pi pin 10; Pi pin 8 → Pico pin 2 (GP1) |
| Same | No common ground | Pi pin 6 ↔ Pico pin 3 (U3) |
| Same | Wrong pins on the Pi header (counted from the wrong end) | Pin 1 has the square pad; pins 6/8/10 are on the **outer** row |
| Same | `/dev/ser1` is the console, or a different device | `QNX_DEPLOYMENT.md` §5 |
| CRC errors counting up | Loose jumper, long unshielded wires next to motor leads, baud mismatch | Re-seat; route away from motor wires; do not pass `-b` |
| Link drops when motors start | Ground bounce or Pico brown-out | §7 |
| `seq_gaps` in `sgframes.py summary` | Frames lost (noise) | Same as CRC errors |

**RWU (USB):** frames come only while a program has the COM port open.
`errors` in `sgframes.py serial` > 0 means corrupted frames: try another
cable or USB socket.

## 5. Incorrect sensor readings

| Symptom | Likely cause | Fix |
|---|---|---|
| Line bars don't change between white and tape | Wired to DO instead of AO; too high above the floor | AO; lower the boards to ~5 mm |
| One line channel stuck at 4095 | Board on 5 V, or AO shorted to VCC | VCC to the 3V3 rail |
| Line "lost" although on the tape | Calibration missing or swapped | T5; check `--line-white/--line-black` order |
| Range always invalid | SDA/SCL swapped on the ToF; cable in the wrong row | T3/T4 rows: blue = SDA → pin 4, yellow = SCL → pin 5 |
| Range reads ~0.4–1.5 m with nothing ahead | Sensor sees the floor | Tilt up 5–10° (T7) |
| Range reads 0 or very short | Protective film on the window; a wire in front | Remove film / wire |
| Encoder speed 0 while turning | Encoder not powered, divider wrong, level too low | T6a |
| Encoder speed noisy or doubled | Motor leads bundled with encoder wires | Separate and twist the motor leads |
| BME280 invalid | SDA/SCL swapped; board at 0x76 | R5/R6; build flag `-DSG_ADDR_BME280=0x76` |
| DS18B20 reads −127 °C or 85 °C, invalid | Missing pull-up (−127), read before first conversion (85) | 4.7 kΩ data ↔ 3V3; 85 °C only at start is normal and filtered |
| Wetness never changes | YL-69 VCC on 3V3 instead of GP21; fork not touching water | R10; tape the fork flat |
| Surface temperature lags the tile | Probe not in thermal contact | Thermal paste, tape across the tip |

## 6. Motors

### 6a. Motors fail to turn

Work down this list with the car **on the stand**:

1. Console mode: E-STOP or SAFE STOP? Read the reason (`/dev/stormguard/state`).
2. E-stop released? VBAT_SW reads the battery voltage? L298N power LED on?
3. Demand above 0, and the 2 s E-stop hold has passed?
4. ENA/ENB **jumper caps removed**, and EN wires on GP14/GP17 (not swapped
   with IN wires)? Measure ENA while demanding 40 rpm: it should be a PWM
   (meter shows 0.5–3 V average).
5. IN1/IN2: one high, one low while driving?
6. OUT1/OUT2 voltage while driving: a few volts → the motor or its cable;
   0 V → the L298N side.
7. Stall cut tripped earlier (wheel touched the stand)? Demand 0, then up.
8. Cells flat? Resting voltage < 7.0 V → charge.

### 6b. Motors turn in the wrong direction

* Wheel turns **backwards** for a positive demand → flip that side in
  `kMotorFlip` (`car.cpp`), rebuild, reflash. Do **not** swap the motor
  wires (it would undo the right-side inversion already in software).
* Wheel turns **forward** but its speed is **negative** → flip that side
  in `kEncFlip`.
* Both wrong → you are looking from the front: left/right in this project
  is as seen **from behind** the car.

## 7. Power instability

| Symptom | Likely cause | Fix |
|---|---|---|
| Fuse blows at power-on | TVS backwards; short VBAT_SW–GND_M | Cells out; D1 band to VBAT_SW; meter for the short |
| Fuse blows while driving | Sustained stall or a short in the motor leads | Inspect leads for bare strands touching |
| Battery reads 3.6–4.2 V | Holders not joined in series | W1 = holder A red + holder B black |
| E-STOP with the button released | VBAT_SW absent: fuse, series join, flat cells; or PC817 reversed | Measure VBAT_SW; PC817 dot = pin 1 |
| Car slows and L298N LED dims under load | Cells nearly flat (L298N logic needs ~6.5 V at VS) | Charge (stop at ~7.0 V resting) |
| Pi reboots under load | Weak power bank or thin cable | 5 V 3 A bank, 3 A cable; test with the kit supply |
| Pi warns about the power supply | Not on a 5 A supply (USB limited to 600 mA) | Normal here |
| Pico resets when the motors start | Motor current on a logic ground, or a second ground link | Only one ground link (P4); motor current only through the Wagos |
| L298N very hot | Wheel stalled repeatedly, or both channels near 2 A | Stop; check for binding; let it cool |

## 8. Unexpected watchdog activation

| Symptom | Likely cause | Fix |
|---|---|---|
| Red lamp flashing while QNX runs; wheels stop every few seconds | Command frames not reaching the Pico for > 200 ms: link noise, `sg-controld` starved or restarting | `cat /dev/stormguard/processes` (restarts?), CRC errors, `/dev/stormguard/timing` (deadline misses?) |
| `processes` shows `hangs` increasing | Supervisor sees no heartbeat for 250 ms | Something holds the CPU above FIFO 40; check `hogs`; do not run other FIFO > 40 work |
| Pico COM port disappears/reappears by itself | Hardware watchdog reset (core 0 stalled 250 ms) or a brown-out | Note when it happens; if with motor start → §7 |
| One wheel cuts after ~0.5 s | Stall cut: wheel blocked, or encoder not counting (the firmware thinks the wheel is stalled) | Free the wheel; T6a/T6b for that encoder |
| DEGRADED although the RWU is plugged in | Forwarder not running or the car's port 7601 unreachable | Start `rwu_forward.py`; same network |

## 9. Incorrect GPIO assignments

Symptoms: a sensor reads another sensor's value, a lamp lights for the
wrong mode, an encoder counts when the other wheel turns.

1. Unplug everything except the one part you are checking.
2. Compare each wire against the cross-check table in
   `WIRING_GUIDE.md` §8 using the **physical** pin numbers.
3. Remember the two traps: physical pin ≠ GPIO number; the Pico's pin 1 is
   top-left with the USB connector **up**.
4. If you changed a pin on purpose, the firmware must change too
   (`car.cpp` constants), and `WIRING_GUIDE.md`, `scripts/hw/make_diagrams.py`.

## 10. Dashboard connection failures

| Symptom | Likely cause | Fix |
|---|---|---|
| `http://localhost:8080` does not load | Bridge not running, or `npm run build` not done | Start `node bridge/server.mjs …`; build once |
| Console shows **runtime disconnected** | Pi unreachable on port 7600: wrong address, Pi on another network, `sg-telemetryd` not running | `ping qnxpi.local`; `cat /dev/stormguard/processes`; same Wi-Fi |
| Shows SIMULATION | Bridge connected to a running `sg-sim`, not the Pi | Check `--runtime qnxpi.local:7600`; stop `sg-sim` |
| Works at home, not at university | Client isolation on the network | Use a phone hotspot for both laptop and Pi |
| RWU not `alive` on Windows | Bridge `--rwu` used on Windows | Use `rwu_forward.py COMx qnxpi.local:7601` |
| Commands from the console ignored | Command not on the allowlist (by design) | Only `set_demand`, `forecast`, `reset_timing`, `inject_link_drop` reach the car |
| Forecast missing | No internet, or `--lat/--lon` not given | Optional; the car does not need it |
