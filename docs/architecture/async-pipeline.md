# Async Pipeline

NeoQCP's plottables can run expensive data transforms (resampling, binning) off the GUI thread. The async pipeline infrastructure provides request coalescing, generation tracking, busy reporting and thread-safe result delivery.

Three plottables use it:

| Plottable | Pipeline | Transform | Kind |
|---|---|---|---|
| <a href="../api/classQCPGraph.html">QCPGraph</a> | `QCPGraphPipeline` | level-1 min/max summary for all columns, from 100 000 rows × columns | viewport-independent |
| <a href="../api/classQCPColorMap2.html">QCPColorMap2</a> | `QCPColormapPipeline` | resampling onto a screen-resolution grid | viewport-dependent |
| <a href="../api/classQCPHistogram2D.html">QCPHistogram2D</a> | `QCPHistogramPipeline` | binning of the point cloud | viewport-independent |

## Architecture

```mermaid
classDiagram
    class QCPPipelineScheduler {
        -QThreadPool* mPool
        -deque~fn~ mFastQueue
        -deque~fn~ mHeavyQueue
        +sharedPool() QThreadPool*
        +submit(Priority, work)
    }

    class QCPAsyncPipelineBase {
        #QCPPipelineScheduler* mScheduler
        #TransformKind mKind
        #atomic~uint64_t~ mGeneration
        #uint64_t mDisplayedGeneration
        +onDataChanged()
        +onViewportChanged(ViewportParams)
        +isBusy() bool
        +currentGeneration() uint64_t
        #makeJob(vp, cache, generation)* Job
        #applyResult(generation, result)*
        #deliverResult(generation, cache, result)
    }

    class QCPAsyncPipeline~In_Out~ {
        -shared_ptr~In~ mSource
        -TransformFn mTransform
        -shared_ptr~Out~ mResult
        +setTransform(kind, fn)
        +setSource(source)
        +result() Out*
        +makeFor(vp) shared_ptr~Out~
        +runSynchronously(vp) bool
    }

    QCPAsyncPipelineBase <|-- QCPAsyncPipeline
    QCPAsyncPipelineBase --> QCPPipelineScheduler : submits to
```

Four concrete type aliases are used:

```cpp
using QCPGraphPipeline = QCPAsyncPipeline<QCPMultiDataSource, QCPMultiDataSource>;
using QCPColormapPipeline = QCPAsyncPipeline<QCPDataSource2D, QCPColorMapData>;
using QCPHistogramPipeline = QCPAsyncPipeline<QCPDataSource, QCPColorMapData>;
using QCPHistogram1DPipeline = QCPAsyncPipeline<QCPMultiDataSource, qcp::algo::Histogram1D>;
```

## Pipeline Scheduler

`QCPPipelineScheduler` wraps a `QThreadPool` with two FIFO queues:

- **Fast** — viewport changes (pan/zoom)
- **Heavy** — data changes (new data loaded)

When a thread frees up, the scheduler takes the next Fast job if there is one, and a Heavy job otherwise. Fast jobs do not cancel or displace Heavy jobs; they only go first.

Each `QCustomPlot` widget owns one scheduler, shared by all its plottables. Every scheduler shares one process-wide pool, which uses half of `QThread::idealThreadCount()` threads (at least one) and lets idle threads exit after 30 seconds; `QCustomPlot::setMaxPipelineThreads()` changes the pool size for the whole process. When a scheduler is destroyed, its queued jobs are dropped and its running jobs are waited for. If a plottable taken from the plot was waiting for a dropped job, its pipeline starts the newest request again.

The level-1 binning inside a job is itself parallel. It uses a separate, process-wide pool, also with a 30-second idle expiry.

## Request Lifecycle

```mermaid
sequenceDiagram
    participant User as User Action<br/>(pan/zoom/new data)
    participant Plottable as QCPColorMap2
    participant Pipeline as QCPAsyncPipeline
    participant Scheduler as QCPPipelineScheduler
    participant Worker as Worker Thread
    participant Main as Main Thread

    User->>Plottable: axis rangeChanged
    Plottable->>Pipeline: onViewportChanged(vp)
    Pipeline->>Pipeline: generation++
    Pipeline->>Scheduler: submit(Fast, job_lambda)

    Note over Pipeline: If a job is already running,<br/>the new request waits.<br/>Only the latest pending request survives.

    Scheduler->>Worker: Execute job
    Worker->>Worker: transform(source, viewport, cache)
    Worker->>Main: QMetaObject::invokeMethod<br/>(Qt::QueuedConnection)
    Main->>Pipeline: deliverResult(gen, cache, result)

    alt generation newer than displayed
        Pipeline->>Pipeline: applyResult → store mResult
        Pipeline-->>Plottable: finished(generation)
        Plottable->>Plottable: replot
    else stale generation
        Pipeline->>Pipeline: Discard result
    end
```

