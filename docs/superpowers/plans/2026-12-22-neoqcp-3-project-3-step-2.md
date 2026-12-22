# Project 3, step 2: data from worker threads — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A worker thread can send data to a graph or a 2-D histogram safely, even while the GUI thread removes it.

**Architecture:** `plottable->feed()` returns a small copyable value. Its methods put a call in a mutex-guarded
queue (the channel). The channel runs the calls in order on the GUI thread, through the plottable's normal public
methods. Removing or deleting the plottable closes the channel.

**Tech Stack:** C++23, Qt 6.12 (QtTest, one `auto-tests` binary), Shiboken6 6.12.0 bindings, pytest.

**Spec:** `docs/superpowers/specs/2026-12-20-neoqcp-3-project-3-data-threading-design.md` ("Workers: the feed",
step 2). Out of scope: the colour maps' feed (step 3) and the older plottables (step 4).

## Decisions this plan makes

- **No new thread checks on existing setters.** The maintainer settled it on 2026-12-12
  (`docs/plans/neoqcp-3/python-step2-rulings.md`): the guards that exist stay, the ~700 setters get none. The spec
  said otherwise by mistake and is corrected. Only the new `feed()` checks its thread.
- **Two typed feeds on one base.** `QCPDataFeed` has `connected()`. `QCPGraphFeed` and `QCPHistogram2DFeed` add the
  calls their plottable has, so a call the plottable lacks does not compile.
- **One channel per plottable.** All its feeds and their copies share it, so calls run in the order they were sent.
- **`take()` keeps the feed connected**, as a taken graph still takes data. Removal and deletion close it.
- **The channel posts to the application object.** A receiver owned by the plottable could be deleted while it runs its
  own drain event. The application outlives every plot, and the event holds only a weak pointer to the channel.
- **A drain asks for one repaint.** Today an append to a small graph repaints at once; a thousand queued appends
  would repaint a thousand times.
- **The queue has no limit and merges nothing.** Docs tell the user to send rows in batches.

## Global Constraints

- Branch `feat/project-3-step-2` from `neoqcp-3.0`. Nothing is pushed.
- C++ API first; Python follows with the same names. No Python-only API; no test-only hooks in the library.
- No interim designs, no deprecated forwarders. `[[nodiscard]]` on queries; no `(void)` casts. Never run clang-format.
- Test first and watch it fail; root causes.
- No `std::move_only_function` and no `std::jthread`: not every supported standard library has them.
- Examples have no boilerplate and no raw pointers.
- Builds and tests on the Coder workspace `neoqcp` only (`~/NeoQCP-3.0`). Trees: `build` (C++), `build-asan`,
  `build-py` (bindings, venv `.venv-py`). One build or test at a time, in the foreground, timeout 600000. Every Coder
  call starts with `. ~/.config/lpp-coder/env` and ends with `< /dev/null` in scripts. rsync `-rlpc` with an ABSOLUTE
  source path, excluding `build*/ .git/ .superpowers/ qt.ini`. Never `meson setup` or `--reconfigure`. Never stop or
  delete the workspace; never touch `~/proj`. Run `coder list` first (`coder start neoqcp --yes` if stopped).
- Explicit pathspecs on commit; never commit `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`, `subprojects/*`.
  Never open `.png` files. Use `command cat`.
- Before handing back: `clang++ -fsyntax-only` on every changed `.cpp`, and `tests/cmake/check-sources.py`.
- Docs in plain, short sentences.

Commands (inside `coder ssh neoqcp -- '...'`):
- C++ build: `cd ~/NeoQCP-3.0 && PATH=/opt/Qt/6.12.0/gcc_64/bin:$PATH ninja -C build -j 16 tests/auto/auto-tests`
- One class: `cd /tmp && QT_QPA_PLATFORM=offscreen QCP_TEST_CLASS=<Class> ~/NeoQCP-3.0/build/tests/auto/auto-tests`
- C++ suite: `cd ~/NeoQCP-3.0 && .venv-py/bin/meson test -C build --print-errorlogs` (step 1 ended at 6083 passed,
  0 failed, 169 skipped).
- Python: `ninja -C build-py -j 16` with the same PATH, then
  `cd /tmp && PYTHONPATH=$HOME/NeoQCP-3.0/build-py/python QT_QPA_PLATFORM=offscreen $HOME/NeoQCP-3.0/.venv-py/bin/python -m pytest $HOME/NeoQCP-3.0/python/tests -q -rs`
  (step 1 ended at 1324 passed).

