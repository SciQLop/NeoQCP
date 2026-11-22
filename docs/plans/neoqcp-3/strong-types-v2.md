# Strong types v2: the public user API

Input: `strong-type-candidates.md` (written at milestone 3, line numbers stale). This file re-checks every
row at HEAD `4041a5cd`, adds what that inventory missed, and proposes batches. Read-only research: nothing
here is decided yet. Call-site counts are rough greps, written `src/examples/snippets/tests`.

The goal: strong types across the whole public user API, not only the key/value pairs. The project forbids
deprecated twins and forwarders, so a typed signature **replaces** the bare one.

## 1. The type family that exists today

| type | what it means | header | how users write it |
| --- | --- | --- | --- |
| `QCP::Data{x, y}` | a point in plot coordinates (key, value) | src/coords.h:48 | `QCP::Data{1.5, 2}` |
| `QCP::Pixels{x, y}` | a point in widget pixels | src/coords.h:55 | `QCP::Pixels{10, 20}` |
| `QCP::AxisRatio{x, y}` | a point as a fraction of the axis rect (0,0 top left) | src/coords.h:62 | `QCP::AxisRatio{0.5, 0}` |
| `QCP::PixelOffset{dx, dy}` | a displacement in pixels | src/coords.h:69 | `QCP::PixelOffset{5, -3}` |
| `QCP::PixelLength{px}` | a distance in pixels (radius, arm, shrink); unary minus only | src/coords.h:77 | `30_px`, `-5_px` (`using namespace QCP::Literals`) |
| `QCP::AnchorOffset` | pixels relative to an item anchor | src/coords.h:90 | `anchor + QCP::PixelOffset{5, 0}` |
| `QCP::DataOffset` | a data point with a pixel offset riding on it | src/coords.h:99 | `QCP::Data{1, 2} + QCP::PixelOffset{0, -10}` |
| `QCP::DataXRatioY` / `QCP::RatioXDataY` | data on one axis, rect fraction on the other (spans) | src/coords.h:106 / :113 | `QCP::DataXRatioY{3, 0}` |
| `QCP::Position` | `std::variant` of the seven above | src/coords.h:120 | any of them, passed to `set()`, `text()`, `annotation()`, `ellipse()`, the drawing context |
| `QCPTransform` / `QCPRatioTransform` | snapshot mappers between the spaces (not values) | src/coords.h:320 / :408 | `transform.map(...)` |
| `QCPRange{lower, upper}` | a 1-D interval; the constructor **normalizes** (swaps an inverted pair) | src/axis/range.h:31 | `QCPRange{0, 10}`, or `{0, 10}` where a `QCPRange` is expected |
| `QCPDataRange{begin, end}` | an index range into a data container | src/selection.h | `QCPDataRange(0, 10)` |
| `QCPScale` | the axis scale value type | src/axis/scale.h | `QCPScale::linear()`, `QCPScale::log(10)` |
| `QCPTextStyle` | font, colour, box, alignment, `rotationDegrees` (double), `padding` (`QMarginsF`) | src/painting/draw-context.h:47 | designated init `{.font = f, .rotationDegrees = 45}` |
| options structs | `QCPLineOptions`, `QCPFillOptions`, `QCPShapeOptions`, `QCPAnnotationOptions` (uses `PixelLength shrink`), `QCPColorMapOptions`, `QCPAxisRectGridOptions` | src/layoutelements/layoutelement-axisrect.h:102-170, axisrect-grid.h:27 | designated init |
| `QCPGraph::Fill`, `QCPGraph::ErrorBars` | per-component decorations, already structs | src/plottables/plottable-graph.h:203 / :222 | returned by getters only today |
| `QCPConnector` | connector path value; angles are bare `double` degrees, counter-clockwise, y-up | src/items/connector.h:36 | `QCPConnector::elbow(90, 0, 4_px)` |
| `QCPNumberRange`, `QCPNumbersOnly`, `QCPColumns` | concepts for data inputs (not value types) | src/data-adapters.h:137 | any range of numbers |

What the family lacks: a 1-D length in data or ratio units, an angle, a duration, a fraction, a grid cell
(key index, value index), and a rect in ratio space.

`PixelLength` already sits in a `Q_PROPERTY` (`QCPItemAnnotation::shrink`, src/items/item-annotation.h:42),
so a typed property is a known pattern.

