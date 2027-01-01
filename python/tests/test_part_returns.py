"""Every bound method that returns a part, a handle of one, or a list of parts gives the owned Python
object: the plot stays alive while the object is held, and the object is invalid once its plot is freed.

The walk finds those methods from the bound signatures. The table below must name each one, and
each entry must produce a real object, so a new part-returning method fails until it is covered."""

import gc
import pathlib
import re
import typing
import weakref
from types import SimpleNamespace

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, QPointF, QRectF, Qt
from shibokensupport.signature import get_signature

import NeoQCP
from NeoQCP import NeoQCPBindings as B

# Bound classes that are parts of a plot. Value types and handle wrappers are not.
# Tickers are plain objects that an axis shares (Python builds one itself), not parts of the plot.
# Label renderers are typesetters of the process (the default, LaTeX), which no plot owns.
VALUE_CLASSES = {"QCP", "QCPColorGradient", "QCPColorMapFeed", "QCPConnector", "QCPHexbinFeed", "QCPTriangleMapFeed", "QCPHistogram1DOps", "QCPPolarColorMapFeed", "QCPDataBox", "QCPDataFeed", "QCPDataPoint", "QCPDataRange", "QCPGridCell", "QCPDataSelection", "QCPGraphData", "QCPGraphFeed", "QCPHistogram2DFeed", "QCPHitAction", "QCPItemAnchor", "QCPItemAnchorOps", "QCPItemPosition", "QCPItemPositionOps", "QCPKeyWindow", "QCPLabelRenderer", "QCPLineEnding", "QCPPlottableInterface1D", "QCPRange", "QCPScale", "QCPScatterStyle", "QCPTextStyle", "QCPTeardown", "QCPTransform",
                 *(f"QCP{name}Data" for name in ("Bars", "Bubbles", "Curve", "ErrorBars", "Events", "Financial", "PolarBars", "StatisticalBox", "VectorField", "Violin")),
                 *(f"QCP{name}Feed" for name in ("Bars", "Curve", "ErrorBars", "Financial", "Bubbles", "Events", "GraphPlottable1D", "Histogram",
                                                 "Intervals", "PolarBars", "PolarGraph", "StackedAreas", "StatisticalBox", "VectorField", "Violin")),
                 "QCPAxisTicker", "QCPAxisTickerCategory", "QCPAxisTickerDateTime", "QCPAxisTickerFixed", "QCPAxisTickerLog", "QCPAxisTickerPi", "QCPAxisTickerSymlog", "QCPAxisTickerText"}
PART_CLASSES = {
    name: cls
    for name, cls in vars(B).items()
    if isinstance(cls, type)
    and (name == "QCustomPlot" or (name.startswith("QCP") and name not in VALUE_CLASSES and not name.startswith("QCPHandle_")))
}


def type_name(annotation):
    """A signature's return type as a plain name: a class, or the quoted name of one shiboken cannot resolve."""
    if isinstance(annotation, type):
        return annotation.__name__
    return str(annotation).strip("'").removeprefix("NeoQCPBindings.")


def returns_a_part(annotation):
    if typing.get_origin(annotation) is list:
        annotation = typing.get_args(annotation)[0]
    name = type_name(annotation)
    return name in PART_CLASSES or name.startswith("QCPHandle_") or name.startswith("QCPAxisOps<")


def part_returning_methods():
    """The part-returning method names, and the names whose signature shiboken cannot read."""
    found, unreadable = set(), set()
    for cls in PART_CLASSES.values():
        for name in dir(cls):
            attr = getattr(cls, name, None)
            if name.startswith("_") or not callable(attr) or isinstance(attr, type):
                continue
            try:
                signatures = get_signature(attr)
            except SystemError:
                unreadable.add(name)
                continue
            for sig in signatures if isinstance(signatures, list) else [signatures]:
                if sig is not None and returns_a_part(sig.return_annotation):
                    found.add(name)
    return found, unreadable


# Methods whose signature get_signature cannot parse. None now: the QVariant* out-argument of selectTest and
# layerableAt is removed from the bindings, so both signatures read.
UNREADABLE = set()


