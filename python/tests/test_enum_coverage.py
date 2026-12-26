"""Task 11 fix round 1: the 23 NeoQCP enums are bound, and the methods that take or return them reach Python.

For every enum: reachable under its C++ scope; every public method of a bound class that takes or
returns it exists; setter/getter pairs round-trip a non-default value.
"""

import pytest

import NeoQCP

# (owner attribute on NeoQCP or None for module-level enums, enum name, members that must exist)
ENUMS = [
    ("QCPLayer", "LayerMode", ["lmLogical", "lmBuffered"]),
    ("QCPColorGradient", "ColorInterpolation", ["ciRGB", "ciHSV"]),
    ("QCPColorGradient", "NanHandling", ["nhNone", "nhLowestColor", "nhHighestColor", "nhTransparent", "nhNanColor"]),
    ("QCPBars", "WidthType", ["wtAbsolute", "wtAxisRectRatio", "wtPlotCoords"]),
    ("QCPFinancial", "WidthType", ["wtAbsolute", "wtAxisRectRatio", "wtPlotCoords"]),
    ("QCPAxisTicker", "TickStepStrategy", ["tssReadability", "tssMeetTickCount"]),
    ("QCPAxisTickerDateTime", "DateStrategy", ["dsNone", "dsUniformTimeInDay", "dsUniformDayInMonth"]),
    ("QCPAxisTickerFixed", "ScaleStrategy", ["ssNone", "ssMultiples", "ssPowers"]),
    ("QCPAxisTickerPi", "FractionStyle", ["fsFloatingPoint", "fsAsciiFractions", "fsUnicodeFractions"]),
    ("QCPAxisTickerTime", "TimeUnit", ["tuMilliseconds", "tuSeconds", "tuMinutes", "tuHours", "tuDays"]),
    ("QCPPolarAxisAngular", "LabelMode", ["lmUpright", "lmRotated"]),
    ("QCPPolarAxisRadial", "AngleReference", ["arAbsolute", "arAngularAxis"]),
    ("QCPPolarAxisRadial", "LabelMode", ["lmUpright", "lmRotated"]),
    ("QCPPolarGraph", "LineStyle", ["lsNone", "lsLine"]),
    ("QCPItemSpan", "HitPart", ["None", "Fill", "LowerEdge", "UpperEdge"]),
    ("QCPItemRSpan", "HitPart", ["None", "Fill", "Left", "Right", "Top", "Bottom"]),
    ("QCPItemBracket", "BracketStyle", ["bsSquare", "bsRound", "bsCurly", "bsCalligraphic"]),
    ("QCPHistogram", "Style", ["Bars", "Step"]),
    ("QCPStackedAreas", "Baseline", ["Zero", "Centered"]),
    ("QCPVectorField", "Pivot", ["Tail", "Middle", "Tip"]),
    ("QCPSelectionDecoratorBracket", "BracketStyle", ["bsSquareBracket", "bsHalfEllipse", "bsEllipse", "bsPlus", "bsUserStyle"]),
    ("QCPScatterStyle", "ScatterProperty", ["spNone", "spPen", "spBrush", "spSize", "spShape", "spAll"]),
    ("QCustomPlot", "RefreshPriority", ["rpImmediateRefresh", "rpQueuedReplot"]),  # the deprecated aliases are hidden from the generator (src/core.h)
    ("QCustomPlot", "LayerInsertMode", ["limBelow", "limAbove"]),
    (None, "QCPDrawnSide", ["Key", "Value"]),
    (None, "TransformKind", ["ViewportIndependent", "ViewportDependent"]),
]


def _enum(owner, name):
    return getattr(getattr(NeoQCP, owner) if owner else NeoQCP, name)


@pytest.mark.parametrize("owner,name,members", ENUMS, ids=[f"{o or 'NeoQCP'}.{n}" for o, n, _ in ENUMS])
def test_enum_reachable_with_its_members(owner, name, members):
    enum = _enum(owner, name)
    for member in members:
        assert hasattr(enum, member), f"{owner or 'NeoQCP'}.{name}.{member} missing"


