# StormGuard purchasing guide (revision 2)

Everything needed for the physical prototype: a stationary road-tile test
bench. A Raspberry Pi 5 running QNX 8.0 makes the safety decisions, a
Raspberry Pi Pico 2 reads the sensors and drives the wheel, and a latching
E-stop cuts motor power in hardware.

> **Nothing has been ordered.** The owner approves and places every order.
> Revision 1 (approved 2026-12-03) is **superseded** by this list after the
> design review: new motor driver, IR sensor, wheel/bracket, E-stop and
> protection parts.
>
> **How prices are marked.** *verified* = read from the seller's live page
> on 2026-12-03. *estimate* = not read from a live page. Digi-Key product
> pages do not show price or stock to automated readers, so every Digi-Key
> price below is an estimate: **check price and stock in the cart before
> paying.** The part numbers and links are exact.

## 1. What changed from revision 1, and why

| Item | Rev 1 | Rev 2 | Reason |
|---|---|---|---|
| Motor driver | Adafruit TB6612 (1.2 A cont.) | **Pololu #4035 DRV8874 carrier** | The motor stalls at 1.8 A (2.1 A for PiShop's older version). The TB6612 is rated 1.2 A continuous and has no current regulation. The DRV8874 is rated 2.1 A continuous, regulates current in hardware (set to ~1.46 A, below stall), has overcurrent/overtemperature/undervoltage protection, a FAULT output and a current-sense output the firmware reports. |
| Motor | PiShop "25Dx52L" (Pololu item number not shown) | **Pololu #4865** 47:1 25Dx67L MP 12V, 48 CPR encoder | Exact Pololu model with published specs. Same gear ratio and encoder, so the firmware constants are unchanged. |
| Wheel | Pololu 80×10 mm for **3 mm** shafts + an unknown hub | **Pololu #3690** Multi-Hub Wheel 80×10 mm | Includes a **4 mm D** collet that Pololu states fits its 25D gearmotor shafts. No adapters. |
| Motor mount | none | **Pololu #2676** 25D bracket pair | Designed for 25D gearmotors; includes the motor screws. |
| IR sensor | Adafruit MLX90632 (medical) | **Melexis MLX90614ESF-BCC-000-TU** | The MLX90632 is specified for an ambient of −20 °C up and its accuracy is characterised around body temperature; it needs isothermal conditions. The MLX90614**E**SF is industrial range (ambient −40..85 °C, object −70..380 °C), the **B** = 3 V version, **CC** = 35° field of view with thermal-gradient compensation, important with a cold tile next to warm electronics. |
| E-stop | "any latching mushroom" | **IDEC FB1W-HW1B-V402R** enclosed station | 40 mm push-lock, turn-reset, 2 NC contacts, in its own box. No panel work. |
| 12 V protection | none | fuse, TVS, bulk capacitor, optocoupler | See `hardware/WIRING.md`. |
| Mechanics | tile only | plywood base, M3 hardware, wire, lever connectors | A stable, repeatable bench. |

## 2. Shopping list (recommended set)

### A. PiShop.ca, one order (Canadian, ships from Ontario)

Prices verified on PiShop product pages on 2026-12-03.