## Review Focus

1. **Deadlock between the channel's mutex and the GIL.** A numpy guard takes the GIL when freed. So nothing may run,
   be copied or be destroyed while the mutex is held; only pointers move. Test: `payloadsDieOutsideTheLock` (Task 1).
2. **A slot removes the graph during a drain.** The calls left are dropped and nothing touches the graph. Test:
   `aSlotRemovingTheGraphStopsTheDrain` (Task 2).
3. **A slot opens a nested event loop during a drain** (a message box). Later calls may run there, but in order and
   once each. Test: `aNestedLoopKeepsTheOrder` (Task 1).
4. **A worker faster than the GUI.** A drain runs only the calls queued when it started, then returns to the event
   loop. Test: `aBusyWorkerDoesNotStarveTheEventLoop` (Task 1).
5. **Bad data from a worker.** The graph refuses it with one misuse report on the plot's thread, naming the feed
   method; the old data stays. Test: `refusedDataIsReportedOnThePlotThread` (Task 2).

---

### Task 1: The channel

**Files:**
- Create: `src/datasource/feed-channel.h`, `src/datasource/feed-channel.cpp`
- Modify: `meson.build` and `cmake/sources.cmake`
- Create test: `tests/auto/test-data-feed/test-data-feed.{h,cpp}` (class `TestDataFeed`), registered in
  `tests/auto/meson.build` and `tests/auto/autotest.cpp`

**Interfaces:**
- Produces, in `qcp::detail`:
  - `class FeedChannel : public std::enable_shared_from_this<FeedChannel>`; an instance is always held by a
    `std::shared_ptr`.
  - `using Call = std::function<void()>;`
  - `void push(Call call)` — any thread. Drops the call when closed.
  - `void close()` — plot's thread only. Idempotent. Drops the queue. Safe from inside a drain.
  - `[[nodiscard]] bool isOpen() const` — any thread; takes the channel's mutex.

- [ ] **Step 1: Write the failing tests:**
  - `callsRunInOrderOnTheGuiThread`: a `QThread` pushes 1000 calls appending their index and
    `QThread::currentThread()`; after `processEvents()` the indexes are 0..999 and every thread is the test's.
  - `nothingRunsBeforeTheEventLoopTurns`: a push from the test's own thread has not run when `push` returns.
  - `aClosedChannelDropsEverything`: push 3, `close()`, push 1, `processEvents()`: 0 calls ran; `isOpen()` is false.
  - `closingFromInsideADrain`: call 2 of 5 calls `close()`, once directly and once from a nested `processEvents()`;
    calls 3..5 never run; clean under ASan.
  - `payloadsDieOutsideTheLock` (Review Focus 1): each call captures a `std::shared_ptr` whose deleter calls
    `isOpen()` on the channel. Run it for a drained call, a call dropped by `close()`, and a call pushed after
    `close()`. A lock held there deadlocks the test; run the body on a `QThread` and fail if `wait(5000)` is false.
  - `aNestedLoopKeepsTheOrder` (Review Focus 3): calls 0..9 are queued; call 0 pushes call 10, then runs
    `QCoreApplication::processEvents()`, which drains inside the drain. Calls 1..10 append their index: 1..10 in
    order, once each.
  - `aBusyWorkerDoesNotStarveTheEventLoop` (Review Focus 4): a call that pushes itself again, up to 100 000 times; a
    zero-timer posted after the first push fires before the 10th run.
  - `closingWhileAWorkerPushes`: 200 rounds; a worker pushes in a loop until `isOpen()` is false, and the test
    thread closes at once. No crash, the worker ends, no call runs after `close()`.
- [ ] **Step 2: Build; expect a compile failure** (no `feed-channel.h`).
- [ ] **Step 3: Implement.** One mutex guards the queue (`std::deque<Call>`), an `open` flag and a `posted` flag. `push`
  queues the call and, when nothing is posted, posts a drain with `QMetaObject::invokeMethod(qApp, ...,
  Qt::QueuedConnection)` while still holding the mutex. The posted lambda holds a `weak_ptr` to the channel. The drain
  keeps a `shared_ptr` to it, clears `posted`, notes the queue length, then that many times: pop one call under the
  lock, unlock, run it, destroy it; stop when closed or empty. At the end it posts again if calls are left. `close()`
  swaps the queue out under the lock and frees it after.
