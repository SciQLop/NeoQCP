# NeoQCP 3.0 review fixes — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** every finding of the two Vibe reviews (`.superpowers/vibe-review/api-review.md`, `code-review.md`) fixed:
no raw pointer, cast or `new` left on a user path, matplotlib-named one-call shortcuts for every common shape, and
the large 2.x functions split into named steps.

**Architecture:** API tasks first (1–10), each changing one public shape plus its tests, docs and examples in the same
commit; then behaviour-preserving refactors (11–16) whose tests are the existing suite and the reference pictures.

**Tech Stack:** C++23, Qt 6.12.0, meson, Qt Test (`tests/auto/test-*/`, one `test-auto-tests` executable).

**Spec:** `docs/superpowers/specs/2026-12-03-neoqcp-3-review-fixes-design.md`

## Global Constraints

- Shortcut names, exactly: `bar`, `scatter`, `errorbar`, `hist`, `boxplot`, `curve`, `candlestick` (plottables);
  `axvline`, `axhline`, `axvspan`, `axhspan`, `rect`, `arrow`, `tracer` (items). Existing shortcuts keep their names.
- No deprecated forwarder, no second raw spelling kept for compatibility. 2.x member and method *names* stay.
- Signals keep raw pointers. Everything else a user touches is a handle.
- `[[nodiscard]]` on every query; a `bool` that only says "it worked" becomes `void`; creators returning handles and
  chainable setters are exempt. No `(void)` casts. Never run clang-format.
- Write the failing test first. Fix the root cause in the shared function, once.
- Every code style rule in `.superpowers/vibe-review/code-style-rules.md` applies to new code.
- Builds and tests on the Coder workspace (see the dispatch for the directory). One build or test run at a time, in
  the foreground, `-j 8` at most. Never `meson setup --reconfigure` unless a `meson.build` changed.
- Reference pictures are checked locally (Coder fonts differ): a refactor task that touches drawing says so in its
  report, and the controller compares the pictures.
- Commit with explicit pathspecs. Never commit `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`,
  `subprojects/*`, `opencode.json` or `*.orig`.

## Review Focus

- A position or anchor handle kept after its item is removed: every access reports one misuse, never a crash (Task 1).
- An item creator that returns an empty handle (the add was refused): creation mode cancels cleanly, emits
  `itemCanceled`, no positioner call (Task 2).
- A positioner whose lambda type does not match the item the creator made: one misuse report, no call (Task 2).
- A shortcut given axes of another rect, or a dead axis handle: an empty handle and one misuse, as `add<T>()` (Task 6–8).
- `hist` / `boxplot` given empty or all-NaN samples: an empty plottable, no division by zero (Task 7).

---

### Task 1: Item positions and anchors are part handles

**Files:** `src/items/item.h`, `src/items/item.cpp`, every `src/items/item-*.h/.cpp` with a
`QCPItemPosition* const` or `QCPItemAnchor* const` member (12 headers), `docs/concepts.md` ("What stays raw"),
`docs/plans/neoqcp-3/milestone-5b-rulings.md` (R-3 note), snippets/examples/tests that use the members
(`grep -rn "QCPItemPosition\*\|QCPItemAnchor\*" examples docs/snippets tests`).
Test: `tests/auto/test-item-position/`.

**Interfaces:**
- Produces: public members `const QCPItemPositionOps position;` / `const QCPItemAnchorOps left;` etc. (same names);
  `QCPItem::createPosition(name)` → `QCPItemPositionOps`; `createAnchor(name, where)` → `QCPItemAnchorOps`;
  `QCPItemPosition::setParentAnchor(const QCPItemAnchorOps&, bool keepPixelPosition = false)` (and `X`/`Y`) replace
  the `QCPItemAnchor*` forms; `anchor + QCP::PixelOffset` works on `QCPItemAnchorOps`.
- The library's per-frame paths read raw through `positionsRaw()` / `anchorsRaw()` / private accessors (ruling R-6).

