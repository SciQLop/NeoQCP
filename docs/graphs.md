# Line and scatter graphs

A graph draws values against a sorted key, usually time. NeoQCP has one graph type: `QCPGraph`.
It draws one value column, or many columns that share one key array, like the three components of a vector.
It plots from your arrays, in their own numeric type, with or without a copy.
Large series are reduced on a worker thread.
This page shows how to give it data, how to style it, how missing data is drawn, and ends with a short guide to the data calls.

## Draw a line

`ax->line(x, y)` draws a line of data in one call: it makes a `QCPGraph` on the rect's bottom and left axes and
feeds it the keys and values. The ranges are read once, straight into the graph's data array; the `QCPNumberRange`
concept says what goes in, so `std::vector`, `QVector`, `std::array` or a view all work, in their own numeric type.
`ax->line(x, columns)` takes a `std::vector` of value columns instead and draws one component per column.
The chained `setData()` of bars, curves, candles, boxes and error bars takes the same ranges as the plottable itself.
A second argument styles it: `ax->line(x, y, { .pen = QPen(Qt::red, 2), .name = "signal" })`. `.pen = Qt::NoPen`
with a `.scatterStyle` draws markers only.

For a graph you place yourself, `ax->add<QCPGraph>()` makes an empty one on the same axes, and `setData()` takes
the same ranges. `graph(i)` and `selectedGraphs()` return handles to the graphs of the plot,
and so does `ax->graphs()` for the graphs of one rect.

- `setData()` copies the points and replaces what was there.
- The points are sorted by key, unless you pass `alreadySorted = true`.
- `addData()` adds points to the existing ones, one at a time or as two vectors. They are inserted in key order.
- `removeDataBefore(key)`, `removeDataAfter(key)` and `removeData(from, to)` drop the points in a key range. They keep a rolling window short.
- `dataSource()` reads the data back, as a source. To share the data between two graphs, give both the same source with `setDataSource()`.
- A NaN key, or keys and values of different lengths, is a misuse: the call reports it and changes nothing.

A rect hands out the theme's colours in order: the first plottable added to it takes the first, the
next the second, and column *i* of a graph takes the colour *i* places after the graph's own.
A new graph draws with a cosmetic pen (width 0). `{ .width = 2_px }` sets the width and keeps the
colour; `.pen` names both. {doc}`styling` shows the cycle and `setColorCycle()`.

The line style says how the points are joined. The scatter style draws a marker on each point.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_line_styles]
:end-before: // [/graphs_line_styles]
:language: cpp
:dedent:
```

![The five line styles, stacked](images/graphs-line-styles.png)

- `lsLine` joins the points with straight lines. It is the default.
- `lsStepLeft` holds each value until the next point. `lsStepRight` jumps to the next value first. `lsStepCenter` changes value half way between points.
- `lsImpulse` draws a vertical line from value 0 to each point, or from the value of `setBaseline()`. `rect->stem(keys, values, { .baseline = 1 })` draws such lines with a marker at their end.
- `lsNone` draws no line: only markers, if there is a scatter style.

## Draw markers only

Set the line style to `lsNone` and give a scatter style.
`QCPScatterStyle` takes a shape, an optional pen colour and fill colour, and a `QCP::PixelLength` size.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_scatter]
:end-before: // [/graphs_scatter]
:language: cpp
:dedent:
```

![Noisy measurements as markers, with a model line](images/graphs-scatter.png)

The shapes include `ssDot`, `ssCross`, `ssPlus`, `ssCircle`, `ssDisc`, `ssSquare`, `ssDiamond`, `ssStar`, `ssTriangle` and `ssTriangleInverted`.
`ssPixmap` and `ssCustom` draw your own pixmap or `QPainterPath`.
`setScatterSkip(n)` leaves out `n` markers after each one drawn, which helps on dense data.

A graph can hold millions of points. Where many share a pixel, one marker stands for them, the last one: the picture is the same.

## Fill under a graph