## 2. The milestone-3 inventory at HEAD

34 rows (the old D3 row splits in two). Status: **done** 5, **open** 29 (18 worth typing, 11 not), **gone** 0.

"Ops" = a fluent `*Ops` setter forwards the same arguments, so the type fixes both at once.

### A. Key vs value vs pixels

| # | signature at HEAD | file:line | status | proposed type | Ops | call sites |
| --- | --- | --- | --- | --- | --- | --- |
| A1 | `QCPItemPosition::setCoords(double key, double value)` | src/items/item.h:195 | **done** in part: `set(QCP::Position)` exists (item.h:208). The bare form and 23 Ops `(key, value)` setters remain: see N1-N11 | `QCP::Position` | yes (N1-N10) | 96/20/51/431 |
| A2 | `setTypeX/setTypeY(PositionType)` | src/items/item.h:190 | **done** (`DataXRatioY`, `RatioXDataY`) | — | no | 14/2/2/36 |
| A3 | `QCPAxis::coordToPixel(double)` / `pixelToCoord(double)` | src/axis/axis.h:404 / :403 | **done** for the typed path (`QCPTransform`). The 1-D axis form stays: hot internal path, a scalar type there is noise | — | no | 187/0/8/714 |
| A4 | `QCPAxisBase::setRange(double lower, double upper)` | src/axis/axis-base.h:145 | open | reuse `QCPRange` (drop the pair; `setRange({0, 10})`). Inversion is already handled: `QCPRange` normalizes | yes (axis.h:709, angularaxis.h:322, radialaxis.h:353) | ~23/39/105/1700 |
| A5 | `QCPAxisBase::moveRange(double diff)` | src/axis/axis-base.h:163 | open, **not worth**: one meaning (data delta); pixel panning is `panByPixels` | — | no | 2/1/0/7 |
| A6 | `QCPAxis::setScaleRatio(const QCPAxis*, double ratio)` | src/axis/axis.h:397 | open, **not worth**: 3 call sites, the other axis is named | — | no | 2/0/1/0 |
| A7 | `QCPAxisRect::setRangeDragAxes(QCPAxis* h, QCPAxis* v)` / `setRangeZoomAxes(h, v)` | src/layoutelements/layoutelement-axisrect.h:203 / :206 | open | no new type: delete the pair; the `QList<QCPAxis*>` overload (:204, :207) deduces orientation from each axis | no | 13/0/2/7 |
| A8 | `QCPAxisRect::setRangeZoomFactor(double h, double v)` | layoutelement-axisrect.h:212 | open | `setRangeZoomFactor(Qt::Orientation, double)`, mirroring the getter `rangeZoomFactor(Qt::Orientation)` | single-factor only (:544) | 3/0/0/0 for the pair |
| A9 | `QCPColorMapData::setRange(const QCPRange& keyRange, const QCPRange& valueRange)` | src/plottables/plottable-colormap.h:73 | open | `QCP::Extent{QCPRange key, value}` (designated init) | no | few |
| A10 | `QCPColorMapData::setSize(int, int)` / `setCell(int, int, double)` / `setAlpha(int, int, uchar)` | plottable-colormap.h:70 / :77 / :78 | open | `QCP::Cell{int key, value}` for index and size | no | setCell+setAlpha 9/0/6/98 |
| A11 | `QCPHistogram2D::setBins(int keyBins, int valueBins)` | src/plottables/plottable-histogram2d.h:80 | open | `QCP::Cell` (same pair) | yes (:253) | 8/0/5/58 (with 1-D `setBins`) |
| A12 | `QCPPolarAxisAngular/Radial::coordToPixel(double angle, double radius)` | src/polar/angularaxis.h:211, radialaxis.h:229 | **done** for the typed path (`qcp::transform::Polar` in `QCPTransform`); axis form kept like A3 | — | no | small |
| A13 | `QCPItemTracer::setGraphKey(double key)` | src/items/item-tracer.h:125 | open, **not worth**: a key on the graph's own axis by definition | — | yes (:247) | 4/3/1/32 |

### B. Two numbers of the same kind

