# Decision record

Each entry gives the decision, the alternatives considered, and the reason.
The date is when the decision was made (2026-12-03 unless noted).

### D1. A stationary road-tile bench, not a moving RC car
* **Alternatives:** an RC car chassis, or a pure simulation.
* **Why:** the hazard is a property of the road surface. A tile can be
  chilled outdoors (Edmonton in December), wetted and warmed on camera, with
  every sensor pointed at a known surface. A moving car makes the surface
  sensors meaningless and the demo fragile. The wheel shows the vehicle
  response (speed limiting, safe stop) without that.

### D2. QNX on a Raspberry Pi 5, with a Pico 2 as the I/O and safety MCU
* **Alternatives:**
  * Pi only, with sensors on the Pi's GPIO under QNX;
  * QEMU only;
  * an ESP32 in place of the Pico.
* **Why:**
  * Two independent processors give a real safety architecture. The MCU
    enforces a command watchdog and limits on its own if QNX stops.
  * Sensor drivers stay on a microcontroller, where they cannot disturb QNX
    timing. QNX then owns what it is good at: deterministic scheduling,
    message passing and isolation.
  * The Pico 2 costs $8.95 and its RP2350 has two cores: one for safety, one
    for slow buses.

### D3. UART + COBS + CRC-16, 50 Hz in both directions
* **Alternatives:** USB CDC, I2C or SPI between the boards, or CAN.
* **Why:**
  * It is a simple, inspectable link that the Pi 5's QNX serial driver
    supports.
  * COBS resynchronises after any error, and the CRC catches corruption.
  * The command stream doubles as the heartbeat.
  * At 115200 baud a sensor frame (about 40 bytes on the wire) takes about
    3.5 ms, which leaves room
    in a 20 ms period.
  * CAN would be more automotive but needs transceivers on both sides,
    adding cost and parts for no gain in the demo.

### D4. The safety logic is one portable C++17 core
* **Why:** the same `core/` code runs in unit tests, the simulator, replay
  and QNX. The firmware compiles the protocol and MCU-safety source files
  directly. Behaviour tested on a laptop is therefore the behaviour on the
  device. The core has no heap allocation in the cycle path, no exceptions
  on the hot path, and fixed-size, trivially copyable structs that can cross
  QNX IPC.

### D5. Explainable rules with additive factors, not a learned model
* **Alternatives:** an ML classifier on sensor features; a single fused
  "risk" threshold.
* **Why:**
  * There is no labelled data, and inventing some would be fabrication.
  * Rules can be stated, tested at their boundaries and explained on screen.
    The risk index is shown as a sum of named factors, and modes come from
    class rules, so a judge can see why the system acted.
  * The "AI creativity" angle is in prediction (trend extrapolation to the
    freeze point), redundancy reasoning and honest confidence, not in a
    black box.

### D6. No ice or friction claims
* **Why:** none of the sensors measures friction or the phase of water. The
  classes describe the conditions for ice. The top class is "Icing likely".
  Limitations are documented in `HAZARD_MODEL.md`.

### D7. Weather is advisory and outside the control loop
* **Alternatives:** fetch the forecast on QNX.
* **Why:**
  * Network I/O and TLS do not belong in the safety process.
  * The bridge acts like a telematics unit: it fetches Open-Meteo, caches to
    disk, and pushes a small forecast record that QNX accepts as advisory.
  * The forecast can raise caution but never lower it, and it expires
    after 3 h. With no network, the system runs on sensors alone and says so.
* **Deferred:** Environment Canada (ECCC) alerts. Their API schema could not
  be verified from this environment.

### D8. Two surface temperature sensors of different kinds
* **Why:** IR is fast but can be fooled by its mount, the lens or emissivity.
  A contact probe is slow but direct. The fusion uses their agreement as a
  health check. When they disagree, it takes the colder value and lowers
  confidence.

### D9. Pololu 25D 47:1 gearmotor with encoder *(revised by D14)*
* **Why:**
  * It is in stock at PiShop with an encoder ($29.95), so closed-loop speed
    control is real.
  * 160 rpm is a visible speed for a video.
  * Its 2.1 A stall exceeds the TB6612 rating. That is covered in firmware
    by slew limiting and stall cut-off, and documented.

