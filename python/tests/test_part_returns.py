"""Every bound method that returns a part, a handle of one, or a list of parts gives the owned Python
object: the plot stays alive while the object is held, and the object is invalid once its plot is freed.

The walk finds those methods from the bound signatures. The table below must name each one, and
each entry must produce a real object, so a new part-returning method fails until it is covered."""

import gc
import weakref
from types import SimpleNamespace

import pytest
import shiboken6
from PySide6.QtCore import QPointF, QRectF, Qt
from shibokensupport.signature import get_signature

import NeoQCP
from NeoQCP import NeoQCPBindings as B

# Bound classes that are parts of a plot. Value types and handle wrappers are not.
VALUE_CLASSES = {"QCP", "QCPColorGradient", "QCPConnector", "QCPHitAction", "QCPItemAnchorOps", "QCPItemPositionOps", "QCPLineEnding", "QCPPlottableInterface1D", "QCPRange", "QCPScale", "QCPScatterStyle", "QCPTextStyle", "QCPTeardown"}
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
                if sig is not None and returns_a_part(str(sig.return_annotation)):
                    found.add(name)
    return found, unreadable


# Methods whose signature get_signature cannot parse: their argument is a bare QVariant*. selectTest
# returns bool. layerableAt returns a part, and it is covered below under its name.
UNREADABLE = {"selectTest", "layerableAt"}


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

# method name -> (how to call it on the env, the type it must return, or the element type of a list)
COVERED = {
    "xAxis": (lambda e: e.rect.xAxis(), B.QCPAxis),
    "yAxis": (lambda e: e.rect.yAxis(), B.QCPAxis),
    "axisRect": (lambda e: e.plot.axisRect(), B.QCPAxisRect),
    "firstAxisRect": (lambda e: e.plot.firstAxisRect(), B.QCPAxisRect),
    "createAxisRect": (lambda e: e.plot.createAxisRect(), B.QCPAxisRect),
    "line": (lambda e: e.rect.line([0.0, 1.0], [0.0, 1.0]), B.QCPGraph),
    "colorMap": (lambda e: e.rect.colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0]), B.QCPColorMap2),
    "colorScale": (lambda e: e.rect.colorScale(), B.QCPColorScale),
    "addInset": (lambda e: e.rect.addInset(QRectF(0.5, 0.03, 0.47, 0.47)), B.QCPAxisRect),
    "text": (lambda e: e.rect.text(B.QCP.AxisRatio(0.5, 0.5), "label"), B.QCPItemText),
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
    "axes": (lambda e: e.rect.axes(), B.QCPAxis),
    "moveTarget": (lambda e: e.x.moveTarget(), B.QCPAxis),
    "axis": (lambda e: e.rect.axis(AXIS.atLeft), B.QCPAxis),
    "addAxis": (lambda e: e.rect.addAxis(AXIS.atTop), B.QCPAxis),
    "addAxes": (lambda e: e.rect.addAxes(AXIS.atTop | AXIS.atRight), B.QCPAxis),
    "rangeDragAxis": (lambda e: e.rect.rangeDragAxis(Qt.Orientation.Horizontal), B.QCPAxis),
    "rangeZoomAxis": (lambda e: e.rect.rangeZoomAxis(Qt.Orientation.Horizontal), B.QCPAxis),
    "rangeDragAxes": (lambda e: e.rect.rangeDragAxes(Qt.Orientation.Horizontal), B.QCPAxis),
    "rangeZoomAxes": (lambda e: e.rect.rangeZoomAxes(Qt.Orientation.Horizontal), B.QCPAxis),
}


def test_every_part_returning_method_is_covered():
    found, unreadable = part_returning_methods()
    assert unreadable == UNREADABLE, sorted(unreadable ^ UNREADABLE)
    assert found | {"layerableAt"} == set(COVERED), (
        sorted(found - set(COVERED)), sorted(set(COVERED) - found - {"layerableAt"}))


@pytest.mark.parametrize("name", sorted(COVERED))
def test_part_return_is_owned_and_invalid_once_its_plot_is_freed(qapp, name):
    call, expected = COVERED[name]
    env = make_env()
    plot_ref = weakref.ref(env.plot)
    value = call(env)
    part = value[0] if isinstance(value, list) else value
    assert isinstance(part, expected)
    del env, value
    gc.collect()
    plot = plot_ref()
    assert plot is not None, "the plot was freed while one of its parts is held"
    shiboken6.delete(plot)
    del plot
    gc.collect()
    assert not shiboken6.isValid(part)
    with pytest.raises(RuntimeError):
        touch(part)


def test_grid_is_the_same_object_on_each_access(qapp):
    env = make_env()
    assert env.rect.xAxis().grid() is env.rect.xAxis().grid()


def test_dropped_inset_frees_without_crashing_gc(qapp):
    """An inset's wrapper must not point back at its rect: the cycle crashed gc at teardown."""
    env = make_env()
    inset = env.rect.addInset(QRectF(0.5, 0.03, 0.47, 0.47))
    del inset
    del env
    gc.collect()


def touch(part):
    """A call through the wrapper: it raises RuntimeError once the C++ object is gone."""
    if isinstance(part, B.QCPAxisRect):
        return part.xAxis()
    if isinstance(part, B.QCPAxisBase):
        return part.range()
    if isinstance(part, B.QCustomPlot):
        return part.layerCount()
    if isinstance(part, B.QCPLayer):
        return part.name()
    if isinstance(part, (B.QCPItemText, B.QCPItemAnnotation)):
        return part.text()
    return part.teardownPlot()
