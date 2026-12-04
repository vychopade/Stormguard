# StormGuard build guide (step by step)

This guide takes you from boxes of parts to a car driving the track, one
small step at a time. Each step ends with a **✅ Check**. Don't go on until
the check passes. If a check fails, stop and look at §10 (troubleshooting),
or send a photo in the project chat.

Reference docs, if you want the detail behind a step: `WIRING.md` (every
pin), `ASSEMBLY.md` (layout and bring-up), `PURCHASING_GUIDE.md` (parts).

> Nothing in this guide has been built yet (written 2026-12-04, before the
> parts arrived). Where a step depends on a part we have not seen, it says
> so and tells you what to look for.

**Time:** roughly 1 evening for the mechanics and logic wiring, 1 evening
for motor power and first power-up, 1 evening for the weather unit and the
track.

---

## 0. Before you start

### Tools

* Small Phillips screwdriver (and the small flat one for screw terminals)
* Wire stripper (and scissors or flush cutters)
* **Multimeter** (you need it for the checks)
* Zip ties, double-sided foam tape
* **Hand drill with 3 mm and 4 mm bits** (the home-made plates need holes
  for the standoffs, motor brackets, caster and E-stop box)
* Small tube of thermal paste (for the DS18B20 on the tile)

### The five safety rules

1. **Batteries out while you wire.** Holder switch OFF and no cells in the
   holder whenever you add or move a wire on the motor side.
2. **E-stop pressed in** (push it down until it locks) whenever the battery
   is in and you are not actively testing. Twist to release.
3. **Wheels in the air** for every first test: the car sits on two blocks
   (≥ 5 cm) under the chassis so both wheels spin freely.
4. **Motor current never goes through the breadboard.** Battery, fuse,
   E-stop and L298N power meet in the Wago lever connectors; motors go to
   the L298N screw terminals.
5. **Measure before you power.** Every power-up step starts with a meter
   check. If anything gets hot or smells, switch off the battery holder
   (or hit the E-stop) and unplug USB.

### Words used below

* **GND_M**: the Wago that every motor-side ground joins (battery −, L298N
  GND, capacitor −, TVS anode, PC817 LED cathode, and one wire to the Pico).
* **VBAT_SW**: the Wago holding battery + *after* the fuse and the E-stop.
* **Rail**: the long rows along the breadboard edges. We use one rail for
  **3V3** and one for **GND**.

---

## 1. Unbox and check the parts

Tick each one off. If anything is missing, say so before you start.

**Car:** home-made chassis (two plates of 3–6 mm plywood or acrylic, about
250 × 150 mm, 4 × M3 standoffs 40–50 mm, M3 screws and nuts including
4 × M3 × 30 mm for the motors), 2 × FIT0450 motors (with cables), 2 of the
65 mm TT wheels and the L298N from the SazkJere set, a swivel or ball
caster, Pico 2 (with header), VL53L1X + 2 STEMMA QT cables,
3 × TCRT5000 line-sensor boards (4 pins: AO, DO, GND, VCC), Omron E-stop + yellow box, fuse
holder + 3 A time-lag fuses, 2 × PC817, 2 × P6KE12A, 2 × 100 µF
capacitors, 2 × 1N4148, resistors from the SparkFun kit (1 kΩ ×1, 10 kΩ ×2,
3.3 kΩ ×4, 4.7 kΩ ×4 + spare, 330 Ω ×3), 3 LEDs (green, amber, red), two 3×AA holders (from the
QTEATAK pack) + 6 NiMH cells (charged), breadboard and jumper wires
(ELEGOO kit, plus female-to-male jumpers for the sensors and the L298N), Wagos, standoffs, Pi 5 + Active
Cooler + microSD, power bank + USB-C cable, USB micro-B cable.

**Weather unit:** Pico 2 (with header), BME280, DS18B20 probe (+ its
4.7 kΩ), YL-69 probe + board, second breadboard, tile.

✅ **Check:** everything is there. Charge the NiMH cells now.

---