### D10. MLX90632 as the purchasable IR sensor, MLX90614 kept as an option *(superseded by D15)*
* **Why:** the MLX90614 is the better-known part, but no Canadian in-stock
  listing could be verified (Elmwood Electronics has closed). The Adafruit
  MLX90632 is in stock at PiShop. Both are supported by build flag.

### D11. The dashboard is Preact + uPlot behind a Node bridge
* **Why:**
  * The bundle is small (99 kB JS) and uPlot handles 10 Hz streaming
    without dropping frames.
  * The bridge separates network concerns from QNX, serves the built
    files, holds 5 minutes of history for late-joining browsers, and
    allowlists commands.

### D12. Benchmarks are reported as distributions from per-cycle logs
* **Why:** the brief requires median, p95, p99 and max. Every cycle is
  logged with release, wake, decision and transmit times, and quantiles use
  nearest rank. No outliers are removed: the max is the max.

### D13. Apache-2.0 licence
* **Why:** it is OSI-approved, as the hackathon requires, and includes a
  patent grant, which suits automotive-adjacent code.

## Revision 2 (design review, 2026-12-03)

### D14. DRV8874 carrier with a hardware current limit, Pololu #4865 motor
* **Why:**
  * The motor stalls at 1.8 A (2.1 A for the older PiShop version). The
    TB6612 is rated 1.2 A continuous and only protected by firmware.
  * The Pololu #4035 DRV8874 carrier is rated 2.1 A continuous, regulates
    current in hardware (VREF divider → ~1.46 A, below stall), and has
    overcurrent, overtemperature and undervoltage protection with a FAULT
    output. Its current-sense output is reported to QNX (protocol v2).
  * #4865 is the exact current Pololu model with published specs; it has
    the same gear ratio and encoder, so no firmware constants change.
* **Rejected:** DRV8871 (no current-sense output to report, and needs a
  sense resistor to set the limit), keeping TB6612 with firmware-only stall
  protection.

### D15. MLX90614ESF-BCC IR sensor, with emissivity correction in the core
* **Why:** industrial range (ambient −40..85 °C, object −70..380 °C), 3 V,
  35° FOV with thermal-gradient compensation. The MLX90632 is a medical
  part characterised around body temperature, needs isothermal conditions,
  and is specified only from −20 °C ambient.
* The sensor stays at factory emissivity 1.0 (no EEPROM writes); the core
  corrects for ε and the reflected background in software, so the value is
  one tested function and one config number set by an ice-bath check.

### D16. Optocoupler for motor-power sense; fuse, TVS and bulk capacitor
* **Why:** a divider from 12 V gave 2.83 V nominal but no protection: a
  supply transient above ~14 V would exceed the GPIO's limit. A PC817
  isolates the 12 V side completely, and GP20 (a digital-only pin) is read
  as a clean logic level. The fuse protects wiring; the TVS and capacitor
  at the driver absorb the inductive kick when the E-stop opens under load.

### D17. Film-freeze detection (phase change), not only thresholds
* **Why:** a conductivity probe reads a frozen film as dry, so a threshold
  model would relax at the onset of icing. Tracking the film's conductivity
  collapse at ≤ 0.5 °C, with the latent-heat plateau as supporting
  evidence, turns the sensor's known blind spot into a detection. It is a
  physical signature, explainable in one sentence, and testable on the
  bench with a chilled tile and a spray bottle.
* **Status:** demonstrated in simulation (`film_freeze.scn`); to be
  validated on hardware (`docs/CALIBRATION.md` §5).

### D18. Dual-core firmware rules
* Core 0 (safety) never blocks on core 1: it try-locks the sensor snapshot
  and otherwise reuses the previous one.
* Core 1 publishes a heartbeat; if it stalls for 1 s every sensor is
  reported invalid, so QNX degrades rather than trusting frozen values.
* Both sides of the heartbeat use `millis()`. Comparing `micros()/1000`
  with `millis()` would have declared core 1 dead after 71.6 minutes, when
  the 32-bit microsecond counter wraps.
* Only core 1 uses the ADC; `analogRead` is not safe from two cores.
* The hardware watchdog (500 ms bench, 250 ms car) is fed only by core 0's 1 kHz loop.

