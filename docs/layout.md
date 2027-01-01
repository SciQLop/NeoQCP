# Layout

The layout system decides where each rectangle of the plot goes: axis rects, legends, titles, colour scales.
This page shows how to add a title, move the legend, stack several axis rects, align them, and place a colour scale.
It ends with how the layout computes sizes, for when the result is not what you expected.

## How it is organised

Every rectangle in the plot is a layout element (<a href="api/classQCPLayoutElement.html">QCPLayoutElement</a>).
A layout (<a href="api/classQCPLayout.html">QCPLayout</a>) is a layout element that arranges other elements.
It draws nothing itself.
Because a layout is also an element, layouts nest inside each other.

There are two layouts:

- <a href="api/classQCPLayoutGrid.html">QCPLayoutGrid</a> puts elements in rows and columns.
- <a href="api/classQCPLayoutInset.html">QCPLayoutInset</a> puts elements freely inside its area, aligned to a border or at a given place.

Each plot has one top-level grid, `plotLayout()`.
It fills the widget.
In a new plot, it has a single cell, holding the axis rect.

Each axis rect has its own inset layout, `insetLayout()`.
It covers the data area.
The default legend lives there, in the top-right corner.

The legend (<a href="api/classQCPLegend.html">QCPLegend</a>) is a grid too.
Its cells hold the legend entries, and it accepts any other element.

## Add a title

A title above one axis rect is one call:

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_rect_title]
:end-before: // [/layout_rect_title]
:language: cpp
:dedent:
```

The title sits centred above the rect, in its top margin, outside the top axis and a colour scale placed on top.
Its font is the top axis' label font at 1.2 times the size, in that axis' label colour, which follows the theme until you set it.
An empty title takes no room.
In a grid of rects the rects of a row keep their data tops aligned, titled or not.

A title of its own style:

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_title]
:end-before: // [/layout_title]
:language: cpp
:dedent:
```

![A plot with a bold title above it](images/layout-title.png)

`setTitle(text, style)` sets the font and the colour in one call; `setTitle(text)` alone keeps the top axis' label font.
The title asks for just the height of its text, so the axis rect keeps the rest.

A title that has to react to the user is a <a href="api/classQCPTextElement.html">QCPTextElement</a>, either added to the layout yourself or reached through the rect's `titleElement()`.
`QCPTextElement` also takes `$...$` spans and typesets them, like axis labels do.
It can be made selectable with `setSelectable(QCP::stWhole)`, and emits `clicked()` and `doubleClicked()`.

## Move the legend inside the axis rect

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_legend_inside]
:end-before: // [/layout_legend_inside]
:language: cpp
:dedent:
```

![A legend with a title in the bottom-left corner](images/layout-legend-inside.png)

The legend is element 0 of the axis rect's inset layout.
`setInsetAlignment(customPlot->legend, ...)` moves it to another corner or side: it takes the element itself, so there is no index to keep.
The inset layout keeps a 12 pixel margin around it.
It belongs to its axis rect: `remove()` on it is refused with one misuse and it stays, because it goes only when the rect goes. Remove its elements instead.

The inset layout has two placement modes, set per element with `setInsetPlacement()`:

- `QCPLayoutInset::ipBorderAligned` (the default for the legend): the element takes its minimum size and sticks to the side or corner given by `setInsetAlignment()`.
- `QCPLayoutInset::ipFree`: the element fills the rectangle given by `setInsetRect()`, in fractions of the axis rect. `QRectF(0.6, 0.1, 0.3, 0.3)` starts at 60 % of the width and 10 % of the height, and is 30 % wide and high.

`legend->setTitle(text, style)` puts a line of text above the items, as `setTitle` does on an axis rect.
It is drawn on the legend's layer, hidden with the legend, and an empty text takes no room.
Unless the style names a font or colour, the title is the legend's font at 1.2 times its size and the legend's text colour.
`setTitle(text)` alone changes the text and keeps the style.
A legend you make yourself can take its title before it is placed in a layout. `titleChanged` fires when it is set, placed or not.
`titleElement()` is the text element behind it.
It is not a cell of the legend, so item indexes do not move.
A click on the title goes to the title element: it emits the element's `clicked()`, not `legendClick`.

### Let the legend find its place

`legend->setPlacement(QCPLegend::Placement::Best)` puts the legend at the side or corner where it covers the least of the data, as matplotlib's `loc="best"` does.

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_best_legend]
:end-before: // [/layout_best_legend]
:language: cpp
:dedent:
```

