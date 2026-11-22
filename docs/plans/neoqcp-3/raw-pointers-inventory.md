# Raw pointer inventory — the public user API

State of branch `neoqcp-3.0` at `3da94b20`. Facts only, `file:line`. No code changes in this task.

Scope: every `public` or `protected` member of an exported (`QCP_LIB_DECL`) class, and every `*Ops`
class, that returns a NeoQCP object by

- raw pointer (`T*`) or raw list (`QList<T*>`, `const QList<T*>&`), or
- plain `QCPHandle<T>` where `T` declares `OpsFor` (a fluent ops class exists).

Access is read from the header's actual `public:` / `protected:` / `private:` section, not from the
name. Private members are not listed (`QCPItemTracer::graphRaw`, `QCPItemZoomIndicator::insetRaw`,
`QCPLayerable::parentPlotRaw/layerRaw/themeRaw`, `QCPBars::barsGroupRaw/barBelowRaw/barAboveRaw`,
`QCPArea::systemsRaw/systemRaw`, `QCPLayer::childrenRaw`, `QCPAxisRect::FillFrame` helpers, ...).

`callers` = call sites matched on `.name(` / `->name(` in each tree, so declarations and bare
in-class calls are not counted: `src/examples/docs/tests`. `≈` marks a name shared with another
function or a member variable, where the number is an upper bound.

Category key: **A** plain-handle getter blocked by including the header that completes the type,
**B** virtual getter, **C** take (ownership moved to the caller), **D** non-`QObject` part (no handle
can watch it), **E** protected raw helper for the library's hot paths, **F** other.

Where a fluent type is proposed it is `qcp::HandleFor<T>` (see `src/handle-ops.h:49`), which is
`T::OpsFor<T>` when `T` declares it.

---

## 1. Getters and other returns

### 1.1 Plain `QCPHandle<T>` where `T` has a fluent ops class

