# NeoQCP 3.0 — Project 3, data ownership and threading: design

Started 2026-12-20. The maintainer said "go ahead" without a question round, so every choice below is Claude's
call unless it says otherwise; the maintainer may override any of them. An opencode review (2026-12-20) checked
the "Today" claims against the code and found four critical gaps in the first draft; this version answers them.

Evidence: a read-only survey of `neoqcp-3.0` at c763f138, the 11-02 object-model design ("Later projects"), and
`docs/plans/neoqcp-3/use-cases.md` §3-7.

## Intent

Data is the part of NeoQCP that users touch most and that still follows 2.x rules. Project 3 makes it safe and
predictable for the three users of the Python design (notebook scientist, app developer, lab streaming software)
and for SciQLopPlots, which will be rebuilt on 3.0:

- a buffer the plot reads can never be freed under it;
- a user knows when the plot has taken new data;
- data can come from a worker thread, the normal case for streaming;
- one colour map, not two.

## Today (c763f138)

- Sizes are `int` in the data sources, their `Ops` handles, `QCPGraph::dataCount()`, `viewRowMajorData` and
  `QCPColorMapData`; `static_cast<int>` truncates with no check. `QImage` dimensions are `int` anyway.
- `viewData` takes no owner. The source constructors take an optional `std::shared_ptr<const void> dataGuard = {}`
  (`soa-multi-datasource.h:15`, `soa-datasource.h:15`, `soa-datasource-2d.h:17`, `row-major-multi-datasource.h:78`);
  `setDataSource` accepts an unguarded span source. The Python glue always passes a guard; plain C++ never does
  (`docs/graphs.md:153-174` tells users to keep buffers alive).
- Deferred swap is opt-in (`setDeferredDataSwap`, off by default). When on, new data waits 200-1000 ms and no
  signal says when it lands. `dataChanged()` is a *method* ("I changed the viewed buffer").
- **Bug:** with deferred swap on and a source pending, `QCPGraph::dataChanged()` re-stages the *displayed* source
  over the pending one (`plottable-graph.cpp:820-830`). The documented `viewData(); dataChanged();` sequence
  (`docs/snippets/graphs.cpp:174-180`) then drops the new view.
- `QCPPipelineScheduler` owns a `QThreadPool` with `setExpiryTimeout(-1)` (`pipeline-scheduler.cpp:15-20`); the
  browser build passes the leaked, pre-started `browserPool()` instead. The resampler's `innerPool()`
  (`graph-resampler.h:40-49`) never expires either; jobs on the outer pool wait on its tasks.
- Setters are GUI-thread only. A few data calls refuse another thread (`QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN`,
  `misuse.h:59-61`); `removeData*` and every other setter are unchecked. The default misuse handler is `qFatal` in
  debug builds.
- `QCPColorMap` (cell grid in `QCPColorMapData`, edited through `data()` → `QCPColorMapDataOps`: `setSize`,
  `setCell`, `setAlpha`, mutable `rawData()`, `cellToCoord`...; GUI-thread work) and `QCPColorMap2` (2D source,
  viewed or owned arrays, worker-thread resampling) both exist. `QCPColorMapData` is also the async colour-map
  pipeline's result type, the renderer's and contour extractor's input, and `QCPHistogram2D`'s grid.
- `QCPGraph2`/`QCPMultiGraph` are already merged into `QCPGraph`. `QCPCurve`, `QCPBars`, `QCPFinancial`,
  `QCPStatisticalBox` and `QCPPolarGraph` (through `QCPPlottable1D`) copy into `QCPDataContainer`; `QCPErrorBars`
  keeps a `QVector`.

## Goals

1. **No buffer freed under the plot.** Every non-owning path (view setters *and* source constructors over borrowed
   ranges or pointers) takes a keeper or an explicit `qcp::unowned`.
2. **Sizes never truncate.** `qsizetype` through sources, `Ops` handles and counts; a checked conversion with a
   misuse report where an `int` API (`QImage`, rendering) is the boundary.
3. **New data is announced.** One signal on `QCPPlottable` when the plottable has taken new data.
4. **Threads come back.** All plots share one outer pool whose idle threads exit.
5. **Data from any thread, safely.** A worker feeds data through a handle made for it; plottable methods stay
   GUI-thread only and every mutator checks its thread.
6. **One colour map.** `QCPColorMap` is the async, source-based colour map; the cell-grid use case survives on
   top of it.

## Non-goals

- SciQLopPlots (rebuilt later, rule R-1 of milestone 5f).
- Moving the older plottables (`QCPCurve`, `QCPBars`, ...) onto data sources. Step 4 inventories what each needs
  and gets its own design; this document only records the direction.
