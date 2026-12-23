# Update a big graph's summary in place — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rows streamed to a graph of any size show at the next repaint, with no long pause of the GUI thread and no vanishing line.

**Architecture:** The owned source becomes a view of a shared buffer that never moves; jobs read free snapshots. The summary (L1)
gets slots of equal numbers of rows, so one summary serves every axis and can be updated for the rows an edit adds or removes. A
feed's call that finds no room holds its queue until a worker has made some.

**Tech Stack:** C++23, Qt 6.12 (QtTest, one `auto-tests` binary), Shiboken6 6.12.0 bindings, pytest.

**Spec:** `docs/superpowers/specs/2026-12-22-neoqcp-3-summary-in-place-design.md`. Trial numbers and code pointers:
`.superpowers/sdd/summary-in-place/trial-report.md` (branch `trial/summary-in-place`: read, do not copy; its slots have equal widths).

## Decisions this plan makes

- **The pipeline takes the snapshot.** `QCPAsyncPipeline::makeJob()` asks the source for one when its type offers it, on the
  thread that makes the job (the GUI thread for a graph). User sources offer none and are read as today.
- **`isReading()` goes** once nothing asks it: an edit no longer needs to know.
- **A job takes its snapshot when it starts,** never while it waits: a waiting job that held one would make every edit in the middle copy
  all the rows (found by the review of Task 1). So the count of what a job missed belongs to the running job alone, and starts at zero
  when a job starts.
- **A slot's rows are numbered from the first row the graph ever had** (a 64-bit number that only grows with front removals).
- **Numbers from the first row ever stay inside the summary.** What the view's bins hand to the graph (`origin`, `sourceIndices`, for
  colours and selections) is the row's present index: its number less `firstRowNumber()`.
- **Slots are paired by their number in the doubled size,** `rowNumber / newSize`, never by their place in the array: after a front removal
  the first stored slot can be the second half of a pair and is then carried alone.
- **The held feed is a state of the channel,** not a list in the graph: the call that found no room goes back to the head.
- **The names of the spec's constants:** slots at most 200 000, when built and when updated; slot size from 8 rows, powers of
  two; 250 000 values per edit on the GUI thread; room ahead at one eighth free.

## Global Constraints

- Branch `feat/summary-in-place` from `neoqcp-3.0`. Nothing is pushed.
- No new public API. No test-only hooks in the library, no library change that only serves a test. No interim designs or forwarders.
- `[[nodiscard]]` on queries; no `(void)` casts. Never run clang-format. No `std::move_only_function`, no `std::jthread`.
- Test first and watch it fail; root causes. Small functions; comments only for a non-obvious "why".
- Everything in `.superpowers/sdd/2026-12-22-neoqcp-3-project-3-step-2/rules.md` applies (Coder recipe, one build or test per tree at a
  time, foreground, explicit pathspecs, never commit `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`, `subprojects/*`), its
  Corrections first. Baselines at 4c601e26: C++ 6245 passed / 0 failed / 169 skipped, Python 1482 / 0 / 12, local pictures 6409 / 0 / 5.
- Never touch SciQLop, TSCat or any other repository.
- Each task ends with `clang++ -fsyntax-only` on every changed `.cpp`, `tests/cmake/check-sources.py`, the C++ suite in `build`
  and `build-asan`, and a commit. New source files go in both `meson.build` and `CMakeLists.txt`.
- Docs in plain, short sentences.

## Review Focus

1. **A snapshot whose rows change.** Cut the tail, then append, while a job reads: the job must see its old rows. (Task 1)
2. **A copy that lands on the wrong data.** New data, a swap, a middle insert or a deletion during the copy: the copy is dropped. (Task 1)
3. **Rows counted twice or lost in the catch-up.** Edits while a job runs and another waits behind it. (Task 4)
4. **Non-finite keys and unsorted user sources.** A viewed source with NaN keys: those rows are skipped, no slot has a NaN edge, and the
   graph looks as it does today. (Task 2)
5. **A held queue nobody releases.** The copy is dropped, the graph removed, or its data replaced during the wait. (Task 5)

---

