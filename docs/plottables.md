# Other plottables

Not all data is a line over time. This page covers the other plottables:
parametric curves, bars, financial charts, error bars, box plots, histograms, waterfalls and interval timelines.
Each one is made with a shortcut on an axis rect, such as `bar()`, or with `add<T>()`, on a key axis and a value axis. The plot owns it from then on; you keep its handle.
Colormaps and 2D histograms have their own page: {doc}`colormaps`.

## Parametric curves: QCPCurve

A graph needs one value per key. A curve does not: it joins points in the order of a third parameter, `t`.
Use it for trajectories, closed shapes, or any `y` that is not a function of `x`.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_curve]
:end-before: // [/plottables_curve]
:language: cpp
:dedent:
```

![A Lissajous figure](images/plottables-curve.png)

- `setData(t, keys, values)` copies the three vectors. Points are sorted by `t`, unless you pass `alreadySorted = true`.
- `setData(keys, values)` uses the index as `t`: points are joined in the order you give them.
- `addData()` adds points, with or without `t`.
- The line style is `lsLine` or `lsNone`. Scatter styles and `setScatterSkip()` work as on a graph.

A point with NaN as both key and value breaks the curve in two.
Reference: <a href="api/classQCPCurve.html">QCPCurve</a>.

## Bar charts: QCPBars

`QCPBars` draws one bar per key, from a base value (0 by default) up to the value.
`setData(keys, values)` copies the data. The pen draws the outline, the brush fills the bar.

The width is a `QCP::Length` passed to `setWidth()`:

- a plain number is in key units (the default: 0.75). The bars grow as you zoom in.
- a `QCP::PixelLength` is in pixels (`8_px`).
- a `QCP::RatioLength` is a fraction of the axis rect width.

### Side by side

Several bar series on the same keys would cover each other.
A `QCPBarsGroup` places them side by side. Add each series with `setBarsGroup(group)` or `group->append(bars)`.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_bars_grouped]
:end-before: // [/plottables_bars_grouped]
:language: cpp
:dedent:
```

![Three bar series side by side, with day names on the axis](images/plottables-bars-grouped.png)

`setSpacing()` sets the gap between bars of one key, 4 pixels by default.
`setSpacing()` also takes a `QCP::Length`: plain axis units, `QCP::PixelLength` or `QCP::RatioLength`.
The day names come from a text ticker; {doc}`axes` explains tickers.

### Stacked

`upper->moveAbove(lower)` puts each bar of `upper` on top of the bar of `lower` at the same key.
Chain it to stack as many series as you need.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_bars_stacked]
:end-before: // [/plottables_bars_stacked]
:language: cpp
:dedent:
```

![Three bar series stacked](images/plottables-bars-stacked.png)

- Stacked series must have the same keys and be on the same axes.
- Positive values stack upwards, negative values downwards, each from the base value.
- `setStackingGap()` leaves a gap between stacked bars, `1_px` by default; it takes a `QCP::PixelLength`.
- `moveAbove(nullptr)` takes a series out of its stack.

Reference: <a href="api/classQCPBars.html">QCPBars</a>, <a href="api/classQCPBarsGroup.html">QCPBarsGroup</a>.

## Financial charts: QCPFinancial

`QCPFinancial` draws open, high, low and close values per key. It has two looks:

- `csCandlestick`, the default: a box from open to close, with a line from low to high.
- `csOhlc`: a vertical line from low to high, with a tick to the left for the open and to the right for the close.

You can give the four values directly, with `setData(keys, open, high, low, close)`.
Or you can bin a plain time series into one row per interval yourself (the snippet below shows a short loop) and pass the rows to `setData()`.
Each bin's key is its centre.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_financial]
:end-before: // [/plottables_financial]
:language: cpp
:dedent:
```

![Thirty days of candles from an hourly random walk](images/plottables-financial.png)

