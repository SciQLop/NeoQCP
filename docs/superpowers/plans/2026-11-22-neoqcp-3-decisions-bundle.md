# NeoQCP 3.0 decisions bundle Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development to implement this plan
> task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the defaults and API rules the maintainer decided on 2026-11-22, so user code stops spelling them by hand.

**Architecture:** six independent tasks on the axis rect, the plot, the theme and the handles. Every new setting
is read at draw/layout time (as the P-1 text colour rule), takes the 3.0 option and handle shapes, and replaces
the 2.x spelling it covers (no twins).

**Tech Stack:** C++23, Qt 6.12, meson, QtTest.

**Spec:** the maintainer's decisions of 2026-11-22 (chat), on `docs/plans/neoqcp-3/examples-findings.md` rows 8 and
19-22, `examples-migration-rulings.md` R-10 and `milestone-5f-rulings.md` (colour bar gap):

1. A frame box option on the axis rect.
2. Pan and zoom on by default.
3. Ranges fit the data until the user or the code sets a range.
4. A colour cycle per rect and a line width in `QCPLineOptions`.
5. `addAxis()` and `axes()` return fluent handles; `allAxes()` stays plain; `setInsetAlignment` takes a handle.
6. A small default gap between the data and the rect's own colour bar.

## Global Constraints

- Branch `neoqcp-3.0`, worktree `/home/jeandet/Documents/prog/NeoQCP-3.0`; explicit pathspecs; never commit
  `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`, `subprojects/*`; never push.
- A failing test before every change. No forwarders, no deprecated twins: a new spelling replaces the old one and
  every caller (src, examples, docs/snippets, tests) moves to it.
- Pixel quantities take `QCP::PixelLength` (`src/coords.h`, `8_px`).
- `tests/check-old-idioms.py` gains a line for every 2.x spelling this plan removes.
- Docs: the page that documents the API, a compiled snippet where one exists, and `docs/migrating.md` for each
  behaviour a 2.x user notices.
- Pictures: reference pictures and doc images fail on Coder (fonts). Tasks that move pixels say which; the
  controller regenerates them locally (`QCP_WRITE_REFERENCE=1`, `doc-shots`) and looks at each.

## Review Focus

- A plot whose code sets a range before adding data, and one that adds data after a user pan: autoscale must not
  undo either (Task 3).
- Linked and shared axes (`linkTo`, `setAxisRectGrid({.shareX = true})`): a follower is not "set by the user"
  when its source moves (Task 3).
- Streaming data (`addData` every frame): at most one fit per replot, no fit after the user zoomed (Task 3).
- A plottable with an explicit pen/colour keeps it; removing a plottable does not recolour the others (Task 4).
- A theme change recolours cycle-coloured plottables, not explicitly coloured ones (Task 4).

---

### Task 1: frame box

**Files:** `src/layoutelements/layoutelement-axisrect.{h,cpp}`, the rect's ops class, callers of
`setupFullAxesBox` (src, examples, docs/snippets, tests), `docs/axes.md`, `docs/migrating.md`, the guard script.

**Interfaces:**
- Produces: `struct QCPFrameOptions { bool ticks = true; bool grid = true; };` and
  `void QCPAxisRect::setFrame(QCPFrameOptions options = {})` (+ the chain op `setFrame`).
- Removes: `QCPAxisRect::setupFullAxesBox(bool)`.