### Task 1: The rows — shared buffer, snapshots, room made ahead

**Files:**
- Create: `src/datasource/row-buffer.h`
- Modify: `src/datasource/growable-multi-datasource.h`, `src/datasource/async-pipeline.{h,cpp}`, `src/plottables/plottable-graph.{h,cpp}`
- Test: `tests/auto/test-multi-datasource/`, `tests/auto/test-multigraph/`, `tests/auto/test-pipeline/`

**Interfaces:**
- Produces, on `QCPGrowableMultiDataSource`:
  - `std::shared_ptr<const QCPGrowableMultiDataSource> snapshot() const` — free, may not write. `clone()` goes.
  - `qsizetype room() const` — rows that can be appended before the rows must move.
  - `struct RowsEdit { qsizetype removedFront = 0; qsizetype added = 0; bool other = false; };` and `const RowsEdit& lastEdit() const`,
    set by every successful edit. An empty append leaves the source alone and reports a default `RowsEdit`.
  - `qsizetype firstRowNumber() const` — rows removed at the front since the source was made.
  - on the graph, one protected function that starts the copy on a worker unless one runs, and one that is called on the GUI thread when a copy landed or was
    dropped. Task 5 starts the first and hangs the release on the second.
  - what a worker needs to make room: a copy job that reads a snapshot and yields a new buffer, and
    `bool adopt(...)`, which copies the rows added meanwhile and changes buffers, or returns false when the source no longer uses the
    buffer the copy was made from.
- Produces, on the pipeline: jobs read `source->snapshot()` when the source type has one.
- `bool append(...)` and the removals keep their signatures and results.

- [ ] **Step 1: Write the failing source tests** in `TestMultiDataSource`
  - `aSnapshotIsFree`: 1 000 000 rows; `snapshot()->rawKeyData() == source.rawKeyData()`.
  - `aSnapshotNeverChanges_data`/`aSnapshotNeverChanges`: for append with room, append without room, one-row append, middle insert,
    block before the first row, `removeBefore`, `removeAfter`, `removeBetween`: take a snapshot of rows 0..999, edit, then compare the
    snapshot's size, every key and every value with the originals, and the source with a plain vector that had the same edit.
  - `aTailCutThenAnAppendLeavesTheSnapshotAlone`: rows {0,1,2}; snapshot; `removeAfter(1.0)`; append key 3: snapshot keys {0,1,2}, source
    keys {0,1,3}.
  - `twoSnapshotsOfOneSource`: a snapshot before and one after an append, then another append: sizes n, n+1, source n+2.
  - `aFrontRemovalMovesNoRow`: `rawKeyData()` after removing 10 rows equals the old pointer + 10; `firstRowNumber() == 10`.
  - `editsReportWhatTheyDid`: append of 5 → {0,5,false}; `removeBefore` of 3 → {3,0,false}; middle insert, `removeAfter`,
    `removeBetween` → `other`; keys {0,2} and an unsorted block {1,3}
    → `other` (one row lands in the middle); a block {2,3} → {0,2,false}; empty append → nothing.
  - `setDataKeepsTheCallersVector`: a moved-in `std::vector<double>` keeps its address (`setDataMovesAnRvalueContainer` must stay green too).
  - `gapsFollowEveryEdit`: ask `gapsBefore(0, 100)`, remove 10 rows at the front and append 10 with a hole, ask again: the hole shows.
- [ ] **Step 2: Run them, watch them fail** — `QCP_TEST_CLASS=TestMultiDataSource`, expected: does not compile, then value failures.
- [ ] **Step 3: Write `row-buffer.h` and rewrite the inside of the source.** One fixed block per column behind a shared pointer; a vector moved
  in becomes a block with no room. The block's "last written row" is read and written on the GUI thread only. Every algorithm gets a
  `std::span<const double>` made from the view's own pointer and count. Below 250 000 values a move of rows doubles the room.
