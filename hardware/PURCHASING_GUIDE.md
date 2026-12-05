# StormGuard purchasing guide (revision 4 final: affordable vehicle)

The same moving, weather-adaptive autonomous car as revision 3, rebuilt on
an affordable two-deck TT-motor robot chassis. Architecture:
`docs/VEHICLE.md`. Wiring: `docs/hardware/WIRING_GUIDE.md`. Assembly and bring-up:
`docs/hardware/BUILD_GUIDE.md`.

> **Status: final list, approved for ordering by the owner on
> 2026-12-04.** Revision 4 was approved in principle on 2026-12-04; this
> version resolves the owner's final hardware issues (§1). It replaces the
> revision-3 list, which must **not** be ordered. Nothing has been ordered
> by this project; the owner places every order.
>
> **How things are marked.** *read* = taken from the seller's live page on
> 2026-12-04 (or 2026-12-03 where stated). *estimate* = not readable by an
> automated reader (Digi-Key and Amazon hide price and stock from it;
> Pololu shows price but not the stock count). **No delivery date in this
> guide is confirmed: only the checkout shows it.** Check price, stock and
> the delivery date in each cart before paying. On Digi-Key, "In stock" is
> what ships; "manufacturer lead time" only applies beyond that stock.

## 0. As ordered (owner, 2026-12-04): this section wins over the rest

Pololu is dropped (shipping cost), so there is **no Motoron**: the driver
is an **L298N** and the car firmware's default build (`car`) drives it.
RobotShop's L298N and 3/4" caster are backordered, and the owner prefers
**Amazon.ca**, so the plan is now three sites: Digi-Key, PiShop and
Amazon.ca.

