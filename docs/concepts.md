# Concepts

This page explains how a NeoQCP plot is put together.
It covers the widget, the layout that holds the axis rects, the three kinds of things you put in a plot, the layers they are drawn on, the replot cycle, and how to convert between data and pixels.
Read it once before the task pages: they all build on these ideas.

## The parts of a plot

```{literalinclude} snippets/concepts.cpp
:start-after: // [concepts_anatomy]
:end-before: // [/concepts_anatomy]
:language: cpp
:dedent:
```

![A plot with each part labelled by its class](images/concepts-anatomy.png)

- <a href="api/classQCustomPlot.html">QCustomPlot</a> is the widget. It owns everything else.
- The **plot layout** is a grid that fills the widget. It holds layout elements: here a title in row 0 and an axis rect in row 1.
- An **axis rect** (<a href="api/classQCPAxisRect.html">QCPAxisRect</a>) is the rectangle where data is drawn. Its axes sit on its four sides.
- **Plottables** draw data: graphs, curves, bars, colormaps. Each one is tied to a key axis and a value axis.
- **Items** draw annotations: text, arrows, rectangles, spans. They are positioned freely.
- The **legend** lists the plottables. It is itself a layout element, inside the axis rect.

## The widget

`QCustomPlot` derives from `QRhiWidget`.
Qt's rendering hardware interface draws it with Metal, Vulkan, Direct3D or OpenGL, whichever fits the platform.
You use it like any `QWidget`: put it in a layout, resize it, show it.

To force a backend, set the `NEOQCP_RHI_BACKEND` environment variable to `opengl`, `vulkan`, `metal`, `d3d11` or `d3d12` before the widget is created.

The widget owns every plottable, item and layout element added to it.
Make them with `add<T>()` on the plot or on an axis rect, or with a shortcut such as `bar()` on an axis rect, and never delete them yourself.
Remove them through the plot instead: `removePlottable()`, `removeItem()`, or `remove()` on their layout.
Removal is announced the way a Qt model announces one: the container sends the signal (`plottableRemoved()`, `itemRemoved()`, `layerRemoved()`, `plottableGroupRemoved()`, `barsGroupRemoved()`, `QCPAxisRect::axisRemoved()`, `QCPLayout::elementRemoved()`, `QCPPolarArea::radialAxisRemoved()`) once the object has left its lists, and the object is still there to read when the slot runs.
It is freed later, when the event loop gets to it, and its `destroyed()` comes then: removed now, `destroyed()` later.
`~QCustomPlot` frees whatever is still pending, so a batch that removes objects and never returns to the event loop leaks nothing.
`take()` announces too, since the object left the plot.
Read the object in a direct connection. A queued connection may deliver the call after the deferred delete, when the pointer is already dangling: use it only as a key, and keep a `QPointer` to the object if the slot needs to reach it later, taken while the object is alive (when you connect), never inside the slot.
A plain `delete` is not announced: the object leaves the lists on its way out and only its own `destroyed()` fires.
Written while an operation is open, a plain `delete` is reported, and still works: the plot walks snapshots, so the rest of the operation never reads the object. The report asks for `remove()` or `deleteLater()`.
A plot being destroyed announces nothing, and an axis rect removed with the graphs drawn in it announces each of them.

## The four default axes

A new plot has one axis rect with four axes. The axis rect hands them out:

- `xAxis()`: bottom, visible.
- `yAxis()`: left, visible.
- `axis(QCPAxis::atTop)`: top, hidden.
- `axis(QCPAxis::atRight)`: right, hidden.

Call `setVisible(true)` on the top or right axis to show it.
`axisRect()->setFrame()` shows all four at once, hides the top and right tick labels, and makes the top and right axes follow the bottom and left ones.

`add<T>()` draws on the rect's bottom and left axes.
Pass other axes to plot against them, for example `rect->line(x, y, { .valueAxis = rect->axis(QCPAxis::atRight) })` for a second y scale on the right.
{doc}`axes` covers ranges, tickers and log scales.

`customPlot->axisRect()` is the default rect, cell (0, 0).
If you delete an axis, a handle to it reports the object is gone; deleting the axis rect does the same to its four.

## Plottables, items and layout elements

Everything visible in a plot is one of three kinds.

**Plottables** represent data.
They derive from <a href="api/classQCPPlottable.html">QCPPlottable</a>.
They are drawn against a key axis and a value axis, they appear in the legend, and the axes fit their range to them at every replot until a range is set.
They can be selected point by point.
See {doc}`graphs`, {doc}`plottables` and {doc}`colormaps`.

