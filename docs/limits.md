# Known limits of 3.0

NeoQCP 3.0 ships with a few known limits.
None of them loses data. Most cost speed, or look slightly off in a rare case.
Each entry says what you see, and what to do about it when there is something.
They are grouped by the guide page they belong to.

## Data lifetime

- **A viewed buffer stays still while it is shown: worker threads read it at any time.**
  The keeper holds the memory, but not its layout. To show new values without a copy, fill another buffer and view it. You learn when the plot let go of the old owner as your `std::weak_ptr` to it expires, or through a custom deleter.

## Worker threads

See {doc}`graphs`.

- **The queue of a feed has no limit.**
  A worker that sends without a pause outruns the plot, and memory grows without end. Send batches, and pause between them.
  Pausing helps only while the event loop runs: when the GUI thread is blocked or its loop is not running, the queue keeps growing.
- **A feed can pause while a big graph makes room.**
  Right after `setData()`, a big graph has no room for more rows. The next `addData()` of a feed then waits for a worker to copy the rows, and the calls behind it wait too.
  It waits again after each big `setData()`, and when the rows come faster than the worker makes room.
  The window stays responsive. With 10 000 000 rows of one column, the ones that wait showed 0.11 to 0.17 s late. With 16 columns, about 0.3 s, also in a rolling window. With 1 000 000 rows of one column, the wait is hardly seen.
  In Python, `setData()` with sorted numpy arrays views them. The first append or removal through a feed waits while a worker copies them into the graph. The window goes on, and the line stays. The longest pause we measured was 0.06 s. A graph of 2000 rows had up to 0.03 s.
  A direct `addData()` or removal in Python copies them before it returns: about 0.1 s for 10 000 000 rows of one column, 0.02 s or less for 1 000 000.
- **A feed is the only part of a plot that another thread may use.**
  Make every other call from the GUI thread. Most of them do not check it.

## Line and scatter graphs

See {doc}`graphs`.

- **Selected error bars all use the selected pen.**
  With part of a graph selected, every error bar of that component looks selected.
  The line and the markers show the selection correctly.
- **A column named "Component 0" by hand counts as unnamed.**
  A one-column graph's legend row then shows the graph's name instead.
  Workaround: pick any other name.
- **Data selection and hit testing stop at `INT_MAX` rows (2^31 - 1).**
  On a graph over that size, clicks and hover do nothing.
  An explicit selection is refused with a misuse report and returns an empty selection.
  A graph still draws.
- **Markers draw over everything else on their layer**, including a text or a painter callback recorded after them.
  They are one pass above the layer's other content, the buffer and the painter slices alike.

- **The first `addData()` after a big `setData()` stops the window for a moment.**
  The rows are in the graph when the call returns, so it copies them at once to make room: about 0.15 s for 10 000 000 rows of one column, and 1.3 s with 16 columns.
  Later calls find room that a worker made ahead. Send the rows through a feed to avoid the stop: it waits for the worker instead.
- **A very big block of new rows can appear late.**
  Appended rows, and rows removed at the front, are drawn in the next frame.
  A block of more than 250 000 values (rows × columns) is summarised on a worker thread first, once the graph has 100 000 values or more.
  Until that is done, the line is drawn without the block, and without the rows appended after it.
  A view that holds only rows of that block is empty until then.
  When the graph has no other row, nothing new is drawn until then, as after `setData()`.
  When every older row is removed after the block, the old line stays on screen until then.
  A graph that is drawn from its raw rows, because they gave no summary, goes on like that until then.
  With many millions of rows, such a frame is slow.
- **After an insert or a removal in the middle, a big graph draws its old line until the new summary is ready.**
  That line covers only the view it was made for: after a pan or a zoom, it is coarse or missing outside that view.
  It also loses its colours by value until then.
  A graph that was drawn from its raw rows (a small one, or a big one zoomed in to a few thousand rows) has no old line.
  Up to 250 000 values, its new line is there at once.
  With more, or after several such edits in one turn of the event loop, the raw rows are drawn until the summary is ready, and a frame of many millions of them is slow.
  New data with more values that is edited like this before its first frame is not drawn until the summary is ready.
