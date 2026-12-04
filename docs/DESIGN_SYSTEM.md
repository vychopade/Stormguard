# Console design system

The StormGuard console is used beside a test track and recorded for a
video. It should read like a well-made instrument with a person's voice:
one clear answer at the top, the evidence underneath, and the plumbing
further down for whoever wants it. It should not look like a generic
dark dashboard of equal-weight boxes.

Redesigned on 2026-12-04 (before: `docs/img/console-before-redesign.png`).

## Principles

1. **One answer first.** The top of the live view answers three questions
   in order, in large type: what mode is the car in, what does it think the
   road is doing and why, and what speed is it allowing. Everything else is
   supporting evidence and gets less visual weight.
2. **Show only what the runtime sent.**
   * A missing value is an em dash (—), never 0 or a placeholder.
   * Timing that was not measured says "not measured".
   * Simulated data is labelled "Simulated" in the top bar on every view.
   * Copy never claims an effect the telemetry does not show (for example
     "the car has already slowed" is not written; the speed limit is shown
     and the viewer can see it).
3. **Quiet when nominal.** Healthy values are written in plain text with no
   glyph or colour ("ok", "armed", "path clear"). Only states that need
   attention get colour, and then always with a shape and words:

   | Status | Icon |
   |---|---|
   | warn | triangle |
   | serious | diamond |
   | crit | octagon |

   The ok (check) glyph still exists for the mode/hazard headline when
   Normal/Clear, so the hero never loses its icon.
4. **Rules and whitespace, not boxes.** Regions are separated by 1 px rules
   and space. No cards, shadows (except the chart tooltip), gradients,
   glassmorphism or emoji.
5. **Write like a person.** Sentence case, full sentences in the hero and
   notes, no uppercase tracked labels, no abbreviations like `RSTR`.
   Display-only tidying turns `->` into → and `0.6 C` into `0.6 °C`; the
   telemetry text itself is unchanged.

## Tokens (`dashboard/src/styles.css`)

| Group | Tokens | Notes |
|---|---|---|
| Surfaces | `--bg`, `--panel`, `--panel-raised`, `--rule`, `--rule-strong` | Dark is warm graphite, light is paper. Each theme is tuned separately |
| Text | `--text-1` (primary), `--text-2` (secondary), `--text-3` (labels, axes) | |
| Accent | `--accent`, `--accent-weak` | Focus rings and selection only. Selected tab and sliders use `--text-1` |
| Status | `--ok`, `--warn`, `--serious`, `--crit` and `-weak` variants | Reserved for state. Never used as a data series |
| Data series | `--s1` blue, `--s2` orange, `--s3` green, `--s-neutral` | Fixed order, never cycled. At most 4 per chart; references and limits use the neutral |
| Factor ramp | `--k0`…`--k3` | Four steps of one neutral, for the risk breakdown bar |
| Type | IBM Plex Serif (headlines, section titles), IBM Plex Sans (UI and numbers, tabular figures), IBM Plex Mono (commands and event codes only) | Sizes 12 / 13 / 14 / 16 / 22 / 28 / 46 px |
| Spacing | 4 px grid: `--sp-1`…`--sp-6` = 4, 8, 12, 16, 24, 32 | Page gutter 32 px (16 px on phones) |
| Radius | 3 px | Controls; bars are fully rounded |

## Layout

* Top bar, 52 px: serif wordmark, view tabs, runtime, clock, data source
  (dot + word) and theme switch. The mode appears here only on non-live
  views, because the live view's hero already shows it.
* Live view, first screen (fits 1600 × 1000 without scrolling):
  * **hero band:** mode (46 px serif word, status glyph, a seven-segment
    mode ladder from Normal to E-stop, one sentence on since when and why);
    road surface (hazard, the core's explanation, the freeze prediction);
    speed limit (the envelope cap as a large number, a bar against the
    requested speed, one sentence with the assumed μ and its reason);
  * **charts:** surface temperature (largest), wheel speed against the
    allowed speed (shaded), then three small multiples: wetness, risk with
    mode strip, range ahead;
  * **why column (360 px):** the risk number, one stacked bar showing how
    the factors add up to it, the factor list with value and provenance,
    and the readings behind it.
* Below the fold, "The car, in detail": car, drive, safety envelope,
  sensors, MCU link, forecast and simulation controls on a responsive
  grid, then "What happened", the event timeline.
* Below 1280 px the why column moves under the charts; below 720 px
  everything is one column.
* Diagnostics, Events and Benchmarks are document-style pages on the same
  rules-and-whitespace grid.

## Charts (uPlot)

* One y-axis per chart, never two. Different units go in different charts.
* Fixed 180 s window with a shared time axis, so the charts line up vertically.
* The primary series is 2–2.5 px; secondary series (IR, contact, per-wheel)
  are 1–1.25 px so the eye follows the one that matters. References are
  1.25 px dashed neutral. Limits (envelope cap, mode cap) are a thin neutral
  line with a light fill underneath ("allowed"). Thresholds (0 °C,
  wet on/off) are dashed rules with a small label at the right edge.
* The risk chart has a 5 px mode strip along its baseline, coloured by mode
  status, so mode changes line up with the signals that caused them.
* A legend with current values sits above every chart, with a short
  italic note where the encoding needs one ("dashed line is freezing").
* No vertical grid lines; light horizontal ones only. A crosshair tooltip
  lists every series value and the mode at that instant.
* Gaps are drawn as gaps. A stale or invalid channel is not interpolated.

## States that must look right

Checked with Playwright screenshots after the 2026-12-04 redesign
(`docs/img/console-*.png`, vehicle freeze scenario) unless marked otherwise:

| State | What the screen shows | Checked |
|---|---|---|
| Normal, restricted and severe modes | hero word, glyph, ladder segment | 2026-12-04 |
| Waiting for runtime (no data yet) | serif headline, instructions, "No data" | 2026-12-04 |
| Runtime disconnected after data | red banner; values frozen and stated as frozen | 2026-12-04 |
| No telemetry for over 2 s | amber banner | not re-checked after redesign |
| Simulation | amber "Simulated"; simulation controls below the fold | 2026-12-04 |
| Replay | read-only drive controls | not re-checked after redesign |
| Benchmarks with no results | an explanation of how to produce them, no example numbers | not re-checked after redesign |
| Light and dark themes, phone width (390 px) | | 2026-12-04 |

## Writing

* Sentence case.
* Units always shown, with a space before them (`-0.8 °C`, `37 rpm`).
* Event text states what changed and why (`restricted → severe (hazard)`).
* Notes explain encodings in a few plain words, not a legend of jargon.