| id | file:line | access | signature | cat | proposed | callers |
|---|---|---|---|---|---|---|
| H01 | `src/axis/axis.h:277` | public | `QCPHandle<QCPAxisRect> axisRect() const` | A | `qcp::HandleFor<QCPAxisRect>` | 17/74/215/1264 |
| H02 | `src/items/item.h:177` | public | `QCPHandle<QCPAxisRect> axisRect() const` (position) | F | `qcp::HandleFor<QCPAxisRect>` — the rect header does not include `item.h`, so no cycle; define in `item.cpp` | 17/74/215/1264 |
| H03 | `src/items/item.h:306` | public | `QCPHandle<QCPAxisRect> clipAxisRect() const` | F | `qcp::HandleFor<QCPAxisRect>`, same | 2/0/1/15 |
| H04 | `src/items/item-tracer.h:103` | public | `QCPHandle<QCPGraph> graph() const` | F | `qcp::HandleFor<QCPGraph>` — the header includes `plottable-graph.h:33`, so no cycle | 0/0/0/0 |
| H05 | `src/layoutelements/layoutelement-legend.h:61` | public | `QCPHandle<QCPLegend> parentLegend() const` | F | `qcp::HandleFor<QCPLegend>` — ops class is later in the same header, define out of line | 4/0/0/6 |
| H06 | `src/layoutelements/layoutelement-axisrect.h:212` | public | `QCPHandle<QCPAxis> rangeDragAxis(Qt::Orientation)` | F | `qcp::HandleFor<QCPAxis>` — `axis.h` is included at `:29` | 2/0/0/3 |
| H07 | `src/layoutelements/layoutelement-axisrect.h:213` | public | `QCPHandle<QCPAxis> rangeZoomAxis(Qt::Orientation)` | F | `qcp::HandleFor<QCPAxis>` | 2/0/0/3 |
| H08 | `src/layoutelements/layoutelement-axisrect.h:360` | public | `QCPHandle<QCPAxisRect> addInset(const QRectF&)` | F | `qcp::HandleFor<QCPAxisRect>` — define in `axisrect-shortcuts.h` | 0/2/2/44 |
| H09 | `src/plottables/plottable-bars.h:87` | public | `QCPHandle<QCPBars> bars(int) const` | F | `qcp::HandleFor<QCPBars>` — ops class is later in the same header | 1/0/1/12 |
| H10 | `src/plottables/plottable-bars.h:225` | public | `QCPHandle<QCPBarsGroup> barsGroup() const` | F | `qcp::HandleFor<QCPBarsGroup>` — ops class is later in the same header | 1/0/0/17 |
| H11 | `src/plottables/plottable-bars.h:234` | public | `QCPHandle<QCPBars> barBelow() const` | F | `qcp::HandleFor<QCPBars>` | 0/0/0/10 |
| H12 | `src/plottables/plottable-bars.h:239` | public | `QCPHandle<QCPBars> barAbove() const` | F | `qcp::HandleFor<QCPBars>` | 0/0/0/7 |
| H13 | `src/plottables/plottable.h:302` | public | `QCPHandle<QCPPlottableGroup> group() const` | A | `qcp::HandleFor<QCPPlottableGroup>` — `plottable-group.h` includes `plottable.h` | 1/2/3/13 |
| H14 | `src/plottables/plottable-group.h:94` | public | `QCPHandle<QCPPlottableGroup> group() const` (legend item) | F | `qcp::HandleFor<QCPPlottableGroup>` — the header says "defined below this one" at `:93` | 1/2/3/13 |
| H15 | `src/polar/radialaxis.h:133` | public | `QCPHandle<QCPPolarAxisAngular> angularAxis() const` | F | `qcp::HandleFor<QCPPolarAxisAngular>` — `angularaxis.h` does not include `radialaxis.h`, so no cycle | 0/0/0/0 |
| H16 | `src/core.h:468` | public | `QCPHandle<QCPGraph> graph(int) const` | F | `qcp::HandleFor<QCPGraph>` — define in `core.cpp` | 0/0/0/0 |
| H17 | `src/core.h:469` | public | `QCPHandle<QCPGraph> graph() const` | F | `qcp::HandleFor<QCPGraph>` | 0/0/0/0 |
| H18 | `src/data-locator.h:28` | public | `QCPHandle<QCPPlottable> plottable() const` | F | `qcp::HandleFor<QCPPlottable>` — already out of line (`data-locator.cpp`) | 0/2/11/83 |
| H19 | `src/data-locator.h:29` | public | `QCPHandle<QCPPlottable> hitPlottable() const` | F | `qcp::HandleFor<QCPPlottable>` | 0/0/0/6 |
| H20 | `src/layer.h:318` | public | `QCPHandle<QCPLayerable> parentLayerable() const` | F | `qcp::HandleFor<QCPLayerable>` — `handle-ops.h` is included at `:41` | 0/0/0/3 |

Only H01 and H13 are include cycles in the strict sense: `layoutelement-axisrect.h` includes
`axis.h`, and `plottable-group.h` includes `plottable.h`, so the completing header cannot be included
back. The other "plain for an include cycle" entries in `docs/concepts.md:122-126` are
declaration-order cases: the ops class is complete in a header the declaration already includes
(`item-tracer.h` includes `plottable-graph.h`; `axisrect.h` includes `axis.h`), later in the same
header, or reachable from the `.cpp`. An out-of-line definition can return the fluent type in all of
them.

### 1.2 Raw pointer returns