- A rising bin uses the positive pen and brush, a falling one the negative ones: green and red by default.
- `setTwoColored(false)` uses the plottable's own pen and brush for both.
- `setPenPositive()`, `setBrushPositive()`, `setPenNegative()` and `setBrushNegative()` change the colours.
- Width works as for bars: a number in key units, a `QCP::PixelLength` or a `QCP::RatioLength`. The default width is 0.5 key units.

Reference: <a href="api/classQCPFinancial.html">QCPFinancial</a>.

## Error bars: QCPErrorBars

`QCPErrorBars` does not have keys or values of its own.
It borrows them from another plottable, set with `setDataPlottable()`.
That can be any plottable with one-dimensional data: `QCPGraph`, `QCPCurve`, `QCPBars`...
Both must be in the same plot: when either one is taken out with `take()`, the error bars drop it and draw nothing until `setDataPlottable()` names another.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_error_bars]
:end-before: // [/plottables_error_bars]
:language: cpp
:dedent:
```

![Measurements with error bars that grow with x](images/plottables-error-bars.png)

- Error `i` belongs to data point `i` of the data plottable. For a `QCPGraph`, that is the order after sorting by key.
- `setData(error)` gives a symmetric error. `setData(errorMinus, errorPlus)` gives one below and one above.
- `setErrorType(etValueError)`, the default, draws errors along the value axis. `etKeyError` draws them along the key axis. For both, use two `QCPErrorBars`.
- `addData()` appends errors, for the points that were appended. `removeFirst(n)` drops the errors of the first `n` points, when a rolling window dropped the points.
- `viewData(errorMinus, errorPlus, keeper)` reads your own arrays without a copy.
- `setWhiskerWidth()` sets the width of the end caps as a `QCP::PixelLength`, `9_px` by default.
- `setSymbolGap()` leaves a gap around the data point as a `QCP::PixelLength`, `10_px` by default, so the bar does not cross the marker.
- `rescaleAxes()` takes the error bars into account.

A `QCPGraph` draws its own error bars from two bound columns, and turns them into a band when the points are dense. See {doc}`graphs`.

Reference: <a href="api/classQCPErrorBars.html">QCPErrorBars</a>.

## Box plots: QCPStatisticalBox

Each `QCPStatisticalBox` data point is a box: a key, the minimum, the lower quartile, the median, the upper quartile and the maximum.
Outliers are an optional list of values drawn as markers.
You compute these numbers yourself; the plottable only draws them.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_statistical_box]
:end-before: // [/plottables_statistical_box]
:language: cpp
:dedent:
```

![Three boxes, two with outliers](images/plottables-statistical-box.png)

- `addData(QCPStatisticalBoxData { .key = key, .minimum = min, .lowerQuartile = q1, .median = median, .upperQuartile = q3, .maximum = max }, outliers)` adds one box. The outliers are optional.
- `setData()` takes six vectors, for boxes without outliers.
- `rect->boxplot(keys, samplesPerKey, { .notch = true })` computes the boxes from samples. The notch is the 95 % confidence interval of the median, as in matplotlib: when the notches of two boxes do not overlap, their medians differ. `setNotches(keys, halfHeights)` sets your own.
- `setWidth()` sets the box width in key units, 0.5 by default. `setWhiskerWidth()` sets the end caps in key units, 0.2 by default.
- `setMedianPen()`, `setWhiskerPen()` and `setWhiskerBarPen()` style the median, the whisker lines and the end caps.
- `setOutlierStyle()` takes a scatter style. The default is a blue circle.

Reference: <a href="api/classQCPStatisticalBox.html">QCPStatisticalBox</a>.

## Histograms: QCPHistogram