Give the graph a brush. The area between the line and value 0 is filled.
On a logarithmic value axis, which has no 0, the fill goes to the range bound nearer zero instead.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_fill_under]
:end-before: // [/graphs_fill_under]
:language: cpp
:dedent:
```

![A spectrum filled down to zero](images/graphs-fill-under.png)

## Fill between two lines

`fillBetween(first, second, options)` fills the area between two graphs you already have.
`options.brush` fills where the first line is above the second, `options.belowBrush` where it is below.

```{literalinclude} snippets/graphs.cpp
:start-after: // [fill_between_lines]
:end-before: // [/fill_between_lines]
:language: cpp
:dedent:
```

The two edges swap colours at the exact crossing of the two lines between the keys that bracket them: the crossing of the straight segments, not the midpoint between two keys, so no sliver of the wrong colour is left behind.
Leave `belowBrush` unset to fill both sides with `brush`, or set it to `Qt::NoBrush` to leave that side empty.

The fill owns no data. Each time it is drawn it reads both lines again, so `setData` on either one moves the fill too.
Rows are the union of both lines' keys over the key range they share, each line interpolated at the other's keys (in the snippet above both lines use the keys 0, 1, 2 and 3, so nothing is interpolated: `first` at key 1 is its own 0.8).
A NaN, or a skipped key, in either line breaks the fill there.
The first line's step style shapes both edges, and the colours swap where the stepped lines swap: on the riser, not at the crossing of the straight segments the data would draw.

The fill goes just below the lower of its two lines in the layer, so the lines and their markers stay on top.
It is not selectable: a click inside it reaches the lines, and the drag pans the plot.
Lines on a user coordinate system fill like any other, as long as that system's key and value axes are
`QCPAxis`s: both lines must be on the same system, and the band is drawn through that system's mapping
as the lines are.
A system with axes of another kind, a polar one for instance, takes no fill: `fillBetween()` reports it
and returns an empty handle.
Pass `options.name` to name the row a fill takes in the legend; `removeFromLegend()` takes that row away.
Calling `fillBetween(graph, graph, options)` with two different components of one graph fills between those two columns.

This is how you draw an error band: one graph for the upper edge, one for the lower edge, both without pens.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_channel_fill]
:end-before: // [/graphs_channel_fill]
:language: cpp
:dedent:
```

![A mean curve inside a band](images/graphs-channel-fill.png)

`removeFromLegend()` keeps a helper graph out of the legend; the band has a row of its own, named by
`options.name`, and its icon is a swatch of the fill's brushes.

## Plot your own arrays

The `QVector<double>` form copies your points into the graph.
`QCPGraph` can also read keys and values from arrays of any arithmetic type: `double`, `float`, `int16_t`, `int64_t`...
Keys and values can have different types. Values are converted to `double` one at a time, when they are drawn.
The data goes through a data source, <a href="api/classQCPDataSource.html">QCPDataSource</a>: one key column and any number of value columns.
`setData()` sorts the rows by key, whatever the type of the numbers. Pass `alreadySorted = true` when they are sorted, to skip that.
Arrays you only show, with `viewData()`, must be sorted already.

### Give it the data

`setData(keys, columns)` stores the keys and a `std::vector` of value columns in the graph.
The containers can be `std::vector`, `QVector`, or any other random-access container.

- Pass them with `std::move` and nothing is copied.
- Pass them as plain variables and they are copied once.
- Every column must have as many values as there are keys, and the keys must be finite. If not, that is a misuse: it is reported and the graph keeps its old data.
- Columns you move in keep their type: a million `float` values take 4 MB, not 8.
- You can append to such a graph, and remove from it. The first of these edits copies the rows once, as `double`. The next ones do not.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_owning]
:end-before: // [/graphs_owning]
:language: cpp
:dedent:
```

![A decaying sine sampled as 16-bit counts](images/graphs-owning.png)

### Plot data you keep

`viewData()` does not copy.
The graph reads your buffers at every replot.
It takes the keys, the values and a `qcp::Keeper`. An array is any contiguous one: a `std::vector`, a `QVector`, a `std::span`.
For several components, give a list of arrays in the place of the values, one per component.

- Pass the owner as the keeper, or `qcp::unowned` for a buffer that outlives the source.
- Your buffers must keep their size as long as the source uses them.
- To show new values without a copy, fill a second buffer and view it. A viewed buffer stays untouched while the source reads it.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_view]
:end-before: // [/graphs_view]
:language: cpp
:dedent:
```