## 2. Flash both Picos (laptop only, nothing wired)

Do this first, so a Pico is known-good before it goes on the car.

1. On the laptop, in the repo: `scripts/fetch_firmware_libs.sh` (once).
2. Hold the **BOOTSEL** button on the car Pico, plug it into the laptop by
   USB, release the button.
3. `cd firmware/pico && pio run -e car_vendored -t upload`
4. Unplug it, put a piece of tape on it marked **CAR**.
5. Repeat with the second Pico: `pio run -e rwu_vendored -t upload`, tape
   it **RWU**.

✅ **Check:** both uploads end with `SUCCESS`.

---

## 3. Build the chassis (no electronics yet)

The chassis is home-made: a **lower plate** that carries the motors,
caster, battery and power wiring, and an **upper plate** on four standoffs
for the Pi, the breadboard and the E-stop. Plywood (3–6 mm) or acrylic,
about **250 × 150 mm** each (estimate; anything close works). Mark the
centre line along the lower plate first; most things are measured from it.

1. **Motors:** at the **rear** of the lower plate, underneath, one each
   side, shafts pointing outward, encoder ends facing each other. Fix
   each FIT0450 with **two M3 × 30 mm screws** through the two holes in
   its gearbox, into the plate through a small wooden block or an L
   bracket, or with two zip ties through drilled holes plus foam tape.
   Both shafts must be on **one line**, square to the centre line.
   ✅ **Check:** a TT wheel (from the SazkJere set) pushes onto each FIT0450
   shaft and doesn't wobble. DFRobot sells the FIT0450 as a "TT Motor with
   Encoder", but we could not confirm the wheel fit before the parts
   arrived. If it doesn't fit, stop and tell me.
   The TT gearbox holes run **parallel to the shaft**, so the screws need
   an upright face: use two small steel corner braces (L brackets) per
   motor, one per screw, with their flat leg screwed to the plate (M3
   screw, washer, nut). Each motor's two cables come with it (a 2-pin
   motor cable and a 4-pin encoder cable); if their far ends have plugs,
   cut those off and strip about 7 mm.
2. **Wheels on.** Measure the distance between the two tyre centres (the
   **track**) and the wheel diameter, and write them down; they go into
   `VehicleConfig` (`track_width_m`, `wheel_diameter_m`; defaults 0.15 and
   0.066 m).
3. **Caster:** at the **front**, on the centre line, about 15–20 cm ahead
   of the axle. Use M3 standoffs or washers as spacers so the plate sits
   **level or slightly nose-down** with the car on a table (the axle is
   about 33 mm above the floor).
   ✅ **Check:** all three contact points touch the table, and the plate is
   level (a phone level app helps).