def make_env():
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    x, y = rect.xAxis(), rect.yAxis()
    x.setRange(0, 10)
    y.setRange(-1, 1)
    graph = rect.line([0.0, 10.0], [0.0, 0.0])
    plot.resize(400, 300)
    plot.show()
    plot.replot()
    pixel = QPointF(x.coordToPixel(5.0), y.coordToPixel(0.0))
    return SimpleNamespace(plot=plot, rect=rect, x=x, y=y, graph=graph, pixel=pixel)


AXIS = B.QCPAxis.AxisType


def selected_axes(e):
    e.x.setSelectedParts(B.QCPAxis.SelectablePart.spAxis)
    return e.plot.selectedAxes()


def linked_source(e):
    follower = e.rect.addAxis(AXIS.atTop)
    follower.linkTo(e.x, lambda c: c, lambda f: f)
    return follower.linkSource()


def legend_row(e):
    e.plot.legend().clearItems()
    e.plot.legend().addItem(e.graph)
    return e.plot.legend().item(0)


def filled_group(e):
    group = e.plot.addPlottableGroup("g")
    group.addMember(e.graph)
    return group


def group_row(e):
    filled_group(e)
    legend = e.plot.legend()
    return next(r for r in (legend.item(i) for i in range(legend.itemCount())) if isinstance(r, B.QCPPlottableGroupLegendItem))


def intervals_row(e):
    e.rect.intervals([0.0], [1.0], name="iv")
    legend = e.plot.legend()
    return next(r for r in (legend.item(i) for i in range(legend.itemCount())) if isinstance(r, B.QCPIntervalsLegendItem))


def stacked_row(e):
    e.rect.stack([0.0, 1.0], [[1.0, 2.0], [2.0, 1.0]], names=["a", "b"])
    legend = e.plot.legend()
    return next(r for r in (legend.item(i) for i in range(legend.itemCount())) if isinstance(r, B.QCPStackedAreasLegendItem))


def bubble_size_row(e):
    bubbles = e.rect.bubbles([0.0, 1.0], [1.0, 2.0], [1.0, 4.0])
    e.plot.legend().addSizes(bubbles, [1.0, 4.0])
    legend = e.plot.legend()
    return next(r for r in (legend.item(i) for i in range(legend.itemCount())) if isinstance(r, B.QCPBubbleSizeLegendItem))


def group_graph_row(e):
    e.rect.line([0.0, 1.0], np.array([[0.0, 1.0], [1.0, 2.0]]), name="two")
    legend = e.plot.legend()
    return next(r for r in (legend.item(i) for i in range(legend.itemCount())) if isinstance(r, B.QCPGroupLegendItem))


def aligned(e):
    return B.QCPAlignmentGroup.create([e.rect, e.plot.createAxisRect()])


def polar_graph_then_layerables(e):
    area = polar_area(e)
    area.polarGraph([0.0, 1.0], [1.0, 2.0])
    return area.ownedLayerables()


def polar_area(e):
    e.plot.plotLayout().clear()
    area = B.QCPPolarArea(e.plot)
    e.plot.plotLayout().addElement(0, 0, area)
    return area


def python_created_system(e):
    class CreateSystemRect(NeoQCP.QCPAxisRect):
        def createSystem(self, key, value):
            return super().createSystem(key, value)

    e.plot.plotLayout().clear()
    rect = CreateSystemRect(e.plot)
    e.plot.plotLayout().addElement(0, 0, rect)
    return rect.system(rect.xAxis(), rect.yAxis())


def locator_hit(e):
    locator = B.QCPDataLocator()
    locator.setPlottable(e.graph)
    locator.locate(e.pixel)
    return locator.hitPlottable()


