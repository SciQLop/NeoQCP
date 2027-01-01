# Migrating from QCustomPlot

NeoQCP started from QCustomPlot 2.1.1 and keeps its classes and most of its names, but version 3.0 breaks calls on purpose, so expect to change some of your code. This page lists what does change: the build, the rendering backend, a few defaults, the APIs that are gone, and the new classes you may want to move to.

## Qt 6.7 or newer only

Qt 4 and Qt 5 support is gone, and so are the version checks that went with it. NeoQCP needs Qt 6.7 or newer, because `QCustomPlot` now derives from `QRhiWidget`, which appeared in Qt 6.7. It uses the Core, Gui, Widgets, Svg and PrintSupport modules.

## Build with Meson

There is no single `qcustomplot.h` / `qcustomplot.cpp` pair to drop into your project, and no qmake support. The sources are split into one header and source file per class or topic under `src/`, and Meson builds them into a static library.

- Add NeoQCP as a Meson subproject and ask for the `NeoQCP` dependency. {doc}`getting-started` shows the wrap file and the `meson.build` lines.
- Keep including one header: `#include <qcustomplot.h>`. It pulls in everything.
- The C++ standard is C++23 (GCC 14, Clang 18 or Apple Clang 16, MSVC 17.10). Your project needs the same
  to include the headers; Meson 1.13.1 or newer builds it.
- The data calls (`setData()`, `addData()`, the data constructors, `line()`, `bar()`, ...) copy the arrays
  you pass, and take over a `std::vector<double>` you `std::move` in. Only code that names the type of
  such a call (a member pointer, a subclass hiding it) changes.

A CMake or qmake project can build NeoQCP with Meson first, then link `libNeoQCP.a`. Its include paths are `src/` and the build directory, which holds the generated `neoqcp_config.h`.

## The widget renders through QRhi

Upstream QCustomPlot paints into `QPixmap` buffers, or into OpenGL framebuffers when `setOpenGl(true)` is called. NeoQCP replaces both with QRhi, Qt's portable GPU layer (Metal, Vulkan, Direct3D or OpenGL).

What that means for your code:

- `QCustomPlot` is still a `QWidget`, through `QRhiWidget`. Layouts, Qt Designer promotion, signals and slots work as before.
- `setOpenGl()` and `openGl()` are removed. GPU rendering is always on. Remove the calls, and any `QCUSTOMPLOT_USE_OPENGL` define.
- The OpenGL paint buffers `QCPPaintBufferGlPbuffer` and `QCPPaintBufferGlFbo` are removed.
- `QCustomPlot` no longer overrides `paintEvent()`. `QRhiWidget` draws through `initialize()` and `render()`. A subclass that reimplemented `paintEvent()` to draw on top of the plot must use an item, a layer or the overlay instead.
- `setBufferDevicePixelRatio()` still exists. The ratio also follows the screen on its own when the window moves.
- The `NEOQCP_RHI_BACKEND` environment variable forces a backend: `opengl`, `vulkan`, `metal`, `d3d11` or `d3d12`.

Exports (`savePdf()`, `savePng()`, `saveJpg()`, `saveRastered()`, `toPixmap()`) take `QCPExportOptions` (see "Structs, durations and number formats" below); `toPainter()` keeps its arguments. They still draw with `QPainter`.

{doc}`performance` explains what is drawn on the GPU, and {doc}`architecture/qrhi-rendering-pipeline` how.

## Replot now, or on the next turn

`RefreshPriority` is gone, and `replot()` takes no argument.
Under `QRhiWidget` the widget repaint is always queued; there is no synchronous repaint.

| 2.x | 3.0 |
|---|---|
| `replot()`, `replot(rpImmediateRefresh)`, `replot(rpQueuedRefresh)`, `replot(rpRefreshHint)` | `replot()`: replot now, repaint on the next frame |
| `replot(rpQueuedReplot)` | `requestReplot()`: replot once, on the next event-loop pass |

The `QCP::phImmediateRefresh` plotting hint is still accepted but has no effect any more.

## Changed defaults

| Setting | Upstream 2.1.1 | NeoQCP |
|---|---|---|
| `antialiasedElements()` | none | axes, sub-grid, legend, legend items, plottables, items |
| `noAntialiasingOnDrag()` | `false` | `true` |
| `plottingHints()` | `phCacheLabels \| phImmediateRefresh` | `phImmediateRefresh` (label caching off) |
| `"main"` layer mode | `lmLogical` | `lmBuffered` |
| Multisampling | — | 4 samples, or 1 on a HiDPI screen |
| `focusPolicy()` | `Qt::ClickFocus` | `Qt::StrongFocus`: a click focuses the plot and so does Tab |
| `interactions()` | `QCP::iNone` | `QCP::iRangeDrag \| QCP::iRangeZoom`: a left-button drag pans and the wheel zooms |
| `autoscale()` on an axis | `false` | `true`: every replot fits the range to the data until a range is set |
| A fit | data on the axis edges | `rescale()`/`rescaleAxes()` leave 5 % of the span on each side; `setRescaleMargin(0)` restores the old fit, except on the baseline side of an impulse graph (see below) |
| A rect's colour bar | flush against the axes | 8 px from them: `axisRect()->setColorScaleGap(0_px)` restores the old look |
| A plottable's colour | `QPen(Qt::black)`, and the first column of every graph blue | the axis rect's colour cycle: the first plottable added to a rect takes the first colour of the theme's tab10 cycle, the next the second, and column *i* of a graph the colour *i* places after its own |

Set the old value back if your pictures depend on it, for example `customPlot->setAntialiasedElements(QCP::aeNone)`, or `customPlot->setInteractions(QCP::iNone)` for a plot the mouse must leave alone.

An axis that was never given a range now shows its data instead of 0 to 5. The first `setRange()`, `setRangeLower()`, `setRangeUpper()`, `moveRange()`, `scaleRange()`, drag, wheel zoom or rubber band stops that, so 2.x code that sets its ranges is unchanged. Code that relied on the 0 to 5 default has to set it: `customPlot->xAxis->setRange(0, 5)`, which stops the fit like any other range set, even though it names the range a new axis already shows. A slot that echoes `rangeChanged` back therefore freezes the axis; `linkTo()` is how an axis follows another one and keeps following its data. A `rescaleAxes()` after the data is now redundant, and it stops the fit like any other range set from code: `rescaleAxes()`, `axis->rescale()` and a plottable's `rescaleAxes()` all fit now and leave the axis where they put it, so code that refits and then reads the range keeps working. `setAutoscale(false)` is the way to say the range is yours without moving it.

The fit runs at the replot, so a range read right after the data is still the previous one: `range()`, `coordToPixel()`, `scaleRange(factor)` and `setRangeLower()` called before the next `replot()` see the old range. Call `rescaleAxes()` to fit now, or read the range after the replot. The fit and `rescaleAxes()` both leave hidden plottables out of the range unless you pass `{ .onlyVisible = false }`; 2.x `rescaleAxes()` counted them. Showing or hiding a plottable does not refit by itself: the range stands until the next data change, as in matplotlib.

GPU-drawn lines are antialiased by multisampling whatever the flags say; change that with `setSampleCount()`.

A plottable with no pen of its own now draws in its rect's colour cycle instead of black, so two bar
series or two graphs in one rect no longer share a colour: the second takes the theme's second colour,
and a bar's fill takes the same colour as its outline, keeping the transparency it had. Fills between
lines come with a translucent band in the cycle colour unless a brush is given. The plottables that
take a colour are graphs, scatter plots, curves, bars, fills and histograms (one colour per column);
colour maps, 2D histograms, intervals, waterfalls, financial charts, statistical boxes and error bars
keep their own colours and take no index.
An explicit pen, brush or component colour still wins, and a plottable keeps the index it took when
another one is removed. `QCPTheme::setColorCycle()` replaces the ten colours for every plot that shares
the theme. `QCPLineOptions::width` sets a line's width without naming its colour:
`ax->line(x, y, { .width = 2_px })`.

## `[[nodiscard]]` results

The functions that answer something are `[[nodiscard]]`: `take()`/`takeAt()`, the `save...()` functions, `toPixmap()`, and the getters and queries. Code that ignores the answer still compiles, with a warning:

```{literalinclude} snippets/migrating.cpp
:start-after: // [migrating_nodiscard]
:end-before: // [/migrating_nodiscard]
:language: cpp
:dedent:
```

The actions whose only answer repeated a misuse report return `void`: `setLayer()`, `moveBelow()`,
`setParentAnchor()`, `addMember()`, `removeMember()`, `removeGraph()`, `removePlottable()`,
`removeItem()`, `removeAxis()`, `removeLayer()`, `removeRadialAxis()`, `setCurrentLayer()`,
`setComponentFill()`, `addToLegend()`, `removeFromLegend()`, `moveLayer()`, `removeAt()`, `remove()`,
`renameLane()` and `applyAxisRectGrid()`. A refusal is reported as misuse, and the state (`graphCount()`,
`layer()`, `elementCount()`, a handle, `hasItemWithPlottable()`) says whether it happened. Adding a
plottable that already has its legend row changes nothing, and is not misuse. The count returned by
`clearPlottables()`, `clearGraphs()` and `clearItems()` may be ignored. The creators that hand back what
they made (`addGraph()`, `addLayer()`, `addElement()`, `addAxis()`, `addItem()`, `fillBetween()`, …) are
not `[[nodiscard]]` either: dropping their handle is normal.

## Behaviour that changed

Most changes are confined to the new classes. A few touch existing code.