- [ ] **Step 4: Run `QCP_TEST_CLASS=TestDataFeed` in `build` and in `build-asan`; expect PASS and no report.**
- [ ] **Step 5: Commit** `feat(datasource): a channel that runs calls on the plot's thread`.

### Task 2: `QCPGraph::feed()`

**Files:**
- Create: `src/datasource/data-feed.h`, `src/datasource/data-feed.cpp`
- Modify: `src/plottables/plottable.{h,cpp}` (the channel, its closing), `src/plottables/plottable-graph.{h,cpp}`,
  `src/qcp.h`, `meson.build`, `cmake/sources.cmake`, `tests/benchmark` (Step 5)
- Test: `tests/auto/test-data-feed`, plus one row for `feed()` in `entryPoints()` of
  `tests/auto/test-misuse/test-misuse.cpp`

**Interfaces:**
- Consumes: `qcp::detail::FeedChannel`, `qcp::Keeper`.
- Produces:
  - `class QCPDataFeed { public: QCPDataFeed() = default; [[nodiscard]] bool connected() const; }` — copyable;
    default-constructed is not connected. Both feeds hold a `shared_ptr<FeedChannel>` and the plottable's pointer,
    which only a call run by the channel may dereference.
  - `class QCPGraphFeed : public QCPDataFeed`, every method `const`, returning `void`, callable from any thread:
    - `setData(...)`, the overloads of `QCPGraph::setData`; a range or braced list is copied on the calling thread,
      and an rvalue container is moved.
    - `addData(const QVector<double>&, const QVector<double>&, bool alreadySorted = false)`, `addData(double, double)`,
      `addData(const QVector<double>&, std::vector<QVector<double>>, bool alreadySorted = false)`,
      `addData(double, std::span<const double>)` (the span is copied before the call returns).
    - `removeDataBefore(double)`, `removeDataAfter(double)`, `removeData(double, double)`.
    - `viewData` and `viewRowMajorData`, with `QCPGraph`'s signatures, keeper included.
    - `setDataSource(std::shared_ptr<QCPMultiDataSource>)` and the `std::unique_ptr` form.
  - `[[nodiscard]] QCPGraphFeed QCPGraph::feed()` — plot's thread only; from another thread one misuse report and a
    feed that is not connected. On a removed or dying graph: a closed feed, quietly, and no new channel is made.
  - `template <class Plottable, class Feed> void qcp::detail::post(const Feed&, std::function<void(Plottable&)>, std::source_location where)`
    — the one way every feed method, and the Python glue, queues a call. The feed method passes its own
    `std::source_location::current()`. The calling thread never reads the plottable, which may be gone.
  - In `QCPPlottable`, protected: `std::shared_ptr<qcp::detail::FeedChannel> feedChannel()` (made on first use) and
    `void closeFeed()`.

- [ ] **Step 1: Write the failing tests** (the worker is a `QThread` unless said otherwise):
  - `aWorkerSetsAndAppends`: `setData({0, 1}, {2, 3})`, `addData(2, 4)`, `removeDataBefore(1)`; then the graph has 2
    rows with keys 1 and 2, and `dataCommitted` was sent 3 times on the plot's thread.
  - `everyGraphFeedMethodReachesTheGraph`: data-driven, one row per method above, with the expected row count.
  - `aViewKeepsItsBufferThroughTheQueue`: the worker calls `viewData` with a shared owner and drops it; a `weak_ptr`
    stays alive before and after the drain, and expires once the graph is removed and deferred deletes ran.
  - `removalDeletionAndPlotDeletionDisconnect`: data-driven over `plot.removePlottable(graph)`, `delete graph` and
    deleting the plot: `connected()` is false, a later `addData` is dropped, no misuse is reported for the feed call.
  - `aRemovedGraphGivesAClosedFeed`: `graph->feed()` between the removal and its deferred delete is not connected.
  - `aTakenGraphKeepsItsFeed`: after `plot.take(...)` the feed is connected and `addData` still lands.
  - `aSlotRemovingTheGraphStopsTheDrain` (Review Focus 2): queue 5 appends; a `dataCommitted` slot removes the graph;
    exactly 1 signal, clean under ASan.
  - `refusedDataIsReportedOnThePlotThread` (Review Focus 5): keys of size 2, values of size 3: one misuse, reported on
    the plot's thread, whose `where` contains `QCPGraphFeed::setData`; row count unchanged.
  - `aDefaultFeedReportsMisuse`: `QCPGraphFeed{}.addData(0, 0)` is one misuse, "the feed names no plottable".
  - `aBurstRepaintsOnce`: a shown plot, 1000 `addData(x, y)` queued before one drain; `afterReplot` is sent at most
    twice until the plot is idle, and the graph has 1000 rows.
  - `aWaterfallTakesAFeed`: `setData` lands on a `QCPWaterfallGraph`; `addData` gets the refusal a direct call gets.
  - `aGraphRemovedWhileItIsFed`: 100 rounds of a worker feeding while the GUI thread removes the graph.