# method name -> (how to call it on the env, the type it must return, or the element type of a list)
COVERED = {
    "barsGroup": (lambda e: e.plot.barsGroup(), B.QCPBarsGroup),
    "attachTo": (lambda e: B.QCPErrorBars.attachTo(e.graph), B.QCPErrorBars),
    "xAxis": (lambda e: e.rect.xAxis(), B.QCPAxis),
    "yAxis": (lambda e: e.rect.yAxis(), B.QCPAxis),
    "axisRect": (lambda e: e.plot.axisRect(), B.QCPAxisRect),
    "firstAxisRect": (lambda e: e.plot.firstAxisRect(), B.QCPAxisRect),
    "createAxisRect": (lambda e: e.plot.createAxisRect(), B.QCPAxisRect),
    "line": (lambda e: e.rect.line([0.0, 1.0], [0.0, 1.0]), B.QCPGraph),
    "colorMap": (lambda e: e.rect.colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0]), B.QCPColorMap),
    "contour": (lambda e: e.rect.contour([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0], [1.5]), B.QCPColorMap),
    "contourf": (lambda e: e.rect.contourf([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0]), B.QCPColorMap),
    "hexbin": (lambda e: e.rect.hexbin([0.0, 1.0], [0.0, 1.0]), B.QCPHexbin),
    "tripcolor": (lambda e: e.rect.tripcolor([0.0, 1.0, 0.0], [0.0, 0.0, 1.0], [1.0, 2.0, 3.0]), B.QCPTriangleMap),
    "kde": (lambda e: e.rect.kde([0.0, 1.0, 2.0], [0.0, 2.0, 1.0]), B.QCPColorMap),
    "stem": (lambda e: e.rect.stem([0.0, 1.0], [1.0, 2.0]), B.QCPGraph),
    "addLegend": (lambda e: e.rect.addLegend(), B.QCPLegend),
    "barbs": (lambda e: e.rect.barbs([0.0, 1.0], [0.0, 1.0], [1.0, 20.0], [5.0, 5.0]), B.QCPVectorField),
    "crosshair": (lambda e: e.rect.crosshair(), B.QCPItemCrosshair),
    "tricontour": (lambda e: e.rect.tricontour([0.0, 1.0, 0.0], [0.0, 0.0, 1.0], [1.0, 2.0, 3.0], [1.5]), B.QCPTriangleMap),
    "tricontourf": (lambda e: e.rect.tricontourf([0.0, 1.0, 0.0], [0.0, 0.0, 1.0], [1.0, 2.0, 3.0]), B.QCPTriangleMap),
    "addColorMap": (lambda e: e.rect.addColorMap(), B.QCPColorMap),
    "data": (lambda e: e.rect.addColorMap().data(), B.QCPColorMapData),
    "selectionDecorator": (lambda e: e.graph.selectionDecorator(), B.QCPSelectionDecorator),
    "colorScale": (lambda e: e.rect.colorScale(), B.QCPColorScale),
    "addInset": (lambda e: e.rect.addInset(B.QCP.AxisRatio(0.5, 0.03), B.QCP.AxisRatio(0.97, 0.5)), B.QCPAxisRect),
    "text": (lambda e: e.rect.text(B.QCP.AxisRatio(0.5, 0.5), "label"), B.QCPItemText),
    "zoomIndicator": (lambda e: e.rect.zoomIndicator(e.rect.addInset(B.QCP.AxisRatio(0.5, 0.03), B.QCP.AxisRatio(0.97, 0.5))), B.QCPItemZoomIndicator),
    "selectedAxes": (selected_axes, B.QCPAxis),
    "linkSource": (linked_source, B.QCPAxis),
    "annotation": (lambda e: e.rect.annotation(B.QCP.Data(0.0, 0.0), B.QCP.Data(1.0, 1.0), "label"), B.QCPItemAnnotation),
    "namedColorScale": (lambda e: e.rect.colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0]).namedColorScale(), B.QCPColorScale),
    "layer": (lambda e: e.graph.layer(), B.QCPLayer),
    "currentLayer": (lambda e: e.plot.currentLayer(), B.QCPLayer),
    "addLayer": (lambda e: e.plot.addLayer("extra"), B.QCPLayer),
    "parentPlot": (lambda e: e.graph.parentPlot(), B.QCustomPlot),
    "teardownPlot": (lambda e: e.graph.teardownPlot(), B.QCustomPlot),
    "keyAxis": (lambda e: e.graph.keyAxis(), B.QCPAxis),
    "valueAxis": (lambda e: e.graph.valueAxis(), B.QCPAxis),
    "axisRectOf": (lambda e: e.graph.axisRectOf(e.x), B.QCPAxisRect),
    "layerableAt": (lambda e: e.plot.layerableAt(e.pixel, False), B.QCPLayerable),
    "layerableListAt": (lambda e: e.plot.layerableListAt(e.pixel, False), B.QCPLayerable),
    "grid": (lambda e: e.rect.xAxis().grid(), B.QCPGrid),
    "plottable": (lambda e: e.plot.plottable(0), B.QCPPlottable),
    "hitPlottable": (locator_hit, B.QCPPlottable),
    "selectionRect": (lambda e: e.plot.selectionRect(), B.QCPSelectionRect),
    "fillBetween": (lambda e: e.rect.fillBetween(e.graph, e.rect.line([0.0, 10.0], [1.0, 1.0])), B.QCPPlottable),
    "axes": (lambda e: e.rect.axes(), B.QCPAxis),
    "moveTarget": (lambda e: e.x.moveTarget(), B.QCPAxis),
    "axis": (lambda e: e.rect.axis(AXIS.atLeft), B.QCPAxis),
    "addAxis": (lambda e: e.rect.addAxis(AXIS.atTop), B.QCPAxis),
    "twinY": (lambda e: e.rect.twinY(), B.QCPAxis),
    "twinX": (lambda e: e.rect.twinX(), B.QCPAxis),
    "addAxes": (lambda e: e.rect.addAxes(AXIS.atTop | AXIS.atRight), B.QCPAxis),
    "rangeDragAxis": (lambda e: e.rect.rangeDragAxis(Qt.Orientation.Horizontal), B.QCPAxis),
    "rangeZoomAxis": (lambda e: e.rect.rangeZoomAxis(Qt.Orientation.Horizontal), B.QCPAxis),
    "rangeDragAxes": (lambda e: e.rect.rangeDragAxes(Qt.Orientation.Horizontal), B.QCPAxis),
    "rangeZoomAxes": (lambda e: e.rect.rangeZoomAxes(Qt.Orientation.Horizontal), B.QCPAxis),
    "bar": (lambda e: e.rect.bar([0.0, 1.0], [1.0, 2.0]), B.QCPBars),
    "scatter": (lambda e: e.rect.scatter([0.0, 1.0], [1.0, 2.0]), B.QCPGraph),
    "errorbar": (lambda e: e.rect.errorbar([0.0, 1.0], [1.0, 2.0], [0.5, 0.5]), B.QCPGraph),
    "hist": (lambda e: e.rect.hist([0.1, 0.5, 0.9], bins=2), B.QCPHistogram),
    "boxplot": (lambda e: e.rect.boxplot([0.0, 1.0], [[1.0, 2.0, 3.0], [2.0, 4.0]]), B.QCPStatisticalBox),
    "stack": (lambda e: e.rect.stack([0.0, 1.0], [[1.0, 2.0], [2.0, 1.0]]), B.QCPStackedAreas),
    "events": (lambda e: e.rect.events([[0.2, 0.5], [0.3]]), B.QCPEvents),
    "bubbles": (lambda e: e.rect.bubbles([0.0, 1.0], [1.0, 2.0], [1.0, 4.0]), B.QCPBubbles),
    "violin": (lambda e: e.rect.violin([0.0, 1.0], [[1.0, 2.0, 3.0], [2.0, 3.0, 4.0]]), B.QCPViolin),
    "quiver": (lambda e: e.rect.quiver([0.0, 1.0], [0.0, 1.0], [1.0, 0.0], [0.0, 1.0]), B.QCPVectorField),
    "streamlines": (lambda e: e.rect.streamlines([0.0, 1.0], [0.0, 1.0], [1.0, 1.0, 1.0, 1.0], [0.0, 0.0, 0.0, 0.0]),
                    B.QCPStreamlines),
    "stackedAreas": (lambda e: stacked_row(e).stackedAreas(), B.QCPStackedAreas),
    "curve": (lambda e: e.rect.curve([0.0, 1.0], [0.0, 1.0], [1.0, 0.0]), B.QCPCurve),
    "candlestick": (lambda e: e.rect.candlestick([0.0, 1.0], [1.0, 2.0], [2.0, 3.0], [0.5, 1.5], [1.5, 2.5]),
                    B.QCPFinancial),
    "tracer": (lambda e: e.rect.tracer(e.graph, 1.0), B.QCPItemTracer),
    "addTag": (lambda e: e.y.addTag(0.0, "tag"), B.QCPItemAxisTag),
    "target": (lambda e: e.rect.tracer(e.graph, 1.0).target(), B.QCPPlottable),
    "rect": (lambda e: e.rect.rect(NeoQCP.QCP.AxisRatio(0.1, 0.1), NeoQCP.QCP.AxisRatio(0.9, 0.9)), B.QCPItemRect),
    "ellipse": (lambda e: e.rect.ellipse(NeoQCP.QCP.AxisRatio(0.1, 0.1), NeoQCP.QCP.AxisRatio(0.9, 0.9)),
                B.QCPItemEllipse),
    "arrow": (lambda e: e.rect.arrow(NeoQCP.QCP.AxisRatio(0.1, 0.1), NeoQCP.QCP.AxisRatio(0.9, 0.9)), B.QCPItemLine),
    "axvline": (lambda e: e.rect.axvline(3.0), B.QCPItemStraightLine),
    "axhline": (lambda e: e.rect.axhline(1.0), B.QCPItemStraightLine),
    "axvspan": (lambda e: e.rect.axvspan(2.0, 5.0), B.QCPItemSpan),
    "axhspan": (lambda e: e.rect.axhspan(0.0, 1.0), B.QCPItemSpan),
    "legend": (lambda e: e.plot.legend(), B.QCPLegend),
    "theme": (lambda e: e.plot.theme(), B.QCPTheme),
    "light": (lambda e: B.QCPTheme.light(e.plot), B.QCPTheme),
    "dark": (lambda e: B.QCPTheme.dark(e.plot), B.QCPTheme),
    "plotLayout": (lambda e: e.plot.plotLayout(), B.QCPLayoutGrid),
    "element": (lambda e: e.plot.plotLayout().element(0, 0), B.QCPAxisRect),
    "elementAt": (lambda e: e.plot.plotLayout().elementAt(0), B.QCPAxisRect),
    "addElement": (lambda e: e.plot.plotLayout().addElement(1, 0, B.QCPLayoutGrid()), B.QCPLayoutGrid),
    "item": (legend_row, B.QCPPlottableLegendItem),
    "itemAt": (lambda e: (e.rect.rect(NeoQCP.QCP.Data(5.0, 0.0), NeoQCP.QCP.Data(5.5, 0.5)),
                          e.plot.itemAt(e.pixel, False))[1], B.QCPItem),
    "insetLayout": (lambda e: e.rect.insetLayout(), B.QCPLayoutInset),
    "addLine": (lambda e: e.plot.addLine(), B.QCPItemLine),
    "addRect": (lambda e: e.plot.addRect(), B.QCPItemRect),
    "addText": (lambda e: e.plot.addText(), B.QCPItemText),
    "addEllipse": (lambda e: e.plot.addEllipse(), B.QCPItemEllipse),
    "addCurve": (lambda e: e.plot.addCurve(), B.QCPItemCurve),
    "addBracket": (lambda e: e.plot.addBracket(), B.QCPItemBracket),
    "addRichText": (lambda e: e.plot.addRichText(), B.QCPItemRichText),
    "addRSpan": (lambda e: e.plot.addRSpan(), B.QCPItemRSpan),
    "addPixmap": (lambda e: e.plot.addPixmap(), B.QCPItemPixmap),
    "addZoomIndicator": (lambda e: e.plot.addZoomIndicator(), B.QCPItemZoomIndicator),
    "statisticalBox": (lambda e: e.rect.statisticalBox(), B.QCPStatisticalBox),
    "histogram2D": (lambda e: e.rect.histogram2D([0.0, 1.0], [0.0, 1.0], keyBins=2, valueBins=2), B.QCPHistogram2D),
    "polarGraph": (lambda e: polar_area(e).polarGraph([0.0, 1.0], [1.0, 2.0]), B.QCPPolarGraph),
    "angularAxis": (lambda e: polar_area(e).angularAxis(), B.QCPPolarAxisAngular),
    "radialAxis": (lambda e: polar_area(e).radialAxis(), B.QCPPolarAxisRadial),
    "polarArea": (lambda e: polar_area(e).angularAxis().polarArea(), B.QCPPolarArea),
    "ownedLayerables": (lambda e: polar_graph_then_layerables(e), B.QCPLayerable),
    "addPlottableGroup": (lambda e: e.plot.addPlottableGroup("g"), B.QCPPlottableGroup),
    "addLaneLayout": (lambda e: e.plot.addLaneLayout(), B.QCPLaneLayout),
    "intervals": (lambda e: e.rect.intervals([0.0, 1.0], [1.0, 2.0]), B.QCPIntervals),
    "waterfall": (lambda e: e.rect.waterfall([0.0, 1.0], np.array([[1.0, 2.0], [3.0, 4.0]])), B.QCPWaterfallGraph),
    "laneLayout": (lambda e: e.rect.intervals([0.0], [1.0]).laneLayout(), B.QCPLaneLayout),
    "group": (lambda e: group_row(e).group(), B.QCPPlottableGroup),
    "graph": (lambda e: group_graph_row(e).graph(), B.QCPGraph),
    "clipAxisRect": (lambda e: e.plot.addLine().clipAxisRect(), B.QCPAxisRect),
    "area": (lambda e: e.rect.system(e.x, e.y).area(), B.QCPArea),
    "createSystem": (lambda e: python_created_system(e), B.QCPCoordinateSystem),
    "system": (lambda e: e.rect.system(e.x, e.y), B.QCPCoordinateSystem),
}