![A signal viewed from a buffer, with a flattened part](images/graphs-view.png)

The keeper holds your buffers for as long as the source lives.
This matters because resampling runs on a worker thread and can still read the data after you replace it.
You learn when the plot let go of the old owner as your `std::weak_ptr` to it expires, or through a custom deleter.
When you build a source yourself, <a href="api/classQCPSoADataSource.html">QCPSoADataSource</a> takes the same `qcp::Keeper` as its last argument when it views your containers.
A source whose containers own their storage takes no keeper.

### Your own data types

The range-taking data calls take any range whose elements convert to `double`, and read it once from
begin to end, straight into the graph's own storage: `std::vector`, `QVector`, `std::array`,
`std::span`, `std::views::iota`, a `std::ranges` view.
Those calls are the plottables' data constructors (`add<QCPGraph>(keys, values)`,
`add<QCPBars>(keys, values)`, ...), `QCPAxisRect::line(keys, values)` (or `line(keys, columns)`, one component per column) and
`setData()` and `addData()` of a `QCPGraph`.
So do the `setData()` and the `addData()` of bars, curve, financial, statistical box, polar graph and error bars.
Every one of these calls refuses data of unequal lengths: it reports one misuse and changes nothing.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_range_set_data]
:end-before: // [/graphs_range_set_data]
:language: cpp
:dedent:
```

A view is read where it is and a container passed as a plain variable is read as it is, and either way
the numbers end up copied once, with no buffer of yours in between; only `viewData` keeps your storage.
A `std::vector<double>` you `std::move` in is not copied at all: `ax->line(std::move(keys), std::move(values))`.
An `Eigen::VectorXd` and a 1D `xt::xtensor` already pass this way.
A C-order 2D buffer does not even need a type: `viewRowMajorData(keys, values, columns, stride, keeper)` views it in place.

Two hooks adapt a type that is not a range, or that must not be read as one.
Both are plain free functions, found by argument-dependent lookup: write them in the namespace of the type you adapt, never as members, so a third-party type can be adapted without touching it.

- `qcp_numbers(const T&)` gives the numbers of `T` where one run of numbers is expected: a range, or a `std::span` over your storage.
- `qcp_columns(const T&)` gives the columns of `T` where value columns are expected: a range of ranges, one per component.

Returning a reference or a view avoids a copy of the hook's result, which is read where it is;
returning a value moves it into the call, which reads it there.

A hook that returns a view over its argument must not be reachable through a conversion.
The argument lives only for the call, so a view of it dangles as soon as the hook returns, and the
call then reads freed memory; the library cannot detect that.
A hook taking a concrete type, `auto qcp_columns(const Eigen::MatrixXd& m)` say, is reached by
conversion: `QCPGraph(keys, m * 2.0)` builds a temporary `MatrixXd` for the parameter, which dies at
the end of the hook call, and the columns the hook returned point into it.
Make such a hook a template on the exact type or one of its bases (`Eigen::MatrixBase<Derived>`,
`std::derived_from<Base>`), so that the parameter binds to the caller's own object, or return by
value.
That is why the `qcp_columns` example below is a template, and the same rule holds for a
`qcp_numbers` hook that returns a `std::span` over its argument.

```cpp
// A struct of arrays, read as the numbers of the curve it feeds.
std::span<const double> qcp_numbers(const Samples& samples)
{
    return { samples.values, samples.size };
}
```

A matrix in Eigen is columns, not one long run of numbers, so it takes a `qcp_columns` hook: `setData(keys, matrix)` then draws one line per column.
A grid without iteration of its own, an `std::mdspan` say, gives one column per index the same way, each a `std::span` over the rows it covers.

```cpp
namespace Eigen
{
// A 2D array gives its columns. A vector stays one run of numbers, and the constraint is what keeps
// it out: an unconstrained overload would also take a VectorXf through its conversion to a matrix.
template <typename Derived>
    requires(Derived::ColsAtCompileTime != 1)
auto qcp_columns(const MatrixBase<Derived>& matrix)
{
    return std::views::iota(Eigen::Index(0), matrix.cols())
        | std::views::transform([&matrix](Eigen::Index column)
                                { return std::views::iota(Eigen::Index(0), matrix.rows())
                                    | std::views::transform([&matrix, column](Eigen::Index row)
                                                            { return matrix(row, column); }); });
}
} // namespace Eigen
```

- `void qcp_numbers(const T&) = delete;` refuses a type where numbers are expected: `QCPNumberRange` is false for it, and a `qcp_columns` hook still applies. A 2D type takes it so it cannot be flattened into one curve by mistake.
- The calls read a `const` range once, from begin to end: your type needs a `const` `begin()` and `end()`, and no random access.
- Constrain a hook on the shape of what it accepts. A tensor converts to a tensor of another rank and a `MatrixXf` to a `MatrixXd`, so an unconstrained overload is taken for types it was not written for.
- `QCPNumberRange<T>` and `QCPColumns<T>` are the concepts the calls are constrained by: `static_assert` one of them to see what your type gives.

### Share one source between graphs

`setDataSource()` takes a `std::shared_ptr` to a source.
Give the same source to several graphs and they all read the same arrays.
`dataSource()` returns the source a graph reads.
Here one series is drawn twice: whole on top, zoomed in below.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_shared]
:end-before: // [/graphs_shared]
:language: cpp
:dedent:
```

