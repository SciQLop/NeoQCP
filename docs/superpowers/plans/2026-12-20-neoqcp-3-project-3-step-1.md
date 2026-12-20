# Project 3, step 1: the data core

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** No buffer is freed under a plot, sizes never truncate, a plottable announces new data, and idle pipeline
threads exit.

**Architecture:** A `qcp::Keeper` value type required on every non-owning data path; `qsizetype` through the data
source interfaces with one checked conversion at `int` boundaries; a `dataCommitted()` signal on `QCPPlottable`
with `dataChanged()` made internal; one shared, leaked, expiring outer thread pool.

**Tech Stack:** C++23, Qt 6.12 (QtTest auto-tests in one `auto-tests` binary), Shiboken6 6.12.0 bindings, pytest.

**Spec:** `docs/superpowers/specs/2026-12-20-neoqcp-3-project-3-data-threading-design.md` (step 1 only). Steps 2-4
are out of scope: no `QCPDataFeed`, no thread checks on other mutators, no colour-map merge.

## Global Constraints

- Branch `feat/project-3-step-1` from `neoqcp-3.0` (93a20310). Nothing is pushed.
- C++ API first; Python follows with the same names. No Python-only API; no test-only hooks in the library.
- No interim designs: no deprecated forwarders or old-signature overloads kept "for compatibility".
- `[[nodiscard]]` on queries; no `(void)` casts. Never run clang-format.
- Test first and watch it fail; root causes.
- Builds and tests on the Coder workspace `neoqcp` only (`~/NeoQCP-3.0`). Trees: `build-qt612` (C++),
  `build-py` (bindings, venv `.venv-py`). One build or test at a time, in the foreground, timeout 600000.
  Every Coder call starts with `. ~/.config/lpp-coder/env` and ends with `< /dev/null` in scripts. rsync `-rlpc`
  with an ABSOLUTE source path, excluding `build*/ .git/ .superpowers/ qt.ini`. Never `meson setup` or
  `--reconfigure`. Never stop or delete the workspace; never touch `~/proj`. Run `coder list` first: the workspace
  may be stopped (`coder start neoqcp --yes`).
- Explicit pathspecs on commit; never commit `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`,
  `subprojects/*`, `opencode.json`, `*.orig`, `dist/`. Never open `.png` files. Use `command cat`.
- Before handing back: `clang++ -fsyntax-only` on every changed `.cpp` (from `compile_commands.json`) and
  `tests/cmake/check-sources.py`.
- Docs in plain, short sentences.

Commands (Coder, inside `coder ssh neoqcp -- '...'`):
- C++ build: `cd ~/NeoQCP-3.0 && PATH=/opt/Qt/6.12.0/gcc_64/bin:$PATH ninja -C build-qt612 -j 16 tests/auto/auto-tests`
- One class: `cd /tmp && QT_QPA_PLATFORM=offscreen QCP_TEST_CLASS=<Class> ~/NeoQCP-3.0/build-qt612/tests/auto/auto-tests`
- Whole C++ suite: `cd ~/NeoQCP-3.0 && meson test -C build-qt612 --print-errorlogs` (reference-picture failures
  from fonts are expected on Coder; count only non-picture failures).
- Bindings: `cd ~/NeoQCP-3.0 && PATH=/opt/Qt/6.12.0/gcc_64/bin:$PATH ninja -C build-py -j 16`, then
  `cd /tmp && PYTHONPATH=$HOME/NeoQCP-3.0/build-py/python QT_QPA_PLATFORM=offscreen $HOME/NeoQCP-3.0/.venv-py/bin/python -m pytest $HOME/NeoQCP-3.0/python/tests -q -rs`
  (baseline at c763f138: 1322 passed, 12 skipped).

## Review Focus

1. A source mixing owning and borrowed containers (`QCPSoADataSource2D<std::vector, std::vector, std::span>`, as the
   Python colour-map glue builds): it must require a keeper, because one borrowed container is enough to dangle.
