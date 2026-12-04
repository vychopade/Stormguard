# StormGuard build guide (step by step, final parts)

> **Current step-by-step guides:** [`docs/hardware/`](../docs/hardware/)
> (start with [`BUILD_CHECKLIST.md`](../docs/hardware/BUILD_CHECKLIST.md)).
> They were written later (2026-12-04) and win where the two differ.

This guide takes you from the boxes on your doorstep to a car following the
track. It is written for the **exact parts ordered on 2026-12-04** and is
ordered by **what arrives first**, so you can start as soon as the first
box lands. Every step ends with a **✅ Check**. Don't go on until the check
passes. If a check fails, look at §12 (troubleshooting) or send a photo in
the project chat.

> Nothing here has been built yet (written 2026-12-04, before the parts
> arrived). Where a step depends on something we could not see in advance
> (wheel fit, cable ends, caster height), it says so and tells you what to
> look for.

Detail behind the steps: `WIRING.md` (every pin), `ASSEMBLY.md` (layout and
bring-up checks), `PURCHASING_GUIDE.md` §0 (what was ordered where),
`docs/QNX.md` (the Pi side).

---

## 0. Read this first

### The order of work

| When | What arrives | Steps you can do |
|---|---|---|
| Any time (local shopping) | Plates, corner braces, M3 × 30/× 10 screws, caster, hook-up wire, Wagos, NiMH cells + charger, power bank, micro-USB data cables, tape, tools | §2 cut and drill the plates; charge the cells |
| PiShop box | Pi 5 kit, 2 × Pico 2, BME280, DS18B20, YL-69, Active Cooler | §3 flash both Picos; §4 prepare the Pi's SD card |
| Digi-Key box | FIT0450 ×2, VL53L1X + 2 STEMMA cables, E-stop + box, PC817, TVS, fuse holder, 1N4148, capacitors, resistor kit | §5 weather unit (with the university breadboard); §6 motors and E-stop on the chassis |
| Amazon, ~Dec 8 | SazkJere set (L298N, wheels), DUTTY line sensors, QTEATAK battery holders, ELEGOO kit, fuses, Pawfly standoffs | §7 finish the chassis; §8 logic wiring; §9 motor power; §10 first power-up |
| Everything in | | §11 bring-up with the Pi, then the track |

Plan about one evening each for §2+§6, §7+§8, §9+§10, and §11.

### Tools

* Small Phillips and small flat screwdrivers (the flat one for the L298N
  and E-stop screw terminals)
* Wire stripper and flush cutters (or scissors)
* **Multimeter** (every power step starts with a meter check)
* **Drill with 3 mm and 4 mm bits**
* Ruler, pencil, foam tape, zip ties

### The five safety rules

1. **Cells out while you wire.** The battery holders have no switch, so
   take at least one cell out whenever you add or move a wire on the motor
   side.
2. **E-stop pressed in** (push it down until it locks) whenever cells are
   in and you are not actively testing. Twist it to release.
3. **Wheels in the air** for every first test: the car sits on two wood
   blocks (≥ 5 cm) under the lower plate so both wheels spin freely.
4. **Motor current never goes through the breadboard.** Battery, fuse,
   E-stop and L298N power meet in the Wago lever connectors and screw
   terminals.
5. **Measure before you power.** If anything gets hot or smells, press the
   E-stop, pull a cell and unplug USB.

### Words used below

* **Lower plate / upper plate**: the two home-made decks.
* **GND_M**: the motor-side ground point (a 5-way Wago chained to a 3-way
  Wago). Battery −, L298N GND, capacitor −, TVS anode, PC817 pin 2 and
  one wire to the breadboard GND rail all meet here.
* **VBAT_SW**: the 5-way Wago that holds battery + *after* the fuse and
  the E-stop.
* **Rail**: the long rows along a breadboard's edges. We use one for
  **3V3** and one for **GND**.