| id | file:line | access | signature | cat | proposed | callers |
|---|---|---|---|---|---|---|
| R01 | `src/axis/axis-base.h:189` | public | `QList<QCPAxisBase*> identityFollowers() const` | F | `QList<QCPHandle<QCPAxisBase>>` (no ops class for the base) | 1/0/0/0 |
| R02 | `src/axis/axis-base.h:191` | public | `QList<QCPAxisBase*> linkedFollowers() const` | F | `QList<QCPHandle<QCPAxisBase>>` | 1/0/0/0 |
| R03 | `src/axis/axis-base.h:199` | public | `virtual QCPAxisBase* linkSource() const` | B | `QCPHandle<QCPAxisBase>`; the covariant overrides at `axis.h:407` cannot return `QCPHandle<QCPAxis>` | 13/0/0/52 |
| R04 | `src/axis/axis-base.h:203` | public | `virtual QCPAxisBase* moveTarget() const` | B | `QCPHandle<QCPAxisBase>` | 7/0/1/2 |
| R05 | `src/axis/axis-base.h:206` | public | `virtual QCPArea* area() const` | B | `QCPHandle<QCPArea>` | 37/0/17/41 ≈ |
| R06 | `src/axis/axis-base.h:325` | protected | `QList<QCPPlottable*> plottablesRaw() const` | E | keep; the public `plottables()` at `:193` returns handle lists | 7/0/0/0 |
| R07 | `src/axis/axis.h:279` | public | `QCPArea* area() const override` | B | `QCPHandle<QCPArea>` | 37/0/17/41 ≈ |
| R08 | `src/axis/axis.h:317` | public | `QCPLabelRenderer* labelRenderer() const` | D | not a `QObject`; stays raw or `std::shared_ptr` | 2/0/6/1 |
| R09 | `src/axis/axis.h:407` | public | `QCPAxis* linkSource() const override` | B | `QCPHandle<QCPAxisBase>` at the base; the covariant type is what a handle cannot express | 13/0/0/52 |
| R10 | `src/axis/axis.h:410` | public | `QCPAxis* moveTarget() const override` | B | `QCPHandle<QCPAxisBase>` | 7/0/1/2 |
| R11 | `src/coordinate-system.h:138` | protected | `QCPArea* areaRaw() const` | E | keep (per-point hot path) | 12/0/0/0 |
| R12 | `src/coordinate-system.h:140` | protected | `QCPAxisBase* keyAxisRaw() const` | E | keep | 12/0/0/0 |
| R13 | `src/coordinate-system.h:141` | protected | `QCPAxisBase* valueAxisRaw() const` | E | keep | 12/0/0/0 |
| R14 | `src/coordinate-system.h:150` | protected | `QList<QCPPlottable*> plottablesRaw() const` | E | keep | 7/0/0/0 |
| R15 | `src/items/item.h:158` | public | `QCPItemAnchor* parentAnchor() const` | D | `QCPItemAnchor` is not a `QObject` | 0/0/0/10 |
| R16 | `src/items/item.h:160` | public | `QCPItemAnchor* parentAnchorX() const` | D | not a `QObject` | 9/0/0/3 |
| R17 | `src/items/item.h:162` | public | `QCPItemAnchor* parentAnchorY() const` | D | not a `QObject` | 9/0/0/3 |
| R18 | `src/items/item.h:365` | public | `const QCPItemPosition* firstPosition() const` | D | not a `QObject` | 1/0/1/2 |
| R19 | `src/items/item.h:375` | public | `QList<QCPItemPosition*> positions() const` | D | not a `QObject` | 10/0/2/37 |
| R20 | `src/items/item.h:377` | public | `QList<QCPItemAnchor*> anchors() const` | D | not a `QObject` | 1/0/0/5 |
| R21 | `src/items/item.h:379` | public | `QCPItemPosition* position(const QString&) const` | D | not a `QObject` | 9/0/6/3 ≈ |
| R22 | `src/items/item.h:380` | public | `QCPItemAnchor* anchor(const QString&) const` | D | not a `QObject` | 0/0/2/1 |
| R23 | `src/items/item.h:87` | protected | `virtual QCPItemPosition* toQCPItemPosition()` | D | not a `QObject`; the virtual is a downcast hook | 1/0/0/0 |
| R24 | `src/items/item.h:224` | protected | `QCPItemPosition* toQCPItemPosition() override` | D | same | 1/0/0/0 |
| R25 | `src/items/item.h:493` | protected | `QCPItemPosition* createPosition(const QString&)` | E | keep (owner of the position) | 29/0/8/13 ≈ |
| R26 | `src/items/item.h:494` | protected | `QCPItemAnchor* createAnchor(const QString&, std::function<QCP::Position()>)` | E | keep | 38/4/20/4 ≈ |
| R27 | `src/items/item.h:521` | protected | `QCPArea* clipAreaRaw() const` | E | keep; public `clipArea()` returns a handle | 5/0/0/0 |
| R28 | `src/items/item.h:522` | protected | `QCPAxisRect* clipAxisRectRaw() const` | E | keep | 7/0/0/0 |
| R29 | `src/layout.h:209` | public | `Q_INVOKABLE virtual QCPLayoutElement* takeAt(int)` | C | stays raw by contract; a handle cannot give the element away | 0/0/0/6 |
| R30 | `src/layout.h:224` | protected | `virtual QList<QCPLayoutElement*> elementsRaw(bool) const override` | E | keep | 11/0/0/0 |
| R31 | `src/layout.h:226` | protected | `virtual QCPLayoutElement* elementAtRaw(int) const` | E | keep | 13/0/0/0 |
| R32 | `src/layout.h:315` | public | `QCPLayoutElement* takeAt(int) override` (grid) | C | stays raw | 0/0/0/6 |
| R33 | `src/layout.h:341` | protected | `QCPLayoutElement* elementAtRaw(int) const override` | E | keep | 13/0/0/0 |
| R34 | `src/layout.h:403` | public | `QCPLayoutElement* takeAt(int) override` (inset) | C | stays raw | 0/0/0/6 |
| R35 | `src/layout.h:416` | protected | `QCPLayoutElement* elementAtRaw(int) const override` | E | keep | 13/0/0/0 |
| R36 | `src/layoutelements/layoutelement-legend.h:112` | protected | `QCPLegendItem::legend() const` | E | keep; `parentLegend()` returns a handle | 0/0/0/0 |
| R37 | `src/layoutelements/layoutelement-legend.h:307` | public | `QCPLayoutElement* takeAt(int) override` (legend) | C | stays raw | 0/0/0/6 |
| R38 | `src/layoutelements/area.h:157` | protected | `virtual QCPCoordinateSystem* createSystem(QCPAxisBase*, QCPAxisBase*) = 0` | E | keep; a protected virtual factory, not a user getter | 6/0/8/11 |
| R39 | `src/layoutelements/area.h:161` | protected | `virtual QList<QCPAxisBase*> allAxesRaw() const` | E | keep | 8/0/3/0 |
| R40 | `src/layoutelements/area.h:191` | free fn | `QCP_LIB_DECL QCPCoordinateSystem* qcpSystemOfAxes(QCPAxis*, QCPAxis*)` | F | `QCPHandle<QCPCoordinateSystem>`; 3 call sites, all in `src` | 3/0/0/0 |
| R41 | `src/layoutelements/layoutelement-axisrect.h:402` | protected | `QCPCoordinateSystem* createSystem(...) override` | E | keep | 6/0/8/11 |
| R42 | `src/layoutelements/layoutelement-axisrect.h:454` | protected | `QList<QCPAxisBase*> allAxesRaw() const override` | E | keep | 8/0/3/0 |
| R43 | `src/polar/polar-area.h:92` | public | `QList<QCPPolarGraph*> graphs() const` | F | `QList<QCPHandle<QCPPolarGraph>>` | 0/3/3/12 |
| R44 | `src/polar/polar-area.h:105` | public | `QCPCoordinateSystem* systemToAddTo()` | F | `QCPHandle<QCPCoordinateSystem>`, or make it protected: only `add<T>` uses it | 4/0/1/0 |
| R45 | `src/polar/polar-area.h:133` | protected | `QList<QCPAxisBase*> allAxesRaw() const override` | E | keep | 8/0/3/0 |
| R46 | `src/polar/polar-area.h:151` | protected | `QCPCoordinateSystem* createSystem(...) override` | E | keep | 6/0/8/11 |
| R47 | `src/polar/angularaxis.h:96` | public | `QCPPolarArea* area() const override` | B | `QCPHandle<QCPPolarArea>` | 37/0/17/41 ≈ |
| R48 | `src/polar/angularaxis.h:249` | protected | `QCPPolarArea* polarArea() const` | E | keep | 43/0/5/82 ≈ |
| R49 | `src/polar/radialaxis.h:130` | public | `QCPPolarArea* area() const override` | B | `QCPHandle<QCPPolarArea>` | 37/0/17/41 ≈ |
| R50 | `src/polar/radialaxis.h:270` | protected | `QCPPolarArea* polarArea() const` | E | keep | 43/0/5/82 ≈ |
| R51 | `src/plottables/plottable.h:204` | public | `QCPSelectionDecorator* selectionDecorator() const` | D | not a `QObject` | 0/0/1/16 |
| R52 | `src/plottables/plottable.h:250` | public | `virtual QCPPlottableInterface1D* interface1D()` | D | not a `QObject` | 30/1/1/4 |
| R53 | `src/plottables/plottable.h:356` | protected | `static QCPAxisRect* axisRectOf(const QCPAxis*)` | E | keep | 29/0/0/0 ≈ |
| R54 | `src/plottables/plottable.h:360` | protected | `QCPAxis* keyAxisRaw() const` | E | keep | 248/0/10/1 ≈ |
| R55 | `src/plottables/plottable.h:361` | protected | `QCPAxis* valueAxisRaw() const` | E | keep | 122/0/9/1 ≈ |
| R56 | `src/plottables/plottable.h:363` | protected | `QCPCoordinateSystem* systemRaw() const` | E | keep | 22/0/0/0 |
| R57 | `src/plottables/plottable.h:368` | protected | `virtual QList<QCPLayer*> dependentLayersRaw() const` | E | keep | 7/0/0/0 |
| R58 | `src/plottables/plottable-graph.h:80` | public | `QCPMultiDataSource* dataSource() const` | D | data source, not a `QObject` | 5/0/21/84 ≈ |
| R59 | `src/plottables/plottable-graph.h:83` | public | `const QCPMultiDataSource* drawnDataSource() const` | D | same | 4/0/0/0 |
| R60 | `src/plottables/plottable-graph.h:276` | public | `QCPPlottableInterface1D* interface1D() override` | D | not a `QObject` | 30/1/1/4 |
| R61 | `src/plottables/plottable-errorbar.h:182` | public | `QCPPlottableInterface1D* interface1D() override` | D | same | 30/1/1/4 |
| R62 | `src/plottables/plottable1d.h:97` | public | `virtual QCPPlottableInterface1D* interface1D() override` | D | same | 30/1/1/4 |
| R63 | `src/plottables/plottable1d.h:121` | protected | `const DataType* dataAt(int) const` | E | keep; `DataType` is the container's element | 13/0/1/0 |
| R64 | `src/plottables/plottable-intervals.h:70` | public | `QList<QCPLayer*> dependentLayersRaw() const override` | F | `QList<QCPHandle<QCPLayer>>`; it is `public` here while the base's is `protected` | 7/0/0/0 |
| R65 | `src/plottables/plottable-intervals.h:151` | public | `QCPPlottableInterface1D* interface1D() override` | D | not a `QObject` | 30/1/1/4 |
| R66 | `src/plottables/plottable-colormap.h:135` | public | `QCPColorMapData* data() const` | D | not a `QObject` | 273/9/69/536 ≈ |
| R67 | `src/plottables/plottable-colormap2.h:53` | public | `QCPDataSource2D* dataSource() const` | D | not a `QObject` | 5/0/21/84 ≈ |
| R68 | `src/plottables/plottable-histogram2d.h:75` | public | `const QCPDataSource* dataSource() const` | D | same | 5/0/21/84 ≈ |
| R69 | `src/plottables/plottable-histogram.h:61` | public | `const qcp::algo::Histogram1D* histogram() const` | D | algorithm result, not a `QObject` | 0/0/0/85 ≈ |
| R70 | `src/layer.h:184` | protected | `QCPPainter* painterSlice(const QCPPainter&)` | D | painter, not a `QObject` | 6/0/0/0 |
| R71 | `src/theme.h:76` | public | `static QCPTheme* light(QObject* parent)` | F | returns an owned object (`parent` takes it); a handle would need the owner to keep it | 0/0/0/0 |
| R72 | `src/theme.h:77` | public | `static QCPTheme* dark(QObject* parent)` | F | same | 0/0/0/0 |
| R73 | `src/axis/labelrenderer.h:65` | public | `static QCPLabelRenderer* defaultRenderer()` | D | not a `QObject` | 15/0/2/5 |
| R74 | `src/axis/latexlabelrenderer.h:23` | public | `static QCPLatexLabelRenderer* instance()` | D | not a `QObject` | 0/0/0/0 |

