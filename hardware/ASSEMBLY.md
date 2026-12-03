# Assembly, bring-up and calibration

## Bench layout

```
   ┌──────────────── 30 × 30 cm tile ────────────────┐
   │   YL-69 fork lying flat, taped at the far edge  │
   │                                                 │
   │   DS18B20 probe taped flat, thermal paste       │      MLX90614 on a bracket,
   │   under the tape                                │◄──── ~8 cm above the tile,
   │                    ◎ IR spot                    │      aimed at the spot beside
   └─────────────────────────────────────────────────┘      the DS18B20
   BME280 beside the tile, ~10 cm up, shaded from the IR sensor

   Wheel (#3690) on the gearmotor; motor in its #2676 bracket, screwed to the
   plywood base at the tile edge. E-stop station within reach of the presenter.
   Pi 5, breadboard and DRV8874 at the far end of the base, away from the IR sensor.
```

* **Base.** Everything is fixed to one ¾" plywood board (about 60 × 30 cm),
  so the bench can be carried and set up identically for every run. The tile
  sits in a shallow tray or on a towel strip: it gets wet.
* **Motor.** Bolt one bracket of the pair to the base with M3 screws, nuts
  and washers; the two M3 screws included fix the motor's face plate to it.
  Push the 4 mm D collet onto the shaft, then the wheel, and tighten the
  three M3 screws of the hub plate evenly. Leave 2–3 mm between the wheel
  and the base.
* **12 V.** Run PSU → fuse holder → E-stop station → Wago → DRV8874 VIN in
  20 AWG. Mount C1 and D1 right at the driver's VIN/GND terminals.

* Mount the IR sensor so its field of view sees only the tile. The
  MLX90614ESF-BCC's 35° field of view gives a spot about 0.63 × the height:
  about 5 cm at 8 cm. Decouple it with 100 nF across VDD/VSS at the pins.
  Keep it away from the motor and the Pi (warm parts cause gradients).
* Put the DS18B20 within a few cm of the IR spot. The two disagreeing is
  how the system detects a dirty lens, a bad mount or a failed sensor.
* Keep the BME280 out of the spray when the tile is wetted.

## Bring-up order

1. **Pico alone (USB to a laptop).** Flash it:
   `cd firmware/pico && pio run -e pico2 -t upload` (MLX90614 build).
   Leave the 12 V supply off. The red LED should flash: no commands are
   arriving, so the command watchdog keeps the motor off.
2. **Sensors.** With the Pico wired to the Pi over UART and QNX running
   `sg-controld`, the Sensors panel shows each channel as `ok`. A channel
   that stays `missing` means it is not wired or not answering.
3. **Encoder.** Turn the wheel by hand. Wheel speed must become nonzero
   with the correct sign.
4. **Driver.** Before connecting the motor leads: power 12 V, arm the Pico,
   and measure VREF (1.6–1.7 V) and that FAULT is high (no fault).
   Press the E-stop: GP20 must read high and the Drive panel must show the
   supply cut.
5. **Motor.** Connect 12 V with the E-stop released. Move the demand slider
   a little. Press the E-stop: the motor must stop, the dashboard must show
   `Motor supply: cut by E-stop`, and the mode must become EMERGENCY STOP.
6. **Watchdog.** Stop `sg-controld` (Ctrl-C). After 200 ms without commands the Pico ramps
   PWM to zero and flashes red, independent of QNX.

## Calibration

See `docs/CALIBRATION.md`: ice-point checks for both surface sensors, IR
emissivity, wetness end points, the freeze signature and the motor current
limit.

**Cold test (the demo).** Put the tile outside (Edmonton in December), or
in a freezer, for 20 minutes. Bring it in and mist it. On the cold tile the
film freezes: the wetness reading collapses while the surface holds near
0 °C, and StormGuard must stay at ICING LIKELY and say the film froze. As
the tile warms through 0 °C the ice melts back to water. Record the run with
`--record` for the video and for replay.
