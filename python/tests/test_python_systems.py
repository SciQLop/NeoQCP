"""Python coordinate systems and axis rects: a Python shear system and rect draw a graph
through a custom mapping, report failing overrides, and free with their plot."""

import contextlib
import gc
import sys
import weakref

import numpy as np
import pytest
from PySide6.QtCore import QPointF, QRectF
from PySide6.QtGui import QColor, QPainterPath, QPen
from PySide6.QtTest import QTest

import NeoQCP
from NeoQCP import QCP, QCPTransform


RED = QColor(214, 39, 40)


@contextlib.contextmanager
def _unraisable_reports():
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


def _shown_plot():
    plot = NeoQCP.QCustomPlot()
    plot.resize(640, 480)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    return plot


def _image(plot):
    return plot.toPixmap(640, 480).toImage()


def _has_red_near(image, x, y, radius=4):
    for px in range(round(x) - radius, round(x) + radius + 1):
        for py in range(round(y) - radius, round(y) + radius + 1):
            if not (0 <= px < image.width() and 0 <= py < image.height()):
                continue
            color = image.pixelColor(px, py)
            if color.red() > 170 and color.green() < 110 and color.blue() < 110:
                return True
    return False


def _sheared_center(rect, key):
    x_axis = rect.xAxis()
    y_axis = rect.yAxis()
    x = x_axis.coordToPixel(key)
    y = y_axis.coordToPixel(0.0)
    return x, y


class ShearMapping(NeoQCP.QCPCustomMapping):
    def __init__(self, key_axis, value_axis, shear, bottom):
        super().__init__()
        self._cartesian = QCPTransform(key_axis, value_axis)
        self.shear = shear
        self.bottom = bottom
        self.batch_calls = 0

    def map(self, keys, values, out):
        self.batch_calls += 1
        pixels = self._cartesian.map(keys, values)
        count = min(len(keys), len(values), len(out))
        out[:count, 0] = pixels[:count, 0] + self.shear * (self.bottom - pixels[:count, 1])
        out[:count, 1] = pixels[:count, 1]

    def inverse(self, pixel):
        shifted = QPointF(pixel.x() - self.shear * (self.bottom - pixel.y()), pixel.y())
        data = self._cartesian.inverse(shifted)
        return QCP.Data(data.x, data.y)


class InterleavedShearMapping(NeoQCP.QCPCustomMapping):
    def __init__(self, key_axis, value_axis, shear, bottom):
        super().__init__()
        self._cartesian = QCPTransform(key_axis, value_axis)
        self.shear = shear
        self.bottom = bottom
        self.interleaved_calls = 0

    def map(self, data, out):
        self.interleaved_calls += 1
        pixels = self._cartesian.map(data[:, 0], data[:, 1])
        count = min(len(data), len(out))
        out[:count, 0] = pixels[:count, 0] + self.shear * (self.bottom - pixels[:count, 1])
        out[:count, 1] = pixels[:count, 1]

    def inverse(self, pixel):
        shifted = QPointF(pixel.x() - self.shear * (self.bottom - pixel.y()), pixel.y())
        data = self._cartesian.inverse(shifted)
        return QCP.Data(data.x, data.y)


class ShearSystem(NeoQCP.QCPCoordinateSystem):
    mapping_class = ShearMapping

    def __init__(self, area, key_axis, value_axis):
        super().__init__(area, key_axis, value_axis)
        self.shear = 0.2
        self._mapping = None
        self._built_revision = 0
        self.transform_calls = 0

    def _rect(self):
        return self.area().rect()

    def transform(self):
        self.transform_calls += 1
        revision = self.revision()
        if self._mapping is None or self._built_revision != revision:
            self._mapping = self.mapping_class(self.keyAxis(), self.valueAxis(), self.shear,
                                               self._rect().bottom())
            self._built_revision = revision
        return QCPTransform.custom(self._mapping, self._built_revision)

    def clipRect(self):
        return self._rect()

    def clipPath(self):
        path = QPainterPath()
        path.addRect(self._rect())
        return path

    def clipsToPath(self):
        return False

    def contains(self, pixel):
        return self._rect().contains(pixel.toPoint())

    def iconTransform(self, box, rect):
        return QCPTransform.fitted(box, rect)

    def keyWindow(self):
        return NeoQCP.QCPKeyWindow()

    def kind(self):
        return QCPTransform.Kind.Custom

    def capabilities(self):
        return QCP.Capability.capStraightSegments


class ShearRect(NeoQCP.QCPAxisRect):
    system_class = ShearSystem

    def __init__(self, plot, setup_default_axes=True):
        super().__init__(plot, setup_default_axes)
        self.created_systems = []
        self.create_calls = 0

    def createSystem(self, key, value):
        self.create_calls += 1
        system = self.system_class(self, key, value)
        self.created_systems.append(system)
        return system


def test_a_python_shear_rect_draws_a_graph_sheared(qapp):
    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = ShearRect(plot)
    assert plot.plotLayout().addElement(0, 0, rect) is rect
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    graph = rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    plot.replot()

    assert rect.create_calls == 1
    system = rect.created_systems[0]
    assert isinstance(system, ShearSystem)
    assert system.area() is rect
    assert system.keyAxis() is rect.xAxis()
    assert system.valueAxis() is rect.yAxis()
    assert system.revision() > 0
    mapping = system._mapping
    assert isinstance(mapping, ShearMapping)
    assert mapping.batch_calls >= 1

    image = _image(plot)
    x_axis_center, y_center = _sheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert _has_red_near(image, x_axis_center + shift, y_center)
    assert not _has_red_near(image, x_axis_center, y_center, radius=2)


