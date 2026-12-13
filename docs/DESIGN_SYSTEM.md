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

Revised 2026-12-13 (video pass): laid out for a 1920 × 1080 screen recorded
for the demo video, type one step larger, engineering detail moved to
Diagnostics, an always-available Stop, an advisory banner for the weather
story, and text colours that pass WCAG AA in both themes. The screenshots in
`docs/img/` predate this pass and need to be captured again.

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
   Charts that encode state in colour (the risk chart's mode strip) also
   write the mode name where there is room.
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
   `0.6 C` into `0.6 °C`, and writes durations of 90 s or more one way
   (`~589 s` → `about 9 min 49 s`); the telemetry text itself is unchanged.
   Speeds are in rpm, with % of full speed as secondary text. One chain of
   names everywhere: requested → weather limit (mode limit without an
   envelope) → permitted → setpoint → measured. Abbreviations that remain
   (PWM, ToF, μ) carry a definition in a dotted-underlined label's tooltip.
6. **Stopping is an action, not only a mode.** A large Stop button sits at
   the start of the driving strip, and Space or Esc selects Stopped in every
   mode. In simulation the simulated E-stop sits under it.
7. **Commands are confirmed by telemetry.** A command shows "Sent … waiting
   for the controller" until telemetry reflects it, and "not applied" after
   2 s if it does not. With no live telemetry every control is disabled and
   the strip says why.
8. **The weather story is announced.** Predicted icing, or a restrictive
   mode set by the road assessment, raises an advisory banner that says why
   and by how much the speed is limited ("No action needed"), and the Road
   surface cell shows the freeze countdown. Faults still outrank it.

## Screen layout (live view, designed for a 1920 × 1080 screen: about 1920 × 960 of browser window, without page scroll)

| Region | Content |
|---|---|
| Top bar, 44 px | Wordmark, view tabs (arrow keys, 1–4), runtime, run time, data-source tag, theme ("Theme: Dark"), keyboard-shortcut list (?) |
| Annunciator strip | Supervisor, road surface (with "0 °C in …" when icing is predicted), drive (armed state first: "Armed · line following"), E-stop, motor-controller link, motor driver, roadside unit, sensors (n/m OK), telemetry (live / stale / no controller / no bridge), real-time loop. Cells are weighted so long values are never cut. A cell that needs attention gets a 3 px top bar, a tint over the panel colour, a glyph and coloured text; E-stop pressed fills solid red |
| Alarm banner | The most severe active alarm with its operator action, or the weather advisory; "+N more" is a button that lists the rest inline. E-stop is a solid red banner |
| Left column, 360 px, full height | Supervisor mode (readout, set by, pending, recovery hold, ladder with Degraded on the same rung as Restricted); road surface (inferred class, explanation, freeze prediction, risk and confidence gauges with a level word, trend, surface water, film state); speed envelope (weather limit, permitted now, what drives it, μ, acceleration limit) |
| Centre | Driving strip (Stop and simulated E-stop; mode select and Arm; the speed control for the active mode: pad and manual speed limit in Manual, line-following speed otherwise; requested vs permitted in rpm with the cause written out); surface temperature trend; wheel speed (mean of both wheels) against the weather limit; small multiples for wetness, risk with a named mode strip, range ahead |
| Bottom of centre, 168 px | Event journal: time, severity, source code, message; critical rows tinted |
| Right column, 360 px, full height | Vehicle (line, range, stopping distance, obstacle governor, wheels, speed, battery, roadside unit); risk contributors; simulation controls (simulation only) |

The two side columns scroll on their own and show "More below" when content
is past the fold; the page never scrolls. Below 1500 px the side columns are
320 px; when the centre column is narrower than 1080 px the driving strip
folds to two columns. Below 1280 px the right column moves under the journal
and the annunciator wraps; below 720 px everything stacks with the driving
strip first.

Diagnostics holds the detail that left Live: vehicle detail (forward/steer,
PWM, roadside-unit frame counters), drive output, surface-estimate and
envelope corrections, sensor channels, the weather forecast, control-loop
timing and link counters.

## Tokens (`dashboard/src/styles.css`)

| Group | Tokens | Notes |
|---|---|---|
| Surfaces | `--bg`, `--panel`, `--panel-raised`, `--head` (panel title bars), `--rule`, `--rule-strong`, `--control-border` | Cool neutral greys; dark and light tuned separately. Control borders are 3:1 against panels |
| Text | `--text-1`, `--text-2`, `--text-3` | Labels and axes use `--text-3`; every text token is at least 4.5:1 on panel, head and raised surfaces in both themes |
| Accent | `--accent`, `--accent-fill` | Interaction only: selected tab, sliders, focus; `--accent-fill` behind white text (selected drive mode, pressed pad) |
| Status | `--ok`, `--warn`, `--serious`, `--crit`, `-weak` tints, `--crit-fill`, `--on-crit`, `--on-status` | Reserved for state, never a data series. Tints are layered over `--panel`. `--crit-fill` carries white text (Stop, E-stop banner); `--on-status` is the text on a filled ladder step |
| Data series | `--s1` blue, `--s2` violet, `--s3` cyan, `--s-neutral` | Chosen not to collide with any status hue. Fixed order, at most four per chart; references and limits use the neutral |
| Type | IBM Plex Sans (UI and numbers, tabular figures), IBM Plex Mono (event codes, provenance, commands) | 12 / 13 / 14 / 16 / 22 / 28 px; nothing smaller than 12 px |
| Spacing | 4 px grid, `--sp-1`…`--sp-5` = 4, 8, 12, 16, 24 | |

## Charts (uPlot)

* One y-axis per chart; different units go in different charts.
* Fixed 180 s window with a shared time axis and a shared crosshair.
* Primary series 2–2.5 px, secondary 1–1.25 px, references dashed neutral.
  Limits (weather limit, mode limit) are a thin neutral line with a visible
  fill, shown in the legend as a filled swatch. Thresholds (0 °C freezing,
  wet on/off, the range sensor's 4 m limit) are neutral dashed rules with a
  label; labels of close thresholds go at opposite ends.
* The risk chart has a mode strip along its baseline, coloured by mode and
  labelled with the mode name.
* An optional sensor that is not fitted (IR) is left out of the legend and
  the chart rather than shown as an empty series.
* Each chart has a text alternative with its latest values.
* Horizontal grid only. Gaps are drawn as gaps; stale channels are not
  interpolated.

## Keyboard

| Key | Action |
|---|---|
| Space or Esc | Stop (any mode) |
| W A S D or arrows | Drive, in Manual only |
| 1 – 4 | Live, Diagnostics, Events, Benchmarks |
| T | Theme |
| ? | Shortcut list |

The view tabs and the drive-mode group move with the arrow keys (roving
focus); in Manual the arrows drive instead. Screen readers hear status
changes through one polite live region, not every changing number.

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
