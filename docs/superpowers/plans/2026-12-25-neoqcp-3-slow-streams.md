# Two slow streams — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Many columns in a rolling window keep up with the stream, and Python's first append after `setData()` no longer stops the window or hides the line.

**Architecture:** The arrays of `RowSummary` get a front that is free to drop. The copy that makes room reads any source, one column per thread, and
the graph takes it over in place of the rows it viewed, keeping its summary.

**Tech Stack:** C++23, Qt 6.12 (QtTest, one `auto-tests` binary), Shiboken6 6.12.0 bindings, pytest.

**Spec:** `docs/superpowers/specs/2026-12-25-neoqcp-3-slow-streams-design.md`. Notes of the measurements before: `.superpowers/sdd/slow-streams-notes/`
(`trial.diff` and `slot-array.h` are a throwaway trial: read, do not copy).

## Global Constraints

- Branch `feat/slow-streams` from `neoqcp-3.0` (`aa624dd7`). Nothing is pushed.
- No new public API. No test-only hooks in the library, no library change that only serves a test. No interim designs or forwarders.
- `[[nodiscard]]` on queries; no `(void)` casts. Never run clang-format. No `std::move_only_function`, no `std::jthread`. Clang 17, GCC 14 and MSVC must compile it.
- Test first and watch it fail; root causes. Small functions; comments only for a non-obvious "why".
- `.superpowers/sdd/slow-streams-notes/rules.md` applies, its Corrections first. Baselines at `aa624dd7`: C++ 6996 passed / 0 failed / 169 skipped, ASan 6984 / 0 / 169,
  Python 1491 / 0 / 12, local GPU 7148 / 0 / 5.
- Under Xvfb, give a display number of your own (`xvfb-run -n <number>`, another one per run): an old server answers on `:99`.
- Never touch SciQLop, TSCat or any other repository.
- Each task ends with `clang++ -fsyntax-only` on every changed `.cpp`, `tests/cmake/check-sources.py`, the C++ suite in `build` and `build-asan`, and a commit.
  New source files go in both `meson.build` and `CMakeLists.txt`.
- Docs in plain, short sentences.

## Review Focus

1. **A job that still reads the viewed rows when the graph takes the copy over.** Its result is good; no row is lost or counted twice. (Task 2)
2. **Another thing happens during the copy:** new data, a staged swap that is shown, a direct edit, a removal of the graph, a key axis turned to symlog, a
   change of the gap threshold or of the colours. The feed is always released, and the right rows are on screen. (Task 2)
3. **Viewed rows of other types:** `float32` keys, `int64` values, strided columns of a 2-D array, 0 rows, 1 row. (Task 2)
4. **An entry added where an erased one was** must be zero, not the old value. (Task 1)
5. **A window that empties, and one that shrinks and grows again.** (Task 1)

---

### Task 1: Summary arrays with a free front

**Files:**
- Create: `src/datasource/slot-array.h` (and both build files)
- Modify: `src/datasource/row-summary.h`, `src/datasource/resampled-multi-datasource.h:320-380`
- Test: `tests/auto/test-multi-datasource/test-row-summary.{h,cpp}`

**Interfaces:**
- Produces: `template <typename T> class qcp::algo::SlotArray` with `size()`, `empty()`, `begin()`/`end()`, `data()`, `operator[]`, `front()`, `back()`, `reserve(std::size_t)`,
  `resize(std::size_t)`, `eraseFront(std::size_t)`, `operator==`; copyable and movable. `RowSummary`'s arrays are `SlotArray`s; nothing else about it changes.

- [ ] **Step 1: Failing tests**
  - `aFrontRemovalMovesNoSlot`: 16 columns with row numbers, 100 000 slots; the address of an entry that stays (`&minima[k]` before, `&minima[k - removed]` after `updateSummary()`) is the same in every array.
  - `aWindowAllocatesNothing`: a summary with 200 000 slots made by `unfilledSummary()` + `summarizeSlots()`; 60 000 slots' worth of appends and equal front removals; every array stays in its block (`data()` within the first block's bounds) and equals a fresh summary.
  - `anAddedEntryIsZero` (data-driven: moved to the front, larger block, in place): `eraseFront()` then `resize()` gives `T{}` in the new entries.
  - `aSlotArrayBehavesLikeAVector`: 10 000 random `eraseFront`/`resize`/writes against a `std::vector`, fixed seed, `std::ranges::equal` after each.
- [ ] **Step 2: Run them.** `QCP_TEST_CLASS=TestRowSummary`. Expected: the first two fail (addresses differ), the others do not compile yet.
- [ ] **Step 3: Implement** `SlotArray` and use it. Growth: when the block has no space behind, entries move to its front if at least `size() / 4` are free there, else a larger block (as `std::vector` grows). `reserveSlots(std::min(2 * slotCount, kMostSlots + kMostSlots / 4))`.
- [ ] **Step 4: Run** `TestRowSummary`, `TestMultiGraph`, `TestPipeline`, `TestColorByScalar`, then both suites. Expected: all pass.
- [ ] **Step 5: Benchmarks** of a front removal (16 columns, 1 000 000 and 10 000 000 rows) and `GraphZoom*`, against `aa624dd7`. Expected: at most 0.7 ms median at 10 000 000 rows; no row over 5 % slower.
- [ ] **Step 6: Commit** `perf(graph): rows leave the front of a big graph's summary for free`.

### Task 2: The graph takes over the rows it views

