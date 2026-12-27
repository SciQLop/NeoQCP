# Polar plots

A polar plot places points by angle and distance from the centre.
Use it for directional data: antenna and microphone patterns, wind directions, phases.

Polar support comes from QCustomPlot 2.1, where it was a technology preview.
It works, but it is smaller than the Cartesian side: one graph type, no selection decoration, no legend by default.

## The pieces

- <a href="api/classQCPPolarArea.html">QCPPolarArea</a> takes a cell in the plot layout, like an axis rect, and owns the polar axes and the grid. It carries the area's background and inset layout.
- <a href="api/classQCPPolarAxisAngular.html">QCPPolarAxisAngular</a> is the angle axis: it draws the circle. The area creates one; `angularAxis()` returns its handle, so `area->angularAxis().setRange(0, 360)` chains.
- <a href="api/classQCPPolarAxisRadial.html">QCPPolarAxisRadial</a> is the distance axis, drawn as a spoke from the centre. The area creates one; `radialAxis()` returns its handle, which chains the same way.
- <a href="api/classQCPPolarGrid.html">QCPPolarGrid</a> draws the circles and spokes. The area owns it; `grid()` returns it.
- <a href="api/classQCPPolarGraph.html">QCPPolarGraph</a> is the data: a line through (angle, radius) points.

## A first polar plot

A polar area does not share the default axis rect: `polarArea()` puts one in its place.

```{literalinclude} snippets/polar.cpp
:start-after: // [polar_basic]
:end-before: // [/polar_basic]
:language: cpp
:dedent:
```

![Three microphone pickup patterns](images/polar-basic.png)

- `polarArea()` puts a polar area in the place of the default axis rect, which goes with its four axes and the legend. `polarArea(row, column)` makes one in another cell, and a later call returns the area that is there. A rect that already shows data is kept: the call is refused. There is no `axisRect()` left to ask, and `customPlot->legend` is null.
- `area->add<QCPPolarGraph>()` creates a graph on the area's first radial axis. It is an ordinary plottable: the plot owns it, lists it, puts it in the legend, and `plot.remove(graph)` deletes it.
- `setData(angles, radii)` copies the points. The angles are in the angular axis' coordinates: degrees here.
- `setPen()`, `setBrush()` and `setScatterStyle()` work as on a `QCPGraph`. A brush fills the closed curve.
- `setLineStyle(QCPPolarGraph::lsNone)` shows the points only. Give them a scatter style, or nothing is drawn.
- Values beyond the radial range are hidden along the rim; a segment that crosses the rim is drawn up to it. On a logarithmic radial axis a zero or negative value is a gap.

## Direction and units

By default the angular axis runs from 0 to 360, with 0 at the top and angles growing clockwise, like a compass.
Three settings change that:

- `setAngle()` takes a `QCP::Degrees` and sets where the start of the range sits on screen, measured clockwise from the right. The default is `-90_deg`: the top.
- `setRangeReversed(true)` makes angles grow counter-clockwise.
- `setRange(lower, upper)` sets the coordinates that span one full turn. The ticker should match.

For angles in radians, the way mathematics draws them:

```{literalinclude} snippets/polar.cpp
:start-after: // [polar_radians]
:end-before: // [/polar_radians]
:language: cpp
:dedent:
```

![A filled rose curve with angles in radians](images/polar-radians.png)

The default angular ticker is a `QCPAxisTickerFixed` with a 30° step.
For radians, replace it with a `QCPAxisTickerPi`.
`QCPAxisTickerPi` also works for degrees: `setPiValue(180)` labels 180 as π.
{doc}`axes` describes every ticker.

## The radial axis

The radial axis behaves like a normal axis along a spoke.

- `setRange()`, `setRangeReversed()` and `rescale()` work as on a `QCPAxis`. The default range is 0 to 5.
- `setScale(QCPScale::log())` makes it logarithmic. Give it a `QCPAxisTickerLog` too.
- `setAngle()` takes a `QCP::Degrees` and turns the spoke. With the default `setAngleReference(QCPPolarAxisRadial::arAngularAxis)`, the angle is measured from the angular axis' start, clockwise. The default is `45_deg`.
- `setTickLabelMode()` keeps the tick labels upright (`QCPPolarAxisRadial::lmUpright`, the default) or turns them with the spoke (`lmRotated`).
- Labels, fonts, pens, ticks and number formats have the same setters as on a `QCPAxis`.

The angular axis has most of those setters too, for its tick labels around the circle.

## The grid

`area->grid()` controls the circles and spokes.

- `setType()` picks which lines to draw: `QCPPolarGrid::gtAngular` (spokes at the angle ticks), `gtRadial` (circles at the radius ticks), `gtAll` (both, the default) or `gtNone`.
- `setSubGridType()` does the same for the sub ticks. It is `gtNone` by default.
- `setAngularPen()`, `setRadialPen()` and the `...SubGridPen()` setters style the lines.

## Fitting and interaction

`area->rescale()` fits every radial axis to the plottables on it, with the options of `QCPAxis::rescale()`: `rescale({ .margin = 0 })` ends the disc on the largest radius.
`QCustomPlot::rescaleAxes()` does the same for every area of the plot. The angular axis keeps its full turn.

The mouse pans and zooms the radial axis, like a cartesian one: `QCP::iRangeDrag` and `QCP::iRangeZoom` are on by default.
Rotating and zooming the angular axis with the mouse is off by default. Turn it on with `angularAxis->setRangeDraggable(true)` and `setRangeZoomable(true)`.
{doc}`interactions` covers the interaction flags.

## Items

Items join a polar area as they join an axis rect: `area->add<QCPItemText>()` binds their positions to
the polar system and clips them to the disc. `text()`, `annotation()` and `arrow()` make the common
items in one call, with their positions in whatever space they name.

```{literalinclude} snippets/polar.cpp
:start-after: // [polar_items]
:end-before: // [/polar_items]
:language: cpp
:dedent:
```

- Plot coordinates are (angle, radius): the item follows rotation and radial zoom.
- `QCP::AxisRatio` is measured in the area's bounding rect: its two axes are separable fractions of the
  width and height.
- A clipped item is cut by the disc, and a click outside the disc misses it. `clipRect()` is the
  bounding rect of the clip area.
- Mixing plot coordinates on one axis and ratios on the other still has no meaning on a disc: such a
  position is refused.

