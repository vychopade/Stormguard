# StormGuard purchasing guide (revision 3: vehicle)

Everything for the target product: a small autonomous car running QNX 8.0
on a Raspberry Pi 5, plus a stationary Roadside Weather Unit (RWU) that
keeps water and ice away from the car. Architecture: `docs/VEHICLE.md`.

> **Approved by the owner on 2026-12-03 (recommended set). Nothing has been
> ordered by this project;** the owner places every order.
> Revisions 1 and 2 (single-wheel bench) are **superseded**.
>
> **How things are marked.** *verified* = read from the seller's live page
> on 2026-12-03 (stock counts from Pololu's "supply outlook" pages, updated
> that day or in the last six weeks). *estimate* = not read from a live
> page. Digi-Key pages do not show price or stock to automated readers:
> **check every Digi-Key line in the cart before paying.**

## 1. Design rules this list follows

* **Solderless.** Every part either ships with connectors fitted or uses
  screw terminals, lever connectors, jumper wires or a breadboard. The one
  tool beyond a screwdriver is a drill for the deck (a 22 mm spade bit for
  the E-stop, 3.5 mm for M3 screws).
* **Few sellers, fast to Edmonton.** One Pololu order carries the whole
  drivetrain from one warehouse with published stock. One Digi-Key order
  carries the electronics. PiShop carries the Picos and weather sensors.
  Everything else is local.
* **Retain what still fits.** The weather sensors, IR sensor, PC817 sense
  circuit, fuse, TVS and calibration method from revision 2 move to the
  RWU and the car unchanged. The 25D gearmotor, 80 mm wheel and bracket
  stay the same model, now ×2.

## 2. What changed from revision 2, and why

