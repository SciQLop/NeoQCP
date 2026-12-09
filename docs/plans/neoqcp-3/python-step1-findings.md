# Python bindings, step 1 — findings

Task 1: the package skeleton (`NeoQCP` importing `QCustomPlot`, `QCPAxisRect`, `QCPAxis`,
`QCPGraph`, and the `QCP` namespace's enums). Built on Coder, Qt 6.12.0,
pyside6==shiboken6==shiboken6-generator==6.12.0, Python 3.13.

## Python floor: 3.12, not 3.11

The brief's floor is 3.11 with abi3. The pinned `pyside6==6.12.0` makes 3.11 abort the
interpreter: PySide6 6.12.0 drops one reference to `None`/`True`/`False` on some calls
(at least `Signal.emit`), corrupting their refcount. On 3.12+ the singletons are immortal
so it is harmless; on 3.10/3.11 it aborts. This is PYSIDE-3474; SciQLopPlots hit the same
and pins its floor to 3.12 with a comment citing it. Upstream issues: samovar-lite #2
(minimal `getrefcount` repro: 100 emits → −100 on 6.12.0, 0 on 6.11.2) and f1-race-replay
#364.

Per the dispatch, the floor drops to the lowest that works when the generator forbids it:
`requires-python = ">=3.12, <3.15"`, `py_limited_api = '3.12'`
(`-DPy_LIMITED_API=0x030C0000`).

Reproduction (`.venv-py-311`, Python 3.11.18, pyside6==6.12.0; script: a `QObject` with a
signal, 100 emits, then an infinite emit loop):

```
refcount(None) after 100 emits: 0 (expected 0 on a healthy build)
Fatal Python error: bool_dealloc: deallocating True or False: bug likely caused by a
refcount error in a C extension
Python runtime state: initialized
Current thread 0x00007f... (most recent call last):
  File "/tmp/py311_demo.py", line 17 in <module>
Extension modules: shiboken6.Shiboken, PySide6.QtCore (total: 2)
```

## Shiboken rejections (the libclang probe)

Every parse error or rejected function over `bindings.h`, and how it was declared around.
Source of truth: `build-py/python/mjb_rejected_{classes,enums,fields,functions}.log` and
`mjb_shiboken.log` (shiboken's warnings).

### Declared around with `<rejection class="..."/>` in `typesystem.xml`

Intermediate NeoQCP base classes: known to shiboken so it can set up inheritance for the
four bound classes, but not bound themselves (Task 1's slice is the four classes plus the
QCP namespace's enums). Members declared on a rejected base are silently skipped (no log
line); the full cost is listed in the next section.

| construct | location | shiboken said | declared around | blocks Task 2? |
|---|---|---|---|---|
| `QCPTeardown` | src/teardown.h:78 | "Generation disabled by type system" | `<rejection class="QCPTeardown"/>` | no |
| `QCPDrawable` | src/drawable.h:95 | "Generation disabled by type system" | `<rejection class="QCPDrawable"/>` | no |
| `QCPLayerable` | src/layer.h:324 | "Generation disabled by type system" | `<rejection class="QCPLayerable"/>` | no |
| `QCPLayoutElement` | src/layout.h:41 | "Generation disabled by type system" | `<rejection class="QCPLayoutElement"/>` | no |
| `QCPArea` | src/layoutelements/area.h:53 | "Generation disabled by type system" | `<rejection class="QCPArea"/>` | no |
| `QCPAxisBase` | src/axis/axis-base.h:82 | "Generation disabled by type system" | `<rejection class="QCPAxisBase"/>` | **yes** — `range`/`setRange` (axis-base.h:135,178-180) are declared here and get skipped; Task 2 must un-reject or re-expose them |
| `QCPPlottable` | src/plottables/plottable.h:109 | "Generation disabled by type system" | `<rejection class="QCPPlottable"/>` | no |
| `QCPColorMapped` | src/plottables/plottable-colormapped.h:8 | "Generation disabled by type system" | `<rejection class="QCPColorMapped"/>` | no |
| `QCPLine` | src/plottables/plottable-line.h:17 | "Generation disabled by type system" | `<rejection class="QCPLine"/>` | no |
| `QCPPlottableInterface1D` | src/plottables/plottable1d.h:43 | "Generation disabled by type system" | `<rejection class="QCPPlottableInterface1D"/>` | no |

### What the base-class rejections actually cost

The table's `blocks Task 2?` column reads only the six Task 2 functions, but the rejections
cost much more: a member declared on a rejected base is inherited by the bound classes yet
never bound, so `QCPAxis`, `QCPAxisRect`, and `QCPGraph` lose the whole inherited API of
their base chains — `visible`, `layer`, `parentPlot`, `name`, `pen`, `brush`, `selectable`,
the 1D data accessors, and the rest — and `isinstance(x, <base>)` is impossible because the
bases have no Python class. (`QCustomPlot`'s own chain, `QRhiWidget` → `QWidget`, is fully
bound by PySide6 and unaffected.) Main lost calls per base, read from the headers:

- **QCPLayerable** (src/layer.h:324): `visible`/`setVisible`, `layer`/`setLayer`,
  `parentPlot`, `antialiased`/`setAntialiased`, `mouseTransparent`/`setMouseTransparent`,
  `update()`.
- **QCPLayoutElement** (src/layout.h:41): `layout()`, `rect()`, `outerRect`/`setOuterRect`,
  `margins`/`setMargins`, `autoMargins`, `minimumSize`/`setMinimumSize`,
  `maximumSize`/`setMaximumSize`, `updateLayout`.
- **QCPArea** (src/layoutelements/area.h:53): `background`/`setBackground` (QPixmap and
  QBrush overloads), `backgroundBrush`, `backgroundScaled`/`setBackgroundScaled`,
  `insetLayout`, `systems`.
- **QCPAxisBase** (src/axis/axis-base.h:82): `range`/`setRange` (+ the `range` property),
  `selectedParts`/`setSelectedParts`, `selectableParts`/`setSelectableParts`,
  `selected()`, `selectable()`.
- **QCPPlottable** (src/plottables/plottable.h:109): `name`/`setName`, `pen`/`setPen`,
  `brush`/`setBrush`, `antialiasedFill`/`setAntialiasedFill`, `antialiasedScatters`/
  `setAntialiasedScatters`, `selectable`/`setSelectable`, `selected()`,
  `selection`/`setSelection`, `keyAxis`/`valueAxis`, `system()`, `area()`.
- **QCPColorMapped** (src/plottables/plottable-colormapped.h:8): `dataRange`/`setDataRange`,
  `gradient`/`setGradient`, `rescaleDataRange`.
- **QCPLine** (src/plottables/plottable-line.h:17): `lineStyle`/`setLineStyle`,
  `scatterStyle`/`setScatterStyle`, `scatterSkip`/`setScatterSkip`,
  `componentCount`/`component`.
- **QCPPlottableInterface1D** (src/plottables/plottable1d.h:43): `dataCount()`,
  `dataMainKey(index)`, `dataMainValue(index)`, `findBegin(sortKey)`, `findEnd(sortKey)`,
  `sortKeyIsMainKey()`.
- **QCPDrawable** (src/drawable.h:95): the drawing interface only (`draw`, `hitTest`,
  `drawLegendIcon`); no user-facing calls.
- **QCPTeardown** (src/teardown.h:78): teardown bookkeeping (`isBeingDestroyed`,
  `isRetired`); no user-facing calls.

Several of these also take or return types the generator cannot bind (QCPRange, QCPHandle,
`qcp::HandleFor`, QCPDataSelection, ...), so some of the calls need those types even once
the bases are bound. Task 2 un-rejects the bases as object types (controller ruling), which
restores the inherited API and makes `isinstance(x, <base>)` work.

### Functions dropped — untranslatable parameter/return type

Shiboken's wording (mjb_rejected_functions.log): `unmatched type '<T>' in parameter #N:
Unable to translate type "<T>": Cannot find type entry for "<T>"` (or `unmatched return
type ...`). The "declared around" for all of these is: none — the type is outside Task 1's
slice, the function is dropped.

| construct | location | missing type | blocks Task 2? |
|---|---|---|---|
| `QCustomPlot::axisRect(int) const` | core.h:559 | `QCPAxisRectOps<QCPAxisRect>` (= `qcp::HandleFor<QCPAxisRect>`) | **yes** |
| `QCustomPlot::axisRect(int,int) const` | core.h:562 | `QCPAxisRectOps<QCPAxisRect>` | **yes** |
| `QCustomPlot::axisRectAt(const QPointF&) const` | core.h | `QCPAxisRectOps<QCPAxisRect>` | no |
| `QCustomPlot::axisRects() const` | core.h | `QList<QCPAxisRectOps<QCPAxisRect>>` | no |
| `QCPAxis::axisRect() const` | axis.h | `QCPAxisRectOps<QCPAxisRect>` | **yes** (Task 2's `axisRect`) |
| `QCPAxis::setRange(const QCPRange&)` / `setRange(double,double)` / `setRange(double,double,Qt::AlignmentFlag)` | axis-base.h:178-180 | `QCPRange` (also: declared on rejected `QCPAxisBase`) | **yes** |
| `QCPAxis::range() const` + `Q_PROPERTY(range ...)` | axis-base.h:135, 87 | `QCPRange` (also: rejected base) | **yes** |
| `QCPAxis::QCPAxis(QCPAxisRect*, QCPAxis::AxisType)` | axis.h | `QCPAxis::AxisType` | no |
| `QCPAxis::rangeDidChange(const QCPRange&)` | axis.h | `QCPRange` | no |
| `QCPAxis::axisType` / `orientation(AxisType)` | axis.h:250 | `QCPAxis::AxisType` | no |
| `QCPAxis::setTickLabelSide` / `tickLabelSideChanged` / property `tickLabelSide` | axis.h:270 | `QCPAxis::LabelSide` | no |
| `QCPAxis::setLowerEnding` / `setUpperEnding` / `lowerEndingChanged` / `upperEndingChanged` / properties `lowerEnding`/`upperEnding` | axis.h | `QCPLineEnding` | no |
| `QCPAxis::setLabelRenderer` / `labelRendererChanged` / property `labelRenderer` | axis.h | `QCPLabelRenderer` | no |
| `QCPAxis::setScaleRatio` | axis.h | `QCPHandle<QCPAxis>` | no |
| `QCPAxis::scaleWillChange` | axis.h | `QCPScale` | no |
| `QCPAxis::applyDefaultAntialiasingHint` / `draw` | axis.h | `QCPPainter` | no |
| `QCPAxisRect::axesRaw` / `axisCount` / `updateAxesOffset` | axisrect | `QCPAxis::AxisType(s)` | no |
| `QCPAxisRect::colorScaleGapChanged` / `setColorScaleGap` / property `colorScaleGap` | axisrect | `QCP::PixelLength` | no |
| `QCPAxisRect::decorationLeft` / `forgetParentPlot` | axisrect | `QCPLayerable` / `QCPLayoutElement` | no |
| `QCPAxisRect::placeBelowTheLowerLine` | axisrect | `QCPFillBetween` | no |
| `QCPAxisRect::refuseRangeAxes` / `removeAxis` / `setRangeDragAxes` (×3) / `setRangeZoomAxes` (×3) / `zoom` / `rangeAxes` / `rangeDragAxes` / `rangeDragAxis` / `rangeZoomAxes` / `rangeZoomAxis` | axisrect | `QCPHandle<QCPAxis>` / `QCPAxisOps<QCPAxis>` | no |
| `QCPAxisRect::setTitle` | axisrect | `QCPTextStyle` | no |
| `QCPAxisRect::updateLayout` | axisrect | `QCPLayoutElement::UpdatePhase` | no |
| `QCPGraph::addData(double, std::span<const double>)` | plottable-graph.h | `std::span` | no |
| `QCPGraph::applySourceNow` | plottable-graph.h | `std::shared_ptr<QCPMultiDataSource>` | no |
| `QCPGraph::assignSelection` / `selectTestRect` | plottable-graph.h | `QCPDataSelection` | no |
| `QCPGraph::bakeL1Transform` / `doSetPipelineScheduler` / `doSetSystemRaw` | plottable-graph.h | (internal pipeline types) | no |
| `QCPGraph::doAddToLegend` / `doRemoveFromLegend` | plottable-graph.h | `QCPLegend` | no |
| `QCPGraph::draw` / `drawInDataSpace` / `drawLegendIcon` | plottable-graph.h | `QCPDrawContext` | no |
| `QCPGraph::drawComponentLegendIcon` / `drawEmptyLegendIcon` / `drawLegendGlyph` | plottable-graph.h | `QCPPainter` | no |
| `QCPGraph::editOwnedSource` | plottable-graph.h | `std::function<...>` | no |
| `QCPGraph::effectiveFillBrush` / `errorBarPen` / `errorBarsDrawable` / `fillDrawable` / `fillRunBrush` | plottable-graph.h | `QCPGraph::Fill` | no |
| `QCPGraph::errorBarsFitInView` | plottable-graph.h | `std::span<const qcp::errorbars::Bar>` | no |
| `QCPGraph::lineIndices` | plottable-graph.h | `QCPLine::LineStyle` | no |
| `QCPGraph::coordsToPixels(double,double)` + the `(double,double,double&,double&)` overload set | plottable.h:301-302 | the reference out-arg overload makes shiboken drop the whole set ("no user provided way to handle ... 'double *'") | no |
| `QCustomPlot::selectionRect` property | core.h | `QCPSelectionRect` | no |
| `QCustomPlot::theme` property | core.h | `QCPTheme` | no |
| `QCustomPlot::currentLayer` property | core.h | `QCPLayer` | no |

### Functions dropped — pointer out-arguments

mjb_shiboken.log, verbatim (build8.log:54-56):

```
plottable-graph.h:351: There's no user provided way (conversion rule, argument removal,
custom code, etc) to handle the primitive type 'bool *' of argument 1 in function
'QCPGraph::deselectEvent(bool *selectionStateChanged)'.
plottable-graph.h:344: ... 'bool *' of argument 4 in function
'QCPGraph::selectEvent(QMouseEvent *event, bool additive, const QVariant &details,
bool *selectionStateChanged)'.
plottable-graph.h:275: ... 'QVariant *' of argument 3 in function
'QCPGraph::selectTest(const QPointF &pos, bool onlySelectable, QVariant *details) const'.
```

Declared around: none (no conversion rule in Task 1's slice). Blocks Task 2: no.

### Functions dropped — generator rules (no log-line detail beyond the rule)

mjb_rejected_functions.log, "Generation disabled by type system":

| construct | rule | blocks Task 2? |
|---|---|---|
| `QCPGraph::setData(std::initializer_list<double>, std::initializer_list<double>, bool)` | PySide rule `^std::initializer_list<.*$` | no |
| `QCustomPlot::detach(QCPItem*, bool)` / `detach(QCPPlottable*, bool)` | Qt rule `^detach$` | no |
| `QCustomPlot::tr(...)` overloads | Qt rule `^tr$` | no |

### Argument stripped (function kept, narrowed)

mjb_shiboken.log:245, verbatim:

```
src/core.h:557: Stripping argument #3 of
void QCustomPlot::setAxisRectGrid(int,int,const QCPAxisRectGridOptions&) due to unmatched
type "const QCPAxisRectGridOptions&" with default expression "{ }": Unable to translate
type "const QCPAxisRectGridOptions&": Cannot find type entry for "QCPAxisRectGridOptions".
```

`setAxisRectGrid` is therefore bound as `setAxisRectGrid(int rows, int columns)`; the
C++ default `{}` applies. **Blocks Task 2 (partially):** the function is usable, but the
`options` argument cannot be passed until `QCPAxisRectGridOptions` gets a value-type
entry (its designated-initialiser default is what makes the argument untranslatable).

### Dropped enums (no type entry)

mjb_rejected_enums.log, "Not in type system":

| construct | location |
|---|---|
| `QCPAxis::AxisType` | src/axis/axis.h:250 |
| `QCPAxis::LabelSide` | src/axis/axis.h:270 |
| `QCPDrawnSide` | src/drawable.h:305 |
| `QCPHitAction` | src/core.h:101 |
| `QCustomPlot::LayerInsertMode` | src/core.h:190 |
| `QCustomPlot::RefreshPriority` | src/core.h:203 |
| `TransformKind` | src/datasource/async-pipeline.h:33 |

(Plus Qt-internal enums; not ours.)

## Task 2's six functions — probe verdict

| function | status |
|---|---|
| `QCPAxis::setLabel` | **bound** (qcpaxis_wrapper.cpp:1710) — no blocker |
| `QCustomPlot::setAxisRectGrid` | bound, **options argument stripped** — options blocked until `QCPAxisRectGridOptions` is a value type |
| `QCustomPlot::axisRect` (both overloads) | **blocked** — returns `qcp::HandleFor<QCPAxisRect>` (handle-ops.h:51, alias to `QCPAxisRectOps<QCPAxisRect>`), a template the generator cannot bind |
| `QCPAxisRect::line` | **blocked** — concept-constrained template (`QCPNumberRange`/`QCPNumbersOnly`, axisrect-shortcuts.h:56) returning `qcp::HandleFor<QCPGraph>`; shiboken never considers templates |
| `QCPAxis::setRange` / `range` | **blocked** — `QCPRange` unbound, and both are declared on the rejected base `QCPAxisBase` (silently skipped) |

## Workarounds (declared around, no rejections)

1. **`-std=c++20`, not c++23.** The shiboken6 CLI (a Python wrapper around a bundled ~97 MB
   clang v20 binary) rejects `c++23` ("Invalid argument for language level"), as well as
   `c++23preview` and `c++latest`. The NeoQCP headers parse as C++20: concepts and
   `std::ranges` are C++20, and a grep found no C++23-only syntax in `src/`
   (no `to_underlying`/`std::expected`/mdspan/`char8_t`/`consteval`/static operator
   overloads). `shiboken-gen.py` passes `-std=c++20`; the library itself still compiles as
   C++23 (that flag only affects the generation step).
2. **`--force-process-system-include-paths=<Qt include dirs>`.** NeoQCP's include dirs come
   from `NeoQCP_dep` as `-isystem`, so libclang skipped all Qt headers; Qt classes
   (QPointF, QRhiCommandBuffer, ...) existed in the code model only as forward
   declarations ("Could not find a minimal constructor for type 'QPointF'", "Base class
   'QRhiWidget' ... not found in the code"). The flag marks those already-system paths for
   extraction. `shiboken-gen.py` collects the `-isystem` flags from
   `intro-targets.json` and passes them.
3. **`#include <rhi/qrhi.h>` in `bindings.h`.** `core.h` forward-declares
   `QRhiCommandBuffer` (core.h:67); the full definition is in Qt's versioned include
   dir (`QtGui/6.12.0/QtGui/rhi/qrhi.h:1726`), included as `<rhi/qrhi.h>` exactly as
   `core.cpp` does. Without it: "Internal Error: Class 'QRhiCommandBuffer' for
   'QCustomPlot::render(...)' not found". The QRhi classes stay private/opaque via
   PySide's typesystem — no extra bindings are generated.
