# One colour map — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this
> plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `QCPColorMap` and `QCPColorMap2` become one class, `QCPColorMap`, filled from arrays or cell by cell, that looks the same either way.

**Architecture:** `QCPColorMapData` shares its cells between copies, so a job reads a free copy. A grid source feeds those copies to the engine of
`QCPColorMap2`, which learns whole outer cells, smoothing and alpha while both classes still exist. Then the classic drawing code goes and the
engine takes the name.

**Tech Stack:** C++23, Qt 6.12 (QtTest, one `auto-tests` binary), Shiboken6 6.12.0 bindings, pytest.

**Spec:** `docs/superpowers/specs/2026-12-25-neoqcp-3-one-colour-map-design.md`. The inventory of both classes with their users is
`.superpowers/sdd/one-colour-map/inventory.md` (not committed).

## Global Constraints

- Branch `feat/one-colour-map` from `neoqcp-3.0`. Nothing is pushed.
- No test-only hooks in the library, no library change that only serves a test, no forwarders for old names.
- `[[nodiscard]]` on queries; no `(void)` casts. Never run clang-format. Clang 17, GCC 14 and MSVC must compile it.
- Test first and watch it fail; root causes. Small functions; comments only for a non-obvious "why".
- No reference or guide picture is replaced without the maintainer.
- Each task ends with `clang++ -fsyntax-only` on every changed `.cpp`, `tests/cmake/check-sources.py`, the C++ suite on Coder (`build`, then
  `build-asan`), and a commit. New source files go in both `meson.build` and `CMakeLists.txt`.
- The resampling rows of the benchmark (`QCPColorMap2_*`) stay within 5 % of `bd634a16`, measured on Coder before and after tasks 3 and 4.

## Review Focus

- A cell edited while a job reads the grid: the job sees the old cells, the next picture the new ones (Task 2).
- `setCell()` then `rescaleDataRange()` with an older picture on screen: fits the new cells (Task 5).
- A pan that ends inside an outer half cell: that cell fills the view (Task 3).
- Smoothing next to a NaN hole or a gap: the hole keeps its size and shape (Task 4).
- A map given arrays, then cells, then arrays: each replaces the other, and `data()` tells the truth (Task 5).

---

### Task 1: Cells shared between copies

**Files:** create `src/datasource/colormap-data.{h,cpp}` (moved out of `plottable-colormap.{h,cpp}`); modify `src/datasource/resample.cpp`,
`src/datasource/histogram-binner.h`, `src/plottables/plottable-colormap.{h,cpp}`; test `tests/auto/test-colormap`, `tests/auto/test-handle`.

**Interfaces, produced:**
- `QCPColorMapData(int keySize, int valueSize, const QCPRange& keyRange, const QCPRange& valueRange, QVector<double> cells)`; cells row by
  row, `valueIndex * keySize + keyIndex`. A wrong count is one misuse report and an empty grid. Bounds are computed.
- `const double* rawData() const`, `const unsigned char* rawAlpha() const` (null without alpha). No mutable `rawData()`, here or in the handle.
- `data(double, double) const`, `alpha(int, int) const`.
- `QCPColorMapDataOps`: `fillAlpha(unsigned char)`, `clearAlpha()`, `coordToCell(double, double, int*, int*)`, `cellToCoord(int, int, double*, double*)`.

