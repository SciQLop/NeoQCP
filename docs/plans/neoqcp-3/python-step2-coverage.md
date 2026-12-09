# Python step 2: coverage of the 30 user-test programs

Source: `NeoQCP-usertest/work/*.cpp`, minus `r3_*` and `scratch_*` (30 programs). The Python ports live
outside the repo (not committed). Each port runs on the `build-py` tree with `savePng` to a file.

Status after Task 13d (axes, tickers, pens, colour gradients, error bars, bar groups, `linkTo`; binding tree `build-py`):

- Running: 22 of 30 (was 11 at Task 13c): rows 3, 5, 6, 8, 9, 10, 13, 14, 15, 16, 17, 18, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29.
- Failing: 7 of 30. Each row names the first missing binding.
- Not ported: 1 of 30 (needs a Python `draw()` override: step 4).

Task 13c: running 11 of 30, failing 18 of 30. Task 13b, first pass (commit 3e831ff5): running 8 of 30, failing 21 of 30.
Rows 17, 24, 25 and 29 use the classic `QCPColorMap` (`addColorMap()` and `data()`, 13e-2 fix round 2), so `setInterpolate` is back and they match the C++ programs.

Two running ports simplify the C++ program: `violinplot` (own KDE outline, not the gallery's helper
items) and `peak_picker` (no click handling). Random data comes from numpy, not the C++ `mt19937`
seeds, so pictures are not compared.

| # | Program | Status | First missing binding |
|---|---------|--------|-----------------------|
| 1 | boxplot_demo | runs | `statisticalBox()` bound with explicit quartiles (13e); whisker length and outlier style still unbound |
| 2 | broken_axis | RUNS | `addLine()` / `addRect()`, `setAxisRect` and `setType(QCPItemPosition.PositionType)` (13e); the port passes the enum |
| 3 | categorical_variables | runs | binds `QCPAxisTickerText`, `QCPBarsGroup` creator and brush colours (13d) |
| 4 | colorbar_placement | RUNS | builds `QCPColorScale(plot)` into a sub-grid, as the C++ program does (`make_unique<QCPColorScale>`): `QCustomPlot.colorScale(row, column)` only fills a cell of the plot layout itself, so it does not apply here. Not a workaround |
| 5 | colormap_normalizations | runs | `colorMap()` takes a `QCPColorGradient` object (13d) |
| 6 | connectionstyle_demo | RUNS | |
| 7 | contour_label_demo | RUNS | `colorMap(..., colorBar=False)` and the `QCPColorMap2` contour setters, as in C++ (`add<QCPColorMap2>()` with no colour scale) |
| 8 | date_ticks | runs | `QCPAxisTickerDateTime` bound (13d) |
| 9 | errorbar_features | runs | `QCPErrorBars` bound: attach and numpy setData (13d) |
| 10 | fill_between_demo | RUNS | |
| 11 | gridspec_multicolumn | RUNS | `addText()` and the `PositionType` enum (13e) |
| 12 | hexbin_demo | runs | `QCPAxisRect.histogram2D()` bound (13e) |
| 13 | legend_toggle | RUNS | 13c: legend rows and `legendClick` bound. The port used `QCustomPlot.iSelectLegend`; it is `QCP.iSelectLegend` |
| 14 | live_update | RUNS | |
| 15 | mathtext_demo | RUNS | 13c: legend members (layout base bound); `QCPTextStyle` takes `font` and `mathText`. The port passes the title style positionally (keyword form refused, see bugs) |
| 16 | multiple_yaxis_with_spines | runs | `setValueAxis` / `setKeyAxis` take a `QCPAxis` (13d) |
| 17 | pcolormesh_grids | runs | `QCPAxisRect.addColorMap()` (the C++ `add<QCPColorMap>()`), `data().setSize/setRange/setCell` and `setInterpolate`, as the C++ program (interpolate off on the flat panels, on for gouraud) |
| 18 | peak_picker | RUNS | |
| 19 | polar_bar | RUNS | `QCustomPlot.polarArea(row, column)` (13e-2), the C++ `add<QCPPolarArea>(0, 0)`, and its polar graph |
| 20 | quiver_demo | RUNS | |
| 21 | scatter_with_legend | RUNS | 13c: `QCPLegend.addItem(plottable)` and `clearItems()` |
| 22 | secondary_axis | runs | `QCPAxis.linkTo(axis, forward, inverse)` with callables (13d) |
| 23 | shared_axis_demo | RUNS | |
| 24 | specgram_demo | runs | `addColorMap()` + `data().setCell` + `setInterpolate(False)`, as in the C++ program (as row 17) |
| 25 | spectrogram_wheel | runs | `addColorMap()` + `data().setCell` + `setInterpolate(False)`, as in the C++ program (as row 17) |
| 26 | stackplot_demo | runs | `pen=Qt.NoPen` and brushes accepted (13d) |
| 27 | symlog_demo | RUNS | |
| 28 | violinplot | RUNS | simplified port (see above) |
| 29 | zoom_inset_axes | runs | `addColorMap()` + `data().setCell` + `setInterpolate(False)` and `setColorScale(None)` (no colour bar), as in the C++ program (as row 17) |
| 30 | draggable_cursor | not ported | needs a Python `QCPItem` subclass with a `draw()` override and synthetic mouse events: step 4 |