- [ ] **Step 2: Build; expect compile failures.**
- [ ] **Step 3: Implement.** Call `closeFeed()` in `QCPPlottable::retireParts()` and right after `beginTeardown(this)` in
  the destructors of `QCPPlottable` and `QCPGraph`: a nested event loop must not reach a half-destroyed graph. Inside the queued call, on the plot's thread: skip a plottable that
  `qcp::detail::goingAway` reports, else open a `qcp::MisuseSite` on `where` (it is thread-local, so not on the worker)
  and run. A `unique_ptr` source becomes a `shared_ptr` first: `std::function` needs copyable captures. While a feed call runs, `QCPGraph::dataChanged()` asks for
  `rpQueuedReplot` instead of the immediate replot; a direct call keeps its behaviour.
- [ ] **Step 4: Run** `TestDataFeed` and `TestMisuse` in `build` and `build-asan`, then the C++ suite. All pass.
- [ ] **Step 5: Measure** 1000 one-row appends in one drain on graphs of 1 000 and 1 000 000 rows (`QBENCHMARK` rows in
  `tests/benchmark`). A busy graph copies its rows on each append, so the big one may be slow. Write both numbers in the
  commit message, for Tasks 5 and 6; do not add merging.
- [ ] **Step 6: Commit** `feat(graph): feed() takes data from any thread`.

### Task 3: `QCPHistogram2D::feed()`

**Files:**
- Modify: `src/datasource/data-feed.{h,cpp}`, `src/plottables/plottable-histogram2d.{h,cpp}`
- Test: `tests/auto/test-data-feed`

**Interfaces:**
- Consumes: Task 2's `QCPDataFeed`, `qcp::detail::post`, `feedChannel()`, `closeFeed()`.
- Produces: `class QCPHistogram2DFeed : public QCPDataFeed` with `setData(keys, values)`, both `viewData` forms and both
  `setDataSource` forms of `QCPHistogram2D`; `[[nodiscard]] QCPHistogram2DFeed QCPHistogram2D::feed()`.

- [ ] **Step 1: Write the failing tests:** `aWorkerFeedsAHistogram` (1000 samples; `dataCommitted` arrives once and the
  counts sum to 1000), `everyHistogramFeedMethodReachesIt` (data-driven), `aRemovedHistogramDisconnects`,
  `aHistogramFeedIsTakenOnThePlotThread` (from a `QThread`: one misuse, and the feed is not connected).
- [ ] **Step 2: Build; expect compile failures.**
- [ ] **Step 3: Implement**, with `closeFeed()` in `~QCPHistogram2D` after `beginTeardown(this)`.
- [ ] **Step 4: Run** `TestDataFeed` in both trees, then the C++ suite. All pass.
- [ ] **Step 5: Commit** `feat(histogram2d): feed() takes data from any thread`.

### Task 4: Python

**Files:**
- Modify: `python/NeoQCPBindings/typesystem.xml`, `bindings.h`, `glue-columns.h`
- Test: create `python/tests/test_data_feed.py`; update `test_surface.py` if it lists classes

**Interfaces:**
- Consumes: Tasks 2 and 3; `neoqcpColumn(s)`, `viewSourceOf`, `asDoubles`, `ownDataForAppend`.
- Produces: `graph.feed()` and `histogram.feed()` in Python, returning `QCPGraphFeed` / `QCPHistogram2DFeed` with the
  calls the Python plottable already has: `setData`, `addData`, `removeData*` on the graph feed, `setData` on the
  histogram feed, and `connected()` on both.