- [ ] **Step 4: Run them, watch them pass.**
- [ ] **Step 5: Write the failing graph and pipeline tests**
  - In `TestMultiGraph`, replace the four tests that count copies (`appendsWhileAJobRunsCloneOnce`, `removalsWhileAJobRunsCloneOnce`,
    `aRunningJobNeverSeesAnEdit`, `appendsAfterThePendingJobStartedCloneAgain`) with: 100 appends, and 100 front removals, behind a closed
    `PipelineGate` leave `dataSource()` the same object. The first append makes room once; after it no edit changes buffers: the base stays for an
    append and moves by the rows removed for a front removal. The job's result has the rows of its snapshot.
  - Tests that ask for the old contract, rewritten here: `growableCloneKeepsTheGapThreshold` (now for a snapshot), `aRetiredGraphStillProtectsItsRunningJob`
    (reads the job's snapshot), `appendsWhileAStagedJobRunsKeepTheDisplayedSource` (no copy counted any more).
  - `roomIsMadeAheadOnAWorker`: 300 000 rows, append blocks of 1 000 until the room ran out twice; the first direct call
    copies at once, which is its rule; no later call changes the buffer, only the event loop does; every key and value is right at the end.
  - `aSmallWindowAtTheEndOfABigBuffer`: 1 000 000 rows, `removeDataBefore()` down to 1 000, keep appending 1 000 at a time with
    a front removal each: rows right, and the big buffer is let go (watch it through a `std::weak_ptr`).
  - `aCopyLandsOnlyOnItsOwnRows_data`: during the copy, `setData()`, a middle insert, `removeDataAfter()`, a swap to a staged source, remove
    the graph, delete it, delete the plot: no crash, rows right, one copy at a time.
- [ ] **Step 6: Run, watch them fail; then implement.** `makeJob()` takes the snapshot. `editOwnedSource()` edits in place always;
  `isReading()`, `mReadSource` and their tests go. The copy runs on the pipeline's shared pool. Its result is posted to the GUI thread and
  holds the source weakly. The old buffer's last reference is dropped on the pool.
- [ ] **Step 7: One check under ThreadSanitizer**, by hand, not in the tree: a small program with one source, one `std::thread` reading a snapshot
  through `buildL1Cache()`, and the main thread appending and removing at the front. Built with `-fsanitize=thread` on Coder. Expected: no
  report. Then break the rule (read the live source) and see a report, so the check is known to work. Put both outputs in the report.
- [ ] **Step 8: Suites, benchmark rows `QCPGraph_AddData*`, `QCPGraph_RemoveData*`, `QCPGraph_FeedAppend1000` against 4c601e26, commit**
  `feat(datasource): rows in a shared buffer, free snapshots for the jobs`

### Task 2: The summary — slots of equal numbers of rows

**Files:**
- Create: `src/datasource/row-summary.h` (the summary and how it is built)
- Modify: `src/datasource/graph-resampler.h`, `src/datasource/resampled-multi-datasource.h`, `src/datasource/algorithms.h`,
  `src/plottables/plottable-l1-cache.h`, `src/plottables/plottable-graph.{h,cpp}`, `docs/architecture/adaptive-sampling.md`,
  `docs/architecture/gap-detection.md`
- Test: `tests/auto/test-multi-datasource/`, `tests/auto/test-pipeline/`, `tests/auto/test-multigraph/`, the tests named in Step 4, `tests/benchmark/benchmark.cpp`

**Interfaces:**
- Consumes: Task 1's `firstRowNumber()`.
- Produces: a summary type with, per slot, first and last key, the largest finite gap ratio, has-a-value; per slot and column the minimum,
  the maximum and, when asked, their row numbers; for the whole, the slot size, the number of its first row, the row count, the gap space
  (key units, or a symlog scale). `buildL1Cache(source, viewport, cache, withOrigin)` keeps its role and fills this type.
  `resampleL2Multi(summary, viewport, source)` keeps its role: null when the raw rows are few enough, and now works on a log axis too.

- [ ] **Step 1: Write the failing summary tests.** The expected slots come from a plain loop written in the test (one row at a time, `slot =
  rowNumber / size`), never from library helpers. `summaryMatchesAPlainLoop_data`: 100 000, 100 001 and 1 200 000 rows; 1 and 3 columns; with and
  without row numbers; NaN values, whole NaN runs, repeated keys, holes; linear and symlog gaps. Compare every field of every slot.
  Slot size: 8 for 100 000, 1 000 000 and 1 600 000 rows, 16 for 1 600 001, 64 for 10 000 000 (the size only: no 10 M data in the suite).
- [ ] **Step 2: Watch them fail, then build it,** in parallel chunks of whole slots above 1 000 000 rows, as today. Watch them pass.
- [ ] **Step 3: Write the failing view tests.** `viewMatchesAPlainLoop_data`: 1 000 000 rows spaced evenly, log-spaced over 1..1e6, in bursts, and
  negative log-spaced; axes linear, log, negative log, symlog; full view, a tenth, the last 5 000 rows. For each of the four bins per pixel
  the plain loop gives the minimum and maximum of the raw rows; the result must agree within one pixel of key: every extreme of the view
  is present, no value comes from a row more than a pixel outside its bin, and every hole wider than a pixel breaks the line.
  `aViewReadsFewRawRows_data`: the same cases with a source that counts `keyAt()`/`valueAt()` calls and offers no raw columns: at most
  `2 * (pixels + 2) * slotSize * (columns + 1)` calls, plus 200 for the binary searches. The count starts after
  the summary is built.
- [ ] **Step 4: Watch them fail, then build the view's bins** as the spec says. A slot narrower than a pixel goes whole to the bin of its middle key; a
  wider one row by row, its gap ratios measured with the neighbours of the whole source. `binRawViewport()` and `l1ResolvesViewport()` go, and
  the equal-width code of L1 with them; `KeyBinning` stays for the view's bins and gets log and negative log.
  A bin where one column has values and another none is kept, with NaN for the empty one, so that column's line still breaks. Add a view row for it: one
  column all NaN over several slots, the other finite.
  The tests that read the old bins are rewritten in this task to ask for the same behaviour: `test-pipeline.cpp:1760`, `test-color-by-scalar.cpp:291,460,1186`,
  `test-data-swap.cpp`, `test-datasource.cpp`, `test-user-system.cpp`, `tests/perf/multigraph-perf.cpp`. The per-column break test
  (`test-pipeline.cpp:3982`) stays unchanged and green.
- [ ] **Step 5: The thinning of a negative log range.** Test: a line on `setRange(-100, -1)` log, 100 000 rows, gives at most 4 points per pixel
  and keeps the extremes (today `pixelsPerKey` is 0 and every row stays). Fix `draw()` and `LogKeyBucketGrid`/`linesInData()` with the
  magnitude of the keys; the positive arithmetic must not change by one bit (compare pictures).
- [ ] **Step 6: Non-finite keys.** Test: a viewed source of 200 000 rows with NaN keys at the front, in the middle and at the end: drawn as
  today. The rule: a slot's edges are its first and last finite keys; rows with a non-finite key are skipped but keep their row numbers; a slot with no
  finite key has no edge and gives the view nothing. The plain loop follows the same rule, with NaN keys on slot edges and a slot of NaN keys only.
- [ ] **Step 7: A graph on a log axis is drawn from its summary.** Test in `TestMultiGraph`: 1 000 000 rows, log axis, after the job `drawnDataSource()`
  is smaller than the data; turning linear to log and back starts no job (`pipeline().currentGeneration()` unchanged); turning symlog on
  starts one.
- [ ] **Step 8: Measure before going on.** Benchmarks, release, against 4c601e26: `QCPGraph_BuildL1Cache1M`, pan and zoom rows, plus a new row for a log view at
  1 000 000 rows. Building may not be slower than 5 %, nor linear views. **Gate:** if the view's bins cost more than 8 ms at 10 000 000 rows for any
  axis or spacing of Step 3, stop and report.
- [ ] **Step 9: Suites, the local picture run (each changed picture is described in the report, none is replaced without the controller), docs, commit**
  `feat(graph): a summary of equal numbers of rows, for every axis`

### Task 3: The update function

**Files:**
- Modify: `src/datasource/row-summary.h`
- Test: `tests/auto/test-multi-datasource/`

**Interfaces:**
- Consumes: Task 1's `RowsEdit`, Task 2's summary.
- Produces: `updateSummary(Summary&, const QCPMultiDataSource& edited, qsizetype removedFront, qsizetype added)` — brings the summary up to date;
  `qsizetype valuesToRead(const Summary&, const QCPMultiDataSource& edited, qsizetype removedFront, qsizetype added)` — rows times columns
  the update would read. An empty summary with all rows as `added` is a full build.

- [ ] **Step 1: Write the failing tests.** `updatesMatchAPlainLoop_data`: 200 random streams per row (fixed seeds) of appends of 1 to 5 000 rows and front
  removals of 0 to 5 000, with the data kinds of Task 2 Step 1; after each edit every field of every slot equals the plain loop's.
  Named cases: `mergesWhenThereAreTooManySlots` (a summary at 200 000 slots of 8, one more row → 100 001 slots of 16),
  `aRemovalInsideTheFirstSlot`, `aWindowThatEmptiesAndFillsAgain`, `oneRowAtATime` (3 000 rows), `aNaNSlotThatGetsAValue`,
  `aMergeAfterAnOddNumberOfSlotsLeft` (the first row number is 8, slots of 8 merged to 16; odd and even slot counts),
  `rowNumbersStayWhenRowsLeave`, `aGapRatioThatGoesDownAfterARemoval` (keys 0, 1, 2, 10: remove the first two; the step to 10 has no
  reference any more, ratio 0).
- [ ] **Step 2: Watch them fail.** **Step 3: Implement.** **Step 4: Watch them pass,** then break on purpose the ratio of the old last row and the
  second slot of a removal, one at a time: a test must fail each time. Say so in the report.
- [ ] **Step 5: Benchmark row** `QCPGraph_UpdateSummary10M`: 1 000 rows appended and 1 000 removed; expected under 1 ms. **Commit**
  `feat(graph): update a summary for the rows an edit adds or removes`

### Task 4: Edits use it

**Files:**
- Modify: `src/plottables/plottable-graph.{h,cpp}`, `src/datasource/async-pipeline.h` if the landing needs the job's snapshot
- Test: `tests/auto/test-multigraph/`, `tests/auto/test-data-swap/`, `tests/auto/test-color-by-scalar/`, `tests/auto/test-data-feed/`,
  `tests/auto/test-user-system/`

**Interfaces:**
- Consumes: `lastEdit()`, `updateSummary()`, `valuesToRead()`.
- Produces: nothing new outside the graph.

- [ ] **Step 1: Write the failing tests** in `TestMultiGraph` (a graph with its summary ready, unless said)
  - `aStreamStartsNoJob`: 200 appends of 1 000 rows and front removals on 1 000 000 rows: `currentGeneration()` unchanged, `busy()` false all along,
    `dataCommitted` 200 times, repaints far fewer than edits when sent in one turn; after each, a replot draws the newest row.
  - `aGrowingGraphIsNeverBlank`: from empty to 150 000 rows in blocks of 1 000, on linear and log axes, with a second plottable on the layer: every
    replot records the line.
  - `editsWhileAJobRuns_data`: behind a `PipelineGate`, appends, front removals and both, with one job running and with one more waiting: when it lands
    the summary equals a plain loop over the present rows and the generation did not move.
  - `anotherKindOfEditWhileAJobRuns`: a middle insert after ten appends: the job's result is refused, the next one is right.
  - `aBigBlockGoesToAJob`: one append of 300 000 rows: a job starts, the line stays, then every row shows.
  - `whatDropsTheCount_data`: `setData()`, symlog on, entering and leaving a user system, swap off with a source staged, each with counted edits
    outstanding: the summary is right in the end.
  - `slotsTooLargeAreMadeAgain`: 7 000 000 rows (slots of 64) cut from the front to 200 000 (a new summary would have slots of 8, 8 times
    smaller), then streamed: one job, the line in every replot, slots of 8 at the end. 3 000 000 rows (slots of 16) cut the same way: no job.
  - `oldBinsAreForOtherEditsOnly`: the tests of 0e987523 for middle inserts and removals stay green unchanged.
- [ ] **Step 2: Write the failing swap and colour tests**
  - `TestDataSwap::aStagedSourceBecomesReadyInAStream`: swap on, `setData()` then appends every turn while its job runs: the swap happens, every row shows.
  - `TestDataSwap::anAppendWithNothingStagedStagesNothing`.
  - `TestColorByScalar::newColoursNeedNoJobWhenTheRowNumbersAreThere`: coloured graph, append (colours go), new colour values: no job. After
    `removeDataBefore()` of ten rows and new colours, the first and last rows have their own colours, not those of rows ten places on; a selected
    range is drawn at its rows too.
- [ ] **Step 3: Watch them fail, then implement.** One function decides from `lastEdit()`: update, build at once, count for the job, or start a job. The
  repaint of an updated graph is queued. The part of `drawnDataSourceRaw()` and `draw()` that keeps old bins stays, for edits of another kind.
- [ ] **Step 4: Watch them pass; suites; the Python suite; commit** `feat(graph): a stream updates the summary, no job`

### Task 5: The held feed

**Files:**
- Modify: `src/datasource/feed-channel.{h,cpp}`, `src/datasource/data-feed.{h,cpp}`, `src/plottables/plottable-graph.{h,cpp}`
- Test: `tests/auto/test-data-feed/`, `python/tests/test_data_feed.py`

**Interfaces:**
- Consumes: Task 1's `room()` and copy.
- Produces: `FeedChannel::hold()` — called by the running call: it goes back to the head when it returns, and nothing is run or posted;
  `FeedChannel::release()` — posts one drain. `close()` while held drops everything.

- [ ] **Step 1: Write the failing channel tests** in `TestDataFeed`: calls H, C1, C2, where H holds once: order H, H, C1, C2 with no call between the hold and
  the release, also when an event loop turns in between, and when a nested loop ran a drain; `close()` while held runs nothing more
  and frees each payload once, unlocked; `release()` without a hold does nothing; pushes while held wait.
- [ ] **Step 2: Write the failing graph tests.** 1 500 000 rows from `setData()` (no room), a worker sends 50 batches: the GUI thread never moves the rows
  (no buffer change inside a call), the rows end in order, none lost or doubled. During the wait: a direct `addData()` (its rows come
  before the held ones), `setData()` (the held rows go to the new data), removal, deletion of the graph, of the plot. A refused call
  (wrong column count) is reported once, not twice.
- [ ] **Step 3: Watch them fail, then implement.** The append checks the room before it takes its rows. With none, it starts the copy (Task 1), then
  holds, and the call runs again later. A direct call never
  holds. Everything that ends the wait goes through one function.
- [ ] **Step 4: Python:** the same stream with numpy arrays: all rows arrive, arrays freed once. **Suites, commit**
  `feat(feed): a feed waits for room instead of stopping the window`

### Task 6: Measurements, docs, clean-up

**Files:**
- Create: `tests/perf/graph-stream.cpp` (from the trial's program: streams only, `tests/perf/meson.build`)
- Modify: `docs/limits.md`, `docs/graphs.md`, `docs/performance.md`, `tests/benchmark/benchmark.cpp`
- Create: `docs/plans/neoqcp-3/summary-in-place-rulings.md`

- [ ] **Step 1: The streams of the spec's "Success, measured",** release, Coder, Xvfb, three runs each, one at a time, with the control. Report looks without a
  line, delay (median, worst), longest pause next to the control's. Any case that fails the spec's three numbers is a finding, not a note.
- [ ] **Step 2: Benchmarks against 4c601e26:** within 5 %, slower rows run again.
- [ ] **Step 3: Docs.** `limits.md` loses the entries on late rows and vanishing lines, and gets the one on a direct `addData()` right after a big `setData()`.
  `graphs.md` and `performance.md`: what a stream costs now, in measured numbers.
- [ ] **Step 4: All suites once more** (C++, ASan, Python, local pictures), and the streaming example with 1 000 000 rows by hand.
- [ ] **Step 5: Rulings document, commit.** After the final review: delete the trial's worktree, branch and Coder directory.