![An overview and a detail of the same series](images/graphs-shared.png)

`setData()` and `viewData()` are shortcuts: they build a `QCPSoADataSource` and call `setDataSource()`.
{doc}`layout` explains the second axis rect.

### Styles

The six line styles are `QCPGraph::lsLine` and its siblings. A graph also has the scatter styles, `setScatterSkip()`, fills, channel fills and error bars: the sections below show each.

Large series are reduced to what the screen can show before they are drawn.
Above 100 000 points this runs on a worker thread. {doc}`performance` explains how.
When the graph is already on screen, new data does not blank it. The old data stays visible until the new data is ready, then they swap.

### Selection and the legend

A selected graph draws its selected segments with each column's selected pen. When you style the selection decorator, or set one of your own, the line takes the decorator's pen and the markers its marker style.
The selection type works as for any plottable: with the default `QCP::stWhole` a click selects the whole graph; `stDataRange` and `stMultipleDataRanges` select rows.
A selected row that has no selected neighbour is a dot in the selected pen's colour, because a line needs two points. With markers, it is a selected marker.
A big graph draws a few points per pixel, not every row. Selected rows are still shown at their own values.
A graph with several columns keeps one selection per column.
A graph with one column has one legend row, which shows the graph's name, unless you named the column yourself.
A graph without data yet shows its pen next to its name, so the row is not empty.

### Colour markers by a third quantity

`setColorValues()` gives one colour value per data point. `setGradient()` picks the colours.

- The values are mapped through the data range, 0 to 1 unless you call `setDataRange()`.
- Value `i` colours data point `i`. Fewer values than keys is a misuse.
- `clearColorValues()` goes back to the pen colour.
- With several columns, the values are shared by all of them.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_scatter_color]
:end-before: // [/graphs_scatter_color]
:language: cpp
:dedent:
```

![Markers coloured by the size of the residual](images/graphs-scatter-color.png)

{doc}`colormaps` lists the gradients.

## Many columns with one key

Give `setData()` several value columns and the graph draws one line per column.
Each column is a *component*, with its own name, pen, scatter style, line style and visibility.
They share the key array, the resampling work and one legend entry.
The entry starts collapsed; a click expands it to one row per component, and so does `setExpanded(true)` on its `QCPGroupLegendItem`.
A graph with one column has one row, which shows the graph's name.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_columns]
:end-before: // [/graphs_columns]
:language: cpp
:dedent:
```

![Three components of a magnetic field](images/graphs-columns.png)

