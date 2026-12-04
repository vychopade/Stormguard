# Wiring (revision 4 final: affordable car + Roadside Weather Unit)

Pin assignments match `firmware/pico/src/car.cpp` (env `car`, Motoron
M2T256 driver) and `firmware/pico/src/rwu.cpp` (env `rwu`). The L298N
fallback build (env `car_l298n`) is described in §3b. Change code and this
file together. Physical pin numbers are the Pico 2's 1–40 header numbering.
Everything is solderless: breadboard, jumper wires, screw terminals and
lever connectors.

## 1. Car: motor power path

```
 6×AA NiMH holder (switch) 7.2 V nominal, 8.4 V fresh
   (+) ─► FUSE 3 A T ─► E-STOP A22E (NC) ─► VBAT_SW ─┬─► Motoron VIN
                                                    ├─► C1 100 µF 35 V (+) ─┐ in the same
                                                    ├─► D1 P6KE12A cathode ─┤ lever connectors
                                                    └─► R1 1 kΩ ─► U1 PC817 LED anode
   (−) ─────────── GND_M (Wago star point) ◄── Motoron GND (next to VIN), C1 (−), D1 anode,
                                                 U1 LED cathode, Pico GND (one wire)
                   D2 1N4148 across the PC817 LED, reversed
                   U1 collector ─► Pico GP20 (internal pull-up)   U1 emitter ─► Pico GND
```

* **Motor current never goes through the breadboard** (its contacts are
  rated about 1 A). The Motoron sits off the breadboard on foam tape. Its
  VIN, GND and M1A/M1B/M2A/M2B header pins take female jumper leads whose
  other end is cut and stripped into a Wago (or into the motor cable's
  Wago). Running current is about 0.3–0.6 A per motor; a stall is cut
  after 0.5 s (§3).
* Join battery, fuse, E-stop and the C1/D1 legs with Wago 221 lever
  connectors.
* Use NiMH cells, not alkaline: alkaline AA sag badly above 1 A, and the
  Motoron needs at least 4.5 V.

## 2. Car: Pico 2 #1 connections

| Pico pin | GPIO | Connects to | Notes |
|---:|---|---|---|
| 1 | GP0 | Pi 5 GPIO15 (RXD0, pin 10) | UART TX 115200 8N1 |
| 2 | GP1 | Pi 5 GPIO14 (TXD0, pin 8) | UART RX |
| 3 | GND | Pi 5 GND (pin 6) | Common ground required |
| 4 | GP2 | I2C1 SDA: VL53L1X SDA (STEMMA QT blue) | 400 kHz, owned by core 1. Adafruit 3967 has pull-ups. |
| 5 | GP3 | I2C1 SCL: VL53L1X SCL (STEMMA QT yellow) | |
| 6 | GP4 | I2C0 SDA: Motoron SDA | 400 kHz, owned by core 0 (safety loop). 4.7 kΩ pull-up to 3V3. |
| 7 | GP5 | I2C0 SCL: Motoron SCL | 4.7 kΩ pull-up to 3V3 |
| 9 | GP6 | Green LED via 330 Ω | NORMAL |
| 10 | GP7 | Amber LED via 330 Ω | CAUTION steady; RESTRICTED/DEGRADED flashing |
| 11 | GP8 | Red LED via 330 Ω | SEVERE steady; SAFE STOP, E-STOP, failsafe flashing |
| 14 | GP10 | Left encoder A via divider | 10 kΩ series, 15 kΩ to GND: 5.0 V → 3.0 V |
| 15 | GP11 | Left encoder B via divider | same |
| 16 | GP12 | Right encoder A via divider | same |
| 17 | GP13 | Right encoder B via divider | same |
| 26 | GP20 | PC817 collector | Digital input, pull-up. LOW = motor power present |
| 31 | GP26 / ADC0 | Line sensor LEFT signal (blue) | |
| 32 | GP27 / ADC1 | Line sensor CENTRE signal (blue) | |
| 34 | GP28 / ADC2 | Line sensor RIGHT signal (blue) | |
| 36 | 3V3(OUT) | Motoron VDD, VL53L1X VIN (STEMMA red), 3 × line sensor VCC (red), I2C0 pull-ups | well inside the 300 mA budget (estimate < 100 mA) |
| 40 | VBUS | Both encoder supplies | 5 V from the Pi's USB port |
| 38 etc. | GND | Logic ground, Motoron logic GND, line sensor GND (black) | Joined to GND_M by one wire |