Row count: 20 plain-handle rows + 74 raw-pointer rows = **94 rows**.

### 1.3 `*Ops` classes

No `*Ops` class declares a getter that returns a raw pointer or a plain handle. Their only pointer
methods are the fluent setters listed in table 2 (`QCPPlottableOps::setAxisRect/setAxes`,
`QCPAxisOps::linkTo`, ...), which take the pointer as an argument.

---

## 2. Public setters and functions taking `T*` or `QList<T*>`

Count only; the controller decides the scope. A handle form means the parameter becomes
`QCPHandle<T>` (or `qcp::HandleFor<T>` where the fluent type is wanted) and the setter checks it once,
the way `QCPItemTracerOps::setGraph` (`src/items/item-tracer.h:225`) already does.

| group | functions | examples | a handle form would be |
|---|---|---|---|
| `QCustomPlot` ownership | 13 | `setSelectionRect`, `setTheme`, `removePlottable`, `removePlottableGroup`, `removeGraph`, `removeItem`, `hasPlottable`, `hasItem`, `setCurrentLayer`, `addLayer(QCPLayer* otherLayer)`, `removeLayer`, `moveLayer`, `addGraph(QCPAxis*, QCPAxis*)` | `QCPHandle<T>`; the remove/has family already reads a handle's `get()` and would drop the null check the caller repeats |
| `QCPPlottable` wiring | 9 | `setKeyAxis`, `setValueAxis`, `setSystem`, `setSelectionDecorator`, `addDependent`, `removeDependent`, `setPipelineScheduler`, `addToLegend`, `removeFromLegend` | `QCPHandle<QCPAxis>` / `QCPHandle<QCPCoordinateSystem>` / `QCPHandle<QCPLegend>`; `addDependent` takes a `QCPLayerable*` whose ops are charted |
| `QCPPlottableOps` | 2 | `setAxisRect(QCPAxisRect*)`, `setAxes(QCPAxis*, QCPAxis*)` | fluent setters are the odd ones out: everything else on the ops class takes values only |
| `QCPAxisRect` range drag/zoom | 7 | `setRangeDragAxes(QCPAxis*, QCPAxis*)`, `setRangeDragAxes(QList<QCPAxis*>)`, `setRangeDragAxes(QList<QCPAxis*>, QList<QCPAxis*>)` and the three `setRangeZoomAxes`; `removeAxis(QCPAxis*)` | `QCPHandle<QCPAxis>` and `QList<QCPHandle<QCPAxis>>`; this is the largest remaining `QList<T*>` surface in the setter API |
| `QCPAxisBase` / `QCPAxis` | 4 | `linkTo(QCPAxisBase*)`, `setLabelRenderer(QCPLabelRenderer*)`, `setScaleRatio(const QCPAxis*)` | `QCPHandle<QCPAxisBase>`; `setScaleRatio` only reads |
| `QCPItemPosition` | 7 | `setParentAnchor`, `setParentAnchorX`, `setParentAnchorY`, `setAxes`, `setAxisRect`, `setSystem`, `setArea` | `QCPHandle<QCPItemAnchor>` is impossible (anchors are not `QObject`s); the axis/rect/system/area four take `QCPHandle<...>` |
| `QCPItem` | 2 | `setClipAxisRect(QCPAxisRect*)`, `setClipArea(QCPArea*)` | `QCPHandle<QCPAxisRect>` / `QCPHandle<QCPArea>` |
| `QCPItemTracer` | 1 | `setGraph(QCPGraph*)` | the ops twin `setGraph(const QCPHandle<QCPGraph>&, int)` already exists at `:225`; the raw one is the twin that should go |
| `QCPLayout` family | 8 | `take(QCPLayoutElement*)`, `remove(QCPLayoutElement*)`, `addElement(QCPLayoutElement*)` (grid and inset, 3 overloads) | `QCPHandle<QCPLayoutElement>` for `take`/`remove`; `addElement` takes ownership, so the handle should be transferable |
| `QCPLegend` | 2 | `addItem(QCPLegendItem*)`, `removeItem(QCPLegendItem*)` | `QCPHandle<QCPLegendItem>` |
| `QCPBarsGroup` / `QCPBars` | 5 | `insert(int, QCPBars*)`, `remove(QCPBars*)`, `setBarsGroup(QCPBarsGroup*)`, `moveBelow(QCPBars*)`, `moveAbove(QCPBars*)` | `QCPHandle<QCPBars>` / `QCPHandle<QCPBarsGroup>`; fluent twins exist on the ops classes (`:379`, `:389`, `:400`) |
| `QCPColorMap` / `QCPColorMapped` | 3 | `setData(QCPColorMapData*)`, `setColorScale(QCPColorScale*)`, `setSystem(QCPCoordinateSystem*)` | `QCPHandle<QCPColorScale>`; `QCPColorMapData` and systems are the two that cannot be handles |
| `QCPErrorBars` / `QCPIntervals` / `QCPPlottableGroup` | 5 | `setDataPlottable(QCPPlottable*)`, `addToLegend(QCPLegend*)`, `removeFromLegend(QCPLegend*)`, `addMember(QCPPlottable*)`, `removeMember(QCPPlottable*)` | `QCPHandle<QCPPlottable>` / `QCPHandle<QCPLegend>` |
| `QCPPolarArea` / graph / grid | 4 | `addRadialAxis(QCPPolarAxisRadial*)`, `removeRadialAxis(...)`, `QCPPolarGraph::setSystem`, `QCPPolarGrid::setRadialAxis` | `QCPHandle<QCPPolarAxisRadial>` |
| `QCPDataLocator` | 2 | `setPlottable(QCPPlottable*)`, `locateAtKey(QCPPlottable*, ...)` | `QCPHandle<QCPPlottable>` |
| `QCPAlignmentGroup` | 5 | `create(const QList<QCPLayoutElement*>&)`, `add`, `remove`, `marginFor`, `edgeMoved` | `QList<QCPHandle<QCPLayoutElement>>`; the group outlives its members, which is exactly what a handle expresses |
| `QCPLabelRenderer` statics | 4 | `setDefaultRenderer(QCPLabelRenderer*)`, `measureWith(const QCPLabelRenderer*)`, `drawWith`, `elideWith` | not `QObject`s; stays raw |