4. **`cpp_args: ['-include', 'pysidesignal.h']` on the extension module.** The generated
   code calls `PySide::Signal::registerSignals` in every QObject-derived wrapper's
   `init_*` function, but shiboken emits `#include <pysidesignal.h>` in only one of the
   six wrappers (qcustomplot_wrapper.cpp); the other three QObject-derived wrappers failed
   with "'PySide::Signal' has not been declared". The forced include per TU is harmless
   (header guard).
5. **Four meaning-neutral const-return header fixes.** Shiboken copies the C++ return type
   verbatim into a function-style cast (`const QFlags<QCP::Interaction> cppResult = const
   QFlags<QCP::Interaction>(...)`) — invalid C++ for `const`-qualified return-by-value.
   Top-level const on a return-by-value is a semantic no-op, so:
   - `src/core.h:290`: `const QCP::Interactions interactions() const` → `QCP::Interactions interactions() const`
   - `src/plottables/plottable.h:302` + `src/plottables/plottable.cpp:1300`: `const QPointF coordsToPixels(...)` → `QPointF coordsToPixels(...)`
   - `src/axis/axis-base.h:135`: `const QCPRange range() const` → `QCPRange range() const` — this one also unblocks Task 2's `range` getter for when `QCPRange` is bound.
   (The same pattern exists in `src/polar/polargraph.h:124` + `polargraph.cpp:172`,
   `QCPPolarGraph` — not bound in this slice, left alone.)