![A legend in the free corner of a plot, and a second legend in the plot below](images/layout-best-legend.png)

- The place is chosen on each replot, but not while the mouse drags something. The legend stays where it is as long as no other place covers less.
- `setDraggable(true)` lets the left button drag the legend. It then stays where it was put.
- `setTogglesPlottables(true)` makes a click on a row hide what the row stands for, or show it again. The row stays, dimmed.

### One legend per axis rect

`rect->addLegend()` gives an axis rect a legend of its own. The plottables of that rect, those already there and those to come, have their rows in it and not in `plot->legend`.

## Move the legend outside the axis rect

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_legend_outside]
:end-before: // [/layout_legend_outside]
:language: cpp
:dedent:
```

![A legend in a row below the plot, entries side by side](images/layout-legend-outside.png)

1. A new grid goes into row 1 of the plot layout, under the axis rect.
2. `addElement()` moves the legend into it, the handle form: the layout takes the element out of its
   old layout first.
3. `setFillOrder(QCPLegend::foColumnsFirst)` lays the entries out side by side.
4. A tiny stretch factor on row 1 gives that row its minimum height. The axis rect gets the rest.

The extra grid is only there for its margins: it keeps the legend border a few pixels off the widget edge.

## A grid of axis rects

`setAxisRectGrid(rows, columns, options)` makes the plot a grid of axis rects in one call:

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_grid]
:end-before: // [/layout_grid]
:language: cpp
:dedent:
```

- `axisRect(row, column)` returns the rect of a cell; `axisRect()` is still cell (0, 0), with what it held before the call.
- The data edges of every column line up, and so do those of every row, shared axes or not: a colour bar beside one rect counts in its margin.
- `shareX` links the bottom axes of each column to the bottom rect's, which keeps the column's tick labels; the others hide theirs. `shareY` does the same per row with the left axes, the leftmost keeping its labels. Shared axes show one range and one scale, a drag or a zoom on any panel moves them all, and the fit covers the data of every panel.
- `rowStretch` and `columnStretch` size the rows and columns (a missing entry is 1).
- A second call grows or shrinks the grid. The rects in the kept cells stay; a rect outside the new grid goes with its plottables, items, colour scale and insets. The shares of the previous call are undone first.
- The main layout must hold axis rects only: a title row or a legend placed there is refused. Use `setTitle` on a rect, and the rect's own colour scale.

## Several axis rects

Arranging axis rects is what the layout system is for.
Create a <a href="api/classQCPAxisRect.html">QCPAxisRect</a> and add it to a cell, or ask the plot for one in that cell with `customPlot->add<QCPAxisRect>(row, column)`.

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_axis_rects]
:end-before: // [/layout_axis_rects]
:language: cpp
:dedent:
```

![One wide axis rect on top, two smaller ones below](images/layout-axis-rects.png)

- A grid cell holds one element, or one element covers several cells with a `QCPGridCell`: `plot->add<QCPAxisRect>(QCPGridCell { .row = 0, .column = 0, .columnSpan = 2 })` spans two columns, and `rowSpan` does the same for rows. `span(element)` returns the cell where the element sits; `element(row, column)` and `hasElement(row, column)` answer for every cell it covers, `elementAt(index)` and walks only at its top left cell. Two spans may not share a cell: that is misuse. `insertRow()` and `insertColumn()` make a span one longer when inserted inside it and move it when inserted before it; `simplify()` removes only rows and columns that nothing covers.
- Fixed cell sizes win over the elements' minimum sizes and count in the layout's own minimum and maximum: `setRowHeight(row, 80_px)`, `setColumnWidth(column, 120_px)`, read back with `rowHeight(row)` and `columnWidth(column)`. `std::nullopt` gives the row or column back to its elements and stretch factor. The spacing between the cells one element spans belongs to it.
- A new axis rect comes with four axes, the top and right ones hidden. `customPlot->add<QCPAxisRect>(row, column, false)` creates one with no axes; add them with `rect->addAxis(QCPAxis::atBottom)`.
- An axis belongs to its rect: `rect->xAxis()`, `rect->yAxis()`, and `rect->axis(QCPAxis::atTop)` for the other two. The plot's default rect is `customPlot->axisRect()`, cell (0, 0).
- `rect->add<QCPGraph>(x, y)` draws in that rect, through its own bottom and left axes; `rect->add<QCPGraph>(key, value, x, y)` names two of its axes.

A cell can span rows and columns, and a row or column can be given a fixed size:

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_grid_spans]
:end-before: // [/layout_grid_spans]
:language: cpp
:dedent:
```

