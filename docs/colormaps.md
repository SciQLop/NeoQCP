# Colormaps

A colormap shows a value z over a 2D grid of (x, y), one colour per cell.
NeoQCP has two plottables for this.
<a href="api/classQCPColorMap.html">QCPColorMap</a> shows the z you give it: three arrays, or a regular grid you fill cell by cell.
<a href="api/classQCPHistogram2D.html">QCPHistogram2D</a> counts scattered (x, y) points into bins and shows the counts.

Both map z to a colour through a <a href="api/classQCPColorGradient.html">QCPColorGradient</a>, over a *data range*.
A <a href="api/classQCPColorScale.html">QCPColorScale</a> shows that mapping next to the plot.

## From arrays

`QCPColorMap` reads three arrays: x, y and z.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_arrays]
:end-before: // [/colormaps_arrays]
:language: cpp
:dedent:
```

![A spectrogram with a data gap](images/colormaps-arrays.png)

The data layout is:

- `x` has one value per column, or one value per cell edge (`nx + 1` values, for uneven cells). It must be sorted.
- `y` has either one value per row, one value per cell edge (`ny + 1` values), or one value per cell for channels that drift from column to column (`y[i * ny + j]`, column after column like `z`).
- `z` has `nx * ny` values, column after column: `z[i * ny + j]` is column `i`, row `j`.
- Shapes that do not fit are rejected with a warning. The map then stays empty. One centre along an axis is accepted and installed, with a warning: it has no cell width, so give its edges (`nx + 1` numbers for `nx` cells) to draw it. When `x` and `y` have the same length `k` and `z` has `k * (k - 1)` values, either axis could be the cell edges: pass the 2-D array form in Python, or the columns form in C++, to say which, or the map is refused with a message naming both.

There are two ways to hand the arrays over:

- `setData(x, y, z)` takes ownership. Move your containers in and nothing is copied; pass them as plain variables and they are copied once. Any random-access container of numbers works, in its own numeric type: `std::vector<float>`, `QVector<double>`, `std::vector<int16_t>`...
- `viewData(x, nx, y, ny, z, nz, keeper)`, or the `std::span` overload, only keeps pointers to your buffers and holds the keeper you pass. Pass the owner as the keeper, or `qcp::unowned` for a buffer that outlives the source. Your buffers must not move. To show new values without a copy, fill another buffer and call `viewData()` on it. The old source keeps its buffer alive while it reads it.

The map never draws your arrays directly.
A worker thread resamples the visible part to the size of the plot, at one to four cells per pixel, and the map draws that.
A cell that is smaller than a pixel is averaged with its neighbours.
After a pan or a zoom it resamples again, in the background. Fast pans only resample the last position.
{doc}`performance` explains the pipeline.

A worker thread of your own can send the arrays through `map->feed()`, as for a graph: {doc}`graphs` explains feeds.

## Cell by cell

`data()` gives a <a href="api/classQCPColorMapData.html">QCPColorMapData</a>, a regular grid of cells to fill one by one.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_cells]
:end-before: // [/colormaps_cells]
:language: cpp
:dedent:
```

![A colormap with a colour scale](images/colormaps-cells.png)

- `setSize(QCP::GridSize { keySize, valueSize })` sets the number of cells. It resets every cell to zero.
- `setRange(QCP::Extent { keyRange, valueRange })` places the grid. The first cell is *centred* on the lower bound and the last cell on the upper bound.
- `setCell(QCP::CellIndex { keyIndex, valueIndex }, z)` writes one cell by index. `setData(QCP::Data { key, value }, z)` writes the cell that contains a coordinate. Prefer `setCell`: it skips the coordinate conversion.
- `setAlpha(QCP::CellIndex { keyIndex, valueIndex }, alpha)` makes one cell see-through, from 255 (opaque) to 0.
- `cellToCoord(QCP::CellIndex)` returns a `QCP::Data`, and `coordToCell(QCP::Data)` returns a `QCP::CellIndex`.
- Cell (0, 0) is at the bottom left, unless an axis is reversed.

A new map has no cells, and draws nothing.
Edits show at the next replot, all at once: a loop over a million cells costs one update of the picture.

