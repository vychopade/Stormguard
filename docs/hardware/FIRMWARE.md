# Pico 2 firmware: build, flash, verify

Two Raspberry Pi Pico 2 boards (RP2350) run firmware from
`firmware/pico/`:

| Board | Label it | Source | PlatformIO env | What it does |
|---|---|---|---|---|
| Pico 2 #1 | **CAR** | `src/car.cpp` + `core/src/protocol.cpp`, `core/src/mcu_safety.cpp` | `car` (L298N, the ordered driver) | 1 kHz safety loop, L298N PWM, encoders, E-stop sense, lamps; core 1 reads line sensors and the ToF; 50 Hz frames to QNX over UART |
| Pico 2 #2 | **RWU** | `src/rwu.cpp` | `rwu` | BME280, DS18B20, YL-69; one frame every 100 ms over USB to the laptop |

Other envs (`car_motoron`, `pico2`, `pico2_mlx90632`) are for hardware that
was not ordered. Do not flash them.

**Verified so far:** both `car_vendored` and `rwu_vendored` compile
(2026-12-04, again in this branch: car RAM 2.0 %, flash 1.2 %; RWU RAM 1.7 %,
flash 1.1 %) and produce `firmware.uf2`. **Neither has run on a real Pico
yet.**

## 1. Install the tools (Windows, once)

Pick **one**:

* **VS Code + PlatformIO IDE extension** (easiest to look at): install VS
  Code, then Extensions → "PlatformIO IDE". Open the folder
  `C:\Users\Varun\qnx\stormguard\firmware\pico`. Use the PlatformIO
  terminal for the commands below.
* **Command line:** **[Windows PowerShell]**
  `python -m pip install platformio`, then check with `pio --version`.

The first build downloads the RP2350 toolchain and the Arduino-Pico core
(several hundred MB, one time).

## 2. Build

**[Windows PowerShell]** (or the PlatformIO terminal):
```powershell
cd C:\Users\Varun\qnx\stormguard\firmware\pico
pio run -e car
pio run -e rwu
```

Expected end of each build:
```
RAM:   [          ]   2.0% (used 10584 bytes from 524288 bytes)
Flash: [          ]   1.2% (used 49908 bytes from 4190208 bytes)
========================= [SUCCESS] Took … seconds =========================
```
(numbers for `car`; `rwu` is slightly smaller). The file to flash is
`firmware\pico\.pio\build\car\firmware.uf2` (or `…\rwu\firmware.uf2`).

