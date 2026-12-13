# Vehicle architecture (revision 4)

StormGuard is a small autonomous car that drives a taped track under QNX
8.0 and adapts its speed and acceleration limits to the road-weather risk
it estimates. The weather sensing lives in a separate, stationary Roadside
Weather Unit (RWU), so water and ice never come near the car's
electronics.

Status as of 2026-12-14: designed, simulated and unit-tested on a Linux
host; the QNX binaries build with SDP 8.0 and run in an x86_64 QNX VM and
on the car's Raspberry Pi 5. The car is built and drives under QNX; the
hardware tests run so far and the acceptance criteria this document is
measured against are in `docs/VERIFICATION.md`. Parts:
`hardware/PURCHASING_GUIDE.md` §0.

## 1. The three physical pieces

```
   ┌──────────────── Roadside Weather Unit (RWU) ────────────────┐
   │ Pico 2 #2: BME280 (air), DS18B20 (surface contact), YL-69    │
   │ film probe, on a ceramic road tile. No IR thermometer.       │
   │ Water, spray and the freezer tile stay here.                 │
   └───────────── USB ──► laptop: sg-bridge forwards frames ──────┘
                                     │  Wi-Fi / Ethernet, TCP :7601
                                     ▼
   ┌──────────────────────────── Car ────────────────────────────┐
   │ Raspberry Pi 5, QNX 8.0                                      │
   │   sg-controld   SCHED_FIFO 40, 50 Hz timer pulses            │
   │     ControlCore: estimator → hazard → envelope → supervisor  │
   │                  → line follower → obstacle governor →       │
   │                  wheel-speed controllers                     │
   │   sg-telemetryd NDJSON :7600 for the console                 │
   │        │ UART 115200, COBS + CRC-16, 50 Hz both ways         │
   │ Pico 2 #1 (I/O + safety MCU)                                 │
   │   2 encoders, 3-channel line sensor, VL53L1X ToF,            │
   │   L298N motor driver (PWM), E-stop sense, lamps,             │
   │   200 ms command watchdog + 250 ms RP2350 hardware watchdog  │
   │ L298N enable pull-downs: Pico reset or unpowered → off       │
   │ 2 × DFRobot FIT0450 TT gearmotors with quadrature encoders   │
   │ on a two-deck plywood chassis, caster at the nose            │
   │ Latching E-stop in series with the 6×AA NiMH motor battery   │
   └──────────────────────────────────────────────────────────────┘
```

* **Test stand.** Two wood blocks under the deck lift both wheels clear of
  the table. Every timing, watchdog, envelope and fault-injection
  measurement is taken here first, where the car cannot run away.
* **Track.** 25 mm matte black gaffer tape on a light floor or poster board:
  an oval with one straight long enough to reach the envelope's cap, a
  box placed on the straight as the obstacle.

## 2. Why this split

| Decision | Reason |
|---|---|
| Weather sensors off the car (RWU) | Keeps water, ice and a freezer-cold tile away from the Pi, Pico, battery and motor driver. It also matches how road-weather data really reaches cars: from roadside stations (V2I). The car treats it as a remote, fallible source. |
| RWU data over the network, not the safety link | The UART link carries only what the car needs to stop safely. Weather is advisory to the envelope; if it goes stale the envelope falls back to a conservative assumed road, it never blocks control. |
| Line following with a reflectance array, no camera | Deterministic, 1 kHz-capable, a few microseconds of CPU, trivially explainable. A camera adds a vision stack and lighting sensitivity for no benefit here. No SLAM, LiDAR or ROS 2 (see `docs/DECISIONS.md` D19). |
| One forward ToF sensor for obstacles | Enough to stop for an object on the track; gives a measured distance that the envelope's stopping distance can be checked against. **Limitation:** it looks straight ahead (27° cone), so an object around a 0.5 m curve is seen only at close range. The curve slow-down helps but does not guarantee a stop there; the demo places the box on a straight (simulation finding, 2026-12-04). |
| L298N driven by PWM, with enable pull-downs | Cheap, in stock in Canada, screw terminals. If the Pico hangs, its hardware watchdog resets it within 250 ms and the 10 kΩ pull-downs switch both bridges off. It has no current limit, so a stall is cut after 0.5 s and a 3 A fuse backs it up (D24). The Motoron (own timeout, VIN sensing) is supported as `car_motoron` but was not ordered (shipping cost). |
| Separate motor battery | Motor current and E-stop transients stay off the Pi's supply. The Pi runs from a USB-C power bank. |

## 3. Safety layers (outermost first)