A map shows one kind of data at a time. `setData(x, y, z)` replaces the cells and leaves the grid empty. A new size for the grid replaces the arrays.

You can also fill a `QCPColorMapData` of your own and hand it over: `map->setData(cells)`, or `map->feed().setData(cells)` from a worker thread.
Neither copies a number: the map and your grid share the cells until one of the two is edited.

## The outer cells

Every cell is drawn whole, up to halfway to its neighbours. An outer cell reaches as far on its outer side.
So the picture goes half a cell beyond the outer centres. `setTightBoundary(true)` ends it at the centres instead.

The axes fit the centres. Zoom out a little to see the outer cells whole.

A single column or row of cells fills the range you set for it. Arrays with one column or one row draw with the cell edges (two values for one cell); a lone centre is accepted and installed with a warning naming the edges, because it has no width to draw with.

## Gaps stay blank

Between 40 s and 60 s in the first example, nothing was recorded. The map leaves that interval blank instead of stretching the neighbouring columns over it.

A column is cut from its neighbour when the step between them is larger than `gapThreshold` times the smaller of the steps next to it.
On a log or symlog key axis the step also has to be that much larger on the axis, so columns spaced evenly on it are not cut.
The default threshold is 1.5. `setGapThreshold()` changes it, and `setGapThreshold(0)` turns detection off.
Next to a gap, a column reaches as far as it does on its other side.

Blank cells are transparent: the axis rect background shows through.
This also covers NaN values in z, and pixels no column reaches.

## Logarithmic axes and colours

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_log]
:end-before: // [/colormaps_log]
:language: cpp
:dedent:
```

![A log-y, log-z spectrogram](images/colormaps-log.png)

- On a logarithmic or symlog **x** or **y** axis, each cell sits at its own coordinate and reaches halfway to its neighbours as the axis shows it. A row or a column centred at or below zero is not drawn on a logarithmic axis with a positive range.
- For a logarithmic **z**, pass `QCPScale::log()` to `setDataScale()` on the map or on its colour scale. Cells that fall in one pixel are then averaged in log space (a geometric mean), so a few large values do not swamp the rest. Values at or below zero are left out of that mean. A negative data range is drawn geometrically too, with its two ends at the first and last colour; a range that crosses zero stays linear.
- For a symlog **z**, pass `QCPScale::symlog(threshold)`. Each value is colourised where the scale puts it, so a range that straddles zero keeps its two signs apart and the linear band readable. The colour bar takes the same data scale.

Also give each log axis a `QCPAxisTickerLog`. Changing the scale does not change the ticker.
{doc}`axes` has the details.

## The range of the colours

`rescaleDataRange()` fits the data range to the smallest and largest z of all your data, so it works right after `setData()` or `setCell()`, whatever part is on screen.
If every cell has the same value, the range keeps its width and that value comes to its middle.
NaN and infinite values are left out.

## One call: `ax->colorMap`

`QCPAxisRect::colorMap(x, y, z, options)` is `add<QCPColorMap>()` with the styling a caller would
apply right after, the way a one-call `ax->line()` is a graph with its pen. Flat `z` is x-major,
`z[i * ny + j]`, as `setData()` reads it. `x` and `y` need a value each and `z` one value per cell; an axis can also give edge coordinates
(one more value than cells). A grid that does not fit is refused with a warning, and no map is made
rather than an empty one.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_one_call]
:end-before: // [/colormaps_one_call]
:language: cpp
:dedent:
```

The options are named after the setter each one feeds:

- `gradient`: the colour gradient. Viridis when unset.
- `dataScale`: the scale of z. Linear when unset; `QCPScale::log()` or `QCPScale::symlog(t)` for
  the others, on the colours and on the bar.
- `colorBar`: `true` puts the map on the rect's colour bar. `false` leaves it on no colour scale at
  all: no bar, and no room taken by one.
- `dataRange`: the range the bar covers. Unset fits it on the data given, as
  `rescaleDataRange()` does.
- `name`: the name a legend shows.

One column of z per x cell works too: give `z` as a range of ranges, `z[i]` the column at `x[i]`,
each of `y.size()` values (or one fewer when `y` gives cell edges). The columns are flattened x-major
for you. Ragged columns, a column length that matches neither, or a column count that matches neither
`x.size()` nor `x.size() - 1` for `x` edges, are refused with a warning, and no map is made.

