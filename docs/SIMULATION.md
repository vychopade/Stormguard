# Simulation, scenarios and replay

The safety core has three data sources behind the same interface. Telemetry
always says which one is active (`source`), and the dashboard shows it in the
top bar:

| Source | Binary | What feeds `ControlCore` |
|---|---|---|
| `hardware` | `sg-controld` (QNX) | UART bytes from the Pico 2 |
| `simulation` | `sg-sim` | UART bytes from a simulated Pico (`sim/sim_world.cpp`) |
| `replay` | `sg-replay` | UART bytes and operator inputs read back from a `.sglog` recording |

In every case the core receives **link bytes**, not sensor values. The
simulator encodes frames with the real protocol code, and the virtual MCU
runs the real `McuSafety`. So CRC handling, sequence gaps and watchdog
behaviour are exercised in simulation too.

## What the simulator models

* Surface truth with ramps.
* A lagging contact probe (first-order, τ = 12 s).
* Sensor rates: BME280 1 Hz, IR 10 Hz, contact 1 Hz, wetness 10 Hz.
* Sensor noise from a seeded RNG.
* A first-order motor: about 155 rpm at full PWM, τ = 0.12 s.
* The encoder: 48 × 46.85 counts per revolution.
* UART byte timing: 87 µs per byte at 115200 baud, plus 300 µs latency.

Faults:

| Target | Kinds |
|---|---|
| any sensor | `stale`, `invalid`, `spike`, `stuck`, `offset`, `disconnect` |
| link | `disconnect` (drop), `spike`/`invalid` (byte corruption at a given rate) |

The **simulator does not measure timing**. It runs in simulated time, so
telemetry reports `timing.measured = false` and the dashboard shows "not
measured". The link round trip in simulation is the modelled UART delay,
and is labelled "modelled".

## Scenario files (`scenarios/*.scn`)

`scenarios/freezing_drizzle.scn`:

```
# Freezing drizzle onset on a cooling road surface.
# Demonstrates: wet detection, predictive icing warning before 0 C,
# escalation to Severe, and held recovery when the surface warms.
name: Freezing drizzle onset
description: Light drizzle starts on a road at +3.5 C that is cooling toward freezing.
seed: 42
duration: 240

0    set air_temp=2.0 humidity=88 pressure=1006 surface_temp=3.5 wetness=0.0 demand=120
0    note Dry road, +3.5 C surface, operator demand 120 rpm
10   ramp wetness=0.75 over=6
30   expect mode=caution hazard=wet
30   forecast precip_prob_1h=0.85 precip_mm_1h=0.8 temp_min_3h_c=-3.0 freezing_precip=true alert_level=2
40   ramp surface_temp=-1.2 over=110
90   expect predicted=true mode>=restricted
110  expect hazard>=icing_possible
140  expect hazard=icing_likely mode=severe
150  expect wheel_rpm<=40
170  ramp surface_temp=4.0 over=30
170  ramp wetness=0.05 over=20
215  expect mode=normal hazard=clear
```

| Action | Arguments |
|---|---|
| `set` | Truth values and `demand`, applied at once |
| `ramp` | Linear ramp `over=` seconds |
| `forecast` | The fields `sg-controld` accepts |
| `fault <target>` | `kind=`, `duration=`, `value=` |
| `clear <target\|all>` | |
| `estop on\|off` | |
| `demand rpm=` | |
| `note` | Free text, appears in the event log |
| `expect` | Checks `mode`, `hazard`, `predicted`, `link`, `risk`, `wheel_rpm`, `mcu_failsafe` or `degraded` with `=`, `>=` or `<=` (modes and hazards are ordered by severity) |

Every scenario runs as a ctest case and must meet all its `expect` lines.

```sh
./build/sim/sg-sim scenarios/freezing_drizzle.scn            # fast, prints results
./build/sim/sg-sim scenarios/demo_full.scn --realtime --port 7600 [--speed 4] [--loop]
./build/sim/sg-sim --interactive --port 7600                 # UI drives the world
```

## Record and replay

`--record run.sglog` (on `sg-sim`, and on `sg-controld` on QNX) writes:

* every received link byte block, with its timestamp;
* every operator input (demand, forecast);
* for the simulator, start and end markers.

`sg-replay run.sglog` feeds these into a fresh `ControlCore`.

* **Simulator recordings replay exactly.** All five scenarios produce
  identical telemetry for t, cycle, mode, hazard, channels, vehicle and link.
  The `replay_*` tests check this with `scripts/compare_runs.py`.
* **Hardware recordings replay the same inputs**, but the control ticks in a
  replay fall on a fixed 20 ms grid rather than the recorded wake times. So
  decisions match only up to one control period of phase. Recording the
  tick times as well would close this gap. It is listed in `PROJECT_PLAN.md`.

The format is plain text (`sglog/1`): `R <t_us> <hex bytes>` and
`C <t_us> <json>` lines after a `#` header. This lets you inspect a
recording with `less` and diff two of them.