- Naming and enum clean-up (project 4, e.g. `histogramReady`); speed work (project 5). A bench gate guards against
  regressions only.
- New data features (ring buffers, decimation choices, new source layouts).

## Anti-goals (a failure even if it works)

- A C++ or Python program that reads freed memory because a buffer died first.
- A worker-thread call that races silently instead of being queued or refused.
- A keeper rule so heavy that the examples grow boilerplate (maintainer API style: examples drive the API).

## Approaches considered

- **A. Required keepers, plus a thread-safe feed handle for workers (chosen).** Every non-owning entry takes a
  keeper or `qcp::unowned`. A worker gets a feed from the plottable on the GUI thread and pushes data through it;
  the feed queues to the plot's thread and survives the plottable's removal. Cost: an API break on `viewData*`
  and the span source constructors; one new class.
- **B. Make the plottable's own data methods callable from any thread (first draft).** Rejected after review: a
  worker holding a plottable pointer races with the GUI thread deleting it, every entry (templates, `unique_ptr`
  overloads, the waterfall override) must be routed, and a debug build would `qFatal` on a normal remove/feed race.
- **C. Keeper optional, documented.** Leaves anti-goal 1 to discipline: rejected.
- **D. Locks in every setter and getter.** Pays on the GUI thread for the rare off-thread call and invites deadlocks
  with the emission queue: rejected.

## Decisions (Claude's calls)

### Keepers

- `qcp::Keeper`: a small value type holding one or more `std::shared_ptr<const void>`, with no default
  constructor. `qcp::keep(a, b, ...)` bundles several owners (keys and columns are often owned apart);
  `qcp::unowned` is the explicit "this buffer outlives the plot" (static arrays). Passing `{}` does not compile.
- Required on `viewData`/`viewRowMajorData` (`QCPGraph`, `QCPColorMap`, `QCPHistogram2D`) and on every source
  constructor, **unless** its containers are known to own their storage: a trait `qcp::owns_storage<C>`, true for
  `std::vector`, `QVector`, `std::deque` and `std::array`, which a user's adapter may specialise. Anything else
  (spans, raw pointers, custom views) is treated as borrowed. Borrowed is the default because a missed borrowed
  type reads freed memory, while a missed owning type only asks for a `qcp::unowned`.
- A keeper gives lifetime, not synchronisation: **a viewed buffer stays still while installed**, because worker
  threads may read it at any time. To show new values without a copy, fill another buffer and view it; its keeper's
  deleter tells you when the plot let go of the old one, so two buffers can alternate. This replaces the 2.x
  "write in place, then `dataChanged()`" pattern (`graphs.md:160,494`), which races with the workers today.
- Python: the glue's guards become `qcp::Keeper`s. No Python-visible change.

### The signal and visibility

- `QCPPlottable::dataCommitted()`, sent through the emission queue on the plot's thread, when the plottable has
  taken new data: at install (deferred swap off), at the swap (on), and for `QCPColorMap`/`QCPHistogram2D` when
  the worker's result for that data is installed. It is model-level: the new data reaches the screen at the next
  repaint (`afterReplot` already says when that happened). Documented as such.
- `dataChanged()` leaves the public API (it becomes the internal hook for edits to an owned source; Python already
  hides it). The re-stage bug is fixed in that internal path, test first: an owned-source edit while a source is
  pending must not drop the pending one. Listed in `migrating.md`.
- One signal per install or swap; separate calls send separate signals. The emission lives in the shared
  install/commit path, so `QCPWaterfallGraph` sends it too.
- Getters read the displayed data. `hasPendingData()` and `editedDataSource()` are the named exceptions.

### Workers: the feed

- `auto feed = graph->feed();` on the GUI thread returns a `QCPDataFeed`, a copyable value holding a shared,
  mutex-guarded state. Its methods are the data setters the plottable has (for `QCPGraph`: `setData`, `addData`,
  `viewData`, `viewRowMajorData`, `removeData*`, `setDataSource`; for `QCPHistogram2D` its subset) and may be called
  from any thread. Each moves its arguments (owning containers, or a view plus its
  keeper) into one FIFO per feed, drained on the plot's thread by calling the plottable's normal public method, so
  emission scopes and the emission queue work as on a GUI call.
- The receiver that drains the FIFO lives on the plot's thread and belongs to the plottable. Removing or deleting
  the plottable detaches the shared state under its mutex before the receiver dies. A feed call posts only while
  attached, under the same mutex, so it never posts to a dead receiver; items already queued are dropped by the
  drain, which checks the attached flag first; events posted to a deleted receiver are discarded by Qt. Later feed
  calls are dropped silently and `feed.connected()` is false. That is a normal race, not misuse.
