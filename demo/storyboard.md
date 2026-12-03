# Video storyboard (under 3:00)

Goal: show the system running **on its device**, making an explained,
predictive decision from real sensor data, and staying safe when parts of
it fail. The camera alternates between the bench (top-down and close-ups)
and a screen capture of the console. The console's top bar always shows the
data source; any simulated segment shows SIMULATION and is called out in
the voice-over.

| # | Time | Shot | On screen | Point made |
|---|---|---|---|---|
| 1 | 0:00–0:12 | Bench, wide | Tile, wheel turning, green lamp; console in NORMAL | What it is: a road surface and a vehicle wheel under QNX control |
| 2 | 0:12–0:30 | Close-ups | IR sensor, contact probe, water probe, Pico 2, Pi 5 with QNX shell | Real sensors; two processors; QNX 8.0 on the Pi |
| 3 | 0:30–0:55 | Tile from outdoors (−15 °C), misted | Surface temperature chart near 0 °C, wetness rises; ICING LIKELY; wheel slows; red lamp | Real data drives the decision; the explanation sentence and factors |
| 4 | 0:55–1:20 | Console | Risk chart with mode strip; factors table with provenance | Explainable: every point has a source; forecast marked advisory |
| 5 | 1:20–1:45 | Tile warming (hand or warm air), console | Trend line, "freezing predicted in N min" when cooling; held recovery when warming | Prediction before 0 °C; hysteresis, no flapping |
| 6 | 1:45–2:05 | Hand unplugs the IR sensor | Channel stale → disagreement → DEGRADED; confidence drops | Graceful degradation, honest confidence |
| 7 | 2:05–2:20 | Terminal: `slay sg-controld` | After 200 ms without commands the Pico ramps the wheel down; red lamp flashes | Independent MCU watchdog |
| 8 | 2:20–2:35 | Hand presses the E-stop | Motor stops instantly; E-STOP latched; release → 2 s hold | Hardware E-stop, not software |
| 9 | 2:35–2:52 | Benchmarks view and a trace screenshot | FIFO 40 vs misconfigured priorities, p99 and max | Measured QNX determinism (only if measured) |
| 10 | 2:52–2:58 | Bench, wide | Repository URL, licence | Open source |
