# Wiring guide (revision 4 car + Roadside Weather Unit)

Every wire in StormGuard, pin to pin. The pin numbers here were checked on
2026-12-04 against the code that actually runs:

| What | Source of truth |
|---|---|
| Car Pico pins | `firmware/pico/src/car.cpp` (constants `PIN_*`, env `car` = L298N) |
| Roadside unit Pico pins | `firmware/pico/src/rwu.cpp` |
| BME280 address 0x77 | `firmware/pico/src/weather_sensors.hpp` (`SG_ADDR_BME280`) |
| Pi UART device `/dev/ser1`, 115200 baud | `qnx/controld/main.cpp` defaults (`-d`, `-b`) |
| Counts per wheel turn 3840, motor flip right | `car.cpp` (`SG_COUNTS_PER_REV`, `kMotorFlip`, `kEncFlip`) |

If you change a pin, change the firmware, this file and
`scripts/hw/make_diagrams.py` together. The car and roadside unit were wired from
this guide in December 2026 (test log: `benchmarks/results/hw-tests-*.csv`).
Steps that depend on the exact part in hand are marked **🔍 check on arrival**.

Diagrams (open them in a browser, they zoom cleanly):

* [`img/wiring-car-logic.svg`](img/wiring-car-logic.svg): the car
  breadboard, Pico 2 #1, Pi, sensors, L298N control pins
* [`img/wiring-power.svg`](img/wiring-power.svg): battery, fuse, E-stop,
  Wagos, L298N power, motors, PC817 sense
* [`img/wiring-rwu.svg`](img/wiring-rwu.svg): the Roadside Weather Unit

---

## 0. Read this before touching a wire

### Physical pin number vs GPIO number

These are **two different numbers** and mixing them up is the most common
wiring mistake.

* **Physical pin** = the position on the board's header, counted 1–40.
  This is what you count with your finger.
* **GPIO number** (Pico: `GP14`; Pi: `GPIO14`) = the name the chip and the
  code use. It is printed on the underside of the Pico and has nothing to
  do with the position.

Example: the Pico's **GP14** is **physical pin 19**. The Pi's **GPIO14** is
**physical pin 8**. In this guide every connection gives both, as
"pin 19 (GP14)".

**Pico 2 orientation.** Hold the Pico with the USB connector pointing
**up**, components facing you. Pin 1 is the top-left pin (next to the USB
connector), pins 1–20 run **down the left side**, pin 21 is the
bottom-right, and pins 21–40 run **up the right side**, so pin 40 (VBUS) is
top-right, next to the USB connector. Ground pins are 3, 8, 13, 18, 23, 28,
33 (analog ground), 38. The pin names are printed on the **back** of the
board; check them with a torch before you push the Pico into the
breadboard.

**Pi 5 header orientation.** With the board flat and the USB/Ethernet
ports pointing to your **right**, the 40-pin header runs along the far
edge. Pin 1 is at the **left** end of the **inner** row (it has a square
solder pad on the underside). Odd pins (1, 3, 5 …) are the inner row,
even pins (2, 4, 6 …) the outer row along the board edge. StormGuard uses
only **pins 6, 8 and 10**: three neighbouring pins on the outer row, the
3rd, 4th and 5th from the left. 🔍 Check against the square pad before
connecting.

### The rules that protect the hardware

> ⚠️ **3.3 V only into any Pico or Pi pin.** Both chips are damaged by 5 V
> on a GPIO. The encoders are the only 5 V signals, and they go through
> resistor dividers (§3.4).

> ⚠️ **Never connect a motor to a GPIO pin.** Motors draw up to 2.8 A; a
> GPIO gives about 12 mA at most. Motors connect only to the L298N's
> OUT1–OUT4 screw terminals.

> ⚠️ **Motor current never goes through the breadboard** (its contacts are
> rated about 1 A). Battery, fuse, E-stop and L298N power meet in Wago
> lever connectors and screw terminals only.

