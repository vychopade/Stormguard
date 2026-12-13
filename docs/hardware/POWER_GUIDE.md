# Power guide

How StormGuard is powered, why each part was chosen, and the exact order to
switch things on and off. Every figure is marked **(datasheet)** with its
source, **(estimate)** when it is our own reasoning, or **(measure)** when it
must be checked on your parts. Nothing here has been measured yet
(2026-12-04). Wiring details: [`WIRING_GUIDE.md`](WIRING_GUIDE.md) §5–6;
diagram: [`img/wiring-power.svg`](img/wiring-power.svg).

## 1. Architecture: three separate supplies

```
 ┌──────────── car ─────────────────────────────────────────────────────────┐
 │                                                                          │
 │  USB-C power bank 5 V 3 A ──USB-C──► Raspberry Pi 5 ──USB-A→micro-USB──► │
 │                                       (QNX)             car Pico 2 #1    │
 │                                                          ├─ 3V3(OUT) ─► ToF, 3 line sensors
 │                                                          ├─ GPIO ─────► 3 LEDs, L298N logic inputs
 │                                                          └─ VBUS 5 V ─► 2 encoders
 │                                                                          │
 │  6 × AA NiMH ─► fuse T3A ─► E-STOP (NC) ─► VBAT_SW ─┬─► L298N VS ─► 2 motors
 │  (7.2 V nom.)                                       ├─ C1 100 µF, D1 TVS
 │                                                     └─► 1 kΩ ─► PC817 LED (E-stop sense)
 └──────────────────────────────────────────────────────────────────────────┘
 ┌──────────── roadside unit ───────────────┐
 │ laptop USB ─► RWU Pico 2 #2 ─► BME280, DS18B20, YL-69 │
 └──────────────────────────────────────────┘
```

Why separate: motor start-up and stall currents, and the E-stop opening
under load, cause voltage dips and spikes. Keeping the motors on their own
battery means those never reach the Pi or the Pico supply. The E-stop
removes **only** motor power, so QNX keeps running and can report the stop.

## 2. Budgets

### 2.1 Motor side (6 × AA NiMH)

| Item | Figure | Source |
|---|---|---|
| Battery voltage | 8.4 V just off the charger, 7.2 V nominal, about 6.0 V empty (1.0 V/cell) | NiMH chemistry (estimate) |
| Capacity | about 2000 mAh (whatever your cells say) | cell label (measure) |
| FIT0450 no-load current | 0.17 A at 6 V | DFRobot wiki (datasheet) |
| FIT0450 stall current | 2.8 A (at 6 V) | DFRobot wiki (datasheet) |
| FIT0450 voltage range | 3–7.5 V, rated 6 V | DFRobot wiki (datasheet) |
| Running current on the track | 0.3–0.6 A per motor | estimate |
| L298N rating | 2 A continuous per bridge, 3 A non-repetitive peak; total drop about 2 V at 1 A | ST L298 datasheet |
| L298N on-board logic | 78M05 regulator from VS, ~30 mA incl. power LED | estimate |
| PC817 LED | (7.2 V − 1.2 V) / 1 kΩ ≈ 6 mA | Ohm's law |
| **Normal total** | **about 0.6–1.2 A** | estimate |
| **Worst case** (both wheels stalled at full PWM) | up to about 4–5 A for ≤ 0.5 s (cut by the firmware stall detector), limited further by cell resistance and the L298 drop | estimate |
| Runtime per charge | about 1.5–3 h of driving | estimate from 2000 mAh |

**Is the L298N adequate?** For normal running, yes: 0.3–0.6 A per channel
against 2 A continuous. A stall (2.8 A) exceeds its continuous rating, so
`McuSafety` cuts a wheel that is driven above 65 % but not turning for
**0.5 s** (`car_safety_config()` in `car.cpp`). The L298N has **no current
limit** of its own; the stall cut is the overload protection and the fuse
is the short-circuit protection.

**Motor voltage.** The L298N's bipolar outputs drop about 2 V, so fresh
cells give the motors about 6.4 V at full PWM and nominal cells about
5.2 V. That is inside the FIT0450's 3–7.5 V range. The `car` (L298N) build
does **not** measure battery voltage or cap the average voltage (that
feature exists only in the unordered Motoron build); the speed loop's
110 rpm cap keeps the average duty well below 100 % in normal driving.

**Low battery.** The L298N's own 5 V logic comes from a 78M05 regulator
fed from VS. That regulator needs roughly 1.5–2 V of headroom (estimate),
and the L298's logic supply minimum is 4.5 V (ST datasheet), so below
about **6.5 V at VS** the driver's logic can drop out. **Recharge when the
resting battery voltage (motors stopped, E-stop released) falls to about
7.0 V** (≈1.17 V/cell, estimate). Test T10 measures the 5V terminal under
load once so you know your margin.