| Site | Items |
|---|---|
| **Digi-Key** | FIT0450 ×2, Adafruit 3967 (VL53L1X), Adafruit 4209 ×2, Omron A22E-M-01, Omron A22NZ-A-B101Y box, PC817 ×2, P6KE12A ×2, fuse holder 01500274Z(XU) ×1, 100 µF 35 V ×2, 1N4148 (through-hole) ×2, SparkFun 10969 resistor kit (has 1 kΩ, 10 kΩ for the 2 L298N enable pull-downs, 3.3 kΩ + 4.7 kΩ for the 4 encoder dividers, 330 Ω; it has **no 15 kΩ**, so the dividers use 3.3 k/4.7 k) |
| **PiShop** | Pico 2 with header ×2, BME280, DS18B20, YL-69, Raspberry Pi 5 1 GB starter kit (and the Active Cooler if the kit has no cooler) |
| **Amazon.ca** | DUTTY TCRT5000 10-pack (AO/DO/GND/VCC, 3.3–5 V; replaces Mouser's DFR0022); SazkJere 4 TT motors + 4 × 65 mm wheels + 1 L298N (wheels on the FIT0450, its L298N is the car driver, TT motors are spares); QTEATAK AA holder 8-pack (two 3×AA in series = 6×AA, no switch: the E-stop is the motor off switch); ELEGOO EL-CK-003 kit (830-point breadboard, jumpers, LEDs); BOJACK T3AL250V 5 × 20 mm 3 A slow-blow fuse 20-pack (checked: time-lag, correct); Pawfly 640-piece M3 nylon standoff kit (with screws and nuts; stack M-F standoffs to reach 40–50 mm for the upper plate). The second breadboard (RWU) and the female-to-male jumpers come from the owner's university. The BOJACK L298N 4-pack and the YonPhsy chassis were dropped: the chassis is home-made (`BUILD_GUIDE.md` §3). |

**What to check on each Amazon.ca listing** (Amazon pages cannot be read
from the development container, so none of these listings has been
checked by this project):

* **Chassis:** two acrylic decks, about 200 × 140 mm or larger, kit with
  two TT motors, two 65 mm wheels and a front caster (ball or swivel). The
  FIT0450 is DFRobot's "TT Motor with Encoder", so it should take the TT
  motor brackets and wheels; check the photos for the TT mounting
  brackets. Keep the kit's TT motors as spares. Measure the track width and
  wheel diameter after assembly (`VehicleConfig`).
* **Line sensors:** single-channel TCRT5000 boards with **four pins: VCC,
  GND, DO, AO**. Three-pin "digital output only" boards (e.g. KY-033) do not
  work: the steering needs the analog value. Power them from **3V3**, never
  5 V, so AO stays inside the Pico ADC range. A 5- or 10-pack leaves spares.
* **L298N:** the common red/green module with the 5 V regulator jumper
  and ENA/ENB jumpers (they are removed in `BUILD_GUIDE.md` §3).
* **Caster** (only if the chassis has none): a metal ball caster whose
  total height can be shimmed with M3 standoffs to the axle height
  (about 33 mm axle height with 66 mm wheels, estimate).

**Local (Home Depot / Canadian Tire / anywhere):**

* 1.5 inch swivel caster (the lower plate sits roughly 40–45 mm above the
  floor, estimate; a 1 inch caster needs spacers) and its screws
* Two plates, 3–6 mm plywood or acrylic, about 250 × 150 mm (ask the store
  to cut them)
* **4 small steel corner braces** (L brackets) for the motors, 4 × M3 × 30 mm
  screws + nuts, a few M3 × 10 mm screws, nuts and washers
* **Hook-up wire**, 20–22 AWG stranded, about 1 m red and 1 m black (battery,
  fuse, E-stop, Wagos and L298N screw terminals; Dupont jumpers do not hold
  in Wagos or screw terminals)
* **Wago 221**: 2 × 221-415 (5-way, for VBAT_SW and GND_M) and 4 × 221-413
  (GND_M second half, battery series join, battery + to fuse, spare), or a
  221 assortment pack
* 6 × AA NiMH + charger
* USB-C power bank, 5 V 3 A, and a 3 A USB-C cable
* 2 micro-USB **data** cables (Pico to Pi, Pico to laptop); a USB-C adapter
  if the laptop has only USB-C
* Thermal paste (small tube), foam tape, zip ties, 25 mm matte black gaffer
  tape, white poster board, ~30 × 30 cm matte tile, two wood blocks ≥ 5 cm
  (test stand), a cardboard box (obstacle)
* Tools if not owned: multimeter, drill with 3 and 4 mm bits, small
  screwdrivers, wire stripper

**Check on arrival:** the Pi starter kit includes a microSD card (the QNX
image goes on it; the laptop needs a microSD reader); if the kit's case
has a fan, skip the Active Cooler (they do not fit together); the
FIT0450 cables' far ends.

**Pi 5 1 GB:** the QNX 8.0 image for the Pi 5 has not been tried on the
1 GB model by this project. StormGuard's processes are small (estimate:
well under 100 MB), so memory is unlikely to be the limit; confirm the
image boots on it first.

Sections 1–7 below were written when the Motoron was the plan; where they
disagree with this section, this section is right. The guides in `docs/hardware/` are written for the
L298N, the TCRT5000 sensors and the home-made two-plate chassis.

## 1. The owner's final issues, resolved (planning record; the driver and line-sensor rows are superseded by §0)

