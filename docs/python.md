# Python

NeoQCP has Python bindings, built with shiboken6 for PySide6. The Python names are the C++ names, so the rest of this
guide reads the same in Python. This page lists what is different.

## Install

The bindings ship as one abi3 wheel per platform, built by the `Python wheels` workflow. Download the wheel for your
platform from the workflow run's artifacts (`wheel-ubuntu-latest`, `wheel-macos-latest`, `wheel-windows-latest`) and
install it:

```bash
pip install NeoQCP-*.whl
```

It needs Python 3.12 to 3.14 and PySide6 6.12.0, which pip installs as a dependency. To build it yourself, configure
with `-Dwith_python=true`: `<build>/python` is then importable as it is, so `PYTHONPATH=<build>/python` is enough.

## Names

- Classes, methods and enums keep their C++ names: `QCustomPlot`, `axisRect()`, `QCPColorGradient.gpViridis`.
- An enum value named `None` is `None_` in Python, since `None` is a keyword: `QCPIntervals.HitPart.None_`,
  `QCPIntervals.SnapMode.None_`, `QCPIntervals.StackMode.None_`, `QCPItemSpan.HitPart.None_`,
  `QCPItemRSpan.HitPart.None_`.
- Options structs become keywords. `setAxisRectGrid(2, 1, { .shareX = true })` in C++ is
  `plot.setAxisRectGrid(2, 1, shareX=True)`, and `rect.line(x, y, pen=pen, name="signal")` takes the options of
  `QCPLineOptions` the same way. So do the fits: `axis.rescale(margin=0.1)`, `plot.rescaleAxes(onlyVisible=False)`,
  `line.rescaleValueAxis(inKeyRange=True)`.
- A plain number goes where C++ takes a value with a unit: `axis.setPadding(5)` is `axis.setPadding(QCP.PixelLength(5))`, and
  `item.setRotation(45)` is in degrees. Reading gives the value type, and `float(axis.padding())` the number.
  A `QCP.NumberFormat` is read only: make a new one, `axis.setNumberFormat(QCP.NumberFormat("f", beautiful=False))`.
  A delay is a whole number of milliseconds, both ways: `graph.setBusyShowDelay(300)`.
- Colours and pens go where C++ takes a `QColor` or `QBrush`: a `QColor` is accepted for a brush.
- PySide's `from __feature__ import snake_case, true_property` is opt-in, as for any PySide6 class. With it,
  `plot.axis_rect().x_axis()` works and `Q_PROPERTY` values read and write as attributes. Without it, the C++ spelling
  is the only one.
- The legend is hidden until you ask for it: `plot.legend().setVisible(True)`. A plottable shows there under its `name`.
- `QCPTheme.light` and `QCPTheme.dark` take the plot in Python: `plot.setTheme(QCPTheme.dark(plot))`.
- A bound method that creates a part returns it as a Python object that stays valid while its plot lives.

## Two programs

Both programs are the Python twin of a C++ target in `examples/user-code`. The C++ program and the twin draw the same
picture; CI compares the two. Each writes its picture with `--png <file>`; a bare `--png` prints `--png needs a file`
to stderr and exits 2.

Two signals on two panels that share the time axis:

```{literalinclude} ../examples/user-code/shared-x/shared_x.py
:language: python
```

A fill between two lines, coloured by which is on top:

```{literalinclude} ../examples/user-code/fill-between/fill_between.py
:language: python
```

## In a notebook

In Jupyter, or in the IPython terminal, two lines open a window:

```python
from NeoQCP import QCustomPlot

plot = QCustomPlot()
plot.show()
```

The window stays live between cells, and the kernel stays free. Here is what happens:

1. The first plot starts IPython's Qt loop, the same one `%gui qt` starts.
2. IPython creates the Qt application. If none exists after that, the plot creates one.

The rules:

- An application you create before the first plot is kept. Importing `NeoQCP` creates nothing.
- In a plain Python script, you still create the application and call `app.exec()`, as in C++.
- If IPython runs another GUI loop (`%gui tk`), you get a `RuntimeWarning`, and the window does not respond until
  `%gui qt`.
- The first plot must be made on the main thread. If a `QCoreApplication` exists instead of a `QApplication`, there is
  no widget to make. Both raise `RuntimeError`.

