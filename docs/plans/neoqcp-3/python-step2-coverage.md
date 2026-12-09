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

## Signature residue (task 13a carry, item 2)

`inspect.signature` sweep over every bound class prints 76 UNRECOGNIZED lines. The strict xfail
`test_import.py::test_every_signature_resolves_without_warnings` stays as it is. Names left:

- C++ default expressions printed bare (fix by `replace-default-expression` in the typesystem):
  `QPen(Qt.NoPen)`, `QBrush(Qt.NoBrush)`, `QCPScale.kDefaultBase`, `QCPScale.kDefaultLinearScale`,
  `QCPScale.kDefaultThreshold`, `QCP.capRectangular | QCP.capStraightKey`, `QCP.capRectangular | QCP.capStraightKey | QCP.capColourScale`, `QCP.PixelLength`.
- Value and part types printed bare: `QCPRange`, `QCPScale`, `QCPColorGradient`, `QCPScatterStyle`,
  `QCPLineEnding`, `QCPTextStyle`, `QCPConnector`, `QCPLayer`, `QCPGraph`, `QCPColorScale`, `QCPAxis`,
  `QCPTheme`, `QCPSelectionRect`, `QCPDataSelection`, `double*`.
- Handle and ops types: `QCPHandle`, `QCPHandle[NeoQCPBindings.QCPAxis]`, `QCPAxisOps<QCPAxis>`,
  `typing.List[QCPAxisOps<QCPAxis>]`.
- `QVariant*` in about 12 classes: origin not traced yet.

## Binding bugs found by the ports (status after 13d)

1. FIXED in 13d: a `pen` argument typed `Qt.PenStyle` raised ValueError (row 26).
2. FIXED in 13d: `setValueAxis` and `setKeyAxis` accept only a `QCPHandle`, not a `QCPAxis` (row 16).
3. FIXED in 13e-2 fix round 1: `setInterpolate` is on the classic `QCPColorMap`, now bound (`addColorMap()`, `QCPColorMapData` through `data()`). The ports use it (rows 17, 24, 25, 29).
4. FIXED in 13c: `QCPLegend` lacked layerable members because its base `QCPLayoutGrid` was unbound (rows 15, 21).
5. FIXED in 13d: `colorMap()` could not take a `QCPColorGradient` object (row 5).
6. FIXED in 13c fix round 1: `setTitle(text, style=...)` takes the keyword (the style has a default); the positional form works too.
7. By design: there is no `plot.layoutGrid()` creator. C++ has none either (only `createAxisRect` and `setAxisRectGrid`). The ports build `QCPLayoutGrid()` directly.