## Signature residue (task 13a carry, item 2; batch 13f)

The `inspect.signature` sweep over every bound class printed 105 UNRECOGNIZED lines before batch 13f
(base db50ff9d). After fix round 1 it prints 48. `test_import.py::test_every_signature_resolves_without_warnings`
is no longer xfail. It counts every UNRECOGNIZED line (a canary: a regex that stops matching fails it) and
requires the set of names to equal `UNRESOLVED_LEFTOVERS` exactly, so a stale name fails too.

Fixed (105 to 48):

- `QVariant*` (20 to 0): the out-argument of `selectTest` (13 classes) and `layerableAt` is removed with
  `<remove-argument/>`, so the 2-argument call still works.
- Painter and raw-buffer members (`QCPPainter*` 10 lines, `colorize` buffers): removed, as the opaque-type rule
  already does for the rest. The members were protected, or took buffers Python cannot supply.
- `QCPAxisOps<QCPAxis>` (20 lines): `target-lang-name="NeoQCPBindings.QCPAxis"` on its primitive-type. The ops
  part is converted to the QCPAxis object itself (`neoqcpHandlePartToPython`, glue.h), so the signature now
  names the class the user gets.
- `QBrush(Qt.NoBrush)` to `QBrush()` (same brush, default style is NoBrush); `QCPScale.kDefault*` to the literal
  values 10.0, 2.0, 1.0 (valid C++, equal to scale.h).

Named leftovers, each with what was tried:

- `QCPHandle` and `QCPHandle[NeoQCPBindings.QCPAxis]` (12 lines, the `QList<QCPHandle<QCPAxis>>` arguments of
  setRangeDragAxes, setRangeZoomAxes, zoom and refuseRangeAxes). Tried: `replace-type` to
  `typing.List[NeoQCPBindings.QCPAxis]`. Shiboken rejects it: "Unable to build meta type for
  typing.List[NeoQCPBindings.QCPAxis]". The bare `QCPHandle` is the parser splitting the bracketed
  name inside `QList[...]`. Not tried: a conversion rule on the smart-pointer type. Printed names come from the
  C++ type, not the conversion, so I expect no change (unverified).