- [ ] **Step 1: failing tests** in `test-item-position`: `positionMemberIsAHandle` (`static_assert(std::same_as<
  std::remove_cv_t<decltype(QCPItemText::position)>, QCPItemPositionOps>)`); `memberHandleReadsNoneAfterRemoval`
  (keep `auto p = text->position;` copy, `plot.removeItem(text)`, process deferred deletes, `QVERIFY(!p)`, a
  `p.setCoords(1, 2)` reports exactly one misuse via the test misuse handler); `parentAnchorTakesAHandle`
  (`arrow->start->setParentAnchor(label->left)` compiles and `arrow->start->parentAnchor()` names `label->left`).
- [ ] **Step 2:** build, run, see them fail (compile failure counts for the `static_assert`).
- [ ] **Step 3:** change the members and the two creators; port the setters; port `item.cpp` and every item's own
  code to raw accessors on hot paths; update callers in examples, snippets and tests; rewrite the R-3 bullet of
  `concepts.md` "What stays raw" (positions and anchors are no longer there) and append a one-line note under R-3 in
  `milestone-5b-rulings.md`: "2026-12-03: positions and anchors moved to part handles (review fixes Task 1)".
- [ ] **Step 4:** full suite green.
- [ ] **Step 5:** commit `feat(items)!: positions and anchors are part handles`.

### Task 2: Typed item creation callbacks

**Files:** `src/core.h`, `src/core.cpp` (creation mode), `docs/snippets/items.cpp` (`items_creation`),
`docs/interactions.md` if it shows the signatures. Test: `tests/auto/test-creation-mode/`.

**Interfaces:**
- `template <class F> void setItemCreator(F creator)`: `creator(QCustomPlot&, QCPHandle<QCPAxis> key,
  QCPHandle<QCPAxis> value)` returns any `qcp::HandleFor<T>` / `QCPHandle<T>` with `T` derived from `QCPItem`.
- `template <class F> void setItemPositioner(F positioner)`: the item type is the first parameter's pointee/handle
  type, deduced from `F`'s call operator (`QCPItemSpan*` or `qcp::HandleFor<QCPItemSpan>`); the library
  `qobject_cast`s once and reports one misuse (no call) on a mismatch. Remaining parameters unchanged.
- The stored type stays a `std::function` over `QCPItem*` internally (the template only adapts); `itemCreated(QCPItem*)`
  stays a raw signal.

- [ ] **Step 1: failing tests:** `creatorReturnsAHandle`; `positionerGetsTheTypedItem` (lambda takes `QCPItemSpan*`,
  no cast, sees the range set); `positionerTypeMismatchReportsOnce`; `refusedCreatorCancels` (creator returns an
  empty handle → `itemCanceled` emitted, positioner never called).
- [ ] **Step 2:** see them fail. **Step 3:** implement; port the snippet (no `static_cast` left in
  `docs/snippets/items.cpp`). **Step 4:** suite green. **Step 5:** commit `feat(core): typed item creator and positioner`.

### Task 3: Lane layouts come from `add<>()`

**Files:** `src/construct.h`, `src/plottables/plottable-intervals.h/.cpp`, `src/plottables/lane-layout.h`,
`docs/snippets/plottables.cpp` (`plottables_intervals`). Test: `tests/auto/test-intervals/`.

**Interfaces:** `qcp::Construct<QCPLaneLayout>` so `plot.add<QCPLaneLayout>()` returns `QCPHandle<QCPLaneLayout>`
owned by the plot; `QCPIntervals(QCPHandle<QCPLaneLayout> layout = {}, ...)` and
`QCPIntervals(Columns, QCPHandle<QCPLaneLayout> layout = {})` replace the raw-pointer constructors.

- [ ] Steps 1–5 as Task 2: tests `laneLayoutFromAdd` (owned by the plot: deleting the plot frees it, no leak under
  ASan), `intervalsTakeTheLayoutHandle`, `deadLayoutHandleReportsOnce`; port the snippet (no `new` left); commit
  `feat(intervals): lane layouts are made with add<>() and passed as handles`.

