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
| Surface temperature (IR) | MLX90632 / MLX90614 | ≥ 4 Hz | Fast surface skin temperature |
| Surface temperature (contact) | DS18B20 taped to the tile | 1 Hz | Independent cross-check; lags the skin |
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
   | Icing likely | wet and surface ≤ 0.0 °C |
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
  Melting snow, salt brine and plain water all read as "wet". Black ice
  that has already frozen is not conductive and reads **dry**. This is one
  reason the system reasons about *conditions for* ice, not ice itself.
* The IR sensor's accuracy on a wet, sub-zero tile, and its emissivity there,
  has not been characterised yet. The contact probe cross-check exists for
  this reason.
* All thresholds are engineering judgment for a bench demo, not values
  validated on roads. They are configuration, not constants.
* The forecast is regional, not road-specific. It can only add caution, and
  it is ignored when older than 3 h.
