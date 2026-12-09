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
- Options structs become keywords. `setAxisRectGrid(2, 1, { .shareX = true })` in C++ is
  `plot.setAxisRectGrid(2, 1, shareX=True)`, and `rect.line(x, y, pen=pen, name="signal")` takes the options of
  `QCPLineOptions` the same way.
- Colours and pens go where C++ takes a `QColor` or `QBrush`: a `QColor` is accepted for a brush.
- PySide's `from __feature__ import snake_case, true_property` is opt-in, as for any PySide6 class. With it,
  `plot.axis_rect().x_axis()` works and `Q_PROPERTY` values read and write as attributes. Without it, the C++ spelling
  is the only one.
- `QCPTheme.light` and `QCPTheme.dark` take the plot in Python: `plot.setTheme(QCPTheme.dark(plot))`.
- A bound method that creates a part returns it as a Python object that stays valid while its plot lives.

## Two programs

Both programs are the Python twin of a C++ target in `examples/user-code`. The C++ program and the twin draw the same
picture; CI compares the two.

Two signals on two panels that share the time axis:

```{literalinclude} ../examples/user-code/shared-x/shared_x.py
:language: python
```

A fill between two lines, coloured by which is on top:

```{literalinclude} ../examples/user-code/fill-between/fill_between.py
:language: python
```

## Numpy data

`rect.line(keys, values)`, `graph.setData(...)` and `rect.colorMap(x, y, z)` take numpy arrays, lists and objects that
offer the buffer protocol. Only numbers are accepted: strings, bytes, booleans, `datetime64` and complex values raise
`TypeError`, a wrong shape raises `ValueError`.

- A C-contiguous, native-endian 1-D array of `float64`, `float32`, `int8` to `int64` or `uint8` to `uint64` is read in
  place, and so is a 2-D grid of those types. The graph keeps the array alive for as long as the plot's data source
  needs it, so you may drop your reference.
- Anything else is converted to `float64` once: lists, strided arrays, big-endian arrays, other formats, and 2-D
  grids that are not C order.

### Appending

A graph built from a numpy array shows your array, so it cannot grow. Its first `addData` or `removeData` copies the
rows into the graph's own storage, and the edit applies to the copy. Your array is not changed, and later edits do not
copy again.

## Colour maps

`rect.colorMap(x, y, z, gradient=QCPColorGradient.gpViridis)` makes a `QCPColorMap2`. `z` has shape
`(len(x), len(y))`, x-major, so `z[i, j]` belongs to `x[i]` and `y[j]`. A flat sequence of `len(x) * len(y)` values
is accepted too.

The classic colour map works as in C++, with the cells set one by one:

```python
cmap = plot.addColorMap()
cmap.data().setSize(200, 150)
cmap.data().setRange(QCPRange(-4, 4), QCPRange(-3, 3))
cmap.data().setCell(10, 20, 0.5)
```

## Mistakes

NeoQCP's C++ refuses a wrong call and goes on. In Python the refusal is a `NeoQCP.MisuseWarning`, and the call has no
effect. A script that wants an exception sets a filter:

```python
import warnings
warnings.simplefilter("error", NeoQCP.MisuseWarning)
```

- Under `-W error` or such a filter, the error is raised in the caller. When the mistake happens where there is no
  Python frame to raise into (a call from C++ with no Python code running), it goes to `sys.unraisablehook`
  instead, and the program goes on.
- Calls from a thread other than the GUI thread are refused as misuse for `replot`, the shortcuts and `QCPGraph`'s
  `setData` and `addData`.
  Use a Qt signal to hand the work to the GUI thread.
- A part that was removed, or whose plot was deleted, raises `RuntimeError` when you use it. Hold the plot, not only
  its parts, when you need them later.
- A wrong argument type raises `TypeError`, a wrong value `ValueError`, as in any Python library.

## Not yet in Python

Subclassing `QCPItem` or a plottable to override `draw()` needs Python overrides of C++ virtuals. They arrive in a
later step, so the `callout`, `peak-fit`, `lollipop`, `brick-breaker` and `asteroids` programs have no Python twin yet.