`QCPHistogram` counts values into bins and draws one bar per bin.
`setData(values)` counts one list of values.
`setData(columns)` takes several: each column gets its own histogram, and all columns share the same bins.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_histogram]
:end-before: // [/plottables_histogram]
:language: cpp
:dedent:
```

![Two distributions drawn as steps, on shared bins](images/plottables-histogram.png)

The bins lie along the key axis, and the bar heights along the value axis.

- `setBins()` sets the number of bins, 64 by default.
- By default the bins cover the data, from its smallest to its largest value. They are fixed on the first data. Later data can only widen them, never shrink them, so the bars do not jump around as data streams in. `resetEdges()` forgets them, and the next data sets them again.
- `setFixedRange(range)` gives the bins a fixed range instead. Values outside it are not counted. `setFixedRange(std::nullopt)` goes back to automatic bins.
- NaN and infinite values are skipped.
- `addData()` counts more values. `removeFirst(n)` forgets the oldest `n` of each column.
- `viewData(values, keeper)` counts your own array without a copy. `setDataSource()` takes the same kind of source a `QCPGraph` uses (see {doc}`graphs`); its keys are not used.
- `histogramReady` is emitted after every new result, and `dataCommitted` once the bars show all the values given so far. Calls in quick succession share one.
- Every change counts all the values again, on a worker thread. Send streamed values in blocks rather than one by one.

`setNormalization()` says what a bar's height means:

- `HistogramNormalization::Count`, the default: the number of values in the bin.
- `Probability`: that number divided by the number of values counted in the column. The bars of a column sum to one.
- `Density`: the probability divided by the bin width. The area of a column is one, so columns with different numbers of values compare well.

`setStyle()` picks the look:

- `Style::Bars`, the default: filled bars with a darker outline. Columns are drawn over each other, so give them see-through colours when there are several.
- `Style::Step`: only the outline of the bars. With several columns, a light fill tells them apart.

`setColumnColors()` gives one colour per column. Columns beyond the list take the default plottable colours.

### Log bins

The bins follow the scale of the key axis.
On a logarithmic key axis they are evenly spaced in log, and values at or below zero are skipped.
When the scale type changes, the histogram forgets its bins and bins again.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_histogram_log]
:end-before: // [/plottables_histogram_log]
:language: cpp
:dedent:
```

![A log-normal distribution on log bins](images/plottables-histogram-log.png)

A fixed range on a log axis must be positive; otherwise it is ignored with a warning.

### Data you binned yourself

`setBinned(edges, heights)` draws bins you computed yourself, without any binning.
It takes the bin edges, in increasing order, and one list of heights per column.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_histogram_binned]
:end-before: // [/plottables_histogram_binned]
:language: cpp
:dedent:
```

- The bins may have different widths.
- Every column needs exactly one height fewer than there are edges. If one does not, the call is ignored with a warning.
- `setBinned()` replaces the data source, and the normalization does not apply to these heights.

Binning runs on a worker thread, like the resampling of the zero-copy plottables ({doc}`performance`).
Right after `setData()` there are no bars yet. The axes fit them when they arrive.
`histogram()` returns the bins and heights on screen, or an empty handle before the first result.
A histogram cannot be selected with the mouse yet.

Reference: <a href="api/classQCPHistogram.html">QCPHistogram</a>.

## Waterfalls: QCPWaterfallGraph

A waterfall stacks many traces on top of each other, each one shifted up by a fixed step.
It is a `QCPGraph` (see {doc}`graphs`): one key array, one column per trace.
The shift and the scaling are applied when the traces are drawn. Your data is not changed.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_waterfall]
:end-before: // [/plottables_waterfall]
:language: cpp
:dedent:
```

![Ten spectra stacked, with a drifting peak](images/plottables-waterfall.png)

Trace `k` is drawn at `offset(k) + value × norm(k) × gain`.

- **Offset.** With `OffsetMode::Uniform`, the default, trace `k` sits at `k × uniformSpacing`. `setUniformSpacing()` sets the step, 1 by default. With `setOffsetMode(OffsetMode::Custom)` and `setOffsets()`, you give one offset per trace. A trace with no entry falls back to the uniform step.
- **Normalisation.** By default every trace is divided by its largest absolute value, so it spans -1 to 1. `setNormalize(false)` keeps the raw values.
- **Gain.** `setGain()` multiplies every trace after normalisation, 1 by default.

The normalisation is computed once, when the data is set.
If you change the data in place, call `invalidateNormalization()`.
The value range used by `rescaleAxes()` covers all offsets plus the gain, so every trace is in view.