## Numpy data

`rect.line(keys, values)`, `graph.setData(...)` and `rect.colorMap(x, y, z)` take numpy arrays, lists and objects that
offer the buffer protocol. Only numbers are accepted: strings, bytes, booleans (a `bool` array, or a `True` in a list), dicts, sets, `datetime64` and
complex values raise `TypeError`, a wrong shape raises `ValueError`. The `ids` column of `rect.intervals(...)` is
optional; when given it is read as integers: it stays exact above `2**53`, and an id that is not a whole number or
outside the 64-bit range raises `ValueError`. When omitted, the rows are numbered as in C++.

For `line` and `setData`, a column is read in place when it is a contiguous, native-endian 1-D array of `float64`,
`float32`, `int8` to `int64` or `uint8` to `uint64`. A 2-D `values` array is cut into columns: a Fortran-order
(column-major) array gives contiguous columns that are read in place, a C-order array gives strided columns that are
copied once.

The whole data is read in place only when every column can be, and the keys are finite and sorted. If one column
cannot, or a key is not finite or the keys are not sorted, the graph copies all of it to `float64` once. Lists,
strided arrays, big-endian arrays and other formats are copied the same way.

For `colorMap` and `QCPColorMap.setData`, the `z` grid is read in place when it is a C-order 2-D array of those
types and `x` and `y` are finite and sorted. Otherwise it is copied once (Fortran order, transposed, strided,
big-endian, or an axis that is unsorted or has a non-finite entry).

A view keeps the array alive for as long as the plot's data source needs it, so you may drop your reference.
While the plot shows an `array.array` or a `bytearray`, it cannot grow: `append` raises `BufferError`.

A graph reads your array, not a copy, but it cannot see that you changed values in place. `replot()` draws the line it
has, with the old values. To show the new ones, call `setData` again. Until then a zoom may show some of them: a graph
reads the array when it draws few rows, and a summary of the rows when it draws many (from 100 000 values on, rows ×
columns).

After the first `addData` or `removeData`, the graph has its own copy, with the values your array had then. Later
changes to the array do not show. Through a feed, do not write to the array from that call on: a worker may be copying it.

The keys were checked once, when the graph was made. Break them in place (unsorted, or a `nan`) and what is drawn is
undefined, but the program does not crash. Pass a new array to `setData` instead.