# Creators whose name another covered method shares (polarArea is also the angular axis's area, colorScale also the
# rect's): the walk sees the name once, so the plot-level ones are called here.
SAME_NAME_CREATORS = {
    "QCPPolarArea.bar": (lambda e: polar_area(e).bar([0.0, 90.0], [1.0, 0.5], width=20.0), B.QCPPolarBars),
    "QCPPolarArea.colorMap": (lambda e: polar_area(e).colorMap([0.0, 180.0], [0.5], [1.0, 2.0]), B.QCPPolarColorMap),
    "QCPPolarArea.colorScale": (lambda e: polar_area(e).colorScale(), B.QCPColorScale),
    "QCPPolarArea.grid": (lambda e: polar_area(e).grid(), B.QCPPolarGrid),
    "QCPPolarGrid.radialAxis": (lambda e: polar_area(e).grid().radialAxis(), B.QCPPolarAxisRadial),
    "QCPIntervalsLegendItem.intervals": (lambda e: intervals_row(e).intervals(), B.QCPIntervals),
    "QCPBubbleSizeLegendItem.bubbles": (lambda e: bubble_size_row(e).bubbles(), B.QCPBubbles),
    "QCPPlottableGroup.members": (lambda e: filled_group(e).members(), B.QCPPlottable),
    "QCustomPlot.plottableGroups": (lambda e: (filled_group(e), e.plot.plottableGroups())[1], B.QCPPlottableGroup),
    "QCPAlignmentGroup.elements": (lambda e: aligned(e).elements(), B.QCPLayoutElement),
    "QCustomPlot.polarArea": (lambda e: e.plot.polarArea(1, 0), B.QCPPolarArea),
    "QCustomPlot.colorScale": (lambda e: e.plot.colorScale(1, 0), B.QCPColorScale),
}