Reference: <a href="api/classQCPWaterfallGraph.html">QCPWaterfallGraph</a>.

## Interval timelines: QCPIntervals

`QCPIntervals` draws intervals of time as bars, on named lanes.
Use it for events, operating modes, data availability, or anything with a start and a stop.
Each interval has a lane, a category that sets its colour, an id, and an optional label.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_intervals]
:end-before: // [/plottables_intervals]
:language: cpp
:dedent:
```

![Three lanes of intervals, coloured by category](images/plottables-intervals.png)

### Lanes

Lanes belong to a `QCPLaneLayout`, not to the plottable.
Several `QCPIntervals` of one axis rect can share the same layout, and so the same lanes.
The layout is a `QObject`: give it a parent, here the plot, so it lives as long as the plottables.

- `laneIndex(name)` returns the index of a lane, and creates it if it is new. `laneIndices()` does the same for a list.
- The index is what the `lane` column holds. It never changes, even when lanes are reordered.
- `setDisplayOrder(names)` sets the order from top to bottom. A lane left out of the list is hidden. Each name appears once.
- `renameLane(from, to)` renames a lane and keeps its index.

`setPlacement()` says how lanes use the axis rect:

- `Placement::Strip`, the default: each lane is `laneHeight()` pixels thick, 14 by default, stacked from the top. The lane names are drawn at the start of the axis, over the bars.
- `Placement::Lanes`: the lanes share the full extent of the axis rect. The names are not drawn: label the value axis yourself, for example with a text ticker at `laneCentreRow(lane)`.

Lanes are placed in pixels. The value axis does not move them, so you can hide it.

With a vertical key axis the timeline turns with it: bars run up along the key axis and lanes stand side by side on the value axis. Drawing, labels, lane names, clicks, drags and the arrow keys follow: Up/Down move the keys, Left/Right change lanes. Put the plottable on a y/x pair with `rect->add<QCPIntervals>(rect->yAxis(), rect->xAxis(), lanes)`, or call `setKeyAxis()` and `setValueAxis()` on it.

### Data

`setData()` takes a `qcp::intervals::Columns`, moved in. It holds one entry per interval in each column:

- `start` and `stop`, in key units. `stop` must not be before `start`, and neither can be NaN.
- `lane`, a lane index from the layout.
- `category`, an integer from 0 up that picks the colour.
- `ids`, your own unique identifiers, optional: empty numbers the rows, 0 to n - 1 in `setData()` and on from
  the greatest id in the timeline in `addData()` (from 0 when there is no row or every id is negative). The
  plottable keeps its ids. Selection and edits report them; a repeated id is invalid.
- `labels`, optional: empty, or one string per interval. A label is drawn inside its bar when it fits.

All the columns other than `labels` and `ids` must have the same length; `labels` and `ids` can be left empty.
If the data breaks a rule, `setData()` throws `std::invalid_argument`. Numbering past the greatest `qint64`
is a misuse report. Create the lanes before you call `setData()`: an interval on a lane the layout does not
know is not drawn until that lane is added.

`addData()` appends rows with the same columns and rules, and throws `std::invalid_argument` without changing
anything when the new rows break a rule, including an id repeated in the batch. An id already in the timeline
is reported as misuse and leaves the rows as they were. A row belongs to a key range by its start: `removeDataBefore(key)` drops rows whose start is below `key`, `removeDataAfter(key)` those above it, and `removeData(from, to)` those whose start lies in `[from, to]` (both bounds included). `clearData()` drops every row. Selection and a running drag follow the rows by their id through every data call; when a removal takes a row a drag moves, the drag ends without emitting `intervalsEdited`. The feed has the same calls.

### Colours, stacking and style

- `setCategoryColors()` gives one colour per category. Categories beyond the list get an automatic colour.
- `setCategoryNames()` names the categories. The legend shows one entry per category in use.
- `setStackMode(StackMode::Time)` moves overlapping intervals of a lane to extra rows, so none is hidden. The lane grows to fit.
- `setStackMode(StackMode::Category)` gives each category its own row in every lane. `setCategoryOrder()` sets the row order.
- `setStackMode(StackMode::None)`, the default, draws overlapping intervals over each other.
- `setStyle(Style::Wave)` gives a logic-analyser look: angled ends, an idle line through each lane, and every other lane shaded.

### Selection and editing

With `QCP::iSelectPlottables` on, intervals can be selected with the mouse. `selectedIds()` returns their ids.
`setEditable(true)` lets the user move and resize them, and the cursor shows which a press would do. `setEditModes()` also allows changing lane, creating and deleting.
The plottable never changes its own data. It emits `intervalsEdited`, `intervalCreated` and `deleteRequested`, and your code calls `setData()` with the result.
`setSnap()` snaps dragged edges to a step, to other intervals' edges, or to a list of times.
`setForbidOverlap(true)` stops an edit at the neighbouring interval.
{doc}`interactions` covers mouse handling in general.

Reference: <a href="api/classQCPIntervals.html">QCPIntervals</a>, <a href="api/classQCPLaneLayout.html">QCPLaneLayout</a>.

## Stacked areas: QCPStackedAreas

`QCPStackedAreas` fills one area per column, stacked on a shared baseline.
It is one row source with N value columns: one legend row and one cycle colour per column.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_stacked_areas]
:end-before: // [/plottables_stacked_areas]
:language: cpp
:dedent:
```

