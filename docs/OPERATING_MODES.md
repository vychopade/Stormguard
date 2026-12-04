# Operating modes, arming and graded safety states

Two independent state machines decide what the car does. Both are pure,
deterministic code in `core/`, so QNX, the simulator and replay run the
same logic.

* The **safety ladder** (`Supervisor`, `core/src/supervisor.cpp`) says how
  fast the car may go: NORMAL … E-STOP, driven by the inferred road state
  and by system faults.
* The **operating mode** (`OperatorControl`, `core/src/operator.cpp`) says
  whether the car moves at all, and by whose command: STOPPED, MANUAL or
  AUTO (autonomous line following).

Every command, manual or autonomous, passes the same layers afterwards:
envelope speed and acceleration caps, obstacle governor, lateral
acceleration limit, wheel-speed controller, and the MCU's own watchdog,
slew, clamp and stall cut. A manual command cannot bypass any of them.

## Operating modes

```
                 arm (ladder not SAFE STOP / E-STOP, link alive)
   ┌──────────┐ ─────────────────────────────────────────────► ┌──────────────────┐
   │ STOPPED  │                                                 │ STOPPED, armed   │
   │ disarmed │ ◄──────────────── disarm ────────────────────── │                  │
   └──────────┘                                                 └──────────────────┘
        ▲  ▲                                                     │ drive_mode     ▲ drive_mode
        │  │ critical stop (latched, any mode):                  │ manual|auto    │ stopped
        │  │ E-stop, link loss / MCU failsafe, driver fault,     ▼                │
        │  │ line lost (AUTO), operator lost (MANUAL)       ┌────────┐  ◄──►  ┌──────┐
        │  └─────────────────────────────────────────────── │ MANUAL │        │ AUTO │
        └────────────────────────────────────────────────── └────────┘        └──────┘
```

| Rule | Where it is enforced | Test |
|---|---|---|
| Start-up and every controller restart begin STOPPED and disarmed; `--demand` is only the AUTO cruise speed | `OperatorControl` initial state | `operator: a (re)started controller never drives without ARM` (20 s at demand 110 rpm: wheels never move, MCU never applies PWM) |
| MANUAL and AUTO need ARM | `OperatorControl::set_mode` | `operator: starts STOPPED and disarmed` |
| ARM is refused while the ladder holds SAFE STOP or E-STOP (the cause is active or its recovery hold has not passed) or the link is down | `OperatorControl::arm` | `operator: ARM is refused while …`; `vehicle_faults.scn` t = 52 |
| A critical stop latches: STOPPED, disarmed, cause recorded; the car does not resume when the cause clears | `OperatorControl::update` | `operator: a critical stop latches …`; `vehicle_faults.scn`, `vehicle_link_faults.scn`, `vehicle_manual.scn` |
| A mode change drops any held manual request | `OperatorControl::set_mode` | `operator: a mode change drops …` |
| Manual values are clamped; NaN is zero | `OperatorControl::manual` | `operator: invalid manual values …`; `fuzz: command parser …` |

### Manual driving

The console streams `{"cmd":"manual","throttle":-1..1,"turn":-1..1,"speed":0..1}`
at 20 Hz while the car is in MANUAL (keys W A S D or arrows, the on-screen
pad, or a gamepad whose stick only counts while a shoulder or trigger
button is held). Releasing every key, switching tabs or losing window
focus streams zeros; Space selects STOPPED.

| Condition | Effect | Number (source) |
|---|---|---|
| No manual command for `manual_deadman` | request set to zero, the car brakes to a stop, stays in MANUAL | 300 ms = 6 missed commands at 20 Hz (`OperatorConfig`) |
| No manual command for `manual_lost` | STOPPED, disarmed, latch `operator_lost` | 1.5 s (`OperatorConfig`) |
| Browser that was driving disconnects | the bridge sends one zero command at once | `dashboard/bridge/server.mjs` |
| Reverse | capped at `reverse_max_rpm`; the ToF only looks forward | 30 rpm ≈ 0.10 m/s (`VehicleConfig`) |
| Forward toward an object | obstacle governor and hold apply exactly as in AUTO; backing away is allowed | `guidance: manual full throttle at an object …` |
| Turn | `manual_steer_rpm` per side at full turn, reduced pivot at standstill, then the lateral limit | 35 rpm, pivot 50 % |

### AUTO: line loss is bounded

