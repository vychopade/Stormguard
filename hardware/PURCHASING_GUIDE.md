# StormGuard purchasing guide

Everything needed to build the physical prototype: a stationary "road tile"
test bench. A Raspberry Pi running QNX 8.0 makes the safety decisions. A
Raspberry Pi Pico 2 reads the sensors, drives a wheel motor and enforces
independent limits. A hardware E-stop cuts motor power directly.

> **Nothing has been ordered.** The project owner approves and places every
> order. Prices marked **verified** were read from the PiShop.ca product or
> category pages on **2026-12-03**, in CAD before tax. Re-check them before
> ordering. Prices marked **estimate** were not verified from a live listing.

## 1. Shopping list

### Essential parts, all from PiShop.ca (one order)

| # | Part | Maker / model | Qty | Price (CAD) | Why this part |
|---|---|---|---:|---:|---|
| 1 | Raspberry Pi Pico 2 with header | Raspberry Pi (RP2350) | 1 | 8.95 verified | I/O + safety MCU. Dual core: core 0 runs the 1 kHz safety loop, core 1 talks to slow sensors. Pre-soldered header for breadboarding. [link](https://www.pishop.ca/product/raspberry-pi-pico-2-with-header/) |
| 2 | BME280 breakout | Adafruit 2652 | 1 | 23.95 verified | Air temperature, humidity and pressure → dew point. Default I2C address 0x77 matches the firmware. [link](https://www.pishop.ca/product/adafruit-bme280-i2c-or-spi-temperature-humidity-pressure-sensor/) |
| 3 | MLX90632 IR thermometer | Adafruit (Melexis MLX90632 sensor) | 1 | 25.75 verified | Non-contact surface temperature (the fast sensor). Build the firmware with `pio run -e pico2_mlx90632`. [link](https://www.pishop.ca/product/adafruit-mlx90632-fir-remote-thermal-temperature-sensor-medical-grade-stemma-qt-qwiic/) |
| 4 | Waterproof DS18B20 + extras | DS18B20 probe with 4.7 kΩ resistor | 1 | 9.95 verified | Contact surface temperature (slow, independent cross-check of the IR value). [link](https://www.pishop.ca/product/waterproof-ds18b20-digital-temperature-sensor-extras/) |
| 5 | YL-69 conductivity probe + comparator board | generic, PiShop SKU 32-1 | 1 | 4.95 verified | Surface water detection. Lay the fork flat on the tile. The firmware powers it only while sampling, which reduces corrosion. [link](https://www.pishop.ca/product/yl-69-soil-hygrometer-humidity-detection-module-soil-moisture-water-sensor-for-arduino/) |
| 6 | TB6612FNG motor driver | Adafruit 2448 | 1 | 10.95 verified | 3.3 V logic H-bridge for the wheel motor. [link](https://www.pishop.ca/product/adafruit-tb6612-1-2a-dcstepper-motor-driver-breakout-board/) |
| 7 | 47:1 gearmotor, 12 V, 48 CPR encoder | Pololu 25D, medium power, 12 V | 1 | 29.95 verified | Wheel with closed-loop speed. About 160 rpm unloaded, encoder gives 2,249 counts per wheel revolution. [link](https://www.pishop.ca/product/471-metal-gearmotor-25dx52l-mm-mp-12v-with-48-cpr-encoder/) |
| 8 | Wheel 80 × 10 mm (pair) | Pololu | 1 | 7.95 verified | Visible wheel for the demo. **Needs a hub, see row 13.** [link](https://www.pishop.ca/product/pololu-wheel-80x10mm-pair-black/) |
| 9 | 12 V 2 A power supply, 5.5 × 2.1 mm | PiShop listing "for CM4" | 1 | 13.95 verified | Motor supply. [link](https://www.pishop.ca/product/12v-2a-power-supply-5-5x2-1mm-dc-jack-for-cm4/) |
| 10 | DC jack to screw terminal | Adafruit | 1 | 2.95 verified | Brings the 12 V supply onto wires that go through the E-stop. [link](https://www.pishop.ca/product/female-dc-power-adapter-2-1mm-jack-to-screw-terminal-block/) |
| | **PiShop subtotal** | | | **139.30** | |

### Essential parts from elsewhere

| # | Part | Spec to look for | Qty | Price (CAD) | Where |
|---|---|---|---:|---:|---|
| 11 | Emergency stop switch | **Latching** mushroom-head, twist or pull release, **1 NC contact** rated ≥ 3 A at 12 V DC, 22 mm panel mount, ideally in a small box | 1 | 12–25 estimate | Amazon.ca, Princess Auto (Edmonton stores), or Digi-Key.ca. A momentary pushbutton is **not** a substitute: the contact must stay open after release. |
| 12 | Breadboard, jumper wires, resistors, LEDs | Full-size breadboard; M-M and M-F jumpers; resistors 330 Ω ×3, 4.7 kΩ ×1 (one comes with row 4), 10 kΩ ×2, 20 kΩ ×2, 22 kΩ ×1, 6.8 kΩ ×1; 5 mm LEDs green, amber, red | 1 set | 15–25 estimate | Any electronics store (Canada Computers, Amazon.ca, PiShop). |
| 13 | 4 mm shaft hub for the wheel | Pololu Universal Aluminum Mounting Hub for **4 mm** shaft, M3 holes (pair), or a 3D-printed 4 mm D-bore adapter | 1 | 10–15 estimate | RobotShop.ca carries Pololu hubs. Alternatively, skip the Pololu wheel and bolt a printed or plywood disc to the hub. |
| 14 | Road tile | Any ceramic or porcelain floor tile, about 30 × 30 cm, matte | 1 | 2–6 estimate | Home Depot, Rona or Lowe's in Edmonton. |

### Probably already owned (not in the budget)

| Part | Note |
|---|---|
| Raspberry Pi 5 (4 GB or 8 GB) **or** Raspberry Pi 4 | Runs QNX 8.0 via the QNX Everywhere quick start image (QSTI). QNX's QSTI notes recommend 8 GB. If you need one, PiShop lists Pi 5 4 GB at $156.85 and 8 GB at $249.50 (verified category page, 2026-12-03). |
| Raspberry Pi 27 W USB-C power supply (Pi 5) | $16.95 verified at PiShop if needed. |
| microSD card, 32 GB or more, A1/A2 | For the QNX image. |
| USB cable for the Pico 2 (micro-B) | For flashing and power. |
| Laptop | Runs the dashboard bridge and browser. |

## 2. Total cost

| Configuration | Parts | Cost before tax (CAD) |
|---|---|---:|
| **Recommended minimum** (rows 1–14) | everything for the full demo | 139.30 verified + 39–71 estimate = **about $178–210** |
| + 5% GST (Alberta) | | about $187–221 |
| Lean variant: drop the wheel (row 8) and hub (row 13); fit a printed flag to the motor shaft | encoder speed control still visible | about $160–190 |

PiShop shipping cost was not checked. Local pickup or a combined order keeps
the total near $200. If you already own a breadboard kit, resistors and LEDs,
row 12 is free and the total is about $160–185.

## 3. Alternatives and substitutions

| Instead of | You can use | Effect |
|---|---|---|
| MLX90632 (row 3) | **MLX90614** module (GY-906, 3.3 V version, address 0x5A) | Firmware default (`pio run -e pico2`). Widely sold online, but no Canadian in-stock listing was verified. Elmwood Electronics, which used to stock it, has closed. Get the **3 V** version, or one with an on-board regulator. |
| Adafruit BME280 | Pimoroni BME280 ($20.95 at PiShop, verified) | Its default address is 0x76. Change `ADDR_BME280` in `firmware/pico/src/main.cpp` or bridge the address pad. |
| YL-69 probe | YL-83 / FC-37 rain plate | A flat plate that is better for a tile surface. It uses the same comparator board and wiring. Not listed at PiShop. |
| Pico 2 | Pico (RP2040) | Will probably work: the core is the same Arduino-Pico. Not built or tested. |
| TB6612 | DRV8871 or similar 3.6 A driver | More stall headroom. Needs a firmware pin change, and this substitute is not tested. |
| Pi 5 | Pi 4 | QSTI supports both. UART setup differs; see `docs/QNX.md`. |
| Pi + QNX hardware | QNX in QEMU (x86_64) | Allowed by the hackathon. You lose the "running on its device" demo strength. The Pico 2 would then connect over USB serial. |

## 4. Compatibility notes (checked against datasheets and listings)

* **Logic levels.** All sensors and the TB6612 logic run at 3.3 V from the Pico 2. The Pi 5 UART is 3.3 V, so it connects directly to the Pico UART0 (GP0/GP1).
* **Encoder supply.** The Pololu encoder needs 3.5–20 V, so it is powered from 5 V (Pico VBUS). Its A/B outputs then swing to 5 V and go through **10 kΩ / 20 kΩ dividers** into GP10/GP11. Never connect them directly to the Pico.
* **Motor current.** The motor's 2.1 A stall current is above the TB6612's 1.2 A continuous rating (3.2 A peak). The firmware limits PWM to ±1000 with slew limiting. It also has stall protection: commanded PWM with zero encoder motion cuts the drive. Keep the wheel unloaded. Do not hold it stalled.
* **Motor-power sense.** The 12 V after the E-stop goes through a **22 kΩ / 6.8 kΩ divider** (12 V → 2.83 V) into GP20, so the MCU and QNX can tell that the E-stop is open.
* **Shaft fit.** The gearmotor has a **4 mm D-shaft**. The Pololu 80 mm wheels press-fit onto 3 mm D-shafts, hence row 13.
* **MLX90632 range.** The firmware uses the sensor in its default ("medical") measurement mode. Accuracy below 0 °C on a wet tile has **not** been characterised. The design treats IR as the fast signal and cross-checks it against the DS18B20 contact probe. A sustained disagreement above 2.5 °C is flagged, and the colder value is used.
* **Rain module.** The comparator board's analog output falls as the probe gets wetter. The firmware inverts it so higher means wetter. Calibrate dry and wet readings on the bench (see `hardware/ASSEMBLY.md`).

## 5. Buying locally in Edmonton

These were not checked against live stock. Call ahead.

* **PiShop.ca** is the main online source. Shipping from Ontario takes several days, so order early.
* **Princess Auto** stores carry latching mushroom E-stop switches in some locations.
* **Home Depot / Rona / Lowe's** for the tile, and optionally a scrap of plywood for the bench base.
* **Canada Computers** for jumper wires, breadboards and microSD cards.
* **Solarbotics** (Calgary) is in-store only, so it is not useful for mail order.

## 6. Order of purchase

1. Place the PiShop order (rows 1–10), plus the Pi 27 W supply if needed.
2. Buy the E-stop (row 11) and the hub (row 13). These are the two parts most
   likely to be out of stock.
3. Get the tile and breadboard supplies locally.

The software runs today without any hardware: `sg-sim` stands in for the
Pico 2 and the sensors, and the dashboard labels that data as SIMULATION.