# Parts no plot keeps alive: an alignment group belongs to its members and deletes itself when the last one leaves.
# Their wrappers hold nothing, and go invalid once the members are gone.
UNOWNED = {
    "create": lambda e: B.QCPAlignmentGroup.create([e.rect, e.plot.createAxisRect()]),
    "alignmentGroup": lambda e: aligned_rect(e).alignmentGroup(NeoQCP.QCP.MarginSide.msLeft),
}


def aligned_rect(e):
    B.QCPAlignmentGroup.create([e.rect, e.plot.createAxisRect()])
    return e.rect


def test_every_part_returning_method_is_covered():
    found, unreadable = part_returning_methods()
    assert unreadable == UNREADABLE, sorted(unreadable ^ UNREADABLE)
    covered = set(COVERED) | set(UNOWNED)
    assert found | {"layerableAt"} == covered, (
        sorted(found - covered), sorted(covered - found - {"layerableAt"}))


@pytest.mark.parametrize("name", sorted(UNOWNED))
def test_unowned_part_return_is_a_group_and_invalid_once_its_members_are_gone(qapp, name):
    env = make_env()
    group = UNOWNED[name](env)
    assert isinstance(group, B.QCPAlignmentGroup)
    shiboken6.delete(env.plot)
    del env
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
    assert not shiboken6.isValid(group)