The bar belongs to the rect, not to the map: a second `colorMap()` on the same rect re-styles the
same bar, so the first map changes with it. Give the second map a colour scale of its own with
`setColorScale()` when the two need different gradients or ranges.

## Contour lines

`QCPColorMap` can draw contour lines on top of the colours.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_contours]
:end-before: // [/colormaps_contours]
:language: cpp
:dedent:
```

![Contour lines with their levels written on them](images/colormaps-contours.png)

- `setContourLevels()` takes explicit levels. `setAutoContourLevels(n)` spreads `n` levels over the data range instead.
- `rect->colorMap(x, y, z, { .contours = { .levels = { 1, 2 } } })` sets levels in the same call; `.contours = { .levels = n }` asks for `n` automatic levels and `.contours = { .levels = true }` for five.
- `rect->contour(x, y, z, { .levels = { 1, 2 } })` draws the contours on the grid without the colour map's picture or colour bar. `.levels` takes a list, a count or `true`; without it there are five levels. `.pen`, `.styles`, `.labelFormat`, `.labels` and `.name` are the settings below, and `.keyAxis` and `.valueAxis` name other axes. `colorMap()` takes the two axes as well.
- The lines are traced on a worker thread, and the colours show without waiting for them. They go straight through the cell centres and are the lines matplotlib draws: a level passes between the values above it and the others.
- A grid with more cells than pixels is traced on joined cells, and again on finer ones when you zoom in.
- `setContourPen()` sets the colour of the levels without a style. The whole pen counts: colour, width and dashes, on screen and in exports.
- `setContourStyles({ { .level = 0.2, .pen = thick, .label = "threshold" } })` gives a level its own pen and label text; other levels keep the contour pen and the formatted level.
- `setContourLabelFormat({ .format = 'f', .precision = 1 })` sets how levels are written.
- `setContourLabelEnabled(true)` places one label per contour piece where the line is straightest and no other label is near, turned along it and never upside down, with the line cut under the label. A ring too small for its label gets none. Labels are real text in PDF and SVG, and they move with the data during a pan.
- Labels of one level are at least 120 pixels apart, and any two labels at least 30 pixels apart.
- Lines and labels follow log and reversed axes, like the image.

### Filled contours

`rect->contourf(x, y, z)` gives each area between two levels one colour, as matplotlib's `contourf` does.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_contourf]
:end-before: // [/colormaps_contourf]
:language: cpp
:dedent:
```

![Filled contours with a colour bar in steps](images/colormaps-contourf.png)

- Without `.levels` there are about seven areas between round levels that enclose the data. `.levels` takes a list or a count as well.
- An area has the colour of the middle of its two levels. The colours span the lowest to the highest level, unless `.dataRange` says another range.
- Nothing is drawn outside the levels. `.fill = QCP::ContourFill::AndBelow`, `AndAbove` or `Everywhere` fills there too, and the colour bar gets a pointed end.
- The colour bar shows the same steps, with a tick at each level. A ticker you set yourself on its axis stays.
- No lines are drawn without a `.pen`. With one, the lines run exactly along the borders of the areas.
- `setContourFill()` does the same for a colour map or a 2D histogram you already have: the areas then replace its picture.

## Scattered points

A grid is not needed. These three take one `x`, `y` and `z` for each point and join the points to triangles:

- `rect->tripcolor(x, y, z)` gives each triangle the colour of the mean of its three values.
- `rect->tricontour(x, y, z)` draws contour lines.
- `rect->tricontourf(x, y, z)` fills the areas between levels.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_tricontourf]
:end-before: // [/colormaps_tricontourf]
:language: cpp
:dedent:
```

![Filled contours between scattered points, which are drawn as dots](images/colormaps-tricontourf.png)

- All three return a <a href="api/classQCPTriangleMap.html">QCPTriangleMap</a>. They take the options of `colorMap()`, `contour()` and `contourf()`.
- The triangles are the Delaunay ones, as in matplotlib. They are made on a worker thread.
- To use your own, pass the three point indices of each triangle after the options: `tripcolor(x, y, z, { }, { { 0, 1, 2 } })`, or `triangles=` in Python. Such a mesh may have holes. `triangles()` returns the ones in use.
- A triangle with a NaN point or value is left out.
- The colours span the values of the points, so a picture and the contours over it share them.

## 2D histograms

<a href="api/classQCPHistogram2D.html">QCPHistogram2D</a> takes scattered points and shows how many fall in each bin.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_histogram2d]
:end-before: // [/colormaps_histogram2d]
:language: cpp
:dedent:
```