Stretch factors share space between rows and columns:

- `setRowStretchFactor(row, factor)` and `setColumnStretchFactor(column, factor)` set one.
- `setRowStretchFactors()` and `setColumnStretchFactors()` set them all from a list.
- The default is 1. A row with factor 2 gets twice the height of a row with factor 1, as long as minimum and maximum sizes allow it.

Spacing is the gap between cells, in pixels:

- `setRowSpacing()` and `setColumnSpacing()`. The default is 5.

Other grid tools:

- `insertRow()` and `insertColumn()` add an empty row or column.
- `addElement(element)` without a cell fills the next cell nothing covers, following `setFillOrder()` and `setWrap()`. `setFillOrder(order, true)` places the existing elements again in their order, each with its span, at the first place it fits; it keeps row *i*'s height, column *i*'s width and both stretch factors while the new grid has that row or column. `setWrap()` only records the wrap for later additions and moves nothing.
- `addElement(row, column, std::unique_ptr<QCPLayoutElement>)` takes an element over: the layout
  owns it from then on, and hands it back as a handle. An occupied cell, an element of another plot
  and an empty pointer are each one misuse report, and a refused element is deleted. A layout that
  has no plot of its own refuses a plotted element too: attach the layout to the plot first, then
  fill it.
- `remove(element)` and `removeAt(index)` remove the element: it leaves the layout and the plot at
  once, is announced by `elementRemoved()`, and is freed when the event loop gets to it.
- `take(element)` and `takeAt(index)` hand the element over: it leaves the layout and the plot, and
  the caller owns the returned `std::unique_ptr`. The plottables and items drawn in a taken axis rect
  go with it, as they do when the rect is deleted; a taken colour scale lets its colour maps go, and
  adding it back does not re-attach them.
- To put a taken element back, move the unique pointer in,
  `addElement(row, column, std::move(taken))`: the layout owns it again.
- A move inside the plot is the handle form: `addElement(row, column, element)`, with the handle a
  getter handed out. The layout moves the element out of the cell it sits in, and refuses an element
  of another plot, or any plotted element when the layout has no plot of its own; a refused element
  stays where it was.
- `simplify()` removes only rows and columns that nothing covers, so the cover of every span stays intact.
- `clear()` removes every element, each freed the same way.

Deleting an axis rect deletes its axes, so a handle to one of them reports the object is gone.
The default legend lives in the first rect too, and goes with it.

## A broken axis

`setBrokenX()` leaves a part of the x axis out. It makes one axis rect for each range you keep, side by side, with cut marks between them. `setBrokenY()` does the same upward.

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_broken_axis]
:end-before: // [/layout_broken_axis]
:language: cpp
:dedent:
```

![A y axis cut between small values and one outlier](images/layout-broken-axis.png)

- The rects come back with the lowest range first. Give each the same data: each shows its own part.
- The parts have one scale: the plot area of each is as large as its range. The other axis is shared.
- Like `setAxisRectGrid()`, the call replaces the grid of the plot, and the next `setAxisRectGrid()` ends it.

## An inset

An inset is a second axis rect drawn inside a first one, as matplotlib's `inset_axes`:

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_inset]
:end-before: // [/layout_inset]
:language: cpp
:dedent:
```