![Three shares stacked to one hundred percent](images/plottables-stacked-areas.png)

- `setBaseline(QCPStackedAreas::Baseline::Zero)` stacks positive values up and negative values down from zero.
- `setBaseline(QCPStackedAreas::Baseline::Centered)` centres each key's stack on zero.
- A NaN value counts as nothing: it adds no height and leaves the stack where it was.
- `setData()` and `addData()` take `keys` and a list of columns; `removeDataBefore()`, `removeDataAfter()` and `removeData()` drop rows.
- `columnValueRange()` and `valueAt()` report a column's own values, not the running sums.
- Each column records one `fillBetween()` per run of equal look (column and selection), not one polygon per segment; dense data (more rows than pixel columns) is reduced to one lowest-low/highest-high band per pixel column.
- `setPen()` draws the upper edge of each area; its default pen is `NoPen`.
- The rows are the keys: clicks and rectangle selections pick a key row.
- Legend rows follow the columns in every legend that shows them, not only the plot's default legend.

Reference: <a href="api/classQCPStackedAreas.html">QCPStackedAreas</a>.

## Event ticks: QCPEvents

`QCPEvents` draws one short tick per event: each row of times sits on a line offset, and a tick runs
`length` value units up from that line.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_events]
:end-before: // [/plottables_events]
:language: cpp
:dedent:
```

![Three lines of event ticks](images/plottables-events.png)

- `rect->events(timesPerRow, { .offsets = { 0, 1, 2 }, .length = 0.8 })` takes one array of times per line; an empty `offsets` puts the lines at 0, 1, 2...
- Rows are `(key, line)`: `setData(keys, lines)` or the row type `QCPEventsData`.
- More than one event in a pixel column of the same line draws one tick, so a million events cost what the width of the plot costs.
- Selected events are drawn with the selection decorator pen, over the unselected ticks, with their own pixel bins.
- The pixel bins need the frame's key window: a zoom records again, a pan keeps the recording.
- Clicks and rectangle selections pick the event row.

Reference: <a href="api/classQCPEvents.html">QCPEvents</a>.

## Bubbles: QCPBubbles

`QCPBubbles` draws one disc per row, with an area that grows with its size and an optional colour
from the rect's colour scale.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_bubbles]
:end-before: // [/plottables_bubbles]
:language: cpp
:dedent:
```

![Bubbles of several sizes coloured by value](images/plottables-bubbles.png)