- **Item positions.** Items far outside the visible range no longer abort under Qt 6.11's checked integer rectangles. Pixel geometry of items uses floating point.
- **Axis labels.** An axis label longer than its axis is elided with "…" instead of being cut at both ends.
- **Log axes.** On a log axis spanning less than 1.6 decades, upstream falls back to linear ticks. NeoQCP puts the ticks on round mantissas (2, 5, ...) instead.
- **A scale brings its ticker.** `setScale()` installs the default ticker of its scale every time it is called: `QCPAxisTicker` for linear, `QCPAxisTickerLog` for log and `QCPAxisTickerSymlog` for symlog, and a colour scale's axis gets the same through `setDataScale()`. A `setTicker()` made before it is replaced, also by a scale equal to the current one (which still emits no `scaleChanged`); one made after it wins. `setDataScale()` is not a `setScale()` that way: an equal data scale changes nothing at all, the bar's ticker included, and a different one reaches the axis only if the axis is not already on it. Upstream left the ticker alone, so a log axis without a `QCPAxisTickerLog` drew linear ticks. `setFrame()` copies the scale to the second axes, so they get that ticker too, on a repeat call included. A scale the axis refuses installs no ticker: `defaultTicker()` is the hook a subclass overrides to say which ticker its scale brings, and the polar angular axis returns its fixed 30° one there.
- **Symlog ticks.** A symlog axis follows matplotlib's `SymmetricalLogLocator`: decades from the threshold outward on both sides plus zero, thinned to the tick count, and a linear sub grid inside the band, with both ends of the band marked. Unlike matplotlib, whose locator has a fixed budget of 15 ticks, the thinning step follows the axis' `setTickCount()`, so a range of many decades thins where matplotlib keeps every decade; a decade the thinning skips keeps a sub tick. A base without integer mantissas subdivides each gap linearly. `setScale(QCPScale::log(base))` now hands the log ticker any legal base, and both tickers stay bounded: a base of 1e6, of 2^40 or of 1.0001 over a range of ±1e250 costs a handful of ticks, where computing the ratio of the ends could overflow or enumerate millions of decades.
- **Rescale on linked axes.** An axis linked with no functions (`linkTo(source)`, and the top and right axes of `setFrame()`) and its source show one range, so `rescale()` on any of them, and `QCustomPlot::rescaleAxes()`, now fit the union of all their data and set it once on the source, as matplotlib's shared axes do. Upstream each axis fitted its own data and the last one rescaled won. A link through functions shows other units: its data does not widen the source. `rescale()` is no longer virtual; a subclass overrides `ownDataRange()`, the data range of one axis. `rescale()` and `QCustomPlot::rescaleAxes()` gained an overload that takes the margin, so a pointer to one of them needs `qOverload<bool>(&QCustomPlot::rescaleAxes)`.
- **An identity link shares the scale.** `linkTo(source)` with no functions (and `setFrame()`) now makes the follower take the source's scale and follow its changes; `setScale()` on the follower goes to the source. Upstream and in 6f each axis kept its own scale. A link through functions keeps its own scale, so a log axis showing a linear source's values goes through a link with explicit functions.
- **Identity links flatten.** `linkTo(source)` to an axis that follows another without functions links to that one's source, and an axis that drives such followers hands them to its new source, instead of refusing ("the source axis is linked itself" / "already drives a link"). Links through functions keep refusing chains.
- **Keyboard.** A key is a signal now. `QCustomPlot::keyPress(QKeyEvent*)` and `keyRelease(QKeyEvent*)` hand each key to your slots before the plot's own Delete handling (a rubber band in progress takes Escape first); a slot that calls `event->accept()` stops that handling and the key's propagation to the parent widget. The plot itself ignores the key it offers, so arrow keys still reach a scrolling parent until a slot takes them. If no slot takes a Delete or Backspace, every selected item then emits `QCPItem::deleteRequested()`; nothing is deleted for you. `QCPIntervals` takes its keys from its plot's signal and follows the plottable to another plot.
- **An item's `changed()` outlives the item it hangs from.** Deleting an item, or removing it from its plot, still reports the change to the items anchored to it: each of them emits `changed()` once the deleted item has let go, before the deferred free runs. A slot may delete them in turn, and the plot.
- **An anchor links items of one plot.** A position that takes its pixels from another item's anchor needs both items in the same plot; the write is refused, once, otherwise.
- **A legend icon draws in the icon box.** Every position in the context handed to `drawLegendIcon(QCPDrawContext&)` is relative to the icon rectangle: an `AxisRatio` spans the icon, a `QCP::Pixels` value counts from its top-left. An icon that holds no data position is drawn rather than skipped.
- **Fixed upstream bugs.** DPI scaling on macOS and Windows; a crash of the date-time ticker on Qt 6.10 and newer; a use-after-delete in `removeLayer()`.
- **A deleted axis rect takes what is drawn in it.** Deleting a `QCPAxisRect`, in a layout cell or an inset, now deletes the plottables whose coordinate system is that rect and the items whose positions name it — a position in plot coordinates on the rect, on one of its axes or on one of its systems — before its axes go. That is every item `plot.add()` placed while that rect was the plot's default one, unless all of its positions are pixels or viewport ratios. Such an item stays, and its clip falls back to the viewport, as it did before the rect ever existed: `plotLayout()->clear()` keeps a pixel watermark. 2.x left every item in the plot: a plottable with no area left printed a debug line and was skipped, and 3.0 before this milestone reported it as misuse, which stops a debug build. To keep an item across a rect's deletion, move its positions to another rect first. The grid's `setAxisRectGrid()` already behaved this way for a cell it drops.
- **Slots may remove their sender.** A slot connected to a NeoQCP signal can remove the object that emitted it: a plottable, an item, an axis rect, the legend or a colour scale, and the removal is quiet from any slot, the sender's own included; the plot itself may be deleted from a slot, preferably with `deleteLater()`. Upstream this often crashed, and so did a plain `delete` of the sender; that one still works, unannounced, and is reported as misuse when it happens while an operation is open. To make it safe, a few signals moved or went away:
  - Deleting a selection rect no longer emits its `canceled` signal. If your code resets its own drag state on `canceled`, also watch the rect's `destroyed` signal.
  - `setSelectionRect()` with the rect already in use does nothing. It used to delete and reinstall it.
  - `setSelectionRect()` refuses a rect made for another plot, or for none (`new QCPSelectionRect(nullptr)`), with a misuse report; the current rect stays. Make the rect with the plot that will use it.
  - A subclass of `QCustomPlot`, `QCPSelectionRect` or `QCPTextElement` that overrides `connectNotify()` must call the base one: it tells the plot that a slot may keep an input event, which the Python bindings rely on.
  - Deleting a `QCPColorScale` detaches the colour maps that use it, without a signal. Their `colorScale()` then returns `nullptr`.
  - A signal argument that points to an object arrives as `nullptr` when that object was deleted before the signal was delivered.
  - Removal is announced: `QCustomPlot::plottableRemoved()`, `QCustomPlot::itemRemoved()`, `QCPAxisRect::axisRemoved()`, `QCPLayout::elementRemoved()`, `QCustomPlot::layerRemoved()`, `QCustomPlot::plottableGroupRemoved()`, `QCustomPlot::barsGroupRemoved()` and `QCPPolarArea::radialAxisRemoved()` fire once per object, from the container that held it, after it has left every list and before it is freed. The object's `destroyed()` still comes later, with the deferred delete, and `take()` announces too. A plot being destroyed announces nothing; an axis rect removed with the graphs drawn in it announces each of them. 2.x had no such signal.
  - Removal frees later: the object is handed to `deleteLater()`, so its `destroyed()` fires once the operation that removed it has returned. 2.x freed it inside `remove()`. Code that watched `destroyed()` to know a removal was done watches the removed signal instead, or calls `QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete)` first. `~QCustomPlot` frees what is still pending, so a batch that removes and never returns to the event loop leaks nothing.
  - A plain `delete` is not announced: only the object's own `destroyed()` fires, as in 2.x. NeoQCP keeps the guards that let one work from a slot, and reports one made while an operation is open; the delete still works.
- **An impulse graph's value range holds its baseline.** An impulse `QCPGraph` reports value 0 as a sticky value like a `QCPBars` does, so its value range and every fit of it include 0 whatever the rescale margin is: on a linear or symlog value axis, data from 2 to 10 fits 0 to 10 even with `setRescaleMargin(0)`. A log value axis has no zero to keep and still fits the data, its stems running to the axis edge. Set `setLineStyle(lsLine)` or another style to fit the data alone.
- **Span dragging.** Dragging a `QCPItemSpan` or `QCPItemRSpan` moves its edges by the mouse movement in pixels, whatever the type of their positions. An edge placed in pixels used to move by the wrong amount. If the axis moves during the drag, the edge now stays under the pointer.
- **Native pinch.** A macOS pinch that the plot does not zoom on is left to the parent widget. It used to be swallowed.
- **Call order is screen order.** Painter-only content recorded after GPU content, a text or a painter callback in a recording, or a plain layerable added after a plottable, paints into a painter slice of its layer: a picture of the output submitted over that GPU content. A text recorded after a rect covers it on the screen as it already did in an export. A layer that holds a slice is not translated on a pan.
- **A label's math text.** `QCPItemText` measures and draws through the label renderer, which typesets `$...$`, and so do a label of `ax->text()` and an annotation. `setMathText(false)`, or `{ .mathText = false }` in the call, measures with the font's own metrics instead.
- **New axes are followed.** `QCPGraph`, `QCPColorMap`, `QCPHistogram2D` and `QCPHistogram` follow the scale and range of an axis given later with `setKeyAxis()` or `setValueAxis()`, not only the axes they were built with.
- **The first axis rect is the top-level one.** `axisRects()` lists the main layout's rects row after row, then nested rects breadth-first; upstream walked depth-first. With a hand-nested layout (a rect in a sub-grid at (0, 0), another rect at (1, 0)), `axisRect(0)`, the order of `axisRects()` and the rect `plot.add<...>()` puts a new plottable in are now the top-level rect at (1, 0), not the nested one.
- **Theme shortcuts copy a shared theme.** The seven `theme*` properties and their setters (`setThemeBackground()` and its six siblings) write into the plot's own theme. On a plot that shows a theme shared with other plots, they first copy that theme's values into the plot's own theme and make the plot use it, then set the value: the other plots and the shared theme keep theirs. `setTheme()` still shares the theme you pass; only the shortcuts copy.
- **A grid takes its sides.** `setAxisRectGrid()` aligns every column's left and right sides and every row's top and bottom sides through `QCPAlignmentGroup`s, whether the axes are shared or not. A rect that was in another alignment group keeps only the sides the grid does not use: the grid's group takes it out of the old one on those sides. A cross-plot group over a column or row (SciQLopPlots' `VPlotsAlign`, for example) therefore stops aligning the rects of a grid it no longer belongs to.

The classic plottables (`QCPCurve`, `QCPBars`, `QCPFinancial`, ...) keep their look, and their `setData()` and `addData()`. The container behind them is gone: see "The data container" below. Their solid lines are drawn by the GPU now; dashed lines and scatters still use `QPainter`. `QCPGraph` and `QCPColorMap` are not classic any more: see "One graph" and "One colour map" below.

The behaviours below belong to the new plottables only. Code that keeps using the classic ones is not affected.

- **Gaps.** `QCPGraph` and `QCPColorMap` detect missing stretches of data and leave them blank instead of joining them. 2.x only broke the line at NaN values. See {doc}`architecture/gap-detection`.
- **Asynchronous resampling.** `QCPGraph`, `QCPColorMap` and `QCPHistogram2D` do their heavy work on worker threads. The first picture of large data can come a moment after `replot()`.
- **Deferred data swap.** New data on a `QCPGraph` that is already on screen is shown after a short window (200 ms by default), not at once. Until then the graph reports the old data.
- **One redraw per burst of edits.** `addData()`, `setData()` and the removals of a `QCPGraph` ask for a redraw on the next event-loop pass. 500 calls in a row redraw once. Call `replot()` when you need the picture right after a call.
- **Busy state.** These plottables report `busy()` and emit `busyChanged()`. A plottable busy for long is drawn faded, with a ⟳ in its legend entry.

- **A wrong index is a misuse.** `plottable(i)`, `graph(i)`, `item(i)`, `layer(i)` and `axisRect(i)` past the last object, and `addGraph()` with axes of another plot, report a misuse, as `add<T>()` does, and still return an empty handle. 2.x printed a debug line.
- **The zero line.** The grid draws its zero line at 0 whenever the range has values on both sides of it. 2.x drew it only when a tick fell on 0.
- **Too many ticks.** A fixed or a very small tick step over a long range makes no ticks, with one warning, when there would be more than 10 000 of them. 2.x tried to make them all.
- **Legend of a graph with several columns.** The legend row of a `QCPGraph` shows only the components in `legendComponents()`. The bound columns of error bars leave it on their own; `setComponentInLegend()` changes that.
- **Empty data on a graph.** A data source with no rows keeps the components, with their names and styles. It used to reset their number.
- **Lane layouts.** `QCPLaneLayout` setters and `QCPIntervals::setCategoryOrder()` emit nothing, and restack nothing, when the value does not change.
- **First colour map frame.** `QCPColorMap` resamples one event-loop turn after it is shown or resized, not inside the paint. Exports still resample at once: an export of a map that is busy makes its image on the GUI thread, even when an older image is on screen.
- **The rescale calls take named options.** The flags are gone: a margin given alone was read as `true`, and `true` meant something else on a plot than on a graph.

  | 2.x | 3.0 |
  |---|---|
  | `plot->rescaleAxes(true)` | `plot->rescaleAxes()`: only the visible plottables, the default |
  | `plot->rescaleAxes(false)`, `axis->rescale(false)` | `rescaleAxes({ .onlyVisible = false })`, `rescale({ .onlyVisible = false })` |
  | `graph->rescaleAxes(true)`, `rescaleKeyAxis(true)` | `rescaleAxes({ .onlyEnlarge = true })`, `rescaleKeyAxis({ .onlyEnlarge = true })` |
  | `graph->rescaleValueAxis(false, true)` | `rescaleValueAxis({ .inKeyRange = true })` |
  | `colorMap->rescaleDataRange(true)`, `rescaleDataRange()` | `rescaleDataRange()`: always all the data as it is now, never bounds from earlier |
  | `colorScale->rescaleDataRange(false)` | `rescaleDataRange({ .onlyVisible = false })` |