- `setData(keys, columns)` takes the keys and a list of value columns. It sorts the rows unless `alreadySorted = true`; a length mismatch or a NaN key is a misuse.
- `viewData(keys, columns, keeper)` views your arrays, one per component. Pass the owner as the keeper, or `qcp::unowned` for a buffer that outlives the plot.
- `viewRowMajorData(keys, values, columns, stride, keeper)` views a C-order 2D array, like a NumPy array, and takes the same keeper. `stride` counts elements, not bytes.
- The components exist once the data is set. Name and style them after `setData()`.
- `setComponentNames()`, `setComponentColors()` and `setComponentPens()` take one entry per component.
- `component(i)` reads one component. Change one with `setComponentName()`, `setComponentPen()`, `setComponentSelectedPen()`, `setComponentVisible()`, `setComponentInLegend()`, `setComponentLineStyle()` or `setComponentScatterStyle()`.
- `setLineStyle()` sets the style of every component.

A graph can also colour its lines by a scalar shared by all components, with `setColorValues()`, `setGradient()` and `setDataRange()`.

### Append data with addData

`addData()` appends rows to the ones `setData()` gave the graph, or to an empty graph. It takes the same ranges, of any number type.
The keys of a block may be out of order: they are merged in order.
Pass `alreadySorted = true` when a block is already sorted to skip that sort.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_add_data]
:end-before: // [/graphs_add_data]
:language: cpp
:dedent:
```

- Appending does not get slower as the graph grows: a block of 1000 rows takes about 0.2 ms at 1 000 000 rows and at 10 000 000. The first one after a big `setData()` is the exception, see {doc}`limits`.
- `addData(keys, values)` appends one column. `addData(keys, columns)` appends one value per component. `addData(key, value)` and `addData(key, values)` append a single row.
- The graph edits only the rows its own `setData()` and `addData()` gave it. `addData()` and the `removeData...()` calls are refused on a source given to `setDataSource()`, on a view from `viewData()` or `viewRowMajorData()`, and on a `QCPWaterfallGraph`. The call reports one misuse and changes nothing.
- Columns of another type than `double` that you moved in are copied by the first edit, once, as `double`: a graph of 10 000 000 rows stops the window for a moment. Through a feed, a worker makes the copy.
- Removing the points of a NaN key removes nothing.
- Keys must be finite, and every column must have one value per key. A NaN key or a length mismatch is a misuse, and the graph keeps its data.
- With the deferred swap on, `addData()` grows the staged source.
- For one column, `setData(keys, values)` and `addData(keys, values)` take any two ranges, braced lists included.

### Fill under a component

`setComponentFill({ .owner = column, .target = value })` fills the area between a component and a constant value.
The brush is optional. Without one, the fill takes the component's pen colour, mostly see-through.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_component_fill]
:end-before: // [/graphs_component_fill]
:language: cpp
:dedent:
```

![Two count rates, each filled down to zero](images/graphs-component-fill.png)

- A component has at most one fill. Setting another one replaces it.
- The fill follows the component's line style: a step line gets a stepped fill. A component drawn as impulses gets no fill.
- A hidden component draws no fill.
- On a logarithmic value axis, a fill to a value at or below zero goes to the edge of the axis rect.
- The fill breaks where the line breaks, at gaps and NaN values.
- `setComponentFillBrush()` changes the brush of an existing fill. `clearComponentFill()` removes it, and `componentFill()` reads it back.
- The legend row of a filled component shows a swatch of the fill behind its line.

The setters return `false`, and change nothing, when a column does not exist.
Before the first data, any column is accepted. A fill on a column that a later data set does not have is dropped.

### Fill between two components

`fillBetween(graph, graph, options)` with two components of one graph fills between them, in that
graph's frame. This is how you draw a band around a model: one column for the model, one for each edge.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_component_band]
:end-before: // [/graphs_component_band]
:language: cpp
:dedent:
```

![A model inside a band](images/graphs-component-band.png)

- The fill takes `options.brush`, and cuts itself at the exact crossing of the two columns.
- Both columns must be visible for the fill to show.
- `setComponentInLegend(column, false)` keeps the edges out of the legend. They are still drawn, and still count for `rescaleAxes()`. `legendComponents()` lists the components that have a row.

Solid brushes are drawn on the GPU. Gradient and pattern brushes are painted with `QPainter`, which is slower.

### Fill to another graph

`fillBetween(first, second, options)` fills between two graphs, each column named by
`options.firstComponent` and `options.secondComponent`.
Rows are the union of both graphs' keys over the key range they share, each graph interpolated at the
other's keys, so the band is cropped to what both have and stays on the GPU ribbon.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_fill_to_graph]
:end-before: // [/graphs_fill_to_graph]
:language: cpp
:dedent:
```