- [ ] Tests, in `test-colormap`: `aCopyOfTheCellsSharesThem` (`copy.rawData() == original.rawData()`), `anEditOfACopyLeavesTheOriginal` for every
  writing method (data-driven: setCell, setData, fill, clear, setSize, setAlpha, fillAlpha, clearAlpha), `aCopyRepaintsNoMap` (no repaint queued
  when a copy of a map's data is edited), `cellsGivenToTheConstructorAreTheGrid`, `aWrongNumberOfCellsIsAMisuse`.
- [ ] Watch them fail, then replace the two raw arrays by `QVector`, and let copy construction and assignment copy members, except the owner.
- [ ] `resample()` and `bin2d()` fill a vector and construct the grid from it.
- [ ] `QCPColorMap_SetCell1M` and `QCPColorMapData_ConstructLarge` before and after: report; a loss above 10 % is looked into.
- [ ] Suites, commit `refactor(colormap): cells shared between copies`.

### Task 2: A source over cells

**Files:** create `src/datasource/grid-source-2d.h`; modify `src/datasource/resample.cpp`, `src/datasource/datasource-2d.h`; test
`tests/auto/test-datasource2d`.

**Interfaces, produced:** `class QCPGridSource2D final : public QCPDataSource2D`, constructed from a `QCPColorMapData` by value;
`const QCPColorMapData& cells() const`. Column `i` and row `j` lie where `cellToCoord(i, j)` puts them.

- [ ] Tests: `aGridSourceAnswersLikeArrays` (every query of the interface against a `QCPSoADataSource2D` with the same numbers),
  `aGridResamplesLikeArrays` (equal grids out of `resample()`, linear, log and symlog axes, serial and parallel),
  `oneColumnFillsItsRange`, `oneRowFillsItsRange`, `anEditDuringAJobIsNotSeenByIt` (blocking scheduler as in `test-pipeline`).
- [ ] Implement; the resampler reads the grid's rows with a stride, through an accessor of its own, never cell by cell through virtual calls.
- [ ] Suites, commit `feat(colormap): a data source over a grid of cells`.

### Task 3: Whole outer cells

**Files:** modify `src/datasource/datasource-2d.h`, `src/datasource/resample.{h,cpp}`, `src/plottables/plottable-colormap2.{h,cpp}`,
`src/data-locator.cpp`; test `tests/auto/test-colormap`, `test-datasource2d`, `test-data-locator`.

**Interfaces, produced:**
- `virtual QCPRange QCPDataSource2D::xExtent(const QCPScale& scale) const` and `yExtent(...)`: the range the cells cover on such an axis. The
  default goes half a cell beyond the outer centres, by the rule the resampler spreads samples with; the grid source answers its own range
  for one column or row.
- `QCPColorMap2::tightBoundary()`, `setTightBoundary(bool)`, `tightBoundaryChanged(bool)`; default `false`.

- [ ] Tests: `theOuterCellsAreWhole` and `aTightBoundaryEndsAtTheCentres` (pixels probed at a quarter cell on both sides of each outer centre; rows
  for linear, log, symlog, reversed, vertical key), `aViewInsideAnOuterHalfCellShowsIt` (four sides), `aFitStaysOnTheCentres`,
  `aClickOnAnOuterHalfCellHits`, `theLocatorNamesTheCellDrawnThere` (log axis, between the arithmetic and the geometric middle of two cells),
  `driftingChannelsKeepTheirOuterRows` (2-D y).
- [ ] Implement. The selection test moves to `hitTest()`, as other plottables have it.
- [ ] Compare guide and reference pictures; list those that changed. Benchmarks.
- [ ] Suites, commit `feat(colormap2): outer cells drawn whole, or cut by setTightBoundary()`.

### Task 4: Smoothing and alpha

**Files:** modify `src/datasource/resample.{h,cpp}`, `src/painting/colormap-renderer.cpp`, `src/plottables/plottable-colormap2.{h,cpp}`; test
`tests/auto/test-datasource2d`, `test-colormap`.

**Interfaces, produced:** `QCPColorMap2::interpolate()`, `setInterpolate(bool)`, `interpolateChanged(bool)`, default `false`;
`resample()` takes its settings as one struct `ResampleOptions { QCPScale xScale, yScale, zScale; double gapThreshold; bool interpolate; bool forceSerial; }`.

- [ ] Tests on `resample()`: `aPlaneIsSmoothedToItself` (z = 2x + 3y sampled on 5 x 4 centres: every output cell equals the plane to 1e-9),
  `smoothingFollowsTheScales` (z = 10^(log10 x) on log axes and log data: the same), `smoothingStopsAtGapsAndHoles` (same NaN cells with and
  without), `denseCellsAverageWithSmoothingToo`, `alphaIsAveragedAndWeighsTheCells` (cells 1 and 3 with alpha 255 and 0 in one output cell:
  value 1, alpha 127 or 128), `noAlphaNoAlphaPlane`.
- [ ] Tests on the map: `smoothingChangesThePicture`, `cellAlphaShowsTheBackground`.
- [ ] Implement; the alpha loop is another instance of the template, the smoothing a pass of its own over output cells without a centre.
- [ ] Benchmarks, suites, commit `feat(colormap2): smoothing and cell alpha`.

### Task 5: The switch

**Files:** delete the classic class from `src/plottables/plottable-colormap.{h,cpp}` and move the engine there; delete `plottable-colormap2.{h,cpp}`;
modify `src/core.cpp`, `src/plottables/plottable.h`, `src/data-locator.{h,cpp}`, `src/layoutelements/*`, `src/handle-fwd.h`, `src/qcp.h`,
`meson.build`, tests, `docs/snippets`, `documentation`, `tests/benchmark`, `tests/manual`; the bindings so that they compile.

**Interfaces, produced:** `QCPColorMap` with the interface of `QCPColorMap2` plus `data()`, `setData(const QCPColorMapData&)` and its
constructor; `QCPColorMapOps` with all setters; protected `virtual void QCPPlottable::takeEdits()`, called by `replot()` after the
`beforeReplot` slots.

- [ ] Tests, before the deletion where they can be written against `QCPColorMap`: `cellsAndArraysGiveTheSamePicture`, `aNewMapIsEmpty`,
  `editedCellsShowInTheNextReplotWithoutAScheduler`, `anExportRightAfterAnEditShowsIt`, `aThousandEditsStartOneJob`,
  `rescaleRightAfterAnEditFitsIt`, `rescaleRightAfterNewArraysFitsThem` (the bug of today), `arraysReplaceCellsAndBack`,
  `arraysDropEditsNotHandedOver`, `aMapRemovedWithEditsPending`, `aHandOverAnnouncesItsDataOnce`, `aKeyRangeBesideTheDataHasNoValueRange`,
  `everyColourMapIsListedByItsScale`.
- [ ] Switch. The tests of section 6 of the inventory are ported one by one: each keeps what it checks, or the commit message says why not.
- [ ] `exportMatchesTheOldCode` compares with a reference picture: leave the picture, mark nothing as expected to fail; report the difference to
  the maintainer with old and new side by side.
- [ ] Suites, local GPU suite, guide pictures, benchmarks; commit `feat!: one colour map`.

### Task 6: Feed and Python

**Files:** modify `src/datasource/data-feed.{h,cpp}`, `src/plottables/plottable-colormap.{h,cpp}`, `python/NeoQCPBindings/*`, `python/tests/*`; test
`tests/auto/test-data-feed`.

**Interfaces, produced:** `QCPColorMapFeed` with `setData(x, y, z)`, `setData(QCPColorMapData)`, `viewData(...)` (both forms), `setDataSource(...)`;
`QCPColorMapFeed QCPColorMap::feed()`.

- [ ] C++ tests as those of the histogram's feed, plus `aGridSentFromAWorkerIsASnapshot`.
- [ ] Python: `addColorMap()` and `colorMap()` return `QCPColorMap`; `setData(x, y, z)`, `feed()`, `data()`; the stub file; tests for each.
- [ ] Suites, commit `feat: a feed for colour maps, and Python's one colour map`.

### Task 7: Documentation

- [ ] `docs/colormaps.md` tells one story: arrays first, then cell by cell; smoothing, tight boundary, NaN. `migrating.md` lists every change of the
  spec for users of each class. `limits.md`, `performance.md`, `python.md`, architecture pages, `changelog.txt`.
- [ ] The guide's snippets keep their pictures where a setter says what the old default did, only where that reads naturally.
- [ ] A page with every changed picture, old beside new, for the maintainer.
- [ ] Review of the whole branch by another model; its real findings fixed test-first; all suites; merge into `neoqcp-3.0`.