- **`QCPPolarArea::rescale()` fits the axes, not graph after graph.** Two graphs on one radial axis are both in view, and the axis leaves its `rescaleMargin()`.
- **Rescaling the colours starts no binning.** `QCPHistogram2D::rescaleDataRange()` reads the counts that are there. It used to bin again when there were none. After you repaired a data source whose binning failed, call `refreshBinning()`.
- **A plottable of your own that waits for content.** When its `canProduceContent()` answers false, its last frame stays on screen only while it is busy. Call `setBusy(true)` while you prepare the new content, and `setBusy(false)` when it is ready. Without that, a layer whose plottables all have nothing to draw is cleared.
- **Contour segments.** `QCPContourExtractor::extract()` takes the source, the levels, a `View` of its cells (`wholeView()` is all of them) and `Options`. It returns whole lines in data units, one `ContourLine` per level with NaN between its pieces, and no longer separate segments.
- **Graph keys are sorted.** `QCPGraph::setData()` sorts unsorted keys, whatever the type of the numbers, unless `alreadySorted = true`.
- **Graph shape misuses.** A `QCPGraph::setData()` or `addData()` whose columns do not have one value per key, or whose keys are not finite, reports one misuse and changes nothing. 2.x truncated unequal data.
- **Length mismatches.** The `setData()` of `QCPBars`, `QCPCurve`, `QCPFinancial`, `QCPStatisticalBox` and `QCPErrorBars`, `QCPBars::addData()`, `QCPCurve::addData()`, `QCPFinancial::addData()`, `QCPStatisticalBox::addData()` and `QCPErrorBars::addData()`, and the `(keys, values)` constructor of a 1D plottable, report one misuse for unequal lengths and change nothing. So do `QCPAxisTickerText::setTicks()` and `addTicks()` with positions and labels. 2.x printed a debug line and truncated to the shortest.
- **Range `setData()`.** Those same `setData()` calls take any numeric range (`std::vector`, `std::span`, a view), as `QCPGraph::setData()` does; a `QVector` still works.
- **The graph needs less from its system.** `QCPGraph` requires only `capStraightSegments`, so a straight-segment coordinate system of your own hosts it. `QCPWaterfallGraph` still requires a rectangle and a straight key and is refused there.
- **`QCPGraph::addData()` and one-column `setData()`.** `addData()` appends to the rows of `setData()`; a view, a shared source and a waterfall refuse it. `setData(keys, values)` takes two ranges for a one-column graph.
- **A tracer can follow a graph component.** `QCPItemTracer::follow(target, component)` and `setComponent(component)` follow one column; the tracer is inert when the target or the component goes.

{doc}`performance` explains the asynchronous points and what they mean for code that reads results right after `setData()`.

## Coordinate systems

NeoQCP 3.0 draws every plottable and item through a `QCPCoordinateSystem`. The classic cartesian frame is one, a polar area is another, and your own subclass can be a third (see {doc}`coordinate-systems`). Most 2.x code is unchanged, but these points matter if you write a plottable or reach for axes through it:

- **`QCP::capStraightSegments`.** A graph or curve now needs only this capability, not a rectangle and a straight key. A custom system that keeps straight lines straight can host them. Every other plottable keeps the 2.x default (`capRectangular | capStraightKey`).
- **`keyAxis()` and `valueAxis()` can be null.** On a non-cartesian system, including a user system and a polar area, a plottable's and an item position's `keyAxis()`/`valueAxis()` return `nullptr`; 2.x pixel code must not assume an axis. Use `system()`, `keyAxisBase()` and `valueAxisBase()` to reach the axes on any system.
- **`requiredCapabilities()` is a stored mask.** It is no longer virtual: the last argument of the `QCPPlottable` constructors is the `QCP::Capabilities` mask, and every intermediate constructor forwards it. An out-of-tree plottable that overrode `requiredCapabilities()` must pass the mask to its base constructor instead; an old override hides the accessor and is ignored.
- **A refused plottable is inert.** A plottable whose system lacks a capability it needs is built but joins no layer and no list, with one misuse report. `QCustomPlot::add<T>()` returns an empty handle for it, and `add(std::unique_ptr)` refuses it before touching the object. A later `setSystem()` with a system that admits it makes it a normal member of the plot.
- **Layout elements stay in their plot.** Adding an axis rect or other layout element that belongs to another plot to this plot's layout is a misuse; the element stays in its old layout and plot. A layout that has no plot of its own refuses a plotted element for the same reason: attach the layout to the plot first, then fill it. Build a new element in the other plot instead of moving one.

## Getters return handles

Getters that hand out an object the plot owns now return a `QCPHandle<T>`, not a `T*`.
A handle is a weak pointer: `get()` and the conversion to `T*` read null once the object has left `T`, and calling through one that is empty, whose object was deleted, or whose object has left its type is fatal: `->` never answers a null pointer. `state()` names which of the four cases a handle is in (`Live`, `Unset`, `Gone`, `GoingAway`), and `read()` is the gate every setter uses: its `live()` is the object, non-null exactly for a live one, and `refused()` says the setter must stop.
A removed object reads `GoingAway` until Qt frees it: `if (h)`, `get()` and `h == nullptr` already answer "gone", while `h.object()` still names the object; ask that one to tell "never set" from "lost its object". A chained setter, `h.setLabel("x")`, is the quiet form in a slot a destructor runs: an object that is going away changes nothing and reports nothing, while a dead or empty handle is reported.
The members `xAxis`, `yAxis`, `xAxis2`, `yAxis2` and `legend` are handles too, under the same names.
{doc}`concepts` explains handles, and which getters stay raw.

A handle converts to `T*` by itself, so most 2.x code compiles as it is: `plot->xAxis->setRange(0, 1)`, `connect(plot->xAxis, ...)`, `if (plot->legend)`, `QCPAxis* a = rect->axis(QCPAxis::atBottom)`.
These patterns stop compiling:

| 2.x code | What to write |
|---|---|
| `auto* x = rect->axis(type);` | `auto x = ...` (a handle), or `auto* x = rect->axis(type).get();` |
| `QList<QCPAxis*> l = rect->axes();` | `QList<QCPAxis*> l = qcp::pointers(rect->axes());` |
| `QCOMPARE(rect->axes(), expected)` with a `QList<T*>` | `QCOMPARE(qcp::pointers(rect->axes()), expected)` |
| `list.contains(rect->axis(type))`, `list.removeOne(...)` on a `QList<T*>` | `list.contains(rect->axis(type).get())` |
| `cond ? rect->axis(a) : nullptr` bound to `auto*` | `.get()` inside the expression |
| a template that deduces `T*` from the getter | pass `.get()` |
| `QPointer<T> p = getter();` | `QPointer<T> p(getter());` |
| `qcpConnect(h, ...)` | `QObject::connect(h, ...)` |
| `QList<QCPHandle<QCPGraph>> l = plot->selectedGraphs();` | `auto l = ...;` a list of one kind now holds fluent handles (an element still converts to its plain handle) |
| `QList<QCPHandle<QCPPlottable>> l = plot->selectedPlottables();` | `auto l = ...;` a list of many kinds holds its element type's fluent handle (an element still converts to its plain handle) |

```{literalinclude} snippets/migrating.cpp
:start-after: // [migrating_handles]
:end-before: // [/migrating_handles]
:language: cpp
:dedent:
```

`qcpConnect` is gone.
Take a handle while its object is alive: a handle made from a pointer the plot already deleted reads freed memory (2.x matched such a pointer by address, 3.0 cannot), so never build one in a `destroyed()` slot or from a pointer that may be stale.
Setters take `const QCPHandle<T>&`, one object or a list: `setKeyAxis()`, `setValueAxis()`, `follow()`, `addToLegend()`, `setRangeDragAxes()`, `setRangeZoomAxes()` and the rest.
A raw pointer does not convert to a handle implicitly, so `setKeyAxis(axisPtr)` no longer compiles: pass a handle, or `QCPHandle<QCPAxis>(axisPtr)`.
Assigning a `T*` to an existing handle still works.
`delete handle` does not compile: call `handle.remove()`, or remove the object through the plot.
`bool alive = handle;` does not compile either: write `bool(handle)`. `if (handle)` and `!handle` work.
The graph list returns handles too: `graph(i)`, `addGraph()`, `selectedGraphs()`, `graphs()`.
A getter of a list returns the element type's fluent handle whenever that type has an ops class, like the getter of one object, so an element chains its setters: `axes()`, `axisRects()`, `selectedGraphs()`, `selectedAxes()`, `selectedLegends()`, `plottableGroups()`, `rangeDragAxes()` and `rangeZoomAxes()`, a rect's or an axis' `graphs()`, `plottables()` and `items()`, a system's `plottables()`, a plottable group's `members()`, a polar area's `graphs()` and `radialAxes()`, a colour scale's `colorMaps()`, a bars group's `bars()`, and the plot's and a layer's `selectedPlottables()`, `selectedItems()` and `children()`.
A list whose element type has no ops class keeps plain handles: `allAxes()`, `identityFollowers()`, `linkedFollowers()`, `elements()`, `areas()`, `systems()`, a legend's `selectedItems()`, a colour scale's `users()` and `dependentLayers()`.
Signals carry raw pointers, as before. The plot's click and double-click signals carry handles, and `tickerChanged()` and `labelRendererChanged()` carry the shared pointer.

Some getters hand out a part handle or a reference instead of a `QCPHandle`:
`QCPItem::positions()` and `anchors()` (lists of them), `parentAnchor()`, `selectionDecorator()`, `interface1D()`, the plottables' `dataSource()` and `histogram()`, and a colour map's `data()`.
The label renderers are shared: `setLabelRenderer()` and `QCPLabelRenderer::setDefaultRenderer()` take a `std::shared_ptr<QCPLabelRenderer>`, and `labelRenderer()`, `defaultRenderer()` and `QCPLatexLabelRenderer::instance()` return one, never null.
Write `axis->setLabelRenderer(std::make_shared<MyRenderer>())`. A null renderer gives the default one, not plain text: that is `QCPLabelRenderer::plainRenderer()`.
A part handle names the object that owns the part, so it reads the *current* part: after `setSelectionDecorator()` or `setData()` the same handle reaches the new one.
It has no implicit conversion to `T*`, so `QCPColorMapData* d = map->data();` no longer compiles: write `auto d = map->data();` or `map->data().get()`.
A plottable of your own that implements the 1D data interface now overrides the protected `doInterface1D()`, not the public `interface1D()`, which is not virtual any more and returns the handle.

## Ownership moves through unique_ptr

An object that leaves the plot or a layout moves out as a `std::unique_ptr`, and one that comes in moves in as one:

| 2.x code | What to write |
|---|---|
| `QCPLayoutElement* el = layout->takeAt(i);` (or `take(el)`) | `std::unique_ptr<QCPLayoutElement> el = layout->takeAt(i);` |
| the result of `takeAt()` or `take()` ignored | Nothing: the unique pointer is `[[nodiscard]]`, and dropping it deletes the element. |
| `addPlottable(new QCPGraph(...))` | `add(std::make_unique<QCPGraph>(...))`, or `add<QCPGraph>()` |
| `addElement(row, column, new QCPTextElement(plot, "title"))` | `addElement(row, column, std::make_unique<QCPTextElement>(plot, "title"))` |
| `legend->addItem(new QCPLegendItem(...))` | `legend->addItem(std::make_unique<QCPLegendItem>(...))` |
| a raw pointer kept beside the object handed to `add(std::unique_ptr)`, `addElement(std::unique_ptr)` or `addItem(std::unique_ptr)` | the handle they return: a refused object is deleted, so the raw pointer dangles. |
| `graph->setSelectionDecorator(new MyDecorator)` | `graph->setSelectionDecorator(std::make_unique<MyDecorator>())`; an empty pointer removes the decorator. |
| `map->setData(data, false)` | `map->setData(std::move(data))`, with `data` a `std::unique_ptr<QCPColorMapData>` |
| `map->setData(data, true)` | `map->setData(*data)`, which keeps a copy and leaves `data` the caller's |
| `rect->addAxis(type, existingAxis)` (injecting an axis) | nothing: `rect->addAxis(type)` makes the axis, and an axis is never handed in. |
| moving an element between cells by hand | `addElement(row, column, element)` with the handle a getter handed out. |

`QCustomPlot::take(handle)` is new: it hands a plottable, an item or a polar graph over the same way, without deleting it.
Axes and layers leave only through `remove()`, which deletes them.
{doc}`layout` covers the refused cases.

## One graph

NeoQCP 3.0 has one graph class, `QCPGraph`.
It is what the 3.0 previews called `QCPMultiGraph`: one key column, N value columns, an asynchronous resampler, and coordinate systems of your own.
The 2.x `QCPGraph` (a container of `QCPGraphData`) and the preview `QCPGraph2` are gone.
A graph with one column is the 2.x graph: `add<QCPGraph>().setData(keys, values)` still works, and so do `addGraph()`, `graph(i)`, `graphs()` and `selectedGraphs()`.
These patterns need a change:

