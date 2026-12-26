# NeoQCP 3.0 — the known limits and four new calls: design

Every entry of `docs/limits.md` was looked at again. Most stay: they are contracts, measured costs, or rare looks. The ones
below surprise or stop a user, so 3.0 fixes them. L3, L15 to L18 are in other stages (API clean-up, speed); L14 goes with
the contour styles of the new plot types.

Rules, as for all of 3.0: a fix ends with its entry gone from `docs/limits.md`; the public call has its final shape at
once, without an old name beside it; Python gets the same names; a test fails before the fix.

## A. Small fixes

| # | Limit | Fix |
|---|---|---|
| L1 | Selected error bars all take the selected pen | The bars of the selected rows take it, the others keep theirs, on the GPU and in an export |
| L2 | A column named "Component 0" by hand counts as unnamed | A component remembers that a name was given. An empty name gives the default back |
| L4 | The legend icon of a step histogram is a box | A step-shaped line across the icon, filled below when the histogram is |
| L5 | `QCPIntervals::pixelOf()` answers -1 or 0 when it does not know | `std::optional<QPointF>`, empty then |
| L8 | Colour map cells are linear on a log axis with a negative range | The spacing uses the sign of the range |
| L9 | One row or one column of arrays draws nothing | `colorMap(x, y, z)` and `setData()` take cell edges too: n + 1 numbers for n cells. Centres stay n numbers. One centre along an axis is accepted and installed, with one warning that names the edges |
| L11 | The crosshair of an unclipped tracer stops at the axis rect | It spans the widget |
| L12 | A graph guesses whether its decorator was styled | The decorator remembers that a setter was called: `isStyled()` |
| L19 | A handle's hash changes when its object dies | Already fixed: the entry goes |
| L20 | A rotated radial tick label is clicked by its upright box | The rotated box is tested |
| L21 | Legend icons of candles and error bars are misplaced in a scaled, rotated export | The icon is recorded in ratios of its box, like the others |

## B. Selection on polar areas (L13)

A rubber band selects the points inside its pixels. The test is on the pixel of each row, as for a curve. It selects ranges
of rows, one per run.

## C. Tracers follow any line (L10)

`QCPItemTracer` follows a graph today. It will follow a curve and a polar graph too, with one set of names:

```cpp
auto tracer = rect->tracer(curve, 2.5);   // the curve's t
tracer->follow(polarGraph, column);       // the angle is the key
tracer->setKey(0.8);
```

`setGraph()`, `graph()`, `graphKey` and `setGraphKey()` go: `follow(target, component = 0)`, `target()`, `key`, `setKey()`.
`interpolating` works on all three. A target is any plottable whose rows are sorted by a key and have one value per column;
others (bars, boxes) are a misuse. On a polar target the position is in the coordinates of its axes, and the item lives on
the polar area (see F1).

## D. Items on polar areas (F1)

`area->add<QCPItemText>()` works like `rect->add<QCPItemText>()`: the item is clipped to the disc, and its positions use the
angular and radial axes. The short calls that make sense there come with it: `text()`, `annotation()`, `arrow()`. The plot has
one adoption for an item, by the area it goes to; an axis rect and a polar area only say which axes the positions get.

## E. Clicks that say what was clicked (F2)

The eight click signals give handles, and the plottable ones a data point:

```cpp
struct QCPDataPoint { qsizetype row = -1; int component = 0; };
void plottableClick(const QCPHandle<QCPPlottable>& plottable, QCPDataPoint point, QMouseEvent* event);
```

A queued slot then never sees a deleted object. `component` is the column that was clicked. `plottableAt()` gives the same
struct in place of its row pointer.

## F. Axis tags (F3)

An arrow-shaped label on an axis that follows a value of that axis:

```cpp
auto tag = rect->yAxis()->addTag(graph->value(last), "3.2 nT");
tag->setValue(next);
tag->setFormat(...);     // or no text: the value, in the number format of the axis
```

It is an item, `QCPItemAxisTag`, one per call: a text, a pen, a brush, a position on the axis in its own units. It sits outside
the axis rect over the tick labels, points at the axis, and hides when its value is out of the range. It asks for no
margin: it is as wide as the labels it covers, or wider toward the inside of the plot's border.

## G. Intervals (L6, L7)

- Data calls as for the other plottables: `addData(columns)`, `removeData(from, to)`, `removeDataBefore(key)`,
  `removeDataAfter(key)`, `clearData()`, also on the feed. A row belongs to a key range by its start. Selection and a running
  drag follow the rows by their id. There is no `viewData()`: `setData()` moves the columns in, which costs nothing.
- A vertical key axis: bars run up, lanes stand side by side. Drawing, labels, lane names, clicks, drags and the arrow keys
  work along it. The code that works in "along the key" and "across the lanes" maps to x and y in one place.

## H. Grid cells (F4)

```cpp
auto wide = plot->add<QCPAxisRect>(QCPGridCell { .row = 0, .column = 0, .columnSpan = 2 });
plot->plotLayout()->setRowHeight(1, 80_px);
plot->plotLayout()->setColumnWidth(0, 120_px);
```

An element covers the cells from (row, column) over its spans. Two elements never share a cell: a misuse. A row or column
with a size keeps it; `std::nullopt` gives it back to the stretch factors. A spanning element asks for its minimum size
over all its rows and columns together: what one of them misses is shared by their stretch factors. A grid inside a cell works
already.

## Order

