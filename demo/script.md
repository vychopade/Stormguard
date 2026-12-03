# Voice-over script (target 2:50)

Timings match `storyboard.md`. Say only what the screen shows. If the
scheduling benchmark has not been measured by recording day, replace
segment 9 with the trace screenshot and leave out the numbers.

**1 (0:00)** "This is StormGuard: a road surface, a wheel, and QNX 8.0
deciding how fast that wheel may turn when the road could freeze."

**2 (0:12)** "An infrared sensor and a contact probe both measure the
surface temperature. A conductivity probe detects water. A BME280 gives
the dew point. A Pico 2 reads them and drives the motor. The decisions are
made on a Raspberry Pi 5 running QNX."

**3 (0:30)** "This tile has been outside at minus fifteen. I'm misting it.
The surface is below zero and wet, so StormGuard reports icing likely. That
means conditions for ice, not a claim that it can see ice. The speed cap
drops to a quarter, and the lamp goes red."

**4 (0:55)** "Every decision is explained. These are the factors, with
their points and where each value came from: measured, derived, or
forecast. The forecast can add caution, but the car never relies on it."

**5 (1:20)** "Now the surface is cooling but still above zero. From the
trend, StormGuard predicts the freeze point and restricts speed before the
road reaches it. When it warms, it waits before relaxing, so it doesn't
flicker."

**6 (1:45)** "If I unplug the IR sensor, it is marked stale, confidence
drops, and the system goes to a degraded mode rather than pretending to
know."

**7 (2:05)** "If I kill the QNX control process, the Pico notices the
missing commands after 200 milliseconds and ramps the wheel to a stop on
its own."

**8 (2:20)** "The E-stop cuts motor power in hardware. QNX sees it,
latches, and only recovers after release."

**9 (2:35)** "Under CPU load, the control thread at FIFO priority 40 keeps
its timing: p99 [X] microseconds. With the same load and a wrong priority,
it misses deadlines. These are measured numbers."

**10 (2:52)** "StormGuard is open source under Apache 2.0."