> ⚠️ **Never connect the L298N's "5V" screw terminal to anything.** With
> its regulator jumper on, it is an *output*; feeding it from the Pi or
> the Pico would back-power them from the motor battery.

> ⚠️ **Never connect Pico pin 39 (VSYS) or pin 40 (VBUS) to the 3V3 rail.**
> VBUS is 5 V straight from USB.

> ⚠️ **Wire with the cells out and the E-stop pressed.** The battery
> holders have no switch.

### Wire colours used in this guide

Jumper kits never have enough colours, so colours repeat between groups.
Put a **masking-tape flag with a label** (e.g. `ENA`, `L-A`) on both ends of
every signal wire. The colours that must **never** be used for anything
else are the power colours:

| Colour | Meaning |
|---|---|
| **Red** | Battery + / VBAT_SW (motor supply, 6–8.4 V) |
| **Black** | Ground (any ground) |
| **Orange** | 3.3 V rail |
| **Purple** | 5 V (Pico VBUS → encoders only) |
| White / grey | UART (white = Pico TX → Pi RX, grey = Pi TX → Pico RX) |
| Blue / yellow | I²C SDA / SCL (fixed by the STEMMA QT cable) |
| Green / blue | Encoder A / B |
| Brown | L298N enable (PWM) |
| Yellow | L298N direction (IN1–IN4) |
| Green | Line-sensor and analog signals |

---

## 1. Car: Raspberry Pi 5 ↔ car Pico (UART link)

| # | From | Phys. pin | To | Phys. pin | Signal | Colour | Purpose | Protection / notes |
|---|---|---:|---|---:|---|---|---|---|
| U1 | Pico #1 GP0 (UART0 TX) | 1 | Pi 5 GPIO15 (RXD0) | 10 | 3.3 V logic, 115200 8N1 | White | Sensor frames, Pico → Pi | Direct. Both are 3.3 V parts. |
| U2 | Pi 5 GPIO14 (TXD0) | 8 | Pico #1 GP1 (UART0 RX) | 2 | 3.3 V logic | Grey | Command frames, Pi → Pico | Direct. TX goes to RX: the crossing is correct. |
| U3 | Pi 5 GND | 6 | Pico #1 GND | 3 | 0 V | Black | Signal reference for the UART | Required even though the USB cable also carries ground. |
| U4 | Pi 5 USB-A port (any) | — | Pico #1 micro-USB | — | 5 V, < 200 mA (estimate) | USB cable | Powers the car Pico and the encoders | Must be a **data** cable if you also want to flash or read the console through it. |

> ⚠️ **Open question, check before connecting U1/U2 (🔍).** QNX's own
> quick-start guide uses **these same pins (8 and 10)** for the Pi's
> **serial console**, and says the serial console logs in as root without a
> password. If the image you flash runs a console shell on this UART, the
> Pico's binary frames would be typed into a root shell. Do the check in
> [`QNX_DEPLOYMENT.md`](QNX_DEPLOYMENT.md) §5 ("UART check") **before**
> connecting U1 and U2. Until then leave U1/U2 unplugged; everything else
> can be wired and tested.

---

## 2. Car: power rails on the breadboard

The car breadboard is the ELEGOO 830-point board on the upper plate. Use the
rail pair on the side nearest the Pico: the **+** rail becomes **3V3**, the
**−** rail **GND**. Many 830-point boards split each rail in the middle;
🔍 check with the meter (continuity end to end) and bridge the halves with
a short jumper if needed.

| # | From | Phys. pin | To | Signal | Colour | Purpose | Notes |
|---|---|---:|---|---|---|---|---|
| P1 | Pico #1 3V3(OUT) | 36 | Breadboard 3V3 rail | 3.3 V, ≤ 300 mA | Orange | Feeds ToF, line sensors | Budget used: about 80–110 mA (estimate, §POWER_GUIDE 2.3) |
| P2 | Pico #1 GND | 38 | Breadboard GND rail | 0 V | Black | Logic ground | Add a second link from pin 18 or 23 for a solid ground |
| P3 | Pico #1 VBUS | 40 | Encoder 5 V row (a separate breadboard row, **not** a rail) | 5 V | Purple | Encoder supply only | Never to the 3V3 rail |
| P4 | Breadboard GND rail | — | GND_M (b) Wago on the lower plate | 0 V | Black hook-up wire | Joins logic and motor grounds at **one** point | Exactly one such wire (§6) |

