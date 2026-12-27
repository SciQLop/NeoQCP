# Axes

An axis maps data coordinates to pixels, and draws the ticks, tick labels and label that explain the mapping.
Every plottable is drawn in a coordinate system. In an axis rect that system is two axes: a key axis and a value axis (`keyAxis()`, `valueAxis()`); in a polar area it is the angular axis and a radial axis. `plottable->system()` returns it. {doc}`coordinate-systems` is the contract for writing a system of your own.
This page covers <a href="api/classQCPAxis.html">QCPAxis</a>: its range and scale, the tickers that choose where ticks go, number formats, grids, labels with LaTeX, extra axes, and how to keep axes in sync.

## The four default axes

A new `QCustomPlot` has one axis rect with four axes, one on each side:

- `xAxis()` at the bottom and `yAxis()` on the left. They are visible, with a grid.
- `axis(QCPAxis::atTop)` and `axis(QCPAxis::atRight)`. They are hidden, and their grids too.

An axis belongs to its axis rect, so the rect hands it out.
`add<T>()` draws on the rect's bottom and left axes unless told otherwise.
Show the other two with `setVisible(true)`.
`axisRect()->twinY()` gives a second value axis: the right one, visible, without a grid, with a range of its own. A second call adds another. `twinX()` does the same at the top. Draw against it with `line(x, y, { .valueAxis = twin })`.
`axisRect()->setFrame()` shows all four at once: the top and right axes take the bottom and left ones' range, scale, ticker and format, show no tick labels, and follow them with `linkTo`.
`setFrame({ .ticks = false, .grid = false })` leaves a bare frame: four visible axis lines, no ticks, no grid.

## Range, direction and label

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_basics]
:end-before: // [/axes_basics]
:language: cpp
:dedent:
```

![A temperature profile with depth growing downward](images/axes-basics.png)

The range is the part of the data the axis shows.

- `setRange(lower, upper)` or `setRange(QCPRange)` sets it.
- `setRange(position, size, Qt::AlignLeft)` sets it from one end, the centre (`Qt::AlignCenter`) or the other end (`Qt::AlignRight`).
- `setRangeLower()` and `setRangeUpper()` move one end.
- `moveRange(diff)` shifts it. `scaleRange(factor, center)` zooms around a point.
- `rescale()` fits the axis to the plottables on it, which an autoscale axis does at every replot anyway (see below). `QCustomPlot::rescaleAxes()` does that for every axis. A plottable's own `rescaleAxes()` fits the axes to that plottable alone, so it only knows that plottable's sticky values: use `QCustomPlot::rescaleAxes()` or `axis->rescale()` to honour all of them (a bar's baseline 0, for example).
- `setRangeReversed(true)` flips the direction: values grow to the left, or downward.

A <a href="api/classQCPRange.html">QCPRange</a> is just two doubles, `lower` and `upper`.
Its constructor swaps them if they come in the wrong order.
`size()`, `center()` and `contains(value)` do what they say. `expand()` grows a range to include a value or another range.

`setLabel()` sets the text along the axis.
Fonts and colours have their own setters: `setLabelFont()`, `setLabelColor()`, `setTickLabelFont()`, `setTickLabelColor()`.
{doc}`styling` covers pens, fonts and themes.

Three paddings control the space around the axis, in pixels. Their setters take a `QCP::PixelLength` (`5_px` or `QCP::PixelLength { 5 }`):

- `setTickLabelPadding()`: between the tick marks and the tick labels.
- `setLabelPadding()`: between the tick labels and the label.
- `setPadding()`: blank space outside the label, at the edge of the axis rect.

Tick marks and tick labels have their own switches:

- `setTicks(false)` hides the tick marks and their labels. To keep the labels without marks, use `setTickLengthIn(0_px)` and `setTickLengthOut(0_px)`.
- `setTickLabels(false)` hides the tick labels.
- `setSubTicks(false)` hides the small ticks between the labelled ones.
- `setTickLengthIn()`/`setTickLengthOut()` and `setSubTickLengthIn()`/`setSubTickLengthOut()` set their lengths in `QCP::PixelLength`.
- `setTickLabelRotation(QCP::Degrees)` rotates the tick labels. `setTickLabelSide(QCPAxis::lsInside)` moves them inside the axis rect.

## The range follows the data

`autoscale()` is true on a new axis: every replot fits the range to the data of the plottables drawn on it, with the same fit and margin as `rescale()`. Adding data to a graph is enough, and a plot nobody has touched never shows an empty corner.

The first range the code or the mouse asks for is taken as the answer, and the axis stops following: `setRange()` in any overload, `setRangeLower()`, `setRangeUpper()`, `moveRange()`, `scaleRange()`, a drag, a wheel zoom, a rubber band. `autoscale()` then reads false and later data leaves the range alone.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_autoscale]
:end-before: // [/axes_autoscale]
:language: cpp
:dedent:
```