The two `QCP::AxisRatio` corners passed to `addInset` are fractions of the parent's data rect, from its top left to its bottom right.
The inset's own data rect lands there; its tick labels fall outside it, inside the parent.
It has its own four axes and an opaque background in the plot's background colour.
Its grid is painted with it, on its own background layer, not by the plot's GPU grid layer: that one draws a rect's grid far below the inset.
It draws above everything of the parent, plottables added to the parent later included: it has its own layers above the plot's "axes" layer.
A newer inset draws above the older ones, and an inset of an inset stays inside its parent's stack.
A plottable or an item moved onto an inset's axes (its `setAxisRect`, an item position's `setAxisRect`) joins the inset's own data layer (its maps layer for a colour map), so it is drawn in the inset; moved back off, it returns to the plot's `"main"` (`"maps"` for a colour map) or `"annotations"` layer and goes under the inset's background.
Only an object on one of those default layers moves: one you put on a layer of your own stays there, and the inset's background then draws over it.
An item whose positions name different areas follows the first position that names one, so a connector from the parent into an inset measures in the parent and stays under the inset.
The four layers are named `inset N back`, `inset N maps`, `inset N data` and `inset N axes`, bottom to top, N counting the insets the plot has ever made, so `plot.layer("inset 1 data")` finds one and the numbers keep their meaning after an inset is deleted.
The inset's background follows the plot's, a later `QCustomPlot::setBackground()` included, until the inset's own `setBackground()` sets a brush or a pixmap: a theme leaves that choice alone, and the inset keeps the plot's colour when its parent rect's background changes, the way matplotlib's face colour does. `setBackground(QPixmap())` only clears the pixmap and leaves that choice alone. A `Qt::NoBrush` plot background leaves an inset see-through.
The inset's own title (`setTitle`) and colour scale draw on its axes layer, above its data.
A drag or a wheel zoom inside it moves the inset, not the parent.
It follows the parent when the plot resizes and is deleted with it, and it takes the plottables and items drawn in it with it, as every axis rect does.
`axisRects()` lists it after the grid's cells; it is not a cell.

`zoomIndicator(inset)` is matplotlib's zoom inset: the box the inset's ranges cover in the parent, and the connectors that join the box to the inset's corners.

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_zoom_indicator]
:end-before: // [/layout_zoom_indicator]
:language: cpp
:dedent:
```

The box runs from the inset's bottom axis range to its left axis range, in the parent's bottom and left axes.
The connectors are the two that reach the inset from the corners of the box, chosen by `qcp::zoomConnectorVisibility()`: an inset above and to the right of the box is joined at the box's top-left and bottom-right corners, so no connector crosses the inset.
The indicator is an item of the parent's, so it draws on the parent's own layer — the `"annotations"` layer for a top rect, the data layer of a parent that is itself an inset — under the inset's own layers, and `setPen` and `setBrush` style the box and the connectors.
It is remade when the inset's ranges change and when the frame moves under it, so dragging or zooming the inset, panning the parent or resizing the plot all leave the box on the data and the connectors on the inset's corners.
A hidden inset draws no indicator, and deleting the inset, or the indicator, leaves the other drawing nothing and crashing nothing.
A rect that is not an inset of this one, a grid cell, an inset of another rect or an inset of another plot, is misuse: one report and an empty handle. So is no inset at all; an item made by the helper can still be given none later with `setInset(nullptr)`.

## A table

There is no table class: a `QCPLayoutGrid` of `QCPTextElement` is one. Put it in a row of the plot's own grid, then fill it:

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_table]
:end-before: // [/layout_table]
:language: cpp
:dedent:
```

![Two curves, and a table of their properties below](images/layout-table.png)

The columns share the width evenly. `setColumnStretchFactors()` gives them other shares.

## Align edges with an alignment group

A <a href="api/classQCPAlignmentGroup.html">QCPAlignmentGroup</a> lines up the inner edges of its members.
A member can be an axis rect, a colour scale or any other layout element, in one plot or in several plot widgets.
`QCPAlignmentGroup::create(members, sides)` makes one. The default sides are left and right.

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_alignment_group]
:end-before: // [/layout_alignment_group]
:language: cpp
:dedent:
```

- An element joins one alignment group per side. Above, `main` is in a left/right group with `top` and in a top/bottom group with `right`.
- Joining a group for some sides leaves the element's previous groups on those sides only. Its other sides keep their groups.
- `alignmentGroup(side)` returns the group of one side, or null.
- `remove()` takes an element out of a group on every side. A group deletes itself when its last member leaves.
- Inside one plot, the edges line up from the first replot, also in an export of a plot that was never shown.
- Across plot widgets, members line up while both plots are shown.

### Stacked axis rects

Two axis rects stacked in a column rarely line up by themselves.
Each one sizes its left margin to fit its own tick labels, and "80000" is wider than "1".
`setAxisRectGrid(rows, columns, { .shareX = true })` takes the edges and the shared range in one call:

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_stacked_rects]
:end-before: // [/layout_stacked_rects]
:language: cpp
:dedent:
```