**Line sensors** (DFRobot DFR0022, documented 3.3–5 V) sit in one row
across the nose, **24 mm apart** centre to centre (each board is 22 mm
wide). Power them from **3V3** so their output can never exceed the ADC's
3.3 V limit. DFRobot does not state a sensing height: start at about
10 mm and adjust with standoffs until white and tape differ clearly in the
Diagnostics view. The firmware's calibration accepts either polarity
(white above or below black). The track tape is **25 mm** wide to match
the 24 mm spacing (`ASSEMBLY.md` §3).

## 3. Car: Motoron M2T256 (Pololu #5064, header pins soldered)

| Motoron pin | Goes to |
|---|---|
| VIN, adjacent GND | VBAT_SW and GND_M (female leads into Wagos) |
| M1A / M1B | Left motor + / − |
| M2A / M2B | Right motor + / − |
| VDD | Pico 3V3 (logic 3.0–5.5 V) |
| SDA / SCL | Pico GP4 / GP5, 4.7 kΩ pull-ups to 3V3 |
| GND (logic) | Pico GND |
| VM, ERR, RST, JMP1 | not connected |

**Independent watchdog.** The firmware sets the Motoron's command timeout
to 250 ms with a coast response. The Motoron runs this timer itself, so if
the Pico hangs for any reason, including with its pins still driven, the
motors coast within 250 ms. Separately, the RP2350 hardware watchdog
resets the Pico after 500 ms without a safety-loop tick; after a reset the
Motoron reports its reset flag and is configured again before it accepts
motion.

**Current.** Neither the Motoron M2T256 nor any affordable solderless
driver we found limits current in hardware (Pololu lists no current
sensing or limiting for the M2T256; only the 14–20 A M2S/M2H models
have it). The protection is layered instead:

1. The firmware scales demand so the average motor voltage never exceeds
   6 V (the FIT0450 rating), using the VIN the Motoron measures.
2. McuSafety cuts a wheel that is driven above 65 % but not turning for
   0.5 s (car build; FIT0450 stall ≈ 2.8 A at 6 V, Motoron 1.8 A
   continuous, 6.4 A peak for under 1 s).
3. The 3 A time-lag fuse opens on a sustained fault.

Each core owns one I2C controller: the Motoron is on I2C0 with the safety
loop (core 0), the ToF on I2C1 with core 1. The firmware sends both speeds
at 200 Hz and reads status at 50 Hz and VIN at 10 Hz. "No power", "motor
fault" and "command timeout" are reported to QNX; a Motoron that stops
answering for 100 ms is reported as a driver fault. The motors face
opposite ways, so the right one is reversed in software (`kMotorFlip`,
`kEncFlip` in `car.cpp`); if a wheel still turns the wrong way for a
positive command, change those flags rather than the wires.

**Bench check (on the test stand):** batteries in, E-stop released, Pi not
connected. The Pico flashes red (failsafe) and the wheels stay still. With
the Pi connected and a wheel turning, hold the Pico's RUN pin to GND (or
use the debug hang command): the wheel must coast within 250 ms (AC-4).
Pressing the E-stop must make the console show E-STOP within 100 ms.

## 3b. Fallback: L298N module (env `car_l298n`)

