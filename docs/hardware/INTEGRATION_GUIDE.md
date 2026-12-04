# Full system integration

How to bring every subsystem together and prove that each StormGuard
behaviour works on the real car. Start only when
[`COMPONENT_TESTING.md`](COMPONENT_TESTING.md) T0–T17 have passed.
Acceptance criteria (AC-1 … AC-14) are defined in `PROJECT_PLAN.md`; this
guide says how to show each one on hardware. **Nothing here has run yet**
(written 2026-12-04).

## 1. The integrated start command

Put your measured calibration into one command and keep it in a file on
the Pi, so every run uses the same values. **[Pi, root]**

```sh
cd /home/qnxuser/stormguard
cat > car.args <<'EOF'
# per-car calibration for sg-controld (lines starting with # are ignored)
--line-white 410,395,430 --line-black 3150,3080,3200
--wheel-mm 65.5 --track-mm 178 --wet-raw 120,2300
EOF
# replace the example numbers with yours (T5, T6, R3), then:
sh start_stormguard.sh --record          # reads car.args, records runs/<time>.sglog
grep calibration /tmp/stormguard.log     # sg-controld prints the values it uses
```

`sh start_stormguard.sh --stop` stops everything. For the AC-13 baseline
run, copy the file, add `--envelope reactive`, and start with
`--args car-reactive.args`.

On the laptop: the console (`QNX_DEPLOYMENT.md` §10), the roadside
forwarder (Windows) and a telemetry recording for evidence:

```powershell
python scripts\hw\rwu_forward.py COM6 qnxpi.local:7601
python scripts\hw\telemetry_log.py qnxpi.local:7600 --out runs\<name>
```

## 2. Integration order

Each step uses everything before it. Steps 2.1–2.7 are on the **test
stand**; 2.8 onwards on the **track**.

### 2.1 Environmental sensor readings (RWU → car)

* **Do:** RWU on the tile at room temperature, forwarder running.
* **Verify in the console:** roadside unit `alive`; air temperature,
  humidity, pressure, surface (contact) temperature and wetness channels
  `ok`, ages < 3 s; hazard **Clear**; explanation sentence present.
* **Cross-check:** values match T1 within 0.5 °C / 5 % RH.
* **Pass:** all channels `ok` for 5 minutes.

### 2.2 Icing-risk prediction (AC-11 preparation)

* **Do:** chill the tile (outdoors below −5 °C, or freezer ≥ 20 min), bring
  it to the RWU, re-attach the probes, then mist it with the spray bottle.
* **Verify:** surface temperature near or below 0 °C; wetness rises after
  misting; the hazard moves through *Wet* / *Frost risk* to *Icing
  possible* / *Icing likely*; `icing_predicted` and `time_to_freeze_s` in
  `telemetry.csv`; as the film freezes, `wetness` collapses while the
  surface holds near 0 °C (`freeze_observed`, `conductivity_drop`).
* **Pass:** the hazard class reaches *Icing possible* or worse **before**
  `freeze_observed` becomes true. Record it: this is the core of the demo.
* **Honest limit:** this infers the risk of ice from temperature, water and
  trend. It does not detect ice directly; frozen water is not conductive.

### 2.3 Dynamic safety envelope (AC-6)

* **Do:** started with `--stand`, ARM and Line following at 100 rpm on the stand, go
  from the dry room-temperature tile to the chilled, misted tile.
* **Verify:** envelope panel: assumed μ falls (dry ≈ 0.8 toward the ice
  value), speed cap and acceleration limit fall, the reason names the
  factor; the wheel speed follows the lower cap; lamps go amber/red.
* **Pass:** cap visibly lower within the time the hazard class changes;
  wheel speed ≤ cap + 5 rpm.

### 2.4 Motor response

* **Do:** on the stand with `--stand`, ARM and Line following, speed steps 0 → 60 → 100 → 40 rpm.
* **Verify:** both wheels follow within ±5 rpm after 2 s (AC-5);
  acceleration limited by the envelope's limit (slower ramps when the
  hazard is higher).
* **Pass:** AC-5 met at 40 and 100 rpm; ramp rate within the shown limit.

### 2.5 Watchdog behaviour (repeat on the integrated system)

Repeat T13 (kill and hang `sg-controld`) and T14 (`H` on the Pico) with
everything running, including the RWU. **Pass:** same results as in
component testing; the supervisor restarts, the console reconnects, the
`.sglog` continues in a new file.

### 2.6 Communication-loss recovery

| Fault | How | Expected | Pass |
|---|---|---|---|
| UART link drop (injected) | Diagnostics → "Drop link for 2 s" | SAFE STOP within 150 ms, logged as injected, recovers | AC (link) |
| UART wire pulled | pull U2 for 2 s | Pico watchdog stops the wheels; recovers | T16 |
| RWU unplugged | pull the RWU USB 15 s | DEGRADED, μ ≤ 0.5, reason shown; recovers | AC-10 |
| Wi-Fi telemetry loss | close the laptop lid / switch off laptop Wi-Fi 10 s | **car keeps controlling** (lamps continue); console shows disconnected banner; reconnects | telemetry is off the critical path |
| `sg-telemetryd` killed | `slay -s KILL sg-telemetryd` | control unaffected; supervisor restarts it | process isolation |