| Before | What to write |
|---|---|
| `QCPMultiGraph` (a 3.0 preview class) | `QCPGraph`. The helper classes follow: `QCPGraphOps`, `QCPGraphPipeline`, `QCPLineComponent`. |
| `QCPGraph2` | `QCPGraph`. `setData()` and `setDataSource()` keep their calls; `viewData()` takes a `qcp::Keeper` as its last argument; the source is a `QCPSoADataSource`. |
| `graph->data()`, the shared `QSharedPointer<QCPGraphDataContainer>` | Nothing holds the container any more. Write with `setData()`, `addData()`, `removeDataBefore()`, `removeDataAfter()` and `removeData(from, to)`. Read with `dataSource()`. Share data between graphs with one source and `setDataSource()`. |
| `graph->setChannelFillGraph(other)` | `graph->axisRect()->fillBetween(graph, other, { .brush = brush })`. The graphs must share the key axis; their value axes may differ. 2.x took the graph's brush, so pass it here. |
| `tracer->setGraph(graph)`, `setGraphKey(key)`, `graph()`, `graphKey()` | `tracer->follow(target, component)`, `setKey(key)`, `target()`, `key()`. `target` may be a `QCPGraph`, a `QCPCurve` or a `QCPPolarGraph`. |
| `tracer->setLineGraph(graph, component)` | `tracer->follow(graph, component)`. |
| `graph->setComponentFillBetween(a, b, brush)` (a 3.0 preview) | `graph->axisRect()->fillBetween(graph, graph, { .brush = brush, .firstComponent = a, .secondComponent = b })`. |
| `graph->setComponentFillToGraph(a, other, b, brush)` (a 3.0 preview) | `graph->axisRect()->fillBetween(graph, other, { .brush = brush, .firstComponent = a, .secondComponent = b })`. |
| `QCPGraph::LineStyle` | The same names: `QCPGraph::lsLine` and the others compile as before. |
| A graph that drew with `QCPGraph2::setScatterColorValues()` | `setColorValues()` and `setGradient()`. |
| `QCPGraph2::setScatterMaxPoints()` | Removed with the class. A graph draws one marker where many points share a pixel, so it needs no limit. |

Behaviour that changed:

- **Default pen.** Column *i* of a new graph takes colour *i* of the palette, with a cosmetic pen (width 0). A graph with one column is drawn in the palette's first colour, a blue close to 2.x's. Call `setPen()` for another look.
- **Shape misuses.** Keys and values of different lengths, and a NaN key, are misuses: the call reports one and changes nothing. 2.x truncated unequal data and let NaN keys through. `removeData()`, `removeDataBefore()` and `removeDataAfter()` at a NaN key are misuses too; under the default handler a debug build aborts.
- **Sorting.** `setData()` sorts unsorted keys, unless `alreadySorted = true`. Arrays given to `viewData()` must come sorted.
- **Selection.** A selected graph draws its selected segments with each column's selected pen (the column's pen, 1.5 pixels wider). When you style the selection decorator or set one of your own, its pen, brush and marker style draw them instead. Markers of a selected segment take the selected pen as their outline. The selection type works as in 2.x: with the default `stWhole`, a click selects the whole graph and a click with the multi-select modifier deselects it.
- **Hit details.** `selectTest()` hands a graph's hit back as a `QVariantMap` with `componentIndex` and `dataIndex`, not as a `QCPDataSelection`. `details.value<QCPDataSelection>()` gives an empty selection. Read the row with `qcp::hitDataIndex(details)`, which takes either form.
- **Legend.** The row of a graph with one column shows the graph's name, unless you named the column yourself. A graph without data shows its pen next to its name.
- **Logarithmic value axis.** A fill to a value the axis cannot place, and the baseline of impulses, go to the range bound nearer zero.
- **Brushes.** `setBrush()` fills every column without a fill down to zero, and recolours the fills to a constant. A fill between two lines is a `QCPFillBetween` with its own brush: `setBrush()` on either graph leaves it alone.
- **Fills between lines.** A fill between two lines or two components is a plottable of its own, made by `axisRect()->fillBetween()`. It stays when a line is deleted, drawing nothing until `setLines()` names live lines again. A fill is not tinted by its line's selection: 2.x drew the selected part of a channel fill with the owner's selection brush, and a `QCPFillBetween` keeps its own brush over the whole band.
- **Removing points.** `removeData(from, to)` includes both bounds, so `removeData(key, key)` removes the points at that key. 2.x removed nothing when both were equal.
- **Equal values.** `setPen()` with the pen the graph already has does not repaint.
- **Data changes.** `dataChanged()` is no longer public on `QCPGraph`, `QCPWaterfallGraph`, `QCPColorMap` and `QCPHistogram2D`. A viewed buffer stays still while it is shown: fill a second buffer and call `viewData()` on it. The new `dataCommitted()` signal announces new data reaching the model; `afterReplot()` says when the screen has drawn it.
- **Edits from Python of a shared source.** C++ code can give a graph a growable source of its own with `setDataSource()`. When Python then calls `addData()` or removes rows on that graph, the graph copies the rows and edits its copy. It was refused before. Rows that the C++ code adds to its source later do not show on that graph any more. In C++, such an edit is still refused.
- **New virtual.** `QCPPlottable::assignSelection(const QCPDataSelection&)` is a new protected virtual, called when the selection is set. A plottable of your own that has a method of that name must rename it.

## One colour map

NeoQCP 3.0 has one colour map class, `QCPColorMap`.
It is what NeoQCP 2 called `QCPColorMap2`: arrays or cells, resampled on a worker thread.
`data()` and the rest of `QCPColorMapData` take typed cells and extents; see "Cells and drag axes" below.

| 2.x, or a NeoQCP 3.0 preview | 3.0 |
|---|---|
| `QCPColorMap2` | `QCPColorMap`, with the same calls |
| `setData(QCPColorMapData*, bool copy)`, `setData(std::unique_ptr<QCPColorMapData>)` | `setData(cells)`, which takes a `QCPColorMapData` and copies no number |
| Writing through `data()->rawData()` | fill a `QVector<double>`, move it into a `QCPColorMapData` and hand that to `setData()`. `rawData()` is read-only |
| `updateLegendIcon()` | nothing: the legend shows the gradient |

If you used the 2.x `QCPColorMap`:

- **Sharp cells.** `interpolate` is off by default. Call `setInterpolate(true)` to smooth the picture as before.
- **An empty start.** A new map has no cells and draws nothing. It had 10 by 10 cells at zero.
- **Log axes are right.** A cell is drawn at its own coordinate on a log axis. The 2.x picture stretched the whole grid evenly.
- **NaN cells are transparent** by default. 2.x gave them any colour until you called `setNanHandling()`, which still works.
- **One update per replot.** The picture follows the cells at the next replot, once its job is done. An export shows them at once.
- **Clicks** select on the whole picture, with the outer half cells.

If you used `QCPColorMap2`:

- **Whole outer cells.** The picture goes half a cell beyond the outer centres. `setTightBoundary(true)` ends it at the centres, as before. The axes still fit the centres.
- **Log-spaced columns** on a log key axis are not taken for gaps any more.
- **No stripes between uneven cells.** Rows or columns that are not evenly spaced meet halfway. On a linear axis they used to leave blank stripes.
- **Averages on a log axis.** A pixel averages the cells that lie in it as the axis shows it. It used to take some of its neighbour's.
- **`getValueRange()`** with a key range outside the data finds nothing.
- **The data locator** finds nothing in a gap.
- **`QCPColorScale::colorMaps()`** lists every colour map. It left `QCPColorMap2` out.

## Data from a worker thread

Only the GUI thread may touch a plot. Make `setData()`, `addData()` and every other call on a graph from the GUI
thread. Only some overloads refuse a wrong thread: the others do not check it.
A worker sends its data through the `feed()` of the plottable instead: each call is queued and runs on the
GUI thread. {doc}`graphs` explains it.

## Non-owning data takes a keeper

Data sources that view buffers no longer take an optional `std::shared_ptr<const void>` as a guard.
The guard parameter is gone.
Every non-owning path now requires a `qcp::Keeper` as its last argument: `viewData()` and `viewRowMajorData()` on `QCPGraph`, `QCPColorMap` and `QCPHistogram2D`, the `QCPRowMajorDataSource` constructor, and the SoA source constructors when any of their containers views memory.
Pass the owner as the keeper, or `qcp::unowned` for a buffer that outlives the plot. `qcp::keep(owner1, owner2)` holds several owners.
A SoA source whose containers all own their storage takes no keeper.

## Properties, change signals and bindings

Every property you can set has a change signal, `xChanged(T)`, carrying the new value.
So every such property can be bound from C++, with Qt's property bindings.

Bind with `QBindable<T>(object, "name")`.
There are no `bindableX()` accessors.
Inside a binding, read a property with `value()`: that is what makes it a dependency.

```{literalinclude} snippets/migrating.cpp
:start-after: // [migrating_bindings]
:end-before: // [/migrating_bindings]
:language: cpp
:dedent:
```

A binding writes through the setter, like a call.
A setter that refuses a value refuses it from a binding too.
A plain write does not break a binding: `setLabel("x")` on a bound label sets it, and the next change of a
dependency writes over it.

Change signals are deferred, like every NeoQCP signal.
They arrive once, after the operation that caused them, not in the middle of it.
A write of an equal value sends nothing.

A binding must not keep a `QBindable` of another object.
That `QBindable` dies with its object.
A binding that captured one crashes on its next evaluation once the object is deleted.
Hold the source by `QPointer` instead, and build a fresh `QBindable` inside the binding:

```{literalinclude} snippets/migrating.cpp
:start-after: // [migrating_binding_guarded]
:end-before: // [/migrating_binding_guarded]
:language: cpp
:dedent:
```

A few more things to know:

- **A pointer that goes null on its own has no signal.** A plottable's axes, an error bar's data plottable and a tracer's target are held weakly. When the target is deleted, the property reads null, but its change signal does not fire. The target's `destroyed()` is the notification.
- **Deleting the plot from a `destroyed()` slot is safe.** NeoQCP delivers nothing through its own signals while the plot is being destroyed, and a plottable or an item is unlisted and un-parented before it is deleted, so a slot never sees half a plot and nothing is freed twice. Qt's own `QObject::destroyed` still arrives; a call into the dying plot from such a slot answers quietly and changes nothing, whether it adds or removes: a dying object neither takes nor is taken. The same holds for a part whose destructor has started (`isBeingDestroyed()`), against a live plot or a dying one.
- **A late connect can miss one change.** NeoQCP queues a change signal only if something listens at that moment. A slot connected after the write, but before delivery, does not get that change. Read the property once when you connect.

## New classes

These do not exist upstream. You do not need them to migrate, but they are where most of the speed and new features are.

Plottables:

- <a href="api/classQCPGraph.html">QCPGraph</a> is rebuilt: one key column and any number of value columns, from your own containers in their own numeric type, without copying. Resamples large data on a worker thread. Each component has its own pen, name and selection. Can colour lines by a scalar, fill under a component or between two, and draw error bars. See {doc}`graphs` and the next section.
- <a href="api/classQCPWaterfallGraph.html">QCPWaterfallGraph</a>: a `QCPGraph` that stacks its traces with offsets, optionally normalised.
- <a href="api/classQCPColorMap.html">QCPColorMap</a> is rebuilt: it reads your own arrays without copying, or a grid of cells as before, and resamples them on a worker thread. It leaves gaps blank, follows log axes, and draws contour lines with labels on the GPU. See {doc}`colormaps` and "One colour map" above.
- <a href="api/classQCPHistogram2D.html">QCPHistogram2D</a>: bins a point cloud into a colour map, on a worker thread, with contour lines.
- <a href="api/classQCPHistogram.html">QCPHistogram</a>: a 1-D histogram of every column of a data source, on shared bins, binned on a worker thread. See {doc}`plottables`.
- <a href="api/classQCPIntervals.html">QCPIntervals</a>: a timeline of intervals on lanes, editable with the mouse and the keyboard. See {doc}`plottables`.

Data sources, for the zero-copy plottables: `QCPSoADataSource`, `QCPRowMajorDataSource`, `QCPSoADataSource2D`, and their abstract bases.

Items and overlays:

- <a href="api/classQCPItemSpan.html">QCPItemSpan</a> (vertical or horizontal) and `QCPItemRSpan`: shaded key, value or rectangular ranges, drawn on the GPU, draggable. See {doc}`items`.
- <a href="api/classQCPItemRichText.html">QCPItemRichText</a>: an item showing HTML text in a rounded box.
- <a href="api/classQCPOverlay.html">QCPOverlay</a>: a message banner over the plot, from `QCustomPlot::overlay()`.

Look and text:

- <a href="api/classQCPTheme.html">QCPTheme</a>: named colours for background, foreground, grid, selection, legend and more, with `light(owner)` and `dark(owner)` presets that the owner keeps. `QCustomPlot::setTheme()` applies one and follows its changes. A colour nobody set follows the theme, at any time and in any order of calls; a colour you set stays. The colours are also Qt properties you can set from a style sheet. See {doc}`styling`.
- LaTeX in labels: axis labels, legend entries, titles and text items typeset any `$...$` span. `QCPAxis::setLabelRenderer()` and `QCPLabelRenderer::setDefaultRenderer()` swap the typesetter. Build with `-Dwith_latex=false` to leave it out.
- New colour gradients: `gpViridis`, `gpMagma`, `gpInferno`, `gpPlasma`, `gpCividis`, `gpTurbo` and `gpCoolwarm`.

