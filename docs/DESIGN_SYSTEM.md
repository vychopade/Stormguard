# Console design system

The StormGuard console is a supervisory HMI for a small vehicle: used beside
the track and recorded for the demo video. It follows the conventions of
industrial and automotive monitoring tools rather than web dashboards:

* a fixed screen where every region is always in the same place;
* neutral greys while everything is normal, so that colour means something;
* an annunciator strip that answers "is anything wrong?" at a glance;
* alarms that say what happened and what the operator should do.

Revised 2026-12-06 (industrial HMI pass). The previous editorial layout is
kept as `docs/img/console-before-redesign.png`.

## Principles

1. **Colour is for abnormal states.** Normal values are plain text with no
   glyph ("OK", "armed", "path clear"). Warning, serious and critical states
   use colour, always with a shape and words, never colour alone:

   | Status | Glyph | Used for |
   |---|---|---|
   | warn | triangle | stale data, degraded sensor, roadside unit silent |
   | serious | diamond | restricted mode, latched stop, no motor power |
   | crit | octagon | E-stop, link lost, driver fault, disconnected, severe modes |

   Green (the check glyph) appears only on the supervisor and road-surface
   readouts in Normal / Clear, so the headline never loses its icon.
2. **Show only what the runtime sent.** A missing value is an em dash (—).
   Timing that was not measured says "not measured". Simulated data carries
   a SIMULATION tag in the top bar on every view. Hazards are labelled
   "inferred"; μ is labelled an assumption.
3. **Never look live when it is not.** When telemetry is stale or the bridge
   or controller is disconnected, the last values stay on screen but are
   desaturated, the annunciator cells (except Telemetry) fade, and the banner
   says the values are frozen and at what time.
4. **No decoration.** Square corners (2 px on controls only), 1 px rules on a
   shared grid, no gradients, glows, shadows, cards, animations or emoji.
5. **Plain engineering language.** Sentence case for content, short
   uppercase titles on panel header bars only, units always shown with a
   space (`-0.8 °C`, `37 rpm`). Display-only tidying turns `->` into → and
   `0.6 C` into `0.6 °C`; the telemetry text itself is unchanged.

## Screen layout (live view, designed for 1600 × 1000 without page scroll)

| Region | Content |
|---|---|
| Top bar, 40 px | Wordmark, view tabs, runtime, clock, data-source tag, theme |
| Annunciator strip | Supervisor, road surface, drive (mode · armed), E-stop, MCU link, motor driver, roadside unit, sensors (n/m OK), telemetry (live / stale / no controller / no bridge), real-time loop (deadline misses or "not measured"). A cell that needs attention gets a 3 px top bar, a tinted background, a glyph and coloured text; E-stop pressed fills solid red |
| Alarm banner | The most severe active alarm with its operator action; "+N more" lists the rest. E-stop is a solid red banner |
| Left column, 320 px | Supervisor mode (readout, set by, pending, recovery hold, full seven-step ladder with the active step filled); road surface (inferred class, explanation, freeze prediction, risk and confidence gauges, the readings behind them); speed envelope (weather cap, output permitted, μ, acceleration limit); risk contributors table |
| Centre | Driving strip (mode select, Arm, manual pad, requested vs permitted); surface temperature trend; wheel speed against the allowed speed; small multiples for wetness, risk with mode strip, range ahead |
| Right column, 320 px | Vehicle, drive output, real-time loop, sensor channels, weather forecast, MCU link, simulation controls (simulation only) |
| Bottom, 170 px | Event journal: time, severity, source code, message; critical rows tinted |

Columns scroll independently; the page never scrolls. Below 1280 px the
right column moves under the charts and the annunciator wraps; below 720 px
everything stacks.

## Tokens (`dashboard/src/styles.css`)

| Group | Tokens | Notes |
|---|---|---|
| Surfaces | `--bg`, `--panel`, `--panel-raised`, `--head` (panel title bars), `--rule`, `--rule-strong` | Cool neutral greys; dark and light tuned separately |
| Text | `--text-1`, `--text-2`, `--text-3` | Labels and axes use `--text-3` |
| Accent | `--accent` | Interaction only: selected tab, selected drive mode, sliders, focus |
| Status | `--ok`, `--warn`, `--serious`, `--crit`, `-weak` tints, `--on-crit` | Reserved for state, never a data series |
| Data series | `--s1` blue, `--s2` violet, `--s3` cyan, `--s-neutral` | Chosen not to collide with any status hue. Fixed order, at most four per chart; references and limits use the neutral |
| Type | IBM Plex Sans (UI and numbers, tabular figures), IBM Plex Mono (event codes, provenance, commands) | 11 / 12 / 13 / 15 / 20 / 24 px |
| Spacing | 4 px grid, `--sp-1`…`--sp-5` = 4, 8, 12, 16, 24 | |

## Charts (uPlot)

* One y-axis per chart; different units go in different charts.
* Fixed 180 s window with a shared time axis and a shared crosshair.
* Primary series 2–2.5 px, secondary 1–1.25 px, references dashed neutral.
  Limits (envelope cap, mode cap) are a thin neutral line with a light fill
  ("allowed"). Thresholds (0 °C, wet on/off) are dashed rules with a label.
* The risk chart has a mode strip along its baseline, coloured by mode.
* Horizontal grid only. Gaps are drawn as gaps; stale channels are not
  interpolated.

## States that must look right

Checked 2026-12-06 with Playwright screenshots (`docs/img/console-*.png`,
`sg-sim scenarios/vehicle_freeze.scn --speed 4`, 1600 × 1000):

| State | How it was produced | Screen |
|---|---|---|
| Normal | first seconds of the scenario | `console-live-normal.png` |
| Restricted, icing possible (dark, light) | about t 2:04 | `console-live-dark.png`, `console-live-light.png` |
| Telemetry stale | runtime process paused with SIGSTOP for 3.5 s | `console-stale.png` |
| Fault: MCU link lost, stop latched | simulation fault `link disconnect 30 s` | `console-fault.png` |
| Emergency stop | simulated E-stop button | `console-estop.png` |
| Controller disconnected, values frozen | runtime killed | `console-disconnected.png` |
| Waiting for a runtime | bridge only | `console-waiting.png` |
| Phone width (390 px) | | `console-live-phone.png` |
| Diagnostics, events, benchmarks views | | `console-diagnostics.png`, `console-events.png`, `console-benchmarks.png` |
| Diagnostics against QNX (VM, not the simulator) | `start_stormguard.sh --sim` in the x86_64 QNX 8.0 VM, main 509f8fc, after a `kill -9` of sg-devd; headless Chrome, 1600 × 1000 at 2×, 2026-12-06 | `console-diagnostics-qnx.png` |

Not re-checked after this pass: replay (read-only controls) and "bridge
unreachable" (same banner path as controller disconnected, different text).