def test_interleaved_map_override_is_reached_by_drawing_replay(qapp):
    class InterleavedSystem(ShearSystem):
        mapping_class = InterleavedShearMapping

    class InterleavedRect(ShearRect):
        system_class = InterleavedSystem

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = InterleavedRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    with _unraisable_reports() as reports:
        plot.replot()
    assert not reports

    system = rect.created_systems[0]
    mapping = system._mapping
    assert isinstance(mapping, InterleavedShearMapping)
    assert mapping.interleaved_calls >= 1
    image = _image(plot)
    x_center, y_center = _sheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert _has_red_near(image, x_center + shift, y_center)
    assert not _has_red_near(image, x_center, y_center, radius=2)


def test_parameters_changed_repaints_with_the_new_shear(qapp):
    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = ShearRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    plot.replot()
    system = rect.created_systems[0]
    x_center, y_center = _sheared_center(rect, 5.0)
    old_shift = system.shear * (rect.rect().bottom() - y_center)
    assert _has_red_near(_image(plot), x_center + old_shift, y_center)

    system.shear = 0.7
    system.parametersChanged()
    assert system.revision() > 0
    plot.replot()
    new_shift = system.shear * (rect.rect().bottom() - y_center)
    image = _image(plot)
    assert _has_red_near(image, x_center + new_shift, y_center)
    assert not _has_red_near(image, x_center + old_shift, y_center, radius=3)


def test_a_raising_transform_is_reported_once_with_the_fallback(qapp):
    class RaisingTransformSystem(ShearSystem):
        def __init__(self, area, key_axis, value_axis):
            super().__init__(area, key_axis, value_axis)
            self.raise_transform = True

        def transform(self):
            if self.raise_transform:
                self.raise_transform = False
                raise RuntimeError("transform boom")
            return super().transform()

    class RaisingTransformRect(ShearRect):
        system_class = RaisingTransformSystem

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = RaisingTransformRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "transform boom" in str(reports[0])
    plot.replot()
    system = rect.created_systems[0]
    x_center, y_center = _sheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert _has_red_near(_image(plot), x_center + shift, y_center)


def test_a_raising_clip_rect_is_reported_once_with_the_fallback(qapp):
    class RaisingClipSystem(ShearSystem):
        def __init__(self, area, key_axis, value_axis):
            super().__init__(area, key_axis, value_axis)
            self.raise_clip = True

        def clipRect(self):
            if self.raise_clip:
                self.raise_clip = False
                raise RuntimeError("clipRect boom")
            return super().clipRect()

    class RaisingClipRect(ShearRect):
        system_class = RaisingClipSystem

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = RaisingClipRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "clipRect boom" in str(reports[0])
    plot.replot()
    system = rect.created_systems[0]
    x_center, y_center = _sheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert _has_red_near(_image(plot), x_center + shift, y_center)


@pytest.mark.parametrize("returned", [None, 42])
def test_create_system_returning_a_non_system_warns_and_falls_back(qapp, returned):
    class WrongSystemRect(NeoQCP.QCPAxisRect):
        def __init__(self, plot):
            super().__init__(plot)
            self.create_calls = 0

        def createSystem(self, key, value):
            self.create_calls += 1
            return returned

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = WrongSystemRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(4.0, 6.0)
    rect.yAxis().setRange(-1.0, 1.0)
    with pytest.warns(NeoQCP.MisuseWarning) as warnings:
        rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
        plot.replot()
    assert rect.create_calls >= 1
    assert warnings
    image = _image(plot)
    x_center, y_center = _sheared_center(rect, 5.0)
    assert _has_red_near(image, x_center, y_center)


def test_a_super_create_system_returns_a_cartesian_system(qapp):
    class CartesianRect(NeoQCP.QCPAxisRect):
        def __init__(self, plot):
            super().__init__(plot)
            self.systems = []

        def createSystem(self, key, value):
            system = super().createSystem(key, value)
            self.systems.append(system)
            return system

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = CartesianRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    x_axis = rect.xAxis()
    y_axis = rect.yAxis()
    x_axis.setRange(0.0, 10.0)
    y_axis.setRange(-1.0, 1.0)
    rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    plot.replot()
    assert len(rect.systems) == 1
    system = rect.systems[0]
    assert isinstance(system, NeoQCP.QCPCoordinateSystem)
    assert isinstance(system, NeoQCP.QCPCartesianSystem)
    assert system.area() is rect
    assert system.keyAxis() is x_axis
    assert system.valueAxis() is y_axis
    assert system.revision() > 0
    assert system.kind() == QCPTransform.Kind.Cartesian
    assert system.transform().kind() == QCPTransform.Kind.Cartesian
    assert system.clipRect() == rect.rect()
    assert system.contains(QPointF(x_axis.coordToPixel(5.0), y_axis.coordToPixel(0.0)))
    image = _image(plot)
    x_center, y_center = _sheared_center(rect, 5.0)
    assert _has_red_near(image, x_center, y_center)


def test_plot_deleted_with_python_rect_and_system_raises_and_mapping_stays_usable(qapp):
    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = ShearRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    graph = rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    plot.replot()
    system = rect.created_systems[0]
    mapping = system._mapping
    assert isinstance(mapping, ShearMapping)
    keys = np.array([0.0, 5.0, 10.0])
    values = np.array([1.0, 2.0, 3.0])
    before = QCPTransform.custom(mapping, 77).map(keys, values)

    plot_ref = weakref.ref(plot)
    del graph, plot
    gc.collect()
    assert plot_ref() is None
    with pytest.raises(RuntimeError):
        rect.xAxis()
    with pytest.raises(RuntimeError):
        system.revision()
    after = QCPTransform.custom(mapping, 77).map(keys, values)
    assert np.allclose(after, before)