Plot-wide settings:

- `setDataSwapDebounceMs()`, `setDataSwapMaxWaitMs()`: timing of the deferred data swap.
- `QCustomPlot::setMaxPipelineThreads()` and `maxPipelineThreads()` (static): size of the process-wide worker pool shared by every plot's pipeline.
- `setSkipReplotsWhenHidden()`: skip painting while the widget is hidden.
- `QCPLayerable::setMouseTransparent()`: let clicks pass through a layerable.

## Removed APIs

| Removed | Use instead |
|---|---|
| `QCustomPlot::setOpenGl()`, `openGl()` | nothing: the GPU is always used |
| `QCPPaintBufferGlPbuffer`, `QCPPaintBufferGlFbo` | nothing: `QCPPaintBufferRhi` is used internally |
| `QCustomPlot::paintEvent()` override | items, layers or `overlay()` |
| qmake project files, the amalgamated source | the Meson build |
| Qt 4 / Qt 5 compatibility code | Qt 6.7 or newer |
| Overriding `QCPItem::draw(QCPPainter*)` (it is final) | override `draw(QCPDrawContext&)` and record what the item draws |
| Overriding `QCPPlottable::draw(QCPPainter*)` or `drawLegendIcon(QCPPainter*, const QRectF&)` (both final) | override `draw(QCPDrawContext&)`, and `drawLegendIcon(QCPDrawContext&)` for an icon of its own; `context.painter()` keeps painter code no command expresses |
| `QCPPlottable1D::drawPolyline()`, `QCPPlottable::applyFillAntialiasingHint()`/`applyScattersAntialiasingHint()`, `QCPSelectionDecorator::applyPen()`/`applyBrush()` | record through `draw(QCPDrawContext&)`; inside a `context.painter()` callback, set the pen, brush and antialiasing on the painter directly |
| Overriding `QCPStatisticalBox::drawStatisticalBox()` | override `draw(QCPDrawContext&)` |
| `QCPPlottableLegendItem::getIconBorderPen()` | `legendIconBorderPen()`, on every legend row |
| `QCPPolarAxisAngular` as a layout element (`addElement`, its background, inset layout, drag and wheel, `addRadialAxis`, `add<QCPPolarGraph>`) | `QCPPolarArea`, which owns the angular axis, the radial axes and the grid |
| `QCPPolarAxisRadial::ScaleType`, the polar axes' `SelectablePart(s)`, `rangeDrag`/`rangeZoom` | `QCPScale`, `QCPAxisBase::SelectablePart(s)`, `rangeDraggable`/`rangeZoomable` |
| Overriding `QCPAxisBase::scaleTypeWillChange(ScaleType)` and `scaleTypeDidChange()` | override `scaleWillChange(const QCPScale&)` (return false to refuse the scale) and `scaleDidChange()`; an old override that does not say `override` still compiles and is never called |
| Overriding `QCPPlottable::axesChanged()` (NeoQCP 3.0 preview) | override `systemDidChange()`: a plottable now moves between coordinate systems |
| Overriding `QCPPlottable::systemChanged()` (NeoQCP 3.0 preview) | override `systemDidChange()`: `systemChanged(QCPCoordinateSystem*)` is now the `system` property's signal |
| `QCPGraph2`, `QCPMultiGraph`, `QCPGraph::data()` (NeoQCP 3.0 preview) | see "One graph" above |
| `QCPPolarArea::removeGraph(graph)` | `plot.remove(graph)`: the plot owns polar graphs; the area no longer deletes them |
| A ratio position on a polar area (`ptAxisRectRatio`, NeoQCP 3.0 preview): a fraction of the angle and of the radius | Fractions of the area's bounding rect. An item joins the area with `area->add<QCPItem...>()`; `text()`, `annotation()` and `arrow()` make the common ones |
| `QCPPolarLegendItem`, `QCPPolarGraph::addToLegend`/`removeFromLegend` (polar overloads) | the plottable ones: a polar graph has a `QCPPlottableLegendItem` row |
| `QCPCoordinateSystem::ratioTransform()`, `frameRatioTransform()` (NeoQCP 3.0 preview) | `QCPArea::ratioTransform()`: the ratio space belongs to the area |
| `setRangeZoomFactor` on each radial axis | `QCPPolarArea::setRangeZoomFactor` (one factor for the area) |
| String-based connections naming `QCPAxis::ScaleType` or `QCPAxis::SelectableParts`, such as `SIGNAL(scaleTypeChanged(QCPAxis::ScaleType))` | pointer-to-member `connect` (`&QCPAxis::scaleChanged`), or spell the type `QCPScale`: a scale is a value now |
| `QCPAxisBase::ScaleType`, `setScaleType()`, `scaleType()`, `scaleTypeChanged()` and the `scaleType` property | `QCPScale` and `setScale()`/`scale()`/`scaleChanged()`/the `scale` property: `setScale(QCPScale::log())`. Gradients and ranges are not touched; `setScale()` installs the scale's default ticker on every call, so a `setTicker()` after it wins and one before it is replaced (a scale equal to the current one changes nothing else and emits nothing) |
| `setDataScaleType()`, `dataScaleType()`, `dataScaleTypeChanged()` and the `dataScaleType` property on a colour scale or a colour-mapped plottable | `setDataScale()`, `dataScale()`, `dataScaleChanged()` and the `dataScale` property, taking a `QCPScale`: `setDataScale(QCPScale::log())` |
| `QCPColorGradient::color(value, range, bool logarithmic)` and the `bool logarithmic` argument of its `colorize()` overloads | the same calls with a `QCPScale` (linear by default): `color(value, range, QCPScale::log())` |
| `ViewportParams::keyLogScale` and `valueLogScale` | `ViewportParams::keyScale` and `valueScale`, both `QCPScale` |
| `QCPDataSource::linesInData(..., bool logKeys, bool cacheGaps)`, its overrides, and `qcp::algo::linesInData(..., bool logKeys)` | the same calls with a `QCPScale`: `linesInData(column, begin, end, pixelsPerKey, indices, axis->scale(), cacheGaps)`. The buckets are equal key spans on a linear scale, equal decades on a log one (`pixelsPerKey` then counts pixels per decade), equal scale spans on any other |
| `qcp::algo2d::resample(..., bool yLogScale, bool zLogScale, ...)` and `ResampleCache::yLog` | a `QCPScale` for the rows and one for the colour values (`QCPScale::log()`, `QCPScale()`), and one for the columns, all in a `ResampleOptions`: `resample(src, begin, end, xRange, yRange, width, height, { .yScale = QCPScale::log(), .gapThreshold = 2 }, cache)`. Every option has a default |
| `qcp::algo::bin2d(..., bool keyLog, bool valueLog)`, `bin1d(..., bool log)`, `binEdges(..., bool log)`, `expandIfFlat(range, bool log)`, `binWidths(..., bool log)`, `BinAxis::make(..., bool log)` and `Histogram1D::log` | the same with a `QCPScale` (linear by default), and `Histogram1D::scale`: `binEdges(QCPRange(1, 1000), 3, QCPScale::log())` |
| `QCPPlottable::mKeyAxis`, `mValueAxis` (protected members, now private) | in a subclass, the protected `keyAxisRaw()`/`valueAxisRaw()` (raw pointers, for per-point code) or `system()`; from outside, `keyAxis()`/`valueAxis()` (handles). All are null on a non-cartesian system |
| `QCPItemPosition::mKeyAxis`, `mValueAxis`, `mAxisRect` (protected members, now private) | the position's `keyAxis()`/`valueAxis()`/`axisRect()` (handles) or `system()`/`area()`. A one-axis position (`setAxes(nullptr, axis)`) keeps its axis and has no system; on a non-cartesian system the axes are null, and `axisRect()` is null on an area that is not an axis rect |
| `QCPMarginGroup`, `QCPLayoutElement::setMarginGroup()`/`marginGroup()`/`marginGroups()` | `QCPAlignmentGroup::create({ a, b }, sides)`. Membership is per side, so one element can be in a left/right group and in a top/bottom group: `a->setMarginGroup(QCP::msLeft, g); b->setMarginGroup(QCP::msLeft, g);` becomes `QCPAlignmentGroup::create({ a, b }, QCP::msLeft);`. A group lines up inner edges instead of making margins equal; for elements in one column or one row this is the same. Stacked rows grouped on their top and bottom sides too (`msAll`) have no port: group their left and right sides only, and set the top and bottom margins by hand if they must match |
| `QCPLayoutElement::alignmentGroup()` (3.0 preview, one group per element) | `alignmentGroup(side)`: an element holds one group per side |
| `QCPItemSpan`/`QCPItemRSpan` `setPen()`, `setSelectedPen()`, `pen()`, `selectedPen()` and the `pen`/`selectedPen` properties | nothing: a span never drew its pen. It has no pen, so `handle.setPen(...)` on a span handle no longer compiles. Use `setBorderPen()`/`setSelectedBorderPen()` for the edge lines and `setBrush()` for the band |
| `QCPPlottable::keyPress(QKeyEvent*)`, the virtual a plottable consumed a key through | connect to `QCustomPlot::keyPress`, and call `event->accept()` to take the key; `QCPIntervals` does its own through its plot's signal |
| `QCPIntervals::pixelOf()` returning a `QPointF` with sentinels before layout or without a key axis | returns `std::optional<QPointF>`, empty when it cannot know; `dataPixelPosition()` still returns a `QPointF` |
| `QCPItem::createAnchor(const QString&, int anchorId)` and the items' `AnchorIndex` enums | `createAnchor(name, std::function<QCP::Position()>)`, lambda over the maths; an anchor is addressed by name |
| `QCPItem::anchorPixelPosition(int)` | the function the anchor was created with; a consumer still asks the position that hangs off it `pixelPosition()` |
| `QCPItem::dataExtent()` | `dataRect()`; a subclass overrides the protected `indexExtent()` |
| `QCPItemAxisTag::setFormat(const QString&)` (NeoQCP 3.0 preview) | `setFormat(QCP::NumberFormat { .format = 'f', .beautiful = false, .multiplyCross = false })`: one typed format that keeps the beautiful powers and multiplication cross |
| `QCPAxisRect::setupFullAxesBox(bool)` | `setFrame()`: four visible axes, the top and right ones taking the bottom and left ones' range, scale, ticker and format, without tick labels, and linked to them. The ranges are linked whatever the call, where `setupFullAxesBox()` left them apart. `setFrame({ .ticks = false, .grid = false })` draws a bare frame: a frame around axes whose ticks you turned off is `setFrame({ .ticks = false })`. A `ticks` field left at `true` leaves the axes as they are; `false` calls `setTicks(false)` on all four, which stops the ticks and their labels being drawn (the `tickLabels()` property still reads true) |
| Overriding `QCPItem::mousePressEvent(QMouseEvent*, ...)`, `mouseMoveEvent`, `mouseReleaseEvent`, `mouseDoubleClickEvent` | the same four taking a `QCPMouseEvent*`; the `QMouseEvent` ones are `final` |
| The optional `std::shared_ptr<const void>` data guard of `QCPSoADataSource`, `QCPSoADataSource2D` and `QCPRowMajorDataSource`, and `viewData()`/`viewRowMajorData()` without a keeper | the same calls with a `qcp::Keeper` as the last argument: the owner of the buffer, `qcp::keep(owners...)`, or `qcp::unowned` for a buffer that outlives the plot. A SoA source whose containers all own their storage takes no keeper |
| `QCustomPlot::saveBmp()` | `saveRastered(fileName, "BMP", options)` |
| `QCPFinancial::timeSeriesToOhlc()` | bin the series into open/high/low/close rows yourself and give them to `setData()`, or pass the columns to `setData(keys, open, high, low, close)` |
| `QCPAxisTickerTime` | for durations below a day, `QCPAxisTickerDateTime` with `setDateTimeSpec(Qt::UTC)` (or `setTimeZone(QTimeZone(QTimeZone::UTC))`) and a `"hh:mm:ss"` format; otherwise a `QCPAxisTicker` subclass |
| `QCPSelectionDecoratorBracket` | subclass `QCPSelectionDecorator` and override `drawDecoration(QCPPainter*, QCPDataSelection)` for a decoration of your own |
| Item creation mode: `QCustomPlot::setItemCreator()`, `setItemPositioner()`, `setCreationModeEnabled()`, `setCreationModifier()`, `itemCreated()`, `itemCanceled()` and `QCPItemCreationState` | a Qt event filter on the plot that adds the item on the press, changes it on the moves and answers `true`, so that the plot does not pan: see "Draw an item with the mouse" in {doc}`items`. A slot on `mousePress` comes after the plot has taken the press |