![A 2D histogram of correlated points](images/colormaps-histogram2d.png)

- `setData(keys, values)` takes ownership, `viewData()` only keeps pointers and holds the keeper you pass, as for `QCPColorMap`. Pass the owner as the keeper, or `qcp::unowned` for a buffer that outlives the plot. The points need not be sorted. NaN and infinite points are skipped.
- `setBins(QCP::GridSize { keyBins, valueBins })` sets the number of bins. The default is 100 by 100.
- The bins cover the data, from its smallest to its largest value on each axis.
- On a logarithmic axis the bins are evenly spaced in log, and points at or below zero are skipped. The histogram bins again when you change the axis scale type.
- `setColumnNormalized(true)` divides each column by its total, so every column sums to one.

Binning runs on a worker thread.
Right after `setData()` there are no counts yet, so `rescaleDataRange()` has nothing to read.
That is why the example connects it to the pipeline's `finished` signal.
If you know the range in advance, `setDataRange()` works at any time.
The `finished` signal is delivered by the event loop, so a program that saves a picture without running the loop never sees it. Such a program sets the range itself with `setDataRange()`, or runs the binning in step with itself: `setPipelineScheduler(nullptr)` keeps the transform on the calling thread, so the counts are there when `setData()` returns.

A 2D histogram draws contour lines too, with the same functions as `QCPColorMap`: `setContourLevels()`, `setAutoContourLevels()`, `setContourPen()` and `setContourLabelEnabled()`.
The levels apply to the values shown. With column normalization those are the column fractions, not the counts.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_histogram2d_contours]
:end-before: // [/colormaps_histogram2d_contours]
:language: cpp
:dedent:
```

![A column-normalized 2D histogram with contour lines](images/colormaps-histogram2d-contours.png)

With column normalization, a column without points shows as zero. It does not count for `rescaleDataRange()`.

## Colour scales

Every axis rect owns one <a href="api/classQCPColorScale.html">QCPColorScale</a>, reached with `axisRect()->colorScale()`.
It is shown while something colours through it, in the rect's right margin by default.
To hide the bar, detach what colours through it: `setColorScale(nullptr)` on each map. The rect takes the bar's space back, and shows it again once a map colours through it.
The bar sits 8 px away from the data: `axisRect()->setColorScaleGap(4_px)` closes it up and
`setColorScaleGap(0_px)` puts the bar flush against the axes, the way 2.x drew it.
The rect's margin grows by the gap, so the data area shrinks by as much.
A scale you place in the layout yourself keeps its own geometry.
A line whose colour values no longer match its data colours nothing, so it shows no bar.
A colour map, a 2D histogram or a line with colour values joins its rect's scale on its own.
So all of them on one rect share one gradient and one data range.
Change the gradient of one and every other follows.

To give a plottable its own colours, call `setColorScale(nullptr)` on it.
It then keeps its own gradient and range, and shows no colour bar.
The rect hides its bar once nobody uses it.
The choice sticks, before or after colour values.
New colour values, new data, a move to another axis rect or to another plot never join the rect's scale again.
The gradient example below does this for each stripe.

You can also make a scale yourself, put it in a cell of the plot layout and attach it with `setColorScale()`.
It replaces the rect's scale for that plottable, and stays through the same changes. {doc}`layout` shows it.

Once attached, the map and the scale share three properties: the gradient, the data range and the data scale.
Change one on either side and the other follows.
Several maps can share one scale. They then always use the same colours.

`setColorScale()` first copies the scale's settings into the map.
So attach the scale first, then set the gradient and the range. Or set them on the scale.

- `setLabel()` names the colour bar.
- `axis()` is a normal <a href="api/classQCPAxis.html">QCPAxis</a>: change its ticker, number format and fonts as on any axis.
- `setDataScale()` on the scale also gives that scale to the bar's axis, so the bar's ticks come from the matching ticker: a log data scale brings a `QCPAxisTickerLog`. Changing the data scale therefore resets the bar's ticker; set a custom one after it.
- `setType()` places the bar: `QCPAxis::atRight` (the default), `atLeft`, `atTop` or `atBottom`.
- `setBarWidth()` sets its thickness as a `QCP::PixelLength`.
- `setRangeDrag()` and `setRangeZoom()` let the user drag and zoom the data range with the mouse.

A scale you put in the layout does not line up with the axis rect on its own; the rect's own scale does. Put both in a <a href="api/classQCPAlignmentGroup.html">QCPAlignmentGroup</a> on the top and bottom sides, as {doc}`layout` shows, to line their edges up.

`QCPColorScale::rescaleDataRange()` fits the scale to the visible maps attached to it, and `rescaleDataRange({ .onlyVisible = false })` to all of them.
For a `QCPHistogram2D`, call it once the counts exist (after `finished`, see above).

## Gradients

A <a href="api/classQCPColorGradient.html">QCPColorGradient</a> turns the data range into colours.
The quickest way is a preset. Every `setGradient()` accepts one directly:

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_preset]
:end-before: // [/colormaps_preset]
:language: cpp
:dedent:
```

