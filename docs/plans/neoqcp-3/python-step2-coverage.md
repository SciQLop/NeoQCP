# Python step 2: coverage of the 30 user-test programs

Source: `NeoQCP-usertest/work/*.cpp`, minus `r3_*` and `scratch_*` (30 programs). The Python ports live
outside the repo (not committed). Each port runs on the `build-py` tree with `savePng` to a file.

Status after the minors pass (binding tree `build-py`):

- Running: 30 of 30: rows 1-30.
- Failing: 0 of 30.
- Not ported: 0 of 30.

Task 13c: running 11 of 30, failing 18 of 30. Task 13b, first pass (commit 3e831ff5): running 8 of 30, failing 21 of 30.
Rows 17, 24, 25 and 29 use the classic `QCPColorMap` (`addColorMap()` and `data()`, 13e-2 fix round 2), so `setInterpolate` is back and they match the C++ programs.

Two running ports simplify the C++ program: `violinplot` (own KDE outline, not the gallery's helper
items) and `peak_picker` (no click handling). `draggable_cursor` draws its bar with the
`QCPDrawContext.rect` bound in step 4 instead of step 3's `setPart`/`line`, and reads the curves with
numpy instead of `QCPDataLocator` (not bound). Random data comes from numpy, not the C++ `mt19937`
seeds, so pictures are not compared.

| # | Program | Status | First missing binding |
|---|---------|--------|-----------------------|
| 1 | boxplot_demo | runs | `statisticalBox()` bound with explicit quartiles (13e); whisker width, whisker pen and outlier style are its public setters |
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
| 30 | draggable_cursor | runs | Python `QCPItem` draw/mouse overrides and `QCustomPlot.add` (step 4); synthetic `QTest` drag keeps the x range at 0..10 and moves the cursor to x ≈ 3.99 |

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

Signature residue after the minors pass: none. The count of the real output before it was 48 lines, not 47:
12 (axis lists) + 31 (property keywords) + 4 (flag-OR defaults) + 1 (pen default). Each group, and what fixed it:

- `QCPHandle` and `QCPHandle[NeoQCPBindings.QCPAxis]` (12 lines, the `QList<QCPHandle<QCPAxis>>` arguments of
  setRangeDragAxes, setRangeZoomAxes, zoom and refuseRangeAxes). `replace-type` is refused by shiboken
  ("Unable to build meta type"), and a conversion rule does not change the printed name. Fixed by replacing the
  list overloads with add-functions that take the sequence as an object (`axisHandlesOf`, glue.h), so the
  signature says `PyObject`. The C++ API is unchanged. The C++ list was already accepted as a Python sequence by
  shiboken's own conversion, so behaviour did not change: a non-axis is a TypeError, a deleted axis is refused
  by the C++ call with a MisuseWarning (tests: test_axis_lists.py). `refuseRangeAxes` (protected static) is removed.
- Q_PROPERTY types of constructor keyword arguments (`QCPRange`, `QCPScale`, `QCPScatterStyle`,
  `QCPLineEnding`, `QCPLayer`, `QCPColorGradient`, `QCPTheme`, `QCPTextStyle`, `QCPSelectionRect`,
  `QCPPlottable`, `QCPGraph`, `QCPDataSelection`, `QCPConnector`, `QCPColorScale`, `QCPBarsGroup`,
  `QCPAxisRect`, `QCPAxis`, `QCP.PixelLength`; 31 lines). The keyword comes from the property
  (`Q_PROPERTY(QCPRange range ...)`, src/items/item-span.h:23) and shiboken prints its C++ type bare.
  `QCP.PixelLength` is the same case (`Q_PROPERTY(QCP::PixelLength shrink ...)`, src/items/item-annotation.h:42),
  dotted. Root cause: the PySide signature parser resolves a type text by `eval` in the namespace of
  `shibokensupport/signature/mapping.py`. That namespace holds the module objects (so `NeoQCPBindings.QCPAxis`
  resolves) and the bare names that PySide's own `init_PySide6_*` functions register, nothing of a third-party
  module. Fixed by registering the bare names in `shibokensupport.signature.mapping.type_map`, which the parser
  checks first, at the end of the package import (`_register_signature_types`, python/NeoQCP/__init__.py).
  QCPDataSelection has no Python class (opaque primitive): it maps to `object`. A missing hook is one
  RuntimeWarning naming it; a bare name another extension already registered is left alone and named in a warning.
  Ruling: adopted. It works from a fresh interpreter before any signature access (test_import.py runs one). It
  touches a private PySide module (pinned 6.12.0): the registration is skipped if the module or table moves, and
  `test_property_types_are_registered_with_pyside_signature_parser` and the leftovers check fail loudly then.
  Not run on a debug build of PySide: only the release wheel is available on the build machine.
