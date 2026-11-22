# NeoQCP 3.0 — examples migration: rulings and deferred items

Every example and doc snippet now uses the 3.0 API; a guard test (`tests/check-old-idioms.py`, meson test
`check-old-idioms`) keeps the 2.x calls out, with each deliberate exception listed by its exact line. Branch
`neoqcp-3.0`, `1e21534a..` the commit that adds this file (63 commits, not pushed). Plan:
`docs/superpowers/plans/2026-11-21-neoqcp-3-examples-migration.md` (P-1..P-6 approved by the maintainer). Spec:
`docs/plans/neoqcp-3/examples-migration.md`. API gaps found on the way: `docs/plans/neoqcp-3/examples-findings.md`
(26 rows: 16 fixed, 10 backlog).
Implementer: opencode (DeepSeek V4.1 Flash, auto mode; a fresh session from Task 9 group 3 on); task, re-review and
final reviews by Claude subagents (opus for task and final reviews, sonnet for scoped re-reviews).

## Results

- Coder (GCC): `build` (with examples), `build-asan` and `build-fco` each 4605 passed, 0 failed, 164 skipped (the
  skips need a QRhi), no sanitizer report. Local Qt 6.12 under Xvfb: whole `auto-tests` 4769/0/0, reference pictures
  included; `doc-snippets`, `check-old-idioms`, `test-options-initialisers`, `check-sources.py` green.
- Pictures: every classic demo rendered before (`plots --shots`) and after; every changed demo picture and all 37
  changed doc images looked at. The doc images had not been re-rendered since milestone 5c: most changes are the
  data margins the library has added since, plus colour bars moved into the rect margin.

## Library changes the examples forced

- One text colour rule (P-1): a colour given to a text item survives `setTheme`; an unset one follows the theme at
  draw time; `setColor(QColor())` goes back to the theme; HTML rich text follows it too.
- Plots with no size yet: an area of no size maps ratios to its corner; data-placed content is not drawn while the
  frame cannot map (no NaN reaches Qt); scatter shapes skip a point that cannot be placed.
- `ax->line` options: `pen` is `std::optional<QPen>` (an explicit black pen is used; none keeps the graph's colour).
- Titles: `setTitle(text, QCPTextStyle)` (font and colour), `titleElement()` (its text drives `titleChanged`, its
  visibility follows its text), the title font survives an application font change, a title with no top axis takes
  the theme foreground.
- Chains: the rect shortcuts and axis accessors return the fluent handle; new chain ops for ticks, tick-label
  rotation, upper ending, a range value, antialiasing, selectable, bar stacking.
- `setInsetAlignment(element, …)`; every public options struct defaults every member (no
  `-Wmissing-field-initializers` on a partial designated initialiser).

## Rulings

- R-1 (pre-flight): the unused `auto graph` belongs to `docs/snippets/items.cpp`, so Task 9, not Task 8.
- R-2 (Task 1): HTML rich text ignoring the colour was pre-existing and logged first (row 1); the final review made
  it a must-fix and it was fixed. Cost if wrong: none now.
- R-3 (Tasks 2, 3, 9): three findings were bugs a user hits, so they were fixed in the task that met them, not
  logged: a replot before layout aborted on a ratio item (row 2), NaN pixels before layout (row 3), the
  missing-field-initializer warning on partial options (row 26). Cost if wrong: longer tasks.
- R-4 (Task 3): shortcuts returning plain handles (row 7) fixed at the start of Task 4, since chaining is a stated
  3.0 rule.
- R-5 (Task 4): `add<T>(key, value)` with handles already worked (a handle converts to `T*`); no overload added; the
  raw form and its callers stay.
- R-6 (Task 9): a textual sweep of the snippets broke the snippets that clear the layout; they were rewritten by hand
  in three groups (R1), deliberate keeps listed (R2), colour bars through `ax->colorScale()` unless the snippet
  teaches a free scale (R3). Cost if wrong: snippet rework.
- R-7 (Task 9): the re-rendered doc images are committed as the current truth (they were stale since 5c). Cost if
  wrong: images re-taken.
- R-8 (Task 9): one scoped re-review covered fix rounds 2 and 3 (disjoint files). Cost if wrong: a defect found one
  round later.
- R-9 (final): the final review's minors that are bugs (silent unstacking through a dead bar handle, colour reset,
  fragile title-font test, black title on a dark theme, a reset that emitted with no change) were regraded and fixed.
- R-10 (final): handle consistency is left to the maintainer — `axes()`, `addAxis()`, `allAxes()` return plain
  handles while `xAxis()`/`axis()` return fluent ones; `setInsetAlignment` takes a raw element pointer; the Python
  bindings will need to map each fluent handle type. Cost if wrong: an API reshuffle before 3.0 is frozen.

## Deferred

- Backlog API gaps (findings rows 8, 13, 14, 17-24): plain handles from `axes()`; `grid()` has no handle; no spanning
  or fixed-size grid cell; click signals hand out raw pointers; an axis value tag; a frame-box option; pan/zoom on by
  default; fit ranges on first data; a colour cycle per rect and a line width option; a legend title; chains on the
  polar area's axes. Rows 19-22 are behaviour changes for the maintainer to decide.
- A user's `titleElement()->setVisible(false)` is undone by the next text change (documented); removing the title
  element does not emit `titleChanged`; a redundant `markLayoutAppearanceDirty` in `setTitle`.
- Not pinned by a test (Qt semantics): explicit HTML colours in a rich text still win over the item's colour; a
  selected HTML rich text draws in the selected colour.
- The ColorMap demo repeats its field name in the colour-scale label only; the space-weather snippet keeps a
  hand-built second rect (the grid would widen the field panel around the colour bar).
