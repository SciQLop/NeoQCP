# NeoQCP 3.0 strong types in the user API Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development to implement this plan
> task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a value of one space or unit cannot be passed where another is expected: positions, pixel lengths,
angles, widths in mixed spaces, grid cells, durations, fractions.

**Architecture:** extend the existing type family of `src/coords.h` (`QCP::Data`, `Pixels`, `AxisRatio`,
`PixelOffset`, `PixelLength`, `Position`) with a few new value types, then retype the public signatures batch by
batch. Each batch replaces the bare signature (no twin) and moves every caller.

**Tech Stack:** C++23, Qt 6.12, meson, QtTest.

**Spec:** maintainer 2026-11-22: "push a bit strong types in the user API, this is a quite good practice in
general". Inventory: `docs/plans/neoqcp-3/strong-types-v2.md` (row ids A*, B*, C*, D*, N* below are its rows;
it has the file:line and call-site counts). Runs after the decisions bundle
(`2026-11-22-neoqcp-3-decisions-bundle.md`).

## Global Constraints

- Branch `neoqcp-3.0`; explicit pathspecs; never commit `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`,
  `subprojects/*`; never push.
- A failing test before every change: for a retyped signature, a compile-time test that the bare form no longer
  compiles (`static_assert(!std::is_invocable_v<...>)` or a `requires` check) plus a runtime test of the typed form.
- No twins, no forwarders: the typed signature replaces the bare one in the class and in its `*Ops` class; every
  caller in src, examples, docs/snippets, tests moves. `tests/check-old-idioms.py` gains the removed spellings.
- No behaviour change in a typing batch: same numbers, same directions, same rounding as before.
- Docs: `docs/concepts.md` gets the type family table (one row per type, how to write it); each batch updates the
  pages of the APIs it touches and adds a `docs/migrating.md` line per removed spelling.

## Design rulings (the inventory's section 5)

1. Construction is explicit: braces (`QCP::Pixels{1, 2}`) or literals (`8_px`, `45_deg`); no implicit conversion
   from a number.
2. Literals: `_px` (exists) and `_deg`. Degrees only; no radians type.
3. One `QCP::Degrees`; each function keeps its direction (connectors counter-clockwise y-up, Qt rotations
   clockwise) and documents it. No sign flip in this plan.
4. `PixelLength` stays `double`; a layout that needs whole pixels rounds with `std::lround`, as the `int` setters
   behaved when given whole numbers. Properties that were `int` become `PixelLength`.
5. `PixelLength` arithmetic: `+`, `-` between lengths, `*` and `/` by a `double`, comparisons, unary minus. Nothing
   else.
6. `setRange(lower, upper)` stays (row A4 is not typed): both numbers are in the same space, `QCPRange` already
   normalises, and it is matplotlib's `set_xlim(a, b)` form. `QCPRange` stays the 1-D interval type.
7. Mixed-space widths: one `QCP::Length = std::variant<PixelLength, DataLength, RatioLength>` replaces the
   `setWidthType`/`setSpacingType` enum setters (B8, N34, N35, box half of B10).
8. Two grid types: `QCP::CellIndex{int key; int value;}` (which cell) and `QCP::GridSize{int key; int value;}`
   (how many); bins use `GridSize`. An index and a count are the classic mix-up.
9. The fluent position setters take any `QCP::Position`; a space an item cannot use is a misuse report.
10. `QCP::Pixels` gets an explicit constructor from `QPointF` (mouse-event code stays short).
11. `QCP::Fraction` outside [0, 1] is a misuse report and the setter changes nothing (the setter rule).
12. A struct with designated initialisers beats a strong type when the call has three or more values, or values
    with defaults (export options, error bars, OHLC data). A strong type is for one quantity or one pair.
13. Getters, signals and `Q_PROPERTY` use the typed value (register each with `Q_DECLARE_METATYPE` where a
    property needs it; `PixelLength` in `QCPItemAnnotation::shrink` is the precedent).
14. Python converter cost accepted; the only variants are `Position` (exists) and `Length`.

## Review Focus

- A literal or brace at every call site still produces the same number as before (no unit slip: `6` → `6_px`, not
  `6_px * scale`): pictures must not move (reference pictures checked locally by the controller per batch).
- Integer-backed layout values: a former `int` setter fed a whole number lays out exactly as before.
- Typed `Q_PROPERTY`s still read/write through `QObject::property`/`setProperty`.
- Misuse paths: a negative `PixelLength` where a length must be ≥ 0, a fraction outside [0, 1], an unsupported
  position space — each reported, nothing changed.
