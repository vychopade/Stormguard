# Hazard model

StormGuard does **not** measure road friction and does **not** detect ice
directly. No sensor in this build can. It estimates the **conditions under
which ice can form**: a surface at or below freezing with water on it, or
close to its frost point. It explains which measurements led to each
conclusion. Every threshold below lives in `core/include/stormguard/config.hpp`
(`HazardConfig`). The code is `core/src/hazard.cpp`.

The wording is deliberate. The top class is **"Icing likely"**, never "ice detected".

## Inputs

| Input | Sensor | Rate | Used for |
|---|---|---|---|
| Surface temperature (contact) | DS18B20 taped to the tile | 1 Hz | The surface temperature on the unit as built. It lags the skin, so while the surface cools the engine estimates the skin as contact + slope × τ (`contact_lag_tau_s`, 12 s estimate, capped at 1.5 °C) |
| Surface temperature (IR, optional) | MLX90614ESF-BCC (MLX90632 build option); **not fitted** on the revision-4 unit | 10 Hz | When fitted: fast skin temperature, emissivity-corrected, fused with the contact probe |
| Surface water | Conductivity probe (YL-69), normalised 0–1 | 10 Hz | Water film present or not |
| Air temperature, humidity | BME280 | 1 Hz | Dew point / frost point |
| Forecast (advisory) | Open-Meteo via the dashboard bridge | ~10 min | Can raise caution, never lower it |

Before any value reaches the hazard engine, the estimator
(`core/src/estimator.cpp`) gates every channel:

* **range** limits;
* **invalid** flags reported by the MCU;
* **staleness**, with a freshness budget per channel;
* **spikes**: a jump bigger than `max_step` is rejected unless 5 consecutive
  samples confirm it.

Health is `ok`, `suspect`, `stale`, `invalid` or `missing`. It is shown on the
dashboard and logged as events.

## Steps, in order

1. **Surface fusion.**
   * The IR reading is first **emissivity-corrected**. The sensor reports a
     blackbody-equivalent temperature; a real surface (ε ≈ 0.9–0.97) also
     reflects its surroundings. With T in kelvin,
     `T_read⁴ = ε·T_s⁴ + (1−ε)·T_bg⁴`, solved for `T_s` with the BME280 air
     temperature as `T_bg` (`ir_emissivity_correct`). Uncorrected, a 0 °C
     surface with ε = 0.95 under 20 °C air reads about +1.1 °C: the error
     hides ice. The applied correction is reported as `ir_correction_c`.
     ε is set by the ice-bath procedure in `docs/CALIBRATION.md`.
   * When IR and contact agree within 2.5 °C, the surface temperature is
     0.65 × IR + 0.35 × contact. Confidence is 1.0.
   * When they disagree, the system uses the **colder** reading, sets
     `surface_disagree` and drops confidence to 0.55.
   * If only IR is usable, confidence is 0.75. If only contact is usable, it is 0.65.
2. **Dew or frost point** comes from air temperature and RH with the Magnus
   formula. The frost-point form is used when the surface is below 0 °C.
3. **Wetness** is smoothed with an EMA (α = 0.15 per 50 Hz sample) and
   thresholded with hysteresis: wet at 0.35, dry again at 0.20.
   * If the probe becomes unusable, the last wet/dry decision is kept
     (the conservative choice).
   * The filtered value is then reported as `null`, never as 0.
3b. **Film-freeze (phase change) signature.** Liquid water conducts; ice
   barely does. A conductivity probe therefore reads a film that has
   *frozen* as nearly **dry**, so a threshold-only model would relax at the
   exact moment the surface becomes most dangerous.
   * The engine remembers the peak wetness of the current film.
   * If that film loses ≥ 50 % of its conductivity while the surface is at
     or below +0.5 °C, the film is inferred to have **frozen**
     (`freeze_observed`). This raises the class to Icing likely, and the
     explanation says "water film likely frozen, not dried".
   * A film that disappears on a surface above +1.5 °C (dried or drained)
     clears that memory, so a dry road that later cools is not flagged.
   * The latch clears when the surface has held ≥ +1.5 °C for 15 s
     (melted).
   * A **latent-heat plateau** (surface trend within ±0.15 °C/min between
     −1 and +0.5 °C during the freeze) is reported as supporting evidence
     (`freeze_plateau`). It is not required, because it can be brief.
   * This detector is a **hypothesis to validate on the bench**
     (`docs/CALIBRATION.md` §5). It is demonstrated in simulation by
     `scenarios/film_freeze.scn`, whose sim model freezes a wet film over
     ~40 s at a −0.1 °C plateau and drops its conductivity by 85 %.
4. **Forecast usability.** A forecast counts only if it is younger than 3 h,
   and it signals precipitation only if precip probability ≥ 50 % or
   freezing precipitation is forecast.
5. **Trend and time to freeze.**
   * A least-squares slope is fitted over the last 45 s of surface
     temperature, needing at least 15 s of data.
   * If the surface cools faster than 0.05 °C/min, the time to reach 0 °C
     is extrapolated.