6. **QRhiWidget object-type removed from the typesystem.** It is already bound in PySide6
   6.12 (`typesystem_widgets_common.xml:3395`, `since="6.7"`); our duplicate entry caused
   "Duplicate type entry: 'QRhiWidget'". With fix 2 the definition is in the code model
   and PySide's entry is sufficient.

## Other observations

- **Zero-member enum quirk.** Shiboken drops enum members with an explicit zero
  initialiser and keeps implicitly-zero members. Dropped here: `QCP::iNone`
  (global.h:259, `=0x000`), `QCP::msNone` (`=0x00`), `QCP::aeNone` (`=0x0000`),
  `QCP::phNone` (`=0x000`). Kept (implicit 0): `epNoCosmetic`, `srmNone`, `stNone`.
  PySide6's own enums behave identically (`Qt.KeyboardModifier` has no `NoModifier`,
  `Qt.FocusPolicy` has no `NoFocus`), so this is a generator convention, not a defect;
  zero is expressible as a plain int / empty flag.
- **QCP enum kinds are correct without an anchor trick.** `NeoQCP.QCP.ResolutionUnit`
  is an `IntEnum`, `NeoQCP.QCP.Interaction` an `IntFlag` (with `Interactions` etc. as
  their flag types). SciQLopPlots' enum-kind-anchor workaround was not needed.
- **Layout.** Shiboken writes its wrappers to `<--output-directory>/<package>/`; the
  custom target's subdir is named after the package (`python/NeoQCPBindings/`) so the
  outputs land in the target's own build dir (`build-py/python/NeoQCPBindings/`). The
  extension module's build dir (`build-py/python/NeoQCP/`) holds the `.so`; the build-tree
  package needs `__init__.py` copied there via `configure_file(copy: true)` (meson's
  `extra_files` does not copy).
- **RUNPATH.** The rpath entries from `shiboken-helper.py --libs` are relative to the
  `--build-dir` argument; they must be computed against the extension module target's
  build dir (where the `.so` lives) or the relative entries resolve to the wrong place.
  A relative RUNPATH resolves from the process's working directory, so these entries do not find
  PySide's libraries by themselves. `__init__.py` imports `PySide6` first, which loads `libshiboken6`
  and `libpyside6` by soname before the `.so` is dlopened. That is what makes loading work.
- **`shiboken-gen.py` `cpp_flags` filter.** `intro-targets.json` stores include flags as
  attached strings (`-I<dir>`, `-isystem<dir>`); the filter must match attached forms and
  skip lookalikes (the meson `-include pysidesignal.h` flag otherwise leaks to shiboken:
  "Unprocessed arguments: -include").
- **`shiboken-helper.py` `--modules` fix.** The SciQLop original crashes with
  `AttributeError` when `--typesystem` is called without `--modules`
  (`args.modules.split` on `None`); our meson calls `--typesystem` bare. Fixed to
  `(args.modules or '').split(',')`.
- **Harmless clang diagnostics** during generation: `draw` overrides without `override`
  (item.h:370, plottable.h:238); `QCborStreamReader::StringResult<...>` template base not
  known (Qt internal).

## Task 2: shared-x runs from Python

### Base classes un-rejected

`QCPTeardown`, `QCPLayer`, `QCPLayerable`, `QCPLayoutElement`, `QCPAxisBase`, `QCPPlottable`,
`QCPColorMapped`, `QCPLine`, `QCPPlottableInterface1D` are object-types now; their inherited API
binds and `isinstance(x, <base>)` works. Each one drops the members that need the opaque drawing
types (`QCPDrawContext`, `QCPPainter`, `QCPDataSelection`) with `remove="all"`.

Not bound. Shiboken's exact message (from the build log):

- `QCPDrawable`: "Base class 'QCPDrawable' of class 'QCPPlottable' not found in the type system for
  setting up inheritance." Its `drawnDataRange()` returns `std::optional<QCPDataBox>`; no conversion
  rule for `std::optional` exists in shiboken 6.12.
- `QCPArea`: "Base class 'QCPArea' of class 'QCPAxisRect' not found in the type system for setting up
  inheritance."

### Handles cross as the plain object

`qcp::HandleFor<T>` returns (`QCPAxisRectOps<QCPAxisRect>`, `QCPAxisOps<QCPAxis>`,
`QCPGraphOps<QCPGraph>`) were first given one conversion rule each. Fix round 1 removed those
rules; the functions now go through add-functions that return the object.

Those rules cannot serve `axisRect`, `xAxis`, `yAxis` or `line`, for two reasons:

1. The generated signature text names the handle type (`->QCPAxisRectOps<QCPAxisRect>`), which
   Python cannot evaluate. Every bad-argument call then fails with a NameError instead of a
   TypeError. So those four are add-functions that return `QCPAxisRect*`, `QCPAxis*` or `QCPGraph*`.
2. A conversion cannot keep the plot alive. `NeoQCP.QCustomPlot().axisRect()` needs the rect to hold
   its plot. `<parent action="add">` made the plot own the rect and the rect died with the plot.
   `<reference-count action="add" index="this"/>` did nothing. The add-functions now call
   `Shiboken::Object::keepReference(rect, "owner", self)` explicitly.

### Import crashes found on the way

1. Base-class handle instantiations: shiboken makes a derived handle (`QCPHandle<QCPGraph>`) look up
   its base's converter (`QCPHandle<QCPPlottable>`) in its init. The base is created later, so the
   lookup returns null and the import segfaults (`init_QCPHandle_QCPGraph`, a `getConverter` null).
   The base-class instantiations (`QCPAxisBase`, `QCPLayerable`, `QCPPlottable`, `QCPLayoutElement`)
   were removed. Functions that need them are dropped.
2. `QCPLine::legendComponents()` returns `QList<int>`. Its opaque container type is created at
   import, `SbkType_FromSpec` returns null, and `createQIntListType` dereferences it (segfault in
   `exec_NeoQCPBindings`). The method is removed. The root cause is not diagnosed.

Debugging aid: a 20-line `LD_PRELOAD` helper that calls `backtrace_symbols_fd` from a SIGSEGV
handler, then `nm -n`/`objdump -d` on the faulting offset, found both sites. gdb cannot attach in the
Coder container (ptrace is not permitted).

### Keyword arguments

`setAxisRectGrid(rows, columns, shareX, shareY, rowStretch, columnStretch)` and
`line(keys, values, pen, width, name)` are add-functions with `@name@` keywords and C++ defaults.
Shiboken's own argument conversion cannot produce the TypeError/ValueError the tests need for
`keys`/`values`, so both take `PyObject`. A native helper, `neoqcpNumbersFrom`, checks `ndim` and
each element and raises. `pen` is `QPen*` (None is nullptr). `width` is a double; None keeps the default
width. That is a deviation from the brief's `float | None`: shiboken has no None conversion for `double`,
so the argument is a `PyObject` checked by hand.

`scatterStyle` is not bound. The `QCPScatterStyle` value-type has no settable fields yet.

### C++ header changes (meaning-neutral)

Each one re-declares a pure virtual so the type-system `remove="all"` lines match a declaration in
the class's own scope. Shiboken emits the stub only then.

- `src/axis/axis-base.h`: `applyDefaultAntialiasingHint(QCPPainter*) const override = 0` and
  `draw(QCPPainter*) override = 0`, both inherited pure from `QCPLayerable`.
- `src/plottables/plottable-colormapped.h` and `plottable-line.h`:
  `draw(QCPDrawContext&) const override = 0`, inherited pure from `QCPPlottable`.

None of the three classes has a definition of the re-declared method, so each stays abstract as before.

## Fix round 1 (Task 2 review)

- Owned objects: every C++ object returned to Python goes through `neoqcpOwnedToPython` (glue.h). It is the only place that handles null, keepReference to the owner, and invalidation on destroy.
- Refused by shiboken: generic handle conversions (QCPAxisRectOps, QCPAxisOps, QCPGraphOps) and handle-typed signatures that raise NameError on bad arguments. Replaced by add-functions with object returns.
- `line()` width: optional, None means default. `scatterStyle`: deferred.
- Access: `axis-base.h` keeps the two protected pure virtuals protected. `draw` on colormapped and line plottables is public, as in QCPPlottable.
- C++ suite: 8/8 OK on Coder. Python tests: 21 passed.

## Task 3: removed parts and refused ranges (`python/tests/test_lifetime.py`)

Before any change (Coder, `test_lifetime.py` with the brief's tests, the deleted-plot test
using `shiboken6.delete` per ruling 1):

- `test_a_rect_removed_by_a_new_grid_raises`: passed. `setAxisRectGrid(1, 1)` frees the
  lower rect, so no call change was needed.
- `test_a_rect_of_a_deleted_plot_raises`: passed. `del plot` is not used: the rect keeps the
  plot alive by design, so the test deletes the plot with `shiboken6.delete(plot)`.
- `test_a_refused_range_warns_and_keeps_the_range`: failed. The range was kept, but the
  warning did not reach `capfd`. Cause: Qt's default message handler output bypasses
  `capfd` under pytest's fd capture. `os.write(2, ...)` is captured, and `-s` captures the
  Qt output, but the default run does not. `QT_LOGGING_TO_CONSOLE=1` does not change it.
  The warning itself is emitted (`QtWarningMsg: NeoQCP misuse in ... outside the bounds ...`).
  Fix in the test only: read the warning through `qInstallMessageHandler`. The C++ check
  is unchanged. The test still proves it is a warning and the range is kept.

Fix round: none in the binding or the C++ removal model.

A run where the failing test was still in place segfaulted during garbage collection after
the failure. It did not recur once the test passed, and the full suite is green (26 passed).

### Fix round 1: a rect in a garbage cycle crashed the next plot

Cause, from a native backtrace (LD_PRELOAD SIGSEGV handler, no gdb):
1. The collector clears a cycle that holds a rect wrapper. The rect's owner reference is the plot
   wrapper, so the plot wrapper is freed inside the clear.
2. The plot's C++ destructor deletes the rect, which emits `destroyed`.
3. Our hook called `Shiboken::Object::invalidate` on the rect wrapper, which is still being cleared.
   `invalidate` walks the wrapper's children, and that walk runs into the half-cleared state.

Fix: the hook calls `Shiboken::Object::setValidCpp(wrapper, false)` instead. It only flips the
validity flag, so every later use still raises RuntimeError. Each plot-owned QObject has its own hook,
and the hook does not walk children. Regression: `test_a_rect_collected_in_a_cycle_does_not_crash_the_next_plot`.
The Python suite is 27 passed.

### Fix round 2: a freed address must not hand back the dead wrapper

`setValidCpp(false)` alone left the dead wrapper in the address-to-wrapper map. A rect allocated at
the freed address then got that wrapper and raised "already deleted" on a live object. Red and green:
`test_a_new_rect_at_a_freed_address_is_usable` (address reuse at the first try). Fix: the hook also
calls `unregisterWrapper` (map entry only; no child walk). The suite runs 28 passed, ten times.

### Final review fixes (2026-12-07)

- **I1, the destroyed hook.** The review said PySide invalidates every QObject wrapper it made, so the
  hook might be redundant. Test: the hook removed, `python/tests` run on Coder. Result: three tests
  failed, each with `DID NOT RAISE RuntimeError`:
  - `test_a_rect_removed_by_a_new_grid_raises`
  - `test_a_rect_of_a_deleted_plot_raises`
  - `test_deleting_the_plot_invalidates_held_objects`

  So the hook stays, with a `Py_IsInitialized()` guard before the GIL. Ten runs with the hook: 29 passed
  each time. Why PySide's own tracking misses a wrapper made by `pointerToPython` in the glue is not
  established. The test result decides.
- **findChildren test.** `test_watcher_attaches_even_when_wrapper_came_from_find_children` now gets the rect
  only through `findChildren`. It passes with the hook, and the `RuntimeError` after the plot is deleted is checked.
- **I2, feature import.** `test_import_under_pyside_features_after_a_qapplication` runs in a fresh interpreter
  with `true_property` and `snake_case`, a QApplication, then `import NeoQCP`. Red without a guard: Python aborts
  (`Fatal Python error: libshiboken: failed to create a new feature set!`, exit -6). Green after the guard in
  `python/NeoQCP/__init__.py`, the same guard SciQLopPlots uses. Under `snake_case` the methods are `axis_rect()`
  and `x_axis()`.