A pipeline runs at most one job at a time. When that job delivers, the pending request (if any) is submitted right away.

A job reads its source on a worker thread, so the rows of that source must not change. When the job starts, the pipeline asks the source of a `QCPGraph` for a snapshot, on the GUI thread, and the job reads that. A snapshot is free: it is another view of the same rows. A request that waits holds none, so it makes no edit copy the rows. The job lets its snapshot go on the worker, before its result is posted: freeing the rows of a big graph takes milliseconds. Only two numbers travel with the result, the first row read and how many.

The rows a graph owns are in blocks of memory that never move, one per column:

- An append writes behind the last row, where no snapshot looks.
- `removeDataBefore()` only moves the first row of the graph.
- Any other edit writes to new blocks when a snapshot, or a copy being made, uses the present ones.
- When less than an eighth of a big graph's block is free, a worker copies the rows to a larger one. The graph moves to it when the copy is ready.
- When a big graph has no room at all, as right after `setData()`, a direct `addData()` copies the rows at once, on the GUI thread. An append from a feed waits for the worker's copy instead. It goes back to the head of the feed's queue, and nothing in that queue runs until the copy is ready, or until new data or another edit may have made room. Then the append looks again. If the copy failed for lack of memory, it copies the rows at once.

The source of a user, or a view of a caller's array, has no snapshot. The job reads the source itself.

A graph that views numpy arrays takes its rows over when Python first edits them. A worker copies them into blocks of the graph's own, and a feed waits for it. A direct edit copies them at once. The graph then replaces its source and keeps the summary on screen. It asks for a new one, because the caller may have changed values in place.

## Generation Tracking

Every call to `onDataChanged()` increments an atomic generation counter. `onViewportChanged()` increments it only for a viewport-dependent transform; for a viewport-independent one it just records the viewport for the next job. When a result arrives:

- If `generation > mDisplayedGeneration` → accept and store
- If `generation <= mDisplayedGeneration` → discard (same or newer result already arrived)

This handles the common case where the user pans rapidly, producing many viewport changes. Only the latest result is displayed.

When nothing is left running or pending, `mDisplayedGeneration` catches up with the latest generation, even if the last request built no job (for example, the source was cleared). Without that, the pipeline would stay busy forever.

`QCPGraph` keeps a second guard of its own. A result is applied only if its generation is at least the one recorded when its current (or staged) data source was set, so a late result for replaced data is never shown.

Rows appended to a graph's own data, or removed at the front, need no job: the graph updates its summary on the GUI thread, and the generation stays. When a job lands after such edits, the graph reads the rows it missed. The row numbers of the summary say which ones. Only these cases request a job:

- A block of more than 250 000 values to read. The summary goes on without it until the job lands.
- Slots 8 times larger, or more, than those of a new summary, after many rows left the front.
- Colours by value on a summary without row numbers.
- A job that landed with too many missed rows to read on the GUI thread. One more job reads them.
- A job that ended without a summary, when rows came since it started and there are too many to read at once. For the same rows it is not tried again.

Any other edit, such as an insert in the middle, requests a job for a graph above the threshold. There is one exception: when the raw rows are on screen and the graph has at most 250 000 values, the GUI thread makes the new summary at once. It does so for one edit per frame; a second one requests a job. `QCPGraph::waitForSummary()` decides what is drawn until a job lands: the raw rows if they are on screen, else the old bins. A key axis that turns to or from symlog asks for a job too. It keeps the raw rows in the same way, but not the old bins: they do not hold in the new space. With neither, as for new data that no frame has drawn, nothing is drawn until the job lands. A graph of at most 250 000 values that no frame has drawn is the exception: its raw rows are drawn.

## Busy State

`isBusy()` is true while `mGeneration > mDisplayedGeneration`, that is, while a requested result has not arrived. The pipeline emits `busyChanged(bool)` on each transition.

The plottable combines it with its own state in `QCPPlottable::busy()`: pipeline busy, data staged for a deferred swap (see {doc}`../performance`), or `setBusy(true)` from the application. `busyChanged()` on the plottable fires on every change; `visuallyBusyChanged()` follows after the theme's show/hide delays and drives the faded drawing and the legend's busy symbol.

## Request Coalescing

When a job is already running and a new request arrives, the pipeline keeps it as pending. When the running job completes, only the latest pending request is executed. Earlier intermediate requests are silently dropped.

```
Time ──────────────────────────────────────────────►
       Request A     Request B    Request C
       submitted     submitted    submitted
         │              │            │
    ┌────┴────┐    (replaced)   (replaced)
    │ Job A   │                     │
    │ running │                ┌────┴────┐
    └────┬────┘                │ Job C   │
         │                     │ running │
    Result A                   └────┬────┘
    displayed                       │
                               Result C
                               displayed

    Request B was never executed — coalesced away.
```