- [ ] **Step 1: Write the failing tests:**
  - `test_a_thread_feeds_a_graph`: a `threading.Thread` sets then appends numpy data; row count is right after the
    event loop ran.
  - `test_a_fed_array_is_read_in_place`: a sorted `float64` array is viewed (its `weakref` lives after `del`), and
    `addData` on it then works, as it does on the graph.
  - `test_bad_input_raises_in_the_worker`: strings raise `TypeError` and unequal lengths `ValueError`, in the calling
    thread, for `setData` and for `addData`; the graph is unchanged.
  - `test_a_removed_graph_disconnects`: `connected()` is `False`; `addData` raises nothing.
  - `test_a_thread_feeds_a_histogram`: numpy samples land, and a removed histogram disconnects.
  - `test_feeding_while_the_plot_is_deleted`: a subprocess with a 90 s limit, 12 rounds: a thread feeds arrays in a
    loop while the main thread runs `processEvents()`, then `plot.deleteLater()` and `processEvents()` again. The Qt loop
    runs without the GIL, so the drain and the close compete with the worker for it (Review Focus 1). A direct
    `shiboken6.delete` holds the GIL and would prove nothing.
- [ ] **Step 2: Build and run; expect `AttributeError: feed`.**
- [ ] **Step 3: Implement.** Arrays are converted, and lengths checked, on the calling thread. `setData` sends
  `viewSourceOf(...)` through the feed's `setDataSource`, or else `asDoubles(...)` through its `setData`; not
  `setDataInPlace`, which refuses a worker. `addData` and `removeData*` go through `qcp::detail::post` and call
  `ownDataForAppend` first, on the plot's thread.
- [ ] **Step 4: Run the Python suite.** All pass, no new skip.
- [ ] **Step 5: Commit** `feat(python): feed() on graphs and 2-D histograms`.

### Task 5: A streaming example and the docs

**Files:**
- Create: `examples/user-code/streaming/main.cpp`, `examples/user-code/streaming/streaming.py`
- Modify: `examples/user-code/meson.build`, `examples/user-code/README.md`, `docs/snippets/graphs.cpp`, `docs/graphs.md`
  (new section "Feed data from another thread"), `docs/python.md` (the thread bullet of "calls from a thread other than the GUI
  thread"), `docs/performance.md`, `docs/limits.md`, `docs/migrating.md`, `changelog.txt`
- Test: `python/tests/test_twins.py` (a smoke test: the graph gets rows, and the worker ends when the plot is deleted)

- [ ] **Step 1: Write the smoke test; expect an import failure.**
- [ ] **Step 2: Write the example.** A `QThread::create` worker held by a `std::unique_ptr` sends 100 rows of a noisy sine
  every 20 ms and calls `removeDataBefore` to keep the last 10 s. Its loop runs `while (feed.connected())`, so it stops when the
  plot goes. The plot is destroyed before
  the program waits for the worker, never after: the worker only stops once the plot is gone. The twin uses `threading.Thread`. No picture comparison: the data depends on time.
- [ ] **Step 3: Write the docs.** The snippet's worker sends one batch and is joined before the snippet returns. The docs
  must say:
  - take the feed on the GUI thread, then use it from any thread;
  - calls run in order, later, on the GUI thread; even a call from the GUI thread waits for the event loop;
  - `connected()` can turn false right after you read it; sending to a removed graph does nothing;
  - a viewed buffer stays still while it is shown;
  - send rows in batches (give Task 2's numbers), because the queue has no limit;
  - refused data is reported on the GUI thread, later; in Python wrong types still raise in the worker;
  - every other call must come from the GUI thread, and most do not check it.
- [ ] **Step 4: Build everything** (`ninja -C build -j 16`), run the doc snippets and the Python suite. All pass.
- [ ] **Step 5: Commit** `docs: feed a plot from a worker thread, with a streaming example`.

### Task 6: Verify the step

- [ ] **Step 1:** C++ suite, ASan suite and Python suite on Coder: 0 failures. Record the counts.
- [ ] **Step 2:** Local Xvfb run of the C++ suite for the reference pictures: 0 failures.
- [ ] **Step 3:** clang syntax check of every changed `.cpp`; `check-sources.py` passes.
- [ ] **Step 4:** Benchmark against the branch base; report any row more than 5% slower.
- [ ] **Step 5:** Whole-branch review by a fresh reviewer, with Review Focus as its brief. Fix what it finds, test first.
- [ ] **Step 6:** Write `docs/plans/neoqcp-3/project-3-step-2-rulings.md` (delivered, results, rulings, deferred) and
  commit it.