# (class attribute on NeoQCP, public method whose signature takes or returns one of the enums)
METHODS = [
    ("QCPLayer", "mode"), ("QCPLayer", "setMode"),
    ("QCPColorGradient", "colorInterpolation"), ("QCPColorGradient", "setColorInterpolation"),
    ("QCPColorGradient", "nanHandling"), ("QCPColorGradient", "setNanHandling"),
    ("QCPBars", "widthType"), ("QCPBars", "setWidthType"),
    ("QCPFinancial", "widthType"), ("QCPFinancial", "setWidthType"),
    ("QCPAxisTicker", "tickStepStrategy"), ("QCPAxisTicker", "setTickStepStrategy"),
    ("QCPAxisTickerFixed", "scaleStrategy"), ("QCPAxisTickerFixed", "setScaleStrategy"),
    ("QCPAxisTickerPi", "fractionStyle"), ("QCPAxisTickerPi", "setFractionStyle"),
    ("QCPAxisTickerTime", "fieldWidth"), ("QCPAxisTickerTime", "setFieldWidth"),
    ("QCPPolarAxisAngular", "tickLabelMode"), ("QCPPolarAxisAngular", "setTickLabelMode"),
    ("QCPPolarAxisRadial", "angleReference"), ("QCPPolarAxisRadial", "setAngleReference"),
    ("QCPPolarAxisRadial", "tickLabelMode"), ("QCPPolarAxisRadial", "setTickLabelMode"),
    ("QCPPolarGraph", "lineStyle"), ("QCPPolarGraph", "setLineStyle"),
    ("QCPItemBracket", "style"), ("QCPItemBracket", "setStyle"),
    ("QCPHistogram", "style"), ("QCPHistogram", "setStyle"),
    ("QCPStackedAreas", "baseline"), ("QCPStackedAreas", "setBaseline"),
    ("QCPVectorField", "pivot"), ("QCPVectorField", "setPivot"),
    ("QCPScatterStyle", "setFromOther"),
    ("QCustomPlot", "replot"), ("QCustomPlot", "addLayer"), ("QCustomPlot", "moveLayer"),
    ("QCPPlottable", "stickyValues"),
]


@pytest.mark.parametrize("cls,method", METHODS, ids=[f"{c}.{m}" for c, m in METHODS])
def test_method_reaches_python(cls, method):
    assert hasattr(getattr(NeoQCP, cls), method), f"{cls}.{method} missing"


def test_layer_mode_roundtrip(qapp):
    layer = NeoQCP.QCustomPlot().addLayer("buffered")
    layer.setMode(NeoQCP.QCPLayer.LayerMode.lmBuffered)
    assert layer.mode() == NeoQCP.QCPLayer.LayerMode.lmBuffered


def test_color_gradient_roundtrip():
    g = NeoQCP.QCPColorGradient()
    g.setColorInterpolation(NeoQCP.QCPColorGradient.ColorInterpolation.ciHSV)
    assert g.colorInterpolation() == NeoQCP.QCPColorGradient.ColorInterpolation.ciHSV
    g.setNanHandling(NeoQCP.QCPColorGradient.NanHandling.nhNanColor)
    assert g.nanHandling() == NeoQCP.QCPColorGradient.NanHandling.nhNanColor


def test_width_type_roundtrips():
    bars = NeoQCP.QCPBars()
    bars.setWidthType(NeoQCP.QCPBars.WidthType.wtPlotCoords)
    assert bars.widthType() == NeoQCP.QCPBars.WidthType.wtPlotCoords
    fin = NeoQCP.QCPFinancial()
    fin.setWidthType(NeoQCP.QCPFinancial.WidthType.wtAxisRectRatio)
    assert fin.widthType() == NeoQCP.QCPFinancial.WidthType.wtAxisRectRatio