Only if the Motoron cannot arrive in time. Remove the ENA/ENB jumpers;
ENA → GP14, IN1/IN2 → GP15/GP16, ENB → GP17, IN3/IN4 → GP18/GP19, each EN
with 10 kΩ to GND; +12V to VBAT_SW, GND to GND_M, 5 V regulator jumper on,
its 5 V terminal not connected. **Limitation:** the pull-downs only stop
the motors when the Pico resets or loses power (pins floating). A Pico
that hangs with PWM still running keeps the motors on until the RP2350
watchdog resets it (500 ms) or the E-stop is pressed. The L298N has no
status outputs; motor power is sensed by the PC817 only.

## 4. Gearmotor cables (DFRobot FIT0450, ×2)

DFRobot's wiki gives this order for the 6-pin encoder board, and warns
that the printed pinout on some boards is wrong. **Check with a meter
before connecting:** the two motor pins measure a few ohms to each other.

| FIT0450 pin | Left motor | Right motor |
|---|---|---|
| 1 Motor + | Motoron M1A | Motoron M2A |
| 2 Motor − | Motoron M1B | Motoron M2B |
| 3 Encoder A | divider → GP10 | divider → GP12 |
| 4 Encoder B | divider → GP11 | divider → GP13 |
| 5 Encoder GND | GND | GND |
| 6 Encoder + (4.5–7.5 V) | Pico VBUS | Pico VBUS |

**Bench check:** with the wheel turned slowly by hand, GP10–GP13 must
toggle between about 0 V and 2.5–3.1 V. Anything above 3.3 V means a
divider is wired wrong. One full wheel turn should read about 3 840 counts
(DFRobot: 8 pulses × 4 edges × 120); if it reads twice that, set
`SG_COUNTS_PER_REV` accordingly.

## 5. Car: Pi 5 and power

| Rail | Source | Loads |
|---|---|---|
| Pi 5 | USB-C power bank, 5 V 3 A | Pi 5; Pico #1 over USB |
| 5 V (Pico VBUS) | Pi USB port | Encoders only |
| 3.3 V | Pico regulator | Motoron logic, ToF, line sensors, LEDs |
| VBAT_SW | 6 × AA NiMH through fuse and E-stop | Motoron VIN and the PC817 LED only |

Do not power the Pico from both USB and VSYS.

## 6. The E-stop is in hardware

The E-stop's normally-closed contact is in series with the motor battery.
Pressing it removes motor power whatever the Pi, the Pico or the driver
is doing. Software can never re-close it. The button sits in a one-hole
Omron control box screwed to the top deck (`ASSEMBLY.md` §1). QNX latches EMERGENCY STOP and
resumes only after the button is turned to release and a 2 s hold has
passed. The PC817 on GP20 reports it (the Motoron's "no power" flag is a
second report).

The PC817 isolates the battery side from the Pico; GP20 only ever sees
0 V or its own 3.3 V pull-up. GP20 HIGH means no battery voltage after the
E-stop: button pressed, fuse blown, holder switches off or batteries flat.
All four are handled as E-stop.

## 7. Roadside Weather Unit (Pico 2 #2)

Connected to the laptop by USB; no Pi, no motor. The laptop's bridge
forwards its frames to the car over the network. Keep the Pico and
breadboard on a board above and behind the tile; only the probes, the IR
sensor's field of view and the DS18B20 tip reach the tile.

| Pico pin | GPIO | Connects to | Notes |
|---:|---|---|---|
| 6 | GP4 | BME280 SDA | I2C0 100 kHz |
| 7 | GP5 | BME280 SCL | |
| 27 | GP21 | YL-69 board VCC | Excitation on for 2 ms per sample (limits electrolysis) |
| 29 | GP22 | DS18B20 data | 4.7 kΩ pull-up to 3V3 |
| 31 | GP26 / ADC0 | YL-69 board AO | |
| 36 | 3V3(OUT) | BME280 VIN, DS18B20 red | |
| 38 | GND | all grounds | |

Revision 4 drops the MLX90614 IR sensor: the surface temperature comes
from the DS18B20 alone (the hazard engine reports lower confidence for a
single surface sensor). The firmware still reads an MLX90614 at 0x5A if
one is fitted. Calibration: `docs/CALIBRATION.md`.