- `rect->bubbles(x, y, sizes, { .values = colours, .diameters = { 4_px, 40_px }, .gradient = QCPColorGradient::gpViridis })` takes one key, value, size and optional colour value per disc.
- The disc's area is linear in its size between the smallest and largest sizes of the data; `setSizeRange()` fixes the ends and `setDiameters()` sets the smallest and largest diameter.
- Discs are in pixels, so they stay round on a log axis and on a polar area; `area->bubbles()` works the same.
- Large discs draw first, so small ones stay visible and clickable.
- `legend->addSizes(bubbles, { 10, 50, 100 })` adds size rows drawn from the same mapping in any legend that shows the bubbles; they follow `setSizeRange()`, `setDiameters()`, the pen and the rows.

Reference: <a href="api/classQCPBubbles.html">QCPBubbles</a>.

## Polar bars: QCPPolarBars

`QCPPolarBars` draws one wedge per row in a polar area, between its base and its radius across an
angular width.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_polar_bars]
:end-before: // [/plottables_polar_bars]
:language: cpp
:dedent:
```

![Eighteen polar bars around a disc](images/plottables-polar-bars.png)

- `area->bar(angles, radii, { .width = 0.3, .base = 0 })` makes one bar per angle and radius; the width is in angular axis units.
- Rows hold `(angle, radius, width, base)`; `setData()` and `addData()` take the four columns or `QCPPolarBarsData` rows.
- The arcs are polygons in data coordinates with a point at least every two degrees, so a pan or a rotation keeps the recording.
- A width covering the whole turn draws a ring outlined by its two circles with no radial seam; a radius below the base draws inward, and a bar outside the radial range is clipped at the disc.
- Clicks and rectangle selections pick the row whose wedge is hit.

Reference: <a href="api/classQCPPolarBars.html">QCPPolarBars</a>.

### Pie charts

`area->pie(values)` gives each value its share of the turn.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_pie]
:end-before: // [/plottables_pie]
:language: cpp
:dedent:
```

![A pie of four shares, one moved outward](images/plottables-pie.png)

- It returns one `QCPPolarBars` for each value, so each wedge has its own brush, name and legend row.
- The first wedge begins where the angular axis does, and the others follow in its direction. `area->angularAxis()->setAngle()` turns the pie.
- `.explode` moves wedges outward, in radii. `.hole = 0.6` makes a ring. `.shares = true` writes the percentages.
- The call hides the axes and the grid of the area.

## Polar colour maps: QCPPolarColorMap

`QCPPolarColorMap` colours a polar disc from a grid of angles and radii, one colour per cell, with
the polar area's colour bar beside it.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_polar_colormap]
:end-before: // [/plottables_polar_colormap]
:language: cpp
:dedent:
```

![A colour-mapped disc with a colour bar on the right](images/plottables-polar-colormap.png)

- `area->colorMap(angles, radii, z, { .gradient = QCPColorGradient::gpViridis })` takes one value per angle and radius cell; `z` is flattened angle by angle or passed as a 2-D array. Unsorted or descending angles and radii are sorted by the shortcut; a source given directly, like `QCPColorMap`'s, has finite ascending angle columns and radius rows.
- Each device pixel of the disc's box looks up its cell through the inverse polar transform; a source with one radius list per angle (`yIs2D`) uses each angle's own radii, and on a log radial axis cell borders sit halfway in log space as for `QCPColorMap`. NaN cells and pixels outside the disc are transparent, and clicks hit only drawn cells inside the disc.
- Angles wrap: a cell centred on the seam is whole, and a grid covering the full turn has no gap between its last and first angle; the angles may start anywhere.
- The polar area owns the colour scale in its right margin, exactly as an axis rect does: maps join it on arrival, `rescaleDataRange()` fits every user, and `setColorScale(nullptr)` hides it when unused.
- Screen images are built on the pipeline off the GUI thread at the buffer's device pixel ratio; exports build their own at the export scale.

Reference: <a href="api/classQCPPolarColorMap.html">QCPPolarColorMap</a>.

## Hexagonal bins: QCPHexbin

`QCPHexbin` bins scattered `(x, y)` samples into hexagons and colours each bin by its count, or by
the mean of an optional third column.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_hexbin]
:end-before: // [/plottables_hexbin]
:language: cpp
:dedent:
```

![Two clusters of points binned into coloured hexagons](images/plottables-hexbin.png)

