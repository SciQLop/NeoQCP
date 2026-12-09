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
(base db50ff9d). After it, 68 lines remain. `test_import.py::test_every_signature_resolves_without_warnings`
is no longer xfail: it fails on any name outside the allow-list `UNRESOLVED_LEFTOVERS` in that file.

Fixed in 13f (105 to 68 lines):

- `QVariant*` (20 to 0): the out-argument of `selectTest` (13 classes) and `layerableAt` is removed with
  `<remove-argument/>`, so the 2-argument call still works. `test_part_returns.py` no longer treats them as unreadable.
- Painter and raw-buffer members (`QCPPainter*` 10 lines, `double*`/`unsigned char*`/`unsigned int*`): removed,
  as the opaque-type rule already does for the rest.
- `QBrush(Qt.NoBrush)` to `QBrush()`: the same brush, since `QBrush()` has style `Qt::NoBrush`.
- `QCPScale.kDefaultBase/Threshold/LinearScale`: replaced by the literal values 10.0, 2.0, 1.0.

Named leftovers (the allow-list, each with its reason):

- Handle and ops types (`QCPAxisOps<QCPAxis>`, `typing.List[QCPAxisOps<QCPAxis>]`, `QCPHandle`,
  `QCPHandle[NeoQCPBindings.QCPAxis]`, 32 lines): the handle and ops types have no Python name the parser can resolve.
- Q_PROPERTY keyword arguments of constructors (`QCPRange`, `QCPScale`, `QCPScatterStyle`, `QCPLineEnding`,
  `QCPLayer`, `QCPColorGradient`, `QCPTheme`, `QCPTextStyle`, `QCPSelectionRect`, `QCPPlottable`, `QCPGraph`,
  `QCPDataSelection`, `QCPConnector`, `QCPColorScale`, `QCPBarsGroup`, `QCPAxisRect`, `QCPAxis`,
  `QCP.PixelLength`, about 30 lines): shiboken prints the property's C++ type name bare, so the parser cannot
  resolve it. The name comes from the Q_PROPERTY declaration, which a typesystem entry does not rename (my reading;
  not verified against a shiboken patch).
- Default expressions the C++ default is an OR of flags (`QCP.capRectangular | ...`, 3 lines) or
  `QCP.MarginSides(...)` (1 line), and `QPen(Qt::NoPen)` (1 line). `replace-default-expression` text is
  compiled into the generated C++ call as well as the signature. A spelling that is valid C++ and parses as Python
  does not exist for these: `Qt::NoPen` has `::`, and `Qt.NoPen` is not valid C++. Keeping the C++ default is required.

## Binding bugs found by the ports (status after 13d)

1. FIXED in 13d: a `pen` argument typed `Qt.PenStyle` raised ValueError (row 26).
2. FIXED in 13d: `setValueAxis` and `setKeyAxis` accept only a `QCPHandle`, not a `QCPAxis` (row 16).
3. FIXED in 13e-2 fix round 1: `setInterpolate` is on the classic `QCPColorMap`, now bound (`addColorMap()`, `QCPColorMapData` through `data()`). The ports use it (rows 17, 24, 25, 29).
4. FIXED in 13c: `QCPLegend` lacked layerable members because its base `QCPLayoutGrid` was unbound (rows 15, 21).
5. FIXED in 13d: `colorMap()` could not take a `QCPColorGradient` object (row 5).
6. FIXED in 13c fix round 1: `setTitle(text, style=...)` takes the keyword (the style has a default); the positional form works too.
7. By design: there is no `plot.layoutGrid()` creator. C++ has none either (only `createAxisRect` and `setAxisRectGrid`). The ports build `QCPLayoutGrid()` directly.
