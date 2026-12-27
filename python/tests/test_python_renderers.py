"""Python label renderers: overrides through the axis drawing path and the default renderer lifetime."""

from NeoQCP import QCPExportOptions
from NeoQCP import QCP
import contextlib
import gc
import os
import re
import subprocess
import sys
import weakref

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QPointF, QRect, QRectF, QSize
from PySide6.QtGui import QColor, QFont, QPainter, QPen
from PySide6.QtTest import QTest

import NeoQCP

RED = QColor(214, 39, 40)
FILL = QColor(255, 0, 255)


@contextlib.contextmanager
def _unraisable_reports():
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


def _shown_plot(size=QSize(640, 480)):
    plot = NeoQCP.QCustomPlot()
    plot.resize(size)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    return plot


def _image(plot):
    return plot.toPixmap(QCPExportOptions(size=QSize(plot.width(), plot.height()))).toImage()


def _pixels(image):
    raw = np.frombuffer(image.constBits(), dtype=np.uint8)
    rows = raw.view(np.uint32).reshape(image.height(), image.bytesPerLine() // 4)
    return rows[:, :image.width()]


def _count_color(image, color, rect=None):
    pixels = _pixels(image)
    if rect is not None:
        area = QRect(rect) & QRect(0, 0, image.width(), image.height())
        if area.isEmpty():
            return 0
        pixels = pixels[area.y():area.y() + area.height(), area.x():area.x() + area.width()]
    return int(np.count_nonzero(pixels == color.rgb()))


def _live_qpainter_wrappers():
    gc.collect()
    return sum(1 for obj in gc.get_objects() if type(obj) is QPainter)


class PaintRenderer(NeoQCP.QCPLabelRenderer):
    def __init__(self, size=QSize(100, 24), fill=FILL, elide_result="short"):
        super().__init__()
        self.size = QSize(size)
        self.fill = QColor(fill)
        self.elide_result = elide_result
        self.measure_calls = 0
        self.draw_calls = 0
        self.elide_calls = []
        self.draw_rects = []
        self.drawn_texts = []

    def measure(self, font, text):
        self.measure_calls += 1
        return QSize(self.size)

    def draw(self, painter, rect, font, color, text, flags):
        self.draw_calls += 1
        self.draw_rects.append(QRect(rect))
        self.drawn_texts.append(text)
        painter.fillRect(rect, self.fill)

    def elide(self, font, text, width):
        self.elide_calls.append((text, width))
        return self.elide_result


def test_python_renderer_draw_fills_its_rect_and_measure_sizes_the_axis(qapp):
    small_plot = _shown_plot()
    small_renderer = PaintRenderer(QSize(120, 12))
    small_plot.axisRect().xAxis().setLabel("axis title")
    small_plot.axisRect().xAxis().setLabelRenderer(small_renderer)
    small_plot.replot()
    small_image = _image(small_plot)

    assert small_renderer.measure_calls > 0
    assert small_renderer.draw_calls > 0
    assert small_renderer.draw_rects
    pixels = _pixels(small_image)
    ink = pixels == FILL.rgb()
    inside = np.zeros_like(ink)
    for drawn_rect in small_renderer.draw_rects:
        area = QRect(drawn_rect) & QRect(0, 0, small_image.width(), small_image.height())
        if not area.isEmpty():
            inside[area.y():area.y() + area.height(), area.x():area.x() + area.width()] = True
    assert np.any(ink)
    assert not np.any(ink & ~inside)
    assert any(_count_color(small_image, FILL, rect) > 0 for rect in small_renderer.draw_rects)

    large_plot = _shown_plot()
    large_renderer = PaintRenderer(QSize(120, 80))
    large_plot.axisRect().xAxis().setLabel("axis title")
    large_plot.axisRect().xAxis().setLabelRenderer(large_renderer)
    large_plot.replot()
    assert small_plot.axisRect().rect().height() > large_plot.axisRect().rect().height()

    assert small_renderer.elide_calls
    assert small_renderer.elide_calls[0][1] > 0
    assert "short" in small_renderer.drawn_texts


def test_a_raising_renderer_draw_reports_once_and_the_plot_still_paints(qapp):
    class RaisingRenderer(PaintRenderer):
        def __init__(self):
            super().__init__()
            self.raise_draw = True

        def draw(self, painter, rect, font, color, text, flags):
            if self.raise_draw:
                self.raise_draw = False
                raise RuntimeError("draw boom")
            super().draw(painter, rect, font, color, text, flags)

    plot = _shown_plot()
    rect = plot.axisRect()
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    rect.line([4.0, 6.0], [0.0, 0.0], pen=QPen(RED, 5))
    plot.replot()
    renderer = RaisingRenderer()
    rect.xAxis().setLabel("raising title")
    rect.xAxis().setLabelRenderer(renderer)
    with _unraisable_reports() as reports:
        image = _image(plot)
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "draw boom" in str(reports[0])
    assert _count_color(image, FILL) == 0
    assert _count_color(image, RED) > 10


def test_a_kept_renderer_painter_is_invalid_after_the_call(qapp):
    class KeepingRenderer(PaintRenderer):
        def __init__(self):
            super().__init__()
            self.kept = []
            self.active = []

        def draw(self, painter, rect, font, color, text, flags):
            self.kept.append(painter)
            self.active.append(painter.isActive())
            painter.fillRect(rect, self.fill)

    plot = _shown_plot()
    renderer = KeepingRenderer()
    plot.axisRect().xAxis().setLabel("kept painter")
    plot.axisRect().xAxis().setLabelRenderer(renderer)
    plot.replot()
    assert renderer.kept
    assert all(renderer.active)
    assert isinstance(renderer.kept[0], QPainter)
    for painter in renderer.kept:
        with pytest.raises(RuntimeError):
            painter.isActive()
    assert _count_color(_image(plot), FILL) > 20


def test_raising_measure_and_elide_return_their_documented_fallbacks(qapp):
    class RaisingMeasure(PaintRenderer):
        def measure(self, font, text):
            raise RuntimeError("measure boom")

    class RaisingElide(PaintRenderer):
        def elide(self, font, text, width):
            raise RuntimeError("elide boom")

    font = QFont()
    measure_renderer = RaisingMeasure()
    with _unraisable_reports() as reports:
        size = NeoQCP.QCPLabelRenderer.measureWith(measure_renderer, font, "some text")
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "measure boom" in str(reports[0])
    assert size == QSize(0, 0)

    elide_renderer = RaisingElide()
    with _unraisable_reports() as reports:
        text = NeoQCP.QCPLabelRenderer.elideWith(elide_renderer, font, "some long text", 10)
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "elide boom" in str(reports[0])
    assert text == "some long text"


def test_a_python_default_renderer_draws_until_it_is_replaced_and_is_then_freed(qapp):
    renderer = PaintRenderer(QSize(120, 24))
    NeoQCP.QCPLabelRenderer.setDefaultRenderer(renderer)
    try:
        assert NeoQCP.QCPLabelRenderer.defaultRenderer() is renderer
        plot = _shown_plot()
        plot.axisRect().xAxis().setLabel("default title")
        assert plot.axisRect().xAxis().labelRenderer() is renderer
        plot.replot()
        assert _count_color(_image(plot), FILL) > 20

        ref = weakref.ref(renderer)
        del renderer
        gc.collect()
        assert ref() is not None

        NeoQCP.QCPLabelRenderer.setDefaultRenderer(None)
        plot.replot()
        assert _count_color(_image(plot), FILL) == 0
        gc.collect()
        assert ref() is None
    finally:
        NeoQCP.QCPLabelRenderer.setDefaultRenderer(None)


def test_an_axis_frees_its_renderer_when_it_gets_another_or_goes(qapp):
    plot = _shown_plot()
    axis = plot.axisRect().xAxis()
    axis.setLabel("title")
    renderers = [PaintRenderer(), PaintRenderer()]
    refs = [weakref.ref(renderer) for renderer in renderers]
    axis.setLabelRenderer(renderers.pop(0))
    plot.replot()
    gc.collect()
    assert refs[0]() is not None and refs[0]().draw_calls > 0

    axis.setLabelRenderer(renderers.pop())
    plot.replot()
    gc.collect()
    assert refs[0]() is None
    assert axis.labelRenderer() is refs[1]()

    shiboken6.delete(plot)
    gc.collect()
    assert refs[1]() is None


def test_a_plain_renderer_draws_the_dollars(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    axis.setLabelRenderer(NeoQCP.QCPLabelRenderer.plainRenderer())
    text = r"$\frac{a}{b}$"
    plain = NeoQCP.QCPLabelRenderer.measureWith(None, QFont(), text)
    assert axis.labelRenderer().measure(QFont(), text) == plain


def test_set_default_renderer_refuses_a_non_renderer(qapp):
    with pytest.raises(TypeError, match="label renderer"):
        NeoQCP.QCPLabelRenderer.setDefaultRenderer(object())


def test_repeated_renderer_draws_do_not_grow_qpainter_wrappers(qapp):
    plot = _shown_plot(QSize(240, 160))
    renderer = PaintRenderer(QSize(60, 14))
    plot.axisRect().xAxis().setLabel("leak check")
    plot.axisRect().xAxis().setLabelRenderer(renderer)
    plot.replot()
    calls_before = renderer.draw_calls
    before = _live_qpainter_wrappers()
    for _ in range(200):
        _image(plot)
    after = _live_qpainter_wrappers()
    assert renderer.draw_calls - calls_before >= 200
    assert after <= before


def test_a_not_keeping_renderer_draw_under_python_debug_allocator_does_not_crash(qapp):
    script = """
import sys
from PySide6.QtWidgets import QApplication
from PySide6.QtCore import QSize
from PySide6.QtGui import QColor
import NeoQCP

app = QApplication([])


class NoKeepRenderer(NeoQCP.QCPLabelRenderer):
    calls = 0

    def measure(self, font, text):
        return QSize(80, 16)

    def draw(self, painter, rect, font, color, text, flags):
        type(self).calls += 1
        painter.fillRect(rect, QColor(255, 0, 255))


plot = NeoQCP.QCustomPlot()
plot.resize(240, 160)
plot.show()
renderer = NoKeepRenderer()
plot.axisRect().xAxis().setLabel("debug allocator")
plot.axisRect().xAxis().setLabelRenderer(renderer)
for _ in range(20):
    plot.replot()
    plot.toPixmap(NeoQCP.QCPExportOptions(size=QSize(240, 160)))
assert NoKeepRenderer.calls > 0, "draw was not reached"
print("draw_calls", NoKeepRenderer.calls)
"""
    env = dict(os.environ)
    env["PYTHONMALLOC"] = "debug"
    env["QT_QPA_PLATFORM"] = "offscreen"
    result = subprocess.run([sys.executable, "-c", script], env=env, capture_output=True,
                            text=True, timeout=60)
    assert result.returncode == 0, result.stderr
    match = re.search(r"^draw_calls (\d+)$", result.stdout, re.MULTILINE)
    assert match and int(match.group(1)) > 0, result.stdout


def test_an_axis_label_renderer_without_another_reference_stays_alive_while_the_axis_uses_it(qapp):
    script = """
import gc
import weakref
from PySide6.QtWidgets import QApplication
from PySide6.QtCore import QSize
from PySide6.QtGui import QColor
import NeoQCP

app = QApplication([])


class NoKeepRenderer(NeoQCP.QCPLabelRenderer):
    calls = 0

    def measure(self, font, text):
        return QSize(80, 16)

    def draw(self, painter, rect, font, color, text, flags):
        type(self).calls += 1
        painter.fillRect(rect, QColor(255, 0, 255))


plot = NeoQCP.QCustomPlot()
plot.resize(240, 160)
plot.show()
renderer = NoKeepRenderer()
ref = weakref.ref(renderer)
plot.axisRect().xAxis().setLabel("debug allocator")
plot.axisRect().xAxis().setLabelRenderer(renderer)
del renderer
gc.collect()
alive = ref() is not None
for _ in range(5):
    plot.replot()
    plot.toPixmap(NeoQCP.QCPExportOptions(size=QSize(240, 160)))
assert alive, "the renderer was freed while the axis still uses it"
assert NoKeepRenderer.calls > 0, "draw was not reached"
print("draw_calls", NoKeepRenderer.calls)
"""
    env = dict(os.environ)
    env["PYTHONMALLOC"] = "debug"
    env["QT_QPA_PLATFORM"] = "offscreen"
    result = subprocess.run([sys.executable, "-c", script], env=env, capture_output=True,
                            text=True, timeout=60)
    assert result.returncode == 0, result.stderr
    match = re.search(r"^draw_calls (\d+)$", result.stdout, re.MULTILINE)
    assert match and int(match.group(1)) > 0, result.stdout


def test_the_renderer_signal_and_property_give_the_renderer(qapp):
    class Renderer(NeoQCP.QCPLabelRenderer):
        def measure(self, font, text):
            return QSize(10, 10)

        def draw(self, painter, rect, font, color, text, flags):
            pass

    plot = NeoQCP.QCustomPlot()
    axis = plot.xAxis
    heard = []
    axis.labelRendererChanged.connect(lambda renderer: heard.append(renderer))
    renderer = Renderer()
    axis.setLabelRenderer(renderer)
    assert axis.property("labelRenderer") is renderer
    axis.setLabelRenderer(None)
    assert heard == [renderer, None]
    assert axis.property("labelRenderer") is None