- `rect->hexbin(x, y, { .columns = 40, .minimumCount = 1 })` makes the bins; `columns` hexagons span the key extent of the data, regular once the axes show all the data, then fixed in data coordinates.
- `values` colours each bin by the mean of a third column instead of its count. `.reduce = QCP::Reduce::Maximum` takes another number than the mean: `Sum`, `Minimum`, `Maximum`, `Median` or `Count`.
- Hexagons are regular once the axes show all the data, then fixed in data coordinates; on a log axis they are regular in the axis' own space.
- Bins are computed on the pipeline, so a million points cost no GUI thread time; the result is exposed by `pipeline()`.
- A bin with a count below `minimumCount` is not drawn; colours follow the rect's colour scale.
- Each hexagon is recorded as a data-space polygon, grouped by the gradient colours it uses.

Reference: <a href="api/classQCPHexbin.html">QCPHexbin</a>.

## Violins: QCPViolin

`QCPViolin` draws one Gaussian kernel density per key as a mirrored filled body.
Each row keeps its finite samples; the summary and the density are computed from them once, binned
into at least 1024 bins before the Gaussian convolution, and a row without samples draws nothing.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_violins]
:end-before: // [/plottables_violins]
:language: cpp
:dedent:
```

![Three violins of different spreads](images/plottables-violins.png)

- `rect->violin(keys, samplesPerKey, { .width = 0.8, .bandwidth = {}, .median = true, .quartiles = true })` takes one list of samples per key; a key with no finite sample gets no violin.
- The density is sampled at 128 points between the smallest and largest finite sample of each key.
- The bandwidth follows Scott's rule, `sigma * n^(-1/5)` with the `n - 1` sample variance, unless `setBandwidth()` fixes it.
- Duplicate keys keep their own rows and densities; a row from the row API without samples draws no distribution.
- `setMedian(false)` and `setQuartiles(false)` hide the marks inside the bodies. `setMean(true)` marks the mean, and `setExtrema(true)` the smallest and the largest sample.
- A key may be a category name, added to the category axis when unknown; clicks and rectangle selections pick the key row.

Reference: <a href="api/classQCPViolin.html">QCPViolin</a>.

## Density of points: kde()

`rect->kde(x, y)` shows how densely scattered points lie. It puts a Gaussian on each point, adds them up, and draws the contours of the sum.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_kde]
:end-before: // [/plottables_kde]
:language: cpp
:dedent:
```

![Filled contours of the density of two clusters of points](images/plottables-kde.png)

- The result is a `QCPColorMap`: see {doc}`colormaps` for its levels, colours and labels. `.filled = false` draws lines only.
- The density is that of scipy's `gaussian_kde`. The Gaussians have the shape of the whole cloud, times `n^(-1/6)` (Scott's rule) or the `.bandwidth` you give. Two clusters far apart look smoother than they are: give a smaller bandwidth.
- `.cells` is the number of places each way where the density is computed, 128 at first.
- It is computed in the call: a few milliseconds for 100,000 points, up to a tenth of a second when x and y are nearly proportional.

## Vector fields: QCPVectorField

`QCPVectorField` draws one arrow per row at `(key, value)` for the vector `(u, v)`.
Both components share one pixel scale, so the angle of an arrow on screen is the angle of `(u, v)`.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_quiver]
:end-before: // [/plottables_quiver]
:language: cpp
:dedent:
```

![A rotating vector field of coloured arrows](images/plottables-quiver.png)

- `rect->quiver(x, y, u, v, { .unitsPerPixel = 0.1, .pivot = QCPVectorField::Pivot::Middle })` takes one key, value, u and v per arrow.
- With no `unitsPerPixel`, the longest arrow is as long as the mean on-screen distance between the points, `sqrt(area of their box in pixels / number of points)`, each side using its own axis scale.
- `u` follows the key axis and `v` the value axis on screen, including a vertical key axis and reversed axes.
- `pivot` places the data point at the arrow's tail, middle or tip.
- A zero vector draws a dot; a NaN in `u` or `v` draws nothing.
- `colorByLength = true` colours the arrows from their length through the rect's colour scale; `gradient` sets its colours.
- `setKeyArrow(length, text)` draws the key arrow of that length at the plot's scale as the legend icon and shows `text` in its row without changing the plottable's name. The arrow has its true length: take one that fits the icon, or make that wider with `legend->setIconSize()`.

### Wind barbs

`rect->barbs(x, y, u, v)` draws the wind as on a weather map. The staff points to where the wind comes from, and its marks add up to the speed: 50 for a triangle, 10 for a line, 5 for half a line.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_barbs]
:end-before: // [/plottables_barbs]
:language: cpp
:dedent:
```