- **M4, opaque drawing types.** Probing the built module found more exposed members than the review listed:
  `QCustomPlot.toPainter`, `draw` and `drawBackground`; `QCPLayer.draw`, `painterSlice` and `closePainterSlice`;
  `QCPLayerable.applyAntialiasingHint`; `QCPPlottable.drawLegendIcon`; `QCPScatterStyle.applyTo` and `drawShape`
  (both overloads); `QCPGraph.selectComponentRows`; and the protected fields `QCPPlottable.mSelection` and
  `QCPGraph.mLastRectSelections`. Each one took a Python object as the C++ type. All are removed in the
  typesystem. `python/tests/test_opaque_types.py` pins them absent: red 13 of 13 before the removal, green after.
  The `QCPPlottable` keyword `selection=` still appears in a signature. Calling it raises a `NameError` from
  signature evaluation; it did not crash in the probe.
- **Protected data members.** Every protected member is bound as a Python attribute (for example `QCPAxis.mTicks`).
  Only the opaque-typed ones were removed here. The rest are a step 2 decision (review M5).
- **M2, wheel selection.** `build` now lists `cp312-*`, `cp313-*` and `cp314-*`, as SciQLopPlots does by
  building abi3 once and testing on each later Python.

## Left for step 2

Step 1's reviews deferred these. None breaks a user today.

**Surface to decide**
- Protected members are bound: `*Raw` getters (`keyAxisRaw`, `plottablesRaw`, `axisRectsRaw`, ...) return parts
  without the owner link, and protected data members show as attributes (`QCPAxis.mTicks`). Remove them. **Done** (beed3c95, Step 2: surface).
- Public part constructors are bound (`QCPAxisRect(plot)`, `QCPLayer(plot, name)`, `QCPAxis(rect, type)`,
  `QCPGraph()`): a Python-built part is owned by Python, outside the plot's `add<T>` flow. Remove them or route
  them to the plot's factory. **Done** (beed3c95): constructors removed.
- `QCPHandle<QCPAxis|QCPGraph|QCPLayer|QCustomPlot>` are bound, but no bound function returns one. **Done** (beed3c95: the `QCPGraph` and `QCustomPlot` instantiations are dropped; the `QCPAxis` and `QCPLayer` ones stay, `setScaleRatio` and `setLayer` take them).
- `legendComponents` was dropped undiagnosed (needs `QList<int>`); `drawnDataRange` keeps `QCPDrawable` from
  binding; the functions dropped with the base handle instantiations are not listed. **Done** for `legendComponents` (bound, Step 2: surface). **Unclear** for the rest: `drawnDataRange` is still removed (typesystem.xml) and the dropped-function list was never written.
- `QCPGraph(selection=...)` still names `QCPDataSelection` in its signature and raises `NameError`. **Done** (beed3c95: the constructor is removed).
- `true_property` maps some `Q_PROPERTY` WRITEs to private `*Raw` setters (`layer.h:329`). **Done** (beed3c95, decided: `setLayerRaw` stays, nothing to point it at; outcomes pinned in test_surface.py; `setColorScaleRaw` removed in Task 9).

**Data path and misuse**
- `line()` copies per element and accepts `bytes` as numbers: replace with the numpy path. **Done** (65b946b0, 3ea2b025: numpy columns read in place, bytes refused).
- Calls from a worker thread, and how misuse reaches Python: dev builds (`debugoptimized`, no `QT_NO_DEBUG`) abort
  on misuse; the wheel warns. **Done** (6078c2a9, b4bedee1: `MisuseWarning`, wrong-thread calls refused).

**Glue**
- The destroyed hook looks up only the first wrapper at an address (`retrieveWrapper`). **Done** (Step 2, Task 3: shiboken keeps one wrapper per address, so there is no second one to find; hook rewritten in 9082b9b6).
- It sets a dynamic property `neoqcpWatched`, visible in `dynamicPropertyNames()`. **Done** (9082b9b6: a set in glue.h).
- `__init__.py` aliases `sys.modules["NeoQCPBindings"]`; SciQLopPlots does the same. Check whether shiboken's
  signature lookups need it, and fix the comment's reason. **Done** (Step 2, Task 3: checked, signature lookup is unchanged without it; the alias stays and its comment names the real reason: `from NeoQCP.NeoQCPBindings import X` reuses the loaded module).

**Build and CI**
- The generator does not rerun when NeoQCP headers change (`NeoQCPBindings/meson.build` `depend_files` lists only
  `bindings.h` and `glue.h`): dev builds go stale. **Done** (e24a9931, 3e831ff5: the generator depends on the NeoQCP headers and every glue header).
- `shiboken-gen.py` finds its flags in `intro-targets.json` by target-name prefix (fragile). **Done** (e24a9931: exact target lookup; d9fa50cb on Windows).
- Linux wheel tests run with aqt's Qt on `LD_LIBRARY_PATH`, not PySide6's Qt. **Done** (e24a9931: `test-environment` empties `LD_LIBRARY_PATH` on Linux).
- macOS deployment target 12.0; PySide6 6.12 needs 13 or later, as SciQLopPlots uses (13.3). **Done** (e24a9931: 13.3 in `pyproject.toml`).
- On macOS the allocator sometimes never reuses a freed rect's address; the address-reuse test then skips. **Not an action**: the skip is the intended behaviour and is still in test_lifetime.py.
- `shiboken-helper.py` has unused imports. **Done** (every import of the file is used today; checked with pyflakes).

**Tests**
- No test checks that `QCPAxisRect`/`QCPAxis`/`QCPGraph`/`QCP` are exported, or that a saved PNG is not blank. **Done** (test_import.py `test_public_names_are_exported`, `test_saved_png_is_not_blank`).
- The garbage-cycle test can only fail by crashing; the refused-range test does not assert the warning text. **Unclear**: no change found for either test (test_lifetime.py still has the cycle test; the refused-range test was not rechecked, nothing in the step 2 log names it).
- The `parentPlot` cycle and `findChildren` guard tests did not fail before their fixes. **Unclear**: no step 2 commit touches them.

## Step 2: surface

Task 2 of the step-2 plan: the bound surface is the public API. Removals in `typesystem.xml`:

- Protected data members and `*Raw` accessors, per declaring class (`<rejection ... field-name|function-name>`;
  shiboken ignores regular expressions in these attributes, so the names are exact):
  - `QCPAxis` (32): `mAADragBackup`, `mAxisType`, `mBasePen`, `mCachedMargin`, `mCachedMarginValid`, `mDragStartRange`, `mDragging`, `mLabel`, `mLabelColor`, `mLabelFont`, `mLabelFontFromPlot`, `mNotAADragBackup`, `mNumberBeautifulPowers`, `mNumberPrecision`, `mPadding`, `mSelectedBasePen`, `mSelectedLabelColor`, `mSelectedLabelFont`, `mSelectedLabelFontFromPlot`, `mSelectedSubTickPen`, `mSelectedTickLabelColor`, `mSelectedTickLabelFont`, `mSelectedTickLabelFontFromPlot`, `mSelectedTickPen`, `mSubTickPen`, `mSubTicks`, `mTickLabelColor`, `mTickLabelFont`, `mTickLabelFontFromPlot`, `mTickLabels`, `mTickPen`, `mTicks`.
  - `QCPAxisBase` (19): `mAutoscale`, `mFitCount`, `mFitRequested`, `mFitStamp`, `mFitted`, `mLinked`, `mOrientation`, `mRange`, `mRangeDraggable`, `mRangeListeners`, `mRangeReversed`, `mRangeZoomable`, `mRescaleMargin`, `mSelectableParts`, `mSelectedParts`, `mSubTickVector`, `mTickVector`, `mTickVectorLabels`, `plottablesRaw`.
  - `QCPAxisRect` (23): `allAxesRaw`, `mAADragBackup`, `mAAWheelBackup`, `mAxes`, `mColorScaleGap`, `mDragStartHorzRange`, `mDragStartVertRange`, `mDragging`, `mIsInset`, `mNotAADragBackup`, `mNotAAWheelBackup`, `mRangeDrag`, `mRangeDragAxesSet`, `mRangeDragHorzAxis`, `mRangeDragVertAxis`, `mRangeZoom`, `mRangeZoomAxesSet`, `mRangeZoomFactorHorz`, `mRangeZoomFactorVert`, `mRangeZoomHorzAxis`, `mRangeZoomVertAxis`, `mWheelZoomRestoreTimer`, `mWheelZooming`.
  - `QCPColorMapped` (4): `mDataRange`, `mDataRangeChosen`, `mDataScaleChosen`, `mGradientChosen`.
  - `QCPGraph` (13): `mAcceptedGeneration`, `mAdaptiveSampling`, `mAxisLinks`, `mDeferredDataSwap`, `mGapThreshold`, `mL2Dirty`, `mL2HasOrigin`, `mNeedsResampling`, `mPendingGeneration`, `mPendingReady`, `mPipelineBypassed`, `mRevision`, `mViewportDebounce`.
  - `QCPLayer` (13): `mChildren`, `mDirtyGeneration`, `mDrawnGeneration`, `mGpuContentSeen`, `mHiDpiScreenPass`, `mIndex`, `mName`, `mOpenSlice`, `mParentPlot`, `mScreenPass`, `mSliceCount`, `mSliceImages`, `mVisible`.
  - `QCPLayerable` (5): `mAntialiased`, `mLayer`, `mMouseTransparent`, `mParentPlot`, `mVisible`.
  - `QCPLayoutElement` (8): `elementsRaw`, `mAutoMargins`, `mMargins`, `mMaximumSize`, `mMinimumMargins`, `mMinimumSize`, `mOuterRect`, `mRect`.
  - `QCPLine` (1): `mScatterSkip`.
  - `QCPPlottable` (12): `dependentLayersRaw`, `keyAxisRaw`, `mAntialiasedFill`, `mAntialiasedScatters`, `mBrush`, `mBrushThemed`, `mName`, `mPen`, `mPenThemed`, `mRequiredCapabilities`, `mSelectable`, `valueAxisRaw`.
  - `QCPScatterStyle` (6): `mBrush`, `mCustomPath`, `mPen`, `mPenDefined`, `mPixmap`, `mSize`.
  - `QCustomPlot` (66): `axisRectAtRaw`, `layoutElementAtRaw`, `mAlignmentUnsettled`, `mAntialiasedElements`, `mAutoAddPlottableToLegend`, `mBackgroundBrush`, `mBackgroundPixmap`, `mBackgroundScaled`, `mBackgroundScaledMode`, `mBeingDestroyed`, `mBufferDevicePixelRatio`, `mCompositePipeline`, `mCompositeUbo`, `mCreationModeEnabled`, `mCreationModifier`, `mCurrentLayer`, `mDataSwapDebounceMs`, `mDataSwapMaxWaitMs`, `mDataSwapRequested`, `mDataSwapTimer`, `mDeliveringReplotSignal`, `mFrameEpoch`, `mGraphs`, `mGridLayerRects`, `mGridLayerRectsEpoch`, `mInsetLayerOrdinal`, `mInteractions`, `mItemIndexing`, `mItemsEpoch`, `mLastTranslation`, `mLayers`, `mLayoutSrb`, `mMouseEventLayerableDetails`, `mMouseHasMoved`, `mMousePressPos`, `mMouseSignalLayerableDetails`, `mMultiSelectModifier`, `mNoAntialiasingOnDrag`, `mNotAntialiasedElements`, `mPaintGeneration`, `mPassDepth`, `mPlottables`, `mPlottingHints`, `mQuadIndexBuffer`, `mQuadVertexBuffer`, `mRepaintAskedDuringReplot`, `mRepaintTicket`, `mReplotQueued`, `mReplotSkippedWhileHidden`, `mReplotTime`, `mReplotTimeAverage`, `mReplotting`, `mRhi`, `mRhiInitialized`, `mSampler`, `mScaledBackgroundPixmap`, `mSelectionRectMode`, `mSelectionTolerance`, `mSkipReplotsWhenHidden`, `mThemeDirty`, `mUnsettledLayouts`, `mViewEpoch`, `mViewportWidgetSize`, `mWasShown`, `mWidgetEventDepth`, `plottablesRaw`.
- Part constructors, `remove="all"`: `QCPAxisRect(QCustomPlot*,bool)`, `QCPLayer(QCustomPlot*,QString)`,
  `QCPAxis(QCPAxisRect*,QCPAxis::AxisType)`, `QCPGraph(QCP::Capabilities)`. Python gets `NotImplementedError`
  ("cannot be instantiated"), not `TypeError`. This also removes the `QCPGraph(selection=...)` NameError.
- `QCPHandle<QCPGraph>` and `QCPHandle<QCustomPlot>` instantiations dropped (no bound function takes them).
  `QCPHandle<QCPAxis>` and `QCPHandle<QCPLayer>` stay: `setScaleRatio`/`setLayer` take them.
- Kept, not removed: `legendComponents` is bound (it returns `QVector<int>`; the `QList<int>` crash no longer
  reproduces, and the call returns `[0]`).
- Not changed: the `layer` Q_PROPERTY WRITE `setLayerRaw` (`layer.h:329`). No public setter takes a `QCPLayer*`
  (`setLayer` takes a handle or a name), so there is nothing to point it at. Under true_property (test_surface.py,
  observed): `graph.layer` reads a QCPLayer and has no setter (AttributeError); `plot.currentLayer` reads a
  QCPLayer and has no setter; `plot.theme` and `plot.selectionRect` have no getter (AttributeError: their getters
  return handles to unbound types), but writing None to either resets it and returns ok. No crash in any case.
- Latent: `QCustomPlot::plotLayoutRaw`, `areasRaw` and `areaAtRaw` are rejected now, so binding QCPArea later
  cannot expose them. Their names are not in any test yet, because they are not visible today.
- Not removed by hand: shiboken has no option that drops protected members wholesale (`--avoid-protected-hack`
  only changes how wrappers reach them), so each member is listed.

## Step 2, Task 3: part returns are objects

Path: a generic conversion, not generated add-functions. Shiboken takes the conversion on two
kinds of entry, and the typesystem uses both:

1. A `<primitive-type>` per handle type, with a `native-to-target` rule. Used for
   `qcp::HandleFor<QCPAxis>` (`QCPAxisOps<QCPAxis>`, the return of `keyAxis()` and `valueAxis()`).
2. A `<modify-argument index="return">` rule on a function that returns a raw part pointer
   (`firstAxisRect`, `createAxisRect`, `axisRectOf`) or a handle (`addLayer`). Use `%0` for the
   return value. `%in` is empty there.

Shiboken refuses a conversion rule on an `<object-type>`: "Conversion rules can only be specified
for argument modification, value-type, primitive-type, ...". So raw pointers need the per-function
rule above.

Each rule calls glue.h with the Python type of the part and of its plot, `Shiboken::SbkType<T>()`.
That call only works inside a wrapper, not in bindings.h, which shiboken also parses. The plot
is the owner: `teardownPlot()` gives it for any part, so no per-family code is needed.

Why the earlier rules failed: step 1 could not keep the plot alive, because a conversion had no
owner. The owner now comes from the part. The signature problem is unchanged: a handle return is
still named in the signature (`QCPAxisOps<QCPAxis>`), which Python cannot evaluate. Only
introspection warns. Calls work.

Layout changes:
- glue.h is included by bindings.h as a plain header, not through `snippet=` injections. Each
  class with a rule injects the file (`file="glue.h"`), and so does the module wrapper.
- The destroyed hook keeps its watched objects in a set in glue.h, not in a dynamic property.
  The hook erases its own entry.
- The `sys.modules["NeoQCPBindings"]` alias in `__init__.py` is removed. Signature lookup prints
  the same warnings with and without it, and the suite passes both ways. Nothing in the repo
  imports the top-level name.

Not converted (kept as they were):
- The `axisRect`, `xAxis`, `yAxis`, `line`, `layer` and `parentPlot` add-functions. A rule there
  would only change the signature name; the add-function already owns the object.
- `doLinkSource` and `doMoveTarget` (protected virtuals returning axis pointers).
- List returns of parts (`layerableListAt`, `elements`). A list needs a container conversion, and
  none is written yet.
- Handle returns for types that are not bound yet (`plottable(int)`, `item`, `area`, `theme`).

Tests: `python/tests/test_handles.py`, four new tests.
- `test_generic_handle_return_keeps_plot_alive` (red: `keyAxis` missing).
- `test_raw_part_return_keeps_plot_alive_and_is_invalidated` (red: `firstAxisRect` not invalidated).
- `test_added_layer_is_an_owned_object` (red: `addLayer` returned the handle wrapper).
- `test_signal_part_argument_after_removal_raises` and `test_destroyed_hook_finds_every_wrapper_at_an_address`
  pass on the baseline too. They pin behaviour, so they are not red.

Deviations from the brief:
- `test_watch_mark_is_not_a_dynamic_property` is dropped. The NeoQCP wrappers do not expose
  QObject's property API (`dynamicPropertyNames`, `property`), so the test cannot run from Python.
  The mark is a set in glue.h now, so no dynamic property exists to find.
