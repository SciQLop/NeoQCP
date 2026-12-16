"""The whole QCPDrawContext, driven through a minimal Python item."""

import contextlib
import sys

import numpy as np
import pytest
from PySide6.QtCore import QPoint, QPointF, QRectF, QSize, Qt
from PySide6.QtGui import QBrush, QColor, QFont, QImage, QPainterPath, QPen, QPolygonF
from PySide6.QtTest import QTest

import NeoQCP
from NeoQCP import QCP, QCPItem, QCPKeyWindow, QCPTextStyle, QCPTransform, QCustomPlot

RED = QColor(214, 39, 40)
GREEN = QColor(44, 160, 44)
BLUE = QColor(31, 119, 180)


@contextlib.contextmanager
def _unraisable_reports():
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


def _pen(color=RED, width=5):
    return QPen(color, width)


def _brush(color=RED):
    return QBrush(color)


def _shown_plot():
    plot = QCustomPlot()
    plot.resize(500, 400)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    rect = plot.axisRect()
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(0.0, 10.0)
    plot.replot()
    return plot, rect


def _pixel(rect, x, y):
    return QPoint(round(rect.xAxis().coordToPixel(x)), round(rect.yAxis().coordToPixel(y)))


def _image(plot):
    return plot.toPixmap(500, 400).toImage()


def _background(image, rect):
    pixel = _pixel(rect, 0.3, 9.7)
    return image.pixelColor(pixel).rgb()


def _has_ink(image, rect, x, y, radius=2):
    background = _background(image, rect)
    center = _pixel(rect, x, y)
    for dx in range(-radius, radius + 1):
        for dy in range(-radius, radius + 1):
            px, py = center.x() + dx, center.y() + dy
            if 0 <= px < image.width() and 0 <= py < image.height():
                if image.pixelColor(px, py).rgb() != background:
                    return True
    return False


class DrawItem(QCPItem):
    def __init__(self, draw):
        super().__init__()
        self._anchor = self.createPosition("anchor")
        self._anchor.setCoords(5.0, 5.0)
        self._draw = draw
        self.calls = 0

    def draw(self, context):
        self.calls += 1
        self._draw(context)


def _draw_and_image(draw):
    plot, rect = _shown_plot()
    item = DrawItem(draw)
    assert plot.add(item) is item
    plot.replot()
    return plot, rect, item, _image(plot)


def _save(plot, tmp_path):
    assert plot.savePng(str(tmp_path / "draw_context.png"))


def test_rect_qrect_and_positions(qapp, tmp_path):
    def draw(context):
        context.rect(QRectF(1.5, 5.5, 3.0, 3.0), _pen(RED), _brush(RED))
        context.rect(QCP.Data(5.5, 1.5), QCP.Data(8.5, 4.5), _pen(GREEN), _brush(GREEN))

    plot, rect, item, image = _draw_and_image(draw)
    assert item.calls >= 1
    assert _has_ink(image, rect, 3.0, 7.0, radius=1)
    assert _has_ink(image, rect, 7.0, 3.0, radius=1)
    _save(plot, tmp_path)


def test_line_circle_and_ellipse(qapp, tmp_path):
    def draw(context):
        context.line(QCP.Data(2.0, 8.5), QCP.Data(8.0, 8.5), _pen(RED, 5))
        context.circle(QCP.Data(2.5, 2.5), 1.5, _pen(GREEN), _brush(GREEN))
        context.circle(QCP.Data(7.0, 7.0), QCP.PixelLength(30.0), _pen(BLUE), _brush(BLUE))
        context.ellipse(QCP.Data(5.5, 2.0), QCP.Data(8.0, 4.5), _pen(GREEN), _brush(GREEN))

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 5.0, 8.5, radius=2)
    assert _has_ink(image, rect, 2.5, 2.5, radius=2)
    assert _has_ink(image, rect, 7.0, 7.0, radius=2)
    assert _has_ink(image, rect, 6.75, 3.25, radius=2)
    _save(plot, tmp_path)