![Wind barbs around a low, faster near its centre](images/plottables-barbs.png)

- All staffs have one length, `.length = 30_px` by default. The head of the staff is at the data point; `.pivot` changes that.
- The speed is rounded to the next 5. Up to 2.5 the wind is calm, and a circle stands there.
- It is a `QCPVectorField` with `setShape(QCPVectorField::Shape::Barb)`, so `colorByLength` and the rest work too.

Reference: <a href="api/classQCPVectorField.html">QCPVectorField</a>.

## Streamlines: QCPStreamlines

`QCPStreamlines` integrates the field `(u, v)` on the grid `x × y` and draws lines through it,
with an arrow head in the middle of each.
It takes its field as two 2-D sources, the source type of a colour map, one for `u` and one for `v`.

```{literalinclude} snippets/plottables.cpp
:start-after: // [plottables_streamlines]
:end-before: // [/plottables_streamlines]
:language: cpp
:dedent:
```

![Streamlines turning around a vortex](images/plottables-streamlines.png)

- `rect->streamlines(x, y, u, v, { .density = 1.5 })` takes the grid axes and flat x-major fields: `u[i * y.size() + j]` at `x[i], y[j]`.
- The field is sampled bilinearly; lines are integrated with RK4 in the normalised grid box, each axis scaled by its own span, at a fixed step of a fifth of the line spacing.
- `density` sets the spacing: about 30 lines side by side per unit of density, at most 10. A new line starts one spacing beside another and is followed both ways.
- A line stops half a spacing from another line or from itself, at the grid edge, and at a NaN cell. An orbit closes.
- The arrow head in the middle is drawn with pixel offsets, so asymmetric axes and zoom keep it unskewed and the same size.
- Grids with y per column, fewer than two rows or columns, mismatched sizes or a zero span are refused by `setDataSource()` with a misuse message; descending x or y grids are accepted.
- The cost depends on the density, not on the grid size: the grid is only sampled, never walked.
- A worker computes the lines in data coordinates after a change, so a dense field does not block the window. The old lines
  stay until the new ones are there. A pan and a zoom reuse them; a zoom turns the arrow heads.
- `lines()` and an export give the lines of the last change at once: they compute them when the worker is not done.

Reference: <a href="api/classQCPStreamlines.html">QCPStreamlines</a>.

## Data calls they share

`QCPBars`, `QCPCurve`, `QCPFinancial`, `QCPStatisticalBox` and `QCPPolarGraph` keep rows sorted by one key.
Rows with the same key stay in the order they came.
A key that is not finite is a misuse: the call reports it and changes nothing.

- `setData()` and `addData()` take one array per member of the row, or a list of rows (`QCPBarsData`, `QCPCurveData`...).
- `removeDataBefore(key)`, `removeDataAfter(key)` and `removeData(from, to)` drop rows.
- `at(i)` is one row and `rows()` all of them, as a range you can loop over. It stays what it was when the plottable gets other data.
- `viewData(keys, values, keeper)` shows your own arrays without a copy. They must be sorted, and stay still while they are shown.
- `setDataSource(source)` shows a source that several plottables may share. Rows that are viewed or shared can be replaced, not edited.
- `feed()` gives what a worker thread sends data through, with the same calls. `QCPErrorBars`, `QCPHistogram` and `QCPIntervals` have one too. {doc}`graphs` explains feeds.
