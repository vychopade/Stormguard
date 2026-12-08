# StormGuard purchasing guide (revision 4, as ordered)

What was bought for the car and the Roadside Weather Unit. Architecture:
`docs/VEHICLE.md`. The tick-box list of every part, its quantity, where it
connects and what still has to be checked is
[`docs/hardware/HARDWARE_CHECKLIST.md`](../docs/hardware/HARDWARE_CHECKLIST.md);
wiring and assembly are in `docs/hardware/`.

> **Status (2026-12-05): every online order was placed by the owner on
> 2026-12-04.** Nothing has arrived or been tested yet. The owner places
> every order; this project never purchases anything. The earlier planning
> sections (Motoron driver, Pololu, RobotShop/Hiwonder chassis, DFR0022
> line sensors, 2026-12-04 price and delivery estimates) were moved to
> [`archive/PURCHASING_GUIDE_rev4_planning.md`](archive/PURCHASING_GUIDE_rev4_planning.md)
> on 2026-12-05 and must not be used.

## 0. As ordered (owner, 2026-12-04): this section is authoritative

The driver is an **L298N** (from the SazkJere set) and the car firmware's
default build, env `car`, drives it. There is **no Motoron** (env
`car_motoron` exists in the firmware but nothing for it was bought), **no
IR thermometer** (the roadside unit uses the DS18B20, cross-checked with
the BME280 and YL-69), **no purchased chassis** (two home-made plates,
`docs/hardware/BUILD_GUIDE.md` §3) and **no stationary bench rig**.

| Site | Items |
|---|---|
| **Digi-Key** | FIT0450 ×2, Adafruit 3967 (VL53L1X), Adafruit 4209 ×2 (one for the ToF, one for the BME280), Omron A22E-M-01, Omron **A22NZ-A-B01Y** one-hole yellow box, PC817 ×2, P6KE12A ×2, fuse holder 01500274Z(XU) ×1, Panasonic EEU-FR1V101 100 µF 35 V ×2, 1N4148-TAP ×2, SparkFun 10969 resistor kit (330 Ω, 1 kΩ, 3.3 kΩ, 4.7 kΩ, 10 kΩ used; it has **no 15 kΩ**, so the encoder dividers are 3.3 k/4.7 k) |
| **PiShop** | Pico 2 with header ×2, Adafruit BME280, waterproof DS18B20 (+4.7 kΩ), YL-69, Raspberry Pi 5 **1 GB** starter kit, Raspberry Pi Active Cooler |
| **Amazon.ca** | DUTTY TCRT5000 10-pack (VCC/GND/DO/AO, 3.3–5 V); SazkJere set: 4 TT motors (spares), 4 × 65 mm wheels (two go on the FIT0450), 1 L298N (the car driver); QTEATAK AA holder 8-pack (two 3 × AA holders in series = 6 × AA, no switch: the E-stop is the motor off switch); ELEGOO EL-CK-003 kit (830-point breadboard, jumpers, LEDs); BOJACK T3AL250V 5 × 20 mm 3 A time-lag fuse 20-pack; Vibit 640-piece M3 nylon standoff kit |
| **University** | Second breadboard (roadside unit), female-to-male jumpers |

**Pi 5 starter kit contents** (PiShop product page, read 2026-12-05; check
the box): Pi 5 1 GB, HighPi Pro 5S case, **an Active Cooler**, 27 W USB-C
PD power supply, 64 GB SanDisk microSD (Raspberry Pi OS; the QNX image
overwrites it), USB microSD reader, micro-HDMI cable. So:

* The separately ordered **Active Cooler is a spare**. Fit one cooler only.
* The **27 W supply** powers the Pi for desk work and stand tests; the
  5 V 3 A power bank is only for driving (`POWER_GUIDE.md` §2.3–2.4).
* No separate microSD card or reader is needed.

**Local, bought at Home Depot on 2026-12-07** (how each is used:
`docs/hardware/BUILD_GUIDE.md` §2.3 and §5):

* 1/4 in plywood (two 250 × 150 mm plates)
* 38 mm (1.5 in) swivel caster
* Everbilt 1.5 in corner braces, 4-pack (motor mounts)
* #4-40 × 1 in Robertson #0 pan machine screws + #4-40 nuts (motors; the
  store had no M3)
* 12 × M4 × 16 hex cap screws + M4 nuts and washers (braces, caster)
* 18 AWG stranded hook-up wire
* Wago 221 lever connectors, 5-port and 3-port 10-packs

**Local, still to buy** (none is needed for the chassis, power wiring or
the first motor spin, except the cells):

* 6 × AA NiMH (≥ 2000 mAh) + charger. Not alkaline for driving (six fresh
  alkaline AAs are acceptable for the T10a spin check only).