| Time since the line was last seen | Behaviour |
|---|---|
| ≤ 150 ms (`line_search_after`) | coast: tape joints and glare are ignored |
| 150–900 ms | search: forward speed ≤ 25 rpm (0.09 m/s), steer toward the side the line was last seen on |
| > 900 ms (`line_lost_timeout`) | SAFE STOP, latch `line_lost`. The search covers at most about 6 cm |

### Lateral acceleration limit

`a_lat = v · ω`, `ω = (v_left − v_right) / track`. The limit is
`lat_accel_dry_mps2 × μ_assumed / μ_dry` (0.8 m/s² dry is an estimate for
this table-top car, `config.hpp`). AUTO keeps the steering it needs and
slows down (`lat_cap_rpm`); MANUAL keeps the operator's speed and gets less
steering. Unverified on hardware (AC-7 track tests).

## Stand test (`--stand`)

On the test stand there is no tape under the line sensors, so AUTO would
search and then latch LINE LOST within a second. `sg-controld --stand`
(`sh start_stormguard.sh --stand`) sets `VehicleConfig::stand_test`: the
line is taken as centred, so **Line following** drives both wheels straight
at the selected speed. Everything else is unchanged: the car still starts
STOPPED and disarmed, needs ARM and a mode select, and the envelope,
obstacle governor, latches and MCU limits all apply. Telemetry reports
`car.line.stand_test` and the console shows a warning beside "Driving".
Use it only with the wheels off the ground (T11–T16 in
`docs/hardware/COMPONENT_TESTING.md`). Test: `test_vehicle.cpp`, "stand
test takes the line as centred".

## Graded safety states

The ladder has seven modes so that the console can say exactly why the car
is limited. They map onto the five graded states used in the hackathon
plan as follows. Speed caps come from the envelope when it is enabled
(default), otherwise from `ControlConfig::limits`.

| Graded state | Ladder modes | Entry | Permitted | Speed and acceleration | Recovery |
|---|---|---|---|---|---|
| NORMAL | Normal | risk low, all channels fresh | MANUAL, AUTO | envelope (≈ full on dry, μ 0.8) | — |
| CAUTION | Caution, Restricted | hazard engine recommends it (wet, frost risk, icing possible), 200 ms debounce | MANUAL, AUTO | envelope: v ∝ √μ, a ∝ μ, plus look-ahead penalty for a predicted freeze | lower target held 5 s |
| DEGRADED | Degraded, Severe | low confidence or stale weather (Degraded); icing likely or film frozen (Severe) | MANUAL, AUTO | envelope with the uncertainty penalty toward ice; Severe ≈ crawl | lower target held 5 s |
| CRITICAL | SafeStop | link loss (150 ms), MCU failsafe, driver fault, line lost in AUTO | none: STOPPED and disarmed (latched) | controlled stop at 120 rpm/s, then motors de-energised | cause gone + 5 s hold, then explicit ARM |
| EMERGENCY_STOP | EStop | E-stop pressed or motor power absent | none: STOPPED and disarmed (latched) | motor power removed in hardware | released + 2 s hold, then explicit ARM |

A missed control deadline is counted and reported (`timing.deadline_misses`,
including skipped release slots) but does not by itself stop the car: one
late 20 ms cycle is harmless, while a stalled controller is caught by the
MCU's 200 ms command watchdog and by `sg-supervisor`'s heartbeat check
(hang detected after about 250 ms, `docs/QNX.md`).

## The MCU side

The Pico does not trust the host (`core/src/mcu_safety.cpp`, same source in
the firmware and the simulator):

* Running: a command is accepted only if its sequence number is 1–16 ahead
  of the last one. Duplicates, older (reordered or delayed) frames and wild
  jumps are ignored and do not feed the 200 ms watchdog.
* Failsafe: entered after 200 ms without an accepted command. Leaving it
  takes 5 in-order commands with `motor_enable` clear, so the host must
  first prove it commands a stop; a host replaying old driving frames can
  never re-enable the motors.
* The host treats a reported MCU failsafe as a link loss (SAFE STOP, latched),
  which makes it send exactly those stop frames.

## Restriction explanation

Each cycle the core writes one sentence naming the tightest limit, for
example `Requested 91%. Permitted 64%. Restriction: moisture on the
surface; assumed mu 0.33, estimated braking 41% of dry.` (simulation,
2026-12-04). It is in the telemetry (`drive.restriction`, `drive.binding`)
and on the console's driving strip. The "estimated braking" figure is the
envelope's acceleration scale μ_assumed/μ_dry, an assumption, not a
measurement.