| # | signature at HEAD | file:line | status | proposed type | Ops | call sites |
| --- | --- | --- | --- | --- | --- | --- |
| B1 | `QCPAxis::setTickLength(int inside, int outside = 0)` | src/axis/axis.h:358 | open | delete the pair; `setTickLengthIn/Out` (:359/:360) take `PixelLength` | no on QCPAxis; polar yes | 58/6/1/20 (all tick-length setters) |
| B2 | `QCPAxis::setSubTickLength(int, int = 0)` | src/axis/axis.h:362 | open | same as B1 (:363/:364) | polar yes | in B1 |
| B3 | `QCPLayoutGrid::setRowSpacing(int)` / `setColumnSpacing(int)` | src/layout.h:305 / :304 | open | `PixelLength` | no | 6/2/1/8 |
| B4 | `QCPLayoutGrid::setRowStretchFactor(int, double)` / `setColumnStretchFactor` | src/layout.h:302 / :300 | open, **not worth**: the name says row or column; a swap is a narrowing warning | — | no | 4/1/2/17 |
| B5 | `QCPLegend::setIconSize(int width, int height)` | src/layoutelements/layoutelement-legend.h:267 | open | delete the twin; keep `setIconSize(QSize)` (:266) | `QSize` only (:407) | 3/1/1/5 for the pair |
| B6 | `QCPColorScale::setBarWidth(int)` | src/layoutelements/layoutelement-colorscale.h:116 | open | `PixelLength` | yes (:197) | 4/0/0/2 |
| B7 | `QCPItemText::setPositionAlignment(Qt::Alignment)` next to `setTextAlignment(Qt::Alignment)` | src/items/item-text.h:115 / :116 | open | a distinct `QCP::Anchor` for the position one | yes (:242) | 10/7/11/19 |
| B8 | `QCPFinancial::setWidth(double)` + `setWidthType` / `QCPBars::setWidth(double)` + `setWidthType` | src/plottables/plottable-financial.h:181 / bars.h:256 | open | `QCP::Length` = variant of `PixelLength`, `DataLength`, `RatioLength`; replaces the enum setter too | yes (both) | setWidth 24/8/6/65; setWidthType 8/0/0/30 |
| B9 | `QCPItemBracket::setLength(double)` / `QCPLineEnding::setLength(double)` | src/items/item-bracket.h:86 / src/lineending.h:99 | open | `PixelLength` | bracket yes (:142) | 6/1/1/10 |
| B10 | `QCPErrorBars::setWhiskerWidth(double pixels)` / `QCPStatisticalBox::setWhiskerWidth(double width)` | src/plottables/plottable-errorbar.h:156 / plottable-statisticalbox.h:161 | open | errorbar: `PixelLength`; box: `DataLength` (key units). Same name, two types: the compiler now tells them apart | yes (both) | 8/0/0/18 |
| B11 | `QCustomPlot::toPixmap(int, int, double)` and `savePdf/Png/Jpg/Bmp/Rastered(..., int width, int height, double scale, ...)` | src/core.h:541 / :527-538 | open | `QCPExportOptions{QSize size; double scale; ...}` (designated init) | no | 16/1/12/334 |

### C. Strings that name something

| # | signature at HEAD | file:line | status | proposed type | Ops | call sites |
| --- | --- | --- | --- | --- | --- | --- |
| C1 | `QCPLayerable::setLayer(const QString&)` | src/layer.h:333 | open, **not worth**: a string identity, Qt-idiomatic; an interned name type adds noise. A bad name should be a misuse report (check it is) | — | yes (handle-ops.h:130) | 40/9/8/62 |
| C2 | `QCPLayerable::setLayer(QCPLayer*)` | src/layer.h:332 | open, **not worth** (same reason) | — | no | in C1 |
| C3 | `QCustomPlot::addLayer(const QString&, ...)` | src/core.h:496 | **done**: now `[[nodiscard]] bool`, so a failed add cannot be ignored silently | — | no | 5/2/2/47 |
| C4 | `QCPPlottable::setName(const QString&)` | src/plottables/plottable.h:193 | open, **not worth**: a display string, uniqueness is not a type question | — | yes | 12/15/19/91 |
| C5 | `QCPAxisBase::setTicker(QSharedPointer<QCPAxisTicker>)` | src/axis/axis-base.h:153 | open, **not worth** as a type; a null ticker should be a misuse report | — | yes (axis.h:726) | 6/12/17/44 |
| C6 | `QCPAxis::setNumberFormat(const QString&)` (+ polar twins) | src/axis/axis.h:356, angularaxis.h:164, radialaxis.h:202 | open | `QCP::NumberFormat{char format; bool beautiful; bool multiplyDot}` (merge `setNumberPrecision`?) | polar yes | 12/2/4/10 |

