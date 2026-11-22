# NeoQCP 3.0 — decisions bundle: rulings and deferred items

The maintainer's decisions of 2026-11-22 (frame box, pan and zoom by default, autoscale, colour cycle and line width,
fluent getters, colour bar gap). Branch `neoqcp-3.0`, `b658ece7..` the commit that adds this file. Plan:
`docs/superpowers/plans/2026-11-22-neoqcp-3-decisions-bundle.md`. Implementer: opencode (DeepSeek, one session);
task reviews by Claude sonnet, the autoscale reviews and the final review by Claude opus; the controller verified
every build and total on Coder itself and looked at every changed picture.

## Results

- Coder (GCC) at the final commit: `build` 4729 passed, 0 failed, 164 skipped; `build-asan` no sanitizer report
  (run at `ce54fb27`). Local Qt 6.12 under Xvfb at `0765f026`: `auto-tests` 4891 passed, 0 failed, reference
  pictures included.
- Pictures (all looked at): 11 doc images and 3 reference pictures move — every one has a rect-owned colour bar
  (the 8 px gap); the user-system multi-graph's translucent default fills now take their cycle colour. The colour
  cycle and autoscale moved no other picture (the scenes set their colours and ranges).

## What changed for a user

- `ax->setFrame()` / `setFrame({.ticks = false, .grid = false})` replaces `setupFullAxesBox` (top/right always
  linked).
- A new plot pans and zooms (`iRangeDrag | iRangeZoom`); add a flag with `setInteraction(flag, true)`.
- Axes fit their data until a range is set: an explicit range or fit from code, or a user gesture that moves the
  range, stops the fit (matplotlib's `set_xlim`); a link or shared axis follows its source; a visibility change does
  not refit; fits count visible plottables only (`rescaleAxes()` too).
- `QCPTheme::colorCycle()` (tab10): graph, scatter, curve, polar graph, bars (pen and fill), fill-between (fill),
  histogram (one slot per column) take the next colour of their rect; colour maps, 2D histograms, intervals,
  waterfall, financial, box plots and error bars take none. An explicit pen or brush wins. `.width = 1.5_px` on
  `ax->line`, `setPenWidth(QCP::PixelLength)` on lines.
- Getters of one object return the fluent handle (`addAxis`, `axes`, `axisRect`, `keyAxis`, `titleElement`,
  `colorScale`, ...); `setInsetAlignment` takes a handle. `docs/concepts.md` names the exceptions.
- A rect-owned colour bar keeps `colorScaleGap()` (8 px) from the data.

## Rulings

- R-1 (Task 1): `QCPFrameOptions` only turn ticks/grid off; `setFrame()` never turns them back on. Cost if wrong: a
  user calling `setFrame()` twice to restore ticks must set them on the axes.
- R-2 (Task 1): `QCustomPlot::axisRect()` joined Task 5 (same rule). Task 5b applied the rule to every getter the
  Task 5 review listed.
- R-3 (Task 3): an explicit range from code stops the fit even when equal to the current range (reverses an earlier
  "equal is a no-op" ruling: `setRange(0, 5)` on a fresh 0..5 axis must keep 0..5). Echoing slots therefore freeze
  the fit; `linkTo` is the way to follow while fitting. Cost if wrong: echo patterns freeze.
- R-4 (final review C1): an explicit fit from code (`rescaleAxes`, `rescale`, the plottable rescales) also stops the
  fit; otherwise a custom fit (margin, only-enlarge, one plottable) was undone at the next replot. Cost if wrong:
  code that calls `rescaleAxes()` and then streams stops fitting (in `migrating.md`).
- R-5 (Task 3): fits count visible plottables only, for the automatic fit and `rescaleAxes()`. Cost if wrong: a 2.x
  `rescaleAxes()` with hidden plottables fits differently (in `migrating.md`).
- R-6 (final): a user gesture stops the fit only when it moves the range; a click under the drag threshold does not
  pan. A visibility change does not refit (matplotlib).
- R-7 (Task 4): the cycle scope follows matplotlib (list above); box plots and error bars stay black.
- R-8 (Task 4): a fill-between takes a slot from the same counter as the lines (matplotlib keeps a separate patch
  cycle). Cost if wrong: the line after a fill skips a colour.

## Deferred

- About 15 getters stay plain because their type is incomplete where they are declared (include cycles):
  `QCPAxis::axisRect`, `QCustomPlot::graph`, the bars group getters, `QCPItemTracer::graph`, ...
  (`docs/concepts.md`). Upgrade path: out-of-line or deduced return types, or a separate ops header.
- An axis linked through functions (a °F secondary axis) and a follower whose source left the layout are never
  autoscaled (`rescaleAxes()` handles both).
- Any theme change re-records every cycle-coloured plottable and refits autoscaling axes; streaming records
  view-dependent plottables twice per frame (fit, then draw); `rescaleAxes()` does not mark the fit current.
- A plottable moved by `setKeyAxis`/`setSystem` keeps its old rect's cycle index; take + add to the same rect uses a
  new slot each time; bars and fill-between that never joined a rect draw placeholder colours.
- Leftover `rescaleAxes()` in the Python sketches of `examples/user-code` (their C++ twins dropped it); hand-written
  tab10 blue in three snippets; `core.h` includes three more headers for the fluent getters.
- The space-weather gallery picture leaves an empty band after 06:00 on its spectrogram row (hand-built second rect;
  older than this plan).
- The free `PixelLength operator==` is replaced by the strong-types plan (Task 1).
