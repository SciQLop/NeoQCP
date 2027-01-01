# What matplotlib has and NeoQCP 3.0 has not

Source: an outside review of the API (2026-12), each point checked against the code. What was wrong in it, already there,
or a deliberate difference from QCustomPlot 2 is not repeated here.

Yardstick: for the same numbers, the same picture as matplotlib, as long as there are no more cells than pixels (beyond that the
contours join cells, by design). Each plot type gets a test against numbers that matplotlib,
contourpy or scipy computed (a generator script beside the test, as `make-contour-reference.py`).

## Rules for all of it

- A plot type is one shortcut on the axis rect with named options, one plottable behind it, and the same call in Python.
- Work that grows with the data runs on a worker. A pan records nothing.
- No new class where an option on an existing one does it.
- Each item comes with: tests, a guide section with a compiled snippet and its picture, a changelog line, the Python binding.

## Stage A: areas made of triangles

**A1. `QCPDrawContext::triangles(points, colours)`.** Shared arrays in data units: three points per triangle, one premultiplied
colour per triangle. On the GPU it is one vertex buffer, moved by one delta in a pan, like `RectsCmd`. Triangles that share an
edge share its two points exactly, so multisampling leaves no seam. The painter joins the triangles of one colour that follow each
other into one path, and fills it without antialiasing, as matplotlib does for `contourf`. Selection by click finds the triangle.

**A2. Filled contours.** `ax->contourf(x, y, z, { .levels, .gradient, .fill })`, and `setContourFill(fill)` beside the other contour
properties of the two maps. The bands belong to `QCPContourOverlay`, which draws them under its lines; the map then draws no image.
- The band of a square is cut with the crossings its lines use, so fills and lines meet exactly. Same rule for saddles and for a
  missing corner. A square wholly inside a band gives two triangles.
- Colours as matplotlib: the gradient over the middles of the bands; the middle is geometric on a log data scale.
- `fill`: `QCP::ContourFill::{None, BetweenLevels, AndBelow, AndAbove, Everywhere}`, one enum for whether and where. Outside the levels nothing is drawn unless asked.
- The colour bar shows the bands as steps with a tick at each level, and a triangle at an extended end.
- It is traced in the job that traces the lines. Same cells, same views, same gaps.
- Several rows of whole squares of one band are one rectangle, so a flat region costs few triangles.

**A3. Scattered points.** `ax->tricontour(x, y, z)`, `ax->tricontourf(...)`, `ax->tripcolor(x, y, z)`, with optional
`.triangles` (indices). Plottable `QCPTriangleMap`. Without indices, a Delaunay triangulation on the worker. The tracer of a
triangle is its own; the crossing of an edge and the joining of crossings into lines are shared with the grid's.

## Stage B: statistics

Most of these extend what is there.

- **B1.** `boxplot(..., { .notch = true })`: the notch of matplotlib, median ± 1.57 IQR / sqrt(n). The row keeps its two notch ends; none
  when they are not given, so only the form that takes samples has them.
- **B2.** `QCPViolin::setMean(bool)` and `setExtrema(bool)`, beside `setMedian` and `setQuartiles`.
- **B3.** `hexbin(..., { .reduce })`, beside the count and the mean it has. The hexagons stay regular on screen, which matplotlib's are not: `QCP::Reduce::{Mean, Sum, Minimum, Maximum, Median, Count}`. An enum, because it runs on a worker and in
  Python a callable would hold the GIL there.
- **B4.** `ax->stem(x, y, { .baseline })`: the shortcut, and a baseline the user can set on an impulse graph.
- **B5.** `ax->kde(x, y, { .levels, .filled, .bandwidth })`: a 2-D Gaussian density (Scott's rule, as scipy's `gaussian_kde`) on a grid, shown
  by A2. Computed in the call, as box plots are: 3 ms for 10,000 points, 30 ms for a million. Scott's factor depends on the number of dimensions.
- **B6.** Python: `setComponentFill()` and `setComponentErrorBars()` of a graph, as keyword arguments, and their getters.

## Stage C: legend and colour bar

- **C1.** `legend->setPlacement(QCPLegend::Best)`: the corner or side that covers the fewest vertices of what is drawn, as matplotlib counts for most lines, chosen again when the
  data or the size change, not during a drag.
- **C2.** `legend->setDraggable(true)`, `legend->setTogglesPlottables(true)`: a click on a row hides its plottable, and the row stays, dimmed.
- **C3.** `axisRect->addLegend()`: a legend that takes the plottables of its own rect. The plot's legend stays the default.

## Stage D: the rest

- **D1.** `ax->barbs(x, y, u, v)`: a mode of `QCPVectorField`; flags of 50, 10 and 5.
- **D2.** `ax->pie(values, { .labels, .explode, .startAngle })`: a shortcut over `QCPPolarBars`: the widths are the shares of the turn.
- **D3.** A broken axis is two linked axis rects with the inner spines hidden and the cut marks drawn, as in matplotlib. One call on the plot
  makes them. Not a scale: pan and zoom have no meaning across a hole.
- **D4.** `QCPExportOptions::tight`: crops to what is drawn, with a margin.
- **D5.** `setInterpolation(QCP::Nearest | Linear | Cubic)` on the maps, beside `setInterpolate(bool)`. Cubic is computed with the
  cells on the worker, since neither the painter nor the sampler has it.
- **D6.** `plot->copyToClipboard()`, `plot->resetView()` (the ranges of the last fit), and a crosshair drawn over
  what `QCPDataLocator` finds.

## Not built, and why

- **Toolbar, print dialog, style sheets, model/view.** They belong to the application. `resetView()` and the existing calls are what a
  toolbar button needs.
- **Curve fitting, trigger detection.** Computation on the user's data, not drawing.
- **Tables.** A `QCPLayoutGrid` of `QCPTextElement` is one. The guide gets an example.

## Order

A, B, C, D; each stage is committed when its tests and the full suites pass. A1 comes first: A2, A3, B5 and D2 use it.

## Critique

One critique by another model before the code (16 points). Taken: 1, 2, 3, 6, 8, 9, 10, 12, 13, 14. Point 4 is wrong: a batch command reports
the shape that was hit, as the batched rectangles do. Point 5 stays: the edges of triangles are not antialiased in an export, as
matplotlib's bands are not, or every border between two bands would show.
