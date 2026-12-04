# Wiring (revision 4 final: affordable car + Roadside Weather Unit)

> **Current step-by-step guides:** [`docs/hardware/`](../docs/hardware/)
> (start with [`BUILD_CHECKLIST.md`](../docs/hardware/BUILD_CHECKLIST.md)).
> They were written later (2026-12-04) and win where the two differ.

Pin assignments match `firmware/pico/src/car.cpp` (env `car`, L298N
driver, as ordered on 2026-12-04) and `firmware/pico/src/rwu.cpp` (env
`rwu`). The Motoron M2T256 alternative (env `car_motoron`, not ordered) is
described in §3b. Change code and this
file together. Physical pin numbers are the Pico 2's 1–40 header numbering.
Everything is solderless: breadboard, jumper wires, screw terminals and
lever connectors.

## 1. Car: motor power path

```
 6×AA NiMH (2 × 3×AA holders in series) 7.2 V nominal, 8.4 V fresh
   (+) ─► FUSE 3 A T ─► E-STOP A22E (NC) ─► VBAT_SW ─┬─► L298N +12V screw terminal
                                                    ├─► C1 100 µF 35 V (+) ─┐ in the same
                                                    ├─► D1 P6KE12A cathode ─┤ lever connectors
                                                    └─► R1 1 kΩ ─► U1 PC817 LED anode
   (−) ─────────── GND_M (Wago star point) ◄── L298N GND screw terminal, C1 (−), D1 anode,
                                                 U1 LED cathode, Pico GND (one wire)
                   D2 1N4148 across the PC817 LED, reversed
                   U1 collector ─► Pico GP20 (internal pull-up)   U1 emitter ─► Pico GND
```

* **Motor current never goes through the breadboard** (its contacts are
  rated about 1 A). The L298N's power and motor connections are screw
  terminals: VBAT_SW and GND_M come from the Wagos, the motor leads go
  straight into OUT1–OUT4. Running current is about 0.3–0.6 A per motor;
  a stall is cut after 0.5 s (§3).
* Join battery, fuse, E-stop and the C1/D1 legs with Wago 221 lever
  connectors.
* Use NiMH cells, not alkaline: alkaline AA sag badly above 1 A, and the
  L298N drops about 2 V, so the motors need the full NiMH voltage.

## 2. Car: Pico 2 #1 connections

| Pico pin | GPIO | Connects to | Notes |
|---:|---|---|---|
| 1 | GP0 | Pi 5 GPIO15 (RXD0, pin 10) | UART TX 115200 8N1 |
| 2 | GP1 | Pi 5 GPIO14 (TXD0, pin 8) | UART RX |
| 3 | GND | Pi 5 GND (pin 6) | Common ground required |
| 4 | GP2 | I2C1 SDA: VL53L1X SDA (STEMMA QT blue) | 400 kHz, owned by core 1. Adafruit 3967 has pull-ups. |
| 5 | GP3 | I2C1 SCL: VL53L1X SCL (STEMMA QT yellow) | |
| 9 | GP6 | Green LED via 330 Ω | NORMAL |
| 10 | GP7 | Amber LED via 330 Ω | CAUTION steady; RESTRICTED/DEGRADED flashing |
| 11 | GP8 | Red LED via 330 Ω | SEVERE steady; SAFE STOP, E-STOP, failsafe flashing |
| 14 | GP10 | Left encoder A via divider | 3.3 kΩ series, 4.7 kΩ to GND: 5.0 V → 2.9 V (both values are in the SparkFun kit) |
| 15 | GP11 | Left encoder B via divider | same |
| 16 | GP12 | Right encoder A via divider | same |
| 17 | GP13 | Right encoder B via divider | same |
| 19 | GP14 | L298N ENA | PWM 20 kHz; **10 kΩ to GND** |
| 20 | GP15 | L298N IN1 | left direction |
| 21 | GP16 | L298N IN2 | left direction |
| 22 | GP17 | L298N ENB | PWM 20 kHz; **10 kΩ to GND** |
| 24 | GP18 | L298N IN3 | right direction |
| 25 | GP19 | L298N IN4 | right direction |
| 26 | GP20 | PC817 collector | Digital input, pull-up. LOW = motor power present |
| 31 | GP26 / ADC0 | Line sensor LEFT AO | |
| 32 | GP27 / ADC1 | Line sensor CENTRE AO | |
| 34 | GP28 / ADC2 | Line sensor RIGHT AO | |
| 36 | 3V3(OUT) | VL53L1X VIN (STEMMA red), 3 × line sensor VCC | well inside the 300 mA budget (estimate < 100 mA) |
| 40 | VBUS | Both encoder supplies | 5 V from the Pi's USB port |
| 38 etc. | GND | Logic ground, L298N GND (via GND_M), line sensor GND | Joined to GND_M by one wire |