![Two stacked axis rects whose left and right edges line up](images/layout-stacked-rects.png)

- Group the left and right sides for rects in a column. Group the top and bottom sides for rects in a row. A grid does both for its cells.
- A group aligns edges; it does not make margins equal. Stacked rows keep their own top and bottom margins.
- `shareX` links the lower x axis to the upper one and hides the lower tick labels, so panning or zooming either rect moves both.

## Place a colour scale

A <a href="api/classQCPColorScale.html">QCPColorScale</a> is a layout element.
It goes in a cell next to the axis rect, usually on the right.

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_color_scale]
:end-before: // [/layout_color_scale]
:language: cpp
:dedent:
```

![A colormap with a colour scale to its right, same height](images/layout-color-scale.png)

- The colour scale sets its own width from its bar width and axis labels. The axis rect takes the rest of the row.
- `setType(QCPAxis::atBottom)` or `atTop` makes it horizontal; put it in a row above or below instead.
- Without the alignment group, the scale bar would not match the height of the data area.
- An axis rect offers a scale of its own: `rect->colorScale()` puts the bar in the rect's right margin, which is what most plots want. Ask for a scale of its own, as here, when the bar belongs in a cell of the layout, so the plot and the bar size separately.

{doc}`colormaps` covers colormaps and gradients.

## How sizes are computed

This part explains the mechanism, for when a layout does not come out as expected.

### Inner and outer rect

Every layout element has two rectangles:

- The **outer rect** is the whole area the parent layout gives it.
- The **inner rect**, returned by `rect()`, is the outer rect minus the margins.

The inner rect holds the main content.
The margins hold what goes around it, or nothing.
An axis rect draws data in its inner rect and puts the axes, tick labels and axis labels in its margins.

Until the first `replot()` the layout has not run, so the inner rect — and every size computed from it — is 0×0.
Place pixel-based items after a replot, or anchor them in plot coordinates.

### Margins

An element can compute its own margins.
`setAutoMargins()` chooses on which sides it does. The default is all four (`QCP::msAll`).
An axis rect computes each margin from the axes on that side: ticks, tick labels and label.

- `setMinimumMargins()` sets a floor for the automatic margins. An axis rect starts with 15 pixels on each side.
- `setMargins()` sets the margins by hand, on the sides where automatic margins are off.
- An alignment group, seen above, sets a side's margin so that its inner edge meets the group's shared edge.

To give a plot fixed margins, for example to line it up with something outside the widget:

```{literalinclude} snippets/layout.cpp
:start-after: // [layout_fixed_margins]
:end-before: // [/layout_fixed_margins]
:language: cpp
:dedent:
```

### Minimum and maximum size

- `setMinimumSize()` and `setMaximumSize()` bound the size an element accepts.
- `setSizeConstraintRect()` chooses what they apply to: `QCPLayoutElement::scrInnerRect` (the default, margins excluded) or `scrOuterRect` (margins included).
- An axis rect has a minimum size of 50 by 50 pixels, so its data area never gets smaller than that.

A grid first gives each row and column its minimum size.
Then it shares what is left by stretch factor, without going over any maximum.
If the widget is too small for all the minimum sizes, the minimums are ignored and everything shrinks in proportion.

A stretch factor must be positive: a factor of 0 or below is refused with a warning, and the previous factor stays (the list form replaces it with 1).
To give a row or column a fixed size, set its minimum and maximum size equal, or leave it at its minimum with a tiny stretch factor.

Inside a cell, an element gets the whole cell.
A maximum size limits the row or column it is in, not just the element.
