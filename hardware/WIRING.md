# Wiring (revision 3: car + Roadside Weather Unit)

Pin assignments match `firmware/pico/src/main.cpp` (env `car`) and
`firmware/pico/src/rwu.cpp` (env `rwu`). Change code and this file
together. Physical pin numbers are the Pico 2's 1–40 header numbering.
Everything here is solderless: breadboard, jumper wires, screw terminals
and lever connectors.

## 1. Car: motor power path

```
 4×AA holder #1 (switch) ─┐ in series: 9.6 V NiMH / 12 V alkaline
 4×AA holder #2 (switch) ─┘
   (+) ─► FUSE 3 A T ─► E-STOP A22E (NC) ─► VBAT_SW ─┬─► Motoron VIN   (short F-F jumper)
                                                    ├─► C1 100 µF 35 V (+) ─┐ in the same
                                                    ├─► D1 P6KE16A cathode ─┤ lever connectors
                                                    └─► R1 2.2 kΩ ─► U1 PC817 LED anode
   (−) ─────────── GND_M (Wago star point) ◄── Motoron GND, C1 (−), D1 anode, U1 LED cathode,
                                                 Pico GND (one wire)
                   D2 1N4148 across the PC817 LED, reversed
                   U1 collector ─► Pico GP20 (internal pull-up)   U1 emitter ─► Pico GND
```

Join battery, fuse, E-stop and the C1/D1 legs with Wago 221 lever
connectors, not the breadboard (breadboard contacts are rated about 1 A).
Motor current runs only through the jumpers between the Wagos, the
Motoron and the motor cables.

## 2. Car: Pico 2 #1 connections

| Pico pin | GPIO | Connects to | Notes |
|---:|---|---|---|
| 1 | GP0 | Pi 5 GPIO15 (RXD0, pin 10) | UART TX 115200 8N1 |
| 2 | GP1 | Pi 5 GPIO14 (TXD0, pin 8) | UART RX |
| 3 | GND | Pi 5 GND (pin 6) | Common ground required |
| 4 | GP2 | I2C1 SDA: VL53L1X SDA (STEMMA QT blue) | 400 kHz, owned by core 1. Adafruit 3967 has pull-ups. |
| 5 | GP3 | I2C1 SCL: VL53L1X SCL (STEMMA QT yellow) | |
| 6 | GP4 | I2C0 SDA: Motoron SDA | 400 kHz, owned by core 0 (safety loop). Add 4.7 kΩ pull-ups to 3V3 on SDA and SCL. |
| 7 | GP5 | I2C0 SCL: Motoron SCL | |
| 9 | GP6 | Green LED via 330 Ω | NORMAL |
| 10 | GP7 | Amber LED via 330 Ω | CAUTION steady; RESTRICTED/DEGRADED flashing |
| 11 | GP8 | Red LED via 330 Ω | SEVERE steady; SAFE STOP, E-STOP, failsafe flashing |
| 14 | GP10 | Left encoder A via divider | 10 kΩ series, 15 kΩ to GND: 5.0 V → 3.0 V |
| 15 | GP11 | Left encoder B via divider | same |
| 16 | GP12 | Right encoder A via divider | same |
| 17 | GP13 | Right encoder B via divider | same |
| 26 | GP20 | PC817 collector | Digital input, pull-up. LOW = motor power present |
| 31 | GP26 / ADC0 | Line sensor LEFT OUT | |
| 32 | GP27 / ADC1 | Line sensor CENTRE OUT | |
| 34 | GP28 / ADC2 | Line sensor RIGHT OUT | |
| 36 | 3V3(OUT) | Motoron VDD, VL53L1X VIN (STEMMA red), 3 × line sensor VCC, I2C0 pull-ups | ≈ 80 mA total, budget 300 mA |
| 40 | VBUS | Both encoder Vcc (blue) | 5 V from the Pi's USB port |
| 38 etc. | GND | Logic ground | Joined to GND_M by one wire |