### Task 4: `QCPTheme::create(owner)`

**Files:** `src/theme.h/.cpp`, `docs/snippets/styling.cpp` (two sites), `docs/styling.md` if it names the constructor.
Test: the theme test dir (`grep -l QCPTheme tests/auto/*/`).

**Interfaces:** `[[nodiscard]] static QCPHandle<QCPTheme> create(QObject* owner);` next to `light`/`dark`, a theme
with the light defaults.

- [ ] Steps 1–5: test `createGivesAnOwnedHandle`; port both snippet sites to `QCPTheme::create(customPlot)`; commit
  `feat(theme): create() factory`.

### Task 5: `component(i)` is read-only

**Files:** `src/plottables/plottable-line.h/.cpp`, `docs/graphs.md` (the warning at :330-332 goes),
callers (`grep -rn "component(" src examples docs/snippets tests`). Test: `tests/auto/test-color-cycle/` or the line
component tests (`grep -l setComponentVisible tests/auto/*/`).

**Interfaces:** public `const QCPGraphComponent& component(int) const` only; the mutable overload becomes private
(library use). Every field a user may change has a `setComponent<Field>(int, value)` setter that redraws:
existing `Visible`, `InLegend`, `LineStyle`, `ScatterStyle`, plus `setComponentName(int, QString)`,
`setComponentPen(int, QPen)`, `setComponentSelectedPen(int, QPen)` if missing. `hiddenByErrorBars`, `themed`,
`cycleOffset`, `selection` stay library-owned.

- [ ] Steps 1–5: test `componentIsReadOnly` (`static_assert` that `component(0)` on a non-const line is a const ref),
  `setComponentPenRedraws` (layer marked dirty); port callers; drop the guide warning; commit
  `feat(line)!: component() is read-only; setters per field`.

### Task 6: Axes in the shortcut options

**Files:** `src/layoutelements/layoutelement-axisrect.h` (`QCPLineOptions`), `axisrect-shortcuts.h`,
`docs/snippets/axes.cpp:78`, `docs/concepts.md:58`, `examples/plots/mainwindow.cpp` (`add<QCPGraph>(top, right)`).
Test: `tests/auto/` shortcut tests (`grep -l "line(" tests/auto/*/*.cpp | head`).