### 2.2 Fuse and TVS

> **As built (2026-12-10):** the prototype car runs **without the fuse**,
> on 6 × alkaline AA cells (no suitable fuse was available locally); the
> fuse is still the recommended build. Without it, a short is limited only
> by the cells, so keep the E-stop within reach.

* **Fuse T3A 250 V, 5 × 20 mm, time-lag** (BOJACK pack, in the Littelfuse
  01500274Z in-line holder). A time-lag fuse carries short motor start and
  stall pulses (a 4–5 A, 0.5 s pulse does not open it) but opens within
  milliseconds on a dead short (the IEC 60127-2 time-lag curve opens at
  10 × rated current within tens of milliseconds; typical, check the pack's
  sheet). It protects the wiring and the cells, not the motors.
* **TVS P6KE12A** across VBAT_SW–GND_M: 10.2 V stand-off, starts conducting
  at about 11.4 V (Vishay datasheet). It clamps the spike when the E-stop
  opens with the motors running and when the motors are reversed under
  load. Fresh NiMH at 8.4 V is well below its stand-off.
  ⚠️ This is also why you must **never connect a 12 V supply** to VBAT_SW:
  the TVS would conduct and the fuse would blow.
* **C1 100 µF 35 V** at the same Wagos: local energy for PWM current
  pulses and a softer edge for the E-stop transient. The L298N module also
  has its own flyback diodes on OUT1–OUT4 (🔍 check: the common red module
  has eight; look for eight small black diodes near the outputs).

### 2.3 Logic side (power bank → Pi → Pico)

| Load | Current | Source |
|---|---|---|
| Raspberry Pi 5 under QNX, StormGuard running | about 0.6–1.5 A at 5 V (3–7 W) | estimate; QNX docs list a 5.1 V 3 A supply |
| Car Pico 2 + its 3.3 V loads + encoders, from the Pi's USB port | < 200 mA | estimate below |
| — Pico 2 itself | ~20–30 mA | estimate |
| — 3 × TCRT5000 boards at 3.3 V (IR LED + indicator LED each) | ~15–25 mA each, ~45–75 mA total | estimate; depends on the board's resistors (measure) |
| — VL53L1X | ~20 mA while ranging | estimate |
| — 3 lamps (from GPIO pins, not the 3V3 rail) | ~4 mA each, at most 2 lit | Ohm's law, 330 Ω |
| — 2 FIT0450 encoders at 5 V (VBUS) | ~10–20 mA each | estimate |
| **Pico 3V3(OUT) rail** | about 70–100 mA of its 300 mA rating | Pico 2 datasheet: 300 mA recommended max |

* The **Pi 5 limits its USB ports to 600 mA in total** when it is not on a
  5 V 5 A supply (Raspberry Pi documentation). The Pico needs well under
  that, so the 3 A power bank is enough. The Pi may print a power-supply
  warning; it is harmless here.
* The **power bank must not switch off at light load**. Banks cut out below
  roughly 50–100 mA (estimate); the Pi draws far more, so this only matters
  if you leave the bank plugged into the Pico alone. Do not do that.
* **Roadside unit:** powered by the laptop's USB port. BME280 < 1 mA,
  DS18B20 ~1.5 mA while converting, YL-69 board a few mA for 2 ms every
  100 ms (switched by GP21). Trivial.

### 2.4 Is the power bank suitable?

Requirement: USB-C output **5 V 3 A** (15 W), ≥ 10 000 mAh, light enough
to carry (≤ ~250 g, estimate). A 5 V 3 A bank powers the Pi 5 with its USB
limited to 600 mA, which is enough here. A bank that only offers 5 V 2 A
may cause the Pi to throttle or reset under load: 🔍 read the label for
"5V⎓3A". Use a cable rated for 3 A.

## 3. Grounding and interference

* **One star point.** Motor ground (GND_M) and logic ground (breadboard
  rail) meet at exactly one wire (`WIRING_GUIDE.md` §6). Motor current
  never flows through logic ground wires, so it cannot shift the ADC or
  encoder levels.
* **Short, twisted motor leads.** Twist each motor's two wires together
  (a few turns per 10 cm) and route them along the lower plate, away from
  encoder, I²C and line-sensor wires. Cross other wires at right angles.
* **20 kHz PWM** (`analogWriteFreq(20000)` in `car.cpp`) keeps switching
  noise above hearing and well away from the 50 Hz control rate.
