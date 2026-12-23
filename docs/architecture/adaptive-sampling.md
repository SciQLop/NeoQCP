# Adaptive Sampling (1D Line Graphs)

When a <a href="../api/classQCPGraph.html">QCPGraph</a> has far more data points than pixels, NeoQCP consolidates the points of each pixel column into a min/max cluster. This preserves the visual envelope (peaks and valleys are never hidden) while drawing only 2 to 4 points per pixel.

For large data this per-pixel step is preceded by two coarser resampling levels, described in [Two-Level Resampling](#two-level-resampling). The per-pixel step is `linesInData()`, one function in data space: below 2 points per pixel it keeps every point, above it thins to the min/max envelope. The draw takes one row more on each side of the key window, so the line reaches its edges. Such a row may lie anywhere, so it does not count: the rows inside the window decide. When it would change the decision, the source draws the rows inside on their own, and the row outside is joined to that line.

## When It Activates

`linesInData()` works in data space. It takes the rows to draw and `pixelsPerKey`, the key axis' pixels per data unit, and returns `(key, value)` points. The draw records them as they are, and the replay maps them to pixels through the frame's transform.

```
keySpan  = pixelsPerKey × |lastKey - firstKey|      // the rows' width in pixels
maxCount = 2 × keySpan + 2
```

- If `dataCount < maxCount` → **every point** is kept.
- If `dataCount >= maxCount` → the **min/max envelope** kicks in.

On a logarithmic key axis the span is measured in decades, and `pixelsPerKey` counts pixels per decade. This holds for negative keys too: their magnitude counts.
`pixelsPerKey = 0` keeps every point: `setAdaptiveSampling(false)` does that, and so does a graph on a system that is not cartesian.

Typical trigger: a 1000-pixel-wide plot showing 100K+ data points.

## Algorithm

The keys are cut into buckets one pixel wide, starting at the first key: `1 / pixelsPerKey` data units each (one pixel of `log10(key)` on a log axis). The algorithm walks the rows once and keeps the extremes of each bucket.

```mermaid
flowchart TD
    A["Start at first non-NaN row"] --> B{"Next row in<br/>the same bucket?"}
    B -->|Yes| C["Track min and max<br/>values in this bucket"]
    C --> B
    B -->|No| D{"How many rows<br/>in this bucket?"}
    D -->|"≥ 2"| E["Emit 2-4 points:<br/>(first), min/max in time order, (last)"]
    D -->|"1"| F["Emit the row itself"]
    E --> G["Start a new bucket<br/>at the current row"]
    F --> G
    G --> B
```

A detected gap (see [Gap Detection](gap-detection.md)) or a NaN run wider than a pixel closes the current bucket and emits a NaN point, which breaks the line there.

### Per-Bucket Output

For each bucket holding 2+ rows, 2 to 4 points are emitted.
A bucket with one row emits that row as it is.

**Raw data** — thousands of points crammed into a few pixels:

```
 value
   ↑
   │    · ·      · ·                  ·  ·              ·
   │  ·     ·  ·     · · ·    ·    ·      · ·  ·   · ·   ·  ·
   │ ·   ·       ·       · ··  ··     ·        · · ·  ·  ·  · · ·
   │·  ·    · ·    ·         ·    · ·   · ·              ·      · ·
   │          ·      ·  · ·         ·       ·     · ·       · ·
   │                    ·                     ·
   ├─────────────────────────────────────────────────────────────── key
   │◄── pixel 1 ──►◄── pixel 2 ──►◄── pixel 3 ──►◄── pixel 4 ──►
```

**After adaptive sampling** — the extremes of each pixel, connected as a polyline:

```
 value
   ↑
   │                 ○ max                ○ max
   │  ○ max         ╱  ╲                ╱  ╲               ○ max
   │   ╲           ╱    ╲              ╱    ╲             ╱╲
   │    ╲         ╱      ╲            ╱      ╲           ╱  ╲
   │     ╲       ╱        ╲          ╱        ╲         ╱    ╲
   │      ○ min ○ min      ○ min   ○ min       ○ min  ○ min   ○ min
   ├─────────────────────────────────────────────────────────────── key
   │◄── pixel 1 ──►◄── pixel 2 ──►◄── pixel 3 ──►◄── pixel 4 ──►
```

Within each pixel, the minimum and the maximum are emitted in the order they occur in the data. On a falling line the maximum comes first; emitting min-then-max there would draw a zigzag inside every pixel and make the line look thicker. Across pixels, the last point of one bucket connects to the first of the next, forming a continuous polyline that follows the shape of the data with only a handful of points.

| Point | X position | When |
|---|---|---|
| **First** | 20% of the bucket | Only when the previous data point is more than one bucket before this one (an empty bucket in between): the line then enters at a real data value |
| **Min / max, whichever comes first** | 25% of the bucket | Always |
| **Max / min, the other one** | 75% of the bucket | Always |
| **Last** | 80% of the bucket | Only when the next data point skips at least one empty bucket (ensures a clean handoff) |

The points sit at fixed fractions of the bucket's key span, so the line keeps its shape whatever the data density. The bucket's width is a key span here, not a pixel count: the transform turns it into one pixel.

## Two-Level Resampling

The per-pixel pass is linear in the number of points it reads. To keep that small for millions of points, `QCPGraph` feeds it a summary once the source is large: from 100 000 rows × columns.

```mermaid
flowchart LR
    A["Raw source<br/>(N points)"] -->|"worker thread;<br/>GUI thread for<br/>streamed rows"| B["Level 1, the summary<br/>min/max per slot of<br/>8, 16, 32... rows"]
    B -->|"GUI thread,<br/>per view"| C["Level 2<br/>4 bins per pixel column"]
    A -.->|"rows of slots<br/>wider than a pixel"| C
    A -.->|"few rows in view"| D["linesInData()"]
    C --> D
    D --> E["(key, value) polyline"]
```

1. **Level 1** is a summary of the rows (`RowSummary`). It cuts them into slots of equal numbers of consecutive rows, and keeps the first and last key, the minimum and maximum of each column, and the widest gap of each slot. It runs on the plot's [async pipeline](async-pipeline.md), and from 1 000 000 rows the work is split across a shared pool of `binWorker` threads. Rows appended, or removed at the front, update it in place on the GUI thread; any other change of the data builds a new one. Until the first level 1 of new data arrives, a large graph draws nothing and the layer keeps its previous content.
2. **Level 2** is built in `draw()` when it was made for another view: another range, another scale or another size of the plot. So an export gets bins of its own size, and the next frame gets those of the screen back. It covers the visible range with 4 bins per pixel along the key axis. If the raw rows in the line cache range (one view width on each side of the visible range) are at most 4 per pixel column, there is no level 2: the raw rows are drawn. Otherwise each slot in view gives its rows to the bins:
   - A slot narrower than a pixel goes whole to one bin, the one that holds its middle.
   - A wider slot is read row by row, from the raw data.
3. The per-pixel pass above then runs on level 2, or on the raw rows.

### Why slots of rows

A slot knows nothing of the key axis. So one summary serves a linear, a logarithmic and a symlog axis, and keys spaced in any way: crowded keys get many slots, sparse ones few. The bins of level 2 are the ones that follow the axis: equal widths, equal parts of a decade, or equal symlog units.

A slot holds 8 rows, or the smallest power of two that gives at most 200 000 slots: 8 rows up to 1 600 000, 64 for 10 000 000.

Few raw rows are read for a view, whatever the zoom. The slots do not overlap, so about as many of them as there are pixels can be wider than a pixel.

Only the gap ratios depend on the axis, and only on a symlog one (see [Gap Detection](gap-detection.md)). Turning a linear axis into a logarithmic one keeps the summary. Turning symlog on or off, or changing its parameters, builds a new one.

Rows are numbered from the first one the source ever had, and a slot starts at a multiple of the slot size. So rows that leave the front of a feed do not move the other slots.

Some rows and edges need care:

- **A key that is NaN or infinite:** the row is skipped, but keeps its number. A slot without any finite key gives the view nothing.
- **A column with no value in a bin** gets NaN there when another column has one, so that its own line breaks.
- **No row within a pixel of the view's edge:** the nearest row outside the view is added, so the line still comes from the edge. This is common at the low end of a logarithmic axis. A view without any row gets the nearest row on each side, on every axis: the line crosses the view, unless the gap detection breaks it there. These rows do not count when the per-pixel pass decides whether to thin.

During a pan, the graph does not record again: the recorded line covers one view width on each side of the visible range, and a pan only moves the transform it is replayed through. 150 ms after the last range change, on any axis scale, level 2 and the lines are rebuilt if the frames since then only moved the line. A pan further than one view width rebuilds them at once, and so does a zoom: then nothing is left to do after the 150 ms.

The objects that draw a graph's bins, such as a band between two graphs, follow the same rule, each for itself: 150 ms after the last range change, one that was drawn for another range is drawn again. The lines may be hidden, or never drawn. A hidden object is drawn again when it is shown, and asks for no frame before that.

An export does not wait for a missing level 1: it builds one for itself, from the rows as they are now, and keeps it for the next export. The screen does not use it. It goes on with what it shows until the job lands.

## Data Flow

```mermaid
flowchart LR
    A["Data source<br/>(raw rows, or level 2)"] --> B["findBegin / findEnd<br/>(binary search for<br/>the key window)"]
    B --> C["linesInData()<br/>(every point, or the<br/>min/max envelope)"]
    C --> D["(key, value) points<br/>recorded as a polyline"]
    D --> E["Replay maps them<br/>through the transform"]
    E --> F{"Solid pen,<br/>GPU on screen?"}
    F -->|Yes| G["QCPLineExtruder<br/>(GPU triangles)"]
    F -->|"No (dashed,<br/>export)"| H["QPainter polyline"]
```

With several columns, `QCPGraph` calls `linesInData()` once per column over the same rows. The gap marks are cached on the data source, so the later columns reuse them.

## Limitations

- **Level 2 runs on the GUI thread.** For 10 000 000 rows it takes up to about 5 ms, on any axis.
- **Level 2 places a row to within a pixel.** The rows of a slot narrower than a pixel share one bin.
- **A log axis whose range is not all of one sign has no level 2.** The visible raw rows go straight to the per-pixel pass.
- **Keys must be sorted.** Range lookups are binary searches, and level 1 assumes a sorted key column.

## Key Files

| File | Role |
|---|---|
| `src/datasource/algorithms.h` | `qcp::algo::linesInData()` — the per-pixel algorithm, in data space (`envelopeInto()`, `KeyBucketGrid`, `LogKeyBucketGrid`); gap detection |
| `src/datasource/row-summary.h` | `RowSummary`, `summarizeSlots()` — the slots of level 1, and how a range of them is computed |
| `src/datasource/graph-resampler.h` | `buildL1Cache()` — the level 1 job; `KeyBinning` — the bins of a view |
| `src/datasource/resampled-multi-datasource.h` | `resampleL2Multi()` — level 2, and the source the graph draws it from |
| `src/plottables/plottable-graph.h/.cpp` | QCPGraph — drives the levels and the line cache in `draw()` |
| `src/datasource/multi-datasource.h` | QCPMultiDataSource — the graph's data source interface, `linesInData(column, ...)` |
| `src/datasource/soa-multi-datasource.h` | QCPSoAMultiDataSource — keys plus one value array per column |