- `setAutoscale(true)` starts following again, from the next replot; the range does not move at the call.
- `rescale()`, `rescaleAxes()` and a plottable's `rescaleAxes()` fit now and stop the follow, like any other range the code asks for: the fitted range is an answer, and later data leaves it alone. `setAutoscale(true)` starts following again.
- `setScale()` is not a range answer either: a logarithmic axis still follows its data.
- A range the axis cannot show is refused: the axis keeps the range it showed, and the refusal is reported through the misuse handler, naming the range it refused. An empty span (lower == upper), a span narrower than the smallest the axis can show (`QCPRange::minRange`), and a range outside the bounds it can show (`QCPRange::minRange` to `QCPRange::maxRange`) are all refused. A fit that reaches those bounds is not applied, and not reported.
- A linked axis follows its source's answer. A range that arrives through the link is not a range set on the follower; setting a range on the follower, or dragging it, answers for the pair.
- Only the visible plottables take part in the fit, as in `rescale()`. Hiding one does not refit by itself, since a visibility change is not a data change: the range stands until the next data change, which fits over the visible plottables.
- A polar plot's angular axis never fits: it shows the whole turn. Its radial axis does.

## The margin a fit leaves

A fit leaves part of the fitted span blank on each side, as matplotlib's `axes.xmargin` and `axes.ymargin` do.
The default is 5 % per side, so a marker or a lollipop disc sitting on an extreme value is not cut in half.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_rescale_margin]
:end-before: // [/axes_rescale_margin]
:language: cpp
:dedent:
```

![A fit with the default 5 % margin on x and 10 % on y](images/axes-rescale-margin.png)

- `setRescaleMargin(fraction)` sets the margin of one axis, `rescaleMargin()` reads it. `setRescaleMargin(0)` puts the data back on the edges.
- `rescale({ .margin = 0.1 })` and `rescaleAxes({ .margin = 0.1 })` take one margin for that call and leave the axes' property alone. `{ .onlyVisible = false }` fits the hidden plottables too.
- A plottable's own `rescaleAxes({ .onlyEnlarge = true })` never makes a range smaller, and `rescaleValueAxis({ .inKeyRange = true })` fits the values of the keys on screen.
- The fraction is of the span in the axis' own scale: of the data span on a linear axis, of the decades on a log axis. A log fit stays in its sign domain, since the margin is applied in log space.
- A fit of constant data has no span to widen: it recentres the current range instead, with no margin.
- Some plottables take no margin on a side they draw against, as matplotlib's sticky edges: a
  `QCPColorMap` or `QCPHistogram2D` keeps its data edges on the axes, and a `QCPBars`,
  `QCPHistogram` or an impulse `QCPGraph` keeps its baseline there. A colour map then fills its rect
  edge to edge instead of leaving a blank band, and a bar chart starts on the axis. A plottable
  reports those values from `stickyValues()`, a list of values rather than a range, so a map and a
  histogram on one axis each keep their own. A fit only honours the ones of the plottables it
  includes: a graph that reaches further than the map still gets the margin on its side. On a log
  axis a baseline of zero is not a value the axis can show, and an impulse graph's stems then run to
  the axis edge: no margin below, none above the baseline either.

## Logarithmic axes

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_log]
:end-before: // [/axes_log]
:language: cpp
:dedent:
```

![A power spectrum on log-log axes](images/axes-log.png)

`setScale(QCPScale::log())` makes the axis logarithmic.
A log axis cannot reach or cross zero. When asked for a range that does, the axis keeps the wider side of zero and replaces zero with a small value.
A point is the same: a value at or below zero is stored in the plottable, but the axis cannot place it. `coordToPixel` puts it 200 pixels outside the rect, so every such value lands at the same single pixel, outside the plot.

A log axis brings a `QCPAxisTickerLog` with it: `setScale()` installs the ticker of its
scale, so the log ticks above are the axis' own. The example sets one explicitly anyway,
which is how to change its settings: a `setTicker()` after `setScale()` replaces the
scale's ticker, and one made before it is replaced by the scale.

The log ticker puts ticks on whole powers of ten.
On a range shorter than about 1.6 decades there are too few of those. It then uses round mantissas instead: 1, 2 and 5 × 10ⁿ, then denser sets if needed.
On a very long range it skips powers to keep the labels apart.

## The scale is a value