6. **Prediction.** "Freezing predicted" is raised when the 0 °C crossing
   is within 10 minutes and there is moisture evidence (wet, condensing,
   or forecast precipitation).
   * It is raised at once.
   * It clears only after 10 s without the condition, or straight away if
     the surface starts warming.
7. **Classification**, first match wins:

   | Class | Condition |
   |---|---|
   | Icing likely | wet and surface ≤ 0.0 °C, **or** a film freeze observed and surface ≤ 1.5 °C |
   | Icing possible | (wet or forecast precipitation) and surface ≤ 1.0 °C |
   | Frost risk | surface within 0.5 °C of the dew/frost point and surface ≤ 1.0 °C |
   | Wet | wet |
   | Clear | otherwise |

   To leave a colder class, the surface must warm by 0.3 °C more than the
   threshold, so the class does not chatter around it.
8. **Risk index (0–100)** is the sum of named, additive factors, each shown
   in the dashboard with its value, its points and its provenance:

   | Factor | Points | Provenance |
   |---|---|---|
   | Surface temperature | 55 × cold × moisture | measured |
   | Surface water | 30 × wetness, when wet | measured |
   | Surface minus dew point | 8 × cold, when condensing | derived |
   | Surface temperature trend | 10, when freezing is predicted | derived |
   | Forecast precipitation | ≤ 15 (5 × probability, + 7 if freezing, + 3 if alert ≥ 2) | forecast |
   | Film conductivity loss below 0.5 °C | 30 while a freeze is observed (replaces the water points the frozen film no longer gives) | derived |

   * "cold" rises linearly from 0 at +3 °C to 1 at 0 °C.
   * "moisture" is the strongest of: wetness, condensation (0.6), or
     forecast precipitation (0.4 × probability).
   * The index is a **ranking aid for humans**. Modes are decided by the
     class rules above, not by a risk threshold.
9. **Confidence** = 0.6 × surface confidence + 0.3 × wetness confidence +
   0.1 × ambient confidence. Below 0.5, awareness is "degraded".
10. **Recommended mode**:
    * Clear → Normal; Wet → Caution; Frost risk or Icing possible → Restricted;
      Icing likely → Severe.
    * A prediction raises the mode to at least Restricted.
    * Degraded awareness raises it to at least Degraded.
    * No surface temperature *and* no wetness gives Safe stop.

## What the supervisor adds

`core/src/supervisor.cpp` owns the actual mode.

* **Escalation** to a more severe mode happens after 200 ms of agreement.
  It is immediate for E-stop and for link loss (no valid frame for 150 ms).
* **De-escalation** requires the less severe recommendation to hold for
  5 s. This is a bench value: a vehicle would use minutes. Leaving E-stop
  needs a 2 s hold after the contact closes again.
* The system **starts in Safe stop** and leaves it only once sensors and the
  link are healthy.

## Speed response per mode

| Mode | Speed cap (fraction of 150 rpm) | Setpoint slew (rpm/s) |
|---|---:|---:|
| Normal | 1.00 | 400 |
| Caution | 0.70 | 200 |
| Restricted | 0.45 | 120 |
| Degraded | 0.35 | 100 |
| Severe | 0.25 | 80 |
| Safe stop | 0 (controlled ramp-down at 120 rpm/s) | 120 |
| E-stop | 0 (motor power physically removed) | n/a |

## Limitations

* A conductivity probe senses water **at the probe**, not across the tile.
  Melting snow, salt brine and plain water all read as "wet". Ice that
  formed **while the system watched** is caught by the film-freeze
  signature (step 3b). Ice that was already there before the film was
  seen wet still reads **dry**. This is why the system reasons about
  *conditions for* ice, not ice itself.
* Salt lowers the freezing point (brine at −5 °C can be liquid). The
  freeze detector then fires later or not at all, which is correct
  behaviour for brine, but the "wet and ≤ 0 °C → icing likely" rule is
  conservative (it warns for brine too).
* The IR emissivity correction assumes the T⁴ law over the sensor's
  5.5–14 µm band and the air temperature as the background. Both are
  approximations; the ice-bath calibration absorbs the residual. A wet,
  sub-zero tile has not been measured yet.
* Without the IR sensor (the unit as built) the surface comes from one
  DS18B20 at 1 Hz. The lag compensation assumes a first-order lag and a
  steady ramp; it does nothing for a sudden step, and the 1 Hz sample adds
  up to a second of delay. In simulation this is why the step-to-ice
  *Vehicle obstacle stop* case ties with the reactive baseline
  (`benchmarks/policy_comparison.md`). The time constant is an estimate
  until measured (`docs/CALIBRATION.md` §1b).
* All thresholds are engineering judgment for a bench demo, not values
  validated on roads. They are configuration, not constants.
* The forecast is regional, not road-specific. It can only add caution, and
  it is ignored when older than 3 h.
