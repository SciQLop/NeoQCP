# Interactions

A new plot already pans when you drag with the left button and zooms when the wheel turns. Everything else the mouse can do is off until you pass its flag to `setInteractions()`.
This page shows how to choose what the mouse does, how selection works down to single data points, which signals to listen to, and how to find the data point under the cursor.

## Pan and zoom

`QCP::iRangeDrag` and `QCP::iRangeZoom` are on by default.
`setInteractions()` replaces the whole set, so name everything the plot should do: `setInteractions(QCP::iRangeDrag | QCP::iSelectPlottables)` keeps the pan and adds selection, and `QCP::iNone` leaves the mouse alone.
`setInteraction(flag, enabled)` toggles a single flag and leaves the others alone.

The other flags start off, and say what else the mouse may do:

- `QCP::iGestures`: trackpad and touch gestures, see [below](#trackpad-and-touch-gestures).
- `QCP::iSelectPlottables`, `QCP::iSelectAxes`, `QCP::iSelectLegend`, `QCP::iSelectItems`, `QCP::iSelectOther`: a click selects that kind of object.
- `QCP::iMultiSelect`: holding the multi-select modifier adds to the selection instead of replacing it.
- `QCP::iSelectPlottablesBeyondAxisRect`: plottables can be hit outside their axis rect too.

The axis rect decides which directions move:

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_drag_zoom]
:end-before: // [/interactions_drag_zoom]
:language: cpp
:dedent:
```

![A graph that pans and zooms along x only](images/interactions-drag-zoom.png)

- `setRangeDrag()` and `setRangeZoom()` take `Qt::Horizontal`, `Qt::Vertical` or both. Both is the default.
- `setRangeZoomFactor()` is the range scale for one wheel step. Below 1, rolling the wheel forward zooms in. Smaller means stronger. You can give the horizontal and vertical factors separately.
- Each wheel event is scaled by its real angle, so fast wheels and touchpads zoom smoothly.

Dragging or rolling the wheel over an axis itself moves that axis alone. It still has to be allowed by the axis rect's `rangeDrag()` or `rangeZoom()` orientation.

A pan or a zoom is a range the user asked for, so it stops the axis fitting its range to the data (`setAutoscale()`); a plot that must keep following its data turns drag and zoom off, or calls `setAutoscale(true)` again. {doc}`axes` covers the fit.

### Trackpad and touch gestures

With `QCP::iGestures`, the plot follows the fingers, like a map:

- A two-finger swipe on a trackpad pans, in x and y.
- A pinch zooms around the fingers: on a trackpad, on a touch screen, and as macOS's native pinch.
- On a touch screen, one finger drags and taps like the mouse. Two fingers pinch, and pan as they move together.

Panning still needs `iRangeDrag`, zooming `iRangeZoom`, and the axis rect's orientations apply.
A native pinch that the plot does not zoom on, because zooming is off or the fingers are outside every axis rect, goes on to the parent widget.

A browser cannot tell a trackpad swipe from a mouse wheel: both arrive as wheel events. So with gestures on, the wheel pans too, and a mouse zooms with Ctrl+wheel, which is also how a browser reports a trackpad pinch. The flag is off by default for that reason. The [online gallery](https://sciqlop.github.io/NeoQCP/) turns it on.

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_gestures]
:end-before: // [/interactions_gestures]
:language: cpp
:dedent:
```

## Choose which axes move

By default the mouse moves every axis of the rect. `setRangeDraggable(false)` and `setRangeZoomable(false)` keep one axis still.
You can also list the axes for each orientation:

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_drag_axes]
:end-before: // [/interactions_drag_axes]
:language: cpp
:dedent:
```

![Two y axes that pan and zoom together](images/interactions-drag-axes.png)

`setRangeDragAxes()` and `setRangeZoomAxes()` take one list with axes of both orientations, or two lists when an axis must react to the other orientation.
{doc}`axes` explains how to link axes so that they always share a range.

## Select plottables, axes and legends

Turn on the `iSelect...` flags for what may be selected.
A click then selects the object under the cursor and deselects everything else.
With `iMultiSelect`, holding the multi-select modifier keeps the old selection. The modifier is `Ctrl` by default.

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_select]
:end-before: // [/interactions_select]
:language: cpp
:dedent:
```

![A selected graph and a selected x axis](images/interactions-select.png)

- A click is a press and release that moved less than 3 pixels. A longer move is a drag.
- `setSelectionTolerance()` takes a `QCP::PixelLength`: how far a click may land from a line and still hit it. The default is `8_px`.
- An axis has parts: `spAxis` (line and ticks), `spTickLabels` and `spAxisLabel`. `QCPAxis::setSelectableParts()` limits which ones a click can select. A legend has `spLegendBox` and `spItems` in the same way.
- Selected objects use their `selected...` pens, fonts and colours, for example `QCPAxis::setSelectedBasePen()` or `QCPLegend::setSelectedTextColor()`. The ones you never set take the selection colour of the {doc}`theme <styling>`.