| Item | Rev 2 (bench) | Rev 3 (vehicle) | Reason |
|---|---|---|---|
| Motor driver | DRV8874 carrier #4035 (headers **not** soldered) | **Motoron M2T256 #5064, headers soldered** | Solderless; dual channel; its own command timeout is an independent watchdog layer; reports "no power" and VIN. It has no current sensing, so stall is detected from the encoders. |
| Motors, wheels | 1 × #4865, 1 wheel | **2 × #4865**, wheel 2-pack, bracket pair | Differential drive |
| Caster | — | **#955 3/4″ metal ball caster** | Third contact point |
| Motor supply | 12 V 2 A wall adapter | **8 × AA in two 4-AA holders with switches** (#1159) | The car moves. 9.6 V NiMH or 12 V alkaline. |
| Pi power | 27 W adapter | **USB-C power bank, 5 V 3 A** (local) | On the car |
| Line sensing | — | **3 × SparkFun SEN-11769** (QRE1113, analog, 3-pin header) | Listed by Digi-Key and in stock at SparkFun; analog, so the position is interpolated. The Cytron Maker Line (self-calibrating, 4–40 mm range) is better but "re-stocking" at RobotShop: add it only if it shows in stock at checkout. |
| Obstacle sensing | — | **Adafruit 3967 VL53L1X, STEMMA QT** + cable | Solderless. Pololu's VL53L1X carrier #3415 ships with loose headers. |
| E-stop | IDEC enclosed station (~$110) | **Omron A22E-M-01** 40 mm push-lock, turn-reset, 1 NC, mounted in the deck | Small enough for the car; screw terminals |
| Weather sensors | on the bench | on the **RWU** with its own Pico 2 | Water stays off the car |
| 12 V wall adapter, DC jack, DRV8874 | in list | **dropped** | Not needed |

## 3. Shopping list (recommended set)

### A. Pololu.com, one order (ships from Las Vegas)

Prices verified 2026-12-03, **USD**. Stock is Pololu's own published count.

| # | Part | Pololu item | Qty | USD each | In stock (as of) | Link |
|---|---|---|---:|---:|---|---|
| A1 | 47:1 Metal Gearmotor 25Dx67L mm MP 12V with 48 CPR Encoder | #4865 | 2 | 53.95 | 31 (Dec 3) | [pololu](https://www.pololu.com/product/4865) |
| A2 | 25D mm Metal Gearmotor Bracket Pair | #2676 | 1 | 10.95 | 535 (Oct 18) | [pololu](https://www.pololu.com/product/2676) |
| A3 | Multi-Hub Wheel w/Inserts for 3mm and 4mm Shafts, 80×10mm, Black, 2-Pack | #3690 | 1 | 11.95 | 181 (Oct 22) | [pololu](https://www.pololu.com/product/3690) |
| A4 | Ball Caster with 3/4″ Metal Ball | #955 | 1 | 4.49 | 274 (Dec 3) | [pololu](https://www.pololu.com/product/955) |
| A5 | Motoron M2T256 Dual I²C Motor Controller (Header Pins Soldered) | #5064 | 1 | 24.95 | 50 (Dec 3) | [pololu](https://www.pololu.com/product/5064) |
| A6 | 4-AA Battery Holder, Enclosed with Switch | #1159 | 2 | 4.34 | 1410 (Dec 3) | [pololu](https://www.pololu.com/product/1159) |
| | **Subtotal** | | | **168.92 USD** | | ≈ 230–240 CAD (rate estimate) |

Pololu ships orders received by 2 PM Pacific (3 PM Edmonton) the same
business day; UPS Worldwide Expedited is listed at 2 business days to
Canada (not guaranteed). **GST and the courier's brokerage fee are
charged on delivery.**

**Budget swap for A1 (saves about 90 CAD):** 2 × PiShop SKU 1165 "47:1
25Dx52L MP 12V with 48 CPR encoder", CAD 29.95 each, flagged in stock
([link](https://www.pishop.ca/product/471-metal-gearmotor-25dx52l-mm-mp-12v-with-48-cpr-encoder/)).
Same ratio, encoder and 4 mm shaft, so A2–A3 still fit. Its stall current
at 12 V (2.1 A) exceeds the Motoron's 1.8 A continuous rating; on 9.6 V
NiMH it is about 1.7 A, and the firmware cuts a stall within 0.5 s.

### B. Digi-Key Canada, one order (CAD billing)

Part numbers are exact. **Prices are estimates; confirm in the cart.**
On Digi-Key, the "In stock" quantity is what ships; "Manufacturer standard
lead time" applies only to quantities beyond stock. Check the estimated
delivery date at checkout (target: before Dec 10).

**Fallback if B1 is genuinely out of stock:** Pololu #3415 VL53L1X carrier,
22.95 USD, 172 in stock on Pololu's supply outlook (3 Dec 2026). Add it to
order A. Same sensor and the same driver library the firmware already uses,
so no code change, but its 7 header pins come **loose** (7 solder joints),
and B2 is then not needed.

| # | Part | Manufacturer part | Qty | CAD (est.) | Link |
|---|---|---|---:|---:|---|
| B1 | VL53L1X ToF breakout, STEMMA QT | Adafruit 3967 | 1 | 22–26 | [digikey](https://www.digikey.ca/en/products/detail/adafruit-industries-llc/3967/17039169) |
| B2 | STEMMA QT (JST SH 4-pin) to male header cable, 150 mm | Adafruit 4209 | 1 | 1–2 | search "4209 Adafruit" on digikey.ca |
| B3 | Line sensor, QRE1113 analog, 3-pin header | SparkFun SEN-11769 | 3 | 5–7 each | [digikey](https://www.digikey.com/en/products/detail/sparkfun-electronics/11769/5768367) |
| B4 | E-stop 40 mm mushroom, push-lock turn-reset, 1 NC, 22 mm mount | Omron A22E-M-01 | 1 | 35–50 | [digikey](https://www.digikey.ca/en/products/detail/omron-automation-and-safety/A22E-M-01/456041) |
| B5 | IR thermometer 3 V, 35°, gradient compensated (RWU) | Melexis MLX90614ESF-BCC-000-TU | 1 | 25–35 | [digikey](https://www.digikey.ca/en/products/detail/melexis-technologies-nv/MLX90614ESF-BCC-000-TU/3641019) |
| B6 | Optocoupler, 4-DIP | Sharp PC817X2NSZ9F | 2 | 1–2 | [digikey](https://www.digikey.ca/en/products/detail/sharp-socle-technology/PC817X2NSZ9F/7942022) |
| B7 | TVS 600 W, 13.6 V standoff | Vishay P6KE16A (E3 or HE3) | 2 | 1–2 | [digikey](https://www.digikey.ca/en/products/detail/vishay-general-semiconductor-diodes-division/P6KE16AHE3-54/2145163) |
| B8 | In-line fuse holder, 5×20 mm, with leads | Littelfuse 01500274Z | 1 | 5–8 | [digikey](https://www.digikey.ca/en/products/detail/littelfuse-inc/01500274Z/29453) |
| B9 | Fuse 3 A time-lag 5×20 mm | Littelfuse 0218003.MXP | 2 | 2–4 | search "0218003.MXP" |
| B10 | Electrolytic 100 µF 35 V radial | e.g. Panasonic EEU-FR1V101 | 2 | 1–2 | |
| B11 | Resistors 1/4 W: 2.2 kΩ ×1, 10 kΩ ×5, 15 kΩ ×4, 330 Ω ×6, 4.7 kΩ ×3 | any | — | 3–6 | |
| B12 | 1N4148, 100 nF ceramic | any | 2 + 2 | 2 | |
| | **Subtotal (estimate)** | | | **~120–160** | |

### C. PiShop.ca, one order (Canadian)

Prices read on PiShop product pages on 2026-12-03. PiShop blocks automated
stock reading, so stock is each page's "in stock" flag at that time.

| # | Part | Maker / model | Qty | CAD each | Link |
|---|---|---|---:|---:|---|
| C1 | Raspberry Pi Pico 2 **with header** (car + RWU) | Raspberry Pi RP2350 | 2 | 8.95 | [pishop](https://www.pishop.ca/product/raspberry-pi-pico-2-with-header/) |
| C2 | BME280 breakout | Adafruit 2652 | 1 | 23.95 | [pishop](https://www.pishop.ca/product/adafruit-bme280-i2c-or-spi-temperature-humidity-pressure-sensor/) |
| C3 | Waterproof DS18B20 + 4.7 kΩ | DS18B20 probe | 1 | 9.95 | [pishop](https://www.pishop.ca/product/waterproof-ds18b20-digital-temperature-sensor-extras/) |
| C4 | Conductivity probe + comparator board | YL-69 | 1 | 4.95 | [pishop](https://www.pishop.ca/product/yl-69-soil-hygrometer-humidity-detection-module-soil-moisture-water-sensor-for-arduino/) |
| | **Subtotal** | | | **56.75** | + shipping |

### D. Local in Edmonton (Home Depot, Canadian Tire, Canada Computers, Best Buy)

| # | Part | Spec | Qty | CAD (est.) |
|---|---|---|---:|---:|
| D1 | Car deck | 6 mm (¼″) plywood or hardboard, cut to about 22 × 16 cm | 1 | 5–10 |
| D2 | Hardware | M3 × 10 and × 16 mm screws, nuts, washers; M3 nylon standoffs 10–20 mm (caster shims, Pi mount) | 1 set | 10–15 |
| D3 | Drill bits | 22 mm (⅞″) spade bit for the E-stop; 3.5 mm for M3 | 1 + 1 | 8–12 |
| D4 | Batteries | 8 × AA NiMH (e.g. Eneloop) and a charger, or 8 × AA alkaline | 8 | 15–35 |
| D5 | Pi power bank | USB-C, **5 V 3 A** output, ≥ 10 000 mAh, under ~250 g | 1 | 30–45 |
| D6 | USB-C cable (bank → Pi 5), short, 3 A rated | | 1 | 8–12 |
| D7 | Lever connectors | Wago 221-412 / 221-413 | 6 | 6–10 |
| D8 | Breadboards + jumpers | 2 × half-size; M-M, M-F, F-F jumper kit | 1 set | 12–18 (skip if owned) |
| D9 | LEDs | 5 mm green, amber, red (car lamps) | 3 | 1–3 |
| D10 | Mounting | Double-sided foam tape, zip ties | 1 | 5–8 |
| D11 | Track | 19 mm black vinyl electrical tape on a light floor, or 2–3 white poster boards | 1 | 5–15 |
| D12 | Test stand | Two wood blocks ≥ 5 cm tall (wheels clear of the table) | 2 | 0–5 |
| D13 | RWU base | Matte ceramic floor tile ~30 × 30 cm; small board for the sensors | 1 | 5–10 |
| D14 | Ice-bath calibration | Insulated cup, crushed ice, distilled water | 1 | 0 |
| | **Subtotal (estimate)** | | | **~110–200** |

### Already owned (not in the budget)

Raspberry Pi 5 with a microSD card (≥ 32 GB), 2 × USB micro-B cables for
the Picos, a laptop, a screwdriver and a drill.

## 4. Cost

| Group | Cost |
|---|---|
| A. Pololu | 168.92 USD verified ≈ 230–240 CAD + shipping (est. 25–45) + GST and brokerage (est. 15–30) |
| B. Digi-Key | ~120–160 CAD estimate |
| C. PiShop | 56.75 CAD verified + shipping |
| D. Local | ~110–200 CAD estimate (batteries and power bank are most of it) |
| **Total, recommended set** | **about 560–700 CAD before GST** |
| Budget set (PiShop motors, alkaline AA, power bank already owned) | about 420–500 CAD |

This is well above the original ~$100–200 budget. A moving car needs two
drivetrains, a second microcontroller and batteries; the RWU reuses the
revision-2 sensors. Every line is needed for a listed capability.

## 5. Compatibility matrix

| Interface | Parts | Check | Status |
|---|---|---|---|
| Shaft → wheel | #4865 4 mm D-shaft → #3690 4 mm D collet | Pololu states the collet fits its 25D shafts | OK (Pololu pages) |
| Motor → bracket → deck | #4865 → #2676 (M3 motor screws included) → 6 mm deck, M3 screws | | OK |
| Caster height | Axle ≈ 40 mm above the floor; #955 is 0.82″ (20.8 mm) without spacers, about 1.1″ with its spacers | Shim with M3 standoffs so the deck is level or slightly nose-down | **Measure at assembly** |
| Motors → Motoron | Stall 1.8 A @ 12 V (≈ 1.44 A @ 9.6 V) vs 1.8 A continuous, 6.4 A peak < 1 s | Firmware stall cut-off 0.5 s; fuse 3 A | OK |
| Motoron supply | 4.5–48 V, reverse protected to −40 V ← 9.6–12.8 V | TVS standoff 13.6 V is above fresh alkaline 12.8 V | OK |
| Motoron logic | VDD 3.0–5.5 V ← Pico 3V3; I2C up to 400 kHz, address 16 | Bus run at 100 kHz | OK |
| Motoron connectors | 0.1″ headers (soldered on #5064) | Motor and VIN via short F-F / M-F jumpers, **not** breadboard contacts | OK; confirm the header layout on arrival |
| Encoders (×2) | Hall, ≥ 3.5 V → 5 V VBUS; outputs → 10 k/15 k divider → 3.0 V | Bench check in `WIRING.md` | OK |
| Line sensors | QRE1113 analog, powered from **3.3 V** so the output never exceeds the ADC range | Mount ~3 mm above the floor (SparkFun's optimum) | OK; **verify contrast on the real tape** |
| ToF | Adafruit 3967: 0x29, STEMMA QT | Shares I2C0 with the Motoron (0x10) | OK |
| E-stop | A22E-M-01, 1 NC, 22 mm hole, screw terminals | In series with the battery line, after the fuse | OK |
| Power sense | Battery after the E-stop → 2.2 kΩ → PC817 → GP20 | ≈ 3.5 mA at 9.6 V, enough at CTR ≥ 50 % | OK |
| Pi 5 power | 5 V 3 A power bank | The Pi 5 limits its USB ports to 600 mA without a 5 A supply; the Pico needs < 50 mA | OK |
| Pi ↔ Pico | UART 3.3 V both sides, common ground | | OK |
| RWU | Pico 2 #2 over USB to the laptop; firmware env `rwu` | Same sensor wiring as revision 2 | OK |
| QNX | Pi 5 QSTI image (QNX Jan 2026 release) | Native build and Wi-Fi bring-up pending (`docs/QNX.md`) | **Open** |

## 6. Delivery to Edmonton (deadline Dec 15, 2026, noon MT)

| Seller | Ships from | Expected | Basis |
|---|---|---|---|
| Pololu | Las Vegas | 2–3 business days, plus customs | Pololu shipping page (not guaranteed) |
| Digi-Key | Thief River Falls, MN | usually 2–4 business days | estimate |
| PiShop | Canada | 3–6 business days | estimate |

Ordering on **Friday Dec 4** before 3 PM puts all three on track for
**Dec 8–10**. Local items can be bought over the weekend. The plan assumes
parts on the bench by Dec 10.

## 7. Order of purchase

1. Pololu (A1–A6), Dec 4 before 3 PM Edmonton time.
2. Digi-Key (B1–B12). If the Cytron Maker Line shows **in stock** at
   [RobotShop](https://ca.robotshop.com/products/cytron-maker-line-line-sensor)
   ("re-stocking" on Dec 3), add it there and keep B3 as the fallback.
3. PiShop (C1–C4).
4. Local items (D1–D14).

The software runs today without hardware: `sg-sim` stands in for both
Picos, and the console labels that data SIMULATION.
