# NeoQCP 3.0 — new plot types: design

The plots of the matplotlib gallery that NeoQCP cannot draw, or only with a page of code. Backlog n1 to n9. n10, the peak-fit
editor, exists: `examples/user-code/peak-fit`.

## Rules

1. **Public drawing API only.** Each type is written as a user would write it: a class over `QCPPlottable`, `QCPPlottable1D<Row>`
   or `QCPPlottable1D<Row, QCPColorMapped>`, and `draw(QCPDrawContext&)`. Where the public API falls short, the API is fixed, not
   gone around. This is a test of it.
2. **One call on the area makes the plot**, with an options struct, like `line()` and `bar()`. Data go through
   `qcp_numbers` / `qcp_columns`, so numpy arrays and containers of any library work.
3. **Same names in Python.** No loop over points in Python.
4. **Everything the bases give keeps working**: data calls, feed, selection by row, legend row, ranges, pan without a new
   recording where the positions are data, exports as vectors.
5. Colours by value go through the rect's colour scale.
6. Each one: a test class, a guide section with a picture, a compiled snippet, a gallery entry, a Python test, a benchmark if
   it can hold many points.

## The types

### Vector field and streamlines (n1)

```cpp
rect->quiver(x, y, u, v, { .unitsPerPixel = 0.1, .pivot = QCPVectorField::Pivot::Middle });
rect->quiver(x, y, u, v, { .colorByLength = true });
rect->streamlines(x, y, u, v, { .density = 1.5 });   // u, v on the grid x × y
```

- `QCPVectorField`: rows (key, value, u, v). An arrow is `v` units long per pixel, one scale for both directions, so its angle on
  screen is the angle of (u, v), `u` along the key axis and `v` along the value axis whatever their orientation or reversal.
  No scale given: the longest arrow is as long as the mean on-screen distance between the points,
  `sqrt(area of their pixel box / number of points)`, each side using its own axis scale, from all rows so a pan keeps it.
  A key arrow of a given length, `setKeyArrow(length, text)`, is drawn at the plot scale as the legend icon and its row shows
  `text` without changing the plottable's name.
  A row sorts by its key; NaN in u or v draws nothing; a zero vector draws a dot.
- `QCPStreamlines`: takes a field on a grid, the source of a colour map twice. Lines are integrated in the normalised grid box
  (RK4 with a fixed step of a fifth of a cell, u and v divided by the axis spans), start on a spacing grid, integrate both ways
  into one joined line, and stop near another line, at a NaN cell or on returning to a cell they left before (except the current
  or just-left cell). An arrow head in the middle of each is drawn with pixel offsets. Grids with fewer than two rows or columns,
  mismatched sizes or y per column are refused by setDataSource(); descending grids are accepted. The cost depends on the
  density and not on the grid. The lines are computed at the first draw after a change, in data coordinates: a pan and a zoom reuse
  them. A zoom records the arrow heads again, since their direction is one on screen.

### Polar bars and polar colour maps (n2)

```cpp
area->bar(angles, radii, { .width = 0.3, .base = 0 });
area->colorMap(angles, radii, z, { .gradient = QCPColorGradient::gpViridis });
```

- `QCPPolarBars`: rows (angle, radius, width, base), a wedge each. The arcs are recorded as polygons in data coordinates, with points every
  2 degrees: the transform bends them, and the pan keeps them.
- `QCPPolarColorMap`: a `QCPColorMapped` over the same 2-D source as `QCPColorMap` (sorted angles and radii, per-angle radii
  allowed). For each device pixel of the disc, the inverse of the transform gives the cell and the cell the colour; an export
  draws at its own scale. A colour bar next to the disc: the polar area owns a colour scale like an axis rect, in its right margin.

### Violins (n3)

```cpp
rect->violin(keys, samplesPerKey, { .width = 0.8, .bandwidth = {}, .median = true, .quartiles = true });
```

