# Wiring

Pin assignments match `firmware/pico/src/main.cpp`. Change both together.
Physical pin numbers are the Pico 2's 1–40 header numbering.

Revision 2 (2026-12-03 review): the TB6612FNG is replaced by the Pololu
#4035 DRV8874 carrier, the motor-power sense divider by an optocoupler, and
the 12 V path gains a fuse, a TVS diode and bulk capacitance.

```
 12 V 2 A PSU (+) ─► FUSE 2 A T ─► E-STOP (NC, latching) ─► 12V_SW ─┬─► DRV8874 VIN
                                                                    ├─► C1 100 µF 35 V (+)   ─┐ at the
                                                                    ├─► D1 P6KE16A (cathode) ─┤ driver
                                                                    └─► R1 2.2 kΩ ─► U1 PC817 LED anode
 12 V PSU (−) ─────────── GND_M (star point at the DRV8874 GND) ◄──── C1 (−), D1 (anode), U1 LED cathode
                                                                     D2 1N4148 across the LED, reversed
                                     U1 collector ─► Pico GP20 (internal pull-up)   U1 emitter ─► GND

  Raspberry Pi 5 (QNX 8.0)                Pico 2 (I/O + safety MCU)
  pin 8  GPIO14 TXD0 ───────────────────► pin 2  GP1  UART0 RX
  pin 10 GPIO15 RXD0 ◄─────────────────── pin 1  GP0  UART0 TX
  pin 6  GND         ──────────────────── pin 3  GND
  USB-A port         ═══ USB cable ══════ micro-B (5 V power; also /dev/serusb1 fallback)
```

## Pico 2 connections