---

## 3. Car: sensors and lamps → car Pico

### 3.1 Status lamps

| # | From | Phys. pin | Through | To | Signal | Colour | Purpose |
|---|---|---:|---|---|---|---|---|
| L1 | Pico GP6 | 9 | **330 Ω** (orange-orange-brown) | Green LED long leg (anode); short leg → GND rail | 3.3 V, ~4 mA | Any + label | NORMAL |
| L2 | Pico GP7 | 10 | **330 Ω** | Yellow LED long leg; short leg → GND | 3.3 V | Any | CAUTION (steady), RESTRICTED/DEGRADED (flashing) |
| L3 | Pico GP8 | 11 | **330 Ω** | Red LED long leg; short leg → GND | 3.3 V | Any | SEVERE (steady); SAFE STOP, E-STOP and **failsafe** (flashing) |

An LED in backwards simply stays dark; it is not damaged. The flat edge of
the LED rim marks the short leg.

### 3.2 VL53L1X time-of-flight sensor (Adafruit 3967, STEMMA QT)

Plug an Adafruit 4209 STEMMA QT cable into **either** STEMMA socket on the
board; push the male pins into the breadboard.

| # | Cable wire | To | Phys. pin | Signal | Purpose | Notes |
|---|---|---|---:|---|---|---|
| T1 | Red (VIN) | 3V3 rail | (36) | 3.3 V | Power | The board accepts 3–5 V; we use 3.3 V so I²C stays at 3.3 V |
| T2 | Black (GND) | GND rail | (38) | 0 V | Ground | |
| T3 | Blue (SDA) | Pico GP2 | 4 | 3.3 V I²C, 400 kHz | Data (I2C1, owned by core 1) | The Adafruit board has its own pull-ups: add none |
| T4 | Yellow (SCL) | Pico GP3 | 5 | 3.3 V I²C | Clock | |

### 3.3 Line sensors (3 × DUTTY TCRT5000 boards)

Each board has four pins **VCC, GND, DO, AO** (🔍 check the print; a
three-pin board without AO will not work). Female-to-male jumpers from
the board to the breadboard.

| # | From | To | Phys. pin | Signal | Colour | Purpose | Notes |
|---|---|---|---:|---|---|---|---|
| S1 | Left board AO | Pico GP26 / ADC0 | 31 | 0–3.3 V analog | Green | Left reflectance | Left = seen from behind the car |
| S2 | Centre board AO | Pico GP27 / ADC1 | 32 | 0–3.3 V analog | Green | Centre reflectance | |
| S3 | Right board AO | Pico GP28 / ADC2 | 34 | 0–3.3 V analog | Green | Right reflectance | |
| S4 | Each board VCC (×3) | 3V3 rail | — | 3.3 V | Orange | Power | ⚠️ **Never 5 V**: AO can rise to the supply, and the ADC pins take 3.3 V max |
| S5 | Each board GND (×3) | GND rail | — | 0 V | Black | Ground | |
| — | Each board DO | **nothing** | — | — | — | Unused | The blue trimmer only sets DO; leave it |

### 3.4 Wheel encoders (FIT0450, 5 V Hall encoders) through dividers

The encoder board needs **4.5–7.5 V** (DFRobot wiki, read 2026-12-04), so it
runs from 5 V, and its outputs must be divided down to 3.3 V logic.

**One divider per signal (4 in total):**
encoder output → **3.3 kΩ** (orange-orange-red) → Pico pin, and from the
same Pico pin **4.7 kΩ** (yellow-violet-red) → GND rail.
5.0 V × 4.7 / (3.3 + 4.7) = **2.94 V** at the pin.