* **Encoder dividers** also reduce noise pick-up (the 4.7 kΩ to ground
  makes the input low-impedance).
* **Brownout prevention:** the Pi and Pico never share a supply with the
  motors; C1 buffers PWM pulses on the motor side; recharge the cells at
  ~7.0 V (§2.1); use a 3 A USB-C cable for the Pi. If the Pico resets when
  the motors start, see `TROUBLESHOOTING.md` §7.

## 4. Emergency power cut-off

The **Omron A22E-M-01** has one normally-closed contact in series with the
motor battery, after the fuse. Pressing it (push-lock) opens the contact:
VBAT_SW drops to 0 V and the L298N loses motor power **whatever the
software does**. Twist to release.

* The PC817 sees VBAT_SW disappear; the Pico reports `estop_sense`; QNX
  latches **E-STOP**. After the button is released and a 2 s hold
  (`estop_recover_hold`, `config.hpp`) the car is STOPPED and disarmed; it
  drives again only after ARM and a mode select in the console.
* The E-stop does **not** switch off the Pi or the Pico (on purpose: they
  keep logging and can show why the car stopped). To switch the whole car
  off, follow §6.
* GP20 HIGH has four causes, all treated as E-stop: button pressed, fuse
  blown, holders not joined, battery flat.

## 5. Safe power-on sequence

Do it in this order every time. Each step has a visible check.

| # | Action | Check |
|---|---|---|
| 1 | Car on the **test stand** (wheels clear) for every session until T15 in `COMPONENT_TESTING.md` has passed. E-stop **pressed in** (locked). | Button is down |
| 2 | Cells in the holders (3 + 3, observe +/−). | Meter: W2 to GND_M 7.0–8.5 V; VBAT_SW 0 V |
| 3 | Plug the power bank into the Pi (USB-C). | Pi red/green LEDs; after about a minute `ping qnxpi.local` answers |
| 4 | The car Pico gets power from the Pi's USB. | Red lamp **flashes** (failsafe: no commands yet) |
| 5 | Start StormGuard on the Pi (`QNX_DEPLOYMENT.md` §9). | `cat /dev/stormguard/state` prints a mode; lamp pattern changes |
| 6 | Laptop: start the bridge (and the roadside forwarder). | Console shows **HARDWARE**, link `alive`, 0 CRC errors |
| 7 | Release the E-stop. | Console: E-STOP clears after the 2 s hold; mode STOPPED, disarmed; wheels still |
| 8 | Speed slider low, **ARM**, then **Manual** and hold W gently (or **Line following** if started with `--stand`). | Wheels turn forward, both the same way |

## 6. Safe shutdown sequence

| # | Action |
|---|---|
| 1 | Select **Stopped** in the console (or Space); wait until the wheels stop. |
| 2 | **Press the E-stop.** |
| 3 | Stop StormGuard on the Pi (`QNX_DEPLOYMENT.md` §9, "Stop"). The Pico's red lamp starts flashing (failsafe). |
| 4 | On the Pi as root: `shutdown`. Wait until the green activity LED stops blinking (about 10–20 s, estimate). |
| 5 | Unplug the Pi's USB-C. |
| 6 | **Take one cell out** of a holder for storage and transport (the holders have no switch; a cell out guarantees no motor power even if the E-stop is accidentally released). |
| 7 | Charge the NiMH cells and the power bank for the next session. |

Pulling power from a running QNX system without `shutdown` can corrupt
files being written (for example a `.sglog`); the QNX image itself is
usually fine, but keep a spare copy of the SD card image (it is the file
you flashed).

## 7. What can damage what (summary)

| Mistake | Result | Prevented by |
|---|---|---|
| 5 V on a Pico/Pi GPIO | Pin or chip destroyed | Dividers on the encoders; line sensors on 3V3; this guide's checks |
| Motor wired to a GPIO | Pico destroyed | Motors only on OUT1–OUT4 |
| L298N "5V" terminal joined to Pi/Pico 5 V | Back-powering, possible damage | Leave the terminal empty |
| TVS diode backwards | Dead short → fuse blows | Band to VBAT_SW; fuse |
| Battery polarity reversed | L298N damage | Fuse + TVS conduct and blow the fuse first (likely, not guaranteed); check polarity with the meter before releasing the E-stop |
| Wheel held at full power | Motor and L298N overheat | 0.5 s stall cut; fuse for shorts |
| Motor current through breadboard | Melted contacts | Wagos and screw terminals only |
| Alkaline AA cells | Voltage sags above 1 A; the car slows and the L298N logic can drop out | NiMH only |