4. **Upper plate:** on four M3 standoffs (40–50 mm) at the corners.
5. **Pi:** keep it in the starter kit's case, taped or zip-tied to the
   upper plate, with the **lid off** so the GPIO pins are reachable. If the
   case has its own fan, use that and leave the Active Cooler out (they
   don't fit together); otherwise fit the Active Cooler and use the case
   without its lid.
6. **Batteries:** two **3 × AA holders** on the lower plate near the rear
   axle (foam tape plus a zip tie). They are joined **in series** to make
   6 × AA (step 6). They have no switch: the **E-stop** switches the motor
   power, and you take a cell out for storage.
7. **Power bank** near the rear axle too, strapped with zip ties.
8. **E-stop box:** screw it down (M3/M4 screws and nuts through the box's
   base holes) on the upper plate, where you can hit it from any side.
   **Not tape alone.**
9. **Breadboard** on the upper plate (foam tape on its back).
10. **L298N** module on M3 standoffs (or foam tape) on the lower plate
   near the Wagos, heatsink up, *not* on the breadboard. **Pull off its ENA
   and ENB jumpers** (the two little caps next to the IN pins) and keep the
   5 V regulator jumper **on**.
11. **Line sensors:** hang the three TCRT5000 boards under the very front
    on M3 standoffs, sensor side down (the black two-eyed part facing the
    floor), in a row across the car, **24 mm apart** centre to centre, the
    middle one on the car's centre line, about **5 mm above the floor**.
12. **ToF (VL53L1X):** on the front edge of the upper plate, facing forward, nothing in front
    of it.

✅ **Check:** pick the car up and shake it gently. Nothing moves. Roll it
by hand: it rolls straight.

---

## 4. Logic wiring on the breadboard (no batteries, nothing powered)

Push the **CAR** Pico into the breadboard so it straddles the centre gap,
USB end at the edge. Pin numbers below are the Pico's physical pins
(pin 1 is next to the USB connector, marked on the board).

### 4a. Rails

* Pico **pin 36 (3V3 OUT)** → the **3V3** rail.
* Pico **pin 38 (GND)** → the **GND** rail.
* **Do not** connect pin 39 (VSYS) or pin 40 (VBUS) to a rail.

✅ **Check (meter on resistance/continuity):** 3V3 rail to GND rail is
*not* a short (no beep).

### 4b. Status lamps

For each LED: Pico pin → 330 Ω → LED long leg; LED short leg → GND rail.

| Lamp | Pico pin |
|---|---|
| Green | 9 (GP6) |
| Amber | 10 (GP7) |
| Red | 11 (GP8) |

### 4c. Encoder dividers (4 of them)

The encoders put out 5 V and the Pico only takes 3.3 V, so each signal
goes through a divider: **encoder wire → 3.3 kΩ (orange-orange-red) → Pico pin**, and
from that same Pico pin **4.7 kΩ (yellow-violet-red) → GND rail**.

| Signal | Pico pin |
|---|---|
| Left encoder A | 14 (GP10) |
| Left encoder B | 15 (GP11) |
| Right encoder A | 16 (GP12) |
| Right encoder B | 17 (GP13) |

Leave the encoder ends of the 3.3 kΩ resistors free for now (step 5).

### 4d. L298N control pins (and the two safety pull-downs)

Female ends of jumpers on the L298N's header pins, male ends in the
breadboard:

| L298N pin | Pico pin | Extra |
|---|---|---|
| ENA | 19 (GP14) | **10 kΩ from pin 19 to the GND rail** |
| IN1 | 20 (GP15) | |
| IN2 | 21 (GP16) | |
| ENB | 22 (GP17) | **10 kΩ from pin 22 to the GND rail** |
| IN3 | 24 (GP18) | |
| IN4 | 25 (GP19) | |

The two 10 kΩ resistors are a safety part: if the Pico freezes or
resets, they pull ENA/ENB low and the motors switch off. Don't leave them
out. Do **not** connect the L298N's 5V screw terminal to anything.

### 4e. ToF sensor

Plug a STEMMA QT cable into the VL53L1X. Its other end has four pins:

| Wire colour | To |
|---|---|
| Red | 3V3 rail |
| Black | GND rail |
| Blue (SDA) | Pico pin 4 (GP2) |
| Yellow (SCL) | Pico pin 5 (GP3) |

### 4f. Line sensors

Each TCRT5000 board, with female-to-male jumpers: **VCC → 3V3 rail,
GND → GND rail, AO → Pico pin. Leave DO unconnected.** Left 31 (GP26),
centre 32 (GP27), right 34 (GP28). *Left/right as seen from behind the
car, looking forward.* The blue trimmer does nothing for StormGuard (it
only sets DO). **Never** power these from 5 V.

### 4g. UART to the Pi (Pi switched off)

| Pico pin | Pi 5 header pin |
|---|---|
| 1 (GP0, TX) | 10 (GPIO15, RXD) |
| 2 (GP1, RX) | 8 (GPIO14, TXD) |
| 3 (GND) | 6 (GND) |

TX goes to RX and RX to TX; that crossing is correct.

✅ **Check:** plug only the CAR Pico's USB into the laptop. Measure the
3V3 rail: about **3.3 V**. The **red LED flashes** (the car Pico has no
commands, so it holds the motors off). Unplug USB.

---

## 5. Motors and encoders

1. **Check the FIT0450 pinout with the meter first.** DFRobot warns the
   label can be wrong. On the motor's 6-pin board, the two motor pins
   read a few ohms to each other; no other pair does. Mark them.
2. Encoder wires (for each motor): **Encoder +** → Pico **pin 40 (VBUS)**,
   **Encoder GND** → GND rail, **A** and **B** → the free ends of that
   side's 3.3 kΩ resistors (step 4c).
3. Leave the two motor wires free for now.

✅ **Check:** USB from the laptop to the Pico. Turn a wheel slowly by hand
while measuring the A pin on the Pico (pin 14 or 16). It flips between
about **0 V** and **2.5–3.1 V**. **Anything above 3.3 V: unplug at once,
a divider is wrong.** Do it for all four signals. Unplug USB.

---

## 6. Motor power (batteries out, holder switch OFF)

Build this exactly in this order. Use the Wagos (lift the lever, push the
stripped wire in fully, close the lever).

```
 battery + ─► fuse holder (3 A T fuse in) ─► E-stop contact ─► VBAT_SW Wago
 battery − ───────────────────────────────────────────────► GND_M Wago
```

0. **Join the two 3 × AA holders in series:** the **red** wire of holder A
   and the **black** wire of holder B go into one spare Wago together. The
   free **black** wire (holder A) is now *battery −* and the free **red**
   wire (holder B) is *battery +*. With cells in, the meter across them
   reads 7–8.5 V; if it reads about 0 V or 3.6–4.2 V, the join is wrong.
1. **Battery − → GND_M** Wago.
2. **Battery + → fuse holder** (fuse fitted) → one screw terminal of the
   E-stop contact block (inside the box). The other terminal → **VBAT_SW**
   Wago. Use the box's cable entry and zip-tie the leads so a tug can't
   pull them out.
3. **Capacitor C1 (100 µF):** long leg (+) into VBAT_SW, the leg on the
   stripe side (−) into GND_M.
4. **TVS diode D1 (P6KE12A):** the end with the **band** into VBAT_SW, the
   other end into GND_M. (Backwards, it would short the battery: the
   fuse would blow. Double-check the band.)
5. **Motor-power sense (PC817 on the breadboard).** The PC817 has a dot
   next to pin 1. Pin 1 anode, 2 cathode, 3 emitter, 4 collector.
   * VBAT_SW → **1 kΩ** → PC817 pin 1.
   * PC817 pin 2 → GND_M.
   * 1N4148 (D2) across pins 1 and 2, **band on pin 1** (it protects the
     LED if the battery is ever reversed).
   * PC817 pin 4 → Pico **pin 26 (GP20)**. PC817 pin 3 → GND rail.
6. **L298N power:** a wire from VBAT_SW into the L298N **+12V** screw
   terminal, and one from GND_M into its **GND** screw terminal. Loosen
   the screw, push the stripped wire in, tighten, tug to check.
7. **Motors:** left motor + → **OUT1**, − → **OUT2**; right motor + →
   **OUT3**, − → **OUT4** (screw terminals). (If a wheel later turns the
   wrong way, that's fixed in software, not by swapping wires.)
8. **One ground link:** one wire from the breadboard GND rail to GND_M.

✅ **Check (meter, still no batteries):**
* E-stop **pressed**: battery + to VBAT_SW is **open** (no beep).
* E-stop **released**: battery + to VBAT_SW **beeps** (through the fuse).
* VBAT_SW to GND_M: **no short** (it may beep briefly as the capacitor
  charges, then rise).
* Press the E-stop in again.

---

## 7. First power-up on the stand (wheels in the air)

1. Car on the blocks, wheels free. E-stop **pressed**.
2. Six charged NiMH cells into the two holders.
   ✅ **Check:** nothing moves, nothing gets warm. Meter on the battery
   side of the fuse: **7–8.5 V**. VBAT_SW: **0 V** (E-stop pressed).
3. **Release** the E-stop.
   ✅ **Check:** VBAT_SW reads the battery voltage. The wheels **still
   don't move** (the Pico has no commands and keeps the motors off).
4. Press the E-stop again.

From here on, the car is controlled from the Pi. The QNX side (flashing
the Pi's SD card, Wi-Fi, starting `sg-controld`) is in `docs/QNX.md`; I'll
walk you through it live.

---

## 8. Bring-up with the Pi (still on the stand)

Power: the Pi from the power bank, the CAR Pico by USB from the Pi. These
are the steps in `ASSEMBLY.md` §5, in order; each has its own check:

1. Link: the console shows the car link `alive`, no CRC errors.
2. Line sensors: the three bars move when you pass white card and black
   tape under the nose. Then set the sensor height until white and tape
   read far apart, and enter the calibration values.
3. ToF: a hand in front of the nose shows in "Range ahead".
4. Encoders: turning a wheel forward by hand shows a positive speed.
5. Motors (battery on, E-stop released, small demand): both wheels turn
   forward.
6. E-stop: pressing it stops both wheels at once and the console shows
   E-STOP.
7. Watchdogs: stopping `sg-controld` stops the wheels within 200 ms. The
   `H` hang test (laptop USB to the Pico) freezes the Pico; its hardware
   watchdog resets it and the wheels stop within about 250 ms.

---

## 9. Weather unit and track

**Weather unit (RWU Pico, second breadboard, nothing near water):**

| RWU Pico pin | To |
|---|---|
| 36 (3V3) | 3V3 rail: BME280 VIN, DS18B20 red |
| 38 (GND) | GND rail: all grounds |
| 6 (GP4) / 7 (GP5) | BME280 SDA / SCL |
| 29 (GP22) | DS18B20 data (yellow), plus 4.7 kΩ to 3V3 |
| 27 (GP21) | YL-69 board VCC |
| 31 (GP26) | YL-69 board AO |

Tape the DS18B20 probe flat on the tile (thermal paste under it) and lay
the YL-69 fork flat at the far edge. The Pico and breadboard sit on a
board above and behind the tile. The tile can go in the freezer; the
electronics never do.

✅ **Check:** plugged into the laptop with the bridge running, the
console shows the weather unit `alive` with air, surface and wetness
values.

**Track:** 25 mm matte black gaffer tape on a light floor or white poster
board, two straights about 1.5 m joined by curves about 0.5 m radius (no
tighter than 0.4 m). The obstacle box goes on a **straight**: the distance
sensor can't see around curves.

✅ **Final check:** off the stand, on the line, low demand first. The car
follows the line and stops for the box.

---

## 10. Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| No LEDs at all on USB | Pico not flashed, or USB cable is charge-only | Re-flash (step 2); try another cable |
| Red LED flashes and never stops on the stand | Normal until QNX is talking to the Pico | Start `sg-controld` (step 8) |
| Encoder pin above 3.3 V | Divider resistors swapped (4.7 k in series) | 3.3 kΩ in series, 4.7 kΩ to GND |
| Encoder speed negative going forward | Motors face opposite ways | Software flag `kEncFlip`, not the wires |
| Wheel turns backwards | Same | Software flag `kMotorFlip` |
| Fuse blows at power-on | TVS diode backwards, or a short VBAT_SW–GND_M | Battery out, check D1's band and the Wagos |
| Console shows E-STOP with the button released | Fuse blown, holders not joined in series, batteries flat, or PC817 wiring | Measure VBAT_SW; check PC817 orientation (dot = pin 1) |
| Line bars don't change between white and tape | Sensor too high or too low | Change the standoffs, recheck in Diagnostics |
| A wheel stops on its own after half a second | Stall cut: wheel blocked or motor wired wrong | Free the wheel; check motor leads |
| Wheels never move, Pico link fine | ENA/ENB jumpers still on, or EN wires swapped with IN | Jumpers off; check the step 4d table |
| Pi warns about the power supply | Normal on a 5 V 3 A bank (USB limited to 600 mA) | Nothing to do; the Pico needs far less |