Everything else in the public API of QCustomPlot 2.1.1 is still there. The polar classes were a 2.1 tech preview; their changes are listed above.

## Renamed types and enum classes

The enums NeoQCP added are `enum class`, so their values carry the enum name and no prefix:

| Old | New |
|---|---|
| `QCPGraphComponent` | `QCPLineComponent` |
| `TestMultiGraph`, `TestMultiDataSource` (test suites) | `TestGraph`, `TestMultiColumnSource` |
| `QCPIntervals::hpNone`, `hpEmpty`, `hpBody`, `hpLeftEdge`, `hpRightEdge` | `QCPIntervals::HitPart::None`, `Empty`, `Body`, `LeftEdge`, `RightEdge` |
| `QCPIntervals::emMove`, `emResize`, `emChangeLane`, `emCreate`, `emDelete` | `QCPIntervals::EditMode::Move`, `Resize`, `ChangeLane`, `Create`, `Delete` (same flag values) |
| `QCPIntervals::snNone`, `snEdges`, `snStep`, `snTimes` | `QCPIntervals::SnapMode::None`, `Edges`, `Step`, `Times` |
| `QCPIntervals::stBars`, `stWave` | `QCPIntervals::Style::Bars`, `Wave` |
| `QCPIntervals::skNone`, `skTime`, `skCategory` | `QCPIntervals::StackMode::None`, `Time`, `Category` |
| `QCPHistogram::sBars`, `sStep` | `QCPHistogram::Style::Bars`, `Step` |
| `QCPLaneLayout::plStrip`, `plLanes` | `QCPLaneLayout::Placement::Strip`, `Lanes` |
| `QCPWaterfallGraph::omUniform`, `omCustom` | `QCPWaterfallGraph::OffsetMode::Uniform`, `Custom` |
| `QCPItemSpan::hpNone`, `hpFill`, `hpLowerEdge`, `hpUpperEdge` | `QCPItemSpan::HitPart::None`, `Fill`, `LowerEdge`, `UpperEdge` |
| `QCPItemRSpan::hpNone`, `hpFill`, `hpLeft`, `hpRight`, `hpTop`, `hpBottom` | `QCPItemRSpan::HitPart::None`, `Fill`, `Left`, `Right`, `Top`, `Bottom` |
| `QCPOverlay::Info`, `Warning`, `Error` | `QCPOverlay::Level::Info`, `Warning`, `Error` |
| `QCPOverlay::Compact`, `FitContent`, `FullWidget` | `QCPOverlay::SizeMode::Compact`, `FitContent`, `FullWidget` |
| `QCPOverlay::Top`, `Bottom`, `Left`, `Right` | `QCPOverlay::Position::Top`, `Bottom`, `Left`, `Right` |
| `QCPPipelineScheduler::Fast`, `Heavy` | `QCPPipelineScheduler::Priority::Fast`, `Heavy` |

In Python the members named `None` are `None_`: `None` is a keyword, so shiboken renames them. That is
`QCPIntervals.HitPart.None_`, `QCPIntervals.SnapMode.None_`, `QCPIntervals.StackMode.None_`,
`QCPItemSpan.HitPart.None_` and `QCPItemRSpan.HitPart.None_`.

## Rows are `qsizetype`

Row indices, counts of points and hit details are `qsizetype`, so selections and clicks work past
`INT_MAX` rows. The `INT_MAX` limit left `docs/limits.md`.

| Before | Now |
|---|---|
| `QCPDataRange` constructors, getters, setters and `adjusted()` take and return `int` | `qsizetype` |
| `QCPDataRange::length()` | `size()`, which said the same |
| `QCPDataSelection::dataPointCount()`, `dataRangeCount()`, `dataRange()`, `contains()` use `int` | `qsizetype` |
| `QCustomPlot::plottableClick/plottableDoubleClick(plottable, int dataIndex, event)` | `(const QCPHandle<QCPPlottable>&, QCPDataPoint point, QMouseEvent*)` |
| `QCustomPlot::plottableAt(pos, onlySelectable, int* dataIndex)` | `QCPDataPoint* point` |
| `QCustomPlot::itemClick/itemDoubleClick(QCPItem*, event)`, `axisClick/axisDoubleClick(QCPAxis*, ...)`, `legendClick/legendDoubleClick(QCPLegend*, QCPLegendItem*, event)` | the first objects are `QCPHandle` handles; the legend item is a `QCPHandle<QCPLegendItem>`, empty on the legend frame |
| `QCPPlottable *plottable` from a click signal, then `plottable->...` | still works through the handle, and a queued slot sees a deleted object as an empty handle |
| Graph hit details store `dataIndex` as `int` | `qlonglong` (read with `toLongLong()` or `qcp::hitDataIndex()`) |


## Base classes drop "Abstract"

### The data container

`QCPDataContainer` and its aliases (`QCPCurveDataContainer`, `QCPBarsDataContainer`...) are gone, with the `data()` that handed it out.
Curves, bars, candles, box plots, polar graphs and your own `QCPPlottable1D<D>` read their rows from a data source, as a graph does.

| Before | What to write |
|---|---|
| `bars->data()->add(rows)`, `data()->set(rows)` | `bars->addData(rows)`, `bars->setData(rows)` |
| `data()->removeBefore(key)`, `removeAfter(key)`, `remove(from, to)`, `remove(key)` | `removeDataBefore(key)`, `removeDataAfter(key)`, `removeData(from, to)`, `removeData(key, key)` |
| `data()->clear()` | `setData()` with empty arrays |
| `data()->at(i)`, a loop from `constBegin()` to `constEnd()` | `at(i)`, by value, and `for (const QCPBarsData& row : bars->rows())` |
| `data()->findBegin(key)`, `size()`, `keyRange()`, `valueRange()` | the same calls on `rows()`; `findBegin()` and `dataCount()` are on the plottable too |
| `data()->begin()`, to change rows in place | read `rows()`, change a copy and give it to `setData()` |
| `setData(other->data())`, to share the data | `setDataSource(source)` with one source on both plottables, or `setData(other->rows())` for a copy |
| `errorBars->data()`, `setData(QSharedPointer<QCPErrorBarsDataContainer>)` | `at(i)`, `dataCount()`, `setData(errorMinus, errorPlus)`, `addData()` and `removeFirst(n)` |
| `QCPStatisticalBoxData::outliers` | `box->outliers(key)`, and the last argument of `addData()` |

- **Keys must be finite.** A row with a NaN or infinite sort key is a misuse: the call reports it and changes nothing. The other values may still be NaN.
- **Equal keys.** Rows with the same key keep the order they came in, also when they come in several calls. In 2.x a row added alone went before the ones with its key.
- **Row types.** The row of your own plot type needs one constructor that takes its numbers as `double`, sort key first. All of them are stored as `double`.

The base classes of the 3.0 line lose the word. No alias is kept: rename the name in your code.

| Old | New |
|---|---|
| `QCPAbstractPlottable` | `QCPPlottable` |
| `QCPAbstractPlottable1D` | `QCPPlottable1D` |
| `QCPAbstractItem` | `QCPItem` |
| `QCPAbstractLegendItem` | `QCPLegendItem` |
| `QCPAbstractLine` | `QCPLine` |
| `QCPAbstractColorMapped` | `QCPColorMapped` |
| `QCPAbstractSpanItem` | `QCPSpanItem` |
| `QCPAbstractDataSource2D` | `QCPDataSource2D` |
| `QCPAbstractDataSource`, `QCPAbstractMultiDataSource`, `QCPMultiDataSource` | `QCPDataSource`: one class for one value column and for many. `valueAt()` and `valueRange()` take the column first: `valueAt(0, i)` |
| `QCPSoAMultiDataSource`, `QCPRowMajorMultiDataSource` | `QCPSoADataSource`, `QCPRowMajorDataSource`. With one value column, `QCPSoADataSource(keys, values)` still works |

`QCPAbstractPaintBuffer` is internal and keeps its name. The source files are named after the new classes: `datasource.h` and `datasource-2d.h`.

## `update()` redraws, `updateLayout()` lays out

`update()` now means one thing: draw this object again. No forwarder is kept.

| Old | New |
|---|---|
| `QCPLayerable::markDirty()` and every override | `QCPLayerable::update()` |
| `contentChanged()` on a plottable or an item | `update()` |
| `QCPLayoutElement::update(UpdatePhase)` and every override | `QCPLayoutElement::updateLayout(UpdatePhase)` |
| `QCPLayout::updateLayout()` (protected hook) | `layoutChildren()` |
| `QCPDrawnCore::contentChanged()` | `newGeneration()` |

A layout element override that keeps the old `update(UpdatePhase)` name no longer compiles when it says `override`.
`QCPLayer::markDirty()` is a layer-level repaint request and keeps its name.
`QCPLayout::updateLayout()` (the protected hook that positions the children) is `layoutChildren()`, so that the two
`updateLayout` names do not hide each other in a subclass.
`QCPDrawnCore::contentChanged()` (the generation bump behind `update()`) is `newGeneration()`.

## Items are built without a plot

An item's constructor takes the item's own arguments only. It no longer takes the plot: the item is
built detached, with its positions and anchors, and `add<T>()` places it.

| Old | New |
|---|---|
| `new QCPItemText(customPlot)` | `customPlot->add<QCPItemText>()` |
| `new QCPItemSpan(customPlot, Qt::Vertical)` | `customPlot->add<QCPItemSpan>(Qt::Vertical)` |
| `new MyItem(customPlot, ...)` | `customPlot->add<MyItem>(...)`, with the plot dropped from `MyItem`'s constructor |

The arguments of `add<T>()` are constructor arguments, and they are forwarded: a braced initialiser
needs a type where a direct `new` accepted `{ }`, as in `add<MyItem>(QRectF(), true)`.

Where the item lands decides what it is bound to:

- `axisRect->add<T>(...)` clips the item to that rect, puts it on the `annotations` layer, and binds its
  positions that name no system to `axisRect->xAxis()` and `axisRect->yAxis()`, the rect's first bottom
  and left axes. A rect that lost one of them refuses the item: the call returns an empty handle,
  reports once, and owns nothing.
- `customPlot->add<T>(...)` does the same in the plot's axis rect. A plot with no axis rect still takes
  an item, for a polar-only scene or an annotation placed in pixels: it joins unbound and unclipped, and
  the caller binds the positions to a system.
- A position that names a system, or already has an area, before the add keeps it. Only the positions
  that name none take the target's pair.

An item is clipped to the area it lands in unless it was told otherwise: `setClipToAxisRect(false)`
before or after the add, and across a `take()`/`add()` round trip, keeps an item that draws over the
axis margins unclipped.

The theme fills only what nobody set. A colour given to a setter stays, whatever theme the plot later
gets: before or after the add, in a subclass constructor too. An unset one follows the current theme.
A subclass names its colours through the setters: writing a protected member like `mPen` does not
count as setting it. The same holds for a colour map joining its rect's colour
scale: a gradient or data range chosen with `setGradient()` or `setDataRange()` before the add is the
one kept, and the scale fills what is still unset.

An item outside a plot — built and not placed yet, or taken with `QCustomPlot::take()` — answers
`(0, 0)` from its positions' `pixelPosition()`, and its hit test uses no selection tolerance. Nothing
warns.

A user item may create and place its positions in its constructor or in a member initialiser, as before;
`createPosition()` no longer binds them to a plot.

### A text style's colour is unset until someone sets it

`QCPTextStyle::color` now defaults to an invalid `QColor`, meaning "the foreground of whoever draws
this", instead of black. A recording that never named a colour draws in the painter's colour, and
`ax->text()` leaves the item's own colour — the one the plot's theme gives it — in place:

| Old | New |
|---|---|
| `QCPTextStyle style; style.color = Qt::black;` | `QCPTextStyle style;` (unset) or `style.color = plot->theme()->foreground();` |

## An item handles its own mouse

An item's mouse handlers take a `QCPMouseEvent*` instead of the `QMouseEvent*` the core sends, because
an item works in its own terms rather than the plot's:

| The event answers | |
|---|---|
| `pixels()`, `lastPixels()`, `moved()` | where the mouse is, where the previous event of the drag was, and the difference, in plot pixels |
| `data()`, `lastData()` | the same two points in the item's own frame: its area's axes, log and reversed axes included |
| `part()` | what the press hit in the item's recording, `-1` when it hit no tagged command |
| `button()`, `buttons()`, `modifiers()` | as in Qt |

