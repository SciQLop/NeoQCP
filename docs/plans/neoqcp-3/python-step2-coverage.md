# Python step 2: coverage of the 30 user-test programs

Source: `NeoQCP-usertest/work/*.cpp`, minus `r3_*` and `scratch_*` (30 programs). The Python ports live
outside the repo (not committed). Each port runs on the `build-py` tree with `savePng` to a file.

Status at Task 13b, first pass (binding tree `build-py`, commit 3e831ff5):

- Running: 8 of 30 (ports run and save a picture, exit 0).
- Failing: 21 of 30. Each row names the first missing binding.
- Not ported: 1 of 30 (needs a Python `draw()` override: step 4).

Two running ports simplify the C++ program: `violinplot` (own KDE outline, not the gallery's helper
items) and `peak_picker` (no click handling). Random data comes from numpy, not the C++ `mt19937`
seeds, so pictures are not compared.

| # | Program | Status | First missing binding |
|---|---------|--------|-----------------------|
| 1 | boxplot_demo | fails | `QCPAxisRect.statisticalBox()`: no box from explicit quartiles; `boxplot()` only takes raw samples (no whisker length, no outlier style) |
| 2 | broken_axis | fails | no plot-level item creators (`QCustomPlot` line / rect items); `QCPItemPosition` setters only reachable through items |
| 3 | categorical_variables | fails | `QCPAxisTickerText` not exported (ticker classes unbound); `QCPBarsGroup` creator missing |
| 4 | colorbar_placement | fails | layout API: `QCustomPlot.plotLayout()`, `QCPLayoutGrid` unbound |
| 5 | colormap_normalizations | fails | `QCPAxisRect.colorMap()` takes a preset only; no `QCPColorGradient` argument (custom colour stops) |
| 6 | connectionstyle_demo | RUNS | |
| 7 | contour_label_demo | fails | `QCPAxisRect.contourMap()` creator missing |
| 8 | date_ticks | fails | `QCPAxisTickerDateTime` not exported |
| 9 | errorbar_features | fails | `QCPErrorBars` not exported (no errorbar attach) |
| 10 | fill_between_demo | RUNS | |
| 11 | gridspec_multicolumn | fails | layout API (`plotLayout()`, `QCPLayoutGrid`) |
| 12 | hexbin_demo | fails | `QCPAxisRect.histogram2D()` creator missing (`QCPHistogram2D`) |
| 13 | legend_toggle | fails | `QCPLegendItem` / `QCPPlottableLegendItem` not exported |
| 14 | live_update | RUNS | |
| 15 | mathtext_demo | fails | `QCPLegend.setVisible`: `QCPLegend` derives from unbound `QCPLayoutGrid`, so layerable members are missing |
| 16 | multiple_yaxis_with_spines | fails | `QCPPlottable.setValueAxis(QCPAxis)`: accepts only a `QCPHandle` (TypeError) |
| 17 | pcolormesh_grids | fails | `colorMap()` returns `QCPColorMap2`, which has no `setInterpolate` (`QCPColorMap` unbound) |
| 18 | peak_picker | RUNS | |
| 19 | polar_bar | fails | polar: `QCustomPlot.polarArea()` creator (polar classes unbound); layout API |
| 20 | quiver_demo | RUNS | |
| 21 | scatter_with_legend | fails | `QCPLegend.setVisible` (as row 15); `QCPLegend.addItem(graph)` |
| 22 | secondary_axis | fails | `QCPAxis.linkTo(axis, to, from)` (callables) not bound |
| 23 | shared_axis_demo | RUNS | |
| 24 | specgram_demo | fails | `QCPColorMap2.setInterpolate` (as row 17) |
| 25 | spectrogram_wheel | fails | `QCPColorMap2.setInterpolate` (as row 17) |
| 26 | stackplot_demo | fails | `QCPAxisRect.line(pen=Qt.NoPen)` rejected (advertised `Qt.PenStyle`, raises ValueError); layout API for the legend inset |
| 27 | symlog_demo | RUNS | |
| 28 | violinplot | RUNS | simplified port (see above) |
| 29 | zoom_inset_axes | fails | `QCPColorMap2.setInterpolate` (as row 17) |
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

## Binding bugs found by the ports (not yet fixed)

1. A `pen` argument typed `Qt.PenStyle` is advertised in the signature but raises ValueError (row 26).
2. `setValueAxis` and `setKeyAxis` accept only a `QCPHandle`, not a `QCPAxis` (row 16).
3. `colorMap()` returns `QCPColorMap2`, which lacks `setInterpolate`; the C++ `QCPColorMap` is unbound (rows 17, 24, 25, 29).
4. `QCPLegend` lacks layerable members because its base `QCPLayoutGrid` is unbound (rows 15, 21).
5. `colorMap()` cannot take a `QCPColorGradient` object (row 5).