These are all the presets, from the lowest value on the left to the highest on the right:

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_gradients]
:end-before: // [/colormaps_gradients]
:language: cpp
:dedent:
```

![Every gradient preset](images/colormaps-gradients.png)

Some advice on picking one:

- `gpViridis`, `gpCividis`, `gpMagma`, `gpInferno` and `gpPlasma` are perceptually uniform: equal steps in value look like equal steps in colour. `gpViridis` and `gpCividis` also read well for colour-blind viewers. Start here.
- `gpTurbo` is a smoother replacement for `gpJet`.
- `gpCoolwarm` and `gpPolar` are diverging: use them for data centred on zero, with a range symmetric around it.
- `gpHues` wraps around. Use it for angles and phases, with `setPeriodic(true)`.

To build your own, start from an empty gradient and add colour stops between 0 and 1:

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_custom_gradient]
:end-before: // [/colormaps_custom_gradient]
:language: cpp
:dedent:
```

- `setColorInterpolation()` blends between stops in RGB (`ciRGB`) or HSV (`ciHSV`).
- `setLevelCount()` sets the number of distinct colours, 350 by default. A small count gives visible bands.
- `inverted()` returns the gradient reversed.
- A stop colour with alpha makes that part of the range see-through.
- Values outside the data range get the end colours, unless `setPeriodic(true)` wraps them around.

## Interpolation

A colour map shows each cell as a sharp block of one colour: what was measured, and where.
`setInterpolate(true)` blends the colours between the centres of the cells:

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_interpolation]
:end-before: // [/colormaps_interpolation]
:language: cpp
:dedent:
```

![The same 8 by 8 map, sharp and smoothed](images/colormaps-interpolation.png)

`setInterpolation(QCP::Interpolation::Cubic)` goes further: a smooth curve through the values, without the creases that straight blending leaves at the centres. It may pass a little above a peak or below a hollow.

The values are interpolated, then coloured. On a log axis or a log data scale they are interpolated as the scale shows them.
Smoothing does not reach over a gap or a NaN cell: next to one, the cells stay sharp.
`QCPHistogram2D` has no such switch: bins are meant to look like blocks.

## Missing values (NaN)

A gradient decides how NaN cells look, with `setNanHandling()`:

- `nhTransparent`: the cell is not drawn.
- `nhNanColor`: the cell takes the colour set with `setNanColor()`.
- `nhLowestColor` or `nhHighestColor`: the cell takes an end colour of the gradient.
- `nhNone`, the default: a colour map and a 2D histogram do not draw the cell, as with `nhTransparent`.

```{literalinclude} snippets/colormaps.cpp
:start-after: // [colormaps_nan]
:end-before: // [/colormaps_nan]
:language: cpp
:dedent:
```

![A colormap with a grey hole of NaN cells](images/colormaps-nan.png)