**Line sensors** sit in a row across the nose, 15 mm apart (centre to
centre), about 3 mm above the floor. Power them from **3V3**, never 5 V: at
5 V their output can exceed the ADC's 3.3 V limit.

## 3. Car: Motoron M2T256

| Motoron pin | Goes to |
|---|---|
| VIN, GND (power) | VBAT_SW and GND_M |
| M1A / M1B | Left motor red / black |
| M2A / M2B | Right motor red / black |
| VDD | Pico 3V3 (logic 3.0–5.5 V) |
| SDA / SCL | Pico GP4 / GP5 |
| GND (logic) | Pico GND |

Each core owns one I2C controller: the Motoron is on I2C0 with the safety
loop (core 0), the ToF on I2C1 with core 1. The firmware sets the Motoron's
command timeout to 250 ms with a coast response, clears its reset flag at
start-up (and re-initialises it if it ever resets), sends both speeds at
200 Hz and reads status at 50 Hz and VIN at 10 Hz. "No power", "motor
fault" and "command timeout" are reported to QNX; a Motoron that stops
answering for 100 ms is reported as a driver fault. The motors face
opposite ways, so the right one is reversed in software
(`kMotorFlip`, `kEncFlip` in `car.cpp`); if a wheel still turns the wrong
way for a positive command, change those flags rather than the wires.

**Bench check (on the test stand):** batteries in, E-stop released, Pi not
connected. The Pico should flash red (failsafe) and the wheels stay still.
Pressing the E-stop must make the console show E-STOP within 100 ms once
the Pi is connected.

## 4. Gearmotor cables (Pololu #4865, ×2)

| Wire | Left motor | Right motor |
|---|---|---|
| Red (motor +) | Motoron M1A | Motoron M2A |
| Black (motor −) | Motoron M1B | Motoron M2B |
| Blue (encoder Vcc) | Pico VBUS | Pico VBUS |
| Green (encoder GND) | GND | GND |
| Yellow (A) | divider → GP10 | divider → GP12 |
| White (B) | divider → GP11 | divider → GP13 |

**Bench check:** with the wheel turned slowly by hand, GP10–GP13 must
toggle between about 0 V and 2.5–3.1 V. Anything above 3.3 V means a
divider is wired wrong.

## 5. Car: Pi 5 and power

| Rail | Source | Loads |
|---|---|---|
| Pi 5 | USB-C power bank, 5 V 3 A | Pi 5; Pico #1 over USB |
| 5 V (Pico VBUS) | Pi USB port | Encoders only |
| 3.3 V | Pico regulator | Motoron logic, ToF, line sensors, LEDs |
| VBAT_SW | 8 × AA through fuse and E-stop | Motoron VIN and the PC817 LED only |

Do not power the Pico from both USB and VSYS.

## 6. The E-stop is in hardware

The E-stop's normally-closed contact is in series with the motor battery.
Pressing it removes motor power whatever the Pi, the Pico or the Motoron
is doing. Software can never re-close it. QNX latches EMERGENCY STOP and
resumes only after the button is turned to release and a 2 s hold has
passed. Two independent signals report it: the PC817 on GP20, and the
Motoron's "no power" flag over I2C.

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
| 6 | GP4 | BME280 SDA, MLX90614 SDA | I2C0 100 kHz (MLX90614 SMBus limit) |
| 7 | GP5 | BME280 SCL, MLX90614 SCL | |
| 27 | GP21 | YL-69 board VCC | Excitation on for 2 ms per sample (limits electrolysis) |
| 29 | GP22 | DS18B20 data | 4.7 kΩ pull-up to 3V3 |
| 31 | GP26 / ADC0 | YL-69 board AO | |
| 36 | 3V3(OUT) | BME280 VIN, MLX90614 VDD (100 nF at the pins), DS18B20 red | |
| 38 | GND | all grounds | |

The MLX90614 is aimed straight down at the tile from about 8 cm (5 cm
spot). Calibration: `docs/CALIBRATION.md`.
