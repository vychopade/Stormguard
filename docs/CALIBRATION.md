# Calibration

Two references that need no instruments: **melting ice is 0.0 °C** and
**room air**. Every number below is measured on the bench and written into
`core/include/stormguard/config.hpp`; nothing is assumed. Record each run
with `sg-controld --record` so the values can be re-derived later.

## 1. Contact probe (DS18B20) at 0 °C

1. Fill an insulated cup with crushed ice, top up with cold (ideally
   distilled) water, stir, wait 2 minutes.
2. Submerge the probe tip in the middle of the slurry for 3 minutes.
3. Read the `surface_contact` channel. The DS18B20 datasheet allows
   ±0.5 °C; record the offset. The hazard model's thresholds have 1 °C of
   margin (`freeze_margin_c`), so an offset under 0.3 °C needs no action.

## 1b. Contact probe lag (time constant) on the tile

The car as built has no IR sensor, so the hazard engine estimates the tile's
skin temperature from the DS18B20 and its cooling rate
(`HazardConfig::contact_lag_tau_s`, 12 s **estimate**). Measure it:

1. Tape the probe to the tile exactly as it will be used (same tape, same
   spot) and let tile and probe settle at room temperature.
2. Start a recording, then put the tile into the freezer (or onto a block
   of ice) in one movement and leave it for 3 minutes.
3. From the recording, fit `T(t) = T_end + (T_0 − T_end)·exp(−t/τ)` to the
   `surface_contact` channel over the first 2 minutes, or read the time to
   63 % of the change. The tile itself also lags the freezer air, so this
   overstates the probe's lag; use the result as an upper bound and set
   `contact_lag_tau_s` to it only if it is under 30 s.
4. Re-run `scripts/eval_policies.py` with the new value and note both the
   value and the date here.

Measured value: **not yet measured** (parts arrive Dec 5–9, 2026).

## 2. IR sensor (MLX90614ESF-BCC) at 0 °C, setting emissivity (optional, not fitted on the revision-4 unit)

The IR sensor reports a blackbody-equivalent temperature. The core corrects
it with `HazardConfig::ir_emissivity` and the BME280 air temperature as the
background (`ir_emissivity_correct`, see `docs/HAZARD_MODEL.md`).

1. Fill a wide shallow dish with the same slurry so the water surface fills
   the sensor's 35° field of view at the mounting height (8 cm → 5 cm spot;
   the dish must be wider than that).
2. Mount the sensor at its bench height, aimed straight down.
3. Read the raw `surface_ir` channel (before correction) and the fused
   surface value and `ir_correction_c` from telemetry.
4. The water surface is 0.0 °C. If the corrected value is not within
   ±0.3 °C, adjust `ir_emissivity` (water ≈ 0.96) until it is. Typical
   result: raw reads +0.5 to +1.5 °C in a 20 °C room; corrected reads 0.

## 3. Tile emissivity

Repeat step 2 with the dry tile at room temperature beside the contact
probe (both in equilibrium, so they should agree). Then chill the tile
(outdoors or in a freezer), bring it in, and compare IR and contact while it
warms. If the corrected IR value tracks the contact probe within 0.3 °C
through 0 °C, the setting holds for the tile too. If it does not, prefer
the water value, because a wet tile is the case that matters.

## 4. Wetness

Read `wet_raw` dry, then with the tile misted, then with a continuous film.
Put dry and film values into `WetCalibration` (`dry_raw`, `wet_raw`). The
defaults (300 / 2600) are placeholders until measured.

## 5. Freeze signature (characterisation, not a constant)

Mist a tile that has been chilled below −3 °C and record:

* `wetness` should rise, then fall by more than half within about a minute
  as the film freezes (`conductivity_drop` in telemetry).
* The surface temperature should hold near 0 °C for part of that time (the
  latent-heat plateau, `freeze_plateau`).

Compare the recorded drop with `freeze_conductivity_drop` (0.5). If the
real drop is smaller, lower the threshold and note the measured value in
`PROGRESS.md`. This detector is a hypothesis until this run is done.

## 6. Motor current limit

> **Not applicable to the car as ordered (L298N, 2026-12-04).** This
> section is for the earlier single-wheel DRV8874 bench, which has a VREF
> current limit. The L298N has none; overload protection is the firmware
> stall cut and the 3 A time-lag fuse (`docs/hardware/POWER_GUIDE.md` §2).

With the Pico armed and the wheel free, measure VREF on the DRV8874 carrier
(expected 1.6–1.7 V). Hold the wheel at full demand for one second: the
Drive panel's motor current must settle near 1.4–1.5 A and the wheel must
not be forced past the hand. Record the value.
