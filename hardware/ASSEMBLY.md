# Assembly, bring-up and calibration

## Bench layout

```
   ┌──────────────── 30 × 30 cm tile ────────────────┐
   │   YL-69 fork lying flat, taped at the far edge  │
   │                                                 │
   │   DS18B20 probe taped flat, thermal paste       │      MLX90632 on a bracket,
   │   under the tape                                │◄──── 5–10 cm above the tile,
   │                    ◎ IR spot                    │      aimed at the spot beside
   └─────────────────────────────────────────────────┘      the DS18B20
   BME280 beside the tile, ~10 cm up, shaded from the IR sensor

   Wheel on the gearmotor, mounted at the tile edge; E-stop in reach.
```

* Mount the IR sensor so its field of view sees only the tile. The
  MLX90632's field of view is wide, so closer is better.
* Put the DS18B20 within a few cm of the IR spot. The two disagreeing is
  how the system detects a dirty lens, a bad mount or a failed sensor.
* Keep the BME280 out of the spray when the tile is wetted.

## Bring-up order

1. **Pico alone (USB to a laptop).** Flash it:
   `cd firmware/pico && pio run -e pico2_mlx90632 -t upload`.
   Leave the 12 V supply off. The red LED should flash: no commands are
   arriving, so the command watchdog keeps the motor off.
2. **Sensors.** With the Pico wired to the Pi over UART and QNX running
   `sg-controld`, the Sensors panel shows each channel as `ok`. A channel
   that stays `missing` means it is not wired or not answering.
3. **Encoder.** Turn the wheel by hand. Wheel speed must become nonzero
   with the correct sign.
4. **Motor.** Connect 12 V with the E-stop released. Move the demand slider
   a little. Press the E-stop: the motor must stop, the dashboard must show
   `Motor supply: cut by E-stop`, and the mode must become EMERGENCY STOP.
5. **Watchdog.** Stop `sg-controld` (Ctrl-C). After 200 ms without commands the Pico ramps
   PWM to zero and flashes red, independent of QNX.

## Calibration

**Wetness.** Read `wet_raw` from the Diagnostics view or a recording with
the fork dry, then with the tile wetted by a spray bottle. Put both values
into `WetCalibration` (`dry_raw`, `wet_raw`) in
`core/include/stormguard/config.hpp`. The defaults (300 / 2600) are
placeholders until measured.

**IR vs contact.** With the tile at room temperature and dry, the two
surface readings should agree within the 2.5 °C agreement band. Record the
offset. If it is consistently above 1 °C, check the mount before changing
anything in software.

**Cold test.** Put the tile outside (Edmonton in December), or in a freezer,
for 20 minutes. Bring it in and mist it. The surface warms through 0 °C
while wet, which exercises the real IcingLikely → IcingPossible → Wet path
on real data. Record this run with `--record` for the video and for replay.