def test_ticker_roundtrips():
    t = NeoQCP.QCPAxisTicker()
    t.setTickStepStrategy(NeoQCP.QCPAxisTicker.TickStepStrategy.tssMeetTickCount)
    assert t.tickStepStrategy() == NeoQCP.QCPAxisTicker.TickStepStrategy.tssMeetTickCount
    f = NeoQCP.QCPAxisTickerFixed()
    f.setScaleStrategy(NeoQCP.QCPAxisTickerFixed.ScaleStrategy.ssPowers)
    assert f.scaleStrategy() == NeoQCP.QCPAxisTickerFixed.ScaleStrategy.ssPowers
    p = NeoQCP.QCPAxisTickerPi()
    p.setFractionStyle(NeoQCP.QCPAxisTickerPi.FractionStyle.fsUnicodeFractions)
    assert p.fractionStyle() == NeoQCP.QCPAxisTickerPi.FractionStyle.fsUnicodeFractions
    tm = NeoQCP.QCPAxisTickerTime()
    tm.setFieldWidth(NeoQCP.QCPAxisTickerTime.TimeUnit.tuDays, 5)
    assert tm.fieldWidth(NeoQCP.QCPAxisTickerTime.TimeUnit.tuDays) == 5


def test_polar_roundtrips(qapp):
    plot = NeoQCP.QCustomPlot()
    area = NeoQCP.QCPPolarArea(plot)
    angular = area.angularAxis()
    angular.setTickLabelMode(NeoQCP.QCPPolarAxisAngular.LabelMode.lmRotated)
    assert angular.tickLabelMode() == NeoQCP.QCPPolarAxisAngular.LabelMode.lmRotated
    radial = area.radialAxis(0)
    radial.setAngleReference(NeoQCP.QCPPolarAxisRadial.AngleReference.arAngularAxis)
    assert radial.angleReference() == NeoQCP.QCPPolarAxisRadial.AngleReference.arAngularAxis
    radial.setTickLabelMode(NeoQCP.QCPPolarAxisRadial.LabelMode.lmRotated)
    assert radial.tickLabelMode() == NeoQCP.QCPPolarAxisRadial.LabelMode.lmRotated
    g = NeoQCP.QCPPolarGraph()
    g.setLineStyle(NeoQCP.QCPPolarGraph.LineStyle.lsNone)
    assert g.lineStyle() == NeoQCP.QCPPolarGraph.LineStyle.lsNone


def test_bracket_and_histogram_roundtrips():
    br = NeoQCP.QCPItemBracket()
    br.setStyle(NeoQCP.QCPItemBracket.BracketStyle.bsRound)
    assert br.style() == NeoQCP.QCPItemBracket.BracketStyle.bsRound
    h = NeoQCP.QCPHistogram()
    h.setStyle(NeoQCP.QCPHistogram.Style.Step)
    assert h.style() == NeoQCP.QCPHistogram.Style.Step


def test_scatter_properties_flags_copy_named_parts():
    size = NeoQCP.QCPScatterStyle.ScatterProperty.spSize
    src = NeoQCP.QCPScatterStyle()
    src.setSize(7.0)
    dst = NeoQCP.QCPScatterStyle()
    dst.setFromOther(src, size)
    assert dst.size() == 7.0


def test_refresh_priority_and_layer_insert_mode(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.replot(NeoQCP.QCustomPlot.RefreshPriority.rpQueuedReplot)
    a = plot.addLayer("a")
    b = plot.addLayer("b")
    plot.moveLayer(b, a, NeoQCP.QCustomPlot.LayerInsertMode.limBelow)
    index = {id: next(i for i in range(plot.layerCount()) if plot.layer(i) == layer) for layer, id in ((a, "a"), (b, "b"))}
    assert index["b"] < index["a"]


def test_sticky_values_takes_drawn_side(qapp):
    g = NeoQCP.QCustomPlot().axisRect().line([0.0, 1.0], [0.0, 1.0])
    for side in (NeoQCP.QCPDrawnSide.Key, NeoQCP.QCPDrawnSide.Value):
        assert isinstance(g.stickyValues(side), list)


def test_refresh_priority_has_no_deprecated_aliases():
    names = {n for n in dir(NeoQCP.QCustomPlot.RefreshPriority) if n.startswith("rp")}
    assert names == {"rpImmediateRefresh", "rpQueuedReplot"}