| # | From (FIT0450 cable) | Through | To | Phys. pin | Signal at pin | Colour | Purpose |
|---|---|---|---|---:|---|---|---|
| E1 | Left encoder A (motor pin 3) | 3.3 kΩ series, 4.7 kΩ to GND | Pico GP10 | 14 | 0 / ≈2.9 V | Green | Left wheel quadrature A |
| E2 | Left encoder B (motor pin 4) | same | Pico GP11 | 15 | 0 / ≈2.9 V | Blue | Left wheel quadrature B |
| E3 | Right encoder A | same | Pico GP12 | 16 | 0 / ≈2.9 V | Green | Right wheel A |
| E4 | Right encoder B | same | Pico GP13 | 17 | 0 / ≈2.9 V | Blue | Right wheel B |
| E5 | Both encoder + (motor pin 6) | — | Encoder 5 V row (Pico VBUS) | 40 | 5 V | Purple | Encoder supply |
| E6 | Both encoder GND (motor pin 5) | — | GND rail | — | 0 V | Black | Encoder ground |

> ⚠️ **The FIT0450 pinout printed on the board and the wiki can disagree**
> (DFRobot's own FAQ, read 2026-12-04). Before connecting, measure: the two
> **motor** pins read a few ohms to each other, no other pair does. Write
> the order down. If the board has no labels at all, stop and ask.

> ⚠️ **🔍 Check the encoder's high level.** We could not find whether the
> FIT0450 encoder outputs are push-pull or open-collector with a pull-up.
> With push-pull the divider gives ≈2.9 V. With an open-collector output and
> a weak pull-up on the motor board, the high level could be **too low**
> (below the Pico's ≈2.1 V input-high threshold) and the counts would be
> lost. [`COMPONENT_TESTING.md`](COMPONENT_TESTING.md) T6 measures it:
> **2.5–3.1 V pass; above 3.3 V unplug at once; below 2.2 V stop and ask**
> (do not guess a new divider).

### 3.5 E-stop sense (PC817 optocoupler) → Pico

The PC817 sits on the car breadboard, straddling the centre gap. Its dot (or
notch) marks **pin 1**. Pin 1 anode, pin 2 cathode (LED side), pin 3
emitter, pin 4 collector (transistor side, opposite pin 1).

| # | From | Through | To | Phys. pin | Signal | Colour | Purpose |
|---|---|---|---|---:|---|---|---|
| K1 | VBAT_SW Wago (lower plate) | **1 kΩ** (brown-black-red) | PC817 pin 1 (anode) | — | 6–8.4 V, ~6–7 mA | Red hook-up wire | Lights the LED while motor power is present |
| K2 | PC817 pin 2 (cathode) | — | GND_M (b) Wago | — | 0 V (motor ground) | Black hook-up wire | LED return |
| K3 | **1N4148** across pins 1–2, **band on pin 1** | — | — | — | — | — | Protects the LED from reverse voltage |
| K4 | PC817 pin 4 (collector) | — | Pico GP20 | 26 | 3.3 V logic, Pico internal pull-up | Any + label `ESTOP` | LOW = power present; HIGH = E-stop pressed, fuse blown or battery flat |
| K5 | PC817 pin 3 (emitter) | — | GND rail | — | 0 V | Black | |

> ⚠️ The red K1 wire carries battery voltage onto the breadboard. Use a row
> **far from the Pico**, and check with the meter that this row is not
> joined to anything else before inserting cells.

---

## 4. Car: L298N motor driver

### 4.1 Control pins (header) → car Pico

Before wiring: **pull off the ENA and ENB jumper caps** (the two caps next
to the IN pins; keep them in a bag). **Leave the 5 V regulator jumper
on.** Female ends on the L298N header, male ends in the breadboard.

| # | L298N pin | To | Phys. pin | Signal | Colour | Purpose | Protection |
|---|---|---|---:|---|---|---|---|
| M1 | ENA | Pico GP14 | 19 | 3.3 V PWM, 20 kHz | Brown | Left motor speed | **10 kΩ from pin 19's row to GND rail** |
| M2 | IN1 | Pico GP15 | 20 | 3.3 V logic | Yellow | Left direction | — |
| M3 | IN2 | Pico GP16 | 21 | 3.3 V logic | Yellow | Left direction | — |
| M4 | ENB | Pico GP17 | 22 | 3.3 V PWM, 20 kHz | Brown | Right motor speed | **10 kΩ from pin 22's row to GND rail** |
| M5 | IN3 | Pico GP18 | 24 | 3.3 V logic | Yellow | Right direction | — |
| M6 | IN4 | Pico GP19 | 25 | 3.3 V logic | Yellow | Right direction | — |

The two 10 kΩ pull-downs are a **safety part**: when the Pico resets (its
hardware watchdog fires after 250 ms), loses power or is unplugged, its
pins float and the pull-downs hold ENA/ENB low, so both bridges switch off.
Do not leave them out. (The L298 reads ≤ 1.5 V as low and ≥ 2.3 V as high,
per ST's datasheet; the Pico's 3.3 V output is a valid high.)

Note on the RP2350 "E9" erratum: a Bank-0 pin with its input buffer
enabled can leak up to about 120 µA when held between low and high
(Raspberry Pi errata, as reported 2024-09). 120 µA × 10 kΩ = 1.2 V, still
below the L298's 1.5 V low threshold, so 10 kΩ is enough on paper. T9 in
[`COMPONENT_TESTING.md`](COMPONENT_TESTING.md) **measures** ENA/ENB while
the Pico is held in reset; if either reads above 0.8 V, replace that
10 kΩ with **4.7 kΩ** (also in the kit).

### 4.2 Power and motor terminals (screw terminals, hook-up wire)

| # | L298N terminal | To | Signal | Wire | Purpose |
|---|---|---|---|---|---|
| M7 | +12V (VS) | VBAT_SW Wago | 6–8.4 V | Red, 18 AWG | Motor supply (after fuse and E-stop) |
| M8 | GND | GND_M (a) Wago | 0 V | Black, 18 AWG | Motor return |
| M9 | 5V | **nothing** | — | — | Regulator output; leave empty |
| M10 | OUT1 | Left motor + (FIT0450 pin 1) | PWM'd battery | Motor cable | Left motor |
| M11 | OUT2 | Left motor − (pin 2) | | Motor cable | |
| M12 | OUT3 | Right motor + | | Motor cable | Right motor |
| M13 | OUT4 | Right motor − | | Motor cable | |

If a wheel later turns the wrong way, **do not swap wires**: the software
flags `kMotorFlip` / `kEncFlip` in `car.cpp` fix it (the right motor is
already reversed in software because it is mounted mirrored). Swapping
wires *as well* would undo that.

---

## 5. Car: motor power path (lower plate, Wagos, no breadboard)

```
 holder A (−) ───────────────────────────────────────────► GND_M (a)
 holder A (+) ─► W1 ◄─ holder B (−)                       (series join → 6 cells)
 holder B (+) ─► W2 ─► fuse holder (T3A slow-blow) ─► W3 ─► E-stop (NC) ─► VBAT_SW
```

> **As built (2026-12-10):** the prototype car runs **without the fuse**,
> on 6 × alkaline AA cells (no suitable fuse was available locally); the
> fuse is still the recommended build. Without it, a short is limited only
> by the cells, so keep the E-stop within reach.

| # | Wago | Type | Wires clamped in it | Notes |
|---|---|---|---|---|
| W1 | Series join | 221-413 | holder A red, holder B black | 3.6–4.2 V across each holder; 7.2–8.4 V across both |
| W2 | Battery + | 221-413 | holder B red, fuse-holder lead 1 | |
| W3 | Fuse → E-stop | 221-413 | fuse-holder lead 2, E-stop wire 1 | |
| V | **VBAT_SW** | 221-415 | E-stop wire 2, C1 (+), D1 band end, red → L298N +12V, red → PC817 1 kΩ | Live only when the E-stop is released |
| Ga | **GND_M (a)** | 221-415 | holder A black, C1 (−), D1 plain end, black → L298N GND, link → GND_M (b) | |
| Gb | **GND_M (b)** | 221-413 | link from GND_M (a), black → PC817 pin 2, black → breadboard GND rail | The only logic↔motor ground joint |

| Part | Value | Where | Orientation |
|---|---|---|---|
| C1 | 100 µF 35 V electrolytic | VBAT_SW ↔ GND_M (a) | Long leg (+) to VBAT_SW; stripe (−) to GND_M |
| D1 | P6KE12A TVS diode | VBAT_SW ↔ GND_M (a) | **Band** to VBAT_SW. Backwards it shorts the battery and blows the fuse |
| F1 | T3A 250 V 5 × 20 mm slow-blow (BOJACK) | in the Littelfuse in-line holder | — |
| E-stop | Omron A22E-M-01, 1 NC contact | between W3 and VBAT_SW | Released = closed; pressed = open |

> ⚠️ Wago 221 levers take 0.2–4 mm² (24–12 AWG) wire. Capacitor and diode
> legs are near the lower limit: after closing the lever, **tug each leg**.
> If one slips, fold the leg back on itself to double its thickness.

**Wire (as bought 2026-12-07): 18 AWG stranded** for everything in this
section and §4.2. Strip **11 mm** for a Wago (the strip gauge is on its
side) and twist the strands tight before pushing them in; for a screw
terminal strip ~7 mm and twist. If the wire is all one colour, wrap red
tape on every **+** end and black tape on every **−** end.

18 AWG is too thick for the breadboard. The three thin links that go up
to the breadboard (red → PC817 1 kΩ from VBAT_SW, black → PC817 pin 2 and
black → GND rail from GND_M (b)) are **M-M jumpers**: one male pin
clamped in the Wago, tug-tested, the other pin in the breadboard. They
carry only a few milliamps (the 1 kΩ sense current) or no current (the
ground reference).

## 6. Grounding (one star point)

```
   Pi 5 GND ──(UART wire U3, + USB shield)── Pico GND ── breadboard GND rail
                                                                │  P4 (one black wire)
   battery − ── GND_M (a) ── GND_M (b) ◄────────────────────────┘
                  │    └── PC817 pin 2
                  └── L298N GND, C1 −, D1
```

* Motor current flows battery − ↔ GND_M (a) ↔ L298N only. It never flows
  through the breadboard or the Pico.
* All logic grounds (Pi, Pico, sensors, encoders, PC817 emitter) meet on
  the breadboard GND rail, which joins the motor ground at **one** wire
  (P4). Do not add a second link elsewhere.
* The roadside unit is not on the car. It shares no wire with the car;
  its frames travel over the network.

---

## 7. Roadside Weather Unit (Pico 2 #2, second breadboard)

Connected to the laptop by USB (power and data). No Pi, no motor.

| # | From | Phys. pin | To | Signal | Colour | Purpose | Notes |
|---|---|---:|---|---|---|---|---|
| R1 | RWU Pico 3V3(OUT) | 36 | Breadboard 3V3 rail | 3.3 V | Orange | Sensor power | |
| R2 | RWU Pico GND | 38 | Breadboard GND rail | 0 V | Black | | |
| R3 | BME280 STEMMA red (VIN) | — | 3V3 rail | 3.3 V | (cable) | Power | Adafruit board, I²C address **0x77** (firmware default) |
| R4 | BME280 STEMMA black | — | GND rail | 0 V | (cable) | | |
| R5 | BME280 STEMMA blue (SDA) | — | Pico GP4 | 6 | 3.3 V I²C, 100 kHz | (cable) | I2C0. Board has pull-ups |
| R6 | BME280 STEMMA yellow (SCL) | — | Pico GP5 | 7 | 3.3 V I²C | (cable) | |
| R7 | DS18B20 red | — | 3V3 rail | 3.3 V | (probe) | Power | 🔍 Some probes use other colours; check the PiShop sheet |
| R8 | DS18B20 black | — | GND rail | 0 V | (probe) | | |
| R9 | DS18B20 yellow (data) | — | Pico GP22 | 29 | 3.3 V 1-Wire | (probe) | **4.7 kΩ from pin 29's row to the 3V3 rail** (in the probe bag; also in the kit) |
| R10 | YL-69 board VCC | — | Pico GP21 | 27 | 3.3 V, switched | Orange + label `WET-PWR` | **Not** the 3V3 rail: the firmware powers the probe 2 ms per sample to limit electrolysis |
| R11 | YL-69 board GND | — | GND rail | 0 V | Black | | |
| R12 | YL-69 board AO | — | Pico GP26 / ADC0 | 31 | 0–3.3 V analog | Green | Film (wetness) reading |
| — | YL-69 board DO | — | nothing | — | — | Unused | |
| R13 | YL-69 fork ↔ board | — | (2-wire F-F cable from the kit) | — | — | Probe | Either way round |
| R14 | RWU Pico micro-USB | — | Laptop USB | 5 V + data | USB data cable | Power and frames | Charge-only cables do not work |

---

## 8. Cross-check: every firmware pin, once

Car (`car.cpp`, env `car`):

| GPIO | Phys. | Function in code | Wired in row |
|---|---:|---|---|
| GP0 | 1 | `PIN_UART_TX` | U1 |
| GP1 | 2 | `PIN_UART_RX` | U2 |
| GP2 | 4 | `PIN_TOF_SDA` (Wire1) | T3 |
| GP3 | 5 | `PIN_TOF_SCL` | T4 |
| GP6 | 9 | `PIN_LAMP_GREEN` | L1 |
| GP7 | 10 | `PIN_LAMP_AMBER` | L2 |
| GP8 | 11 | `PIN_LAMP_RED` | L3 |
| GP10 | 14 | `PIN_ENC_LA` | E1 |
| GP11 | 15 | `PIN_ENC_LB` | E2 |
| GP12 | 16 | `PIN_ENC_RA` | E3 |
| GP13 | 17 | `PIN_ENC_RB` | E4 |
| GP14 | 19 | `PIN_EN[0]` (ENA) | M1 |
| GP15 | 20 | `PIN_IN_A[0]` (IN1) | M2 |
| GP16 | 21 | `PIN_IN_B[0]` (IN2) | M3 |
| GP17 | 22 | `PIN_EN[1]` (ENB) | M4 |
| GP18 | 24 | `PIN_IN_A[1]` (IN3) | M5 |
| GP19 | 25 | `PIN_IN_B[1]` (IN4) | M6 |
| GP20 | 26 | `PIN_MOTOR_PWR` (PC817) | K4 |
| GP26 | 31 | `PIN_LINE[0]` left | S1 |
| GP27 | 32 | `PIN_LINE[1]` centre | S2 |
| GP28 | 34 | `PIN_LINE[2]` right | S3 |

Pins GP4/GP5 are reserved for the Motoron build (`car_motoron`, not
ordered) and stay **unconnected** on the L298N car.

Roadside unit (`rwu.cpp`): GP4 SDA (R5), GP5 SCL (R6), GP21 film power
(R10), GP22 1-Wire (R9), GP26 film ADC (R12). The firmware also probes for
an optional MLX90614 at 0x5A on the same I²C bus; none is fitted.

## 9. Alternative driver: Motoron M2T256 (env `car_motoron`, not ordered)

Motoron VIN/GND to VBAT_SW/GND_M, M1A/M1B and M2A/M2B to the motors, VDD
to 3V3, SDA/SCL to GP4/GP5 (I2C0, 4.7 kΩ pull-ups to 3V3). Its own 250 ms
command timeout coasts the motors independently of the Pico, it measures
VIN (the firmware then caps the average motor voltage at 6 V), and it
reports "no power" as a second E-stop sense. Not part of this build:
Pololu's shipping to Canada was too expensive (2026-12-04).