`scale()` returns the axis' scale and `setScale()` takes one: an axis takes `QCPScale::linear()` or
`QCPScale::log()`, and a colour scale takes the same value as its data scale with
`setDataScale()`. Setting the scale an axis already has does nothing and emits nothing.

```cpp
plot.xAxis->setScale(QCPScale::log());          // the same as the log example above
colorScale->setDataScale(QCPScale::log());      // a logarithmic colour mapping
```

`QCPScale::symlog(threshold)` draws and interacts: a linear band of half-width `threshold` around
zero, logarithmic outside it, and one straight line in the scale's own space, so a line or a point
at zero has a pixel, panning moves the range by an offset there, and zooming keeps the point under
the pointer on its pixel, as a zoom does on any axis. The default threshold is 2. A colour scale's
symlog data scale maps its colours through the same space: z and -z are mirror colours, zero sits in
the middle, and the colour bar's axis takes the scale, so a bar pixel is the colour the map gives
that value.

`setScale()` also installs the default ticker of its scale, every time it is called: a
`QCPAxisTicker` for a linear scale, a `QCPAxisTickerLog(base)` for a log one and a
`QCPAxisTickerSymlog` for a symlog one. A scale equal to the current one gets that ticker
again but emits no `scaleChanged`. Call `setTicker()` after `setScale()` to choose your own.

A scale the axis refuses changes nothing, ticker included: the polar angular axis only takes the
linear scale, so asking it for a log one leaves its 30° ticker and its range alone. A subclass
whose geometry only knows one scale overrides `defaultTicker()` to say which ticker its scale
brings (the polar angular axis returns its fixed 30° one).

`scaleChanged` reports the new scale.

## Tickers

A ticker decides where the ticks go and what their labels say.
Each axis has one, set with `setTicker()`.
Tickers are shared pointers: several axes can share one, and changing it changes them all.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_tickers]
:end-before: // [/axes_tickers]
:language: cpp
:dedent:
```

![Every ticker on its own axis](images/axes-tickers.png)

- <a href="api/classQCPAxisTicker.html">QCPAxisTicker</a> is the default. It picks round steps: 1, 2, 2.5 or 5 times a power of ten.
- <a href="api/classQCPAxisTickerDateTime.html">QCPAxisTickerDateTime</a> reads coordinates as seconds since 1970-01-01 UTC. Its ticks fall on round dates and times. `setDateTimeFormat()` takes a `QDateTime::toString()` format. Labels use local time unless you call `setTimeZone()`. `dateTimeToKey()` and `keyToDateTime()` convert between coordinates and `QDateTime`.
- <a href="api/classQCPAxisTickerTime.html">QCPAxisTickerTime</a> shows durations, in seconds. The format uses `%d`, `%h`, `%m`, `%s` and `%z` for days, hours, minutes, seconds and milliseconds. `setFieldWidth()` sets the zero padding of each.
- <a href="api/classQCPAxisTickerLog.html">QCPAxisTickerLog</a> is for logarithmic axes, see above. `setSubTickCount()` sets the sub ticks per decade.
- <a href="api/classQCPAxisTickerSymlog.html">QCPAxisTickerSymlog</a> is the symlog axis' own ticker: decades outward from the linear band plus zero, thinned by the tick count, with the sub ticks on the mantissas outside the band and on a linear grid inside it. Decade labels are abbreviated as on a log axis. `scale()` returns the scale it draws. It follows matplotlib's `SymmetricalLogLocator`, with one caveat: the thinning step comes from the axis' `setTickCount()`, so a range of many decades thins where matplotlib, whose locator has a fixed budget of 15 ticks, keeps every decade. A decade the thinning skips keeps a sub tick, and both ends of the band get one. A base with no integer mantissas (a base barely above one) subdivides each gap linearly instead, as a thinned log axis does: a legal scale, however extreme, costs a bounded number of ticks.
- <a href="api/classQCPAxisTickerText.html">QCPAxisTickerText</a> puts your own labels at your own positions, and nothing else. `addTick(position, label)` adds one; `setTicks()` replaces them all.
- <a href="api/classQCPAxisTickerFixed.html">QCPAxisTickerFixed</a> uses the step you give with `setTickStep()`. With `setScaleStrategy(QCPAxisTickerFixed::ssMultiples)` it may use multiples of it when zoomed out, instead of crowding the axis.
- <a href="api/classQCPAxisTickerPi.html">QCPAxisTickerPi</a> labels multiples of π as fractions. `setPiValue(180)` makes it work on degrees. `setPiSymbol()` and `setFractionStyle()` change the look.

All tickers share three settings:

- `setTickCount(n)`: the number of ticks to aim for. It is a target, not a promise.
- `setTickStepStrategy()`: `tssReadability` (the default) prefers round steps; `tssMeetTickCount` gets closer to the count.
- `setTickOrigin()`: the coordinate the ticks are aligned to, 0 by default.

## Number formats

Numeric tick labels follow `setNumberFormat()` and `setNumberPrecision()`.
`setNumberFormat()` takes a `QCP::NumberFormat`:

- `format`: the `QString::number()` format letter: `f` fixed, `e` scientific, `g` whichever is shorter.
- `beautiful`: writes exponents as 5·10³ instead of 5e+03. It works with `e` and `g` only.
- `multiplyCross`: uses a cross (×) for the multiplication instead of a dot (·).

The default is `QCP::NumberFormat { 'g', true, false }`.
A bare old-style format letter is explicit: `setNumberFormat("g")` is `QCP::NumberFormat { .format = 'g', .beautiful = false }`, the same for `'e'` and `'f'` (in Python, `QCP.NumberFormat(format="g", beautiful=False)`).
The precision is the number of significant digits for `g`, and the number of decimals for `f` and `e`. The default is 6.

On a logarithmic axis, `setNumberFormat(QCP::NumberFormat { 'e', true, false })` with `setNumberPrecision(0)` gives clean powers: 10³ rather than 1·10³.

Tick labels are always plain text. They do not go through the LaTeX typesetter.

## Grid and sub-grid

Each axis owns a <a href="api/classQCPGrid.html">QCPGrid</a>, reached with `grid()`.
It draws lines across the axis rect at the axis ticks.

- `grid()->setVisible(false)` hides it.
- `grid()->setSubGridVisible(true)` adds lines at the sub ticks, as in the log example.
- `setPen()`, `setSubGridPen()` and `setZeroLinePen()` style the lines. The zero line is drawn at coordinate 0 when the range has values on both sides of it, tick or not. `Qt::NoPen` hides it.

`grid()` returns a fluent handle, so the setters chain: `ax->xAxis().grid().setPen(pen).setSubGridVisible(true)`.

The default axes draw their grids on the `grid` layer, below the plottables. {doc}`concepts` explains layers.

## Categories

An axis can label integer positions with names instead of numbers.
`setCategories()` installs a `QCPAxisTickerCategory` and sets the range to `(-0.5, n - 0.5)` so every name has a slot. Once
the user or your code has zoomed the axis, new names leave its range alone.
Labels too tight to fit are left out, so every second or third name is drawn on a narrow axis.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_categories]
:end-before: // [/axes_categories]
:language: cpp
:dedent:
```