* USB-C power bank, 5 V 3 A, ≥ 10 000 mAh, and a 3 A USB-C cable
* 2 micro-USB **data** cables (car Pico to Pi, RWU Pico to laptop)
* Thermal paste, foam tape, zip ties, electrical tape, masking tape and a
  marker, 25 mm matte black gaffer tape, white poster board, ~30 × 30 cm
  matte tile, two stand blocks (height = ride height + ≥ 15 mm, a 2×4 on
  edge works), a cardboard box ≥ 20 cm tall
* Optional: 4 × M4 × 25 screws, only to level the nose with a thick shim
* Tools if not owned: multimeter (required), drill with 1/8 in, 4.5 mm and
  10 mm bits, Robertson #0 driver, 7 mm wrench, wire stripper

## 1. Engineering checks for the as-ordered parts (on paper)

Every figure is from the named datasheet or marked *estimate*. **None of
this has been measured** (2026-12-05); the tests that measure each point
are in `docs/hardware/COMPONENT_TESTING.md`.

| Check | Figures | Result |
|---|---|---|
| L298N overload | FIT0450 stall 2.8 A at 6 V (DFRobot wiki); L298 2 A continuous, 3 A non-repetitive peak per bridge (ST datasheet). The L298N has **no current limit**. | `McuSafety` cuts a wheel driven above 65 % PWM that does not turn for 0.5 s (`car.cpp`, `mcu_safety.hpp`); below 65 % the stall current stays under about 1.6 A with fresh cells and the ~2 V L298 drop (*estimate*). The 3 A time-lag fuse is short-circuit protection only. |
| Motor voltage | 6 × NiMH: 8.4 V fresh, 7.2 V nominal, ~6 V empty; minus ~2 V L298 drop | ≤ ~6.4 V at the motor, inside the FIT0450's 3–7.5 V. The `car` build has **no battery-voltage readout and no voltage cap** (that is the unordered Motoron build). |
| L298N regulator headroom | On-board 78M05 from VS, needs ~1.5–2 V headroom (*estimate*); L298 logic minimum 4.5 V (ST) | Logic can drop out below ~6.5 V at VS. Recharge at ~7.0 V resting; keep the 5 V jumper **on** and the 5 V terminal **empty**; T10 measures it under load. |
| Driver logic levels | L298 input high ≥ 2.3 V (ST) ← Pico 3.3 V | OK |
| Enable pull-downs | 10 kΩ ENA/ENB to GND; RP2350-E9 leakage up to ~120 µA → ≤ 1.2 V, L298 low ≤ 1.5 V | OK on paper; T9 measures it, 4.7 kΩ if > 0.8 V |
| Encoders | Supply 4.5–7.5 V (DFRobot wiki) ← Pico VBUS 5 V; outputs through 3.3 kΩ series / 4.7 kΩ to GND → ≈ 2.9 V | OK **if the outputs are push-pull**; the output stage is not documented. T6a measures it before connecting. |
| Pi UART | Pi 5 GPIO14/15 (pins 8/10) ↔ Pico GP1/GP0, both 3.3 V, `/dev/ser1` 115200 8N1 | Levels OK. QNX's Pi guide puts its root serial console on the same pins: check `QNX_DEPLOYMENT.md` §5 before connecting U1/U2. |
| Pi 5 power | Bank 5 V 3 A; without a 5 A supply the Pi 5 limits USB to 600 mA total; Pico + encoders + sensors < 200 mA (*estimate*) | OK on paper. Desk and stand work use the kit's 27 W supply. |
| Pico 3V3 rail | 3 TCRT5000 + VL53L1X ≈ 70–100 mA of 300 mA (*estimate*) | OK; line sensors on 3V3, never 5 V |
| E-stop sense | 7.2–8.4 V → 1 kΩ → PC817 LED ≈ 6–7 mA (max 50 mA) | OK |
| TVS | P6KE12A 10.2 V stand-off > 8.4 V | OK; never connect a 12 V supply |
| Fuse | T3A 250 V 5 × 20 mm in the 5 × 20 mm 01500274Z holder | OK |
| E-stop box | A22NZ-A-B01Y: one 22 mm hole, 80 × 80 × 60 mm, listed for Omron A22N (element14, read 2026-12-05); the A22E-M-01 needs a 22.3 mm hole | Likely fits (same hole size); not listed for the A22E, so check the fit and contact-block depth on arrival |
| Wheels | FIT0450 is sold as a TT motor with encoder; SazkJere 65 mm TT wheels | Check the push fit on the D shaft on arrival |
| Pi 5 1 GB with QNX | QNX lists Pi 4 and 5; RAM size not stated | First boot decides; VM fallback after Dec 8 (`PLAN.md`) |