# The polar area (and the layout grid addElement returns) is made in Python and adopted by the plot: it is the plot's,
# and holding it or one of its parts keeps nothing alive (a link back to the plot would be a cycle the collector cannot see).
OF_A_PYTHON_MADE_PART = {"QCPPolarArea.bar", "QCPPolarArea.colorMap", "QCPPolarArea.colorScale",
                         "QCPPolarArea.grid", "QCPPolarGrid.radialAxis", "addElement", "angularAxis", "polarArea",
                         "polarGraph", "radialAxis"}


@pytest.mark.parametrize("name", sorted(COVERED | SAME_NAME_CREATORS))
def test_part_return_is_owned_and_invalid_once_its_plot_is_freed(qapp, name):
    call, expected = (COVERED | SAME_NAME_CREATORS)[name]
    env = make_env()
    plot_ref = weakref.ref(env.plot)
    value = call(env)
    parts = value if isinstance(value, list) else [value]
    assert parts, name
    for part in parts:
        assert isinstance(part, expected), (name, type(part).__name__)
    del env, value
    gc.collect()
    plot = plot_ref()
    if name in OF_A_PYTHON_MADE_PART:
        assert plot is None, "a Python-made part C++ adopted must not keep its plot alive"
        assert not any(shiboken6.isValid(part) for part in parts)
        for part in parts:
            with pytest.raises(RuntimeError):
                touch(part)
        return
    assert plot is not None, "the plot was freed while one of its parts is held"
    shiboken6.delete(plot)
    del plot
    gc.collect()
    assert not any(shiboken6.isValid(part) for part in parts)
    for part in parts:
        with pytest.raises(RuntimeError):
            touch(part)