| Pico pin | GPIO | Connects to | Notes |
|---:|---|---|---|
| 1 | GP0 | Pi 5 GPIO15 (RXD0, pin 10) | UART TX, 115200 8N1, 3.3 V both sides |
| 2 | GP1 | Pi 5 GPIO14 (TXD0, pin 8) | UART RX |
| 3 | GND | Pi 5 GND (pin 6) | **A common ground is required** |
| 6 | GP4 | BME280 SDA, MLX90614 SDA | I2C0 at 100 kHz (SMBus limit of the MLX90614). The Adafruit BME280 has pull-ups; see the IR note below. |
| 7 | GP5 | BME280 SCL, MLX90614 SCL | |
| 14 | GP10 | Encoder A (yellow) via divider | 10 kΩ in series, 15 kΩ to GND: 5.0 V → 3.0 V |
| 15 | GP11 | Encoder B (white) via divider | same |
| 17 | GP13 | Green LED via 330 Ω | NORMAL |
| 19 | GP14 | Amber LED via 330 Ω | CAUTION (steady), RESTRICTED or DEGRADED (flashing) |
| 20 | GP15 | Red LED via 330 Ω | SEVERE (steady), SAFE STOP, E-STOP or MCU failsafe (flashing) |
| 21 | GP16 | DRV8874 EN | 20 kHz PWM (driver limit 100 kHz) |
| 22 | GP17 | DRV8874 PH | Direction |
| 25 | GP19 | DRV8874 SLEEP | Low = bridge off. The carrier pulls it low, so a reset Pico leaves the motor off. Also feeds VREF (see current limit). |
| 26 | GP20 | PC817 collector | **Digital input**, internal pull-up. LOW = 12 V present after the E-stop. GP0–GP22 have no ADC, and none is used here. |
| 27 | GP21 | Rain board VCC | Excitation, on for 2 ms per sample |
| 29 | GP22 | DS18B20 data (yellow) | 4.7 kΩ pull-up to 3V3 |
| 31 | GP26 / ADC0 | Rain board AO | |
| 32 | GP27 / ADC1 | DRV8874 CS | ~1.13 V/A (carrier's 2.49 kΩ). At the 1.47 A limit: 1.67 V, well inside the 3.3 V ADC range. |
| 34 | GP28 | DRV8874 FAULT | Open-drain, active low. Internal pull-up (add 10 kΩ to 3V3 if the line is long). |
| 36 | 3V3(OUT) | BME280 VIN, MLX90614 VDD, DS18B20 red, DRV8874 VCC (logic), pull-ups | Total well under the 300 mA budget |
| 40 | VBUS | Encoder Vcc (blue) | 5 V from the USB cable. The Pololu encoder needs at least 3.5 V, so 3V3 is not enough. |
| 38 etc. | GND | Logic ground | Joined to GND_M at **one** point (the DRV8874 GND pin) |

## Motor driver: DRV8874 carrier (Pololu #4035)

| Carrier pin | Goes to | Why |
|---|---|---|
| VIN | 12V_SW | 4.5–37 V motor supply |
| GND (power side) | GND_M star point | Motor current returns here, not through the Pico |
| OUT1 / OUT2 | Motor red / black | |
| PMODE | GND | PH/EN mode (latched when SLEEP goes high) |
| EN | GP16 | PWM |
| PH | GP17 | Direction |
| SLEEP | GP19 | Bridge enable |
| VREF | **10 kΩ to GND** (R2) | Sets the current limit, below |
| CS | GP27 | Current sense |
| FAULT | GP28 | Fault report |
| VCC (logic, if broken out) | 3V3 | |

**Current limit.** On the carrier VREF is pulled up to SLEEP through
10 kΩ. Adding R2 = 10 kΩ from VREF to GND gives VREF = 3.3 V / 2 = 1.65 V
while the driver is awake. The limit is VREF divided by the CS scale
(~1.13 V/A), so about **1.46 A**. The motor's stall current is 1.8 A at
12 V, so a stalled or jammed wheel is chopped by the driver in hardware,
not just by firmware stall detection. The driver's own overcurrent,
overtemperature and undervoltage protection stay active, and FAULT reports
them. The 2.1 A continuous rating of the carrier leaves headroom above the
limit.

**Bench check before connecting the motor:** with the Pico armed, measure
VREF (expect 1.6–1.7 V). With the wheel held by hand at full PWM for one
second, the dashboard's motor current should settle near 1.4–1.5 A.

## Motor

| Gearmotor wire (Pololu #4865) | Goes to |
|---|---|
| Red (motor +) | DRV8874 OUT1 |
| Black (motor −) | DRV8874 OUT2 |
| Blue (encoder Vcc) | Pico VBUS (5 V) |
| Green (encoder GND) | GND |
| Yellow (encoder A) | divider → GP10 |
| White (encoder B) | divider → GP11 |

If the wheel turns the wrong way for a positive command, swap red and
black, not the encoder wires. **Bench check:** with the encoder powered and
the wheel turned slowly by hand, the voltage at GP10/GP11 must toggle
between about 0 V and 2.5–3.1 V. Anything above 3.3 V means a divider is
wired wrong.

## The E-stop is in hardware, not software

The E-stop's normally-closed contact is **in series with the 12 V motor
supply**, ahead of the driver. Pressing it removes power from the motor
driver whatever the Pi or the Pico is doing. Software can never re-close
the contact. QNX latches EMERGENCY STOP and resumes only after the button is
released (turned) and a 2 s hold has passed.

**Motor-power sense (GP20).** The optocoupler's LED is lit by 12V_SW through
R1 (2.2 kΩ, about 5 mA at 12 V). Its transistor pulls GP20 low while 12 V is
present. Why an optocoupler and not a divider: the 12 V side is isolated
from the Pico, so a supply transient, a miswire or a reversed lead cannot
reach the GPIO. The input sees only 0 V or the Pico's own 3.3 V pull-up.
D2 (1N4148, reversed across the LED) protects the LED from reverse voltage.

**What the Pico can and cannot tell.** GP20 HIGH means "no 12 V after the
E-stop". That is the E-stop pressed, the fuse blown or the PSU unplugged.
The firmware reports all three as E-stop/power loss, and the host enters
EMERGENCY STOP. A blown fuse is therefore fail-safe.

## 12 V protection

| Ref | Part | Purpose |
|---|---|---|
| F1 | 2 A time-lag 5×20 mm fuse in an inline holder | Protects wiring against a short in the 12 V path. The driver limits normal current to ~1.5 A. |
| D1 | P6KE16A TVS (13.6 V standoff, 15.2 V breakdown) | Clamps inductive spikes when the E-stop opens under load, and supply transients, well below the DRV8874's 37 V rating |
| C1 | 100 µF 35 V electrolytic, at the driver VIN | Bulk capacitance: absorbs PWM ripple and the energy of the motor inductance |
| — | Reverse polarity | The DRV8874 carrier has reverse-voltage protection; the PC817 LED is protected by D2 |

## Power

| Rail | Source | Loads |
|---|---|---|
| Pi 5 | 27 W USB-C PSU | Pi 5; the Pico over USB |
| 5 V (Pico VBUS) | Pi USB port | Encoder only |
| 3.3 V | Pico regulator | Sensors, DRV8874 logic, LEDs, pull-ups |
| 12 V switched | 12 V 2 A PSU through fuse and E-stop | DRV8874 VIN and the PC817 LED only |

Do not power the Pico from both USB and VSYS at the same time.

## Wire

* 12 V path (PSU → fuse → E-stop → driver → motor): 20 AWG stranded, red
  and black. 1.5 A over 50 cm of 20 AWG drops under 0.05 V.
* Signals: 22 AWG solid core on the breadboard, or the jumper wires.
* E-stop leads: crimp 0.25" (6.3 mm) quick-connect terminals or use the
  screw terminals of the contact block; tin stranded wire under screws.
* Join the 12 V wires with lever connectors (Wago 221) rather than the
  breadboard: breadboard contacts are rated for about 1 A.
