# Console design system

The StormGuard console is an engineering tool, used beside a test bench and
recorded for a video. It should read like instrumentation software: dense,
calm, exact. It should not look like a marketing dashboard.

## Principles

1. **Show only what the runtime sent.**
   * A missing value is an em dash (—), never 0 or a placeholder.
   * Timing that was not measured says "not measured".
   * Simulated data is labelled SIMULATION in the top bar on every view.
2. **State is never colour alone.** Every status colour comes with a shape
   icon and a text label:

   | Status | Icon |
   |---|---|
   | ok | check in a circle |
   | warn | triangle |
   | serious | diamond |
   | crit | octagon |
   | muted | dash |
3. **Explain, then quantify.** Mode and hazard come first, then one sentence
   of explanation, then the factors that produced it with their provenance
   (measured, derived, forecast or system).
4. **Panels, not cards.** Regions are separated by 1 px rules on a shared
   grid. There are no shadows, gradients, rounded "card" containers,
   glassmorphism or emoji.

## Tokens (`dashboard/src/styles.css`)

| Group | Tokens | Notes |
|---|---|---|
| Surfaces | `--bg`, `--panel`, `--panel-raised`, `--rule`, `--rule-strong` | Dark and light themes, each defined separately (not an automatic inversion) |
| Text | `--text-1` (primary), `--text-2` (secondary), `--text-3` (labels, axes) | |
| Accent | `--accent`, `--accent-weak` | Interaction only: selected tab, slider, focus ring |
| Status | `--ok`, `--warn`, `--serious`, `--crit` and `-weak` variants | Reserved for state. Never used as a data series |
| Data series | `--s1` blue, `--s2` orange, `--s3` aqua, `--s-neutral` | Fixed order, never cycled. At most 4 per chart; references (dew point, mode cap, raw) use the neutral |
| Type | IBM Plex Sans (UI), IBM Plex Mono (all numbers, tabular) | Sizes 11 / 12 / 13 / 15 / 20 px |
| Spacing | 4 px grid: `--sp-1`…`--sp-5` = 4, 8, 12, 16, 24 | |
| Radius | 2 px | Controls only |

## Layout

* Top bar, 40 px: wordmark, view tabs, current mode, time, runtime, data
  source badge and theme switch.
* Live view, a 3-column grid:
  * **left (340 px):** state, assessment, factors;
  * **centre:** four stacked time-series charts;
  * **right (316 px):** drive, sensors, link, forecast and simulation
    controls;
  * a full-width event log underneath.
* Below 1280 px the right column moves under the charts.
* Diagnostics, Events and Benchmarks are document-style pages on the same
  panel grid.

## Charts (uPlot)

* One y-axis per chart, never two. Different units go in different charts.
* Fixed 180 s window with a shared time axis, so the charts line up vertically.
* Lines are 2 px. References are 1.25 px dashed neutral. Thresholds (0 °C,
  wet on/off) are dashed rules with a mono label at the right edge.
* The risk chart has a 6 px mode strip along its baseline, coloured by mode
  status, so mode changes line up with the signals that caused them.
* A legend with current values sits above every chart. A crosshair tooltip
  lists every series value and the mode at that instant.
* Gaps are drawn as gaps. A stale or invalid channel is not interpolated.

## States that must look right

All of these were checked with Playwright screenshots
(`docs/img/console-*.png`):

| State | What the screen shows |
|---|---|
| Normal and critical modes | mode block, lamp colour and icon |
| Waiting for runtime (no data yet) | centred instructions, `NO DATA` badge |
| Bridge or runtime disconnected after data | red banner; values frozen and stated as frozen |
| No telemetry for over 2 s | amber banner |
| Simulation | amber SIMULATION badge; simulation controls visible |
| Replay | read-only drive controls |
| Benchmarks with no results | an explanation of how to produce them, no example numbers |
| Light and dark themes | |

## Writing

* Sentence case.
* Units always shown, with a space before them (`-0.8 °C`, `37 rpm`).
* Event text states what changed and why (`restricted -> severe (hazard)`).