Read the current selection back with `selectedPlottables()`, `selectedGraphs()`, `selectedAxes()`, `selectedLegends()` and `selectedItems()`.
`deselectAll()` clears everything.

## How much of a plottable is selected

A plottable is not simply selected or not. It holds a `QCPDataSelection`: a list of index ranges into its data.
`setSelectable()` decides what the user may select, with a `QCP::SelectionType`:

- `QCP::stNone`: not selectable.
- `QCP::stWhole`: any selection makes the whole plottable look selected. This is the default.
- `QCP::stSingleData`: one data point at a time.
- `QCP::stDataRange`: one contiguous range. Selecting two distant points also selects everything in between.
- `QCP::stMultipleDataRanges`: any combination of points and ranges.

A click selects the nearest point. A {ref}`selection rect <selection-rect>` selects every point inside it.
This example selects a range from code, and gives the selection a look of its own with a decorator:

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_selection_types]
:end-before: // [/interactions_selection_types]
:language: cpp
:dedent:
```

![A data range selected in red](images/interactions-selection-types.png)

`setSelection()` trims what you give it to the selectable type. It emits the plottable's `selectionChanged` signal, but not `QCustomPlot::selectionChangedByUser`.

### Reading a selection

A `QCPDataRange` holds a `begin` and an `end` index. Like an iterator range, `end` is one past the last point.
A `QCPDataSelection` holds several ranges, kept sorted and merged.
Selections can be added and subtracted with `+` and `-`, and give their total size with `dataPointCount()`.

For one-dimensional plottables such as `QCPGraph`, `QCPCurve` or `QCPBars`, an index is the position of a row, in key order.
Here the mean of the selected values is drawn as a dashed line:

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_selection_mean]
:end-before: // [/interactions_selection_mean]
:language: cpp
:dedent:
```

![Two selected ranges and their mean](images/interactions-selection-mean.png)

A selection is just indices. It does not follow the plottable if you change the data.
`QCPDataSelection::intersection()` with `QCPDataRange(0, plottable->dataCount())` trims a stale selection to the current data.

### Changing the selected look

Every plottable draws its selected data with a `QCPSelectionDecorator`.
The default one draws a blue pen, 2.5 pixels wide.

- `selectionDecorator()->setPen()` and `setBrush()` change the selected line and fill.
- `setScatterStyle(style, properties)` changes the selected scatter symbols. `properties` says which parts of `style` to use, for example only the pen (`QCPScatterStyle::spPen`). The rest comes from the unselected style.
- A `QCPSelectionDecorator` subclass can draw a decoration of its own around the selection by overriding `drawDecoration()`.
- `setSelectionDecorator()` takes a `std::unique_ptr` and replaces the decorator, which the plottable then owns. An empty pointer removes it, and selected data then looks like the rest.

A `QCPGraph` keeps one selection per component. It draws the selected segments with each component's selected pen. Once you style the decorator, or set one of your own, the line takes the decorator's pen and the markers its marker style. Error bars of a selected component use its selected pen. See {doc}`graphs`.

A plottable that wants to react to a new selection overrides the protected virtual `QCPPlottable::assignSelection()`.

(selection-rect)=
## Drag a rectangle

`setSelectionRectMode()` turns a left-button drag into a rubber-band rectangle:

- `QCP::srmNone`: no rectangle. Dragging pans. This is the default.
- `QCP::srmZoom`: on release, the axes zoom to the rectangle. Only the range zoom axes of the axis rect move.
- `QCP::srmSelect`: on release, the data points inside the rectangle are selected. `iSelectPlottables` must be on.
- `QCP::srmCustom`: nothing happens on release. Connect to the signals of `selectionRect()` (`started`, `changed`, `canceled`, `accepted`) and do it yourself.