![A model filled to a coarser reference that stops early](images/graphs-fill-to-graph.png)

- Both graphs must be on the same coordinate system, or share the key axis on the same cartesian area. Another system is a misuse at the call; if they diverge later, the band is not drawn.
- The fill holds both graphs weakly. A graph that is deleted leaves the fill drawing nothing, and it draws again only when `setLines()` names two live graphs.
- A column a fill names can go away under it and come back. `setData` with fewer columns is a data change, not misuse: the fill draws nothing while the column is missing, as a graph does, and draws again when the column returns.
- A line hidden with `setVisible(false)` hides its band, as a hidden column does.
- A change in either graph's data repaints the band, also when that graph is on another layer.
- The second graph may be on another value axis, if both graphs share the key axis and the area. The band follows both axes.
- On a logarithmic value axis a fill to zero stops at the range bound nearer zero, as for the other component fills.

### Error bars

`setComponentErrorBars({ .value, .lower, .upper })` draws an error bar at each point of the `value` column. The optional `.pen` and `.capWidth` (`QCP::PixelLength`) name the pen and cap width.
The bar goes from the `lower` column to the `upper` column.
These two columns hold the bounds themselves, not the size of the error.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_error_bars]
:end-before: // [/graphs_error_bars]
:language: cpp
:dedent:
```

![Measurements with error bars from two bound columns](images/graphs-error-bars.png)

- The bars use the pen of the value component, unless you pass one. The caps are 6 pixels wide by default.
- The two bound columns leave the legend on their own. They come back when the error bars are cleared, unless you hid them yourself.
- The bound columns are still drawn as lines. Hide them with `setComponentVisible(column, false)` to show only the bars.
- A NaN bound gives a one-sided bar. On a logarithmic axis, a bound at or below zero stops at the edge of the axis rect.
- The legend row of the value component shows a small error bar.
- `clearComponentErrorBars(value)` removes them, and `componentErrorBars(value)` reads them back.

Bars only make sense when they are apart.
When the points on screen are closer than three cap widths, the bars become a band from the lower to the upper bound.
When the graph draws a min/max summary instead of the points (see {doc}`performance`), it is always a band.
The band is drawn in the pen colour, mostly see-through. Zoom in and the bars come back.

### On a coordinate system of your own

A `QCPGraph` needs `capStraightSegments` only, so it draws on a sheared or otherwise straight-segment system (see {doc}`coordinate-systems`).
Lines, steps, impulses, scatters, fills, error bars and colour by scalar are built in data space and mapped once.

- Fills and error bars keep their shape under the mapping. The error-bar caps are measured through the mapping at each bar, not along a fixed screen direction.
- Colour values join the colour scale of the system's area when that area is an axis rect. On an area that is not, give the graph a scale with `setColorScale()`; without one the values are a misuse.
- A `QCPWaterfallGraph` still needs a rectangle and a straight key: its offsets are pixel stacking, so it is refused on a user system.
- There is no decimation on a user system and no dense error band there: every point is mapped on every repaint, and every row records its own bar.

## Gaps and NaN values

Missing data should show as a hole, not as a straight line across it. There are two ways a hole is found.

- **A NaN value.** The graph breaks the line at a NaN value. The point is not drawn.
- **A jump in the keys.** If the step between two keys is more than 1.5 times the smaller of the steps around it, the line breaks there.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_gaps]
:end-before: // [/graphs_gaps]
:language: cpp
:dedent:
```

![A line broken by NaN values, and one broken by missing keys](images/graphs-gaps.png)

`setGapThreshold()` changes the factor 1.5. A larger value tolerates more irregular sampling.
`setGapThreshold(0)` turns key-gap detection off.
Turn it off for keys that are not regularly spaced, such as random sample times. Otherwise those lines break in many places.

When there are more than about two points per pixel, the graph reduces the line to a min and a max per pixel.
A run of NaN then breaks the line when it is wider than a pixel. A narrower one is skipped: data with every other sample NaN still draws a line when zoomed out.

## Feed data from another thread

Only the GUI thread may touch a plot. A worker thread sends its data through a *feed*.