* **Pico pin numbers** are the physical pins 1–40 (pin 1 is next to the USB
  connector and marked on the board).

---

## 1. Check the boxes as they arrive

Tick each item off when its box arrives. If anything is missing or looks
different from the listing, say so before you start the steps that need it.

**PiShop:** Raspberry Pi 5 1 GB starter kit (look for: Pi, case, USB-C
power supply, **microSD card**), Pico 2 with header ×2, Adafruit BME280
(STEMMA QT), DS18B20 waterproof probe + 4.7 kΩ resistor, YL-69 fork + its
small comparator board + F-F cable, Raspberry Pi Active Cooler.

**Digi-Key:** FIT0450 motor ×2, each with a **2-pin motor cable** and a
**4-pin encoder cable**; Adafruit VL53L1X; Adafruit 4209 STEMMA QT cable
×2; Omron A22E-M-01 E-stop; Omron A22NZ yellow box; PC817 ×2; P6KE12A ×2;
in-line 5 × 20 fuse holder; 1N4148 ×2; 100 µF 35 V capacitor ×2; SparkFun
resistor kit.

**Amazon:** SazkJere set (4 yellow TT motors, 4 × 65 mm wheels, 1 red
L298N board); DUTTY TCRT5000 boards ×10 (pins **AO, DO, GND, VCC**);
QTEATAK battery holders (use the two **3 × AA** ones); ELEGOO kit (830-point
breadboard, jumpers, LEDs); BOJACK 3 A slow-blow fuses; Pawfly M3 nylon
standoff kit.

**University:** a second (half-size) breadboard, ~20 female-to-male
jumpers.

**Local:** two plates (3–6 mm plywood or acrylic, ~250 × 150 mm); 1.5 inch
swivel caster + its screws; 4 small steel corner braces (L brackets);
4 × M3 × 30 mm screws + nuts, a few M3 × 10 screws, nuts and washers;
hook-up wire (20–22 AWG stranded, ~1 m red, ~1 m black); Wago 221-415 ×2
and 221-413 ×4; 6 × AA NiMH + charger; USB-C power bank 5 V 3 A + USB-C
cable; 2 micro-USB **data** cables; thermal paste; foam tape; zip ties;
25 mm matte black gaffer tape; white poster board; ~30 × 30 cm tile; two
wood blocks ≥ 5 cm; a cardboard box (the obstacle).

✅ **Check:** charge the NiMH cells as soon as you have them.

---

## 2. Cut and drill the plates (local parts only)

1. Two plates about **250 × 150 mm**. On the **lower plate**, draw the
   **centre line** along its length and mark which end is the **nose**.
   Most positions below are measured from these.
2. Mark, but don't drill yet if you don't have the parts in hand:
   * **Motor axle line:** across the plate about **40 mm from the rear
     edge**. The two motors hang under this line, one each side.
   * **Caster:** on the centre line about **30 mm from the nose**. Hold the
     caster's plate there and mark its holes.
   * **Upper-plate pillars:** four holes, ~10 mm in from each corner, on
     **both** plates at the same positions (clamp the plates together and
     drill through both at once).
   * **Line-sensor row:** across the nose, see §7.
3. Drill the pillar holes (3 mm) and the caster holes (size to suit its
   screws, usually 4 mm). For acrylic: slow speed, light pressure, a piece
   of scrap wood underneath.

✅ **Check:** the two plates line up hole for hole.

---

## 3. Flash both Picos (laptop only, nothing wired)

Do this first so each Pico is known-good before it goes on the car.

1. On the laptop, in the repo: `scripts/fetch_firmware_libs.sh` (once).
2. Hold the **BOOTSEL** button on one Pico, plug it into the laptop with a
   micro-USB **data** cable, release the button.
3. `cd firmware/pico && pio run -e car_vendored -t upload`
4. Unplug it and put tape on it marked **CAR**.
5. Repeat with the second Pico: `pio run -e rwu_vendored -t upload`, tape
   it **RWU**.