**Line sensors** (TCRT5000 boards with an LM393, pins AO, DO, GND, VCC;
the DUTTY 10-pack from Amazon.ca lists 3.3–5 V) sit in one row across the
nose, **24 mm apart** centre to centre. Use **AO** only; leave DO
unconnected (the blue trimmer only sets the DO threshold). Power them from
**3V3** so AO can never exceed the ADC's 3.3 V limit. The TCRT5000 works
best close to the surface (Vishay's datasheet peak is about 2.5 mm): start
at about **5 mm** and adjust with standoffs or spacers until white and tape
differ clearly in the Diagnostics view. Not yet measured on these boards. The firmware's calibration accepts either polarity
(white above or below black). The track tape is **25 mm** wide to match
the 24 mm spacing (`ASSEMBLY.md` §3).

## 3. Car: L298N module (env `car`)

| L298N terminal | Goes to |
|---|---|
| +12V (VS) | VBAT_SW (6 × AA NiMH after fuse and E-stop) |
| GND | GND_M |
| 5V | **not connected** (leave the 5 V regulator jumper **on**; input ≤ 12 V) |
| OUT1 / OUT2 | Left motor + / − |
| OUT3 / OUT4 | Right motor + / − |
| ENA / ENB | **Remove both jumpers.** ENA → GP14, ENB → GP17, each with **10 kΩ to GND** |
| IN1 / IN2 / IN3 / IN4 | GP15 / GP16 / GP18 / GP19 |

The firmware drives EN with a 20 kHz PWM and IN1–IN4 with the direction;
a zero command while armed brakes, a disarmed driver coasts. The motors
face opposite ways, so the right one is reversed in software
(`kMotorFlip`, `kEncFlip` in `car.cpp`); if a wheel still turns the wrong
way for a positive command, change those flags rather than the wires.
The L298N has no status outputs: motor power is sensed by the PC817 only,
and the console shows no battery voltage with this driver.

**Watchdog (what stops the motors if the Pico hangs).** The L298N has no
timeout of its own, so the stop comes from the Pico's silicon:

1. Core 0 feeds the **RP2350 hardware watchdog** every 1 ms. The watchdog
   is a hardware timer, not code: if core 0 stops (hang, crash, endless
   loop, interrupts off), it resets the chip after **250 ms**.
2. On reset every GPIO becomes a high-impedance input, so the **10 kΩ
   pull-downs** take ENA and ENB low and both bridges switch off. The same
   happens if the Pico loses power or its USB is unplugged.
3. After the reset the firmware starts with the motors off and waits for
   fresh commands from QNX.

What this does **not** cover: firmware that keeps running (and feeding
the watchdog) but drives the wrong PWM. That case is handled in software
by McuSafety (command watchdog, PWM clamp, stall cut) and, always, by the
E-stop, which removes battery power in hardware. With the Motoron (§3b)
there would be a second, separate timer on the driver itself; it was not
ordered.

**Current.** The L298N has no current limit. The FIT0450 stall current
(≈ 2.8 A at 6 V) is above the L298N module's 2 A continuous rating
(3 A peak), so McuSafety cuts a wheel that is driven above 65 % but not
turning for 0.5 s, and the 3 A time-lag fuse backs it up.

**Voltage.** The L298N drops about 2 V, so 6 × NiMH (7.2 V nominal,
8.4 V fresh) give the motors about 5–6.4 V, inside the FIT0450's
3–7.5 V range.

**Bench check (on the test stand):** batteries in, E-stop released, Pi not
connected. The Pico flashes red (failsafe) and the wheels stay still. With
the Pi connected and a wheel turning, send `H` on the Pico's USB console
(or unplug the Pico's USB): the wheel must stop within about 250 ms
(AC-4). Pressing the E-stop must make the console show E-STOP within
100 ms.

## 3b. Alternative: Motoron M2T256 (env `car_motoron`, not ordered)

Motoron VIN/GND to VBAT_SW/GND_M, M1A/M1B and M2A/M2B to the motors, VDD
to 3V3, SDA/SCL to GP4/GP5 (I2C0, 4.7 kΩ pull-ups to 3V3). Its own 250 ms
command timeout coasts the motors independently of the Pico, it measures
VIN (the firmware then caps the average motor voltage at 6 V), and it
reports "no power" as a second E-stop sense. Pololu's shipping to Canada
was too expensive for this build (2026-12-04).

## 4. Gearmotor cables (DFRobot FIT0450, ×2)

DFRobot's wiki gives this order for the 6-pin encoder board, and warns
that the printed pinout on some boards is wrong. **Check with a meter
before connecting:** the two motor pins measure a few ohms to each other.

| FIT0450 pin | Left motor | Right motor |
|---|---|---|
| 1 Motor + | L298N OUT1 | L298N OUT3 |
| 2 Motor − | L298N OUT2 | L298N OUT4 |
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
| 3.3 V | Pico regulator | ToF, line sensors, LEDs |
| VBAT_SW | 6 × AA NiMH through fuse and E-stop | L298N and the PC817 LED only |

Do not power the Pico from both USB and VSYS.

## 6. The E-stop is in hardware

The E-stop's normally-closed contact is in series with the motor battery.
Pressing it removes motor power whatever the Pi, the Pico or the driver
is doing. Software can never re-close it. The button sits in a one-hole
Omron control box screwed to the top deck (`ASSEMBLY.md` §1). QNX latches EMERGENCY STOP and
resumes only after the button is turned to release and a 2 s hold has
passed. The PC817 on GP20 reports it.

The PC817 isolates the battery side from the Pico; GP20 only ever sees
0 V or its own 3.3 V pull-up. GP20 HIGH means no battery voltage after the
E-stop: button pressed, fuse blown, holders not joined or batteries flat.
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
single surface sensor, and estimates the skin from the probe's cooling
rate). The firmware probes for an MLX90614 at 0x5A at boot and every 5 s,
and reads it only if one answers. Calibration: `docs/CALIBRATION.md`.
