# Serial link protocol

QNX (Raspberry Pi) ⇄ Pico 2 over UART at 115200 8N1. The source is
`core/include/stormguard/protocol.hpp`. The same file is compiled into the
firmware, the QNX runtime and the simulator.

## Framing

```
COBS( type:u8 | version:u8 | body … | crc16:u16le )  0x00
```

* **COBS** framing: 0x00 appears only as the frame delimiter, so the
  receiver resynchronises at the next delimiter after any error.
* **CRC-16/CCITT-FALSE** (poly 0x1021, init 0xFFFF) over type..body.
* Version 2 (v2 added `motor_current_mA` and flag bits 12–13). Frames with an unknown version or type are counted as
  framing errors and dropped.
* Little-endian fields. Maximum 64 decoded bytes.

## Sensor frame (MCU → host, type 0x01, 50 Hz)

| Field | Type | Unit |
|---|---|---|
| seq | u16 | wraps |
| mcu_time_us | u32 | µs since boot |
| flags | u16 | see below |
| air_temp_cC | i16 | 0.01 °C |
| humidity_cPct | u16 | 0.01 %RH |
| pressure_dhPa | u16 | 0.1 hPa |
| surface_ir_cC | i16 | 0.01 °C |
| surface_contact_cC | i16 | 0.01 °C |
| wet_raw | u16 | 12-bit ADC, higher = wetter |
| wheel_drpm | i16 | 0.1 rpm |
| encoder_count | i32 | counts |
| pwm_applied | i16 | −1000..1000 after MCU limits |
| cmd_seq_echo | u16 | seq of the last applied command |
| cmd_age_us | u16 | µs since that command arrived (saturates) |
| motor_current_mA | u16 | DRV8874 current-sense reading, mA (valid when bit 13 is set) |

Flags:

| Bits | Meaning |
|---|---|
| 0–4 | BME, IR, contact, wet and encoder valid |
| 5 | motor power present (after the E-stop) |
| 6 | MCU failsafe |
| 7 | E-stop sense |
| 8–11 | the BME, IR, contact or wet sample in this frame is **new** |
| 12 | motor driver FAULT asserted (overcurrent, overtemperature, undervoltage) → host SafeStop |
| 13 | `motor_current_mA` is a real measurement |

The "new" bits let the host tell a repeated value from a fresh one, which
is how staleness is detected.

## Command frame (host → MCU, type 0x02, 50 Hz)

| Field | Type | |
|---|---|---|
| seq | u16 | duplicates are ignored |
| mode | u8 | for display |
| motor_enable | u8 | |
| pwm | i16 | −1000..1000 requested |
| lamp | u8 | Off, Green, Amber, AmberFlash, Red, RedFlash |
| reserved | u8 | |

The command stream is also the **heartbeat**. `McuSafety`
(`core/src/mcu_safety.cpp`) runs on the Pico at 1 kHz.

* **Watchdog.** No valid command for 200 ms trips failsafe. The drive ramps
  to zero at 4 PWM/ms, and the driver's SLEEP line goes low (bridge off).
* **Re-arm.** Failsafe clears only after 5 consecutive fresh commands.
* **Normal slew** is 8 PWM/ms, and PWM is clamped to ±1000.
* **Stall protection** cuts the drive when |PWM| > 650 but the wheel stays
  below 2 rpm for 1.5 s.
* **E-stop.** Loss of motor power forces the output to zero.

These rules are unit-tested on the host (`tests/test_control.cpp`). The
firmware compiles the same source file. A 500 ms RP2350 hardware watchdog
resets the Pico if its firmware hangs, which leaves SLEEP low (the carrier pulls it low).

## Error accounting

The host counts:

* `frames_ok`, `crc_errors` and `framing_errors`;
* `seq_gaps`, meaning lost sensor frames;
* link `losses`, meaning no valid frame for 150 ms, and how long each loss
  took to detect.

The link round trip is measured from `cmd_seq_echo`. All of these appear in
telemetry and in the Diagnostics view.