**Interfaces:** `QCPLineOptions` gains `QCPHandle<QCPAxis> keyAxis = {}; QCPHandle<QCPAxis> valueAxis = {};`
(empty = the rect's default pair). An axis not of this rect → empty handle, one misuse, as `add<QCPGraph>(key, value)`.
Every plottable shortcut of Task 7 takes the same two fields.

- [ ] Steps 1–5: tests `lineOnSecondValueAxis`, `lineOnForeignAxisRefused`; port the three sites to
  `ax->line(x, y, { .valueAxis = right })`; commit `feat(shortcuts): axes as line options`.

### Task 7: Plottable shortcuts with matplotlib names

**Files:** `src/layoutelements/layoutelement-axisrect.h` (declarations + one options struct per shape),
`src/layoutelements/axisrect-shortcuts.h` (definitions). Test: new `tests/auto/test-shortcuts-mpl/` (add to
`tests/auto/meson.build`).

**Interfaces** (all members of `QCPAxisRect`, all return the ops handle `add<T>()` returns, all options carry
`keyAxis`/`valueAxis` plus the fields named):
- `bar(keys, values, QCPBarOptions{brush, pen, width, name})` → `QCPBars`
- `scatter(keys, values, QCPScatterOptions{scatterStyle, pen, name})` → `QCPGraph` with `lsNone`
- `errorbar(keys, values, errors, QCPErrorbarOptions{pen, capWidth, name})` and
  `errorbar(keys, values, lower, upper, ...)` → `QCPGraph` with one value column and two error columns wired by
  `setComponentErrorBars` (spec decision)
- `hist(samples, QCPHistOptions{bins, brush, pen, name})` → `QCPHistogram`
- `boxplot(keys, samplesPerKey, QCPBoxOptions{width, brush, pen, name})` → `QCPStatisticalBox`, quartiles and
  whiskers computed from the samples (1.5 IQR whiskers, as matplotlib); also `boxplot` from precomputed columns
  (key, min, q1, median, q3, max) as the constructor takes them
- `curve(t, keys, values, QCPLineOptions)` → `QCPCurve`
- `candlestick(keys, open, high, low, close, QCPCandlestickOptions{style = csCandlestick, width, name})` → `QCPFinancial`

- [ ] **Step 1:** one failing test per shortcut: it returns a live handle of the right type with the data in it, and
  the option fields land (`bar` brush, `hist` bin count, `boxplot` median of `{1,2,3,4,100}` is 3 and 100 is an
  outlier); plus the Review Focus cases (empty / all-NaN samples for `hist` and `boxplot`, foreign axis).
- [ ] Steps 2–5; commit `feat(shortcuts): bar, scatter, errorbar, hist, boxplot, curve, candlestick`.

### Task 8: Item shortcuts

**Files:** as Task 7. Test: `tests/auto/test-shortcuts-mpl/`.

**Interfaces** (`QCPShapeOptions` or a named struct where an item needs more):
- `axvline(double key, QCPShapeOptions)` / `axhline(double value, ...)` → `QCPItemStraightLine` through the point,
  vertical / horizontal, in data coordinates of the rect's default axes
- `axvspan(double lower, double upper, QCPShapeOptions)` / `axhspan(...)` → `QCPItemSpan` (`Qt::Vertical` /
  `Qt::Horizontal`)
- `rect(QCP::Position a, QCP::Position b, QCPShapeOptions)` → `QCPItemRect` (like `ellipse`)
- `arrow(QCP::Position from, QCP::Position to, QCPArrowOptions{pen, head = QCPLineEnding::esSpikeArrow})` →
  `QCPItemLine`
- `tracer(const QCPHandle<QCPGraph>& graph, double key, QCPTracerOptions{style, size, pen, brush})` → `QCPItemTracer`

- [ ] Steps 1–5 with one test per shortcut; commit `feat(shortcuts): axvline, axhline, axvspan, axhspan, rect, arrow, tracer`.

### Task 9: `[[nodiscard]]` sweep

**Files:** every header under `src/` (the review's list is the starting point: `data-locator.h`, `axis/axis.h`
`linkedCoordToPixel`, `layout.h`, `layoutelement-axisrect.h`, `core.h`, `plottable.h:308-311`, `graph-fill.h`,
`intervals-algo.h`, `plottable-draw-utils.h`, `graph-resampler.h`), `docs/migrating.md:94`. Test:
`tests/cmake/check-sources.py` gains a check, or a new script check, that fails on a public non-void, non-exempt
declaration without `[[nodiscard]]` in `src/**/*.h`.

- [ ] **Step 1:** write the check (exempt: constructors, operators, functions returning `qcp::HandleFor`/ops handles
  or `*Ops` by value from a setter, `Q_INVOKABLE` slots returning `void`); run it, see it list the gaps.
- [ ] **Step 2:** queries get `[[nodiscard]]`; `addToLegend`, `removeFromLegend`, `moveLayer`, `removeAt`, `remove` and
  other success-only `bool`s become `void` (check each caller; a caller that used the bool asks a query instead).
- [ ] **Step 3:** make `migrating.md:94` true. **Step 4:** check passes, suite green. **Step 5:** commit
  `fix(api): nodiscard on every query; success-only bools are void`.

### Task 10: Guide prose and the `plots` demo

**Files:** `docs/plottables.md:5`, `docs/getting-started.md:127`, `docs/concepts.md:34`, the snippets that can now use a
shortcut (`docs/snippets/plottables.cpp` bars/curve/financial/box, `items.cpp` line/rect/tracer/spans),
`examples/plots/mainwindow.cpp` (every `new QCPAxisRect`, `new QCPLayoutGrid`, `new QCPPolarArea`, raw `T*` locals).
Test: the doc snippets build and their reference pictures are unchanged (controller compares locally).

- [ ] Port; `grep -n "new QCP" examples docs/snippets` lists nothing but `std::make_unique` sites; commit
  `docs: shortcuts and handles in the guide and the plots demo`.

### Task 11: Axis painter `draw` in named steps

`src/axis/axis.cpp:2533-2796`. Extract `drawBaseline`, `drawTicks(positions, lengthIn, lengthOut, pen)` (one body for
ticks and subticks), `drawEndings`, `drawTickLabels`, `drawAxisLabel`, `updateSelectionBoxes`; `draw` reads as the
phase list, no section comments left. Tests: suite + reference pictures. Commit `refactor(axis): painter draw in steps`.

### Task 12: Item position resolution

`src/items/item.cpp`: `setPixelPosition` (1135-1326) gets one per-slot helper called for X and Y; `pixelPosition`
(924-1053) clamps NaN in one place. Test: `test-item-position` gains `nanCoordsGiveZeroPixel` for each of the three
paths (anchored frame, frame, plain) before the change. Commit `refactor(items): one slot inversion, one NaN clamp`.

### Task 13: `core.cpp`

- One `forEachRhiLayer` (or one combined list) replaces the three copies (3861-3897, 4490-4510, 4531-4544).
- `emitClickSignal` / `emitDoubleClickSignal` share one dispatch (5175-5212).
- One export-viewport guard (RAII) for `savePdf`, `toPixmap`, `toPainter`.
- `replot`, `executeRenderPass`, `setupPaintBuffers` read at one level (extract `preparePaintPass`,
  `compositeBuffer`, `bufferNeedsClear`, `assignLayerBuffers`).
- Move the RHI and paint-buffer functions to `src/core-rhi.cpp` (declarations stay in `core.h`); add it to
  `meson.build` and `tests/cmake` source lists (`tests/cmake/check-sources.py` must pass).
Tests: suite + pictures. One commit per bullet.

### Task 14: Sibling duplicates in axis and graph

- `QCPAxis::coordToPixel` / `pixelToCoord` (axis.cpp 1720-1893) share the scale mapping.
- `QCPGraph::selectTestRect` (plottable-graph.cpp 1480-1589): one `collectRuns(begin, end, inside)`.
- `nearestMappedPoint` / `nearestDataPoint` (1725-1887): shared `updateNearest` and `setHitDetails`.
Tests: suite; add `coordToPixelRoundTrips` over linear/log/symlog × reversed × both orientations before the change
if no such test exists. One commit per bullet.

### Task 15: Remaining long functions

- `QCPPolarGraph::draw` (polargraph.cpp 493-731): the lambdas become file-local functions.
- `QCPLayout::getSectionSizes` (layout.cpp 1224-1370): `simplify:` comment naming the O(n²) failsafe and the upgrade
  path; the inner passes become named helpers.
- `QCPGridRhiLayer::rebuildGeometry`: one `appendDrawGroup`.
- `QCPFinancial::paintLegendIcon`: one drawing helper per style.
- `QCPColorGradient::loadPreset`: a table of `{preset, interpolation, stops}` like `colorgradient-tables.h`.
Tests: suite + pictures (`test-gradient-presets` must stay green). One commit per bullet.

### Task 16: Mechanical leftovers

- The three `(void)x;` become `[[maybe_unused]]` on the declaration (`line-extruder.cpp:41`,
  `graph-resampler.h:48`, `abstract-multi-datasource.h:41`).
- Rename `src/datasource/abstract-datasource.h` → `datasource.h`, `abstract-datasource-2d.h` → `datasource-2d.h`,
  `abstract-multi-datasource.h/.cpp` → `multi-datasource.h/.cpp`; update includes, `meson.build`, CMake lists,
  `qcp.h`; `git mv` so history follows.
Tests: suite, `check-sources.py`, clang check. Commit `chore: maybe_unused; datasource file names match classes`.