### D. Flags and modes

| # | signature at HEAD | file:line | status | proposed type | Ops | call sites |
| --- | --- | --- | --- | --- | --- | --- |
| D1 | `setSelectedParts` / `setSelectableParts` (same flag type) | src/axis/axis-base.h:154 / :155, legend.h:270 | open, **not worth**: one flag set for both is the point | — | no | 18/8/1/16 |
| D2 | `QCPColorGradient::setColorStopAt(double position, QColor)` | src/colorgradient.h:161 | open | `QCP::Fraction` (0..1); `setColorStops(QMap<double, QColor>)` keeps `double` keys | no | 67/0/3/11 (with setColorStops; most are presets in src) |
| D3 | `QCPLayoutInset::setInsetPlacement(int index, InsetPlacement)` | src/layout.h:393 | open, **not worth**: 3 internal callers, no user ones | — | no | 3/0/0/0 |
| D3b | `setBackgroundScaledMode(Qt::AspectRatioMode)` (same old row) | src/core.h:302, area.h:84 | open, **not worth**: a plain Qt enum, nothing to mix up | — | no | 6/0/0/1 |

## 3. New candidates the old inventory missed

42 rows; 38 worth typing, 4 not.

### Positions (bare key/value pairs and `QPointF` pixels)

| # | signature | file:line | type | Ops | call sites |
| --- | --- | --- | --- | --- | --- |
| N1 | `QCPItemLineOps::setStart/setEnd(double key, double value)` | src/items/item-line.h:105 / :109 | `QCP::Position` | is the Ops | set(Start\|End) 4/3/0/7 |
| N2 | `QCPItemCurveOps::setStart/StartDir/EndDir/End(double, double)` | src/items/item-curve.h:108-123 | `QCP::Position` | Ops | 2 for Dir |
| N3 | `QCPItemRectOps::setTopLeft/BottomRight(double, double)` | src/items/item-rect.h:115 / :120 | `QCP::Position` | Ops | 6/0/0/3 (N3-N5) |
| N4 | `QCPItemEllipseOps::setTopLeft/BottomRight` | src/items/item-ellipse.h:118 / :123 | `QCP::Position` | Ops | in N3 |
| N5 | `QCPItemPixmapOps::setTopLeft/BottomRight` | src/items/item-pixmap.h:129 / :134 | `QCP::Position` | Ops | in N3 |
| N6 | `QCPItemBracketOps::setLeft/setRight` | src/items/item-bracket.h:127 / :132 | `QCP::Position` | Ops | 4/0/0/1 |
| N7 | `QCPItemRSpanOps::setLeft/Right/Top/BottomEdge` | src/items/item-rspan.h:81-96 | `QCP::Position` | Ops | 6/0/0/6 (N7+N8) |
| N8 | `QCPItemSpanOps::setLower/UpperEdge` | src/items/item-span.h:88 / :93 | `QCP::Position` | Ops | in N7 |
| N9 | `QCPItemTracerOps::setPosition(double, double)` | src/items/item-tracer.h:200 | `QCP::Position` | Ops | 2/0/0/4 (N9+N10) |
| N10 | `QCPItemTextOps::setPosition(double, double)` | src/items/item-text.h:197 | `QCP::Position` | Ops | in N9 |
| N11 | `QCPItemPosition::setCoords(QPointF)` / `setPixelPosition(QPointF)` (with A1's pair) | src/items/item.h:196 / :206 | delete; `set(QCP::Position)` covers all three | no | setPixelPosition 8/0/0/13 |
| N12 | `QCustomPlot::plottableAt/itemAt/layoutElementAt/areaAt/axisRectAt(const QPointF&)` | src/core.h:416-517 | **not worth**: the argument comes straight from a Qt event (`event->position()`); `QCP::Pixels` there is pure conversion noise | no | 21/0/0/13 |
| N13 | `QCPAxisRect::zoomAt(QPointF pos, double factor)` / `panByPixels(QPointF delta)` / `zoom(QRectF pixelRect)` | layoutelement-axisrect.h:314 / :312 / :309 | `QCP::Pixels` / `QCP::PixelOffset`; the rect stays `QRectF` | no | 8/0/0/0 + zoom 1 |
| N14 | `QCPAxisRect::addInset(const QRectF& axisRatio)` | layoutelement-axisrect.h:341 | two `QCP::AxisRatio` corners (a `QRectF` here means a ratio, unlike everywhere else) | no | 3/1/2/44 |

### Angles (all degrees today, two direction conventions)

| # | signature | file:line | type | Ops | call sites |
| --- | --- | --- | --- | --- | --- |
| N15 | `QCPAxis::setTickLabelRotation(double degrees)` | src/axis/axis.h:354 | `QCP::Degrees` | yes | 14/5/0/10 (with N18) |
| N16 | `QCPItemText::setRotation(double degrees)` | src/items/item-text.h:117 | `QCP::Degrees` | yes | 9/1/0/4 |
| N17 | `QCPPolarAxisAngular::setAngle` / `QCPPolarAxisRadial::setAngle(double degrees)` | angularaxis.h:156, radialaxis.h:193 | `QCP::Degrees` | yes | 8/1/1/15 |
| N18 | polar `setTickLabelRotation(double degrees)` (both axes) | angularaxis.h:162, radialaxis.h:200 | `QCP::Degrees` | yes | in N15 |
| N19 | `QCPTextStyle::rotationDegrees` (field) | src/painting/draw-context.h:55 | field `QCP::Degrees rotation` | — | 16/0/0/4 |
| N20 | `QCPConnector::curve/elbow/arms(double startAngle, ..., double endAngle)` / `bracket(double fraction, std::optional<double> angle)` | src/items/connector.h:48-66 | `QCP::Degrees` (counter-clockwise, y-up, unlike Qt's clockwise rotation) | — | 4/12/1/42 |

### Pixel lengths given as `int` or `double`

| # | signature | file:line | type | Ops | call sites |
| --- | --- | --- | --- | --- | --- |
| N21 | `QCPAxis::setTickLabelPadding/setLabelPadding/setPadding/setOffset(int)` | src/axis/axis.h:351 / :376 / :377 / :378 | `PixelLength` | no | 16+14 (with polar) /0/0/1; setPadding 5/8/4/13 |
| N22 | polar `setTickLabelPadding/setLabelPadding(int)`, `setTickLength/SubTickLength(int, int)` and In/Out | angularaxis.h:159-179, radialaxis.h:197-217 | `PixelLength`; pair deleted as B1 | yes | in B1, N21 |
| N23 | `QCPLegend::setIconTextPadding(int)` | layoutelement-legend.h:268 | `PixelLength` | yes | 5/0/0/0 |
| N24 | `QCustomPlot::setSelectionTolerance(int pixels)` | src/core.h:311 | `PixelLength` | no | 2/0/0/2 |
| N25 | `QCPLayoutElement::setMinimumSize/setMaximumSize(int, int)` | src/layout.h:125 / :127 | delete the twin, keep `QSize` | no | 10/3/0/23 |
| N26 | `QCPScatterStyle(ScatterShape, double size)` and the 3 colour ctors, `setSize(double)` | src/scatterstyle.h:128-131 / :151 | `PixelLength` | via setScatterStyle | ~71 ctor uses + setSize |
| N27 | `QCPItemTracer::setSize(double)` | src/items/item-tracer.h:117 | `PixelLength` | yes | in setSize 23/3/8/53 |
| N28 | `QCPLineEnding(EndingStyle, double width = 8, double length = 10, bool)` + `setWidth(double)` | src/lineending.h:85 / :98 | `PixelLength` both (two same-type numbers: consider `{.width, .length}`) | no | 2/2/0/8 ctor |
| N29 | `QCPBars::setStackingGap(double pixels)`, `QCPErrorBars::setSymbolGap(double pixels)` | bars.h:260, errorbar.h:157 | `PixelLength` | yes | 4/3/0/3, 4/0/0/1 |
| N30 | `QCPItemRichText::setCornerRadius(double)`, `QCPTheme::setTooltipCornerRadius(qreal)` | item-richtext.h:35, theme.h:59 | `PixelLength` | no | 4/0/1/0 |
| N31 | `QCPSelectionDecoratorBracket::setBracketWidth/Height(int)` | selectiondecorator-bracket.h:84 / :85 | `PixelLength` | no | 4/0/1/6 |
| N32 | `QCPGraph::setComponentErrorBars(int value, int lower, int upper, double capWidthPx = 6, ...)` | src/plottables/plottable-graph.h:234 | take the existing `QCPGraph::ErrorBars` struct (designated init) with a `PixelLength` cap: three column indexes in a row is the real hazard | no | 2/0/1/37 |

### Mixed-space widths, structs, durations, fractions

| # | signature | file:line | type | Ops | call sites |
| --- | --- | --- | --- | --- | --- |
| N33 | `QCPGraph::setComponentFill(int owner, double value, QBrush)` | plottable-graph.h:210 | the existing `QCPGraph::Fill` struct | no | 4/0/2/30 |
| N34 | `QCPBarsGroup::setSpacing(double)` + `setSpacingType` | src/plottables/plottable-bars.h:81 | `QCP::Length` (as B8) | yes | 4/0/0/4 |
| N35 | `QCPStatisticalBox::setWidth(double)` (key units) | plottable-statisticalbox.h:160 | `DataLength` | yes | in B8 |
| N36 | `QCPFinancial::addData(key, open, high, low, close)` / `QCPStatisticalBox::addData(key, min, lq, median, uq, max, ...)` | plottable-financial.h:193 / statisticalbox.h:173 | the existing `QCPFinancialData` / `QCPStatisticalBoxData`, designated init | no | 3/2/1/20 |
| N37 | `QCPColorMapData::setData(double key, double value, double z)` | plottable-colormap.h:76 | `QCP::Data` + z | no | ~10/1/2/47 |
| N38 | `setBusyShowDelayMs/HideDelayMs(int)` (theme, plottable), `QCustomPlot::setDataSwapDebounceMs/MaxWaitMs(int)` | theme.h:63-64, plottable.h:303-305, core.h:392-394 | `std::chrono::milliseconds` (stdlib), drop the `Ms` suffix | no | 28/0/2/55 |
| N39 | `QCPAxisBase::setRescaleMargin(double fraction)` | src/axis/axis-base.h:150 | `QCP::Fraction` (with D2). Alpha/opacity (`setBusyFadeAlpha`, `QCPOverlay::setOpacity`) stay `qreal`: Qt idiom | no | 3/0/1/31 |
| N40 | counts: `QCPAxisTicker::setTickCount`, `setSubTickCount`, `setLevelCount`, `setAutoContourLevels`, `setScatterSkip`, 1-D `setBins` | axisticker.h:65 etc. | **not worth**: one int, one meaning | some | small |
| N41 | grid cells: `axisRect(int row, int column)`, `QCPLayoutGrid::addElement(int row, int column, ...)`, `setAxisRectGrid(int rows, int columns)` | core.h:510, layout.h:323, core.h:505 | **not worth**: Qt's (row, column) order is universal | no | 34/18/18/352 |
| N42 | `QCPAxisBase::setRange(double position, double size, Qt::AlignmentFlag)` | axis-base.h:146 | **not worth**: the third argument names the form | no | small |

## 4. Batches

Each batch is one type family, so one review reads one idea. Sizes are rows; Ops setters ride along.

| batch | types | rows | breaks |
| --- | --- | --- | --- |
| 1. Positions | `QCP::Position` on the 23 Ops `(key, value)` setters; delete `setCoords`/`setPixelPosition`; `Pixels`/`PixelOffset` on zoomAt/panByPixels; ratio corners for `addInset` | 14 (A1, N1-N11, N13, N14) | every item set-up in examples, snippets and ~430 test lines. `setCoords(1, 2)` becomes `set(QCP::Data{1, 2})` |
| 2. Ranges and grids | `QCPRange` only on `setRange`; `QCP::Extent`; `QCP::Cell`; drag/zoom axes pair deleted; zoom factor by orientation | 7 (A4, A7-A11, N37) | the largest churn: ~1700 test `setRange(a, b)` lines become `setRange({a, b})` (mechanical) |
| 3. Axis and layout pixel lengths | `PixelLength` on ticks, paddings, offset, spacing, bar width, icon padding, selection tolerance; `QSize` twins deleted | 10 (B1-B3, B5, B6, N21-N25) | `int` setters become `double`-backed: a layout rounding rule is needed. `Q_PROPERTY` types change |
| 4. Shape pixel lengths | `PixelLength` on scatter size, tracer size, line ending, bracket, error-bar whisker, gaps, corner radii, decorator bracket; `ErrorBars` struct | 9 (B9, B10 errorbar half, N26-N32) | `QCPScatterStyle(ssCircle, 6)` (~70 uses) becomes `QCPScatterStyle(ssCircle, 6_px)` |
| 5. Angles and mixed-space widths | new `QCP::Degrees` (+ `_deg`); new `DataLength`, `RatioLength`, `QCP::Length` variant replacing the `WidthType`/`SpacingType` enums | 10 (N15-N20, B8, B10 box half, N34, N35) | the width-type enums disappear; connector call sites (~60) change |
| 6. Structs, durations, fractions, modes | `QCPExportOptions`, `Fill`, data structs for `addData`, `std::chrono::milliseconds`, `QCP::Fraction`, `QCP::NumberFormat`, `QCP::Anchor` | 8 (B7, B11, C6, D2, N33, N36, N38, N39); C1/C5 misuse reports ride along | ~334 test export calls; the `Ms` setters are renamed |

What every batch breaks, honestly:
- Every caller changes. No twin stays, by project rule.
- A typed `Q_PROPERTY` needs a registered metatype; `QVariant`/QML users see a struct, not a number.
- Python bindings (SciQLopPlots, later): one shiboken converter or bound value type per new type
  (`PixelLength`, `Degrees`, `Length`, `Fraction`, `Cell`, `Extent`, export options). The variants
  (`Position`, `Length`) need custom converters.
- The SciQLopPlots migration notes gain one line per batch.

Not typed (15 open rows, plus the 1-D axis forms of the done rows A3 and A12), and why:
- A3, A12: the 1-D axis maps are a hot path and mostly internal; `QCPTransform` is the typed route.
- A5, A6, A13, D3, D3b, N42: one meaning, or the call already names the meaning, or no user calls it.
- B4, N41: (row, column) and (index, factor) follow Qt; a swap warns already.
- C1, C2, C4, C5: strings and smart pointers are identities, not units. A misuse report is the fix.
- D1: one flag set for "selected" and "selectable" is the design.
- N12: the argument comes from a Qt event as `QPointF`; wrapping it is noise.
- N40: one int, one meaning.

## 5. Design questions the plan must decide

1. Construction: `explicit` from a number (only literals and braces build one), or implicit (which defeats the point)?
2. Literals: add `_deg`? Add `_rad`, or keep the API degrees-only? `_ms` is not needed (`std::chrono` has `ms`).
3. Angle direction: connectors are counter-clockwise y-up, Qt rotations are clockwise. One `Degrees` type and a documented convention per call, or two types?
4. `PixelLength` is `double`; ticks, paddings and spacing are `int` today. Round at layout time (which rule?), or add an integer pixel type?
5. Arithmetic on `PixelLength`: today only unary minus. Add `+`, `*` by a scalar, comparisons — how much?
6. Ranges: reuse `QCPRange` (it silently swaps an inverted pair) or add an interval type that refuses one?
7. Mixed-space widths: one `QCP::Length` variant replacing the `WidthType` enums, or keep the enum and type only the value?
8. Grids: one `QCP::Cell{key, value}` for cell index, grid size and bin counts, or three separate types?
9. Positions in Ops: take any `QCP::Position`, or only the spaces the item supports (refuse the others as misuse)?
10. Pixel input from Qt events: does `QCP::Pixels` get an explicit constructor from `QPointF`, so `zoomAt(QCP::Pixels(event->position()))` stays short?
11. Fractions: one `QCP::Fraction` for rescale margin and gradient stops — clamp to [0, 1] or refuse outside as misuse?
12. When does a struct with designated initialisers beat a strong type (export options, error bars, fill, financial rows)? A rule, so batches agree.
13. Getters and signals: do they return the typed value too (`tickLengthIn()` returns `PixelLength`)? A `Q_PROPERTY` needs both sides to match.
14. Python: plain aggregates bind as shiboken value types; variants need converters. Is that cost accepted per type, or does it limit the variants?