The handlers are the protected `mousePressEvent`, `mouseMoveEvent`, `mouseReleaseEvent` and
`mouseDoubleClickEvent`, and they arrive accepted: an item that does not want the press calls
`ignore()`, which is what all four do. An item that accepts a press gets the whole drag — the moves,
the release, and `part()` as the press found it — wherever the mouse then goes; a press nothing
accepts hands no drag to anything. The `QMouseEvent` overloads of those four on `QCPItem` are `final`,
so an override written against them no longer compiles:

| Old | New |
|---|---|
| `void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos) override` | `void mouseMoveEvent(QCPMouseEvent* event) override`, then `event->accept()` in the press |
| mapping `event->pos()` to data by hand | `event->data()` |
| `startPos` for the press point | your own `event->pixels()` from `mousePressEvent`; `event->lastPixels()` is the previous move's point, and `event->moved()` the step |
| a hit test that returns the part under the mouse | `context.setPart(n)` and `context.setDataIndex(i)` on the recording's commands, read back through `event->part()` |

An item's own `hitTest()` details still reach it, in `event->details()`. `QCPItemSpan` and
`QCPItemRSpan` read their edge from there.

## An item says what it covers and when it changes

`QCPItem::dataExtent()` (public, and the virtual a subclass overrode) is gone. In its place:

| Old | New |
|---|---|
| `dataExtent()` called by the plot or by a test | `dataRect()`: the data box the item's recording covers, positive width and height, empty for an item that records no data position. It answers before the first replot too |
| `dataExtent()` overridden in a subclass | the protected `indexExtent()`: return the box and the pixel slack `draw()` needs around it, or nothing to keep the positions-based answer |

`QCPItem::changed()` is the new signal: it is sent once per `update()`, after the recording and
everything anchored to it have been marked, and a slot may delete the item or the plot.

## An anchor takes a function

An anchor no longer names an index into its item's `anchorPixelPosition()`: it holds a function that
returns a `QCP::Position`, resolved through the frame the item's recording replays with.

| Old | New |
|---|---|
| `createAnchor("name", MyItem::aiSomewhere)` and an `AnchorIndex` enum | `createAnchor("name", [this] { return QCP::Data { mX, mY }; })` |
| `anchorPixelPosition(int anchorId) override` | the function the anchor was created with |
| an anchor addressed by an `int` | `anchor("name")`, and `hasAnchor("name")` |

The eight built-in items lose their `AnchorIndex` enums and `anchorPixelPosition()` overrides; their
anchors are lambdas over the maths that was already there, so every anchor sits where it did. An
anchor that resolves to another item's frame needs both items in the same plot.

## One-call annotations: `ax->line`, `ax->text`, `ax->ellipse`

An axis rect makes the three common annotations without an add and a chain of setters:

| Before | Now |
| --- | --- |
| `add<QCPGraph>(keys, values).setPen(p).setName("n")` | `ax->line(keys, values, { .pen = p, .name = "n" })` |
| `add<QCPGraph>(keys, values).setScatterStyle(s)` with `setPen(Qt::NoPen)` | `ax->line(keys, values, { .pen = Qt::NoPen, .scatterStyle = s })` |
| `add<QCPItemText>()` + `position->set(...)` + `setText()` + setters | `ax->text(at, "t", style)` |
| `add<QCPItemEllipse>()` + `topLeft->set(...)` + `bottomRight->set(...)` + `setPen()`/`setBrush()` | `ax->ellipse(a, b, { .pen = p, .brush = b })` |

`ax->line(keys, columns)` draws one component per value column.

`QCPLineOptions` is `{ std::optional<QPen> pen; QString name; QCPScatterStyle scatterStyle; }`, field for field
the setters it feeds, so a designated initialiser list reads as the calls it replaces; an empty `pen` means the
graph keeps its own. `QCPShapeOptions` is `{ std::optional<QPen> pen; std::optional<QBrush> brush; }`. The positions are the `QCP::Position` spaces (`QCP::Data`, `QCP::Pixels`, `QCP::AxisRatio`, ...), so an
ellipse corner in data coordinates and the other in pixels is two arguments, and a text anchor is wherever it
should sit. A pen, a brush or a colour you leave out stays the object's own: `ax->text(at, "t")` has the colour
of the plot's theme, and an unset line pen keeps
the plottable colour a new graph takes, so `ax->line(x, y)` draws the colour the next graph in that rect would,
while a pen you do set is used as it is, a plain black one included.

## Cells and drag axes

`QCPColorMapData` takes `QCP::GridSize`, `QCP::Extent`, `QCP::CellIndex` and `QCP::Data`; `QCPHistogram2D::setBins()` takes a `QCP::GridSize`. The two-axis `setRangeDragAxes()` and `setRangeZoomAxes()` overloads are gone (pass one list of axes), and `setRangeZoomFactor(Qt::Orientation, double)` replaces the two-number overload.

| 2.x code | What to write |
|---|---|
| `setSize(keySize, valueSize)` | `setSize(QCP::GridSize { keySize, valueSize })` |
| `setRange(keyRange, valueRange)` | `setRange(QCP::Extent { keyRange, valueRange })` |
| `setCell(keyIndex, valueIndex, z)`, `cell(keyIndex, valueIndex)` | `setCell(QCP::CellIndex { keyIndex, valueIndex }, z)`, `cell(QCP::CellIndex { keyIndex, valueIndex })` |
| `setAlpha(keyIndex, valueIndex, alpha)`, `alpha(keyIndex, valueIndex)` | `setAlpha(QCP::CellIndex { keyIndex, valueIndex }, alpha)`, `alpha(QCP::CellIndex { keyIndex, valueIndex })` |
| `setData(key, value, z)`, `data(key, value)` | `setData(QCP::Data { key, value }, z)`, `data(QCP::Data { key, value })` |
| `coordToCell(key, value, &keyIndex, &valueIndex)` | `QCP::CellIndex cell = coordToCell(QCP::Data { key, value })` |
| `cellToCoord(keyIndex, valueIndex, &key, &value)` | `QCP::Data at = cellToCoord(QCP::CellIndex { keyIndex, valueIndex })` |
| `QCPHistogram2D::setBins(keyBins, valueBins)` | `setBins(QCP::GridSize { keyBins, valueBins })` |
| `setRangeDragAxes(horizontalAxis, verticalAxis)` / `setRangeZoomAxes(horizontalAxis, verticalAxis)` | `setRangeDragAxes(QList<QCPHandle<QCPAxis>> { horizontalAxis, verticalAxis })` (or the two-list overload) |
| `setRangeZoomFactor(horizontal, vertical)` | `setRangeZoomFactor(Qt::Horizontal, horizontal)` and `setRangeZoomFactor(Qt::Vertical, vertical)` |
| Python `cell(k, v)` / `setCell(k, v, z)` / `setSize(k, v)` | `cell(QCP.CellIndex(k, v))` / `setCell(QCP.CellIndex(k, v), z)` / `setSize(QCP.GridSize(k, v))`; tuples of the right length work too |

## Item positions take a QCP::Position

The fluent item position setters (`setStart()`, `setEnd()`, `setTopLeft()`, `setPosition()`, ...) take a `QCP::Position` instead of a key and value. `QCPItemPosition::set()` takes the same typed value.

| 2.x code | What to write |
|---|---|
| `item->end->setCoords(4, 1.6)` (plot coordinates) | `item->end->set(QCP::Data { 4, 1.6 })` |
| `position->setType(QCPItemPosition::ptAbsolute); position->setCoords(x, y)` | `position->set(QCP::Pixels { x, y })` |
| `position->setType(QCPItemPosition::ptAxisRectRatio); position->setCoords(x, y)` | `position->set(QCP::AxisRatio { x, y })` |
| `position->setType(QCPItemPosition::ptViewportRatio); position->setCoords(x, y)` | `position->set(QCP::ViewportRatio { x, y })` |
| `position->setType(QCPItemPosition::ptAxisRectAbsolute); position->setCoords(dx, dy)` | `position->set(QCP::AxisRatio { 0, 0 } + QCP::PixelOffset { dx, dy })` |
| `position->setCoords(QPointF(x, y))` | `position->set(QCP::Data { x, y })` or the space's typed value |
| `position->setPixelPosition(QPointF(x, y))` | `position->setPixelPosition(QCP::Pixels { x, y })` |
| `setStart(1, 2)` on an item handle | `setStart(QCP::Data { 1, 2 })` |
| a position anchored to an anchor plus an offset | `position->set(anchor + QCP::PixelOffset { dx, dy })` |
| `QCPAxisRect::zoomAt(QPointF, double)` | `zoomAt(QCP::Pixels { x, y }, factor)` |
| `QCPAxisRect::panByPixels(QPointF)` | `panByPixels(QCP::PixelOffset { dx, dy })` |
| `QCPAxisRect::addInset(QRectF(x, y, width, height))` | `addInset(QCP::AxisRatio { x, y }, QCP::AxisRatio { x + width, y + height })` |

`setCoords(double key, double value)` stays on the position and its handle for the two cases one `QCP::Position` cannot name: a mixed pair chosen with `setTypeX/Y()` and a one-sided anchor chosen with `setParentAnchorX/Y()`. Every other position goes through `set()`. `setPixelPosition(QCP::Pixels { x, y })` stays because it keeps the position's space and type while moving it to that pixel.

## A position can carry a pixel offset

`QCP::DataOffset` is a new alternative of `QCP::Position`: a data point with a pixel offset riding on
it, written `QCP::Data { 1, 2 } + QCP::PixelOffset { 5, -3 }`. A recording made of one follows the data
through a pan or a zoom and keeps the offset, where a snapshot in pixels would freeze where the frame
first put it.

| 2.x code | What to write |
|---|---|
| a label nudged off its data point, with a pixel write or a `QCP::AnchorOffset` that needs an anchor | `QCP::Data { key, value } + QCP::PixelOffset { dx, dy }` |
| a `std::visit`, `std::get_if` or `std::holds_alternative` chain over `QCP::Position` | handle `QCP::DataOffset` too: it resolves as its data point plus the offset |

`QCPItemPosition::set()` takes it, and `asPosition()` hands the same `DataOffset` back: the position
follows the data on a pan. Any setter that speaks about the coordinates alone — `setCoords()`,
`setType()`, `setPixelPosition()`, a parent anchor — drops the offset, as it drops every other space.

Two more units came with it. `QCP::PixelLength` and the literal `8_px` (`QCP::Literals`, spelled like
`Qt::Literals`) make a distance a type of its own, and `QCP::Pixels - QCP::Pixels` gives the
`QCP::PixelOffset` between two pixels.

## The drawing context draws shapes in one call

An item's `draw()` records into a `QCPDrawContext`, and the context now has the shape calls an
annotation needs, so a custom item is a `draw()` of a few lines instead of a command per corner:

| Before | Now |
|---|---|
| `polyline({ a, b }, pen)` over a two-element array | `line(a, b, pen)` |
| `ellipse(Data { x - r, y - r }, Data { x + r, y + r }, pen)` for a round shape | `circle({ x, y }, r, pen)` |
| a scatter style on the scatter layer for a fixed-size dot | `circle(centre, 5_px, pen, brush)` |
| a `QPolygonF` of data points mapped by hand | `polygon(points, pen, brush)` |
| `rect(Data { ... }, Data { ... }, pen, brush)` | `rect(QRectF { x, y, w, h }, pen, brush)` |
| two corners plus a corner radius in pixels | `roundedRect(a, b, 6_px, pen, brush)` |
| a text item that clips, or one that overflows its box | `text(a, b, "t", style)` |

A circle of a data radius is an ellipse in pixels, so it becomes a wide ellipse on axes that scale
differently; a circle of a pixel radius (`5_px`) keeps its size on every zoom and is a command of
its own, not a marker, so it draws in call order with the other shapes. A boxed text wraps its words
inside the box minus `style.padding`, and a box smaller than its padding leaves no text area rather
than a negative one. `polygon(span)` and `rect(Position, Position)` take an empty brush by default.

## Plottables are built without axes

A plottable's constructor takes the plottable's own arguments only. It no longer takes the key and
value axes: the plottable is built detached and `add<T>()` joins it to a system.

| Old | New |
|---|---|
| `new QCPGraph(customPlot->xAxis, customPlot->yAxis)` | `customPlot->add<QCPGraph>()` |
| `new QCPBars(keyAxis, valueAxis)` | `rect->add<QCPBars>(keyAxis, valueAxis)` (or `rect->add<QCPBars>()` for its first bottom and left axes) |
| `new QCPIntervals(keyAxis, valueAxis, &lanes)` | `rect->add<QCPIntervals>(lanes)`, with `auto lanes = customPlot->add<QCPLaneLayout>();` |
| `new QCPPolarGraph(area->angularAxis(), area->radialAxis())` | `area->add<QCPPolarGraph>()` |
| `MyPlottable : QCPPlottable` with `QCPPlottable(keyAxis, valueAxis)` | `: QCPPlottable()` (or `: QCPPlottable1D<D>()` for a data type), `customPlot->add<MyPlottable>(...)` |
| `MyItem : QCPItem` with `QCPItem(customPlot)` | `: QCPItem()`, `customPlot->add<MyItem>(...)`; `QCPItemAnchor`/`QCPItemPosition` take the parent item, not the plot |