- [ ] Tests (`test-axisrect` or the rect's test file): `setFrame()` makes the four axes visible, the top and
  right axes follow the bottom and left ones (`linkTo`) and show no tick labels; `setFrame({.ticks = false,
  .grid = false})` hides every tick and both grids; a second `setFrame()` call is harmless; on a rect whose
  top/right axes exist already they are reused, not duplicated.
- [ ] Implement: `setFrame` = what `setupFullAxesBox(true)` did, plus the two options. Move every caller;
  `setupFullAxesBox(false)` callers become `setFrame()` (the ranges are linked from now on: say so in
  `migrating.md`).
- [ ] The annotation demo and the user-code programs that spell a bare frame by hand use
  `setFrame({.ticks = false, .grid = false})`.

### Task 2: pan and zoom by default

**Files:** `src/core.cpp` (constructor), tests that assume no interaction, examples/snippets that only enable
drag+zoom, `docs/interactions.md`, `docs/migrating.md`.

- [ ] Test: a new `QCustomPlot` has `interactions() == QCP::iRangeDrag | QCP::iRangeZoom`; a wheel event over its
  rect changes the range; `setInteractions(QCP::iNone)` turns it off.
- [ ] Implement the default. Delete every `setInteractions(QCP::iRangeDrag | QCP::iRangeZoom)` line that only
  restates it (keep lines that add other flags; write them as the full set they want).
- [ ] Tests that relied on no interaction (a synthetic mouse event expecting no range change) set
  `QCP::iNone` explicitly; list them in the report.

### Task 3: fit the data until a range is set

**Files:** `src/axis/axis-base.{h,cpp}`, `src/core.{h,cpp}` (where a replot is prepared), the drag/zoom paths in
`src/layoutelements/layoutelement-axisrect.cpp`, `docs/axes.md`, `docs/migrating.md`, examples/snippets that call
`rescaleAxes()` only to fit fresh data.

**Interfaces:**
- Produces: `bool QCPAxisBase::autoscale() const`, `void QCPAxisBase::setAutoscale(bool)` (+ chain op). Default
  `true`.

- [ ] Rule: an axis with `autoscale()` true fits its range to the data of the plottables drawn against it (same
  fit and margin as `rescaleAxes()`), once per replot when their data changed. Any `setRange`/`setRangeLower`/
  `setRangeUpper`/`scaleRange`/`moveRange` from code, or a user drag/zoom/rubber-band, turns it off;
  `rescaleAxes()` fits now and leaves the flag as it is. A range applied by a link (`linkTo`, shared axes) to a follower does not; a follower follows
  its source's autoscale. `setAutoscale(true)` turns it back on and fits at the next replot.
- [ ] Tests (one per line of the rule, plus the Review Focus lines 1-3): data added to a fresh plot is fitted after
  `replot()`; `setRange` before data → kept; a wheel zoom then more data → kept; a shared-x panel fits all rows
  together; 100 `addData` calls between two replots → one fit (count via a spy on `rangeChanged`).
- [ ] Find the one place a range change can tell "from a link" from "from code or the user" (read how `linkTo`
  propagates) and set the flag there, not in every setter.
- [ ] Delete `rescaleAxes()` calls in examples/snippets that only fit freshly added data; keep the ones after a
  user action or a deliberate refit.

### Task 4: colour cycle and line width

**Files:** `src/theme.{h,cpp}`, `src/plottables/plottable.{h,cpp}`, `plottable-draw-utils.{h,cpp}`
(`defaultPlottableColor`), every plottable's default pen/brush (grep `defaultPlottableColor`), the rect's adopt
path, `QCPLineOptions` in `layoutelement-axisrect.h`, `docs/styling.md`, `docs/graphs.md`, `docs/migrating.md`.

**Interfaces:**
- Produces: `QList<QColor> QCPTheme::colorCycle() const` / `setColorCycle(QList<QColor>)` (default: the ten
  colours of `defaultPlottableColor` today, matplotlib's tab10); `int QCPPlottable::cycleIndex() const`;
  `QCPLineOptions::width` of type `std::optional<QCP::PixelLength>`.
- Removes: `qcp::defaultPlottableColor(int)` (its callers read the theme cycle).

- [ ] Rule: a plottable added to a rect takes the rect's next cycle index (0, 1, 2, ... per rect, never reused
  after a removal); its default colour is `theme.colorCycle()[(cycleIndex + component) % size]`, read at draw
  time, so a theme change recolours it. An explicit pen or brush wins. A multi-component graph advances the rect's
  counter by its component count.
- [ ] Tests: three `ax->line()` get cycle colours 0, 1, 2; a second rect starts at 0; an explicit
  `.pen` keeps its colour; removing line 1 leaves line 2 on colour 2; `setTheme` with another cycle recolours
  lines 0 and 2 but not an explicitly coloured one; `.width = 1.5_px` gives a pen of width 1.5 in the cycle
  colour; `.pen` and `.width` together: the width wins on the given pen.
- [ ] Remove the hand-written tab10 colours from examples and snippets where the cycle now gives the same colour.
- [ ] Pictures: name every reference picture and doc image with two or more cycle-coloured plottables in one rect.

### Task 5: fluent axis handles, inset alignment by handle

**Files:** `src/layoutelements/layoutelement-axisrect.{h,cpp}`, `src/layout.{h,cpp}` (`setInsetAlignment`),
callers, `tests/auto/test-handle` (static_asserts pinning return types), `docs/concepts.md`, `docs/axes.md`.

- [ ] `axes()`, `axes(types)` return `QList<qcp::HandleFor<QCPAxis>>`; `addAxis(type, axis = nullptr)` returns
  `qcp::HandleFor<QCPAxis>`. `allAxes()` stays `QList<QCPHandle<QCPAxisBase>>` (it overrides the area's virtual and
  mixes axis kinds). Delete the separate `add<QCPAxis>(type)` template if `addAxis` now does the same (one
  spelling).
- [ ] `setInsetAlignment(const QCPHandle<QCPLayoutElement>& element, Qt::Alignment)` replaces the raw-pointer form;
  the `int index` form stays.
- [ ] Tests: `ax->addAxis(QCPAxis::atRight).setLabel("y2").setRange(0, 1)` compiles and applies;
  `for (auto a : ax->axes()) a.setVisible(true)` chains; a static_assert on each return type; inset alignment by
  handle, and by a dead handle → misuse report.
- [ ] `docs/concepts.md`: the rule "a getter of one object or a list of one kind returns fluent handles;
  `allAxes()` mixes kinds and returns plain ones".

### Task 6: colour bar gap

**Files:** `src/layoutelements/layoutelement-axisrect.{h,cpp}` (`placeColorScale`, `colorScaleExtent`), the
rect's ops, `docs/colormaps.md`.

**Interfaces:** `QCP::PixelLength QCPAxisRect::colorScaleGap() const` / `void setColorScaleGap(QCP::PixelLength)`
(+ chain op). Default `8_px`.

- [ ] Tests: with a rect-owned colour bar, the bar's inner edge is `8` px from the data rect's edge; `setColorScaleGap(0_px)`
  puts it flush (the old look); the rect's margin grows by the gap; a negative gap is a misuse report and changes
  nothing; a free-standing `QCPColorScale` (not rect-owned) is unaffected.
- [ ] Pictures: every reference picture and doc image with a rect-owned colour bar moves; name them.