`QCPViolin`: one density per key, Gaussian kernel, Scott's rule unless a bandwidth is given, 128 points between the smallest and
largest sample. Each row keeps its finite samples; the five-number summary and the density are computed from them when rows
arrive or the bandwidth changes, so duplicate keys keep their own densities and a row without samples draws no distribution.
Samples are binned before the Gaussian convolution. Box plots from samples exist: `boxplot(keys, samplesPerKey)`.

### Bubbles (n4)

```cpp
rect->bubbles(x, y, sizes, { .values = colours, .diameters = { 4_px, 40_px } });
legend->addSizes(bubbles, { 10, 100, 1000 });
```

`QCPBubbles`: rows (key, value, size, colour value). The area of a disc follows its size, from the smallest to the largest given;
`setSizeRange()` fixes the ends. Drawn as pixel discs, big ones first, so the small ones stay visible and clickable. Works on a
polar area too: `area->bubbles()`. Size rows in the legend are drawn from the same mapping and follow it. `scatter()` stays for
markers of one size. Size rows in every legend showing the bubbles follow the mapping, the diameters, the pen and
the rows; a disc whose centre is just outside the view still draws when its radius reaches in.

### Stacked areas (n5)

```cpp
rect->stack(keys, columns, { .names = { "H", "He", "O" }, .baseline = QCPStackedAreas::Baseline::Zero });
```

`QCPStackedAreas`: one row source with N columns, one legend row per column, one colour of the cycle per column. Baselines: zero,
centred. A NaN counts as nothing. The value range and the pointer give the column's own value, not the sum. Each column records
one fill between its edges per run of equal look, dense rows collapse to a lowest-low/highest-high band per pixel column, the
pen draws the upper edge (default NoPen), and every legend showing the areas follows their columns.

### Events (n6)

```cpp
rect->events(timesPerRow, { .offsets = {}, .length = 0.8 });
```

`QCPEvents`: rows (key, line). One tick per event. When more than one falls on a pixel of the same line, one is drawn: a million
events cost what the width of the plot costs. That needs the pixels of the frame, so a zoom records again; a pan does not.

### Hexagon bins (n7)

```cpp
rect->hexbin(x, y, { .columns = 40, .minimumCount = 1 });
```

`QCPHexbin`: a `QCPColorMapped`. `columns` hexagons span the key extent of the data in axis scale space; hexagon height
follows the ratio of the rect's pixels to the ranges the axes have when showing all the data, so bins are regular once the
axes show all the data, fixed in data coordinates afterwards. On a log axis the bins are regular in the space of the axis.
Binned on a pipeline, as the 2-D histogram is. Colour is the count, or the mean of a third column: `{ .values = z }`.

### Categories on an axis (n8)

```cpp
rect->bar(QStringList { "apple", "pear" }, values);
rect->xAxis()->setCategories({ "apple", "pear", "fig" });
rect->xAxis()->categoryIndex("pear");   // 1
```

`QCPAxisTickerCategory`: names at 0, 1, 2... with a label for each that fits: when they are too tight, every second or third is
left out. `setCategories()` installs it and sets the range to (-0.5, n - 0.5). `bar()`, `line()`, `scatter()`, `boxplot()`, `violin()` take
names for the keys: a name the axis does not know is added at the end. The data hold the index.

### Contours: labels and styles (n9, L14)

```cpp
map->setContourStyles({ { .level = 0.0, .pen = thick, .label = "zero" } });   // others: the contour pen
map->setContourLabelFormat({ .format = 'f', .precision = 1 });
```

Labels become text commands: real text in PDF and SVG, selectable, drawn once. The line is cut under its label. A level may have a pen
and a text of its own; `colorMap()` also gets `.contours = { .levels = ... }` in its options, and `rect->contour(x, y, z, levels)` draws contours without the map's
colours.

## Not in 3.0

Broken axes, tables, 3-D, hatches beyond Qt's, a normalisation class (the scales cover log, symlog, power and custom).

## Order

n8, n5, n6 (simple rows), n4, n1, n3, n2, n7, n9. One commit each, with its docs.