- The signal test emits from Python. The argument is then the wrapper the test already holds, so it
  does not exercise a click from C++. A C++-emitted `plottableClick` is not covered.
- Shiboken keeps one wrapper per address. The "walk every wrapper at an address" step is not
  implemented, because there is no second wrapper to walk. The destroyed-hook test stays as a
  regression check.

Result: `pytest python/tests` on Coder, 83 passed (78 before, plus the 5 new tests).

### Fix round 1 (review of the first pass)

Contract: every bound method that returns a part, a handle of one, or a list of parts gives the
owned Python object. The plot stays alive while the object is held. The object is invalid once its
plot is freed. `python/tests/test_part_returns.py` walks the bound signatures to enforce this.

What changed from the first pass:
- The per-function rules for `firstAxisRect`, `createAxisRect` and `axisRectOf` are the same rule
  as before, now all calling `neoqcpPartToPython`. The `addLayer` handle rule is unchanged.
- `layerableAt` (single pointer) and `layerableListAt` (list, via `neoqcpPartListToPython`) now
  have rules. Before this, neither was kept alive: a stored element raised no RuntimeError after
  its plot was freed.
- Removed from the binding, because no owned object can be shown for them:
  `selectedAxes()` (empty unless an axis is selected; selection is not bound),
  `linkSource()` (null unless linked; linking is not bound),
  `doLinkSource()` and `doMoveTarget()` (protected link hooks, no Python use).
- `selectTest` and `layerableAt` have signatures that `get_signature` cannot parse (bare `QVariant*`).
  The inventory test lists them as unreadable. `layerableAt` is covered by a direct test.
- Still not converted: the `axisRect`, `xAxis`, `yAxis`, `line`, `layer` and `parentPlot` add-functions.
  They already own their object. A rule would only change the signature name.

Known gap, closed in fix round 2 (see below): a part that reaches Python only as a signal argument
(`plottableClick`, emitted from C++) had no plot keep-alive and no destroyed hook of its own.
Superseded: the first-pass note that a shiboken-side hook was the only fix. The per-type converter
in fix round 2 is that hook.
- The C++ click test (`test_a_part_from_a_cpp_click_is_invalidated_when_removed`) passes on the
  first-pass code too. It pins the invalidation behaviour, so it is not a red test.

Tests added or changed in this round:
- `test_lifetime.py`: `test_a_part_from_a_cpp_click_is_invalidated_when_removed` runs a subprocess
  that clicks a plot with `QTest.mouseClick`, stores the part from the `plottableClick` slot,
  removes the part, runs deferred deletes, and expects RuntimeError.
- `test_part_returns.py`: the inventory test and one parametrised test per covered method.
  Each checks the owned object, that it is valid until its plot is freed, and RuntimeError after.
- `test_handles.py`: removed `test_destroyed_hook_finds_every_wrapper_at_an_address`, which checked
  nothing new (shiboken keeps one wrapper per address). Removed the stray blank line.
- `glue.h`: a `simplify:` comment on the watched set (GUI-thread only; upgrade path is a mutex).

Result: `pytest python/tests` on Coder, 109 passed, exit 0.

### Fix round 2 (signal arguments keep their plot)

Contract: a part gets its plot keep-alive and its destroyed hook from its own type's converter, so a
return, a signal argument and a list element all behave the same. `installPartConverters` (run on
import) replaces the C++ pointer to Python function of each part type. glue.h has the function:
`partPointerToPython`. It takes the wrapper of the object's dynamic type from PySide, keeps the plot
alive through `owner`, and hooks the destroyed signal.

Probe facts (build-py on Coder, first-pass build):
- A plottable from `plottableClick`, stored by the caller, did not keep its plot alive. The plot was
  freed while the stored graph was held. A later use raised RuntimeError. Deterministic, see
  `test_a_held_click_part_keeps_its_plot_alive` (RED: `RESULT FREED`).
- An earlier version of the test passed for the wrong reason. The plot stayed alive through a
  `QCPAxisRect` wrapper's `__dict__` (an owner link left by the `axisRect()` add-function), not
  through the part. The test now uses the flow above, which has no such link.