A first, then B to H, one commit per letter or per row of A. The click signals and the tracer change names: entries in
`docs/migrating.md`.

## Rulings after the critique (12-26)

**A.** L4: "filled" means what the histogram draws: a step histogram of several columns. L8: a range that crosses zero stays
linear; a log colour scale with a negative range is in scope too. L9: when x and y have the same length k and there are
k (k - 1) flat values, two readings fit: a misuse whose message names the 2-D form (Python) and the columns form (C++), no
silent choice. **Correction of L9 (second review):** one centre along an axis is not refused, since a window of data may
hold one spectrum; it is accepted and installed, with one warning carrying the message that names the edges. L20: both
polar axes. L21: the icons of candles were drawn without antialiasing and must stay so: no picture moves.

**B.** Already done in the code. Only the entry goes.

**C. Tracers.** The question "can you be followed" is asked to the plottable, with two virtual calls of `QCPPlottable`:

```cpp
//! The columns an item can follow; 0: none.
[[nodiscard]] virtual int followedColumns() const { return 0; }
//! The point at \a key of \a column, between two rows with \a interpolating, else that of the nearest row.
[[nodiscard]] virtual std::optional<QCP::Data> followedPoint(double key, int column, bool interpolating) const;
```

The graph (and what derives from it), the curve (its key is `t`) and the polar graph answer; a user's class can too. Everything
else is a misuse whose message names the three. What a graph's tracer does today stays: the values beyond the ends, the key
that is no number, the dead graph, the dependency on the data, the order of the signals. The position takes the target's
system; a target on another area moves the clip area there when the item was clipped to its old one. Names: `follow(target,
component = 0)`, an empty handle detaches; `target()` (`QCPHandle<QCPPlottable>`), `key()`, `setKey()`, `component()`;
properties `target`, `key`; signals `targetChanged(const QCPHandle<QCPPlottable>&)`, `keyChanged(double)`. The shortcut
`rect->tracer(target, key, options)` takes the three kinds, and the polar area has the same one. The old names go everywhere.

**D. Items on polar areas.** `QCustomPlot::adopt(item, area, system)` is the only adoption; the axis rect passes its first
two axes' system, the polar area its own. `clipRect()` stays the bounding rect of the clip area. The disc is clipped the way the
plottables of the area are (`exactClipRegion()`), on the GPU, in the painter and in exports. `QCP::AxisRatio` is measured in the
area's rect. Clicks outside the disc miss a clipped item. `text()`, `annotation()`, `arrow()` take `QCP::Position`, where
`QCP::Data` is (angle, radius). An item moves between areas with `setArea()` of its positions, as today. An item whose polar
area is deleted behaves as one whose axis rect is.

**E. Clicks.** All eight signals change in one commit. A row is -1 when no row was hit; `component` is -1 then too, and 0 for
plottables with one column. `struct QCPDataPoint` has `==` and prints. `legendClick(const QCPHandle<QCPLegend>&, const
QCPHandle<QCPLegendItem>&, QMouseEvent*)`: the item is empty on the frame of the legend. `plottableAt(pos, onlySelectable,
QCPDataPoint* point = nullptr)`. In Python the handles arrive as the objects themselves (or None), as in every other signal,
and `QCPDataPoint` is a value class with `row` and `component`. The mouse event still belongs to Qt: a queued slot must not
read it, and the docs say so.

**F. Axis tags.** `QCPAxis::addTag(double value, const QString& text = {})` gives the handle of a `QCPItemAxisTag`, on any
`QCPAxis` (a colour scale's axis too; not on polar axes). Without a text it shows the value as the axis's ticker labels it
(a date on a date axis), or in the `QCP::NumberFormat` of `setNumberFormat()`. The body starts at the axis line with its
arrow head, covers the tick labels, and is at least as wide as they are across the axis; one text line high plus 2 px on each
side. It hides when its value is not in the range or cannot be placed on a log axis. It goes with its axis. It is recorded, so a
pan does not lay out its text again. Item basics as for the text item: pen, brush, font, color and their selected
twins, `selectTest()` on its outline. Fill it by default with the axis's base pen colour and write in the theme's
background colour: a tag must be readable without styling.

**G. Intervals.** As written. Selection and drag follow by id already for `setData()`: use the same code. A row that a running
drag moves and that is removed ends the drag without an `intervalsEdited`.

**H. Grid.** `rowCount()`, `columnCount()` stay the size of the grid; `elementCount()` is their product. An element sits in its
top left cell; `elementAt(index)` gives it there only and nothing in the other cells it covers, so a walk meets it once.
`element(row, column)` and `hasElement()` answer for every covered cell. `span(element)` gives a `QCPGridCell`. A free cell for
`addElement(element)` is one that nothing covers. `insertRow()` and `insertColumn()` inside a span make it one longer; before
it, they move it. `simplify()` removes only rows and columns that nothing covers. `setFillOrder(order, true)`
places the elements again in their order, each with its span, at the first place it fits; it keeps row i's
height, column i's width and both stretch factors while the new grid has that row or column. `setWrap()` only
records the wrap for later additions, as in 2.x; it moves nothing. `take()` and `remove()` free
all its cells. `setRowHeight(int row, std::optional<QCP::PixelLength>)`, `setColumnWidth(...)`, getters `rowHeight(row)`,
`columnWidth(column)`. A size given by hand wins over the minimum size of the elements, and is part of the layout's own minimum
and maximum. Spacing between spanned cells belongs to the element. Without spans and sizes, every layout is what it was, to
the pixel.