- **A big graph keeps room for rows to come.**
  Once rows were appended, a quarter of the rows' memory is kept free behind them, and while a worker makes more room, both copies are there.
  The memory of the summary is reserved ahead too: up to about 5 MB per graph and 4 MB per column.
  When the graph has colours by value, it is 5 MB per graph and 8 MB per column.
  These are the figures of a new summary. One that grew with a stream can hold room for up to 1.6 times as much.
  On a desktop, memory that is not written yet costs next to nothing. In WebAssembly it counts in full.
- **A big graph can disappear for a moment when its key axis turns to or from symlog.**
  Its old line does not hold in the new space, so another plottable on the same layer is drawn without it until the new summary is ready.
  A graph that was drawn from its raw rows stays on screen.

## Other plottables

See {doc}`plottables`.

- **Overlapping OHLC bars of two colours do not interleave.**
  The bars of one colour are drawn together, then those of the other.
  Where they overlap, the same colour always ends on top.
- **A zero-height bar draws no hairline at the base.**
  In the bar style, an empty bin leaves a gap in the baseline on a linear axis.
  A step outline walks along the base through it.
- **A step histogram's legend icon is a box**, not a line sample.
  With one column the box is empty and outlined; with several it is lightly filled.
- **`QCPIntervals::pixelOf()` returns -1 as y before the first layout, and 0 as x without a key axis.**
  Neither is reported. Replot once before asking for pixels.
- **Removing data at a NaN key does nothing on the classic containers.**
  `data()->remove(NaN)`, `removeBefore(NaN)` and `removeAfter(NaN)` on a curve, bars or financial chart remove nothing.
  They give no warning, as in 2.x. A graph reports the same call as a misuse.

## Colormaps

See {doc}`colormaps`.

- **A colour map may use a colour scale of another axis rect.**
  Nothing checks it. The bar then sits next to the other rect.
  Prefer the rect's own scale, or one you place yourself next to the right rect.
- **On a logarithmic axis with a negative range, the cells are spaced linearly.**
  The outer borders of the picture are right, and the cells between them are not. Workaround: plot the absolute values.
- **Arrays with one column or one row draw nothing.**
  The size of their cells is unknown. Workaround: a `QCPColorMapData` with one column, whose range says how wide it is.

## Items

See {doc}`items`.

- **A tracer only follows a graph.**
  It cannot follow a curve or a polar graph. Workaround: place it yourself with `position->setCoords()`.
- **An unclipped tracer's crosshair spans the axis rect**, not the whole widget as in 2.x.
- **Adding an item taken from a plot resets its positions to the default axes**, even on the same plot.
  Set its axes again after `add()`.
- **A removed item's `destroyed()` runs after `clearItems()` returns.**
  The clear unlists and retires every item, then returns; each one is freed by the deferred delete, so a `destroyed()` slot sees `itemCount() == 0`.
- **An item a `destroyed()` slot adds then survives the clear.**

## Interactions

See {doc}`interactions`.

- **Signals still queued when a plot is deleted are never delivered.**
  This only happens when a slot deletes the plot while other signals wait.
  `QObject::destroyed` still fires.

## Styling

See {doc}`styling`.

- **A graph guesses whether you set its selection decorator.**
  A decorator styled back to exactly the default looks untouched.
  The graph then draws the selection the 3.0 way, with its own colours.

## Polar plots

See {doc}`polar`.

- **A rubber-band selection selects through the whole disc**, not only the part under the band.
- **`rescaleAxes()` also moves the radial axes of polar plottables with data.**
- **A rotated radial tick label's click box is its upright bounding box.**
  A click in an empty corner of that box still hits the label.

## Coordinate systems

See {doc}`coordinate-systems`.

- **A mapping must be invertible.** `QCPCustomMapping::inverse` is required, so a one-way mapping cannot be built.
- **The polar inverse returns the angle modulo the angular range.**
- **A radius of the wrong sign on a log radial axis maps to NaN.**
- **Error bars on a user system draw one bar per row.**
  On a cartesian system crowded bars merge into a band. Here 100 000 rows record 100 000 bars per frame.
