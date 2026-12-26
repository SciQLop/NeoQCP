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
| L9 | One row or one column of arrays draws nothing | `colorMap(x, y, z)` and `setData()` take cell edges too: n + 1 numbers for n cells. Centres stay n numbers. One centre alone is a misuse with a message that names the edges |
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
