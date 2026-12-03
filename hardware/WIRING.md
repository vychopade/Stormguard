# Wiring

Pin assignments match `firmware/pico/src/main.cpp`. Change both together.
Physical pin numbers are the Pico 2's 1–40 header numbering.

```
                 12 V PSU (+) ──► E-STOP (NC, latching) ──► 12V_SW ──┬──► TB6612 VM
                 12 V PSU (−) ──────────────────────────────── GND   ├──► 22k ──┬──► Pico GP20 (sense)
                                                                     │          └──► 6.8k ──► GND
  Raspberry Pi 5 (QNX 8.0)                Pico 2 (I/O + safety MCU)
  pin 8  GPIO14 TXD0 ───────────────────► pin 2  GP1  UART0 RX
  pin 10 GPIO15 RXD0 ◄─────────────────── pin 1  GP0  UART0 TX
  pin 6  GND         ──────────────────── pin 3  GND
  USB-A port         ═══ USB cable ══════ micro-B (5 V power; also /dev/serusb1 fallback)
```

## Pico 2 connections

| Pico pin | GPIO | Connects to | Notes |
|---:|---|---|---|
| 1 | GP0 | Pi 5 GPIO15 (RXD0, pin 10) | UART TX, 115200 8N1 |
| 2 | GP1 | Pi 5 GPIO14 (TXD0, pin 8) | UART RX |
| 3 | GND | Pi 5 GND (pin 6) | **A common ground is required** |
| 6 | GP4 | BME280 SDA, MLX90632 SDA | I2C0 at 100 kHz. The Adafruit boards have pull-ups. |
| 7 | GP5 | BME280 SCL, MLX90632 SCL | |
| 14 | GP10 | Encoder A (yellow) via divider | 10 kΩ in series, 20 kΩ to GND (5 V → 3.3 V) |
| 15 | GP11 | Encoder B (white) via divider | same |
| 17 | GP13 | Green LED via 330 Ω | NORMAL |
| 19 | GP14 | Amber LED via 330 Ω | CAUTION (steady), RESTRICTED or DEGRADED (flashing) |
| 20 | GP15 | Red LED via 330 Ω | SEVERE (steady), SAFE STOP, E-STOP or MCU failsafe (flashing) |
| 21 | GP16 | TB6612 PWMA | 20 kHz PWM |
| 22 | GP17 | TB6612 AIN1 | |
| 24 | GP18 | TB6612 AIN2 | |
| 25 | GP19 | TB6612 STBY | Low = driver disabled (failsafe) |
| 26 | GP20 | Motor-power sense, divider midpoint | 22 kΩ from 12V_SW, 6.8 kΩ to GND |
| 27 | GP21 | Rain board VCC | Excitation, on for 2 ms per sample |
| 29 | GP22 | DS18B20 data (yellow) | 4.7 kΩ pull-up to 3V3 |
| 31 | GP26 / ADC0 | Rain board AO | |
| 36 | 3V3(OUT) | BME280 VIN, MLX90632 VIN, DS18B20 red, TB6612 VCC, pull-up | |
| 40 | VBUS | Encoder Vcc (blue) | 5 V from the USB cable |
| 38 etc. | GND | All grounds | Also the TB6612 GND and the 12 V PSU (−) |

## Motor and driver

| Gearmotor wire | Goes to |
|---|---|
| Red (motor +) | TB6612 A01 |
| Black (motor −) | TB6612 A02 |
| Blue (encoder Vcc) | Pico VBUS (5 V) |
| Green (encoder GND) | GND |
| Yellow (encoder A) | divider → GP10 |
| White (encoder B) | divider → GP11 |

If the wheel turns the wrong way for a positive command, swap red and
black, not the encoder wires.

## The E-stop is in hardware, not software

The E-stop's normally-closed contact is **in series with the 12 V motor
supply**. Pressing it removes power from the motor driver, whatever the Pi
or the Pico is doing. The sense divider on GP20 lets the Pico report this to
QNX (the `motor_power` / `estop` telemetry). QNX then latches EMERGENCY STOP
and will not resume until the button is released and a 2 s hold has
passed. Software can never re-close the contact.

## Power

| Rail | Source | Loads |
|---|---|---|
| Pi 5 | 27 W USB-C PSU | Pi 5; the Pico over USB |
| 5 V (Pico VBUS) | Pi USB port | Encoder |
| 3.3 V | Pico regulator | Sensors, TB6612 logic, LEDs |
| 12 V switched | 12 V 2 A PSU through the E-stop | TB6612 VM only |

Do not power the Pico from both USB and VSYS at the same time.
