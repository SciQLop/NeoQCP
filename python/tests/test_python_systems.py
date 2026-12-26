"""Python coordinate systems and axis rects: a Python shear system and rect draw a graph
through a custom mapping, report failing overrides, and free with their plot."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
import contextlib
import gc
import sys
import warnings
import weakref

import numpy as np
import pytest
from PySide6.QtCore import QPointF, QRectF
from PySide6.QtGui import QColor, QPen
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
    return plot.toPixmap(QCPExportOptions(size=QSize(640, 480))).toImage()


def _has_red_near(image, x, y, radius=4):
    for px in range(round(x) - radius, round(x) + radius + 1):
        for py in range(round(y) - radius, round(y) + radius + 1):
            if not (0 <= px < image.width() and 0 <= py < image.height()):
                continue
            color = image.pixelColor(px, py)
            if color.red() > 170 and color.green() < 110 and color.blue() < 110:
                return True
    return False


def _unsheared_center(rect, key):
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
    rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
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
    x_axis_center, y_center = _unsheared_center(rect, 5.0)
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
    x_center, y_center = _unsheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert _has_red_near(image, x_center + shift, y_center)
    assert not _has_red_near(image, x_center, y_center, radius=2)


@pytest.mark.parametrize("mapping_class", [ShearMapping, InterleavedShearMapping])
def test_either_one_map_form_draws_marks_an_item_position_and_hits(qapp, mapping_class):
    class EitherSystem(ShearSystem):
        pass

    EitherSystem.mapping_class = mapping_class

    class EitherRect(ShearRect):
        system_class = EitherSystem

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = EitherRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    graph = rect.line([4.8, 5.0, 5.2], [0.0, 0.0, 0.0], pen=QPen(RED, 3))
    with _unraisable_reports() as reports:
        plot.replot()
    assert not reports

    system = rect.created_systems[0]
    mapping = system._mapping
    assert isinstance(mapping, mapping_class)
    x_center, y_center = _unsheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    image = _image(plot)
    assert _has_red_near(image, x_center + shift, y_center)

    tracer = rect.tracer(graph, 4.8)
    position = tracer.position.pixelPosition()
    assert position.x() == pytest.approx(rect.xAxis().coordToPixel(4.8) + shift)
    assert position.y() == pytest.approx(y_center)

    with _unraisable_reports() as reports:
        hit, _ = graph.selectTest(QPointF(x_center + shift, y_center), False)
    assert not reports
    assert 0.0 <= hit <= 5.0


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
    x_center, y_center = _unsheared_center(rect, 5.0)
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
            self.fallback = False

        def transform(self):
            if self.raise_transform:
                self.raise_transform = False
                self.fallback = True
                raise RuntimeError("transform boom")
            if self.fallback:
                return QCPTransform()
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
    system = rect.created_systems[0]
    x_center, y_center = _unsheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert not _has_red_near(_image(plot), x_center + shift, y_center)
    system.fallback = False
    plot.replot()
    assert _has_red_near(_image(plot), x_center + shift, y_center)


def test_a_raising_clip_rect_is_reported_once_with_the_fallback(qapp):
    class RaisingClipSystem(ShearSystem):
        def __init__(self, area, key_axis, value_axis):
            super().__init__(area, key_axis, value_axis)
            self.raise_clip = True
            self.fallback = False

        def clipRect(self):
            if self.raise_clip:
                self.raise_clip = False
                self.fallback = True
                raise RuntimeError("clipRect boom")
            if self.fallback:
                return QRectF().toRect()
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
    system = rect.created_systems[0]
    x_center, y_center = _unsheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert not _has_red_near(_image(plot), x_center + shift, y_center)
    system.fallback = False
    plot.replot()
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
    x_center, y_center = _unsheared_center(rect, 5.0)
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
    x_center, y_center = _unsheared_center(rect, 5.0)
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


def _plot_with_system(system_class, rect_class=None, setup=None):
    if rect_class is None:
        class Rect(ShearRect):
            pass
        rect_class = Rect
    rect_class.system_class = system_class
    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = rect_class(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    if setup is not None:
        setup(plot, rect)
    return plot, rect


def test_raising_contains_reports_once_and_falls_back_to_false(qapp):
    class RaisingContainsSystem(ShearSystem):
        def __init__(self, area, key_axis, value_axis):
            super().__init__(area, key_axis, value_axis)
            self.raise_contains = True

        def contains(self, pixel):
            if self.raise_contains:
                self.raise_contains = False
                raise RuntimeError("contains boom")
            return super().contains(pixel)

    plot, rect = _plot_with_system(RaisingContainsSystem)
    graph = rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    plot.replot()
    x_center, y_center = _unsheared_center(rect, 5.0)
    with _unraisable_reports() as reports:
        hit, _ = graph.selectTest(QPointF(x_center, y_center), False)
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "contains boom" in str(reports[0])
    assert hit == -1


def test_raising_key_window_reports_once_with_an_empty_fallback(qapp):
    class RaisingKeyWindowSystem(ShearSystem):
        def __init__(self, area, key_axis, value_axis):
            super().__init__(area, key_axis, value_axis)
            self.raise_key_window = True
            self.fallback = False

        def keyWindow(self):
            if self.raise_key_window:
                self.raise_key_window = False
                self.fallback = True
                raise RuntimeError("keyWindow boom")
            if self.fallback:
                return NeoQCP.QCPKeyWindow()
            window = NeoQCP.QCPKeyWindow()
            window.keys = NeoQCP.QCPRange(0.0, 1.0)
            return window

    plot, rect = _plot_with_system(RaisingKeyWindowSystem)
    rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "keyWindow boom" in str(reports[0])
    system = rect.created_systems[0]
    x_center, y_center = _unsheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert _has_red_near(_image(plot), x_center + shift, y_center)
    system.fallback = False
    plot.replot()
    assert not _has_red_near(_image(plot), x_center + shift, y_center)


def test_raising_kind_reports_once_with_the_custom_fallback(qapp):
    class RaisingKindSystem(ShearSystem):
        def __init__(self, area, key_axis, value_axis):
            super().__init__(area, key_axis, value_axis)
            self.raise_kind = True

        def kind(self):
            if self.raise_kind:
                self.raise_kind = False
                raise RuntimeError("kind boom")
            return super().kind()

    plot, rect = _plot_with_system(RaisingKindSystem)
    with pytest.warns(NeoQCP.MisuseWarning,
                      match="only a cartesian system hands out the axis pair") as warned, \
            _unraisable_reports() as reports:
        bars = rect.bar([4.8, 5.2], [0.0, 0.0])
    assert bars is None
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "kind boom" in str(reports[0])
    assert warned

    class CartesianKindSystem(ShearSystem):
        def kind(self):
            return QCPTransform.Kind.Cartesian

        def capabilities(self):
            return (QCP.Capability.capRectangular | QCP.Capability.capStraightKey
                    | QCP.Capability.capStraightSegments)

    cartesian_plot, cartesian_rect = _plot_with_system(CartesianKindSystem)
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        bars = cartesian_rect.bar([4.8, 5.2], [0.0, 0.0])
    assert bars is not None
    assert not any(isinstance(w.message, NeoQCP.MisuseWarning) for w in caught)


def test_raising_icon_transform_reports_once_with_an_invalid_fallback(qapp):
    class RaisingIconSystem(ShearSystem):
        def __init__(self, area, key_axis, value_axis):
            super().__init__(area, key_axis, value_axis)
            self.raise_icon = True

        def kind(self):
            return QCPTransform.Kind.Cartesian

        def capabilities(self):
            return (QCP.Capability.capRectangular | QCP.Capability.capStraightKey
                    | QCP.Capability.capStraightSegments)

        def iconTransform(self, box, rect):
            if self.raise_icon:
                self.raise_icon = False
                raise RuntimeError("iconTransform boom")
            return super().iconTransform(box, rect)

    class RaisingIconRect(ShearRect):
        system_class = RaisingIconSystem

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = RaisingIconRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    histogram = rect.hist([0.1, 0.5, 0.9], bins=2, pen=QPen(RED, 2))
    legend = NeoQCP.QCPLegend()
    plot.plotLayout().addElement(0, 1, legend)
    legend.setVisible(True)
    histogram.addToLegend(legend)
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "iconTransform boom" in str(reports[0])


def test_raising_capabilities_reports_once_with_an_empty_fallback(qapp):
    class RaisingCapabilitiesSystem(ShearSystem):
        def __init__(self, area, key_axis, value_axis):
            super().__init__(area, key_axis, value_axis)
            self.raise_capabilities = True

        def capabilities(self):
            if self.raise_capabilities:
                self.raise_capabilities = False
                raise RuntimeError("capabilities boom")
            return super().capabilities()

    class RaisingCapabilitiesRect(ShearRect):
        system_class = RaisingCapabilitiesSystem

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = RaisingCapabilitiesRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    with pytest.warns(NeoQCP.MisuseWarning), _unraisable_reports() as reports:
        rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "capabilities boom" in str(reports[0])
    system = rect.created_systems[0]
    x_center, y_center = _unsheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert not _has_red_near(_image(plot), x_center + shift, y_center)


@pytest.mark.parametrize("wrong", ["area", "axes"])
def test_create_system_for_another_area_or_axes_warns_and_falls_back(qapp, wrong):
    class WrongSystemRect(NeoQCP.QCPAxisRect):
        def __init__(self, plot):
            super().__init__(plot)
            self.plot = plot
            self.other = None
            self.create_calls = 0

        def createSystem(self, key, value):
            self.create_calls += 1
            if wrong == "axes":
                return ShearSystem(self, value, key)
            self.other = NeoQCP.QCPAxisRect(self.plot)
            self.plot.plotLayout().addElement(0, 1, self.other)
            return ShearSystem(self.other, self.other.xAxis(), self.other.yAxis())

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = WrongSystemRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(4.0, 6.0)
    rect.yAxis().setRange(-1.0, 1.0)
    with pytest.warns(NeoQCP.MisuseWarning):
        rect.line([4.3, 4.7], [0.0, 0.0], pen=QPen(RED, 3))
        plot.replot()
    assert rect.create_calls >= 1
    system = rect.system(rect.xAxis(), rect.yAxis())
    assert isinstance(system, NeoQCP.QCPCartesianSystem)
    x_center, y_center = _unsheared_center(rect, 4.5)
    assert _has_red_near(_image(plot), x_center, y_center)


def test_cartesian_and_polar_systems_cannot_be_constructed_from_python():
    for cls in (NeoQCP.QCPCartesianSystem, NeoQCP.QCPPolarSystem):
        with pytest.raises(TypeError) as error:
            cls()
        assert str(error.value) == rf"cannot create 'NeoQCPBindings.{cls.__name__}' instances ¯\_(ツ)_/¯"


def test_a_polar_area_system_comes_back_as_a_polar_system(qapp):
    plot = _shown_plot()
    plot.plotLayout().clear()
    area = NeoQCP.QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    system = area.system(area.angularAxis(), area.radialAxis())
    assert isinstance(system, NeoQCP.QCPPolarSystem)
    assert isinstance(system, NeoQCP.QCPCoordinateSystem)
    assert system.area() is area


def test_the_clip_shape_belongs_to_the_area_not_the_system():
    for system_class in (NeoQCP.QCPCoordinateSystem, NeoQCP.QCPPolarSystem):
        assert not hasattr(system_class, "clipPath")
        assert not hasattr(system_class, "clipsToPath")
    assert hasattr(NeoQCP.QCPAxisRect, "clipPath")
    assert hasattr(NeoQCP.QCPAxisRect, "clipsToPath")


def test_raising_clip_path_reports_once_with_an_empty_fallback(qapp):
    class RaisingClipPathRect(ShearRect):
        def __init__(self, plot, setup_default_axes=True):
            super().__init__(plot, setup_default_axes)
            self.raise_clip_path = True

        def clipsToPath(self):
            return True

        def clipPath(self):
            if self.raise_clip_path:
                self.raise_clip_path = False
                raise RuntimeError("clipPath boom")
            return super().clipPath()

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = RaisingClipPathRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    rect.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "clipPath boom" in str(reports[0])
    system = rect.created_systems[0]
    x_center, y_center = _unsheared_center(rect, 5.0)
    shift = system.shear * (rect.rect().bottom() - y_center)
    assert _has_red_near(_image(plot), x_center + shift, y_center)


def test_create_system_returning_another_areas_registered_system_warns_and_keeps_it(qapp):
    plot = _shown_plot()
    plot.plotLayout().clear()
    other = NeoQCP.QCPAxisRect(plot)
    plot.plotLayout().addElement(0, 1, other)
    other.xAxis().setRange(0.0, 10.0)
    other.yAxis().setRange(-1.0, 1.0)
    kept_system = other.system(other.xAxis(), other.yAxis())
    assert isinstance(kept_system, NeoQCP.QCPCartesianSystem)
    other.line([4.8, 5.2], [0.0, 0.0], pen=QPen(RED, 3))

    class ReturningOtherSystemRect(NeoQCP.QCPAxisRect):
        def __init__(self, plot, other):
            super().__init__(plot)
            self.other = other
            self.calls = 0

        def createSystem(self, key, value):
            self.calls += 1
            return self.other.system(self.other.xAxis(), self.other.yAxis())

    rect = ReturningOtherSystemRect(plot, other)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(4.0, 6.0)
    rect.yAxis().setRange(-1.0, 1.0)
    with pytest.warns(NeoQCP.MisuseWarning):
        rect.line([4.3, 4.7], [0.0, 0.0], pen=QPen(RED, 3))
        plot.replot()
    assert rect.calls >= 1
    systems = other.systems()
    assert len(systems) == 1
    assert systems[0] is kept_system
    assert kept_system.kind() == QCPTransform.Kind.Cartesian
    image = _image(plot)
    x_center, y_center = _unsheared_center(other, 5.0)
    assert _has_red_near(image, x_center, y_center)
    del plot
    gc.collect()