def test_protected_internal_cpp_methods_are_not_bound():
    assert not hasattr(B.QCustomPlot, "ownedTheme")
    for name in ("startRoomCopy", "waitForRoom", "endWaitForRoom", "waitForOwnRows", "ownRowsNow", "takeOver",
                 "binsFitTheView", "drawsBins", "fitBinsToTheView", "firstGenerationToAccept"):
        assert not hasattr(B.QCPGraph, name), name


def test_grid_is_the_same_object_on_each_access(qapp):
    env = make_env()
    assert env.rect.xAxis().grid() is env.rect.xAxis().grid()


def test_select_test_returns_the_distance_and_details(qapp):
    # selectTest hands back (distance, details). On the graph a point on the line is a small distance and
    # a far point is -1 with no details; an axis or an empty item is -1; the dropped third argument is a
    # TypeError.
    env = make_env()
    far = QPointF(env.rect.xAxis().coordToPixel(5.0), env.rect.yAxis().coordToPixel(1.0))
    distance, details = env.graph.selectTest(env.pixel, False)
    assert distance < 5.0
    distance, details = env.graph.selectTest(far, False)
    assert distance == -1.0
    assert details is None
    for target in (env.x, env.plot.addLine()):
        distance, details = target.selectTest(env.pixel, False)
        assert isinstance(distance, float)
    with pytest.raises(TypeError):
        env.graph.selectTest(env.pixel, False, 5)


