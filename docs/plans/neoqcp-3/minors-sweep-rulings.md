# NeoQCP 3.0 — minors sweep: rulings and deferred items

The maintainer asked, after the examples migration push (2026-11-22), to "address those minors and maybe some others
from previous steps". Branch `neoqcp-3.0`, `3198886c..` the commit that adds this file. Plan:
`docs/superpowers/plans/2026-11-22-neoqcp-3-minors-sweep.md`. Implementers and reviewers: Claude subagents (sonnet,
opus for the Task 3 review and fix, the final review and its fix pass).

## Triage

Every "Deferred" line of milestones 1 to 6h, item scaling, n11, the examples migration and the backlog rows of
`examples-findings.md` (about 200 items) was checked against `3198886c`. 54 were already fixed by later milestones;
none of the rest was a crash. The milestone documents keep their deferred lists as written; this file is the current
truth for the items below.

## Results

- Coder (GCC) at the final fix: `build` 4656 passed, 0 failed, 164 skipped; `build-asan` the same, no sanitizer
  report. Local Qt 6.12 under Xvfb: `auto-tests` 4820 passed, 0 failed, reference pictures included. Every doc image re-rendered and compared: only `layout-legend-inside.png` changed (the legend's own title),
  looked at and committed.
- CI: the examples migration push was red on Windows only: `-Werror=missing-field-initializers` was passed to MSVC.
  Fixed with `get_supported_arguments` (1f31a38a).

## What changed

- Lifetime: a plottable or item taken from a plot drops what it held of that plot: colour map layout link, intervals
  label layer and key listener, zoom indicator inset, error bars' data plottable (both ways), fill-between lines, the
  axis listeners of graph, colour map 2, histogram, 2D histogram. `didLeavePlot()` on plottables and items; the
  tracer case moved into it. An item bound to another plot's axes is rebound on add (as plottables are).
- One length rule: every `setData`/`addData` (graph, bars, curve, financial, box, error bars, polar graph, their
  fluent ops, the 1D pair constructor, the text ticker, `timeSeriesToOhlc`) reports one misuse and changes nothing.
- Data API: range `setData` for bars, curve, financial, box, error bars and their ops; `ax->line(keys, columns)`;
  `QCPGraphOps::setData` moves its vectors.
- Handles: fluent polar axes, grids (`ax->xAxis().grid().setPen(...)`) and added radial axes; legend title
  (`setTitle(text[, style])`, `titleElement()`, `titleChanged`); item ops lost eight repeated `setPen`.
- Misuse: a chained setter on a dead handle reports misuse (it was a silent no-op while `h->` aborts); reports
  raised in a chained setter name that setter, never a lambda (`qcp::MisuseSite`, captured once in `apply()`).
- Drawing: graph error-bar caps are a pixel whisker around data-space ends (equal on a log key axis; zero-error caps
  follow a vertical key axis); painter-only legend icons ask the system's icon transform; equal scatter style, colour
  values and restack calls do not repaint.
- Annotation: the connector follows matplotlib 3.11 `_clip`: a target inside the text box keeps the whole path, text
  within `shrink` keeps a stub.

## Rulings

- R-1 (Task 1): polar `add<T>` still builds the object before a capability refusal (capabilities are a constructor
  argument; the refused object is deleted, nothing observable); the checks that need no instance run first. Cost if
  wrong: static capability metadata per type.
- R-2 (Task 2): the mismatch rule was made uniform (the reviewer had it Minor). Cost if wrong: a 2.x program relying
  on silent truncation now gets a misuse report (in `migrating.md`).
- R-3 (Task 3): a chained setter on a dead handle reports misuse. Cost if wrong: code chaining on maybe-dead handles
  reports (fatal by default in debug builds); four tests that pinned the old no-op were changed.
- R-4 (Task 3): the call site is captured once in `apply()`, so reports name the public ops setter, not the user's
  own function. Cost if wrong: a less precise name.
- R-5 (Task 3): the legend title is a child text element outside the legend's grid (a row 0 would shift item
  indexes). Its dead-plot pointer worry was a false positive (it is a QObject child of the plot).
- R-6 (Task 4): the error-bar cap claim "already symmetric" held for `QCPErrorBars` only; the graph decorator was
  fixed in the fix round. The autoscale margin worry was a false alarm (ranges come from data).
- R-7 (final): the take-then-add leftovers (older than the sweep) and the vertical-key zero-error cap were fixed in
  the final pass; the ticker and OHLC mismatches joined the length rule.

## Deferred

- Maintainer decisions: findings rows 8 and 19-22, R-10 of the examples migration (plain handles from `axes()`,
  `allAxes()`, `addAxis()`), the strong-type inventory, the rect colour bar gap.
- Features: grid cell spans, fixed cells and nested grids; click signals with handles; an axis value tag; items and
  tracers on polar areas; a tracer on a curve; vertical-key intervals; `setScatterMaxPoints`.
- A never-filled handle reports "object was deleted" at every link; the outermost `MisuseSite` names reports raised
  in slots and in `with()`; `MisuseSite`, `qcp::sameSize`, `QCPPolarArea::systemToAddTo()` are public plumbing.
- A fill-between whose line (not itself) is taken keeps the link (it draws nothing while the line is elsewhere).
- Annotation connector, curved paths: a curve leaving and re-entering the box inside one bezier segment is cut
  (matplotlib keeps it); a curved path returning within `shrink` gets no end cut; a zero-size box is untested.
- The legend has no being-destroyed guard (fuzz class); the title ignores selection (as the rect's does).
- Polar and custom frames keep the old direction guess for zero-error caps (`simplify:` in the code).
- Tests: the graph cap test samples one pixel row; one half of the ticker test was not seen failing; perf notes and
  test-gap/cleanup rows of the triage (see the milestone documents).
