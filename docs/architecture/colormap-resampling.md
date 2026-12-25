# Colormap Resampling (2D Heatmaps)

<a href="../api/classQCPColorMap.html">QCPColorMap</a> displays 2D datasets (spectrograms, heatmaps) where the source data can have millions of cells. The resampling algorithm bins source data onto a screen-resolution output grid, running asynchronously on a worker thread.

## Overview

```mermaid
flowchart TB
    subgraph "Data Source"
        A["x[N], y[M or N×M], z[N×M]<br/>Raw instrument data"]
    end
    subgraph "Async Resampling (worker thread)"
        B["Detect gaps"] --> C["Bin source cells<br/>into output grid"]
        C --> D["Divide accumulated z<br/>by bin counts<br/>(log10 z on a log colour scale)"]
    end
    subgraph "Colorization (main thread)"
        E["QCPColorGradient maps<br/>z values → RGBA pixels"]
    end
    subgraph "GPU Rendering"
        F["Upload QImage<br/>as texture"] --> G["Draw scissored quad<br/>in axis rect"]
    end

    A --> B
    D --> E
    E --> F
```

## Data Model

QCPColorMap accepts data via `QCPDataSource2D`, which represents a 2D grid of `(x, y, z)` values.

### Y Dimensionality

The data source auto-detects whether Y is uniform or varies with X:

| Case | Y array size | Meaning | Example |
|---|---|---|---|
| **1D Y** | `size(y) == M` | Same Y bins for all X rows | Fixed-frequency FFT spectrogram |
| **2D Y** | `size(y) == N×M` | Y bins vary per X row | Particle energy spectra where bins shift with spacecraft potential |

Auto-detection: `mYSize = size(z) / size(x)`, then `yIs2D = (size(y) == size(z))`.

### Zero-Copy Data

Data can be owned or viewed:

```cpp
// Owning: data is moved in, QCPColorMap manages lifetime
colorMap->setData(std::move(timestamps), std::move(freqs), std::move(power));

// Zero-copy view: the keeper holds the buffers
colorMap->viewData(x_span, y_span, z_span, owner);
```

Both paths use `QCPSoADataSource2D<XC, YC, ZC>`, a template that accepts any `IndexableNumericRange` (std::vector, std::span, etc.).

### Cells

The cells of `QCPColorMap::data()` are a regular grid, `QCPColorMapData`. An edit only marks the grid as changed. The next `replot()` hands it to the pipeline once, however many cells were edited: `QCPColorMap::takeEdits()` wraps a copy of the grid in a `QCPGridSource2D`. The copy shares the numbers. An edit made while a worker reads them gives the grid a buffer of its own first, so the two never meet.

## Resampling Algorithm

The algorithm lives in `qcp::algo2d::resample()`. It transforms the source grid into a pixel-resolution output grid in six steps.

### Step 1: Generate Output Axes

The output grid covers the intersection of the viewport and the cells, the outer ones whole (or cut at their centres with `setTightBoundary(true)`), not the whole viewport. A grid spanning empty viewport space would have bins wider than the source spacing there, and most of them would stay empty.

Two 1D arrays define the output grid coordinates over that range:

```
xAxis = linspace(xOut.lower, xOut.upper, targetWidth)
yAxis = linspace(yOut.lower, yOut.upper, targetHeight)
```

On a log or symlog axis the values are evenly spaced as the axis shows them. The borders of the bins lie halfway between two of them, in the same space.