1. On the GUI thread, call `graph->feed()`. It returns a `QCPGraphFeed`.
2. Give the worker a copy. A feed is a small value, and it may be used from any thread.
3. The worker calls `setData()`, `addData()`, `removeDataBefore()`, `removeDataAfter()` or `removeData()` on the feed.

```{literalinclude} snippets/graphs.cpp
:start-after: // [graphs_feed]
:end-before: // [/graphs_feed]
:language: cpp
:dedent:
```

### What a feed call does

- A call does not change the graph. It is queued, and runs later on the GUI thread. Even a call made on the GUI thread waits for the event loop.
- Calls run in the order they were made.
- An `addData()` to a big graph that has no room for the rows waits until a worker has made room, and the calls behind it wait too. So does the first edit of a big graph whose columns are not `double`. {doc}`limits` says when.
- In C++, `setData()` and `addData()` take their data with them before they return. A `std::vector` you `std::move` in is not copied.
- `viewData()` and `viewRowMajorData()` do not copy. The buffer must stay still from the call on, until its keeper is let go. To show new values, view another buffer.
- A queued call follows the rules of the graph's own call. In C++, a graph that views a buffer, for example, takes no `addData()`. {doc}`python` gives the Python rules.
- The worker gets no answer. Data the graph refuses is reported on the GUI thread, later.

### When the plot goes away

`feed.connected()` is false once the graph is removed or deleted, also when its whole plot is.
Sending to such a graph does nothing.
Another thread may remove the graph right after `connected()` answered true. That is safe.

So a worker can run `while (feed.connected())`.
Destroy the plot, or remove the graph, *before* you wait for the worker. Closing a window usually only hides the plot, and then such a loop goes on.

### Send batches, and pause

The queue has no limit.

- Send rows in batches. Each call has a fixed cost. 1000 queued one-row appends to a graph of 1 000 000 rows take about 25 ms in all: the rows are copied once to make room, not once per append.
- Pause between batches. A worker that sends without a pause outruns the plot, and memory then grows without end.
- Pausing bounds the queue only while the event loop runs. When the GUI thread is blocked, or its loop is not running, the queue keeps growing.
- The GUI thread works through a long queue in turns of about 10 ms, so the window stays usable. A long burst may repaint more than once.
- New rows are drawn in the next frame, whatever the size of the graph. {doc}`performance` gives the measured delays.
  There are two exceptions: a feed can wait for room right after a big `setData()`, and a very big block shows late. See {doc}`limits`.

### A complete program

This worker sends 100 rows every 20 ms and keeps the last 10 seconds.
The graph does not move its axes by itself: the program fits the key axis each time new data is in.

```{literalinclude} ../examples/user-code/streaming/main.cpp
:language: cpp
```

`QCPHistogram2D::feed()` and `QCPColorMap::feed()` work the same way, with `setData()`, `viewData()` and `setDataSource()`.
`QCPGraphFeed` has `setDataSource()` too.
The other plottables have a `feed()` with their own data calls: see {doc}`plottables`.

A feed is the only part of a plot you may use from another thread.
Make every other call from the GUI thread. Most of them do not check it.

## Which data call should I use?

| You have | Use |
|---|---|
| A few thousand points, built point by point | `setData()` with two `QVector<double>`, then `addData()` |
| A rolling window | `addData()` and `removeDataBefore()` |
| Data that arrives on a worker thread | `graph->feed()`, see above |
| A large array you already hold, or data in `float` or integer types | `setData()` with moved containers |
| Data you refresh without a copy | fill a second buffer and call `viewData()` on it |
| The same points on two graphs | one source, `setDataSource()` on both |
| Several series on the same keys: vector components, channels | `setData(keys, columns)` |
| A fill, a band or error bars on large data | component fills and error bars, with the edges or bounds as extra columns |
| Markers coloured by a third quantity | `setColorValues()` and `setGradient()` |
| Points where x is not a function of time: a trajectory, a closed shape | `QCPCurve`, see {doc}`plottables` |

The reference pages: <a href="api/classQCPGraph.html">QCPGraph</a>, <a href="api/classQCPScatterStyle.html">QCPScatterStyle</a>.
