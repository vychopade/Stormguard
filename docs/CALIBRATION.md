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

## 2. IR sensor (MLX90614ESF-BCC) at 0 °C, setting emissivity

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

With the Pico armed and the wheel free, measure VREF on the DRV8874 carrier
(expected 1.6–1.7 V). Hold the wheel at full demand for one second: the
Drive panel's motor current must settle near 1.4–1.5 A and the wheel must
not be forced past the hand. Record the value.