**Files:**
- Create: `src/datasource/inner-pool.h` (`innerThreadCount()`, `innerPool()`, `QCPPoolJoin`, moved unchanged from `graph-resampler.h`; both build files)
- Modify: `src/datasource/growable-multi-datasource.h` (`RoomCopy`), `src/datasource/async-pipeline.h`, `src/plottables/plottable-graph.{h,cpp}`, `src/datasource/data-feed.h`,
  `python/NeoQCPBindings/glue-columns.h`, `python/NeoQCPBindings/typesystem.xml`
- Test: `tests/auto/test-multi-datasource/`, `tests/auto/test-multigraph/`, `tests/auto/test-data-feed/`, `python/tests/test_data_feed.py`, `python/tests/test_part_returns.py`

**Interfaces:**
- Produces:
  - `RoomCopy::make()` copies one column per task on the inner pool, and serially where `innerThreadCount()` is 1.
  - `static RoomCopy QCPGrowableMultiDataSource::roomCopyOf(std::shared_ptr<const QCPMultiDataSource> rows, qsizetype waiting)`, and a query that gives the new source of a made copy, null when it failed. `make()` fails it when a key is not finite or the keys are not sorted.
  - `void QCPAsyncPipeline::replaceSource(std::shared_ptr<const In> sameRows)`: no request, no new generation.
  - `bool qcp::detail::waitForOwnRows(QCPGraph&, qsizetype rows)`: true when the feed is held and the call runs again. `bool qcp::detail::ownRowsNow(QCPGraph&, qsizetype rows)`: false when the copy failed, and nothing changed. A removal asks with 0 rows.
  - `rowsHeldBy()` gives the row count of any `QCPMultiDataSource`.
  - Callers: `feedEdit()`/`feedAppend()` and `editOwnData()` in `glue-columns.h`, with the row counts that `appendRows()` hands over; no C++ feed.
- Consumes: `waitForRoom()`, `startRoomCopy()`, `roomCopyEnded()`, `endWaitForRoom()` (`plottable-graph.cpp:513-560`).

- [ ] **Step 1: Failing tests, C++.** In `TestMultiDataSource`: `aRoomCopyOfAnySourceHasItsRows` (double, float and int64 columns, strided, a source without raw columns, 0 and 1 rows; equal `keyAt`/`valueAt`, `room() >= waiting`), `aRoomCopyOfUnsortedKeysFails`, `aRoomCopyFailsWithItsColumn`. In `TestMultiGraph` (through `qcp::detail`):
  `theGraphKeepsItsSummaryWhenItTakesOverTheRows` (`mL1Cache` is the same object, the generation is the same, `dataCommitted` once), the same for a staged source, `aJobOnTheViewedRowsStillCounts` (take-over while a job runs, then an append: the summary equals a fresh one), `aJobWithoutASummaryIsNotTriedAgain` (the same with a job that throws, and with rows that share one key), `aStagedSourceIsTakenOverAfterItsSwap`, `aFailedCopyIsNotTriedByAWorkerAgain`, and one row per event of Review Focus 2.
- [ ] **Step 2: Failing tests, Python.** `test_the_first_append_copies_nothing_on_the_plots_thread` (3 000 000 rows; the longest gap between two passes of the event loop is under a third of the time that one direct `addData()` takes in the same test), `test_the_line_stays_while_the_graph_takes_over_its_rows` (a render during every pass shows ink), for `addData`, `removeDataBefore`, `removeDataAfter` and `removeData` of a feed. The viewed arrays are freed at the end, and not on the plot's thread (`threading.get_ident()` in the finalizer). One direct `addData()` with more rows than a quarter of the present ones moves the rows once.
- [ ] **Step 3: Run them** and note how each fails.
- [ ] **Step 4: Implement**, in commits of their own: the pool's header; the copy by several threads; the copy of any source; the take-over and the bindings. `ownDataForAppend()`'s row-by-row copy stays only for keys that are not sorted or finite. Keep the present tests of `test_data_feed.py` as they are.
- [ ] **Step 5: Run** the C++ suite, ASan, Python, and `TestDataFeed` + `TestMultiGraph` 20 times.
- [ ] **Step 6: Commits** `refactor(datasource): the inner pool has a header of its own`, `perf(datasource): several threads make a big graph's room`, `perf(graph): the first edit of viewed rows copies them once, on a worker`.

### Task 3: Measurements and docs

**Files:**
- Modify: `docs/limits.md`, `docs/performance.md`, `docs/graphs.md` (only what changes), `docs/plans/neoqcp-3/summary-in-place-rulings.md` (R-18, R-19 and R-30 point to the new record)
- Create: `docs/plans/neoqcp-3/slow-streams-rulings.md`

- [ ] **Step 1:** Every row of the spec's table "Measured success", on Coder, release, alone, 3 runs, against `aa624dd7`. Raw output is kept in the workspace.
- [ ] **Step 2:** ThreadSanitizer on `TestDataFeed`, `TestMultiGraph`, `TestMultiDataSource`, `TestPipeline`, with the hand-offs of Qt declared as in the last round (`docs/plans/neoqcp-3/summary-in-place-rulings.md`).
- [ ] **Step 3:** The local GPU suite, the 94 guide pictures (byte-equal), Sphinx with `-W`.
- [ ] **Step 4:** Docs with the measured figures only. A target that is missed is reported, not reworded.
- [ ] **Step 5: Commit** `docs: what many columns and a first append cost now`.