**Items** are annotations.
They derive from <a href="api/classQCPItem.html">QCPItem</a>.
Each item has one or more positions, and each position can be in data coordinates, in pixels, or as a fraction of the axis rect or the widget.
Items never appear in the legend, and `rescaleAxes()` ignores them.
See {doc}`items`.

**Layout elements** are rectangles placed by the layout system.
They derive from <a href="api/classQCPLayoutElement.html">QCPLayoutElement</a>.
Axis rects, the legend, text titles and colour scales are layout elements.
See {doc}`layout`.

All three derive from <a href="api/classQCPLayerable.html">QCPLayerable</a>, so each one lives on a layer.

## Handles

Most getters hand out a handle, not a raw pointer.
`axisRect()`, `xAxis`, `layer("main")`, `plottable(0)`, `legend` and `item(0)` all give one; most are fluent handles, as below.
A handle is a weak pointer to an object the plot owns.
It never dangles: when the object is deleted, the handle reads as null.

```{literalinclude} snippets/concepts.cpp
:start-after: // [concepts_handles]
:end-before: // [/concepts_handles]
:language: cpp
:dedent:
```

You use a handle like the pointer it replaces.

- `h->setLabel("x")` calls through it. While the object's destructor runs the call is still answered, and the setters it reaches refuse quietly; once the object has left `T` there is no `T` to call, and `h->` is fatal. It is fatal for an empty handle and for one whose object was deleted too: `->` never answers a null pointer, it reports which case it was. Test `if (h)` first when it can happen.
- A chained setter, `h.setLabel("x")`, is the quiet form: on a dead handle it reports misuse and changes nothing, and on an object that is going away it does nothing and reports nothing. Use it, not `h->`, in a slot a destructor runs. The report names that setter. The default handler stops a debug build; a release build logs and goes on.
- A handle converts to `T*` by itself. The result is null once the object has left `T`, and `operator bool()` answers that same question, so a `T*` is never handed out for an object that is no longer a `T`. `h == nullptr` asks that same liveness question, and is true for a removed or dying object too. Whether the handle still names an object at all is a different question, spelled `h.object() != nullptr` (or `!h.isUnset()` to tell a handle that was never set from one that lost its object).
- A removed object reads `GoingAway` until Qt frees it: `if (h)`, `get()`, the conversion to `T*` and `h == nullptr` already answer "gone", while `h.object()` still names the object and `h.names(raw)` still says it is that one. Once the deferred delete runs, the handle reads `Gone`. In between, a setter through the handle changes nothing and reports nothing, and a raw pointer taken before the removal still reads the object.
- You can assign a `T*`, `nullptr` or a handle of a derived class to a handle. You cannot make a handle from a raw pointer by copy-initialisation: write `QCPHandle<QCPAxis> h(raw)`.
- `h.get()` returns the live `T*`, and null for anything else. `h.state()` names the case: `Live`, `Unset`, `Gone`, or `GoingAway` (the destructor has started, the object has left `T`, or the plot has removed it and Qt has not freed it yet). `h.read(ifUnset, ifGone)` is the one gate a setter uses: it reports the messages it was given, stays quiet for an object that is going away, and answers a `qcp::HandleRead` whose `live()` is the object, non-null exactly when the handle names a live `T`. `refused()` says the caller must stop; `isUnset()` says the handle names nothing on purpose, which a setter that accepts `nullptr` as "detach" treats as its answer. `h.as<U>()` renames the handle without touching the object: a live object of a base class of `U` reads `Gone`, because it never was a `U`, while a dying object keeps its quiet answer. `h.remove()` takes the object out of the plot the way its owner does; an empty or lost handle removes nothing.
- In a slot that an object's destructor runs, any handle is safe to hold: it answers none once its object has left `T`, and its setters stay quiet while the destructor runs. Converting one to a type whose destructor has finished is undefined behaviour in C++, so convert only to the class whose destructor is running, or to a base of it.
- `h.isUnset()` tells a handle that names nothing on purpose (a default one, or one you cleared) from one that lost its object: it is `state() == Unset` and does not ask whether the object is still usable. A setter that treats `nullptr` as "unset" tells the two apart here, so a dead handle still gets its one misuse report.
- `QObject::connect(h, ...)` works. On a dead handle Qt warns about a null sender and the connection is invalid.
- `delete h` does not compile, and neither do `h + 1`, `h1 < h2` and `h[0]`: a handle stands for one object, which the plot owns. Take it out with `h.remove()`. `*h` is the object, and stops the program where `h->` does. To sort handles, compare `h.get()`. `if (h)`, `!h` and `h && other` work, and `bool alive = h;` is `bool alive = bool(h);`. A function with an overload for `T*` and one for `bool` needs `h.get()`.
- Handles print to `QDebug`, and hash by the address they were made for, so a `QSet` or `std::unordered_set` of handles keeps its keys when their objects die: a dead handle still finds itself, and a new object at the same address does not match it. The handle of a part (a grid, an item position, a colour map's `data()`) has no hash, because its owner can replace the part: hash the owner's handle instead.

A getter of several objects returns a `QList` of handles, and the element type decides which handle.
When that type has an ops class, every element is its fluent handle, whatever the concrete kind: `plottables()`, `selectedPlottables()`, `items()`, `selectedItems()`, a plottable group's `members()` and a layer's `children()` chain, as the single-object `plottable(i)` and `item(i)` do.
A rect's, an axis' or a system's `plottables()`, and a rect's or an axis' `items()`, work the same way.
A list of one kind names that kind instead: `axes()`, `addAxes()`, `axisRects()`, `selectedGraphs()`, `selectedAxes()`, `selectedLegends()`, `plottableGroups()`, `rangeDragAxes()` and `rangeZoomAxes()`, a rect's or an axis' `graphs()`, a polar area's `graphs()` and `radialAxes()`, a colour scale's `colorMaps()` and a bars group's `bars()`.
A list keeps plain handles where its element type has no ops class, because there is no fluent handle to hand out: `allAxes()`, `identityFollowers()` and `linkedFollowers()` (a `QCPAxisBase`), `elements()` (a `QCPLayoutElement`), `areas()` (a `QCPArea`), `systems()` (a `QCPCoordinateSystem`), a legend's `selectedItems()` (a `QCPLegendItem`), a colour scale's `users()` (a `QCPColorMapped`) and `dependentLayers()` (a `QCPLayer`).
Setters that take several objects take handles too: `setRangeDragAxes()` and `setRangeZoomAxes()` take a `QList<QCPHandle<QCPAxis>>`, or one such list per orientation.
`qcp::pointers(list)` turns a list of handles back into a `QList<T*>`.

Setters that take one object take a `const QCPHandle<T>&`: `setKeyAxis()`, `setValueAxis()`, `follow()`, `setAxisRect()`, `addToLegend()`, `setTheme()` and the rest.
Positions and anchors are part handles, so `setParentAnchor()` takes an anchor handle: `position.setParentAnchor(anchor)`.
A raw pointer does not convert to a handle implicitly, so `graph->setKeyAxis(axisPtr)` does not compile: pass the handle a getter gave you, or write `QCPHandle<QCPAxis>(axisPtr)`.
Assigning a `T*` to an existing handle stays implicit.

A getter of one object hands out a fluent handle whenever the type is complete where the getter is declared: `axisRect()`, `xAxis()`, `addAxis()`, `plottable(i)`, `item(i)`, `titleElement()`, `keyAxis()` and `colorScale()` all return one, so their setters chain without a `->`:

```cpp
customPlot->axisRect()->addAxis(QCPAxis::atRight).setLabel("y2").setRange(0, 1);
for (auto axis : customPlot->axisRect()->axes())
    axis.setVisible(false);
```

A single-object getter hands out a handle even where the type it names is only forward-declared where the getter is declared: every ops class is declared once, in `handle-fwd.h`, so a header that cannot include the completing one still names the handle.
`QCPAxis::axisRect()`, `QCustomPlot::graph()`, `QCPItemTracer::target()`, `QCPBars::barsGroup()`, `QCPPlottableGroupLegendItem::group()` and `QCPLegendItem::parentLegend()` all chain.

Some getters hand out something else:

- A part that is not a `QObject` comes back as a *part handle*, which pairs the object that owns it with the part. `QCPItem::positions()` and `anchors()` return lists of them; `parentAnchor()`, `position(name)`, `selectionDecorator()`, `interface1D()`, a plottable's `dataSource()` and `histogram()`, and a colour map's `data()` answer one. It reads and writes through the same `->` and its own fluent setters, it follows the part its owner hands out (after `setSelectionDecorator()` or `setData()` the same handle reaches the new one), and it answers for the part as long as the owner holds it, even while the owner is being destroyed, until the class that owns the part declares it freed just before the first of its parts goes; only a part the owner has already freed reads as none. What a call after that answers depends on the call: `.get()` reads none, a fluent setter reports the misuse once and changes nothing, and `->` stops the program in every build — reaching through a handle for a part that is gone is a bug, not a state. It does not convert to `T*`: write `.get()`.
- `labelRenderer()`, `QCPLabelRenderer::defaultRenderer()` and `QCPLatexLabelRenderer::instance()` hand out a `std::shared_ptr`: the typesetter is shared and there is always one.
- A getter that gives the object away returns a `std::unique_ptr<T>`: `QCustomPlot::take(handle)` for a plottable, an item or a polar graph, and a layout's `take(element)` and `takeAt(index)`. Nothing in the plot deletes the object afterwards, and `take()` is `[[nodiscard]]`, so ignoring it deletes the object. A layout element goes back into a layout with `addElement()`; the cell form `addElement(row, column, std::move(taken))` puts it back where it was.
- The other direction takes the ownership: `QCustomPlot::add(std::unique_ptr<T>)`, `QCPLayout::addElement(std::unique_ptr<QCPLayoutElement>)` and `QCPLegend::addItem(std::unique_ptr<QCPLegendItem>)` return the adopted handle; `QCPPlottable::setSelectionDecorator(std::unique_ptr<QCPSelectionDecorator>)` and a colour map's `setData(std::unique_ptr<QCPColorMapData>)` keep the object with the plottable. A colour map's `setData(const QCPColorMapData&)` keeps a copy instead. A refused object is deleted, not handed back: `add()` checks the coordinate system before it touches the object, and `addElement()` refuses an element of another plot, an occupied cell, a move that would make the layout hold itself, and a plotted element when the layout has no plot of its own. A layout with no plot accepts its elements only after it has joined one: attach it to the plot first, then fill it. Anything asked of a layout whose own teardown has started answers quietly with an empty handle (a `unique_ptr` it was given is then deleted): a dying object neither takes nor is taken, and a plot that is being destroyed answers the same way. An element that already sits in a layout moves with the handle form, `addElement(row, column, handle)`, which leaves a refused element where it is; a `unique_ptr` of one cannot be had without pulling a raw pointer from a handle. `add<T>()` with no argument builds the object and returns its handle, which is what new code uses.
- The paint buffers and RHI layers stay raw: they are internal and die with the frame.

What stays raw, and why:

- **Signals.** A signal carries a raw pointer, as in 2.x: the object is alive when the signal is emitted. The plot's click and double-click signals carry handles instead, and `tickerChanged()` and `labelRendererChanged()` the shared pointer of what they name. Connect through the handle, `QObject::connect(h, ...)`, and the slot receives the same pointer 2.x had. Once the library's part of an object's destructor starts, it emits only `destroyed()`: `beginTeardown()` blocks the rest first, so a slot cannot be reached halfway through a teardown. A subclass's own destructor body runs before that, and can still emit. A removal is the exception that proves the rule: the container that held the object sends the signal, not the object, so a slot that reads it is reading something already gone from every list and not yet freed.
- **Properties.** An object-typed `Q_PROPERTY` keeps its pointer type, so `QObject::property()` and `setProperty()` read and write a `T*` as before, and the property's `READ` may go through a private raw accessor.
- **Protected subclass-author helpers.** A subclass reads its parts raw: `keyAxisRaw()`, `valueAxisRaw()` and `systemRaw()` on a plottable, `dataSourceRaw()` on a graph, `positionsRaw()`, `anchorsRaw()` and `clipAreaRaw()` on an item, `elementsRaw()` on a layout. So does the raw hook a subclass implements behind a public handle: `doInterface1D()` behind `interface1D()`, `doLinkSource()` and `doMoveTarget()` behind `linkSource()` and `moveTarget()`. The exception is `drawnSource(bool exporting)` on a graph, which gives what a frame or an export draws from: it returns a `shared_ptr`, because an export makes rows of its own. The library's own per-frame paths go further and use private raw accessors of their class, which a subclass cannot reach: `QCPAxis::axisRectRaw()`, `QCPItemPosition`'s.

The members `xAxis`, `yAxis`, `xAxis2`, `yAxis2` and `legend` are plain handles under their 2.x names, written `h->setLabel("x")`; the rect's `xAxis()` and `yAxis()` getters return fluent ones.
`plottable(i)`, `graph(i)` and `addGraph()` keep their 2.x spellings and return handles.
`linkSource()`, `moveTarget()` and an axis's `area()` return fluent handles, not raw pointers.

## Layers

A layer decides drawing order.
Layers are drawn from bottom to top.
Inside one layer, objects are drawn in the order they were added.

A new plot has eight layers, bottom to top:

| Layer | What is on it |
|---|---|
| `background` | The axis rect backgrounds. |
| `grid` | The grid lines. |
| `maps` | Colour maps: `QCPColorMap`, `QCPHistogram2D`, `QCPHexbin`, `QCPTriangleMap`, `QCPPolarColorMap`. |
| `main` | Plottables. This is the current layer. |
| `annotations` | Items: text, lines, spans, tracers and shapes, above the data. |
| `axes` | The axes, their ticks and labels. |
| `legend` | The legend. |
| `overlay` | The selection rectangle drawn while dragging. |

New plottables go on the current layer, `main` unless you change it with `setCurrentLayer()`.
Colour maps go on `maps` instead, so a graph stays over a map whatever the order you add them in.
While any other layer is current, colour maps go on it like every other plottable.
To put a map on `main`, call `setLayer("main")` on it.
New items go on `annotations`; call `setLayer()` to move one elsewhere.

```{literalinclude} snippets/concepts.cpp
:start-after: // [concepts_layers]
:end-before: // [/concepts_layers]
:language: cpp
:dedent:
```

![Grid lines over a filled graph, and an orange band behind it](images/concepts-layers.png)

- `moveLayer()` moves a whole layer above or below another one.
- `addLayer()` creates a layer. Without a reference layer, it goes on top.
- `setLayer()` moves one object to another layer, by name or by handle.
- `removeLayer()` deletes a layer. Its objects fall onto the layer below, they are not deleted.

`addLayer()` creates the layer and hands it back. `moveLayer()` and `removeLayer()` only do their
work. A wrong name or layer is reported as misuse and leaves the stack as it was, and `layer()` or
`layerCount()` tells what happened.

Graph lines, fills and scatter symbols are drawn on the GPU.
On screen, they are composited on top of everything painted on the same layer.
So a text item on `main` sits under a graph line on `main`, whatever the creation order.
To keep an annotation above the data, put it on a layer above `main`.
Exports ({doc}`export`) paint everything with `QPainter` and follow the creation order instead.

### Buffered and logical layers

A layer has one of two modes, set with `QCPLayer::setMode()`:

- `QCPLayer::lmLogical`: the layer only sets drawing order. It shares a paint buffer with its neighbours.
- `QCPLayer::lmBuffered`: the layer has its own paint buffer. You can redraw it alone with `QCPLayer::replot()`.

New layers are logical.
In a new plot, `main` and `overlay` are buffered.

A buffered layer pays off for something that changes often while the rest stays still.
A cursor or a tracer that follows the mouse is the typical case.
Put it on its own buffered layer, move it, and call `layer->replot()`: only that layer is redrawn.
If any other buffer needs a redraw, `QCPLayer::replot()` falls back to a full `replot()`.
Each buffered layer costs one more texture, so do not make every layer buffered.

## The replot cycle

Changing a plot does not redraw it.
Setting data, ranges or pens only stores the new state.
`replot()` then lays out the plot, redraws the layers that changed, and asks the widget to repaint.
Calls like `setData()` or `setRange()` ask for that redraw themselves, so a program rarely calls `replot()`. Use `requestReplot()` for the changes the plot cannot see: a ticker modified in place, a selection decorator's pen.

```{literalinclude} snippets/concepts.cpp
:start-after: // [concepts_replot_batch]
:end-before: // [/concepts_replot_batch]
:language: cpp
:dedent:
```

Batch your changes and replot once.
Each `replot()` redraws every layer that changed, so ten replots cost about ten times one.

There are two calls, and any signal connects to either:

- `replot()` redraws now. The widget repaint itself is always queued by Qt.
- `requestReplot()` redraws on the next event loop iteration. Many calls before then give a single redraw.

Use `requestReplot()` in code that may run many times per event: slots connected to range changes, data callbacks, timers.

```{literalinclude} snippets/concepts.cpp
:start-after: // [concepts_queued_replot]
:end-before: // [/concepts_queued_replot]
:language: cpp
:dedent:
```

The plot replots by itself on resize, and when the user drags, zooms or selects.
It emits `beforeReplot()`, `afterLayout()` and `afterReplot()` around each replot.

A slot may remove any object of the plot: the object leaves the plot before the slot returns, and is freed when the event loop gets to it. The plot itself is not removed but deleted, preferably with `deleteLater()`. That is for a plot made with `new` or owned by a parent widget. A plot on the stack dies with its scope; it must not be deleted from a slot at all.
So a slot reached from a signal may remove that signal's sender, and asking a second time is quiet.
A `delete` from a slot stays Qt's business — Qt's rule there is `deleteLater()` — and the object leaves the plot on its way out, without an announcement; a plain `delete` made while an operation is open is reported as misuse.
The one exception is code that runs inside a paint, layout or mapping virtual: `draw()`, `drawLegendIcon()`, a ticker, a label renderer, an axis link's `forward()` or `inverse()`.
Those run while the plot is walking the objects they read, so a slot they reach must not delete or add plot objects, exactly as a Qt slot must not delete a widget from inside `paintEvent()`.
A removal made there stays out of contract and is reported; the free is still deferred, so the rest of the pass reads a snapshot and never the freed object.
In C++ such code must not throw either: Qt does not support an exception that leaves an event handler, and a replot runs in one. {doc}`python` says what an exception in Python does.
`replotTime()` returns how long the last one took, in milliseconds.
{doc}`performance` explains what makes a replot cheap or expensive.

## Value types

Quantities with a unit are distinct types, so a bare number cannot pass for one by accident.

| Type | What it is | C++ | Python |
|---|---|---|---|
| `PixelLength` | A length in pixels; `_px` builds one | `12_px`, `QCP::PixelLength{12}` | `QCP.PixelLength(12)`, or `12` |
| `RatioLength` | A share of the axis rect | `QCP::RatioLength{0.1}` | `QCP.RatioLength(0.1)`, or `0.1` |
| `Degrees` | An angle in degrees; `_deg` builds one | `45_deg`, `QCP::Degrees{45}` | `QCP.Degrees(45)`, or `45` |
| `Length` | A width in axis units, pixels or a ratio | `0.8`, `12_px`, `QCP::RatioLength{0.1}` | `0.8`, `QCP.PixelLength(12)` or `QCP.RatioLength(0.1)` |
| `CellIndex` | A cell's key and value index | `QCP::CellIndex{1, 2}` | `QCP.CellIndex(1, 2)` |
| `GridSize` | A cell count along key and value | `QCP::GridSize{3, 4}` | `QCP.GridSize(3, 4)` |
| `Extent` | A range along key and value | `QCP::Extent{{0, 1}, {2, 3}}` | `QCP.Extent(QCPRange(0, 1), QCPRange(2, 3))` |
| `NumberFormat` | A number format letter and flags | `QCP::NumberFormat{'g', true, false}` | `QCP.NumberFormat(format="g")` |
| `ViewportRatio` | A point as a fraction of the whole widget | `QCP::ViewportRatio{0.99, 0.99}` | `QCP.ViewportRatio(0.99, 0.99)` |
| `RatioOffset` | An axis-rect fraction with a pixel offset | `QCP::AxisRatio{0, 0} + QCP::PixelOffset{10, 10}` | `QCP.AxisRatio(0, 0) + QCP.PixelOffset(10, 10)` |

`QCP::Position` is a variant of `Data`, `Pixels`, `AxisRatio`, `ViewportRatio`, `AnchorOffset`, `DataOffset`,
`RatioOffset`, `DataXRatioY` and `RatioXDataY`; an item position round-trips through `set()` and `asPosition()`.

`Length` has no Python class: Python accepts a number, a `QCP.PixelLength` or a `QCP.RatioLength`, and gives
back the same form. Types with one number accept a plain Python number too; in C++ construction is explicit.

## Data and pixel coordinates

Each axis converts between its data coordinates and widget pixels:

- `coordToPixel(value)` gives the pixel position of a data value.
- `pixelToCoord(pixel)` gives the data value at a pixel position.

A horizontal axis returns x pixels. A vertical axis returns y pixels, which grow downwards.
Log axes and reversed axes are handled for you.

```{literalinclude} snippets/concepts.cpp
:start-after: // [concepts_coordinates]
:end-before: // [/concepts_coordinates]
:language: cpp
:dedent:
```

![A marker with its data and pixel coordinates](images/concepts-coordinates.png)

The conversion uses the axis rect's current size.
That size is only known after a layout pass, which `replot()` does.
Before the first replot, the pixel values are wrong.

The mouse signals (`mousePress`, `mouseMove`, `mouseRelease`, `mouseWheel`) give widget pixels.
`pixelToCoord()` turns them into data values, as in the tooltip above.
For hit testing, `plottableAt()`, `itemAt()` and `axisRectAt()` find what is under a pixel.
{doc}`interactions` builds on this.