- Default expressions with `|`. The three constructors of QCPPlottable, QCPLine and QCPColorMapped took
  `required` (the capability set a subclass declares), default `QCP::capRectangular | QCP::capStraightKey ...`.
  The argument stays, typed as an object: `None` (the default) or nothing means the C++ default, a
  `QCP.Capability` or an OR of them is passed on, anything else is a TypeError (`capabilitiesArgument`,
  glue-buffers.h, through a conversion rule). Python subclasses can still pass `required`
  (test_subclass_capabilities.py).
  `QCPAlignmentGroup.create` has two overloads (members, and members with sides) instead of a default of
  `QCP::MarginSides(QCP::msLeft | QCP::msRight)`.
- `QPen(Qt.NoPen)`, the `QCPTextStyle` constructor default. The `pen` argument is an object now, `None` (the
  default) keeps no pen, any pen, `Qt.PenStyle` or colour sets it, as the pen keywords elsewhere do. The copy
  constructor is typed `QCPTextStyle`, so it is not shadowed by the object `pen`. This accepts what the old
  object-typed copy accepted (only a `QCPTextStyle` converts); `copyValueFromPython` has other users, so it stays.
- Defaults pinned: `QCPScale.log/symlog` literals (10.0, 2.0, 1.0) are `static_assert`ed against
  `QCPScale::kDefault*` in glue.h, and a test checks the factories' defaults.

## Enum binding (task 11 fix round 1, d1333f90)

The 23 NeoQCP nested enums are now bound (triage T7.3). No row of the port table above names a method they
gate — none of the 30 ports used one — so this note is the only change here: the methods that take or return
them now exist in Python (`replot(priority)`, `addLayer`/`moveLayer` with `insertMode`, the tickers'
strategies, the polar label modes, the width types, `stickyValues(side)`, ...), covered by
`pt/test_enum_coverage.py` (69 tests, red before the binding).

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

## Round 2: ticker, label renderer, selection decorator, system

- `QCPAxisBase.ticker()` is bound: a ticker set from Python comes back as the same object; the default ticker comes
  back as a wrapper that holds its own shared pointer, so it outlives the axis, its plot and a later `setTicker`.
- `QCPLabelRenderer` is bound (read, `measure`, `elide`, the `measureWith`/`measureRectWith`/`elideWith` statics;
  `QCPAxis.labelRenderer()` and `setLabelRenderer(renderer_or_None)`, which keeps the renderer alive with the axis).
  Left out: the draw functions (they take a painter) and the process-wide `setDefaultRenderer`.
- `QCPSelectionDecorator` and `QCPSelectionDecoratorBracket` are bound (no drawing functions).
  `QCPPlottable.selectionDecorator()` reads the plottable's decorator and
  `setSelectionDecorator(decorator_or_None)` installs one (round 3): C++ takes the wrapper's ownership, the wrapper of
  the replaced decorator is invalidated, a decorator already installed elsewhere is a `ValueError`.
- `QCPCoordinateSystem` is not bound (value types of its core are unconverted, own systems need Python overrides).