`add<T>(args...)` on the plot or on an axis rect of the plot joins the plottable to that rect's first
bottom and left axes. `add<T>(key, value, args...)` on the same rect binds the pair given, which is how
a plottable on a second axis pair is added: both axes must belong to that rect. A polar area's
`add<T>()` binds its angular axis and its first radial axis; a graph on another radial axis is moved
there with `setSystem()` afterwards.

The pair of the axes a plottable is added with decides whether it is accepted: a system that lacks a
capability the plottable needs (a rectangle for bars, a straight key for a curve) refuses it, and the
add returns an empty handle. The plottable is deleted, one misuse is reported, and the plot, its
layers and its legend are untouched. The same applies to a plot whose axis rect has no bottom or left
axis, and to a rect add whose bottom or left axis was removed.

Every built-in plottable takes its data in the constructor now, in the ranges its `setData()` takes:

```cpp
customPlot->add<QCPGraph>(keys, values);
customPlot->add<QCPFinancial>(keys, open, high, low, close);
customPlot->add<QCPColorMap>(mapData);   // a QCPColorMapData, or x, y and z
rect->add<QCPIntervals>(columns, lanes);
```

A user plottable that inherits from `QCPPlottable1D<D>` takes the key/value constructor with
`using QCPPlottable1D::QCPPlottable1D;`, next to its own constructors; the data is sorted by key. The
extra arguments an `add<T>()` used to forward to `setData()` are constructor arguments now: give the
subclass a constructor that takes them, or call `setData()` on the returned handle.

A plottable that is built and not placed answers its setters, `setData()` and its data accessors, and
draws nothing; it has no parent plot, so `setSystem()` refuses a system until the plottable is added.

A data constructor keeps the source and does not transform it. A plottable outside a plot has no worker
pool, so its pipeline (the L1 resample of a dense graph, the binning of a colour map or a histogram)
waits, and starts on the plot's pool when `add<T>()` joins the plottable: building a graph of a million
points costs a copy, never a resample on the calling thread. A taken plottable resumes the same way when
it is added back.

An intervals plottable added without a lane layout gets one, as before: `rect->add<QCPIntervals>()` and
`rect->add<QCPIntervals>(columns)` draw their rows in the lanes of a layout the plot owns, and a layout
given to the constructor (a handle from `add<QCPLaneLayout>()`) is the one it keeps. The default layout is the plot's, so a plottable taken and
added to another plot gets that plot's layout (the old one stays behind with its plot).

A taken plottable or item lets go of every other object of the plot it left. Error bars drop their data
plottable, a fill between two graphs drops both lines, a tracer drops its target, and a zoom indicator
drops its inset. Added to another plot, each draws nothing until you give it objects of that plot.
The objects that stay behind let go too: error bars whose data plottable is taken drop it, as a tracer
drops a taken graph. A fill whose line is taken keeps the link and draws nothing while the line is
elsewhere.

A plottable built outside a plot keeps one pipeline job, the newest: calling `setData` several times before
the add, or resizing a viewport it does not own yet, runs one transform when it joins, not one per call.

An axis tag is new: `axis->addTag(value, text)` returns a `QCPItemAxisTag` that follows a value on any `QCPAxis` (a colour scale axis too; polar axes are not `QCPAxis`), covers the tick labels, hides out of range or where the axis gives no finite pixel, and asks for no margin. It replaces the hand-wired tracer, arrow and text of `examples/axis-tags`; the example keeps working.

An intervals timeline has the other plottables' data calls now: `addData(columns)`, `removeDataBefore(key)`, `removeDataAfter(key)`, `removeData(from, to)` and `clearData()`, also on its feed. A row belongs to a key range by its start; `addData()` throws `std::invalid_argument` on invalid columns and leaves the data as it was. Without `ids`, rows are numbered from 0 on `setData()` and after the greatest id present on `addData()`; an id already in the timeline is reported as misuse and changes nothing. Selection and a running drag follow rows by their id; removing a row a drag moves ends the drag without `intervalsEdited`.

An intervals plottable works on a vertical key axis too: bars run up, lanes stand side by side, and labels, lane names, clicks, drags and the arrow keys follow the axis. Its `setKeyAxis()`/`setValueAxis()` pair selects the orientation.

## Pixel lengths

A pixel distance is a `QCP::PixelLength` (`8_px`, or `QCP::PixelLength { 8 }`). Python accepts a plain number
and returns a `QCP::PixelLength`.

| 2.x code | What to write |
|---|---|
| `ax->setTickLength(inside, outside)` / `setSubTickLength(inside, outside)` | `ax->setTickLengthIn(QCP::PixelLength { inside }); ax->setTickLengthOut(QCP::PixelLength { outside });` (and `setSubTickLengthIn/Out`) |
| `ax->setTickLengthIn(n)`, `setTickLengthOut(n)`, `setSubTickLengthIn/Out(n)` | `QCP::PixelLength { n }`, or `5_px` for a constant |
| `ax->setTickLabelPadding(n)`, `setLabelPadding(n)`, `setPadding(n)`, `setOffset(n)` | the same calls with `QCP::PixelLength` |
| `grid->setRowSpacing(n)`, `setColumnSpacing(n)` | `QCP::PixelLength` |
| `legend->setIconSize(w, h)` | `setIconSize(QSize(w, h))` |
| `legend->setIconTextPadding(n)`, `QCPColorScale::setBarWidth(n)` | `QCP::PixelLength` |
| `plot->setSelectionTolerance(n)` | `QCP::PixelLength` |
| `element->setMinimumSize(w, h)`, `setMaximumSize(w, h)` | `setMinimumSize(QSize(w, h))` / `setMaximumSize(QSize(w, h))` |
| `QCPScatterStyle(shape, size)` and `setSize(size)` | `QCP::PixelLength` for the size (likewise every colour and pen constructor) |
| `QCPItemTracer::setSize(size)` | `QCP::PixelLength` |
| `QCPLineEnding(style, width, length, inverted)` and `setWidth`/`setLength` | `QCP::PixelLength` for width and length |
| `QCPItemBracket::setLength(n)` | `QCP::PixelLength` |
| `QCPErrorBars::setWhiskerWidth(n)` / `setSymbolGap(n)` | `QCP::PixelLength` |
| `QCPBars::setStackingGap(n)` | `QCP::PixelLength` |
| `QCPItemRichText::setCornerRadius(n)`, `QCPTheme::setTooltipCornerRadius(n)` | `QCP::PixelLength` |
| `graph->setComponentErrorBars(value, lower, upper, cap, pen)` | `graph->setComponentErrorBars({ .value = value, .lower = lower, .upper = upper, .pen = pen, .capWidth = QCP::PixelLength { cap } })` |

## Angles and widths

Angles are a `QCP::Degrees` (`45_deg`, or `QCP::Degrees { 45 }`); widths and spacings are a `QCP::Length`
(a plain number in axis units, a `QCP::PixelLength`, or a `QCP::RatioLength`). Python accepts plain numbers.

| 2.x code | What to write |
|---|---|
| `axis->setTickLabelRotation(45)` | `axis->setTickLabelRotation(45_deg)` |
| `text->setRotation(30)` | `text->setRotation(30_deg)` |
| `polarAxis->setAngle(45)` | `polarAxis->setAngle(45_deg)` |
| `QCPConnector::elbow(-90, 180)` / `curve(90, 0)` / `arms(-90, 30_px, 0, 30_px)` / `bracket(0.3, 180)` | wrap the angle arguments in `QCP::Degrees` (`-90_deg`, `180_deg`, …) |
| `style.rotationDegrees` | `style.rotation` (`QCP::Degrees`) |
| `bars->setWidthType(QCPBars::wtPlotCoords); bars->setWidth(0.75)` | `bars->setWidth(0.75)` |
| `bars->setWidthType(QCPBars::wtAbsolute); bars->setWidth(8)` | `bars->setWidth(8_px)` |
| `bars->setWidthType(QCPBars::wtAxisRectRatio); bars->setWidth(0.1)` | `bars->setWidth(QCP::RatioLength { 0.1 })` |
| `financial->setWidthType(QCPFinancial::wtPlotCoords); financial->setWidth(0.5)` | `financial->setWidth(0.5)` |
| `financial->setWidthType(QCPFinancial::wtAbsolute)` / `wtAxisRectRatio` | the same `QCP::PixelLength` / `QCP::RatioLength` forms |
| `group->setSpacingType(QCPBarsGroup::stAbsolute); group->setSpacing(4)` | `group->setSpacing(4_px)` |
| `group->setSpacingType(QCPBarsGroup::stPlotCoords)` / `stAxisRectRatio` | `group->setSpacing(0.1)` / `setSpacing(QCP::RatioLength { 0.1 })` |
| `QCPBars::widthType()`, `QCPFinancial::widthType()`, `QCPBarsGroup::spacingType()` | gone: `width()` and `spacing()` return `QCP::Length` |

## Structs, durations and number formats

Exports take a `QCPExportOptions` struct; per-row additions take the row's data struct; delays take
`std::chrono::milliseconds`; axis number formats take `QCP::NumberFormat`.

| 2.x code | What to write |
|---|---|
| `plot.toPixmap(width, height, scale)` | `plot.toPixmap(QCPExportOptions { .size = QSize(width, height), .scale = scale })` |
| `plot.savePng(path, width, height, scale, quality, resolution, unit)` | `plot.savePng(path, QCPExportOptions { .size = QSize(width, height), .scale = scale, .quality = quality, .resolution = resolution, .resolutionUnit = unit })` |
| `saveJpg`, `savePdf`, `saveRastered` extra arguments | the matching `QCPExportOptions` fields (`.exportPen`, `.pdfCreator`, `.pdfTitle` for PDF) |
| `graph->setComponentFill(owner, value, brush)` | `graph->setComponentFill({ .owner = owner, .target = value, .brush = brush })` |
| `financial->addData(key, open, high, low, close)` | `financial->addData(QCPFinancialData { .key = key, .open = open, .high = high, .low = low, .close = close })` |
| `box->addData(key, min, q1, median, q3, max, outliers)` | `box->addData(QCPStatisticalBoxData { .key = key, .minimum = min, .lowerQuartile = q1, .median = median, .upperQuartile = q3, .maximum = max }, outliers)` |
| `setBusyShowDelayMs(ms)`, `setBusyHideDelayMs(ms)`, `resetBusyShowDelayMs()`, `effectiveBusyShowDelayMs()` | `setBusyShowDelay(ms)`, `setBusyHideDelay(ms)`, `resetBusyShowDelay()`, `effectiveBusyShowDelay()` taking/returning `std::chrono::milliseconds` (`200ms`) |
| `QCPTheme::setBusyShowDelayMs`, `busyShowDelayMs` and the hide twins | `setBusyShowDelay`, `busyShowDelay` and the hide twins (`std::chrono::milliseconds`) |
| `plot->setDataSwapDebounceMs(ms)`, `setDataSwapMaxWaitMs(ms)`, `dataSwapDebounceMs()`, `dataSwapMaxWaitMs()` | `setDataSwapDebounce(ms)`, `setDataSwapMaxWait(ms)`, `dataSwapDebounce()`, `dataSwapMaxWait()` (`std::chrono::milliseconds`; the changed signals lose the `Ms`) |
| `axis->setNumberFormat(QStringLiteral("eb"))` | `axis->setNumberFormat(QCP::NumberFormat { 'e', true, false })` (fields: format letter, beautiful powers, multiplication cross) |
| `axis->setNumberFormat(QStringLiteral("g"))` (also `"e"`, `"f"`) | `axis->setNumberFormat(QCP::NumberFormat { .format = 'g', .beautiful = false })` (same for `'e'`, `'f'`: a bare letter has no beautified powers; the struct's default `{ 'g', true, false }` is the axis' default, `"gb"`) |
| Python `axis.setNumberFormat("g")` (also `"e"`, `"f"`) | `axis.setNumberFormat(QCP.NumberFormat(format="g", beautiful=False))` (same for `"e"`, `"f"`; `QCP.NumberFormat(format="g")` is the axis' default, `"gb"`) |