`targetWidth` and `targetHeight` follow the source density in view, bounded by 1× and 4× the pixel size of that range (see [Output Resolution Selection](#output-resolution-selection)). The Y axis is cached between jobs and reused while its parameters don't change, which saves the `pow10` calls of a log Y axis on X-only pans.

### Step 2: Detect Gaps

See [Gap Detection](gap-detection.md) for the full algorithm. Gaps between consecutive X columns are marked in a boolean array.

### Step 3: Precompute Y Bin Ranges

Each source Y row maps to a range of output bins based on its local spacing. The fill region extends half the local spacing in each direction, ensuring continuous coverage without bleeding:

```
For source Y index j:
    row = cellSpan(y[j-1], y[j], y[j+1])   // an outer row reaches as far outwards as inwards
    [yBinLo, yBinHi] = binsOf(row, yEdges)
```

`cellSpan()` (`src/datasource/cell-span.h`) is the one place that says where a cell ends: halfway to its neighbours as the axis shows it. The drawn extent, clicks and the data locator use it too. A descending Y (a frequency axis stored top of band first) works the same.

With 1D Y the ranges are computed once up front; with 2D Y, once per source column.

### Step 4: Walk Source Data and Accumulate

For each source column `(xi)` and row `(yj)`:

```mermaid
flowchart TD
    A["For each source column xi"] --> B{"Is there a gap<br/>on left or right?"}
    B -->|Gap on left| C["Don't extend fill leftward"]
    B -->|Gap on right| D["Don't extend fill rightward"]
    B -->|No gap| E["Fill extends half the<br/>neighbor distance each way"]
    C --> F["Compute X bin range<br/>[xBinLo, xBinHi]"]
    D --> F
    E --> F
    F --> G["For each source row yj"]
    G --> H["Skip if y or z is NaN"]
    H --> I["For each output bin in<br/>[xBinLo..xBinHi] × [yBinLo..yBinHi]"]
    I --> J["Accumulate z (or log10 z)<br/>Increment bin counter"]
```

The X fill range uses the same bounded-fill strategy as Y: each source column fills output bins within half the distance to its non-gap neighbors. At gap boundaries, fill is clamped to prevent data bleeding across gaps.

The loop is driven by output columns: for each output column, it visits the source columns whose fill can reach it. That makes the work splittable. Once a job has at least a million visible source cells, the output columns are cut into contiguous chunks processed in parallel, each writing only its own slice of the accumulation buffers, so no locking is needed. The accumulation buffers are kept in the pipeline cache and reused by the next job of the same size.

With a logarithmic colour scale (`setDataScale(QCPScale::log())`), `log10(z)` is accumulated instead of `z`, and `z <= 0` samples are left out; the bin only remembers that it saw one.

### Step 5: Divide

Each output bin divides its accumulated z sum by the number of source cells that contributed:

```
output[i][j] = accumulated[i][j] / count[i][j]                 // linear colour scale
output[i][j] = 10 ^ (accumulated[i][j] / count[i][j])          // log colour scale: geometric mean
```

The geometric mean keeps a log colour scale from being skewed toward the largest sample of a bin. Bins with zero contributions are set to NaN (rendered as transparent). On a log colour scale, a bin that only saw `z <= 0` samples is set to 0, so it still draws the lowest colour.

Cells with an alpha are weighted by it: the value of a bin is the weighted mean, and its alpha the plain mean. A separate instance of the loop does this, so a map without alpha does not pay for it.

With `setInterpolate(true)`, `smoothCells()` then writes the bins again. Along an axis where a bin holds two or more centres, it takes their mean. Along one where it holds fewer, it takes the value interpolated between the two centres around it. Where one of the cells it needs is NaN, or a gap lies between them, the bin keeps what it had.

### Step 6: Colorize

Back on the main thread, `QCPColorGradient::colorize()` maps z values to RGBA pixels row by row, producing a `QImage` ready for GPU upload. This happens in `QCPColormapRenderer`, only when the resample, the gradient or the data range changed.

## Pixel-to-Data Mapping

The output grid maps 1:1 to the clamped range from step 1:

```
Output column i  ↔  xAxis[i]  ↔  data coordinate within xOut
Output row j     ↔  yAxis[j]  ↔  data coordinate within yOut
```

`binsOf(cell, edges)` gives the bins a cell covers, from the borders of the bins. A cell that reaches less than a thousandth of a bin into the next one is not in it: two borders at the same place come out a rounding error apart, and the value of a cell must not leak into its neighbour for that.

When rendering, the output image is positioned in the plot using axis coordinate-to-pixel conversion:

```
topLeft     = (keyAxis→coordToPixel(xOut.lower),  valueAxis→coordToPixel(yOut.upper))
bottomRight = (keyAxis→coordToPixel(xOut.upper),  valueAxis→coordToPixel(yOut.lower))
```

## Output Resolution Selection

The target resolution is chosen to balance sharpness and performance. First, the pixel size of the clamped range:

```
pixW = clamp(plotWidthPx  × (xOut.size / viewport key size), 1, 32768)
pixH = clamp(plotHeightPx × (yOut.size / viewport value size), 1, 32768)   // in log units on a log Y axis
```

Then the grid size follows the source, within 1× and 4× those pixels:

```
w = clamp(visibleSourceColumns, pixW, 4 × pixW)
h = clamp(sourceRowsPerColumn,  pixH, 4 × pixH)
```

The upper bound limits memory and work when the source is much denser than the screen. The lower bound keeps the output grid at least at screen resolution. Without it, small datasets (e.g., 20 source columns) would produce very coarse output when zoomed in — each output bin would cover many screen pixels, and the nearest-neighbor bin assignment would cause visible jumps when panning.

A map under two pixels still gets two columns and two rows, so that the output has an extent.

## Async Integration

QCPColorMap uses `QCPColormapPipeline` (an alias for `QCPAsyncPipeline<QCPDataSource2D, QCPColorMapData>`). See [Async Pipeline](async-pipeline.md) for the threading model.

The transform is viewport-dependent. Resampling is triggered by:
- **New data** → `setDataSource()`, or edited cells at the next replot → `onDataChanged()` on the pipeline (Heavy priority)
- **Settings that change the result** → `setGapThreshold()`, `setTightBoundary()`, `setInterpolate()`, `setDataScale()` → the transform is re-installed with the new values captured, then `onDataChanged()`
- **Pan/zoom** → key or value axis `rangeChanged` signal → `onViewportChanged()` (Fast priority)
- **Scale change** → value axis `scaleChanged` signal → `onViewportChanged()`
- **Resize** → a draw that finds the last resample made for another plot size requests a new one

Each request increments the generation counter and submits a job. The pipeline coalesces rapid requests (e.g., during a drag-pan) so only the latest viewport is resampled.

While a pan's resample is in flight, the previous image is not redrawn: its GPU quad is shifted by the pan offset, like a graph's cached lines.

When the result arrives on the main thread:
1. The resampled `QCPColorMapData` is stored
2. The map image is invalidated (forcing re-colorization)
3. A queued replot is triggered

Exports don't wait for the worker: a draw in export mode with no usable result runs the transform synchronously.

## Key Files

| File | Role |
|---|---|
| `src/datasource/resample.h/.cpp` | `qcp::algo2d::resample()` — core resampling algorithm |
| `src/datasource/cell-span.h/.cpp` | Where a cell begins and ends, on any axis scale |
| `src/datasource/smooth-cells.h/.cpp` | `setInterpolate(true)` |
| `src/datasource/grid-source-2d.h` | `QCPGridSource2D`: the cells of a `QCPColorMapData` as a source |
| `src/datasource/algorithms-2d.h` | Range queries and binary search for 2D data |
| `src/plottables/plottable-colormap.h/.cpp` | QCPColorMap plottable; the resample transform and output size selection |
| `src/painting/colormap-renderer.h/.cpp` | Colorization and image management, shared with QCPHistogram2D |
| `src/datasource/datasource-2d.h` | QCPDataSource2D interface |
| `src/datasource/soa-datasource-2d.h` | QCPSoADataSource2D template |
| `src/datasource/async-pipeline.h` | QCPColormapPipeline type alias |