![Bars on a category axis](images/axes-categories.png)

`bar()`, `line()`, `scatter()` and `boxplot()` take a `QStringList` of names as keys: each name uses its index in the axis categories, and a name the axis does not know is added at the end.
`categoryIndex()` reads a name's index, and `categories()` all the names.
The data store the index, so changing the names later does not move the data.
When category names are too crowded the painter keeps every second, third... name, those whose
category index is a multiple of the step, so names stay put while the axis pans. Other axes keep the
older rule: a label that would touch the one before it is left out.

## More axes

An axis rect can hold any number of axes on each side.
`axisRect()->addAxis(QCPAxis::atLeft)` adds one, and returns a fluent handle: `axisRect()->addAxis(QCPAxis::atLeft).setLabel("v").setRange(0, 1)` sets it up in one line. `axes()` lists them, also as fluent handles. Several axes on one side stack outward: the new one goes outside the existing ones.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_extra_axis]
:end-before: // [/axes_extra_axis]
:language: cpp
:dedent:
```

![Three quantities against one time axis](images/axes-extra-axis.png)

- Pass the axes to the handle: `plot->add<QCPGraph>().setAxes(keyAxis, valueAxis)`.
- `twinY()` shows the right axis without a grid. `addAxis()` puts an axis on any side, and it shows its grid: keep only one, as above.
- Colour each axis like its graph, so the reader knows which goes with which.
- `axisRect()->axis(QCPAxis::atLeft, 1)` finds an axis again by side and index. `removeAxis()` deletes one. Removing an axis leaves the plottables that mapped through it in the plot without a coordinate system: they are not drawn and report it once, until given a system again with `setSystem()`. Removing the rect afterwards does not remove them, since they are no longer in it.

For a second plot, rather than a second axis, add a second axis rect. {doc}`layout` shows how.

## LaTeX in labels

Write math between dollar signs. It is typeset like LaTeX.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_latex]
:end-before: // [/axes_latex]
:language: cpp
:dedent:
```

![Axis labels with typeset math](images/axes-latex.png)