✅ **Check:** both uploads end with `SUCCESS`.

---

## 4. Prepare the Pi (Pi kit arrived)

1. **Cooling.** If the kit's case has its **own fan**, use the case with
   its fan and keep the Active Cooler in its box (the two don't fit
   together). If it has no fan, stick on the Active Cooler (peel the
   thermal pads, push its two pins into the board holes, plug its lead
   into the fan header) and use the case without its lid.
2. **SD card.** Flash the QNX quick-start image for the Pi 5 onto the
   microSD card with Raspberry Pi Imager (`docs/QNX.md`, "Target image").
   If your laptop has no microSD slot, use a USB card reader.
3. **Lid off.** The car needs the GPIO pins (6, 8, 10), so leave the case
   lid off from now on.

✅ **Check:** the Pi boots QNX from the card on the kit's own power supply.
QNX on the **1 GB** Pi 5 has not been tried yet, so this is the first thing
to confirm; we'll do the first boot together.

---

## 5. Weather unit (PiShop + Digi-Key boxes, university breadboard)

The weather unit (RWU) is a separate little station: the **RWU Pico** on
the half-size breadboard, a tile, and three sensors. It plugs into the
laptop by USB and never goes on the car.

1. Push the **RWU** Pico into the breadboard so it straddles the centre
   gap, USB end at the edge.
2. **Rails:** Pico **pin 36 (3V3 OUT)** → 3V3 rail; Pico **pin 38 (GND)** →
   GND rail.
3. **BME280:** plug a STEMMA QT cable into it. Red → 3V3 rail, black → GND
   rail, **blue (SDA) → pin 6 (GP4)**, **yellow (SCL) → pin 7 (GP5)**.
4. **DS18B20 probe:** red → 3V3 rail, black → GND rail, yellow (data) →
   **pin 29 (GP22)**. Put its **4.7 kΩ** resistor between pin 29's row and
   the 3V3 rail. (If the wires are bare and floppy, twist each one tight
   before pushing it in.)
5. **YL-69:** the fork connects to its little board with the F-F cable.
   The board's pins: **VCC → pin 27 (GP21)** (not the 3V3 rail: the
   firmware switches it on only while it measures), **GND → GND rail**,
   **AO → pin 31 (GP26)**, DO not connected. Female-to-male jumpers.
6. **Tile:** a dab of **thermal paste** under the DS18B20's metal tip, then
   tape it flat on the tile. Tape the YL-69 fork flat at the far edge. The
   BME280 sits about 10 cm up beside the tile, out of any spray.
7. The breadboard sits on something (a book, a board) **above and behind**
   the tile. The tile can go in the freezer later; the electronics never
   do.

✅ **Check:** plug the RWU Pico into the laptop and start the dashboard
bridge with `--rwu` pointing at its port (Windows: the `COMx` port shown in
Device Manager; `docs/QNX.md`). The console shows the weather unit `alive`
with air temperature, surface temperature and wetness. Breathe on the
BME280: humidity rises. Touch the fork with a wet finger: wetness rises.

---

## 6. Motors and E-stop on the lower plate (Digi-Key box + local parts)

### 6a. Motors

The FIT0450's two screw holes run **parallel to its shaft**, so each motor
bolts against an upright face: the vertical leg of a steel corner brace.