| Issue | Resolution | Evidence |
|---|---|---|
| Replace the L298N with an affordable, solderless driver that has hardware current limiting | **Not available.** The affordable solderless drivers we checked (L298N, TC1508A, DRV8871 boards, Motoron M1T/M2T) have no current limiting; Pololu lists current limiting only on the Motoron M2S/M2H (14–20 A, 6.5 V minimum, US$59.95+). *Superseded by §0: the car uses the **L298N** (env `car`).* At the time, the Pololu Motoron M2T256 #5064 was chosen: header pins soldered, 1.8 A continuous / 6.4 A peak (< 1 s) per channel, 4.5–48 V, measures its own VIN. Current is limited in layers instead: firmware caps the average motor voltage at 6 V from the measured VIN, McuSafety cuts a stalled wheel after 0.5 s, and a 3 A time-lag fuse backs both up. | Pololu product and specs pages, read 2026-12-04: "Current limiting –", "Motor power supply (VIN) voltage measurement" |
| Independent watchdog: pull-downs do not stop a Pico that hangs with PWM running | *Superseded by §0:* with the L298N, the RP2350 hardware watchdog (250 ms) resets a hung Pico, its pins float and the 10 kΩ enable pull-downs stop the motors; the E-stop cuts battery power. Original plan: **the Motoron's own command timeout.** Firmware sets it to 250 ms with a coast response. It runs on the Motoron, so a hung Pico (pins driven or not) cannot keep the motors on. The RP2350 hardware watchdog (500 ms) and the E-stop in the battery line stay. A USB bench command (`H`) freezes the Pico to prove it (AC-4). The L298N is kept only as a fallback build (`car_l298n`), with this limitation written down. | Pololu: "Command timeout feature stops motors if the Motoron stops receiving commands" |
| Chassis dimensions, payload, mounting space | **Hiwonder 4WD aluminium chassis (RobotShop), 180 × 140 × 89 mm, with an extension bracket on four 32 mm pillars as the second level.** The X2 Robotics two-deck kit (26 × 15 cm) became unavailable on 2026-12-04. The Hiwonder kit uses 1:120 TT motors like the FIT0450 (check the mounting holes match). Two FIT0450 drive the rear wheels; the front motors are left out and a ball caster carries the nose. The main plate (~250 cm², estimate) is tight for ~240 cm² of parts; the extension bracket takes the Pi or the breadboard. If it is still too tight, add a plywood or acrylic top plate on longer M3/M4 standoffs (local). | RobotShop page read 2026-12-04: 39.88, "In stock (147 units)" |
| Line sensors: pre-soldered and reliable at the chosen voltage | *Superseded by §0: three DUTTY TCRT5000 boards (Amazon.ca), AO output, powered from 3.3 V.* Original plan: **DFRobot DFR0022 Gravity analog grayscale sensor ×3.** Connector already fitted (no header to solder), cable included, supply documented as **3.3–5 V**, run at 3.3 V so the output cannot exceed the ADC range. 22 × 30 mm, so they sit 24 mm apart and the track uses 25 mm tape. Firmware calibration handles either output polarity. Not documented: sensing height and the far end of the included cable (§4). The SparkFun QRE1113 boards are dropped: their headers may need soldering. | DFRobot wiki and product page, read 2026-12-04: "Supply Voltage 3.3V to 5V", "Analog cable x1", US$2.60, "In Stock" |
| Secure E-stop mounting | **Omron A22E-M-01 in an Omron one-hole yellow control box (A22NZ-A-B101Y), screwed to the top deck.** The box is listed in Omron's A22E family line-up, "For 22.3-mm panel hole diameter"; it does not take two-contact blocks, and the A22E-M-01 has one NC contact. | Omron line-up page, read 2026-12-04 |
| STEMMA QT cables, breadboards, connectors, mounting | Listed item by item in §2 (B, D) | |
| Battery current, Pi power and cooling | 6 × AA **NiMH** (not alkaline); Pi 5 on a 5 V 3 A USB-C bank; **Raspberry Pi Active Cooler**. Figures in §4. | PiShop, read 2026-12-04: Active Cooler 7.15 CAD, "IN STOCK" |
| Final stock, prices, delivery dates | Read where the seller shows them (§2). Digi-Key price and stock, the Pololu stock count and all delivery dates could not be read automatically and must be confirmed at checkout. | |

## 2. Shopping list

### A. Pololu (Las Vegas, USA): one order

| # | Part | Qty | Price | Availability | Link |
|---|---|---:|---:|---|---|
| A1 | Motoron M2T256 Dual I²C Motor Controller (Header Pins Soldered), #5064 | 1 | US$24.95 (read) | "Active and Preferred", "backorders allowed"; stock count not shown: **confirm it is in stock in the cart** | [pololu](https://www.pololu.com/product/5064) |
| A2 | Pololu ball caster with 3/4″ plastic ball, #954 (rides under the nose; shim with M3 standoffs): **buy at RobotShop with the chassis** | 1 | 7.28 (read, sale) | "Only 2 units left" (RobotShop, read 2026-12-04) | [robotshop](https://ca.robotshop.com/products/pololu-ball-caster-3-4-in-plastic-ball) |
| | **Subtotal** | | **~US$29 ≈ 40 CAD** | | + shipping and any brokerage (estimate 15–40 CAD) |