- Only a `$...$` span is typeset. The text around it uses the normal font.
- A label with no `$...$` span is drawn as plain text and costs nothing extra. A single `$`, as in "Cost [$/kg]", stays a dollar sign.
- The same applies to colour scale labels, legend entries, text elements and text items. Tick labels are the exception: they are always plain.
- The typesetter is [JKQTMathText](https://github.com/jkriege2/JKQtPlotter). It needs no LaTeX installation, and its fonts are built in, so labels look the same on every platform.
- In C++ source, a raw string literal `R"(...)"` saves doubling every backslash.

The typesetting goes through a <a href="api/classQCPLabelRenderer.html">QCPLabelRenderer</a>:

- `axis->setLabelRenderer(QCPLabelRenderer::plainRenderer())` draws one axis label as plain text. `nullptr` gives the default renderer back.
- `QCPLabelRenderer::setDefaultRenderer()` replaces the renderer of everything else, and of the axes that were given none. `nullptr` gives plain text everywhere.
- Subclass `QCPLabelRenderer` to plug in another typesetter: `axis->setLabelRenderer(std::make_shared<MyRenderer>())`. The axis shares it, and one renderer can serve many axes.

LaTeX support is built in by default. Build NeoQCP with `-Dwith_latex=false` to leave it out, along with JKQTMathText. Labels are then plain text, dollar signs included.

## Long labels

A label longer than its axis is shortened in the middle, with an ellipsis.
The middle goes first because the start names the quantity and the end holds the unit.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_long_label]
:end-before: // [/axes_long_label]
:language: cpp
:dedent:
```

![A long y label shortened in the middle](images/axes-long-label.png)

A label with math is never shortened, because a formula cut in two no longer parses.
It is drawn whole, even if it overflows the axis.

## Linking axes

Axes are QObjects. When a range changes, the axis emits `rangeChanged`. `setRange` is a slot.
Connect one to the other, and the second axis follows the first; `linkTo()` does it in one call.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_linked]
:end-before: // [/axes_linked]
:language: cpp
:dedent:
```

![Two plots sharing one time range](images/axes-linked.png)

- `linkTo(source)` follows the source's range and its scale, and keeps the link one way: the source does not follow back.
- `QObject::connect(source, &QCPAxis::rangeChanged, target, qOverload<const QCPRange&>(&QCPAxis::setRange))` is the same follow by hand; it passes no scale. `setRange` is overloaded, so `qOverload` picks the range version; `rangeChanged` has one signature, `(newRange, oldRange)`.
- Following both ways through slots stops the fit: a slot that sets the range back is a range set
  like any other, and it freezes the axis. `linkTo()` is how an axis follows another one and keeps
  following its data.
- The user can pan and zoom either plot, the other one follows. {doc}`interactions` covers range dragging and zooming.
- The alignment group keeps the two axis rects aligned when their tick labels have different widths. {doc}`layout` explains alignment groups.

`rangeChanged` passes the old range too, so a slot can take either `(newRange, oldRange)` or just
`newRange`.
The axis also emits `scaleChanged` when its scale changes. A scale is a value: `QCPScale::linear()`,
`QCPScale::log()` or `QCPScale::symlog()`, passed to `setScale()` (see above).

### A second axis in other units

`linkTo()` makes an axis follow another one through two functions.
`forward` turns the source's values into this axis' units. `inverse` turns them back.
The linked axis keeps its own ticks and label, so it shows the same range in other units.

```{literalinclude} snippets/axes.cpp
:start-after: // [axes_secondary_units]
:end-before: // [/axes_secondary_units]
:language: cpp
:dedent:
```

![Temperature in Celsius on the left, Fahrenheit on the right](images/axes-secondary-units.png)

- The two functions must undo each other. Give both, or neither: without them the axes show the same range.
- Without functions the two axes also share their scale: the follower takes the source's at the link, follows its changes, and a `setScale()` on the follower is written to the source. With functions each axis keeps its own scale.
- Links without functions stay a star: linking to an axis that itself follows one that way links to its source, and an axis that drives such followers hands them to its new source when it is linked.
- Pan or zoom either axis, the other follows. A range set on the linked axis goes back through `inverse`.
- Both axes must be on the same plot and have the same orientation. Links through functions do not chain: their source cannot be linked itself.
- The linked axis follows the source's direction: reverse the source, not the linked axis.
- `unlink()` ends the link.
- A link function may unlink or re-link its axis. It must not `delete` its axis or the source, because the code that
  called it may still use them. Use `removeAxis()`: it frees the axis later.
- Without functions, `rescale()` on either axis fits the data of both, and sets the range once on the source. With functions, each side keeps its own data.