### 2.7 Emergency stopping

Repeat T12 on the integrated system, 5 presses. **Pass:** AC-2.

### 2.8 Autonomous control on the track (AC-7)

* **Before starting:** the checklist in §3 below, all ticked.
* **Do:** car on the line on the straight, E-stop pressed. Start **without**
  `--stand`, release, line-following speed 20 rpm, **ARM**, **Line
  following**. If it tracks, 40, then 60, then the full 110 rpm cap. Lifting
  the car or losing the line stops it (latched): ARM and select again.
* **Verify:** line position stays small (|position| < 0.5 on straights),
  the car slows in curves (curve slowdown), no line loss.
* **Pass (AC-7):** 5 laps without leaving the line, at the speed you will
  use in the video.
* **If it oscillates:** lower demand first. Gains (`steer_kp_rpm`,
  `steer_kd_rpm_s` in `config.hpp`) were tuned in simulation only; change
  them only with Claude, with a recording of the oscillation.

### 2.9 Obstacle detection (AC-8)

* **Do:** box (≥ 20 cm tall, matte face) on the straight, 1.5 m ahead.
  Run at dry, then wet, then icy envelope (from the RWU tile, or from the
  console's forecast/simulation controls only if labelled as such).
* **Verify:** "Range ahead" falls; the obstacle cap reduces speed; the car
  holds at the margin (12 cm, `obstacle_margin_m`); resumes 1 s after the
  box is removed (with 10 cm extra clearance).
* **Measure:** gap between the box and the car nose with the tape measure,
  each run. Record it in the trial log.
* **Pass (AC-8):** stops before the box in every run, gap ≥ 6 cm (the sim
  never went below 6 cm; the margin is 12 cm), 5 runs per envelope setting.

### 2.10 Line lost (AC-9)

* **Do:** with the car driving slowly, lift it off the track.
* **Pass:** SAFE STOP, reason `line_lost`, within 300 ms of the lift (event
  log time vs video).

### 2.11 Dashboard telemetry

* **Verify:** top bar **HARDWARE**; Live view: mode, explanation, factors
  with provenance, envelope, car panel (line strip, range, wheel speeds,
  RWU); Events view lists each mode change with its reason; Diagnostics:
  link frames, CRC errors 0, timing `measured`; Benchmarks view.
* **Pass:** every panel shows live data; nothing reads SIMULATION.

## 3. Checklist before enabling autonomous movement

Tick **every** line, every session, before the car first moves on the
floor:

- [ ] T12 (E-stop), T13 (command watchdog), T14 (hardware watchdog)
      **passed and logged**
- [ ] E-stop released only by you, button within arm's reach of the track
- [ ] Fresh or ≥ 7.2 V resting cells; spare fuse at hand
- [ ] Power bank charged; Pi temperature normal (`cat /dev/thermal`)
- [ ] Every Wago lever closed, every wire tug-tested, nothing dragging,
      no bare metal (`BUILD_GUIDE.md` §6)
- [ ] Calibration values in `car.args` and printed by `sg-controld`
- [ ] Console: HARDWARE, car link `alive`, **CRC errors 0**, RWU `alive`,
      all channels `ok`, timing `measured`
- [ ] `cat /dev/stormguard/processes`: three children, restarts 0
- [ ] Line visible: console shows "on line" with the car on the tape
- [ ] ToF reads beyond the track end with nothing ahead (no floor return)
- [ ] Track clear of people, pets and cables; box only where planned
- [ ] Demand starts at **20 rpm**
- [ ] Recording on (`--record`) and `telemetry_log.py` running

## 4. Fault-injection drills (for the video and the judges)

All on the stand first, then on the track where safe:

| Drill | Command / action | Expected | Shown by |
|---|---|---|---|
| Hang the controller | `slay -s STOP sg-controld` | Pico stops wheels in 200 ms; supervisor kills and restarts the hung process (250 ms heartbeat) | `cat /dev/stormguard/processes` (hangs=1), video |
| Crash the controller | `slay -s KILL sg-controld` | Same, counted as a restart | processes file |
| Hang the Pico | `H` on its USB | RP2350 watchdog resets it in 250 ms; pull-downs stop the motors | video |
| E-stop | press | motor power cut in hardware, E-STOP latched | video + event log |
| Weather lost | unplug RWU | DEGRADED, conservative envelope | console |
| Line lost | lift car | SAFE STOP ≤ 300 ms | event log |
| CPU overload | `bin/sg-load --threads 4 --policy fifo --prio 30 --busy-us 900 --idle-us 100 --seconds 60 &` | control at FIFO 40 unaffected; deadline misses stay 0 | `cat /dev/stormguard/timing` before/after; `hogs` to show the load |