- **A custom area should override `allAxesRaw()`.**
  Its default converts `allAxes()` on every call, which is slow when axes are looked up often.

## Export

See {doc}`export`.

- **Contour labels are a picture in PDF and SVG**, not text.
- **Financial and error-bar legend icons can be misplaced under a scaled, rotated export.**
  They draw in pixels and assume a plain fit of the icon rect.

## Performance

See {doc}`performance`.

- **Clicking or hovering near a big graph or curve maps every point.**
  A hover over a million-point graph pays that on each mouse move.
- **A user system has no culling and no thinning.**
  Every point is mapped on every repaint, and every click scans every recorded shape.
- **A big graph shows blank edges during a pan**, until the redraw 150 ms after the pan stops.
- **Zooming a million-point graph costs about 0.7 ms**, a little over the target.
- **A layer takes at most 8 painter slices per frame.**
  A slice is opened where painter-only content follows GPU content, and each one is an image of the output.
  A recording that would need more than the layer has left is not split: its GPU content goes up once and its
  painter content in one slice over it, so the order inside it is lost. With no slice left at all, that content
  goes under the GPU content, and one warning per layer says so.
- **A GPU shape is not antialiased at a 2x device pixel ratio.**
  The screen rasterises with one sample per device pixel there, so the edge of a pixel-radius `circle` steps by
  one device pixel instead of fading. A normal screen uses four samples.
- **Each painter slice is uploaded again on every frame it is submitted.**
  It is an image of the output at the buffer's device resolution, so a slice on a 4K viewport uploads 4K pixels
  per repaint. A layer that holds a slice is also painted again on a pan instead of being shifted.
- **A pan on a log key axis records the graph again on every frame.**
  On a linear axis a pan only moves the picture.
- **A scatter-only graph of millions of points has no point cap.**
  `setScatterMaxPoints` is gone. Thin the markers yourself, or with `setScatterSkip()`.
- **A visible colour bar costs about 0.07 ms per pan frame.**
- **Images in a recording are never culled by the view.** Each one keeps its texture, at most 16.
- **A recording made again allocates fresh buffers.** A click that selects an item costs a few microseconds more.
- **Each item pays a small overhead per replay.**
- **A span whose edge is in pixels, or on an anchor, records again on every frame.**
- **Without the GPU on a HiDPI screen, lines stay one device pixel wide.**
  Plottables, grids and their painter callbacks keep thin lines in the painter fallback.
- **Dragging hundreds of items rebuilds the item index often.**
- **A click walks the plot's children three times.**
- **A layer with more than four raster styles draws the extra ones with `QPainter`.**
- **A free-form polygon with a solid brush is drawn with `QPainter`**, not on the GPU.
- **Markers are not instanced on the GPU, and commands are not culled by data range.**

## API reference

See {doc}`api`.

- **A handle's hash changes when its object dies.**
  Do not keep handles in a `QSet` or `std::unordered_set` longer than their objects live.
- **`QPointer<T> p = handle;` does not compile.** Write `QPointer<T> p(handle);` instead.
- **Properties have no `BINDABLE` storage.**
  Bind through Qt's adaptor: `QBindable<T>(object, "name")`.

## Migrating from QCustomPlot

See {doc}`migrating`.

- **A 2.x program now shows a colour bar it never asked for.**
  Each axis rect shows its own scale once a colour map or a coloured line uses it.
  To hide it, call `setColorScale(nullptr)` on the plottable, before or after its colour values.
  The choice sticks. A program that made its own scale is unchanged.
- **A debug build aborts at the next draw when a plottable's axis is deleted.**
  The default misuse handler stops debug builds. Install your own with `qcp::setMisuseHandler()` to log instead. The report names the function that refused. For a chained handle setter it is that setter, such as `QCPLayerableOps<...>::setLayer(const QString&)`, not the check behind it.