**Update 2026-12-04:** Pololu's own shipping was too expensive for the owner. The caster moves to RobotShop. The Motoron's only Canadian listing is the Digi-Key Marketplace (ships from Pololu, USA; set the currency to USD to see it). If its shipping is also too high, order the L298N (E1) instead and flash `car_l298n`.

Pololu is the one cross-border order. Choose an expedited option at
checkout and check its date. If the date lands after **Dec 10**, also order
the BC Robotics L298N (E1) so the car can run on the fallback build.

### B. Digi-Key Canada: one order

**Prices are estimates; confirm stock and price in the cart.**

| # | Part | Manufacturer part | Qty | CAD (est.) | Link |
|---|---|---|---:|---:|---|
| B1 | TT gearmotor with quadrature Hall encoder, 6 V, 160 rpm, 120:1, motor and encoder cables included | DFRobot FIT0450 | 2 | 10–14 each | [digikey](https://www.digikey.com/en/products/detail/dfrobot/FIT0450/7597205) |
| B2 | Gravity analog grayscale (line) sensor: **order from Mouser, not Digi-Key** (Digi-Key showed 1 in stock and 2 on backorder to 2027-02-04 in the owner's cart, 2026-12-04) | DFRobot DFR0022 | 3 | 3.74 each at Mouser (read) | [mouser.ca](https://www.mouser.ca/c/sensors/sensor-development-tools/optical-sensor-development-tools/?m=DFRobot), Mouser 426-DFR0022, 41 in stock (read 2026-12-04) |
| B3 | VL53L1X ToF breakout, STEMMA QT | Adafruit 3967 | 1 | 22–26 | [digikey](https://www.digikey.ca/en/products/detail/adafruit-industries-llc/3967/17039169) |
| B4 | STEMMA QT to male header cable, 150 mm (ToF to breadboard; one spare) | Adafruit 4209 | 2 | 1–2 each | search "4209 Adafruit" |
| B5 | E-stop, 40 mm, push-lock turn-reset, 1 NC | Omron A22E-M-01 | 1 | 103.35 (owner's cart, 2026-12-04) | [digikey](https://www.digikey.ca/en/products/detail/omron-automation-and-safety/A22E-M-01/456041) |
| B6 | One-hole control box for the A22E, yellow, 22.3 mm hole | Omron A22NZ-A-B101Y | 1 | 20–40 | search "A22NZ-A-B101Y". If Digi-Key does not stock it, search "A22Z-B101Y" and check that the datasheet lists the A22E. |
| B7 | Optocoupler, 4-DIP | Sharp PC817X2NSZ9F | 2 | 1–2 each | [digikey](https://www.digikey.ca/en/products/detail/sharp-socle-technology/PC817X2NSZ9F/7942022) |
| B8 | TVS 600 W, 10.2 V standoff | Vishay P6KE12A | 2 | 1–2 each | search "P6KE12A" |
| B9 | In-line fuse holder, 5 × 20 mm, with leads (one only) | Littelfuse 01500274Z(XU) | 1 | 5–8 | [digikey](https://www.digikey.ca/en/products/detail/littelfuse-inc/01500274Z/29453) |
| B11 | Electrolytic capacitor, 100 µF 35 V radial | e.g. Panasonic EEU-FR1V101 | 2 | 1–2 each | |
| B12 | Resistors ¼ W: 1 kΩ ×1, 4.7 kΩ ×3, 10 kΩ ×4, 15 kΩ ×4, 330 Ω ×3 (or one assortment kit) | any | — | 3–10 | |
| B13 | Diode 1N4148, through-hole DO-35 (not the 1N4148UBCA surface-mount array) | e.g. Vishay 1N4148-TAP | 2 | 1 | |
| | **Subtotal (estimate)** | | | **~130–190** | |

### C. PiShop.ca: one order

| # | Part | Qty | CAD each | Availability | Link |
|---|---|---:|---:|---|---|
| C1 | Raspberry Pi Pico 2 **with header** (car + RWU) | 2 | 8.95 | in stock (read Dec 3) | [pishop](https://www.pishop.ca/product/raspberry-pi-pico-2-with-header/) |
| C2 | Adafruit BME280 (RWU air) | 1 | 23.95 | in stock (read Dec 3) | [pishop](https://www.pishop.ca/product/adafruit-bme280-i2c-or-spi-temperature-humidity-pressure-sensor/) |
| C3 | Waterproof DS18B20 + 4.7 kΩ (RWU surface) | 1 | 9.95 | in stock (read Dec 3) | [pishop](https://www.pishop.ca/product/waterproof-ds18b20-digital-temperature-sensor-extras/) |
| C4 | YL-69 conductivity probe + board (RWU water) | 1 | 4.95 | in stock (read Dec 3) | [pishop](https://www.pishop.ca/product/yl-69-soil-hygrometer-humidity-detection-module-soil-moisture-water-sensor-for-arduino/) |
| C5 | Raspberry Pi Active Cooler (Pi 5) | 1 | 7.15 | "IN STOCK" (read Dec 4) | search "Active Cooler" on pishop.ca |
| | **Subtotal** | | **63.90** | | + shipping (estimate 10–15) |

### D. Chassis: RobotShop (X2 Robotics kit unavailable 2026-12-04)

| # | Part | Qty | CAD | Availability | Link |
|---|---|---:|---:|---|---|
| D1 | **Hiwonder 4WD Chassis Car Kit, aluminium frame, TT motors** (replaces the X2 kit, unavailable 2026-12-04): 180 × 140 × 89 mm, extension bracket and 4 × M4 × 32 mm pillars (a raised second level), 4 TT motors 1:120, 4 wheels | 1 | 39.88 (sale, read; currency symbol only) | "In stock (147 units), ready to be shipped" (RobotShop, read 2026-12-04) | [robotshop](https://ca.robotshop.com/products/hiwonder-hiwonder-4wd-chassis-car-kit-w-aluminum-alloy-frame-tt-motor) |
| | **Subtotal** | | **25.19** | | + shipping (estimate 10–15) |

The kit's TT motors are not used for driving (no encoders); keep two as
spares.

### E. BC Robotics (optional backup)

| # | Part | Qty | CAD | Availability | Link |
|---|---|---:|---:|---|---|
| E1 | L298N Motor Driver Board, screw terminals (fallback driver, env `car_l298n`) | 1 | 7.00 | "In Stock" (read Dec 4) | [bc-robotics](https://bc-robotics.com/shop/l298n-motor-driver-board/) |

Order E1 only if the Pololu checkout cannot promise delivery by about
Dec 10. With the L298N, a hung Pico is stopped by the RP2350 watchdog
(500 ms) or the E-stop, not by the driver.

### F. Local in Edmonton (Canadian Tire, Canada Computers, Best Buy, Home Depot) or Amazon.ca

| # | Part | Spec | Qty | CAD (est.) |
|---|---|---|---:|---:|
| F1 | Battery holder | 6 × AA with switch and wire leads | 1 | 5–10 |
| F2 | Batteries | 6 × AA **NiMH** (2000 mAh+) and a charger. Not alkaline. | 6 | 20–35 |
| F3 | Pi power bank | USB-C output **5 V 3 A**, ≥ 10 000 mAh, ≤ ~250 g (skip if owned) | 1 | 30–45 |
| F4 | USB-C cable, short, 3 A | | 1 | 8–12 |
| F5 | Lever connectors | Wago 221-413 (3-way) | 6 | 6–10 |
| F6 | Breadboards | half-size (400 tie), one for the car, one for the RWU | 2 | 8–14 |
| F7 | Jumper wires | 20 cm, M-M, M-F and F-F (one mixed kit) | 1 kit | 6–12 |
| F8 | LEDs | 5 mm green, amber, red | 3 | 1–3 |
| F9 | Standoffs and screws | M3 nylon standoff kit (6–25 mm) with screws and nuts; M2.5 × 10 mm standoffs for the Pi | 1 set | 10–18 |
| F10 | Fixing | double-sided foam tape, small zip ties | 1 each | 6–10 |
| F11 | Track | **25 mm (1″) matte black gaffer tape**, white poster boards or a light matte floor | 1 roll | 10–18 |
| F12 | RWU base | Matte ceramic floor tile ~30 × 30 cm | 1 | 5–10 |
| F13 | Fuse, 3 A time-lag (slow-blow), 5 × 20 mm, for the B9 holder. Not found on Digi-Key in the owner's cart; buy locally. | T3A or T3.15A 250 V, e.g. Bussmann GMD-3A | 2–3 | 3–8 |

### Already owned (not in the budget)

Raspberry Pi 5 with a microSD card, 2 × USB micro-B cables for the
Picos, a laptop, a small screwdriver, a wire stripper and a multimeter
(needed to check the FIT0450 pinout before connecting; ~25 CAD if not
owned). A hand drill with a 4 mm bit is only needed if the E-stop box or
caster holes do not line up with the deck's slots.

## 3. Cost

| Group | Cost |
|---|---|
| A. Pololu | ~40 CAD + shipping and brokerage, estimate 15–40 |
| B. Digi-Key | ~130–190 CAD (estimate) |
| C. PiShop | 63.90 CAD (read) + shipping, estimate 10–15 |
| D. RobotShop chassis | 39.88 (read) + shipping, estimate 10–20 |
| E. BC Robotics (optional) | 7.00 CAD + shipping, estimate 10–15 |
| F. Local | ~115–195 CAD (estimate); ~70–125 if the power bank, breadboards and jumpers are owned |
| **Total** | **about 410–575 CAD before tax**; **about 365–505** with the power bank, breadboards and jumpers already owned |
| Earlier revision-4 draft | about 290–410 CAD |
| Revision 3 | about 560–700 CAD |

This is above the 180–300 CAD target. The issues added about 90–130 CAD:
the Motoron and caster with cross-border shipping (~55–80), the E-stop
box (~20–40) and the Pi cooler (7). The biggest items stay because they
carry safety: the Omron E-stop (35–50) and the Motoron (the independent
watchdog). Ways to save, each with a cost:

* Skip the E-stop box (20–40) and clamp the A22E in a 22 mm hole in a
  small aluminium bracket: less secure, not recommended.
* Use the L298N fallback instead of the Motoron (saves ~50–75 including
  shipping): loses the driver-side hang watchdog the owner asked for.

## 4. Engineering checks

### Mass and payload (estimates; no seller publishes a payload figure)

| Item | Mass (estimate) |
|---|---:|
| Hiwonder chassis: aluminium frame, bracket, pillars, 2 wheels, screws (front motors left out); kit 0.47 kg with 4 motors (RobotShop) | ~400 g |
| 2 × FIT0450 | ~100 g |
| Power bank 10 000 mAh | 180–250 g |
| 6 × AA NiMH + holder | ~190 g |
| Pi 5 + Active Cooler | ~70 g |
| E-stop + box | 100–150 g |
| Pico, L298N, breadboard, sensors, ToF, Wagos, wiring, caster | 100–150 g (L298N board ~30 g, estimate) |
| **Total** | **about 1.0–1.25 kg** |

| Check | Figures | Result |
|---|---|---|
| Torque at 1.25 kg | Rolling resistance (C_rr 0.03 assumed) 0.37 N + 0.3 m/s² × 1.25 kg = 0.38 N → 0.37 N per wheel × 33 mm = **0.13 kgf·cm per motor**. FIT0450: rated 0.2, stall 0.8 kgf·cm at 6 V (DFRobot). | ~1.5× margin at rated torque; OK on a flat floor. The dry-road acceleration cap (400 rpm/s ≈ 1.4 m/s² at the wheel) is more than the motors deliver at this mass, so on dry ground the motors, not the envelope, limit acceleration; the weather-reduced caps are far lower. |
| Speed | 160 rpm no load at 6 V × π × 66 mm = 0.55 m/s; software cap 110 rpm (0.38 m/s) | OK for a taped oval |
| Mounting space, top deck (~26 × 15 cm, ~390 cm² outline; usable area less, estimate) | Pi 5 + cooler 85 × 56 (48 cm²), power bank ~140 × 70 (98), half breadboard 83 × 55 (46), E-stop box ~70 × 70 footprint (49), lamps on the breadboard | ~240 cm²: fits with margin (estimate; check the slot pattern on arrival) |
| Mounting space, lower deck and between decks | 6 × AA holder ~60 × 47 × 15 mm, fuse holder, Wagos, L298N board (~43 × 43 mm with heatsink, estimate), C1/D1 on the Wagos | Fits; deck gap is set by the kit standoffs (check it is ≥ 20 mm) |
| Nose | 3 × TCRT5000 boards (24 mm pitch → ~70 mm row) on M3 standoffs under the front of the lower deck, VL53L1X on the front edge | Fits within the 15 cm width |
| Caster | Axle height ≈ wheel radius 33 mm; the caster plus M3 standoffs must bring the lower deck level | Shim on the stand; see `docs/hardware/BUILD_GUIDE.md` §5.3 |
| Motor current | FIT0450: 0.17 A no load, 2.8 A stall at 6 V (DFRobot). L298N: 2 A per channel continuous, 3 A non-repetitive peak (ST L298 datasheet). | Normal running 0.3–0.6 A per motor (estimate) is well inside. A stall exceeds 2 A: the firmware cuts it after 0.5 s and the 3 A time-lag fuse backs that up. |
| Average motor voltage | 6 × NiMH: 8.4 V fresh, 7.2 V nominal, ~6 V near empty. Firmware scales demand by 6.0 V / VIN when VIN > 6 V. | Motors never see more than their 6 V rating on average. The L298N also drops roughly 2 V (bipolar outputs, datasheet), so the cap is rarely the limit. |
| Battery current | Peak with both wheels stalled at the 6 V cap: ≈ 2 × 2.8 A × 6/8.4 ≈ 4 A for ≤ 0.5 s; normal 0.6–1.2 A total (estimates). | NiMH AA cells handle these currents; alkaline AA sag heavily above 1 A, so NiMH only. The 3 A time-lag fuse does not open on a 0.5 s, 4 A pulse but does on a sustained fault. |
| Runtime | 2000 mAh at ~0.6–1.2 A | ~1.5–3 h (estimate) |
| Driver logic | L298N inputs: high above 2.3 V (ST datasheet) ← Pico 3.3 V PWM/direction pins; the board's 5 V logic comes from its own regulator or the 5 V pin | OK |
| Encoders | FIT0450 encoder supply 4.5–7.5 V ← Pico VBUS 5 V; outputs through 3.3 k/4.7 k dividers → 2.9 V | OK; DFRobot warns the printed pinout can be wrong: **check with a meter first** |
| Encoder cables | JST-PH 4-pin to female DuPont (encoder) and JST-PH 2-pin to loose wire (motor), per earlier seller reading | Encoder: M-M jumpers into the breadboard. Motor: loose wires into the L298N screw terminals. No soldering. |
| Line sensor voltage | DUTTY TCRT5000: 3.3–5 V per the listing; AO read by the Pico ADC with the board on 3.3 V, so the output stays below the 3.3 V ADC limit | OK (check the board's VCC pin is fed from 3V3, not 5 V) |
| Line sensor height | ~5 mm typical for TCRT5000 boards (estimate) | Start at ~10 mm and adjust on the stand (Diagnostics view); a bring-up step |
| Line sensor cable | TCRT5000 boards have 4 male header pins (VCC, GND, DO, AO) | Female-to-male jumpers to the breadboard. No soldering. |
| Line geometry | Sensors 24 mm apart, tape 25 mm: the centre sensor leaves the tape at 12.5 mm offset and a side sensor reaches it at 11.5 mm, so one sensor always sees it; all three never see it at once | Firmware unchanged; calibrate white/black on the real floor |
| ToF | Adafruit VL53L1X on I2C1, 3.3 V, STEMMA QT → 4209 cable → breadboard | unchanged |
| E-stop sense | 7.2–8.4 V after the E-stop → 1 kΩ → PC817 LED: ~6–7 mA | OK (PC817 max 50 mA) |
| TVS | P6KE12A, 10.2 V standoff > 8.4 V fresh NiMH | OK |
| Pi 5 power | 5 V 3 A USB-C bank. Without a 5 A supply the Pi 5 limits its USB ports to 600 mA in total; the Pico and both encoders need well under 100 mA (estimate). The QNX documentation lists a 5.1 V 3 A supply. | OK. The bank must not shut off at light load (the Pi draws far more than the typical ~100 mA cut-off). |
| Pi 5 cooling | Active Cooler (heatsink + PWM fan on the fan header). StormGuard's CPU load is small. Whether QNX drives the fan is **not verified**. | The heatsink alone cools passively. If the fan does not spin under QNX and the Pi runs hot, it still runs; record the temperature in the timing runs. |
| Wireless to QNX | QNX 8.0 image for the Pi 5: Wi-Fi interface `bcm0` from `wpa_supplicant.conf` on the boot partition (QNX documentation, read 2026-12-04) | OK; telemetry TCP 7600, RWU TCP 7601 |

## 5. Options considered

| Option | Why not chosen |
|---|---|
| L298N as the main driver (earlier draft) | No current limiting either, ~2 V drop, and its enable pull-downs only cover a reset Pico, not one that hangs with PWM running. Kept as the fallback build. |
| Motoron M2S/M2H (current limiting) | US$59.95+, 14–20 A class, 6.5 V minimum: overkill and over budget |
| Motoron M1T256 (2.2 A, one channel) | Headers ship unsoldered, and two are needed |
| TC1508A, DRV8871 boards | No current limiting; TC1508A is 1.5 A; DRV8871 is out of stock and needs header soldering |
| BC Robotics 2WD aluminum chassis (15 CAD, 1 left) | One 170 × 130 mm deck: not enough room for the Pi, bank, battery, breadboard and E-stop |
| DFRobot Turtle 2WD (US$34.90) | Motors without encoders; cross-border from China |
| Pololu Romi | Needs soldering (encoders, driver, battery contacts) |
| SparkFun QRE1113 line sensors | Headers may not be soldered; 3 mm sensing height is touchy on a TT chassis |
| Cytron Maker Line | "Re-stocking soon" at RobotShop on 2026-12-04 |
| APEM enclosed E-stop station | Price and stock not readable; the Omron switch is already chosen and its box is a smaller change |

## 6. Delivery to Edmonton (deadline Dec 15, 2026, noon MT)

| Seller | Ships from | Expected (estimate) | Basis |
|---|---|---|---|
| Pololu | Las Vegas, USA | 3–7 business days with customs | estimate; pick expedited and check the date at checkout |
| Digi-Key | Thief River Falls, MN | 1–3 business days | estimate; check the date at checkout |
| PiShop | Canada | 3–6 business days | estimate |
| RobotShop | location not checked | 3–7 business days | estimate; check the date at checkout |
| BC Robotics (optional) | Nanaimo, BC | 2–4 business days | same-day dispatch before 3 PM PT (site) |

Ordering on **Friday Dec 4** puts the Canadian and Digi-Key orders on
track for about **Dec 8–10** and Pololu for about **Dec 9–14**. If
Pololu's checkout date is later than Dec 10, add E1. Local items can be
bought over the weekend.

## 7. Order of purchase

1. Pololu (A1–A2): the longest shipping.
2. Digi-Key (B1–B13).
3. RobotShop (D1, Hiwonder chassis).
4. PiShop (C1–C5).
5. BC Robotics (E1) only if Pololu cannot deliver by about Dec 10.
6. Local items (F1–F12).

The software runs today without hardware: `sg-sim` stands in for both
Picos, and the console labels that data SIMULATION.