def test_polygon_rounded_rect_and_three_polyline_forms(qapp, tmp_path):
    def draw(context):
        context.polygon([QCP.Data(1.0, 5.0), QCP.Data(3.5, 5.0), QCP.Data(2.2, 7.5)],
                        _pen(RED), _brush(RED))
        context.polygon(QPolygonF([QPointF(6.5, 5.0), QPointF(9.0, 5.0), QPointF(7.75, 7.5)]),
                        _pen(GREEN), _brush(GREEN))
        context.roundedRect(QCP.Data(1.0, 1.0), QCP.Data(4.0, 4.0), QCP.PixelLength(6.0),
                            _pen(BLUE), _brush(BLUE))
        context.polyline(np.array([[5.0, 1.0], [9.0, 1.0]], dtype=float), _pen(RED, 5))
        context.polyline([QPointF(5.0, 3.0), QPointF(9.0, 3.0)], _pen(GREEN, 5))
        context.polyline([QCP.Data(5.0, 4.5), QCP.Data(9.0, 4.5)], _pen(BLUE, 5))

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 2.1, 6.0, radius=2)
    assert _has_ink(image, rect, 7.6, 6.0, radius=2)
    assert _has_ink(image, rect, 2.5, 2.5, radius=2)
    assert _has_ink(image, rect, 7.0, 1.0, radius=2)
    assert _has_ink(image, rect, 7.0, 3.0, radius=2)
    assert _has_ink(image, rect, 7.0, 4.5, radius=2)
    _save(plot, tmp_path)


def test_polyline_colors_and_fill_between(qapp, tmp_path):
    def draw(context):
        points = np.array([[1.5, 7.5], [4.5, 7.5]])
        colors = np.array([0xFFFF0000, 0xFF00FF00], dtype=np.uint32)
        context.polyline(points, colors, _pen(RED, 6))
        upper = np.array([[5.5, 8.5], [9.0, 8.5]], dtype=float)
        lower = np.array([[5.5, 5.5], [9.0, 5.5]], dtype=float)
        context.fillBetween(upper, lower, _brush(BLUE))

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 3.0, 7.5, radius=2)
    assert _has_ink(image, rect, 7.0, 7.0, radius=2)
    _save(plot, tmp_path)


def test_markers_both_forms(qapp, tmp_path):
    style = NeoQCP.QCPScatterStyle(NeoQCP.QCPScatterStyle.ssDisc, RED, 14)

    def draw(context):
        context.markers(np.array([[2.0, 8.0], [4.0, 8.0]], dtype=float), style)
        context.markers(np.array([[6.0, 8.0], [8.0, 8.0]], dtype=float),
                        [QColor(0, 255, 0), QColor(0, 0, 255)], style)

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 2.0, 8.0, radius=3)
    assert _has_ink(image, rect, 6.0, 8.0, radius=3)
    _save(plot, tmp_path)


def test_error_bars_both_forms(qapp, tmp_path):
    def draw(context):
        context.errorBars(np.array([[5.0, 3.0]], dtype=float),
                          np.array([[1.5, 1.5]], dtype=float), _pen(RED, 4))
        context.errorBars(np.array([[5.0, 7.0]], dtype=float),
                          np.array([[3.0, 7.0], [7.0, 7.0]], dtype=float),
                          True, 8.0, 0.0, _pen(GREEN, 4))

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 5.0, 3.0, radius=3)
    assert _has_ink(image, rect, 5.0, 7.0, radius=3)
    _save(plot, tmp_path)


def test_text_three_forms(qapp, tmp_path):
    style = QCPTextStyle(font=QFont("", 20), color=RED)

    def draw(context):
        context.text(QCP.Data(2.0, 8.0), "TEXT", style)
        context.text(QCP.Data(2.0, 5.5), "GL", style, QSize(90, 30))
        context.text(QCP.Data(2.0, 1.0), QCP.Data(9.0, 3.5), "BOX", style)

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 4.0, 8.0, radius=45)
    assert _has_ink(image, rect, 4.0, 5.5, radius=45)
    assert _has_ink(image, rect, 5.5, 2.25, radius=70)
    _save(plot, tmp_path)