- No `dataChanged()` on the feed: in-place writes to a viewed buffer from a worker are the race the "stays still"
  rule forbids.
- Ordering is promised among one feed's calls only, not against GUI-thread timers, slots or pipeline callbacks.
- `QCPHistogram2D` gets `feed()` in step 2; `QCPColorMap` in step 3, once it is the source-based map.

### Thread checks

- Every plottable, axis, item and plot mutator checks its thread through the existing check and refuses with a
  misuse report. Mutators on `Ops` handles (`QCPColorMapDataOps`, `QCPMultiDataSourceOps`, ...) check their
  owner's thread too: they edit a part without being its methods. Getters stay unchecked and documented GUI-thread only. Handles are not cross-thread tokens.

### Pools

- One outer pool for every plot: `QCPPipelineScheduler::sharedPool()`, built on first use and leaked (like
  `browserPool()`) so no job meets it during static destruction; Qt's 30 s idle expiry. On wasm `sharedPool()` *is*
  `browserPool()`. The per-scheduler pool goes.
- `QCustomPlot::setMaxPipelineThreads` becomes static and process-wide and sets the shared pool's thread count;
  set before the pool exists, the value is kept and used when it is built. On wasm a value above the pre-started
  count is refused with a misuse report. The per-scheduler `maxThreads()` goes. Each scheduler keeps its Fast/Heavy
  queues and passes Fast as a higher `QThreadPool` priority.
- The resampler's inner pool stays separate (outer jobs wait on its tasks; sharing would deadlock) and gets the
  same idle expiry.

### Sizes

- `qsizetype` for source sizes and indices, `Ops` handles, `dataCount()` and view setters. Where the value meets an
  `int` API (`QImage`, renderer, `QCPColorMapData` grid dimensions) a checked conversion refuses with a misuse
  report instead of truncating.

### One colour map

- The `QCPColorMap2` engine becomes `QCPColorMap`; the name `QCPColorMap2` goes, no forwarder (rule: no interim
  designs). `QCPColorMapData` stays: it is the grid storage and the pipeline's result type.
- The cell-grid API (`data()` → `setSize`, `setCell`, `cell`, `setRange`, `cellToCoord`/`coordToCell`, `fill`,
  `setData(key, value, z)`) survives on an owned grid source that maps cells to centred coordinates as today.
- Cell edits are copy-on-write: an edit while a worker reads the grid clones it first (the rule `QCPGraph` already
  uses for owned sources). No pointer into the grid is handed out: `rawData()` goes, and Python's `data()` returns
  the resolver-based `QCPColorMapDataOps` handle instead of a raw `QCPColorMapData*` (which a clone would leave
  pointing at the old grid). Alpha is in the step 3 inventory like the rest.
- Step 3 starts with an inventory of the classic API used by examples, snippets, tests and Python. Alpha, and
  `interpolate`/`tightBoundary` next to the contour/gap API, are kept if anything uses them, else dropped and listed
  in `migrating.md`.

## The steps

Each step ends with something that runs and is tested, and gets its own plan, in this order.

1. **Data core.** `qsizetype` sizes with checked `int` boundaries; `qcp::Keeper` on every view setter and borrowed
   source constructor; `dataCommitted()` and the `dataChanged()` re-stage fix; getters read the displayed data;
   the shared expiring pool. Python glue, tests, docs (`graphs.md`, `performance.md`, `limits.md`) and the one
   snippet that views data follow. (Examples have no `viewData` call.)
2. **Threads.** `QCPDataFeed` for `QCPGraph` and `QCPHistogram2D`; the thread check on every mutator and `Ops`
   handle; `docs/python.md` thread section rewritten; a
   streaming example fed from a `QThread`, with its Python twin.
3. **One colour map.** Inventory, then the merge above; every example, snippet, picture and Python twin ported;
   pictures A/B'd.
4. **Older plottables.** Inventory first (what each needs from a source), then its own design.

## Constraints

- C++ API first; the Python API follows it with the same names (maintainer rule). No Python-only API.
- Test first for every change; root causes.
- `[[nodiscard]]` on queries; no `(void)` casts; examples with no boilerplate and no raw pointers.
- Pixel-math changes A/B the doc pictures.
- Builds and suites on the Coder workspace `neoqcp`; reference pictures checked locally.
- Nothing is pushed or released without the maintainer's yes; still no version or tag (5f).

## Left to the builder

- The keeper argument's position in each setter.
- How the feed's shared state posts to the plot's thread (an event to a plot-thread receiver, posted under the
  state's mutex, is the expected shape).
- Step 4's design.