A pending request is only noted. Its job is built when it is dispatched, and reads the source as it is then:

- A **data change** keeps the viewport known when the data changed. Its job starts with an empty cache, at **Heavy** priority.
- A **viewport change** takes the latest viewport and the cache the running job returns. Its job is submitted at **Fast** priority.

When both are pending, the data job runs first. The viewport job follows it.

## Transform Kinds

```cpp
enum class TransformKind { ViewportIndependent, ViewportDependent };
```

- **ViewportIndependent** — the transform result doesn't change with pan/zoom (the level-1 summary of a graph, the bins of a 2D histogram). Re-run only on `onDataChanged()`.
- **ViewportDependent** — the result depends on the visible range and pixel size (colormap resampling). Re-run on both `onDataChanged()` and `onViewportChanged()`.

## Cache

Each pipeline carries a `std::any mCache` that persists across job invocations. The transform function receives and can modify the cache:

```cpp
using TransformFn = std::function<
    std::shared_ptr<Out>(const In& source,
                         const ViewportParams& viewport,
                         std::any& cache)>;
```

The cache is moved into the job and handed back with the result, so it is never shared between threads. A data change clears it.

This enables multi-level strategies where an expensive first pass is cached. `QCPGraph` works this way: their transform returns no result, it only fills the cache with the level-1 summary. On `finished()`, the plottable moves the summary out of the cache, and builds the cheap level 2 itself for each view (see [Adaptive Sampling](adaptive-sampling.md)). `QCPColorMap2` uses the cache to keep its scratch buffers and its Y-axis grid between resamples.

## Errors

A transform may throw: `std::bad_alloc`, or an error of a user's data source. The job then ends without a result, and one warning is logged with `qWarning`:

- The pipeline is no longer busy, and a waiting request starts. The failed request is not made again; the next data or viewport change makes a new one.
- The cache of the job is dropped, it may be half made.
- An earlier result stays when it was made from the same data. After a data change it goes, and so does its picture: old bins must not pass for the new data. The old picture stays only while a job is on its way.
- `QCPColorMap2::draw()` does not ask again for a viewport whose job ended without an image.
- `QCPGraph` keeps the summary it has when that one knows every row. Without one, it draws its raw rows, also while a later job runs. A staged source without a summary is swapped in like one that has it.

A job that shares its work between threads (`QCPPoolJoin`) waits for all of them, then throws the first error. `runOnPool()` warns too, and still calls `done`.

`runSynchronously()` returns false and leaves the earlier result alone, even one of older data: that data's own job is still on its way, and the screen shows the earlier result until it lands. The export that made the call draws nothing instead. If the job fails as well, the result goes with it.

A job may also end without a result and without an error, when the data lies outside the view. The same rules hold, without the warning.

## Synchronous Fallback

An export (`toPixmap()`, `savePng()`, `savePdf()`, ...) draws without the event loop, so a queued result would never arrive in time. Two calls run the transform on the calling thread:

- `makeFor(vp)` hands the result over and stores nothing. `QCPColorMap2` exports with it: its image is made for the export's size, and the screen keeps its own.
- `runSynchronously(vp)` stores the result. The histograms export with it: their bins do not depend on the size, so they are right for the screen too.

`QCPGraph` builds the summary for an export itself: its pipeline may hold a staged source, not the shown one.

## Destruction Safety

The pipeline uses a `shared_ptr<DestroyGuard>` (`DestroyGuard` = `{ QMutex mutex; bool destroyed; }`), shared between the pipeline and its in-flight jobs. The destructor takes the mutex and sets `destroyed = true`; a job holds the same mutex across its destroyed-check and its `QMetaObject::invokeMethod` call on `this`, so the pipeline cannot be deleted in the window between the check and the metacall being posted — a plain atomic flag can't close that race, since the destructor could still run (and free `this`) between an atomic load and the `invokeMethod` call that follows it.

Jobs capture the source by `shared_ptr` and the transform by value, so a job that outlives its plottable still runs on valid data. Non-owning sources (views over caller memory) are the caller's responsibility: the buffer must outlive the plottable.

## Key Files

| File | Role |
|---|---|
| `src/datasource/pipeline-scheduler.h/.cpp` | QCPPipelineScheduler: thread pool with priority queues |
| `src/datasource/async-pipeline.h/.cpp` | QCPAsyncPipelineBase + QCPAsyncPipeline<In,Out> template, ViewportParams |
| `src/plottables/plottable-l1-cache.h` | Moving a level-1 summary out of a pipeline cache |