def test_path_image_and_queried_members(qapp, tmp_path):
    record = {}

    def draw(context):
        record["transform"] = context.transform()
        context.noteTransformDependency()
        record["clip"] = context.clip()
        record["theme"] = context.theme()
        record["key_window"] = context.keyWindow()
        record["exporting"] = context.exporting()
        context.setDataIndex(3)
        context.setPart(2)
        context.recordEveryFrame()

        path = QPainterPath()
        path.addRect(0.0, 0.0, 60.0, 50.0)
        context.path(QCP.Pixels(80.0, 80.0), path, _pen(RED), _brush(RED))

        image = QImage(8, 8, QImage.Format.Format_ARGB32)
        image.fill(GREEN)
        context.image(QCP.Data(6.0, 6.0), QCP.Data(9.0, 9.0), image)

    plot, rect, item, image = _draw_and_image(draw)
    assert isinstance(record["transform"], QCPTransform)
    assert hasattr(record["transform"].map(QCP.Data(5.0, 5.0)), "x")
    assert isinstance(record["clip"], QRectF) and not record["clip"].isEmpty()
    assert record["theme"] is not None
    assert isinstance(record["key_window"], QCPKeyWindow)
    assert isinstance(record["exporting"], bool)
    assert _has_ink(image, rect, 1.0, 1.0, radius=40)
    assert _has_ink(image, rect, 7.5, 7.5, radius=2)
    _save(plot, tmp_path)


def test_painter_callable_and_kept_painter(qapp, tmp_path):
    kept = []
    transforms = []

    def draw(context):
        def callback(painter, transform):
            kept.append(painter)
            transforms.append(transform)
            painter.fillRect(QRectF(120.0, 90.0, 80.0, 70.0), BLUE)

        context.painter(callback)

    plot, rect, item, image = _draw_and_image(draw)
    assert image.pixelColor(160, 120).rgb() == BLUE.rgb()
    assert kept
    assert isinstance(transforms[0], QCPTransform)
    for painter in kept:
        with pytest.raises(RuntimeError):
            painter.isActive()
    _save(plot, tmp_path)


def test_painter_exception_reaches_unraisable_and_rest_paints(qapp, tmp_path):
    def good(context):
        context.rect(QRectF(1.0, 1.0, 4.0, 4.0), _pen(RED), _brush(RED))

    def bad(context):
        def callback(painter, transform):
            raise ValueError("painter boom")

        context.painter(callback)

    plot, rect = _shown_plot()
    good_item = DrawItem(good)
    bad_item = DrawItem(bad)
    assert plot.add(good_item) is good_item
    assert plot.add(bad_item) is bad_item
    with _unraisable_reports() as reports:
        plot.replot()
        image = _image(plot)
        _save(plot, tmp_path)
    assert any(isinstance(error, ValueError) for error in reports)
    assert _has_ink(image, rect, 3.0, 3.0, radius=1)


def test_wrong_arguments_raise_and_recording_stays_usable(qapp, tmp_path):
    errors = {}

    def draw(context):
        context.rect(QRectF(2.0, 2.0, 6.0, 6.0), _pen(RED), _brush(RED))
        calls = {
            "position": lambda: context.line("not a position", QCP.Data(1.0, 1.0), _pen()),
            "ragged": lambda: context.polyline([[1.0, 2.0], [3.0]], _pen()),
            "shape": lambda: context.polyline(np.zeros((2, 3)), _pen()),
            "colors": lambda: context.polyline([[1.0, 2.0], [3.0, 4.0]], [RED], _pen()),
            "fill": lambda: context.fillBetween([[1.0, 2.0]], [[1.0, 2.0], [3.0, 4.0]], _brush()),
            "errorbars": lambda: context.errorBars([[1.0, 2.0], [3.0, 4.0]], [[1.0, 1.0]], _pen()),
            "ends": lambda: context.errorBars([[1.0, 2.0]], [[1.0, 2.0]], True, 5.0, 0.0, _pen()),
            "empty": lambda: context.polyline([], _pen()),
            "nan": lambda: context.line(QCP.Data(float("nan"), 1.0), QCP.Data(1.0, 1.0), _pen()),
            "nan_points": lambda: context.polyline([[1.0, float("nan")], [2.0, 3.0]], _pen()),
        }
        for name, call in calls.items():
            try:
                call()
            except (TypeError, ValueError) as error:
                errors[name] = error

    plot, rect, item, image = _draw_and_image(draw)
    assert set(errors) == {"position", "ragged", "shape", "colors", "fill",
                           "errorbars", "ends", "empty", "nan", "nan_points"}
    assert isinstance(errors["position"], TypeError)
    assert "a" in str(errors["position"]) or "position" in str(errors["position"]).lower()
    for name in ("ragged", "shape", "colors", "fill", "errorbars", "ends", "empty", "nan", "nan_points"):
        assert isinstance(errors[name], ValueError), (name, errors[name])
    assert _has_ink(image, rect, 5.0, 5.0, radius=1)
    _save(plot, tmp_path)