| # | Layer | Trips on | Action | Independent of |
|---|---|---|---|---|
| 1 | Latching E-stop on the deck | Button pressed | Opens the motor battery line; motors lose power | All software |
| 2 | 3 A slow-blow fuse; cells out for storage | Short / overload | Removes motor power | All software |
| 3 | RP2350 hardware watchdog + L298N enable pull-downs | Core 0 loop stalls 250 ms, or the Pico resets or loses power | Pico resets; GPIOs float; pull-downs switch both bridges off | Pi, Pico firmware |
| 4 | McuSafety stall cut | Wheel driven > 65 % but not turning for 0.5 s | Drive cut until QNX releases | Pi |
| 5 | Pico command watchdog and sequence window | No accepted frame from the Pi for 200 ms (duplicates, old or out-of-window sequence numbers are not accepted) | Ramps PWM to 0, lamps flash red; re-enables only after 5 in-order stop commands | Pi |
| 6 | Pico core-1 heartbeat | Sensor core stalls 1 s | All sensor channels flagged invalid | Pi |
| 7 | QNX supervisor and operating-mode latch | Link loss or MCU failsafe, E-stop sense, driver fault, stale sensors, line lost (AUTO), operator lost (MANUAL) | Mode ladder to SAFE STOP / E-STOP with a reason; STOPPED and disarmed until the operator arms again (`docs/OPERATING_MODES.md`) | — |
| 8 | Obstacle governor | ToF distance inside the envelope's stopping distance + margin | Caps speed so the car can stop before the object | — |
| 9 | Adaptive envelope | Estimated risk | Lowers the speed and acceleration caps | — |

Layers 1–6 do not depend on QNX being right. Layers 7–9 are where the
QNX design is shown and measured.

## 4. Control on the car (QNX, 50 Hz)

1. **Estimator.** Fuses the car frame (wheel speeds, line sensor, ToF,
   power sense) and the latest RWU frame (air, surface, film). Each RWU
   channel carries its age; beyond 5 s it is stale and its confidence
   falls to zero.
2. **Hazard engine.** Unchanged from the bench design: explainable factor
   sum, icing prediction from the surface trend, film-freeze detector.
3. **Envelope.** `compute_envelope()` turns the assessment into an assumed
   friction μ and from it a speed cap and an acceleration limit. Stale or
   missing weather → confidence 0 → the uncertainty penalty pushes μ to
   the ice value. Policy `predictive` (default) or `reactive` (baseline).
4. **Supervisor.** Mode ladder NORMAL → CAUTION → RESTRICTED → DEGRADED →
   SEVERE → SAFE STOP → E-STOP with explicit reasons.
5. **Line follower.** Position −1…+1 from the 3 reflectance channels
   (weighted centroid after per-channel calibration). PD steering gives a
   differential term; forward speed is reduced with |position| so curves
   are taken slower, and steering respects a lateral-acceleration limit
   scaled by the assumed grip. A line gap up to 150 ms is coasted; then the
   car searches toward the last-seen side at 25 rpm; after 900 ms →
   SAFE STOP (`line_lost`), latched. In MANUAL the operator's request
   replaces line following; everything below still applies.
6. **Obstacle governor.** Stopping distance at the current speed is
   `v²/(2·a_env) + v·t_latency`, with `a_env` the envelope's acceleration
   limit in m/s². The speed cap is the largest speed whose stopping
   distance fits in `d_tof − margin`. Below `margin` the car holds still
   (`obstacle`), and resumes when the path is clear for 1 s.
   With no echo at all (open space, the sensor's "signal fail"), the car
   Pico reports the path clear for 1 m only, an estimate kept short on
   purpose; a sensor that stops answering is still "range unusable" and
   caps the car at 40 rpm (`range_fail_cap_rpm`). Changed 2026-12-14 after
   the indoor track read "unusable" whenever nothing was near.
7. **Wheel controllers.** Two PI + feed-forward loops (the existing
   controller, one per wheel) with the envelope's acceleration limit
   applied to the forward command.

## 5. Two-wheel kinematics used

* Wheel Ø 66 mm (the 65 mm TT wheel, `wheel_diameter_m` 0.066, estimate
  until measured) → 0.2073 m per revolution; 1 rpm = 3.46 mm/s.
* Motor: DFRobot FIT0450, 120:1 gearbox; encoder 8 pulses per motor
  revolution per channel (DFRobot wiki), ×4 quadrature decode →
  8 × 4 × 120 = 3840 counts per wheel revolution (`SG_COUNTS_PER_REV` in
  `car.cpp`). One retailer lists 16 pulses; test T6b measures it.
* No-load ≈ 160 rpm at 6 V (DFRobot spec), so the car tops out near
  0.55 m/s unloaded. The configured cap is 110 rpm (0.38 m/s).
* Measured values replace these at start-up with `--wheel-mm` and
  `--track-mm` (`docs/hardware/INTEGRATION_GUIDE.md` §1).
* Track width (wheel centre to centre) is measured after assembly and set
  with `--track-mm` (default `VehicleConfig::track_width_m` 0.15 m, estimate).

## 6. What the car does not claim

* It does not measure friction. μ values are assumptions per road class.
* The RWU tile is not the track. The demo says "road weather reported by
  the roadside unit" and the car reacts to it, exactly as a real car would
  to a station a few hundred metres ahead.
* Obstacle detection is one narrow ToF beam straight ahead (27° field of
  view). It will miss thin or very dark objects and anything to the side. A covered or dirty lens
  reads as "clear to 1 m", not as a fault.