### D19. A line-following car with a ToF sensor; no SLAM, LiDAR, camera or ROS 2
* **Why:** the judged qualities are QNX real-time behaviour, safety
  architecture and measured results. A reflectance array and one ToF
  sensor give deterministic, microsecond-cost perception that is easy to
  explain and to fault-inject. A camera or LiDAR stack would consume most
  of the 12 days and add perception uncertainty that has nothing to do
  with weather adaptation. ROS 2 would put a middleware between the
  design and QNX's own primitives, which are the point of the entry.
* **Revisit if:** the vehicle, envelope and timing work are all done and
  verified on hardware with days to spare.

### D20. Weather sensing on a stationary Roadside Weather Unit
* **Why:** water, spray and a freezer-cold tile must stay away from the
  car's electronics (owner requirement). Road-weather stations reporting
  to vehicles is also how this works in practice (V2I), so the split is
  realistic rather than a compromise. The car treats RWU data as remote and
  fallible: each channel has an age, and stale data drives the envelope's
  uncertainty penalty to the conservative side.

### D21. Motoron M2T256 instead of DRV8874 carriers
* **Why:** solderless (headers fitted), two channels on one I2C address,
  and its own command timeout gives a watchdog layer that is independent
  of the Pico and the Pi. Its "no power" flag is a second, independent
  E-stop sense.
* **Cost:** no hardware current limit or current sensing. Stall is
  detected from the encoders and cut within 0.5 s; a 3 A fuse protects
  the wiring.

### D22. Obstacle stopping uses the envelope's deceleration
* **Why:** the same assumed friction that limits speed also limits how
  hard the car may brake, so the stopping distance used for the obstacle
  governor grows on a wet or icy road. One model explains both
  behaviours, and the ToF log lets the stopping margin be measured.

### D23. Revision 4 final hardware: Motoron kept, two-deck TT chassis
* **Context:** revision 4 (2026-12-04) moved to an affordable TT-motor
  chassis with an L298N. The owner then asked for hardware current
  limiting and a watchdog that also covers a Pico that hangs with PWM
  running.
* **Decision:** Motoron M2T256 as the driver (its own 250 ms command
  timeout covers the hung-Pico case; enable pull-downs on an L298N do
  not). No affordable solderless driver with hardware current limiting
  was found (only the 14–20 A Motoron M2S/M2H have it), so current is
  limited by a 6 V average-voltage cap from the measured VIN, a 0.5 s
  stall cut in the car build, and the 3 A time-lag fuse. X2 Robotics
  two-deck 4WD chassis with two FIT0450 at the rear and a caster at the
  nose; DFRobot DFR0022 line sensors (3.3–5 V, connector fitted) at 24 mm
  pitch over 25 mm tape; the E-stop in an Omron one-hole box screwed to
  the top deck. The L298N stays as the `car_l298n` fallback build.
* **Cost:** about 90–130 CAD above the earlier revision-4 draft, and one
  cross-border order (Pololu).
* **Update 2026-12-04:** the X2 kit became unavailable before ordering;
  the Hiwonder 4WD aluminium chassis (RobotShop, 180 × 140 mm, TT motors
  1:120, extension bracket on 32 mm pillars) replaces it with the same
  rear-drive-plus-caster layout.

### D24. L298N as the ordered driver; the RP2350 watchdog is the hang stop
* **Context:** 2026-12-04, at checkout, Pololu's shipping to Canada was
  too expensive for the owner, so the Motoron (D23) was not ordered.
* **Decision:** the L298N module (RobotShop) is the driver and the default
  firmware build (`car`); the Motoron stays as `car_motoron`. A hung Pico
  is stopped by the RP2350 hardware watchdog, shortened to 250 ms on the
  car: it is a hardware timer that resets the chip when core 0 stops
  feeding it, and on reset the GPIOs float so the 10 kΩ enable pull-downs
  switch both bridges off.
* **Cost:** the stop path is on the same chip as the code it guards, and
  firmware that keeps feeding the watchdog while driving a wrong PWM is
  caught only by McuSafety and the E-stop. No battery voltage in the
  console (the L298N cannot measure it). The ~2 V L298N drop means the
  6 V motors run at about 5–6.4 V from 6 NiMH cells.