- Calling `removePlottable(<plottable object>)` raises NameError in this build ("name 'NeoQCPBindings'
  is not defined" while evaluating the signature). Binding the name in `__main__` or in the module does
  not help. The cause is not pinned down. The test removes by index (`removePlottable(0)`).
- `axisClick` never reaches Python: its `QCPAxis::SelectablePart` argument does not convert. The axis
  cases are `xfail(strict=True)` with that reason.

Changes:
- glue.h: `partPointerToPython<Part>`, `installPartConverter<Part>`, and `plotOf` (owner per part; the
  plot is the root). `neoqcpPartToPython` and `neoqcpPartListToPython` are gone. Handles convert
  through the part's converter (`neoqcpHandlePartToPython` is now a null check and `pointerToPython`).
- typesystem.xml: `installPartConverters()` for 11 part types. Return rules removed for `firstAxisRect`,
  `createAxisRect`, `axisRectOf`, `layerableAt`, `layerableListAt`. Kept, because each is needed for its
  signature or for a handle: the `keyAxis`/`valueAxis` and `addLayer` handle rules, and the
  `layer()`, `parentPlot()` add-functions on QCPLayerable and `parentPlot()` on QCPLayer. (QCPLayer has
  no native `parentPlot`. For QCPLayerable, removing its add-function left no native `parentPlot`
  in Python; the cause was not pinned down.)
- `__init__.py`: calls `NeoQCPBindings.installPartConverters()` on import. The `sys.modules` alias
  removed in the first pass is back (it changes no behaviour here, but nothing is lost either).

Tests: `test_lifetime.py` now has the parametrised click test (plottable: removed / deleted; axis:
deleted, xfail), and the held-part test. `test_part_returns.py` and `test_handles.py` are unchanged; the
inventory test passes with the rules removed.

Result: `pytest python/tests` on Coder: 111 passed, 1 xfailed, exit 0.

Concerns, not fixed here:
1. `removePlottable(<object>)` raises NameError (see probe facts). Separate bug.
2. `axisClick` argument conversion. Separate bug, the axis cases are xfail until it is fixed.
3. Three add-functions remain: `parentPlot()` on QCPLayer, `parentPlot()` and `layer()` on QCPLayerable.
   They stay per function because the native signature is missing or changes.

## Step 2 coverage

Task 7 (`symlog` twin). Bound for the twin:
- `QCPScale` (value type): static factories `linear()`, `log(base)`, `symlog(threshold, base, linearScale)`;
  nested enum `Kind` (IntEnum). Already a part of `QCPAxisBase.setScale`.
- `QCPAxis.grid()`: add-function returning `QCPGrid*` (the native call returns a fluent ops handle, removed).
  Open: see the debug-build note below.
- `QCPGrid` (object type, parent-managed): setters inherited from QCPLayerable (`setVisible`) and its own
  `setSubGridVisible`. Protected members rejected: `mPen`, `mSubGridPen`, `mZeroLinePen`, `mSubGridVisible`,
  `mAntialiasedSubGrid`, `mAntialiasedZeroLine`, `mParentAxis`.
- `QCPGrid` registered in `installPartConverters` (like the other part types).
- Protected scale members rejected: `QCPAxisBase.mScale`, `mScaleKind`; `QCPColorMapped.mDataScale`;
  `QCPGraph.mL1Scale`.
- `QCPAxis` needs `glue.h` (for `neoqcpOwnedToPython`), like `QCPAxisRect`.

Tests: `symlog` in `TWINS`; the strict xfail on `test_log_axis_with_negative_values_is_quiet` removed (it passes);
`test_part_returns` classifies `QCPScale` as a value and covers `grid`.

Debug-build segfault during Task 7: `QCustomPlot.currentLayer()` crashed in an incrementally built debug tree once
`QCPAxis.grid()` was bound. A from-scratch debug build with the same options passes the full suite (175 passed,
6 xfailed) and five repeats of the grid, layers and symlog tests. Deleting the generated `NeoQCPBindings` sources of
the old tree also made it pass. The wrapper object does record `neoqcpbindings_python.h` as a dependency, so why the
old tree kept a stale wrapper is not proven.

Task 8 (`fill-between` twin). Bound for the twin and its tests:
- `QCPScatterStyle`: nested enum `ScatterShape` (IntEnum, so `QCPScatterStyle.ssDisc` works). The shape,
  size and colour constructors come with the value type. Protected `mShape` rejected.
- `QCPAxisRect.line()`: the rest of `QCPLineOptions` as keywords: `scatterStyle` (pointer, None keeps a plain
  line), `keyAxis` and `valueAxis` (`QCPAxis`, None keeps the rect's own). `pen`, `width` and `name` were
  already there.
- `QCPAxisRect.fillBetween(first, second, brush=, belowBrush=, firstComponent=, secondComponent=, name=)`:
  add-function returning None. `belowBrush` is a Python object (None means both sides use `brush`; any
  value that converts to a QBrush, such as a QColor, is accepted). Anything else raises TypeError.
  Returns None: the fill is not a bound object type.
- `QCustomPlot.plottable(index)`: add-function returning the plottable through `.get()`, like `grid()`.
- Axis click signals: `QCPAxis::SelectablePart` converter registered under the signal's name in
  `installPartConverters` (see the Task 8 fix below). The xfail on the axis click test is gone.
- Already bound and used by the twin, no change: `QCPGraph.setData`, `QCustomPlot.keyPress` (QKeyEvent),
  `QCPAxisRect.setTitle`.

Axis click fix (why the Python slot was never called). `QCustomPlot.axisClick` is declared with
`QCPAxis::SelectablePart`, an enum that QCPAxis inherits from QCPAxisBase. Shiboken can only declare an enum in
the class that owns it, so `<enum-type>` under QCPAxis is reported as "not declared" and does nothing. PySide
then looks up the argument type under the name `QCPAxis::SelectablePart`, finds no converter, and refuses the
slot. The fix registers the existing converter (for `QCPAxisBase::SelectablePart`) under that name with
`Shiboken::Conversions::registerConverterName`, in `installPartConverters`. A metatype registration by name
was tried first and was not enough.

Tests: `test_fill_between.py` (two arrow keys, other keys, the line and fill keyword options, belowBrush);
`test_pictures.py` adds `fill-between`; `test_lifetime.py` has the axis click case without xfail and a new
test that the click hands back the rect's own axis object (`is`).

Task 9 (`spectrogram` twin). Bound for the twin and its tests:
- `QCPAxisRect.colorMap(x, y, z, gradient=, dataScale=, colorBar=, dataRange=, name=)`: add-function returning
  `QCPColorMap2*`. The native call takes vectors (a copy of z), so the add-function builds the map from the arrays
  through `colorMapInPlace` (glue-buffers.h), styled the way the native call styles it. `gradient` is a
  `QCPColorGradient.GradientPreset` (`QCPColorGradient.gpViridis`), not a gradient object.
- `z` layout: a 2-D array of shape (len(x), len(y)), C order, x-major as the source reads it (`z[i, j]` belongs to
  `x[i]`, `y[j]`). A 2-D array in C order with native numbers is viewed in place (the guard holds the array).
  Any other 2-D layout (F order, transposed, strided, big-endian, int8 and the like) is copied once by numpy's
  `astype('float64', order='C')`. A flat sequence of len(x) * len(y) values is accepted, as the native call does.
  Bool, datetime64, complex, bytes are refused with TypeError; wrong ndim or shape with ValueError.
- `QCPColorMap2.setData(x, y, z)`: the same data rules. Empty input clears the map (no source, no error).
- `QCPAxisRect.colorScale()`: add-function returning `QCPColorScale*`, created on first use, like `grid()`.
- `QCPColorScale` (object type, parent-managed): `setLabel` and the inherited layout element methods.
- `QCPColorMapped.setColorScale(QCPColorScale*)`: add-function forwarding to the handle overload. The handle overload
  is dropped: `QCPHandle<QCPColorScale>` is not an instantiated smart pointer, and when it was instantiated the
  call failed with NameError on the signature's `NeoQCPBindings.QCPHandle_QCPColorScale`. The Qt property writer
  `setColorScaleRaw` is removed (a *Raw accessor, C++ only).
- `QCPColorMap2` and `QCPColorScale` registered in `installPartConverters` (part returns).
- Protected fields rejected: `QCPColorGradient` (mColorStops, mLevelCount, mNanColor, mPeriodic, mColorBuffer,
  mColorBufferInvalidated), `QCPColorMapped.mGradient`, `QCPColorScale` (mType, mDataRange, mDataScale, mGradient,
  mBarWidth, mColorAxis, mUsers).
- `QCPAxis.setScale` returns None in Python (not chainable); the twin calls it and `setLabel` in two statements.

Tests: `spectrogram` in `TWINS`; `test_numpy_data.py` has the 2-D cases (view without copy, F order and transposed
layouts give the C-order picture, strided, big-endian, refused inputs, shape mismatch, empty clears, options as
keywords, drop while resampling a 2e6-cell map). The strict xfail on the shared colour scale is gone and passes
unchanged. `test_part_returns` covers `colorMap` and `colorScale`.

The twin reproduces main.cpp's noise: the numbers `std::uniform_real_distribution` draws from `std::mt19937`
(two 32-bit words per number, low word first) come from numpy's legacy `RandomState` raw words. The first
word of `RandomState(5489)` is 3499211612, the first output of std::mt19937's default seed.

Task 10 (`inset-zoom` twin). Bound for the twin and its tests:
- `QCPAxisRect.addInset(QRectF)`: add-function returning the inset as a `QCPAxisRect`. The inset's Python object
  is owned by the plot. Owning it by the rect closed a cycle with the rect's child link: gc then crashed at
  teardown once the inset object was dropped.
- `QCPAxisRect.zoomIndicator(inset, pen=None, brush=)`: add-function returning None. `pen` is a pointer, so
  None keeps the theme's pen. The indicator is not a bound object type.
- `colorMap` takes the 2-D `z` already (Task 9). The twin passes `image.T`, x-major.
- `test_part_returns` covers `addInset`. `test_dropped_inset_frees_without_crashing_gc` is the reproducer for
  the teardown crash.

Task 11 (`annotations` twin). Bound for the twin and its tests:
- `QCP::Data`, `QCP::AxisRatio`: value types with no-argument and two-double constructors (aggregates, so the
  constructors are added). Their copy constructors are removed: shiboken default-builds a local for them.
- `QCPConnector`: value type. `arc(bend)` and `curve(start, end)` bound as they are. `elbow`, `arms` and `bracket`
  take plain pixel numbers (add-functions, static). The `std::optional` angle of `bracket` is two overloads.
- `QCPLineEnding`: value type with `EndingStyle` (IntEnum). Default and style constructors are native.
- `QCPTextStyle`: value type. Constructors with keywords `pen`, `brush`, `padding`, a copy constructor and `==`
  (by-value add-functions; the native copy and `==` need a default-built local shiboken cannot make).
- `QCPAxisRect.text(at, text, style=)` and `annotation(target, at, text, connector=, pen=, head=, shrink=, textStyle=)`:
  add-functions returning `QCPItemText*` and `QCPItemAnnotation*`. Both items are owned by the plot (as `addInset`).
  `shrink` is a number of pixels.
- `QCPAxisRect.setFrame(ticks=, grid=)`: add-function over `QCPFrameOptions`.
- `QCPItemText`, `QCPItemAnnotation`: object types (`draw` removed). `glyphSize` stays unbound: it is protected in
  both C++ classes, so Python must not reach it. `setTextStyle` (annotation), `setTitle(text, style)` (axis rect) and
  `QCPItemText.setPosition` are restored as by-value add-functions.
- All seven `QCP::Position` forms build from Python and come back as getters through `positionToPython`
  (`glue-buffers.h`). A tuple is refused with TypeError.
- Item positions and anchors are value handles, `QCPItemPositionOps` and `QCPItemAnchorOps`, not object wrappers.
  Their C++ classes are not QObjects, so the destroyed-hook used for parts cannot invalidate them. A handle reads
  as the library's own default when its item is gone. `asPosition()`, `asAnchor()`, `set(position)` are bound.
  `AnchorOffset` takes another item's anchor, so an item can sit relative to another item.
- Copy constructors of the value types take a Python object, not a `const&`. A by-value copy constructor
  made shiboken drop every other constructor overload of the class.
- Protected members of the new classes are rejected (`mText`, `mConnector`, `mInverted`, ...), as the surface test requires.

Tests: `annotations` in `TWINS`; `test_annotations.py` (each of the fourteen connector styles set and read back, text
and head kept, position type refused, a dropped annotation with gc); `test_part_returns.py` covers `text` and
`annotation`.