| # | Part | Maker / model | Qty | CAD | Link |
|---|---|---|---:|---:|---|
| A1 | Raspberry Pi Pico 2 **with header** | Raspberry Pi (RP2350) | 1 | 8.95 | [pishop](https://www.pishop.ca/product/raspberry-pi-pico-2-with-header/) |
| A2 | BME280 breakout | Adafruit 2652 | 1 | 23.95 | [pishop](https://www.pishop.ca/product/adafruit-bme280-i2c-or-spi-temperature-humidity-pressure-sensor/) |
| A3 | Waterproof DS18B20 + 4.7 kΩ | DS18B20 probe | 1 | 9.95 | [pishop](https://www.pishop.ca/product/waterproof-ds18b20-digital-temperature-sensor-extras/) |
| A4 | Conductivity probe + comparator board | YL-69, PiShop SKU 32-1 | 1 | 4.95 | [pishop](https://www.pishop.ca/product/yl-69-soil-hygrometer-humidity-detection-module-soil-moisture-water-sensor-for-arduino/) |
| A5 | 12 V 2 A power supply, 5.5 × 2.1 mm | PiShop "for CM4" | 1 | 13.95 | [pishop](https://www.pishop.ca/product/12v-2a-power-supply-5-5x2-1mm-dc-jack-for-cm4/) |
| A6 | DC jack to screw terminal | Adafruit | 1 | 2.95 | [pishop](https://www.pishop.ca/product/female-dc-power-adapter-2-1mm-jack-to-screw-terminal-block/) |
| | **Subtotal** | | | **64.70** | shipping shown at checkout |

### B. Pololu.com, one order (ships from Las Vegas)

Prices verified on pololu.com on 2026-12-03, in **USD**. Stock counts are
not shown on the pages; the motor page says backorders are allowed. Pololu
ships orders received by 2 PM Pacific (3 PM Edmonton) the same business day.
UPS Worldwide Expedited is listed as "2 business days to Canada", FedEx
International Connect Plus as "3 business days" (neither guaranteed).
**Canadian GST and the courier's brokerage fee are charged on delivery**
and are not in Pololu's shipping price.

| # | Part | Pololu item | Qty | USD | Link |
|---|---|---|---:|---:|---|
| B1 | 47:1 Metal Gearmotor 25Dx67L mm MP 12V with 48 CPR Encoder | #4865 | 1 | 53.95 | [pololu](https://www.pololu.com/product/4865) |
| B2 | DRV8874 Single Brushed DC Motor Driver Carrier | #4035 | 1 | 11.94 | [pololu](https://www.pololu.com/product/4035) |
| B3 | Multi-Hub Wheel w/Inserts for 3mm and 4mm Shafts, 80×10mm, black, 2-pack | #3690 | 1 | 11.95 | [pololu](https://www.pololu.com/product/3690) |
| B4 | 25D mm Metal Gearmotor Bracket Pair | #2676 | 1 | 10.95 | [pololu](https://www.pololu.com/product/2676) |
| | **Subtotal** | | | **88.79 USD** | ≈ CAD 120–125 before shipping (exchange rate estimate) |

Canadian alternatives for the same items: RobotShop Canada lists the
DRV8874 #4035 at **$17.06, 10 in stock** (verified,
[link](https://ca.robotshop.com/products/pololu-drv8874-single-brushed-dc-motor-driver-carrier)),
and Pololu lists RobotShop as a Canadian distributor of #4865, #4035 and
#2676. Canada Robotix listed the #3690 wheel at $10.59 in stock earlier
today. If RobotShop has all four in stock at checkout, one Canadian order
avoids brokerage; prices for #4865, #3690 and #2676 there were not verified.

### C. Digi-Key Canada, one order (ships from Minnesota, CAD billing)

Part numbers and links are exact. **Prices are estimates;** confirm in cart.

| # | Part | Manufacturer part | Qty | CAD (est.) | Link |
|---|---|---|---:|---:|---|
| C1 | IR thermometer, 3 V, 35° FOV, gradient compensated, TO-39 | Melexis MLX90614ESF-BCC-000-TU | 1 | 25–35 | [digikey](https://www.digikey.ca/en/products/detail/melexis-technologies-nv/MLX90614ESF-BCC-000-TU/3641019) |
| C2 | Enclosed E-stop station: 40 mm push-lock turn-reset, 2 NC | IDEC FB1W-HW1B-V402R | 1 | 100–130 | [digikey](https://www.digikey.ca/en/products/detail/idec/FB1W-HW1B-V402R/19191810) |
| C3 | Optocoupler, 4-DIP | Sharp PC817X2NSZ9F | 2 | 1–2 | [digikey](https://www.digikey.ca/en/products/detail/sharp-socle-technology/PC817X2NSZ9F/7942022) |
| C4 | TVS diode 600 W, 13.6 V standoff, DO-15 | Vishay P6KE16A-E3/54 (HE3 variant listed) | 2 | 1–2 | [digikey](https://www.digikey.ca/en/products/detail/vishay-general-semiconductor-diodes-division/P6KE16AHE3-54/2145163) |
| C5 | In-line fuse holder, 5×20 mm | Littelfuse 01500274Z | 1 | 5–8 | [digikey](https://www.digikey.ca/en/products/detail/littelfuse-inc/01500274Z/29453) |
| C6 | Fuse 2 A time-lag 5×20 mm (any 218/219-series 2 A slow-blow) | Littelfuse 0218002.MXP | 2 | 2–4 | search "0218002.MXP" on digikey.ca |
| C7 | Electrolytic 100 µF 35 V radial | any 105 °C, e.g. Panasonic EEU-FR1V101 | 2 | 1–2 | search the part number on digikey.ca |
| C8 | Resistor kit or singles: 330 Ω ×3, 2.2 kΩ ×1, 10 kΩ ×5, 15 kΩ ×2, 4.7 kΩ ×1 (1/4 W) | any | 1 | 3–6 | |
| C9 | 1N4148 signal diode | any | 2 | 1 | |
| C10 | Ceramic capacitor 100 nF (MLX90614 decoupling) | any 50 V X7R, through hole | 2 | 1 | |
| | **Subtotal (estimate)** | | | **~140–190** | |

### D. Local in Edmonton (Home Depot, Rona, Lowe's, Princess Auto, Canada Computers)

| # | Part | Spec | Qty | CAD (est.) |
|---|---|---|---:|---:|
| D1 | Bench base | 18–19 mm (¾") plywood or MDF, about 60 × 30 cm | 1 | 10–15 |
| D2 | Road tile | Matte ceramic/porcelain floor tile, about 30 × 30 cm | 1 | 2–6 |
| D3 | Bracket to base | M3 × 16 mm pan-head machine screws, M3 nuts and washers, through 3.5 mm holes in the base (bracket slots take M3 or #4) | 4 + 4 | 3–5 |
| D4 | Standoffs for the Pi and breadboard | M2.5 nylon standoff kit (Pi 5), or self-adhesive feet | 1 kit | 8–12 |
| D5 | 12 V wire | 20 AWG stranded hookup wire, red and black, 3 m each | 2 | 8–12 |
| D6 | Lever connectors | Wago 221-412 (2-port) or 221-413 (3-port) | 5 | 5–8 |
| D7 | IR sensor bracket | 1" aluminium angle offcut or a 3D-printed clip, plus M3 screws | 1 | 3–5 |
| D8 | Breadboard + jumpers | Full-size breadboard, M-M and M-F jumpers | 1 | 10–15 (skip if owned) |
| D9 | LEDs | 5 mm green, amber, red | 3 | 1–3 |
| D10 | Ice-bath calibration | Insulated cup, crushed ice, distilled water | 1 | 0 (household) |
| | **Subtotal (estimate)** | | | **~50–80** |

### Already owned (not in the budget)

Raspberry Pi 5 (4 or 8 GB) with its 27 W USB-C supply, a 32 GB+ microSD
card, a USB micro-B cable for the Pico 2, and the laptop.

## 3. Cost

| Group | Cost |
|---|---|
| A. PiShop | 64.70 CAD verified + shipping |
| B. Pololu | 88.79 USD verified ≈ 120–125 CAD + shipping (est. 25–45) + GST and brokerage on delivery (est. 10–25) |
| C. Digi-Key | ~140–190 CAD estimate (E-stop station is ~110 of it) |
| D. Local | ~50–80 CAD estimate |
| **Total, recommended set** | **about 400–480 CAD before GST** |

This is **above the ~$100–200 budget**. The overage comes from three choices
the review asked for: an exact-model motor from the US (+~60 over PiShop's
$29.95 motor plus cross-border fees), an enclosed industrial E-stop (+~90
over a bare button), and the industrial IR sensor. The budget set below
keeps every safety and compatibility property and is about half the cost.

### Budget set (all Canadian sellers, about 230–290 CAD)

| Change | Saves | Trade-off |
|---|---|---|
| Motor: PiShop SKU 1165 "47:1 25Dx52L MP 12V with 48 CPR encoder", **29.95 verified, in stock** ([link](https://www.pishop.ca/product/471-metal-gearmotor-25dx52l-mm-mp-12v-with-48-cpr-encoder/)) | ~70 | PiShop does not show the Pololu item number; its listing gives 2.1 A stall, 160 rpm, 4 mm D-shaft extending 12.5 mm, 2248.86 counts/rev. Mechanically the same 25D gearbox face and shaft as #4865, and the 1.46 A driver limit covers either stall current. |
| Driver from RobotShop Canada (17.06 verified, 10 in stock), wheel #3690 from Canada Robotix (10.59), bracket #2676 from RobotShop or Canada Robotix | brokerage | Bracket was sold out at Canada Robotix earlier today. |
| E-stop: Omron A22E-M-01 (40 mm, 1 NC, twist release; [digikey](https://www.digikey.ca/en/products/detail/omron-automation-and-safety/A22E-M-01/456041)) in a 22 mm hole drilled in a small ABS box or a 1–6 mm aluminium plate on the base | ~60–80 | Needs one 22 mm hole (step drill). |

## 4. Compatibility matrix (whole system)

| Interface | Parts | Check | Status |
|---|---|---|---|
| Motor shaft → wheel | #4865 4 mm D-shaft, 12.5 mm long → #3690 4 mm D collet | Pololu: the collet fits "the 4mm D-shafts on our … 25D metal gearmotors"; needs ≥ 7.5 mm of shaft | OK (verified on Pololu pages) |
| Motor → bracket | #4865 → #2676 | Pololu: "specifically designed for the Pololu 25D mm metal gearmotors"; 4 M3 motor screws included | OK |
| Bracket → base | #2676 slots (M3/#4) → plywood | M3 screws + T-nuts, or #4 wood screws | OK |
| Motor stall vs driver | 1.8 A stall at 12 V (2.1 A budget motor) vs DRV8874 2.1 A continuous; limit set to ~1.46 A | VREF = 1.65 V (10 k added to GND), CS ≈ 1.13 V/A | OK, measured on the bench (`WIRING.md`) |
| Driver logic | DRV8874 logic 1.8–5.5 V ← Pico 3.3 V | | OK |
| Driver supply | 4.5–37 V ← 12 V; TVS clamp 22.5 V max | | OK |
| Encoder | Hall encoder needs ≥ 3.5 V → 5 V VBUS; outputs → 10 k/15 k divider → 3.0 V into GP10/11 | Bench check in `WIRING.md` | OK (verify on the bench) |
| Motor-power sense | 12 V → 2.2 kΩ → PC817 LED (~5 mA); transistor → GP20 (digital, pull-up) | GP20 is a digital-only pin and is read with `digitalRead` | OK |
| IR sensor | MLX90614ESF-BCC: VDD 2.6–3.6 V, SMBus ≤ 100 kHz, address 0x5A | Firmware env `pico2` (default), PEC checked | OK (firmware builds) |
| BME280 | Adafruit 2652, 3.3 V, address 0x77 | Same I2C bus, provides pull-ups | OK |
| DS18B20 | 3.3 V, 4.7 kΩ pull-up on GP22 | | OK |
| E-stop | IDEC HW 2 NC contacts, 10 A rated; motor path < 2 A | Wire the 2 NC in series for redundancy | OK |
| Fuse | 2 A time-lag vs ~1.5 A driver-limited peak, 20 AWG wire | | OK |
| Pi 5 ↔ Pico 2 | UART 3.3 V both sides, common ground | | OK |
| Pico 3.3 V budget | BME280 + MLX90614 + DS18B20 + DRV logic + LEDs ≈ 30–40 mA | < 300 mA | OK |
| QNX | Pi 5 QSTI exists (QNX Jan 2026 release); Pi 4 QSTI documented | Native build pending, see `docs/QNX.md` | Open |

## 5. Delivery to Edmonton (deadline Dec 15, 2026, noon MT)

| Seller | Ships from | Expected | Basis |
|---|---|---|---|
| Pololu | Las Vegas | 2–3 business days by UPS Expedited / FedEx Connect Plus, plus customs | Pololu ordering page (not guaranteed) |
| Digi-Key | Thief River Falls, MN | usually 2–4 business days by courier | estimate; Digi-Key's delivery page did not render for automated reading |
| PiShop | Ontario | 3–6 business days | estimate |
| RobotShop | Mirabel, QC | 3–6 business days | estimate |

Ordering on **Friday Dec 4** puts every option on track for **Wednesday
Dec 9–Friday Dec 11**, leaving the weekend of Dec 12–13 for integration.
The project plan assumes parts on the bench by Dec 10. Anything later moves
the hardware demo to the backup plan (simulation on QNX, with the real
Pico 2 and sensors if they have arrived).

## 6. IR sensor notes (why MLX90614ESF-BCC, and its limits)

* **Emissivity.** The sensor reports a blackbody-equivalent temperature
  (factory emissivity 1.0, left unchanged). Water ≈ 0.96, ice ≈ 0.97, glazed
  tile ≈ 0.9–0.94. With the surroundings warmer than the tile, the reading
  is too warm by about 1 °C at 0 °C under 20 °C room air, which would hide
  ice. The QNX core corrects it with the BME280 air temperature as the
  background (`ir_emissivity_correct`, unit-tested).
* **Wet surfaces.** A water film is opaque in the sensor's band, so the IR
  reads the film's top surface, which is what freezes first. Evaporating
  water reads slightly colder than the tile under it, which errs safe.
* **Thermal gradients.** The "CC" option compensates for gradients across
  the sensor can. Keep it on its bracket away from the motor and the Pi.
* **Calibration.** An ice-water slurry is exactly 0.0 °C. Dip the DS18B20 in
  it, and aim the IR at the slurry surface from the mounting height. The
  procedure in `docs/CALIBRATION.md` sets `ir_emissivity` from the
  measured error and records the residual offsets.
* **Field of view.** 35° gives a spot about 0.63 × the height: 5 cm at
  8 cm above the tile.

## 7. Order of purchase

1. Pololu order (B1–B4) or the RobotShop equivalent, early on Dec 4 to make
   the same-day ship cut-off (3 PM Edmonton).
2. Digi-Key order (C1–C10).
3. PiShop order (A1–A6).
4. Local items (D1–D10) while waiting.

The software runs today without any hardware: `sg-sim` stands in for the
Pico 2 and sensors, and the console labels that data SIMULATION.