- The `Ops` setter and the class setter take the same type (a static_assert per retyped pair).

---

### Task 1: the type family

**Files:** `src/coords.h`, `src/coords.cpp`, `tests/auto/test-coords` (or the coords test file), `docs/concepts.md`.

**Produces:** `QCP::Degrees{double}` + `_deg`; `QCP::DataLength{double}`; `QCP::RatioLength{double}`;
`QCP::Length` (variant); `QCP::Fraction{double}`; `QCP::CellIndex`; `QCP::GridSize`; `QCP::Extent{QCPRange key;
QCPRange value;}`; `PixelLength` arithmetic (ruling 5); `QCP::Pixels(QPointF)` explicit (ruling 10). Each
`constexpr`, comparable (a defaulted member `operator==`/`<=>`; replace the free `PixelLength operator==` the decisions
bundle added at `src/coords.h` ~90, keep its `Q_DECLARE_METATYPE`), printable to `QDebug`.

- [ ] Tests: construction forms of ruling 1 compile, implicit ones do not; arithmetic of ruling 5; `45_deg`
  `.value == 45`; equality; `QDebug` output.

### Task 2: positions (inventory batch 1: A1, N1-N11, N13, N14)

- [ ] The 23 `(double key, double value)` Ops setters take `QCP::Position`; `QCPItemPosition::setCoords` (both
  forms) and `setPixelPosition` are deleted (`set(QCP::Position)` covers them); `zoomAt(QCP::Pixels, double)`,
  `panByPixels(QCP::PixelOffset)`; `addInset(QCP::AxisRatio topLeft, QCP::AxisRatio bottomRight)`.
- [ ] Tests: per Ops class one typed call; an unsupported space → misuse (ruling 9).

### Task 3: grids, extents, drag/zoom axes (batch 2 without A4: A7-A11, N37)

- [ ] `setRangeDragAxes(h, v)`/`setRangeZoomAxes(h, v)` deleted (the list overload deduces orientation);
  `setRangeZoomFactor(Qt::Orientation, double)` replaces the pair; colour map data `setRange(QCP::Extent)`,
  `setSize(QCP::GridSize)`, `setCell/setAlpha(QCP::CellIndex, ...)`, `setData(QCP::Data, double z)`;
  `QCPHistogram2D::setBins(QCP::GridSize)`.

### Task 4: axis and layout pixel lengths (batch 3: B1-B3, B5, B6, N21-N25)

- [ ] `PixelLength` on tick/sub-tick lengths (the `(inside, outside)` pairs deleted, In/Out setters kept),
  paddings, offset, grid spacing, colour bar width, legend icon padding, selection tolerance; `(int, int)` twins of
  `QSize` setters deleted. Also give `QCPAxisOps` the `setTickLengthIn/Out` the polar ops already have.

### Task 5: shape pixel lengths (batch 4: B9, errorbar half of B10, N26-N32)

- [ ] `PixelLength` on scatter size (ctor + `setSize`), tracer size, line ending width/length, bracket length,
  error-bar whisker, stacking/symbol gaps, corner radii, selection bracket; `setComponentErrorBars` takes
  `QCPGraph::ErrorBars` (designated init, `PixelLength` cap).

### Task 6: angles and mixed-space widths (batch 5: N15-N20, B8, box half of B10, N34, N35)

- [ ] `QCP::Degrees` on tick-label rotation (cartesian and polar), text rotation, polar `setAngle`,
  `QCPTextStyle::rotation` (renamed from `rotationDegrees`), connector angles; `QCP::Length` on bars/financial
  width, bars group spacing; `DataLength` on box width and box whisker; the `WidthType`/`SpacingType` enums and
  their setters are deleted.

### Task 7: structs, durations, fractions, modes (batch 6: B7, B11, C6, D2, N33, N36, N38, N39)

- [ ] `QCPExportOptions{QSize size; double scale; ...}` for `toPixmap`/`save*`; `QCPGraph::Fill` for
  `setComponentFill`; `QCPFinancialData`/`QCPStatisticalBoxData` for `addData`; `std::chrono::milliseconds` for
  the busy delays and swap debounce (the `Ms` suffix dropped); `QCP::Fraction` for `setRescaleMargin` and
  `setColorStopAt`; `QCP::NumberFormat` for `setNumberFormat`; a `QCP::Anchor` type for the text item's position
  alignment. Plus the misuse reports of C1 (unknown layer name) and C5 (null ticker), if missing.