`Q_PROPERTY` declarations keep their pointer type (19 declarations, e.g. `Q_PROPERTY(QCPAxisRect*
clipAxisRect ...)` at `src/items/item.h:288`, `Q_PROPERTY(QCPGraph* graph ...)` at
`src/items/item-tracer.h:53`). Qt's property system needs the pointer type, as
`docs/concepts.md:136` already says; `QObject::property()` stays the escape hatch.
Signals likewise keep `T*` (`docs/concepts.md:135`).

---

## 3. Out of scope, for the record

Returns that are raw but not a NeoQCP object, so no handle can exist and the brief's `T` does not
apply: `QCPColorMapData::rawData()` (`src/plottables/plottable-colormap.h:61`, `:63`, `double*`),
`dataSourceIdentity()` (`const void*`, `src/drawable.h:111` and its overrides),
`QCPPipelineScheduler::browserPool()` (`QThreadPool*`), `QCPAbstractPaintBuffer::startPainting()`
(`QCPPainter*`), the RHI getters in `src/painting/`, the `rawX()`/`rawKeyData()` buffers in
`src/datasource/`, and `QCPHandle::get()` (`src/handle.h:93`), which is the handle's whole point.

Internal, non-exported classes are not listed either: `QCPWaterfallDataAdapter::source()`
(`src/plottables/plottable-waterfall.h:15`), `QCPColorMapData`, the `QCPMultiDataSource` family,
`QCPLabelPainter`'s `CachedLabel`.