def test_dropped_inset_frees_without_crashing_gc(qapp):
    """An inset's wrapper must not point back at its rect: the cycle crashed gc at teardown."""
    env = make_env()
    inset = env.rect.addInset(B.QCP.AxisRatio(0.5, 0.03), B.QCP.AxisRatio(0.97, 0.5))
    inset_ref = weakref.ref(inset)
    del inset
    del env
    gc.collect()
    assert inset_ref() is None


# The accessor each part kind answers with: once its C++ object is gone, the call raises RuntimeError.
TOUCH_ACCESSORS = [
    (B.QCPAxisRect, "xAxis"), (B.QCPAxisBase, "range"), (B.QCustomPlot, "layerCount"), (B.QCPLayer, "name"),
    ((B.QCPItemText, B.QCPItemAnnotation), "text"), (B.QCPItemSpan, "range"), (B.QCPLegend, "itemCount"),
    ((B.QCPBars, B.QCPStatisticalBox, B.QCPFinancial, B.QCPCurve), "dataCount"), (B.QCPTheme, "background"),
    ((B.QCPItemLine, B.QCPItemStraightLine, B.QCPItemRect, B.QCPItemEllipse, B.QCPItemTracer), "pen"),
    ((B.QCPLayerable, B.QCPGrid), "visible"),
    (B.QCPLayoutElement, "rect"), (B.QCPBarsGroup, "spacing"),
    ((B.QCPItemCurve, B.QCPItemBracket, B.QCPItemPixmap, B.QCPItemZoomIndicator, B.QCPItemRichText), "pen"),
    (B.QCPItemRSpan, "valueRange"), (B.QCPPolarGraph, "dataCount"),
    (B.QCPPlottableGroup, "name"), (B.QCPLaneLayout, "laneNames"), (B.QCPAlignmentGroup, "sides"),
    (B.QCPCoordinateSystem, "revision"), (B.QCPColorMapData, "keySize"), (B.QCPSelectionDecorator, "pen"),
]


def touch(part):
    """A call through the wrapper: it raises RuntimeError once the C++ object is gone."""
    accessor = next(name for kinds, name in TOUCH_ACCESSORS if isinstance(part, kinds))
    return getattr(part, accessor)()


def installed_converter_names():
    typesystem = pathlib.Path(__file__).parents[1] / "NeoQCPBindings" / "typesystem.xml"
    return set(re.findall(r"^\s+PART\((\w+)\),", typesystem.read_text(), re.M))


# The converter rule above is about the type a pointer is converted as. The lifetime itself (plot kept alive,
# wrapper invalid once the plot is gone) is checked per method by the walk at the top: a part-returning method
# that reaches Python through a type without a hook fails test_part_return_is_owned_and_invalid_once_its_plot_is_freed.
def without_converter(parts, installed):
    """The part types that neither have a converter entry nor inherit one from a bound base: a pointer to
    one of them would reach Python without the plot keeping it alive."""
    return {name for name, cls in parts.items()
            if not any(base.__name__ in installed for base in cls.__mro__ if base in parts.values())}


def bound_parts():
    return {name: cls for name, cls in PART_CLASSES.items()
            if issubclass(cls, (B.QCPLayerable, B.QCPLayoutElement, B.QCPPlottable))}


def test_every_bound_part_type_has_a_converter_entry_or_inherits_one():
    installed = installed_converter_names()
    assert installed <= set(PART_CLASSES), sorted(installed - set(PART_CLASSES))
    assert without_converter(bound_parts(), installed) == set()


def test_the_converter_rule_fails_when_a_root_entry_is_missing():
    installed = installed_converter_names() - {"QCPLayerable"}
    assert "QCPLayerable" in without_converter(bound_parts(), installed)