Do not change in place an array you handed to a feed: see [Data from a worker thread](#data-from-a-worker-thread).

### Appending

A graph built from a numpy array shows your array, so it cannot grow. Its first `addData` or `removeData` copies the
rows into the graph's own storage, and the edit applies to the copy. Your array is not changed, and later edits do not
copy again. A call on the graph copies before it returns. Through a feed, a worker makes the copy and the window goes
on ({doc}`limits` has the figures).

`addData(keys, values)` appends a block: numpy arrays or lists, with one column of values per component.
`addData(key, value)` appends one row. A block follows the rules of `setData`: booleans raise `TypeError`, and keys and
values of different lengths raise `ValueError`. A number too large for a double raises `OverflowError` when it is the
one key or the one value of a row, and `TypeError` when it is inside a list.

### Rows of the other plottables

Bars, curves, candles, boxes and polar graphs take one array or list per number of a row. They copy it. The rows are
sorted by key unless you pass `alreadySorted=True`.

```python
bars.setData([1, 2, 3], [4.0, 2.0, 5.0])
bars.addData(4, 1.5)                    # one row
bars.addData([5, 6], [2.0, 3.0])        # a block
bars.removeDataBefore(2)
print([(row.key, row.value) for row in bars.rows()], bars.at(0).value)
```

`setData` and `addData` also take a list of row objects, such as `NeoQCP.QCPFinancialData(key, open, high, low, close)`.
`rows()` returns such a list, and `at(i)` one row. These are copies: to change a row, set the data again.
`boxes.addData(...)` takes the outliers of one box as its last argument.

Rows of `QCPErrorBars` and `QCPHistogram` have no key. Both drop their oldest rows with `removeFirst(count)`.
A histogram takes a 1-D array, or a 2-D one with one column per component, and counts it on a worker.
`dataCommitted` tells you when the bars are there. Then `histogram.histogram()` has their `edges()` and `heights()`.

`rect.hist(samples, bins=30, normalization=QCP.HistogramNormalization.Density)` bins samples and draws the histogram. `range=QCPRange(0, 10)`
sets the range the bins share.

## Data from a worker thread

Only the GUI thread may touch a plot. Call `graph.feed()` on the GUI thread, and give the feed to your worker.
The worker calls `setData`, `addData`, `removeDataBefore`, `removeDataAfter` or `removeData` on it.
Every other plottable has a `feed()` too, with the data calls the plottable itself has: `bars.feed().addData(key, value)`.
{doc}`graphs` explains what a feed call does.

What happens to your data differs from C++:

- `addData` copies its data before it returns. So does `setData`, except on the feed of a graph, a colour map or a 2-D
  histogram: that one reads a numpy array in place when it can, as described in [Numpy data](#numpy-data), and copies
  it otherwise.
- A graph's feed still has `addData`, `removeDataBefore`, `removeDataAfter` and `removeData` after such a `setData`. For a
  call through a feed, a worker copies the rows into the graph's own storage, and the call applies when the copy is
  there. A direct call on the graph copies them itself (see [Appending](#appending)).

This program is a complete worker:

```{literalinclude} ../examples/user-code/streaming/streaming.py
:language: python
```

- **Never write to an array again once you handed it to a feed.** The feed may read it in place, while your worker goes
  on. Writing to it is a data race. Send a new array, or a copy.
- A wrong type raises `TypeError` in the worker, and keys and values of different lengths raise `ValueError` there.
  Data the graph refuses, a non-finite key in `addData` for example, is reported on the GUI thread, later.
- Send rows in batches, and pause between them. The queue has no limit, and a worker that sends without a pause outruns
  the plot. In Python this happens sooner: the plot frees the arrays `setData` viewed, and each one waits for the GIL
  while a busy thread holds it.
- Delete the plot before you wait for a worker that runs `while feed.connected()`.

## Colour maps

`rect.colorMap(x, y, z, gradient=QCPColorGradient.gpViridis)` makes a `QCPColorMap`. `z` has shape
`(len(x), len(y))`, x-major, so `z[i, j]` belongs to `x[i]` and `y[j]`. A flat sequence of `len(x) * len(y)` values
is accepted too.
One more value in `x` or `y` than cells gives the edges of the cells. A `y` of the shape of `z` gives each
column its own rows: `x` must then be sorted.

`rect.contour(x, y, z, levels=[1, 2], labels=True)` draws contour lines alone. `levels` is a list, a count or `True`;
without it there are five. `pen`, `styles`, `labelFormat`, `name`, `keyAxis` and `valueAxis` are its other keywords.

A map can also be filled cell by cell, as in C++:

```python
cmap = plot.addColorMap()
cmap.data().setSize((200, 150))
cmap.data().setRange((QCPRange(-4, 4), QCPRange(-3, 3)))
cmap.data().setCell(QCP.CellIndex(10, 20), 0.5)
```

## Your own items and plottables

Subclass `QCPItem` or `QCPPlottable` and override `draw(self, context)` to draw with the `QCPDrawContext` your C++
override would use. An item can also override `drawLegendIcon(self, context)` and the mouse handlers
(`mousePressEvent`, `mouseMoveEvent`, ...), which receive the event. `plot.add(obj)` adopts an object made in Python
with no plot or parent yet and returns it, so `ball = plot.add(Ball(...))` works; `plot.removeItem(obj)` and
`plot.removePlottable(obj)` hand it back to the plot's deferred delete, after which using the wrapper raises
`RuntimeError`. The same is true when the plot is deleted. `plot.add` puts items in the plot's first axis rect and
plottables on its default axes; to place them elsewhere, use their own setters (`setAxes` and the position
axis-rect setters). `other.add(plot.take(line))` moves a plottable from one plot to another: `plot.take` removes
it and gives it back to Python, or returns `None` when it belongs to another plot.

`line.drawnDataRange()` returns the `QCPDataBox` a plottable drew, or `None`; `item.drawnDataRange()` does the same
for an item.
`line.system()` and `text.position.system()` return the coordinate system the plottable or position maps through,
the same object as `axisRect.system(key, value)` returns, or `None`.

The context passed to `draw()` and the event passed to a mouse handler live only during that call. Keeping one and
using it later raises `RuntimeError`. Keys come from the plot's signals (`plot.keyPress`, `plot.keyRelease`), connected
as in C++, not from an overridden event. An exception raised in `draw()` is reported through `sys.unraisablehook`
when the paint is driven from Python (`replot()`, `toPixmap()`, `savePng()`, a `QTest` click), like any other callback
C++ makes into Python. During a blocking call such as `app.exec()` or `QEventLoop.exec()` Shiboken has no Python
context, so the error goes to `sys.excepthook` (and stderr) instead, and `sys.unraisablehook` does not fire. Either
way the other items and plottables still paint.

`QCPGraphPlottable1D` stores key/value data in the C++ `QCPPlottable1D<QCPGraphData>`. Its constructors take no
arguments or `(keys, values)`: both are 1-D numeric sequences or arrays, one value per key. It has `dataCount()`,
`at(i)` returning a `QCPGraphData`, and the pen, brush and `selection()` of a plottable. Values are 1-D only (one value
per key); unlike `rect.line`, a 2-D `values` array is refused with `ValueError`. Keys and values of different lengths
raise `ValueError`, and strings, bytes, booleans and non-numbers raise `TypeError`, as for `rect.line`.
`QCPGraphPlottable1D` is not an instance of `QCPPlottableInterface1D` in Python, and its data-interface methods
(`dataCount`, `dataMainKey`, ...) are not Python-overridable: Shiboken cannot see a template base.

An item offers its own anchors with `self.createAnchor(name, where)`, where `where` is a function without arguments
that returns a position. Other items hang on `item.anchor(name)`, or on the value `createAnchor()` returned, and follow
it. `examples/user-code/callout/callout.py` does this with a box and its tip. An exception in `where` is reported like
one in `draw()`.

## Your own geometry, axis titles and ticks

Five C++ classes can be subclassed in Python to make your own coordinate geometry, axis titles and ticks. The
methods have the same names and signatures as their C++ counterparts; protected methods are called through
`super()` from the subclass.

- `QCPCustomMapping` maps data points: override `map(self, keys, values, out)` or `map(self, data, out)`, and
  `inverse(self, pixel)`. Define one `map`: either form serves both C++ `map` calls. `mapPoint(self, data)` and
  `equivalentTo(self, other)` may also be overridden. In the batch form, `keys` and `values` are read-only
  `float64` numpy arrays and `out` is a writable `(n, 2)` `float64` array; in the interleaved form, `data` is a
  read-only `(n, 2)` `float64` array and `out` is writable. `out` is filled with NaN before the call and copied
  back into C++ when `map` returns. The arrays are owned copies: an array kept after the call remains safe to
  use, but writes to it after the call are not seen by the plot. `QCPTransform.custom(mapping, revision)` builds
  a transform from a Python mapping, and `QCPTransform(keyAxis, valueAxis)` is the ordinary cartesian frame.
- `QCPCoordinateSystem` gives an axis pair its transform and clip: override `transform`, `clipRect` and
  `capabilities`, and optionally `contains`, `iconTransform`, `keyWindow` and `kind`. A non-rectangular clip
  belongs to the area: a `QCPAxisRect` subclass overrides `clipPath` and `clipsToPath`.
  `QCPAxisRect` subclasses override `createSystem(self, key, value)` to return their system; the returned system
  must belong to this rect and the requested axis pair, otherwise it is refused with `MisuseWarning` and the base
  system is used. The built-in `QCPCartesianSystem` and `QCPPolarSystem` have private C++ constructors; get one with
  `super().createSystem(key, value)`. Add a Python axis rect to a plot with `plot.plotLayout().clear()` and
  `plot.plotLayout().addElement(0, 0, rect)`; the rect keeps no owner link to the plot. A Python system may build
  its mapping once per `revision()` and call `parametersChanged()` after changing one of its own parameters, as
  `ShearSystem` does in `examples/user-code/systems-shear/systems_shear.py`.
- `QCPLabelRenderer` draws an axis title: override `measure(self, font, text)`, `draw(self, painter, rect, font,
  color, text, flags)` and `elide(self, font, text, width)`. The `QPainter` passed to `draw` is valid only during
  that call; using it later raises `RuntimeError`. Install a process default with
  `QCPLabelRenderer.setDefaultRenderer(renderer)` and read it with `QCPLabelRenderer.defaultRenderer()`. If Python
  set the default, plain text is restored before the interpreter finalises. Attach a renderer to one axis with
  `axis.setLabelRenderer(renderer_or_None)` (`None` returns it to the process default) and read the renderer in
  effect with `axis.labelRenderer()`. A renderer stays alive for as long as an axis or the default uses it, so
  `axis.setLabelRenderer(MyRenderer())` needs no other reference. `QCPLabelRenderer.plainRenderer()` draws plain
  text, dollar signs included.
- `QCPAxisTicker` generates axis ticks: override `getTickStep`, `getSubTickCount`, `getTickLabel`,
  `createTickVector`, `createSubTickVector` and `createLabelVector`. `generate` fills out-vectors and is not an
  override point. If a hook raises or returns the wrong type, the error is reported and the axis draws no ticks for
  that frame; the next frame calls the hook again.

The complete mapping, system and axis rect sample is the shear twin in
`examples/user-code/systems-shear/systems_shear.py` (run it with `python systems_shear.py --png shear.png`).

A renderer that paints each axis title as a filled block:

```python
from PySide6.QtCore import QSize
from PySide6.QtWidgets import QApplication
import NeoQCP

class BlockTitle(NeoQCP.QCPLabelRenderer):
    def measure(self, font, text):
        return QSize(120, 24)

    def draw(self, painter, rect, font, color, text, flags):
        painter.fillRect(rect, color)

app = QApplication([])
plot = NeoQCP.QCustomPlot()
plot.axisRect().xAxis().setLabel("title")
plot.axisRect().xAxis().setLabelRenderer(BlockTitle())
plot.show()
```

A fixed-step ticker that labels each tick in kilometres:

```python
from PySide6.QtWidgets import QApplication
import NeoQCP

class KilometreTicker(NeoQCP.QCPAxisTickerFixed):
    def __init__(self):
        super().__init__()
        self.setTickStep(2.0)

    def getTickLabel(self, tick, locale, formatChar, precision):
        return f"{tick:g} km"

app = QApplication([])
plot = NeoQCP.QCustomPlot()
plot.axisRect().xAxis().setRange(0.0, 10.0)
plot.axisRect().xAxis().setTicker(KilometreTicker())
plot.show()
```

Exceptions raised in these overrides are reported through `sys.unraisablehook` rather than raised into the caller,
and C++ receives a safe fallback. A failed mapping leaves `map`'s `out` array NaN, returns NaN `QCP.Data` from
`inverse`, returns NaN pixels from `mapPoint` and false from `equivalentTo`. A failed system returns an invalid
`QCPTransform()` from `transform` or `iconTransform`, an empty `QRect` from `clipRect`, false from `contains`, an
empty `QCPKeyWindow` from `keyWindow`, `QCPTransform.Kind.Custom` from `kind`, and no capabilities. A failed axis
rect `clipPath` returns an empty `QPainterPath`, and a failed `clipsToPath` returns false. A failed renderer draws nothing, measures `QSize(0,0)`
and elides to the input text unchanged. Any failed ticker hook produces no ticks for that frame (empty tick and
label vectors, zero sub-tick count), and the next frame calls the hook again.

Python geometry is for prototyping. When speed matters, write the same class in C++.

## Hit testing

`line.selectTest(pixel, False)` returns `(distance, details)`. The details is a `QCPDataSelection`, an `int` part number,
a `dict` such as a graph point's hit, or `None` on a miss. `plot.plottableAt(pixel)` returns `(plottable, data_index)`,
with `None` and `-1` on a miss.

```python
distance, details = line.selectTest(QPointF(x, y), False)
plottable, point = plot.plottableAt(QPointF(x, y))
plot.plottableClick.connect(lambda plottable, point, event: print(plottable, point.row, point.component))
```

`plot.itemAt(pixel)` returns the item at the pixel, or `None`. A Python `selectTest` override may return a number or a
`(number, details)` pair.

`QCPBars` has no C++ `selectTest` of its own, so C++ hit testing (clicks, `plottableAt`) never calls a Python
subclass's `selectTest` override; calling it from Python works.

## Mistakes

NeoQCP's C++ refuses a wrong call and goes on. In Python the refusal is a `NeoQCP.MisuseWarning`, and the call has no
effect. A script that wants an exception sets a filter:

```python
import warnings
warnings.simplefilter("error", NeoQCP.MisuseWarning)
```

- Under such a filter the call is still refused, and nothing is raised in the caller. The report goes to
  `sys.unraisablehook`, so a `try/except MisuseWarning` around the call never runs. To collect the reports, install
  a hook:

  ```python
  reports = []
  sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
  ```

  Under pytest, the report comes as a `PytestUnraisableExceptionWarning`.
  When the mistake happens where there is no Python frame to raise into (a call from C++ with no Python code
  running), the report takes the same way and the program goes on. A report delivered while another Python error is
  pending is not lost: the pending error is restored after the report is delivered.
- Calls from a thread other than the GUI thread are refused as misuse for `replot`, the shortcuts, `QCPGraph`'s
  `setData` and `addData`, `QCPColorMap.setData` and `rect.colorMap()`. A colour map's
  `data().setCell` is not guarded.
  To send data from a thread to a plottable, use its `feed()`. For everything else, use a Qt signal to hand the work to
  the GUI thread.
  Every other NeoQCP call must come from the GUI thread too, as with any Qt widget; nothing checks it.
- A part that was removed, or whose plot was deleted, raises `RuntimeError` when you use it. Hold the plot, not only
  its parts, when you need them later.
- A wrong argument type raises `TypeError`, a wrong value `ValueError`, as in any Python library.
- The properties that hand over a part are read-only: assigning `plot.theme`, `plot.selectionRect` or `bars.barsGroup`
  raises `AttributeError`. Use `setTheme()`, `setSelectionRect()` and `setBarsGroup()`.
- `setTitle(text, style=...)` with a style that is neither a `QCPTextStyle` nor `None` raises `TypeError` naming the
  parameter; `None`, or an omitted style, keeps the stored style.
- `axis.setTicker(None)` raises `TypeError`; the ticker the axis showed stays.
- An item's position arguments are checked before its other arguments, so a bad position is reported first.
- An input event (mouse, wheel, key) given to a slot or to an override lives only while it is delivered. One that
  is kept and used later raises `RuntimeError`.
- `connectNotify` cannot be overridden from Python on `QCustomPlot`, `QCPSelectionRect` and `QCPTextElement`: a
  `connectNotify` defined in a Python subclass is never called. The plot needs its own to know which slots may keep
  an input event.
- A selection rect, a theme or a bars group made with a plot (`QCPSelectionRect(plot)`) belongs to that plot, as
  in C++: it stays when the Python name is dropped. Made with no plot, it stays Python's, and the plot refuses such
  a selection rect. A theme or a bars group made with no plot is kept alive by the plot or bars it is installed on,
  until a different one or `None` is set.
- A selection decorator is installed with `plottable.setSelectionDecorator(decorator_or_None)`: the plottable owns it
  from then on, and the Python wrapper of the decorator it replaces raises `RuntimeError` afterwards. A decorator that
  is already on a plottable is refused with `ValueError`. `QCPSelectionDecorator` is bound without its drawing
  function. Calling Qt's `QObject.setProperty(obj, ...)` unbound, or
  `QMetaProperty.write()`, bypasses the bindings: for `selectionDecorator` that can delete the decorator twice, so use
  `setSelectionDecorator()` or `plottable.setProperty(...)`.
- A link function (the callables given to `linkTo`) must not delete its axis or the source with `shiboken6.delete`.
  The code that called it may still use them. Use `removeAxis()`: it frees the axis later. When the link ends —
  `unlink()` or the follower dying — the plot drops the callables.

## Not yet in Python

The `QVariant*` out-argument of `layerableAt` and the members that take a painter or a raw buffer are not bound either.

`QCPItem` and `QCPPlottable` subclasses can override their drawing and mouse handlers; see "Your own items and
plottables" above.
