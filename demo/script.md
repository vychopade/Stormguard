# Voice-over script (target 2:50, vehicle)

Timings match `storyboard.md`. Say only what the screen shows, and only
numbers that were measured. Brackets mark values to fill in on the day.

**1 (0:00)** "This is StormGuard: a small car driven by QNX 8.0 on a
Raspberry Pi 5. It follows the line and decides how fast it may go when
the road could freeze."

**2 (0:12)** "On the car, QNX runs the control loop at fifty hertz and a
Pico 2 handles the motors, encoders, line sensors and a distance sensor.
The weather comes from a roadside unit, like a real road-weather station,
so water and ice never come near the car."

**3 (0:30)** "This tile was chilled and I'm misting it. The surface is
still above zero, but it is cooling and wet. StormGuard predicts the
freeze from the trend and lowers the assumed friction, so the car slows
down now, before there is ice. That means conditions for ice, not a claim
that it can see ice."

**4 (0:58)** "Every decision is explained: these are the factors, their
weight and where each value came from."

**5 (1:18)** "The same friction assumption limits braking. On a dry road
the car stops short of the box; on ice it slows earlier and still stops
with margin."

**6 (1:38)** "If the roadside unit goes offline, the car does not trust
old data. It drops to a conservative limit and says why."

**7 (1:52)** "If it loses the line, it searches briefly, then stops and
disarms in under a second. It stays stopped until I arm it again."

**8 (2:04)** "Here is the car's state as a QNX file: any shell tool can
read it. Now I freeze the control process. The Pico notices the missing
commands and stops the wheels within two hundred milliseconds. QNX's
supervisor sees the heartbeat stop, kills the frozen process and starts a
new one, which comes back in a safe stop. Each process runs as an
unprivileged user and keeps only the abilities it needs."

**9 (2:16)** "The E-stop cuts motor power in hardware. QNX sees it and
latches. Releasing it is not enough: nothing moves until I arm the car and
pick a mode."

**10 (2:28)** "Under CPU load, the control loop at FIFO priority forty
keeps its timing: p99 [X] microseconds, worst case [Y]. And against a
reactive baseline, the predictive envelope cut overspeed exposure from
[A] to [B] [in simulation / on the car]."

**11 (2:50)** "StormGuard is open source under Apache 2.0."