Escape cancels a rectangle being dragged: nothing is zoomed or selected, and `canceled` is emitted. `selectionRect()->cancel()` does the same from code.
Replacing the rectangle with `setSelectionRect()` during a drag cancels the drag, and `canceled` is emitted. Deleting the rectangle emits nothing, so code that tracks the drag should also watch its `destroyed` signal.

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_selection_rect]
:end-before: // [/interactions_selection_rect]
:language: cpp
:dedent:
```

![Points selected by a dragged rectangle](images/interactions-selection-rect.png)

The picture fakes the drag with a rectangle item, since nobody holds a mouse when the guide is built.

Without `iMultiSelect`, only the plottable with the most points inside the rectangle gets selected.
With the multi-select modifier held, the new points are added to the old selection.

While a rectangle mode is set, a drag never reaches the axis rect, so it cannot pan.
To offer both, switch the mode when the button goes down, before the plot handles the press.
`mousePress` cannot do it: like every input signal, it arrives once the plot has handled the event.
A Qt event filter sees the press first:

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_rect_mode_filter]
:end-before: // [/interactions_rect_mode_filter]
:language: cpp
```

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_rect_mode_switch]
:end-before: // [/interactions_rect_mode_switch]
:language: cpp
:dedent:
```

`selectionRect()->setPen()` and `setBrush()` style the rectangle. Until you set its pen, it takes the selection colour of the {doc}`theme <styling>`; in the light theme it is grey.

## React with signals

`QCustomPlot` re-emits the raw mouse events, then more specific ones:

- `mousePress`, `mouseMove`, `mouseRelease`, `mouseDoubleClick`, `mouseWheel`: every event, passed as is. They arrive once the plot has handled the event, before Qt goes on with it, so a slot may delete the plot, preferably with `deleteLater()`. `event->ignore()` in a slot passes a mouse event or wheel on to the parent widget only if you clear `Qt::WA_NoMousePropagation`, which the plot sets by default, as in 2.x. The click signals below arrive the same way.
- `plottableClick(plottable, point, event)` and `plottableDoubleClick`: `plottable` is a handle and `point` is a `QCPDataPoint` with the `row` and `component` that were hit. A click that hit no row gives row -1 and component -1; a plottable with one column uses component 0. A default `QCPDataPoint` is such a miss.
- `axisClick(axis, part, event)`, `legendClick(legend, item, event)`, `itemClick(item, event)` and their double-click versions: the objects arrive as handles, and `legendClick` gives an empty item on the legend frame itself.
- `selectionChangedByUser()`: a click or a selection rect changed what is selected. It is not emitted for changes made from code.
- `beforeReplot()`, `afterLayout()` and `afterReplot()`: around each replot.

The objects have their own signals:

- `QCPAxis::rangeChanged(newRange, oldRange)`: on every pan, zoom or `setRange()`.
- `selectionChanged()` on a plottable, an item, an axis, a legend, a legend row, a text element and the polar axes, and `selectableChanged()` on the same objects.

A selection signal carries no argument: it says that something changed, and the slot reads the object.
`selected()` answers whether anything is selected, `selection()` the selected data ranges of a plottable, and `selectedParts()` the selected parts of an axis, a legend or a polar axis. `selectable()` tells whether the user may select the object at all, as a `QCP::SelectionType`.

For example:

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_signals]
:end-before: // [/interactions_signals]
:language: cpp
:dedent:
```

### Removing from a slot

Every signal above may be answered by a removal, including the signal's own sender: remove a plottable, an item, an axis rect, a legend, a colour scale or a layer through the plot's removal calls (`removePlottable()`, `removeItem()`, `removeLayer()`), an axis rect's `removeAxis()`, a layout's `remove()` or `take()`, or one of the `clear` calls. The plot itself is not removed but deleted, preferably with `deleteLater()`. That is for a plot made with `new` or owned by a parent widget. A plot on the stack dies with its scope; it must not be deleted from a slot at all.
The removal takes effect when the call returns: the object leaves every list, layer, legend row, group and colour-scale link at that moment, so the next slot runs with it gone from the plot, while the code that asked may still read its own members.
The container that held it announces the removal with `plottableRemoved()`, `itemRemoved()`, `QCPAxisRect::axisRemoved()`, `QCPLayout::elementRemoved()`, `QCustomPlot::layerRemoved()`, `QCustomPlot::plottableGroupRemoved()`, `QCustomPlot::barsGroupRemoved()` or `QCPPolarArea::radialAxisRemoved()`, and the object is readable there.
It is freed when the event loop gets to it, so its `destroyed()` comes after the slot returned: to wait for that, call `QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete)`, or watch the removed signal instead.
A second removal of the same object does nothing.

A queued connection is the one place to be careful: its call may be delivered after the deferred delete, so hold the object in a `QPointer` taken while it was alive and treat the argument as a key rather than a pointer to read.

Deleting an object with a plain `delete` from a slot stays Qt's business: Qt's rule there is `deleteLater()`, and NeoQCP keeps it working, but a plain delete is not announced, only the object's own `destroyed()` fires.
One place a removal is not allowed is inside a paint, layout or mapping virtual: `draw()`, `drawLegendIcon()`, a ticker, a label renderer, or an axis link's `forward()` or `inverse()`. The plot is walking the objects it reads there, so a removal from one of them stays out of contract and is reported, as a plain delete made while an operation is open is reported.

## Find the data point under the mouse

`QCPDataLocator` answers "which data point is here?".
It works with `QCPGraph`, `QCPCurve`, `QCPColorMap` and `QCPHistogram2D`.
It has two ways to search:

- `locate(pixelPos)`, after `setPlottable()`: the point nearest to a pixel position, found by the plottable's own hit test. For lines, the cursor must be inside the axis rect. For colour maps, it is the cell under the cursor.
- `locateAtKey(plottable, key, value)`: the point nearest to a key. Colour maps also need the `value`, and a key and value outside the data find nothing.

Both return `true` when they found something. Then `key()`, `value()` and `dataIndex()` describe the point.
For colour maps, `data()` is the cell's z value. For a `QCPGraph` found by key, `componentValues()` holds the value of every component.

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_data_locator]
:end-before: // [/interactions_data_locator]
:language: cpp
:dedent:
```

![A tracer on the data point nearest to t = 3.7](images/interactions-data-locator.png)

In an application, call `locate()` from `mouseMove`.
NeoQCP turns on mouse tracking, so `mouseMove` arrives even with no button pressed:

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_locate_on_move]
:end-before: // [/interactions_locate_on_move]
:language: cpp
:dedent:
```

`QCPDataLocator` is not a `QObject`. The lambda owns it through a shared pointer, so it lives as long as the connection.

To find which plottable is under the cursor in the first place, use `customPlot->plottableAt(pos, onlySelectable, &point)`, where `point` is a `QCPDataPoint`.

## Show a crosshair

`rect->crosshair()` draws two lines through the point under the mouse and writes its coordinates.

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_crosshair]
:end-before: // [/interactions_crosshair]
:language: cpp
:dedent:
```

With a plottable the lines snap to the point `QCPDataLocator` finds. Without one they follow the mouse.
`moved()` tells when they move, and `at()` where they cross.

## Go back to the first view

`customPlot->resetView()` undoes what the mouse did: each axis goes back to the range it had before the first drag, wheel or zoom. Call it from a "home" button.
A range your code sets, or a fit it asks for, is the new view to go back to.

## The busy indicator

A plottable can say "my data is not ready yet".
When it stays busy for a moment, it fades, and its legend entry gets a `⟳` in front of its name.
It comes back when it is no longer busy.

Plottables that resample on worker threads (`QCPGraph`, `QCPColorMap`, `QCPHistogram2D`) are busy on their own while they work.
You can mark any plottable busy yourself, for example while its data downloads:

```{literalinclude} snippets/interactions.cpp
:start-after: // [interactions_busy]
:end-before: // [/interactions_busy]
:language: cpp
:dedent:
```

`busy()` is the state right now. `visuallyBusy()` is what is drawn.
The two differ because of two delays: the fade only starts after the plottable has been busy for 500 ms, and it only ends after 500 ms of not being busy.
This keeps short jobs from making the plot flicker.
The signals `busyChanged` and `visuallyBusyChanged` follow each one.

The look comes from the {doc}`theme <styling>`, and each plottable can override it:

- `setBusyFadeAlpha()`: the opacity while busy, 0.3 by default.
- `setBusyIndicatorSymbol()`: the legend prefix. An empty string shows none.
- `setBusyShowDelay()` and `setBusyHideDelay()`: the two delays, as `std::chrono::milliseconds`.

The `reset...()` methods drop a plottable's override and fall back to the theme again.

## Differences from QCustomPlot

The mouse works like upstream QCustomPlot, with these changes:

- `noAntialiasingOnDrag` is on by default. While you drag, and while the wheel turns, antialiasing is off. It comes back on release, or 300 ms after the last wheel step.
- Mouse tracking is on, so `mouseMove` is emitted without a pressed button.
- Pan and zoom are on by default: a drag pans and the wheel zooms, where 2.x began with no interaction. `setInteractions(QCP::iNone)` gives the 2.x behaviour back.
- The plot takes keyboard focus on click, and on Tab (`Qt::StrongFocus`). Every key reaches your slots through `keyPress(QKeyEvent*)` and `keyRelease(QKeyEvent*)` first; a slot that calls `accept()` on the event keeps the plot's own handling from running on it. Unless a slot took it, `Delete` and `Backspace` emit `deleteRequested()` on every selected item. The item is not deleted for you.
- An item handles its own mouse through `QCPMouseEvent`: a press it accepts gives it the whole drag. See {doc}`items`.
- Plottables can show the busy indicator described above.
- `QCP::iGestures` adds trackpad and touch gestures (swipe, pinch).

The API reference has the details: <a href="api/classQCustomPlot.html">QCustomPlot</a>, <a href="api/classQCPAxisRect.html">QCPAxisRect</a>, <a href="api/classQCPDataSelection.html">QCPDataSelection</a>, <a href="api/classQCPSelectionDecorator.html">QCPSelectionDecorator</a>, <a href="api/classQCPSelectionRect.html">QCPSelectionRect</a>, <a href="api/classQCPDataLocator.html">QCPDataLocator</a>.
