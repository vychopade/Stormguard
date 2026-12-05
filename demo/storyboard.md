# Video storyboard (under 3:00, vehicle)

Goal: show the car **running under QNX on its own hardware**, slowing down
*before* the road freezes because of data from the Roadside Weather Unit
(RWU), and staying safe when parts fail. Two cameras: one following the
car on the track (top-down or low side angle), one on the RWU tile. The
console's top bar always shows the data source; any simulated segment
shows SIMULATION and is called out in the voice-over.

Written 2026-12-04, before the hardware exists. Every segment needs the
matching acceptance criterion to have passed on hardware first (column
"Needs"). If one has not, cut the segment or show it as SIMULATION.

| # | Time | Shot | On screen | Point made | Needs |
|---|---|---|---|---|---|
| 1 | 0:00–0:12 | Car lapping the taped oval, green lamp | Console in NORMAL, speed chart | What it is: a car driven by QNX 8.0 on a Raspberry Pi 5 | AC-7 |
| 2 | 0:12–0:30 | Close-ups: Pi 5 with QNX shell, Pico 2, L298N, E-stop; the RWU tile with its probes | Car and RWU panels both `alive` | Two processors on the car, weather from the roadside (V2I), water never near the car | AC-1, AC-10 |
| 3 | 0:30–0:58 | RWU tile, chilled outdoors or in a freezer, misted; split screen with the car | Surface temperature near 0 °C, wetness up, the trend predicts freezing; envelope μ falls, speed cap drops, amber then red lamp, car visibly slower | Predictive: the car slows from the trend before the film freezes | AC-6, AC-11 |
| 4 | 0:58–1:18 | Console | Factors table with provenance; the explanation sentence; envelope panel with the reason | Explainable: every number has a source | AC-6 |
| 5 | 1:18–1:38 | Car approaching the box on the straight, dry then icy | Range ahead, stopping distance, obstacle hold; on ice it brakes earlier | The same assumed friction limits speed and braking | AC-8 |
| 6 | 1:38–1:52 | Hand unplugs the RWU USB | RWU `lost`, DEGRADED with the reason, conservative cap | Missing weather makes the car more careful, never blocks it | AC-10 |
| 7 | 1:52–2:04 | Hand lifts the car off the track | Short bounded search, then LINE LOST: stopped and disarmed within 0.9 s; Disarm/ARM shown | Guidance failure stops the car and stays stopped until the operator re-arms | AC-9 |
| 8 | 2:04–2:16 | Terminal: `cat /dev/stormguard/state`, then `slay -s STOP sg-controld` (car on the stand), then `cat /dev/stormguard/processes` | Pico watchdog stops the wheels in 200 ms; supervisor reports "hung: no heartbeat", restarts the controller; `restarts=1`; the restarted controller comes up STOPPED and disarmed, then ARM + Line following | QNX isolation used, not just claimed: a hung process is detected and replaced while the MCU keeps the car safe | AC-3, features test |
| 9 | 2:16–2:28 | Hand presses the E-stop while the wheels turn | Wheels stop at once; E-STOP latched; after release nothing moves until ARM + a mode select | Hardware E-stop, not software; no automatic restart | AC-2 |
| 10 | 2:28–2:50 | Benchmarks view; A/B table | Loop period p99/max idle and under `hogs` stress; predictive vs reactive overspeed | Measured QNX determinism and a measured benefit | AC-12, AC-13 |
| 11 | 2:50–2:58 | Car parked, wide | Repository URL, licence | Open source | — |