2. A keeper built from a null `std::shared_ptr`: refused with a misuse report, never treated as `unowned`.
3. `dataCommitted()` on a colour map or 2-D histogram during a pan: the viewport re-resample is not new data and
   must not send it.
4. Removing a plot while its jobs run on the shared pool: the scheduler still waits for its own jobs only, and the
   pool (leaked) outlives every scheduler, including during static destruction.
5. A size above `INT_MAX` reaching an `int` boundary (`QCPColorMapData`, `QImage`): a misuse report and an empty
   result, never a truncated size.

---

### Task 1: `qcp::Keeper`

**Files:**
- Create: `src/datasource/keeper.h`, `src/datasource/keeper.cpp`
- Modify: `meson.build` / `src/meson.build` source lists, the CMake source list (`tests/cmake/check-sources.py` must
  pass), the umbrella header that includes the datasource headers
- Test: `tests/auto/test-datasource/test-datasource.{h,cpp}` (new slots)

**Interfaces:**
- Produces, in namespace `qcp`:
  - `struct Unowned { explicit constexpr Unowned() = default; }; inline constexpr Unowned unowned{};`
  - `class Keeper` — no default constructor; `Keeper(Unowned) noexcept`; `template <class T> Keeper(std::shared_ptr<T> owner)`
    (implicit; a null owner is refused with a misuse report "a keeper needs an owner: pass qcp::unowned for a buffer
    that outlives the plot" and keeps nothing); `[[nodiscard]] std::shared_ptr<const void> owner() const`.
  - `template <class... T> [[nodiscard]] Keeper keep(std::shared_ptr<T>... owners)` — one keeper holding all of
    them (store them in one shared `std::array`/`std::vector` of `std::shared_ptr<const void>`).
  - `template <class C> inline constexpr bool owns_storage = false;` specialised `true` for `std::vector<T, A>`,
    `QVector<T>`, `std::deque<T, A>`, `std::array<T, N>`.
  - `template <class... C> concept OwnStorage = (owns_storage<std::remove_cvref_t<C>> && ...);`

- [ ] **Step 1: Write the failing tests** `keeperNeedsAChoice`, `keepHoldsEveryOwner`, `nullOwnerIsRefused`,
  `ownsStorageKnowsTheOwningContainers`:
  - `static_assert(!std::is_default_constructible_v<qcp::Keeper>)`;
    `static_assert(!std::is_convertible_v<std::nullptr_t, qcp::Keeper>)`.
  - `keep(a, b)`: with `std::weak_ptr`s on `a` and `b`, dropping the caller's `a`, `b` leaves both alive while the
    keeper lives, and both expire after it dies.
  - `Keeper(std::shared_ptr<int>{})` under `test_misuse::Scoped`: one call recorded, `owner()` is null.
  - `owns_storage<std::vector<double>>`, `<QVector<float>>`, `<std::array<int, 3>>` true;
    `<std::span<const double>>`, `<decltype(std::views::iota(0, 3))>` false.
- [ ] **Step 2: Build; expect a compile failure** (no `keeper.h`).
- [ ] **Step 3: Implement** `keeper.h`/`keeper.cpp` as in Interfaces. The misuse report uses the existing
  `QCP_CHECK`-style helper from `misuse.h`.
- [ ] **Step 4: Run `QCP_TEST_CLASS=TestDataSource`; expect PASS.**
- [ ] **Step 5: Commit** `feat(datasource): qcp::Keeper, qcp::keep, qcp::unowned, qcp::owns_storage`.

### Task 2: Keepers on every non-owning path

**Files:**
- Modify: `src/datasource/soa-multi-datasource.h`, `src/datasource/soa-datasource.h`,
  `src/datasource/soa-datasource-2d.h`, `src/datasource/row-major-multi-datasource.h`;
  `src/plottables/plottable-graph.h` (`viewData`, `viewRowMajorData`), `src/plottables/plottable-colormap2.h`
  (both `viewData`), `src/plottables/plottable-histogram2d.h` (both `viewData`);
  `python/NeoQCPBindings/glue-columns.h`, `python/NeoQCPBindings/glue-colormap.h` (and any other glue building a
  source with a guard); every test, `tests/manual/gallery/main.cpp`, `docs/snippets/graphs.cpp` that views data or
  builds a borrowed source; docs `graphs.md` (153-174), `colormaps.md` (61), `performance.md` (165), `limits.md`
  (new "Data lifetime" section), `migrating.md` (the keeper break).
- Test: `tests/auto/test-datasource`, `test-datasource2d`, `test-multi-datasource`.

**Interfaces:**
- Consumes: Task 1.
- Produces:
  - Each SoA source has two constructors selected by `requires`: when `qcp::OwnStorage<all its containers>`, the
    current one **without** a guard argument; otherwise the same arguments plus a required trailing
    `qcp::Keeper keeper`. The `std::shared_ptr<const void> dataGuard` parameter is gone.
  - `QCPRowMajorMultiDataSource(std::span<const K> keys, const V* values, qsizetype rows, qsizetype columns, qsizetype stride, qcp::Keeper keeper)`.
  - `QCPGraph::viewData(std::span<const K>, std::vector<std::span<const V>>, qcp::Keeper)`;
    `QCPGraph::viewRowMajorData(std::span<const K>, const V*, qsizetype columns, qsizetype stride, qcp::Keeper)`.
  - `QCPColorMap2::viewData(const X*, qsizetype nx, const Y*, qsizetype ny, const Z*, qsizetype nz, qcp::Keeper)`
    and `viewData(std::span<const X>, std::span<const Y>, std::span<const Z>, qcp::Keeper)`.
  - `QCPHistogram2D::viewData(const K*, const V*, qsizetype count, qcp::Keeper)` and
    `viewData(std::span<const K>, std::span<const V>, qcp::Keeper)`.

- [ ] **Step 1: Write the failing tests:**
  - `borrowedSourceNeedsAKeeper`: `static_assert` that `QCPSoAMultiDataSource<std::span<const double>, std::span<const double>>`
    is not constructible from `(span, std::vector<span>)` and is from `(span, std::vector<span>, qcp::Keeper)`;
    the same pair of asserts for `QCPSoADataSource`, `QCPSoADataSource2D` (including the mixed
    `<std::vector<double>, std::vector<double>, std::span<const double>>`, Review Focus 1) and
    `QCPRowMajorMultiDataSource`.
  - `owningSourceTakesNoKeeper`: `QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>` constructible
    from `(vector, std::vector<vector>)`.
  - `viewedBufferLivesWhileTheGraphReadsIt`: a graph `viewData` over a `std::shared_ptr<std::vector<double>>`
    passed as keeper; drop the caller's pointer; a `std::weak_ptr` stays unexpired until the graph is removed and
    the plot has processed deferred deletes; then it expires. Same for `QCPColorMap2` and `QCPHistogram2D`.
- [ ] **Step 2: Build; expect compile failures** at the new asserts and calls.
- [ ] **Step 3: Implement** the constructors and setters above; update every caller (tests, gallery, snippet,
  Python glue: its guards become `qcp::Keeper`, one per source via `qcp::keep` or `Keeper(sharedVector)`). The
  snippet's function-local `static` buffers pass `qcp::unowned`. Docs: the "keep your buffers alive" text becomes
  "pass the owner as the keeper, or `qcp::unowned` for a buffer that outlives the plot"; `limits.md` gets
  "a viewed buffer stays still while it is shown: worker threads read it at any time".
- [ ] **Step 4: Run** `TestDataSource`, `TestDataSource2D`, `TestMultiDataSource`, then the whole C++ suite, then
  build `build-py` and run the Python suite. Expected: all pass; Python 1322 passed.
- [ ] **Step 5: Commit** `feat(datasource)!: every non-owning data path takes a keeper`.

### Task 3: `qsizetype` sizes and the checked `int` boundary

**Files:**
- Modify: `src/datasource/datasource.h`, `multi-datasource.h`, `datasource-2d.h` and every implementation
  (`soa-*`, `row-major-*`, `growable-*`, `resampled-*`, `plottable-waterfall.h`'s adapter), `algorithms.h`,
  `algorithms-2d.h`, the resamplers under `src/datasource/` that index rows, the `Ops` handles
  (`QCPMultiDataSourceOps`, `QCPDataSourceOps`, `QCPDataSource2DOps`), `QCPGraph::dataCount()`; `src/misuse.h`
  (+ `.cpp`) for the checked conversion; callers that build `QCPColorMapData` or a `QImage` from a source size.
- Test: `tests/auto/test-multi-datasource`, `test-datasource2d`, `test-misuse`.

**Interfaces:**
- Produces:
  - Every size, extent and row/cell index in the source interfaces is `qsizetype`: `size()`, `keyAt(qsizetype)`,
    `valueAt(int column, qsizetype i)`, `findBegin`/`findEnd` return `qsizetype`; `xSize()`/`ySize()`,
    `xAt(qsizetype)`, `yAt(qsizetype, qsizetype)`, `zAt(qsizetype, qsizetype)`, `findXBegin`/`findXEnd`,
    `zRange(bool&, qsizetype xBegin = 0, qsizetype xEnd = -1)`. `columnCount()` stays `int`.
  - `[[nodiscard]] QCP_LIB_DECL std::optional<int> qcp::checkedInt(qsizetype n, const char* where)` — the value when
    it fits in `int`, else a misuse report "`where`: size n is larger than this part can draw (INT_MAX)" and
    `std::nullopt`.

- [ ] **Step 1: Write the failing tests:**
  - `sizesAreQsizetype`: `static_assert(std::is_same_v<decltype(std::declval<const QCPMultiDataSource&>().size()), qsizetype>)`
    and the same for `QCPDataSource::size`, `QCPDataSource2D::xSize`, `QCPGraph::dataCount`.
  - `aSourceLargerThanIntMax`: a `QCPSoAMultiDataSource` over `std::views::iota(qsizetype{0}, qsizetype{INT_MAX} + 10)`
    (keys and one column, `qcp::unowned`): `size() == qsizetype{INT_MAX} + 10`,
    `keyAt(qsizetype{INT_MAX} + 5) == double(qsizetype{INT_MAX} + 5)`. No allocation happens.
  - `checkedIntRefusesTooLarge` (Review Focus 5): `checkedInt(INT_MAX, "t")` is `INT_MAX` with no report;
    `checkedInt(qsizetype{INT_MAX} + 1, "t")` is `nullopt` with one recorded call.
- [ ] **Step 2: Build; expect compile failures / assert failures.**
- [ ] **Step 3: Implement.** Change the interfaces and every override in one pass; remove each
  `static_cast<int>(size)`; use `checkedInt` where a source size becomes a `QCPColorMapData` dimension or a
  `QImage` size, returning an empty result when it refuses.
- [ ] **Step 4: Run** the three classes, the whole C++ suite and the Python suite. Expected: all pass. Then A/B the
  graph-resampling rows of `tests/benchmark` (in `build-rel`) against 93a20310: no row slower than 5 %.
- [ ] **Step 5: Commit** `refactor(datasource)!: qsizetype sizes with a checked int boundary`.

### Task 4: `dataCommitted()` and an internal `dataChanged()`

**Files:**
- Modify: `src/plottables/plottable.h` (signal), `plottable-graph.{h,cpp}`, `plottable-waterfall.{h,cpp}`,
  `plottable-colormap2.{h,cpp}`, `plottable-histogram2d.{h,cpp}`; tests that call `dataChanged()`
  (`test-color-by-scalar`, `test-multigraph`, `test-waterfall`, `test-data-swap`, `test-pipeline`,
  `test-fill-between`); `docs/snippets/graphs.cpp:174-181`; docs `graphs.md` (160, 494), `migrating.md`,
  `python.md` if it names `dataChanged`; `python/tests` (new test).
- Test: `tests/auto/test-data-swap`, `test-colormap` (or the `QCPColorMap2` test class), `test-histogram2d` if it
  exists (else the class that tests `QCPHistogram2D`), `python/tests/test_data_committed.py`.

**Interfaces:**
- Produces: `void QCPPlottable::dataCommitted();` (signal, no argument), sent with `qcpEmit` on the plot's thread:
  - `QCPGraph`: once in `applySourceNow` (deferred swap off, or first data) and once per `commitPendingData`
    that installs a source; also for an owned-source edit (`addData`, `removeData*`) when it is applied. Waterfall
    inherits it through the same path.
  - `QCPColorMap2`, `QCPHistogram2D`: record `mDataGeneration = mPipeline.currentGeneration()` when data is
    installed or changed; in the `finished(generation)` slot, send it once when `generation >= mDataGeneration`
    and this data generation has not been announced. A viewport-only re-resample sends nothing.
  - `dataChanged()` moves to `protected` on `QCPGraph` (stays `virtual`; the waterfall override stays protected),
    `QCPColorMap2` and `QCPHistogram2D`. `QCPGraph::dataChanged()`'s `if (mPendingSource)` re-stage branch is
    removed: its only remaining caller (`ownedSourceChanged`) handles the pending case first.

- [ ] **Step 1: Write the failing tests:**
  - `TestDataSwap::viewDataTwiceWhilePendingShowsTheLatest` (the 11-02 bug, through the public API): deferred swap
    on, data shown, `viewData(A, unowned)` then `viewData(B, unowned)` within the debounce; after the commit the
    displayed source's first key is B's.
  - `dataCommittedOncePerInstall`: deferred swap off, `QSignalSpy` on `dataCommitted`; `setData` → 1; `addData` → 2.
  - `dataCommittedAtTheSwap`: deferred swap on with data shown: `setData` → 0 until the swap commits, then 1.
  - `dataCommittedNotForAPan` (Review Focus 3): a `QCPColorMap2` with data; wait for the first result (spy 1); set a
    new x range and wait until the pipeline is idle: spy still 1. Same for `QCPHistogram2D`.
  - `gettersReadTheDisplayedData`: deferred swap on, data shown with 10 rows; `setData` with 20 rows; while
    `hasPendingData()`: `dataCount() == 10` and `dataSource()->size() == 10`; after the commit both are 20.
    `editedDataSource()` is the named exception and reads 20 while pending.
  - `static_assert` that `&QCPGraph::dataChanged` is not accessible from outside (a `requires` expression on
    `g.dataChanged()` is false).
  - Replace `multiGraphDataChangedWhilePendingKeepsDisplayedGeometry` (it tests the removed public in-place path):
    delete it, and rewrite the other tests' in-place updates as a new `viewData`/`setData` call.
  - Python `test_data_committed.py`: `graph.dataCommitted` fires once after `setData` (spy with a list append and
    `qapp.processEvents()`).
- [ ] **Step 2: Build and run** `TestDataSwap`; expect the new tests to fail or not compile.
- [ ] **Step 3: Implement** as in Interfaces. The snippet becomes "fill a second buffer, view it": two
  `std::vector`s alternating, each viewed with `qcp::unowned` (function-local statics), no `dataChanged()`.
  `graphs.md` 160 and 494: the in-place row becomes "two buffers, view the filled one; the keeper tells you when
  the plot let go of the old one". `migrating.md`: `dataChanged()` is no longer public, with that replacement.
- [ ] **Step 4: Run** `TestDataSwap`, the colour-map and histogram classes, the whole C++ suite, and the Python
  suite. Expected: all pass.
- [ ] **Step 5: Commit** `feat(plottable)!: dataCommitted(); dataChanged() is internal`.

### Task 5: One shared, expiring pool

**Files:**
- Modify: `src/datasource/pipeline-scheduler.{h,cpp}`, `src/datasource/graph-resampler.h` (`innerPool`),
  `src/core.{h,cpp}` (`setMaxPipelineThreads`, scheduler construction); `python/NeoQCPBindings/typesystem.xml` if
  the static needs an entry; docs `performance.md` (threads section), `migrating.md`.
- Test: `tests/auto/test-pipeline` (scheduler tests), `python/tests/test_data_committed.py` (or the existing
  pipeline test file) for the static.

**Interfaces:**
- Produces:
  - `[[nodiscard]] static QThreadPool* QCPPipelineScheduler::sharedPool();` — built on first use, never deleted,
    `setExpiryTimeout(30000)`, thread count from the stored setting (default `max(1, idealThreadCount/2)`). On
    `Q_OS_WASM` it returns `browserPool()`.
  - `QCPPipelineScheduler(QObject* parent = nullptr)` uses `sharedPool()`; the `QThreadPool*` constructor stays for
    tests; `mOwnPool`, `setMaxThreads` and `maxThreads()` go. The in-flight cap per scheduler is the shared pool's
    `maxThreadCount()`.
  - `static void QCustomPlot::setMaxPipelineThreads(int count);` and
    `[[nodiscard]] static int QCustomPlot::maxPipelineThreads();` — set the shared pool's count; before the pool
    exists the value is stored and used when it is built. `count < 1` is refused with a misuse report. On wasm a
    count above the pre-started 3 is refused with a misuse report.
  - Fast jobs start with a higher `QThreadPool::start(..., priority)` than Heavy.
  - `innerPool()` gets `setExpiryTimeout(30000)` and stays separate.

- [ ] **Step 1: Write the failing tests:**
  - `everyPlotSharesOnePool`: submit a job blocked on a latch to plot A's `pipelineScheduler()`, then one to plot
    B's; both report `QThreadPool` membership by checking, inside the job, that `sharedPool()->activeThreadCount()`
    counts them (2 with both blocked). Release the latch.
  - `idleThreadsExpire`: `sharedPool()->expiryTimeout() == 30000` and `innerPool().expiryTimeout() == 30000`
    (`innerPool()` is reachable through `graph-resampler.h`).
  - `maxThreadsIsProcessWide`: `QCustomPlot::setMaxPipelineThreads(2)`; `sharedPool()->maxThreadCount() == 2`;
    `QCustomPlot::maxPipelineThreads() == 2`; restore the default at the end.
  - `maxThreadsBelowOneIsRefused`: `setMaxPipelineThreads(0)` under `test_misuse::Scoped`: one call, count unchanged.
  - `removingAPlotWaitsOnlyForItsJobs` (Review Focus 4): plot A has a job blocked on a latch; deleting plot B
    returns at once; releasing the latch lets A's job finish; then delete A.
- [ ] **Step 2: Build and run `TestPipeline`; expect failures.**
- [ ] **Step 3: Implement** as in Interfaces; `QCustomPlot` builds its scheduler with `sharedPool()` on every
  platform (the `#ifdef Q_OS_WASM` in `core.cpp:727-731` collapses into `sharedPool()`).
- [ ] **Step 4: Run** `TestPipeline`, the whole C++ suite, the Python suite. Expected: all pass.
- [ ] **Step 5: Commit** `feat(pipeline)!: one shared pool whose idle threads exit`.

### Task 6: Close the step

- [ ] Whole C++ suite and Python suite on Coder; reference pictures locally (`build-qt612`, Xvfb): unchanged.
- [ ] `clang++ -fsyntax-only` on every changed `.cpp`; `tests/cmake/check-sources.py`.
- [ ] Every example still builds (`ninja -C build-qt612 -j 16` with examples on).
- [ ] Write `docs/plans/neoqcp-3/project-3-step-1-rulings.md`: results, rulings, deferred minors.
- [ ] Commit `docs(plans): project 3 step 1 rulings`.