- Q_PROPERTY types of constructor keyword arguments (`QCPRange`, `QCPScale`, `QCPScatterStyle`,
  `QCPLineEnding`, `QCPLayer`, `QCPColorGradient`, `QCPTheme`, `QCPTextStyle`, `QCPSelectionRect`,
  `QCPPlottable`, `QCPGraph`, `QCPDataSelection`, `QCPConnector`, `QCPColorScale`, `QCPBarsGroup`,
  `QCPAxisRect`, `QCPAxis`, `QCP.PixelLength`; 30 lines). Verified: `QCPItemSpan.__init__` lists `range:QCPRange`
  as a keyword, and its header declares `Q_PROPERTY(QCPRange range ...)` (src/items/item-span.h:23). The
  keyword comes from the property, and its type text is the bare C++ name. `QCP.PixelLength` is the same
  case: `Q_PROPERTY(QCP::PixelLength shrink ...)` in src/items/item-annotation.h:42. Not tried: a typesystem
  `<property>` entry (untested), or a change to the Q_PROPERTY declaration (a C++ change, not allowed).
- Default expressions with `|` (`QCP.capRectangular | QCP.capStraightKey [| QCP.capColourScale]`, 3 lines,
  and `QCP.MarginSides(QCP.msLeft|QCP.msRight)`, 1 line). Tried: `replace-default-expression` with the C++
  spelling `QCP::capRectangular|QCP::capStraightKey` (valid C++, same value). The docstring printed
  `QCP.capRectangular|QCP.capStraightKey` and still did not resolve, so the parser cannot evaluate `|`, with or
  without spaces. Reverted, so the C++ defaults are back.
- `QPen(Qt.NoPen)` (1 line). Tried: `replace-default-expression` only. Python-evaluable and valid C++ at
  once is not available for a `QPen` value. A None-able argument with NoPen as the default would avoid the
  issue (the pen keywords in glue use that pattern). Not applied: it changes the signature shape, not just the
  spelling.

## Binding bugs found by the ports (status after 13d)

1. FIXED in 13d: a `pen` argument typed `Qt.PenStyle` raised ValueError (row 26).
2. FIXED in 13d: `setValueAxis` and `setKeyAxis` accept only a `QCPHandle`, not a `QCPAxis` (row 16).
3. FIXED in 13e-2 fix round 1: `setInterpolate` is on the classic `QCPColorMap`, now bound (`addColorMap()`, `QCPColorMapData` through `data()`). The ports use it (rows 17, 24, 25, 29).
4. FIXED in 13c: `QCPLegend` lacked layerable members because its base `QCPLayoutGrid` was unbound (rows 15, 21).
5. FIXED in 13d: `colorMap()` could not take a `QCPColorGradient` object (row 5).
6. FIXED in 13c fix round 1: `setTitle(text, style=...)` takes the keyword (the style has a default); the positional form works too.
7. By design: there is no `plot.layoutGrid()` creator. C++ has none either (only `createAxisRect` and `setAxisRectGrid`). The ports build `QCPLayoutGrid()` directly.

## Names that C++ does not have

The Python bindings keep the C++ names. These few are Python spellings of a C++ generic or conversion, because
Python has no templates or implicit conversions. Each wraps exactly one C++ spelling:

| Python | C++ it stands for |
|--------|-------------------|
| `rect.statisticalBox()` | `rect->add<QCPStatisticalBox>()` |
| `rect.histogram2D(x, y, keyBins, valueBins)` | `rect->add<QCPHistogram2D>()`, then `setBins()` and `setData()` |
| `area.polarGraph(keys, values)` | `area->add<QCPPolarGraph>(keys, values)` |
| `QCPErrorBars.attachTo(plottable, errorType)` | `rect->add<QCPErrorBars>()`, then `setDataPlottable()` and `setErrorType()` |
| `position.asAnchor()` | the implicit conversion `QCPItemPositionOps` to `QCPItemAnchorOps` |

`QCPAxisTickerText.fromTicks` had no C++ counterpart and is gone: build the ticker and call `addTicks(positions, labels)`.

## Gaps that are not bound

- `QCustomPlot::take<T>()` and `add(std::unique_ptr<T>)`: handing the ownership of a part to Python and back is not
  designed yet. A graph cannot move between plots (`test_moving_a_graph_between_plots_is_quiet`, strict xfail).