1. For each motor: two corner braces. Put an **M3 × 30** screw through
   each brace's vertical leg and through one of the motor's two holes, nut
   on the far side. Snug, not crushed (it's plastic).
2. Stand the motor+braces under the lower plate on the axle line, shaft
   pointing **outward**, encoder end pointing **inward**. Mark the braces'
   flat-leg holes, drill (3–4 mm), and fix them with **M3 × 10** screws,
   washers and nuts.
3. Same for the other side. The two shafts must sit on **one straight
   line**, square to the centre line (lay a ruler across both shafts).
4. **Check the pinout** of each motor's little board before wiring
   anything. DFRobot warns its printed labels and its wiki disagree on
   some boards. The 2-pin cable is the motor; the 4-pin cable is the
   encoder (+, GND, A, B). With the meter on resistance, the **two motor
   pins read a few ohms** to each other; no other pair does. Write down
   which encoder wire is which from the labels on the board. **If the
   board has no labels, stop and send me a photo.**
5. If a cable's far end has a plug, cut it off and strip ~7 mm of each
   wire. Twist the strands tight.

✅ **Check:** the motors don't wiggle when you push them, and the shafts
line up.

### 6b. E-stop

1. Fit the button into the yellow box's hole and tighten its ring nut from
   inside. (The A22E-M-01 has its normally-closed contact built in.)
2. Screw the box to the **upper plate**, somewhere you can slap it from
   any side, with M3 screws and nuts through its base holes. **Not tape
   alone.**
3. Cut two pieces of **red** hook-up wire, each long enough to reach from
   the box down to the lower plate's rear (about 25 cm), strip both ends,
   and put one in each of the contact's two screw terminals. Bring them out
   through the cable entry and zip-tie them inside the box so a tug can't
   pull them out.

✅ **Check (meter on continuity):** button **released** → the two wires
**beep**. Button **pressed** → **no beep**. Leave it pressed.

---

## 7. Finish the chassis (Amazon box)

1. **Wheels:** push a 65 mm wheel from the SazkJere set onto each FIT0450
   shaft.
   ✅ **Check:** the wheel goes on straight and doesn't wobble or slip when
   you hold the wheel and turn the motor. DFRobot sells the FIT0450 as a
   "TT motor with encoder", but we could not confirm the fit in advance.
   **If it doesn't fit, stop and tell me.**
2. **Measure** the distance between the centres of the two tyres (the
   **track**) and the wheel diameter. Write both down; they go into the
   config later (`VehicleConfig::track_width_m`, `wheel_diameter_m`;
   defaults 0.150 and 0.066 m).
3. **Caster:** screw it under the nose on the centre line. Put the car on
   a table. If the nose sits **low**, add nylon spacers (Pawfly kit) between
   the caster and the plate until the plate is **level or slightly
   nose-down**.
   ✅ **Check:** all three wheels touch the table, the plate is level (a
   phone level app helps), and the caster swivels freely.
4. **Pillars:** stack Pawfly male-female standoffs to about **40–50 mm** at
   each corner of the lower plate. Don't fit the upper plate yet.
5. **Line sensors** (3 DUTTY boards): they hang under the nose in a row
   across the car, **24 mm apart** centre to centre, the middle one on the
   centre line, the black two-eyed sensor facing the floor. Drill three
   3 mm holes in the plate to match each board's mounting hole. Hang each
   board on stacked standoffs so the sensor face is about **5 mm above the
   floor**. Keep the trimmer screws accessible; you won't use them.
6. **Batteries:** the two **3 × AA** holders on the lower plate near the
   rear axle (foam tape plus a zip tie each).
7. **L298N:** on two short standoffs or foam tape on the lower plate, near
   where the Wagos will sit, heatsink up. **Pull off its ENA and ENB
   jumpers** (the two little caps next to the IN pins; keep them in a bag).
   Leave the **5 V regulator jumper on**.
8. **Power bank:** on the lower plate near the rear too, strapped down
   with zip ties.
9. **Upper plate** on the pillars, screwed down with the kit's screws.
10. **Pi:** in its case (lid off), stuck to the upper plate with foam tape
    plus a zip tie.
11. **Car breadboard** (the ELEGOO 830-point one) on the upper plate, foam
    tape on its back, near the nose.
12. **ToF (VL53L1X):** on the front edge of the upper plate, looking
    forward, nothing in front of it (foam tape).

✅ **Check:** pick the car up and shake it gently. Nothing moves. Roll it
by hand: it rolls straight.

---

## 8. Logic wiring on the car breadboard (no cells in, nothing powered)

Push the **CAR** Pico into the car breadboard so it straddles the centre
gap, USB end at the edge.

### 8a. Rails

* Pico **pin 36 (3V3 OUT)** → the **3V3** rail.
* Pico **pin 38 (GND)** → the **GND** rail.
* **Do not** connect pin 39 (VSYS) or pin 40 (VBUS) to a rail.

✅ **Check (meter on continuity):** 3V3 rail to GND rail does *not* beep.

### 8b. Status lamps (ELEGOO LEDs)

For each LED: Pico pin → **330 Ω** → LED **long** leg; LED short leg → GND
rail.

| Lamp | Pico pin |
|---|---|
| Green | 9 (GP6) |
| Yellow (amber) | 10 (GP7) |
| Red | 11 (GP8) |

### 8c. Encoder dividers (4 of them)

The encoders put out 5 V and the Pico only takes 3.3 V, so each signal
goes through a divider: **encoder wire → 3.3 kΩ (orange-orange-red) →
Pico pin**, and from that same Pico pin **4.7 kΩ (yellow-violet-red) →
GND rail**.

| Signal | Pico pin |
|---|---|
| Left encoder A | 14 (GP10) |
| Left encoder B | 15 (GP11) |
| Right encoder A | 16 (GP12) |
| Right encoder B | 17 (GP13) |

*Left/right as seen from behind the car, looking forward.*

### 8d. Encoder cables

For each motor's 4-pin cable: **encoder +** → Pico **pin 40 (VBUS)**,
**encoder GND** → GND rail, **A** and **B** → the free ends of that side's
3.3 kΩ resistors.

✅ **Check:** plug only the CAR Pico's USB into the laptop. Turn a wheel
slowly by hand while measuring Pico pin 14 (then 15, 16, 17) to GND. It
flips between about **0 V** and **2.5–3.1 V**. **Anything above 3.3 V:
unplug at once, a divider is wrong** (§12). Unplug USB.

### 8e. L298N control pins and the two safety pull-downs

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

The two 10 kΩ resistors are a safety part: if the Pico freezes, resets or
loses power, they pull ENA/ENB low and the motors switch off. Don't leave
them out. Do **not** connect the L298N's **5V** screw terminal to
anything.

### 8f. ToF sensor

Second STEMMA QT cable into the VL53L1X: red → 3V3 rail, black → GND rail,
**blue (SDA) → pin 4 (GP2)**, **yellow (SCL) → pin 5 (GP3)**.

### 8g. Line sensors

Each DUTTY board, with female-to-male jumpers: **VCC → 3V3 rail, GND → GND
rail, AO → Pico pin. Leave DO unconnected.** **Never** power them from 5 V.

| Sensor | Pico pin |
|---|---|
| Left | 31 (GP26) |
| Centre | 32 (GP27) |
| Right | 34 (GP28) |

### 8h. UART to the Pi (Pi off)

Female-to-male jumpers from the Pi's header pins to the breadboard:

| CAR Pico pin | Pi 5 header pin |
|---|---|
| 1 (GP0, TX) | 10 (GPIO15, RXD) |
| 2 (GP1, RX) | 8 (GPIO14, TXD) |
| 3 (GND) | 6 (GND) |

TX goes to RX and RX to TX; that crossing is correct.

✅ **Check:** plug only the CAR Pico's USB into the laptop. The 3V3 rail
reads about **3.3 V**, and the **red LED flashes** (no commands, so the
Pico holds the motors off). Unplug USB.

---

## 9. Motor power (no cells in, E-stop pressed)

All of this sits on the lower plate. Use the **hook-up wire** for every
link (jumper pins don't hold in Wagos or screw terminals). Wago: lift the
lever, push the stripped wire (~11 mm) in fully, close the lever, tug.

```
 holder A (−) ─────────────────────────────────────────────► GND_M
 holder A (+) ─► W1 ◄─ holder B (−)          (series join)
 holder B (+) ─► W2 ─► fuse holder (3 A slow-blow) ─► E-stop ─► VBAT_SW
```

| Wago | Type | Wires in it |
|---|---|---|
| W1 series join | 221-413 | holder A red, holder B black |
| W2 battery + | 221-413 | holder B red, one lead of the fuse holder |
| W3 fuse → E-stop | 221-413 | other fuse-holder lead, E-stop wire 1 |
| VBAT_SW | 221-415 | E-stop wire 2, C1 +, D1 band end, red wire to L298N +12V, red wire to the breadboard (PC817 sense) |
| GND_M (a) | 221-415 | holder A black, C1 −, D1 plain end, black wire to L298N GND, link to GND_M (b) |
| GND_M (b) | 221-413 | link from GND_M (a), black wire to PC817 pin 2, black wire to the car breadboard's GND rail |

1. **Fuse:** put a **3 A slow-blow** fuse in the holder and close it.
2. **Series join:** holder A red + holder B black into **W1**.
3. **Battery +:** holder B red + one fuse-holder lead into **W2**.
4. **Fuse → E-stop:** the other fuse-holder lead + E-stop wire 1 into
   **W3**.
5. **VBAT_SW:** E-stop wire 2 into the 5-way Wago.
6. **Battery −:** holder A black into **GND_M (a)**. Link GND_M (a) to
   GND_M (b) with a short black wire.
7. **C1 (100 µF):** long leg (+) into VBAT_SW, the leg on the stripe side
   (−) into GND_M (a).
8. **D1 (P6KE12A):** the end with the **band** into VBAT_SW, the other end
   into GND_M (a). Backwards, it would short the battery and blow the fuse,
   so double-check the band.
9. **L298N power:** red wire VBAT_SW → L298N **+12V** screw terminal; black
   wire GND_M (a) → L298N **GND** screw terminal. Loosen, push in, tighten,
   tug.
10. **Motors:** left motor's 2-pin cable → **OUT1** and **OUT2**; right
    motor's → **OUT3** and **OUT4**. (If a wheel later turns the wrong way,
    that's fixed in software, not by swapping wires.)
11. **Motor-power sense (PC817 on the car breadboard).** The PC817 has a
    dot next to pin 1. Pin 1 anode, 2 cathode, 3 emitter, 4 collector.
    * Red wire from VBAT_SW → a breadboard row → **1 kΩ** → PC817 pin 1.
    * PC817 pin 2 → black wire → GND_M (b).
    * **1N4148** across pins 1 and 2, **band on pin 1**.
    * PC817 pin 4 → Pico **pin 26 (GP20)**. PC817 pin 3 → GND rail.
12. **One ground link:** black wire from the breadboard GND rail to
    GND_M (b).
13. Tidy: zip-tie the power wires to the plate, away from the encoder and
    sensor wires.

✅ **Check (meter, still no cells):**
* E-stop **pressed**: W2 to VBAT_SW is **open** (no beep).
* E-stop **released**: W2 to VBAT_SW **beeps** (through the fuse).
* VBAT_SW to GND_M: **no short** (a brief beep as C1 charges is fine).
* Press the E-stop in again.

---

## 10. First power-up on the test stand (wheels in the air)

1. Car on the two wood blocks, wheels free. E-stop **pressed**.
2. Six charged NiMH cells into the two holders (3 each, check the + marks).
   ✅ **Check:** nothing moves, nothing gets warm. Meter from W2 to GND_M:
   **7–8.5 V** (about 3.6–4.2 V means the series join is wrong). VBAT_SW:
   **0 V**.
3. **Release** the E-stop.
   ✅ **Check:** VBAT_SW reads the battery voltage. The L298N's power LED
   lights. The wheels **still don't move** (the Pico has no commands and
   keeps the motors off).
4. Press the E-stop again.

---

## 11. Bring-up with the Pi (still on the stand), then the track

Power: the Pi from the **power bank** (USB-C), the CAR Pico by micro-USB
**from the Pi**. Each step has its own check (`ASSEMBLY.md` §5); we'll do
these live together.

1. **Link:** `sg-controld -d /dev/ser1 --vehicle` and `sg-telemetryd` on the
   Pi (`docs/QNX.md`). The console shows the car link `alive`, no CRC
   errors.
2. **Line sensors:** the three bars move when you pass white card and black
   tape under the nose. Raise or lower the boards (standoffs) until white
   and tape read far apart, then enter the white/black values (Diagnostics
   view).
3. **ToF:** a hand in front of the nose shows in "Range ahead".
4. **Encoders:** turning a wheel forward by hand shows a **positive** speed.
   If not, flip `kEncFlip` for that side.
5. **Motors** (cells in, E-stop released, small demand): both wheels turn
   **forward**. If one turns backward, flip `kMotorFlip` for that side.
6. **E-stop:** pressing it stops both wheels at once and the console shows
   E-STOP within 100 ms.
7. **Watchdogs:** stopping `sg-controld` stops the wheels within 200 ms.
   Then, with a wheel turning, send `H` on the CAR Pico's USB console from
   the laptop: the Pico freezes, its hardware watchdog resets it, and the
   wheels stop within about 250 ms.
8. **Weather unit:** RWU into the laptop, bridge running with `--rwu`. The
   car's console shows the weather unit `alive`; unplugging it makes it
   stale after 2 s.
9. **Config:** enter the measured track and wheel diameter (§7 step 2).

**Track:** 25 mm matte black gaffer tape on a light floor or white poster
board: two straights about 1.5 m joined by curves about 0.5 m radius (no
tighter than 0.4 m). The cardboard-box obstacle goes on a **straight**:
the distance sensor can't see around curves.

✅ **Final check:** off the stand, on the line, low demand first. The car
follows the line and stops for the box.

---

## 12. Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| No `SUCCESS` when flashing, or the Pico doesn't appear | Charge-only USB cable, or BOOTSEL not held | Use a data cable; hold BOOTSEL while plugging in |
| Red LED flashes and never stops on the stand | Normal until QNX is talking to the Pico | Start `sg-controld` (§11) |
| Encoder pin above 3.3 V | Divider resistors swapped (4.7 k in series) | 3.3 kΩ in series, 4.7 kΩ to GND |
| Encoder pin never changes | Encoder + not on VBUS, or A/B wires mixed up with power | Recheck the labels on the motor's board (§6a) |
| Encoder speed negative going forward | Motors face opposite ways | Software flag `kEncFlip`, not the wires |
| Wheel turns backwards | Same | Software flag `kMotorFlip` |
| Battery reads 3.6–4.2 V | Holders not joined in series | W1 must hold holder A red and holder B black |
| Fuse blows at power-on | TVS diode backwards, or a short VBAT_SW–GND_M | Cells out, check D1's band and the Wagos |
| Console shows E-STOP with the button released | Fuse blown, series join wrong, cells flat, or PC817 wiring | Measure VBAT_SW; check PC817 orientation (dot = pin 1) |
| Line bars don't change between white and tape | Sensors too high or too low, or wired to DO | Use AO; change the standoffs; recheck in Diagnostics |
| A wheel stops on its own after half a second | Stall cut: wheel blocked or motor wired wrong | Free the wheel; check motor leads |
| Wheels never move, link fine | ENA/ENB jumpers still on, or EN wires swapped with IN | Jumpers off; check the §8e table |
| Pi warns about the power supply | Normal on a 5 V 3 A bank | Nothing to do; the Pico needs far less |
| Weather unit not `alive` | Wrong port in `--rwu`, or charge-only cable | Check the port (COMx on Windows); try the other data cable |