If `pio run -e car` cannot download libraries (registry blocked or
offline), use the vendored copies: **[Git Bash]**
`scripts/fetch_firmware_libs.sh`, then `pio run -e car_vendored` and
`pio run -e rwu_vendored` (files in `.pio\build\car_vendored\`). Same
firmware, libraries fetched by git instead of the registry.

## 3. Flash (drag and drop, no drivers needed)

Do the CAR Pico first, alone, nothing else connected to it.

1. **Hold the BOOTSEL button** (the only button on the Pico 2).
2. While holding it, plug the Pico into the laptop with a micro-USB
   **data** cable. Release the button.
3. A new drive called **`RP2350`** appears in File Explorer.
4. Copy `…\.pio\build\car\firmware.uf2` onto that drive.
5. The drive disappears by itself within a few seconds: the Pico has
   rebooted into the new firmware. (Windows may say the device was removed
   unexpectedly; that is normal.)
6. Put a piece of tape marked **CAR** on the board.

Repeat with the second Pico and `…\rwu\firmware.uf2`; label it **RWU**.

Alternative: `pio run -e car -t upload` flashes in one step with
`picotool`. On Windows it may need a USB driver for the boot interface; if
it fails, use the drag-and-drop method, which always works.

## 4. Verify the flash

| Board | Check | Pass |
|---|---|---|
| Any | After step 5 the board shows up in Device Manager → Ports (COM & LPT) as "USB Serial Device (COMx)" | A new COM port appears: the Arduino core is running |
| RWU | The Pico's **on-board LED** blinks about once per second (`rwu.cpp` toggles it every 500 ms) | Blinking |
| RWU | **[Windows PowerShell]** `python scripts\hw\sgframes.py serial COM6 --seconds 10` (your COM number) | About one line per second, `frames` rising, `errors 0` (sensor values are wrong or invalid until they are wired; that is fine here) |
| CAR | The on-board LED stays **off** (the car firmware does not use it). With the lamps wired (`COMPONENT_TESTING.md` T2) the **red lamp flashes twice per second** | Red flashes: the command watchdog holds the motors off until QNX talks to it |

Which firmware is on a Pico? On-board LED blinking = RWU. LED off and a
COM port present = CAR. Nothing at all = not flashed or a charge-only
cable.

## 5. Serial communication

* **RWU → laptop (USB CDC):** the RWU sends binary frames (not text) on its
  COM port. `sgframes.py serial` decodes and prints them. Another program
  holding the port (the forwarder, a serial monitor, the Arduino IDE)
  blocks it: only one program may open a COM port at a time.
* **CAR ↔ Pi (UART0, GP0/GP1, 115200 8N1):** binary frames, COBS + CRC-16
  (`docs/PROTOCOL.md`), 50 Hz both ways. It is checked from QNX: the
  console's car link shows `alive`, frames counting up and **0 CRC
  errors**; `sgframes.py summary` on a recording shows the rate (expect
  50 frames/s) and decode errors (`COMPONENT_TESTING.md` T4).
* **CAR USB port:** used only for the hang test (`H`) and for flashing.
  It prints nothing.

## 6. Watchdogs (what to expect)

| Watchdog | Where | Trips when | Result | Tested in |
|---|---|---|---|---|
| Command watchdog (McuSafety) | CAR core 0 | No valid command frame from QNX for **200 ms** | Wheels ramp to 0, red lamp flashes; recovers when commands return | `COMPONENT_TESTING.md` T13 |
| RP2350 hardware watchdog | CAR silicon, fed every 1 ms | Core 0 stops for **250 ms** (`kWatchdogMs`) | Chip resets; pins float; 10 kΩ pull-downs switch the L298N off; firmware restarts with motors off | T14 (`H`) |
| Core-1 heartbeat | CAR | Sensor core stalls **500 ms** (`kCore1StallMs`) | Line and ToF flagged invalid; QNX stops the car with a reason | (by design; no hardware drill) |
| Stall cut | CAR McuSafety | Wheel driven > 65 % and not turning for **0.5 s** | That wheel's drive is cut until QNX releases | T15 |
| RWU watchdog | RWU silicon | Loop stuck **2 s** (`wdt_begin(2000)`) | RWU resets; the car sees stale weather and becomes more conservative | — |

**Hang test command** (CAR Pico's USB plugged into the **laptop**; its UART
still wired to the Pi). **[Windows PowerShell]**
```powershell
python -c "import serial; serial.Serial('COM7', 115200).write(b'H')"
```
`H` makes `loop()` spin forever with the motor pins still driven
(`car.cpp`). The hardware watchdog must reset the chip within 250 ms. The
COM port disappears and comes back (the reset re-enumerates USB).

## 7. Motor control (what the firmware does)

* QNX sends `pwm` / `pwm_r` in −1000…1000 at 50 Hz. McuSafety clamps and
  slews it, then the firmware drives **EN with 20 kHz PWM** and **IN1/IN2
  (IN3/IN4) with the direction**.
* `pwm = 0` → EN low, IN1 = IN2 = low: **coast**, armed or not. (Until
  2026-12-12 it braked with EN held high; a Pico IN leg losing contact then
  ran that wheel at full speed while stopped, so the brake was removed.
  Deceleration is the McuSafety slew ramp.)
* Motor and encoder directions are set in software. As built
  (2026-12-12): `kMotorFlip = {true, false}` (T11 showed positive PWM
  turning both wheels backward with the original `{false, true}`) and
  `kEncFlip = {false, true}` (T6: forward by hand reads positive on both).
  If a wheel runs backwards or reports
  negative speed going forward, change **that side's** flag, rebuild,
  reflash (`COMPONENT_TESTING.md` T6, T11). Do not swap motor wires.
* Counts per wheel turn: 3840 (`SG_COUNTS_PER_REV` = 8 × 4 × 120; DFRobot:
  8 pulses per motor turn, 120:1 gearbox, ×4 quadrature). If T6 measures
  about 7680, build with `-DSG_COUNTS_PER_REV=7680` (add it to the env's
  `build_flags` in `platformio.ini`).

## 8. Diagnosing firmware problems

| Symptom | Likely cause | Fix |
|---|---|---|
| `RP2350` drive never appears | Charge-only cable; BOOTSEL released too early | Another cable; hold BOOTSEL until the drive shows |
| Build: `Error: Could not find the package` / download errors | Registry unreachable | Vendored envs (§2) |
| Build: compiler error in `core/` | Local edits to shared code | `git status`; `git stash`; rebuild |
| No COM port after flashing | Wrong `.uf2` (another board), or a USB hub problem | Re-flash; plug directly into the laptop |
| RWU frames: `bme_valid=0` | BME280 wiring, or a board at address 0x76 | Recheck R3–R6; a 0x76 board needs `-DSG_ADDR_BME280=0x76` in `build_flags` |
| RWU frames: `ds18b20=0` | No 4.7 kΩ pull-up, or data wire on the wrong pin | R9 in `WIRING_GUIDE.md` |
| CAR red lamp flashes forever with QNX running | UART wires swapped or not connected, wrong `/dev/ser*`, or baud mismatch | `COMPONENT_TESTING.md` T4 |
| CAR lamps all dark | LEDs reversed, or no common GND | Turn the LED round; check P2 |
| Pico resets when the motors start | Ground or supply problem | `TROUBLESHOOTING.md` §7 |
