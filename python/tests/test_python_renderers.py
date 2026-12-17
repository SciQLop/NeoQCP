"""Python label renderers: overrides through the axis drawing path and the default renderer lifetime."""

import contextlib
import gc
import sys
import weakref

import pytest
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
    return plot.toPixmap(plot.width(), plot.height()).toImage()


def _count_color(image, color):
    want = color.rgb()
    count = 0
    for x in range(image.width()):
        for y in range(image.height()):
            if image.pixelColor(x, y).rgb() == want:
                count += 1
    return count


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
    assert any(isinstance(rect, QRect) for rect in small_renderer.draw_rects)
    assert _count_color(small_image, FILL) > 20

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


def test_a_python_default_renderer_stays_alive_for_axes_after_replacement(qapp):
    draw_calls = []
    measure_calls = []

    class DefaultRenderer(NeoQCP.QCPLabelRenderer):
        def measure(self, font, text):
            measure_calls.append(text)
            return QSize(120, 24)

        def draw(self, painter, rect, font, color, text, flags):
            draw_calls.append(text)
            painter.fillRect(rect, FILL)

    renderer = DefaultRenderer()
    NeoQCP.QCPLabelRenderer.setDefaultRenderer(renderer)
    try:
        assert NeoQCP.QCPLabelRenderer.defaultRenderer() is renderer
        plot = _shown_plot()
        plot.axisRect().xAxis().setLabel("default title")
        NeoQCP.QCPLabelRenderer.setDefaultRenderer(None)
        ref = weakref.ref(renderer)
        del renderer
        gc.collect()
        assert ref() is not None
        plot.replot()
        image = _image(plot)
        assert draw_calls
        assert _count_color(image, FILL) > 20
        assert measure_calls

        calls_before_new_plot = len(draw_calls)
        fresh = NeoQCP.QCustomPlot()
        fresh.axisRect().xAxis().setLabel("fresh title")
        fresh.replot()
        assert len(draw_calls) == calls_before_new_plot
    finally:
        NeoQCP.QCPLabelRenderer.setDefaultRenderer(None)
