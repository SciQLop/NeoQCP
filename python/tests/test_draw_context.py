"""The whole QCPDrawContext, driven through a minimal Python item."""

from NeoQCP import QCPExportOptions
import contextlib
import sys

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QPoint, QPointF, QRectF, QSize, Qt
from PySide6.QtGui import QBrush, QColor, QFont, QImage, QPainterPath, QPen, QPolygonF
from PySide6.QtTest import QTest

import NeoQCP
from NeoQCP import QCP, QCPItem, QCPKeyWindow, QCPScatterStyle, QCPTextStyle, QCPTransform, QCustomPlot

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
    return plot.toPixmap(QCPExportOptions(size=QSize(500, 400))).toImage()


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
        self._anchor.set(QCP.Data(5.0, 5.0))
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
        context.line(QCP.Data(2.0, 8.5), QCP.Data(8.0, 8.5), _pen(RED))
        context.circle(QCP.Data(2.5, 2.5), 1.5, _pen(GREEN), _brush(GREEN))
        context.circle(QCP.Data(7.0, 7.0), QCP.PixelLength(30), _pen(BLUE), _brush(BLUE))
        context.ellipse(QCP.Data(5.5, 2.0), QCP.Data(8.0, 4.5), _pen(GREEN), _brush(GREEN))

    plot, rect, item, image = _draw_and_image(draw)
    assert item.calls >= 1
    assert _has_ink(image, rect, 5.0, 8.5, radius=2)
    assert _has_ink(image, rect, 4.0, 2.5, radius=1)
    assert not _has_ink(image, rect, 5.0, 2.5, radius=1)
    assert _has_ink(image, rect, 7.0, 7.0, radius=2)
    assert _has_ink(image, rect, 6.75, 3.25, radius=2)
    _save(plot, tmp_path)


@pytest.mark.parametrize("radius, reaches_3_7, reaches_4_3", [(1.5, True, False), (2, True, True), (QCP.PixelLength(10), False, False)])
def test_a_circles_plain_radius_is_in_data_units(qapp, radius, reaches_3_7, reaches_4_3):
    _, rect, _, image = _draw_and_image(
        lambda context: context.circle(QCP.Data(2.5, 2.5), radius, QPen(Qt.PenStyle.NoPen), _brush(GREEN)))
    greens = [image.pixelColor(_pixel(rect, x, 2.6)) == GREEN for x in (3.7, 4.3)]
    assert greens == [reaches_3_7, reaches_4_3]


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


def test_polygon_takes_one_shot_iterables(qapp, tmp_path):
    pairs = [(6.0, 1.0), (9.0, 1.0), (7.5, 4.0)]

    def draw(context):
        context.polygon(zip([1.0, 4.0, 2.5], [1.0, 1.0, 4.0]), _pen(RED), _brush(RED))
        context.polygon((pair for pair in pairs), _pen(GREEN), _brush(GREEN))

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 2.5, 1.5, radius=2)
    assert _has_ink(image, rect, 7.5, 1.5, radius=2)
    _save(plot, tmp_path)


def test_polygon_takes_numpy_and_pairs(qapp, tmp_path):
    def draw(context):
        context.polygon(np.array([[1.0, 1.0], [4.0, 1.0], [2.5, 4.0]]),
                        _pen(RED), _brush(RED))
        context.polygon([(6.0, 1.0), (9.0, 1.0), (7.5, 4.0)],
                        _pen(GREEN), _brush(GREEN))

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 2.5, 1.5, radius=2)
    assert _has_ink(image, rect, 7.5, 1.5, radius=2)
    _save(plot, tmp_path)


def test_nan_radius_is_accepted_and_bool_pairs_refused(qapp, tmp_path):
    errors = {}

    def draw(context):
        context.circle(QCP.Data(2.0, 2.0), float("nan"), _pen(RED), _brush(RED))
        context.circle(QCP.Data(4.0, 2.0), QCP.PixelLength(float("nan")), _pen(RED),
                       _brush(RED))
        context.roundedRect(QCP.Data(1.0, 5.0), QCP.Data(3.0, 7.0),
                            QCP.PixelLength(float("nan")), _pen(BLUE), _brush(BLUE))
        context.rect(QRectF(6.0, 1.0, 2.0, 2.0), _pen(GREEN), _brush(GREEN))
        calls = {
            "polyline": lambda: context.polyline([(True, 1.0), (2.0, 3.0)], _pen(RED)),
            "markers": lambda: context.markers(
                [(1.0, False)], QCPScatterStyle(QCPScatterStyle.ssDisc, RED, 8)),
        }
        for name, call in calls.items():
            try:
                call()
            except TypeError as error:
                errors[name] = error

    plot, rect, item, image = _draw_and_image(draw)
    assert set(errors) == {"polyline", "markers"}
    assert _has_ink(image, rect, 7.0, 2.0, radius=1)
    _save(plot, tmp_path)


def test_polyline_takes_one_shot_iterables(qapp, tmp_path):
    xs = [1.5, 5.0, 8.5]

    def draw(context):
        context.polyline(zip(xs, [1.5, 1.5, 1.5]), _pen(RED, 5))
        context.polyline((QCP.Data(x, 4.0) for x in xs), _pen(GREEN, 5))

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 3.0, 1.5, radius=2)
    assert _has_ink(image, rect, 6.5, 1.5, radius=2)
    assert _has_ink(image, rect, 3.0, 4.0, radius=2)
    assert _has_ink(image, rect, 6.5, 4.0, radius=2)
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


def test_triangles(qapp, tmp_path):
    errors = []

    def draw(context):
        corners = np.array([[1, 1], [4, 1], [1, 4], [6, 1], [9, 1], [9, 4]], dtype=float)
        context.triangles(corners, [RED, BLUE])
        for bad in (corners[:4], corners):
            try:
                context.triangles(bad, [RED])
            except ValueError as error:
                errors.append(str(error))

    plot, rect, item, image = _draw_and_image(draw)
    assert _has_ink(image, rect, 2.0, 2.0, radius=1)
    assert _has_ink(image, rect, 8.0, 2.0, radius=1)
    assert errors == ["corners must have three points for each triangle", "colors must have one entry per triangle"]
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
    assert item.calls >= 1
    assert _has_ink(image, rect, 2.1, 7.9, radius=12)
    assert _has_ink(image, rect, 2.1, 5.4, radius=12)
    assert _has_ink(image, rect, 2.1, 3.4, radius=12)
    _save(plot, tmp_path)


def test_path_image_and_queried_members(qapp, tmp_path):
    record = {}

    def draw(context):
        record["transform"] = context.transform()
        context.noteTransformDependency()
        record["clip"] = context.clip()
        record["theme"] = context.theme()
        record["key_window"] = context.keyWindow()
        record["value_window"] = context.valueWindow()
        record["exporting"] = context.exporting()
        context.setDataIndex(3)
        context.setPart(2)
        context.recordEveryFrame()

        path = QPainterPath()
        path.addRect(QRectF(0.0, 0.0, 60.0, 50.0))
        context.path(QCP.Pixels(80.0, 80.0), path, _pen(RED), _brush(RED))

        image = QImage(8, 8, QImage.Format.Format_ARGB32)
        image.fill(GREEN)
        context.image(QCP.Data(6.0, 6.0), QCP.Data(9.0, 9.0), image)

    plot, rect, item, image = _draw_and_image(draw)
    assert isinstance(record["transform"], QCPTransform)
    assert hasattr(record["transform"].map(QCP.Data(5.0, 5.0)), "x")
    assert isinstance(record["clip"], QRectF)
    assert record["theme"] is not None
    assert isinstance(record["key_window"], QCPKeyWindow)
    assert record["value_window"].lower == pytest.approx(plot.yAxis.range().lower - plot.yAxis.range().size())
    assert isinstance(record["exporting"], bool)
    assert image.pixelColor(110, 105).rgb() == RED.rgb()
    assert _has_ink(image, rect, 6.3, 6.3, radius=1)
    assert _has_ink(image, rect, 8.7, 8.7, radius=1)
    assert _has_ink(image, rect, 7.5, 7.5, radius=2)
    assert not _has_ink(image, rect, 5.4, 6.3, radius=1)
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
            "text": lambda: context.text(QCP.Data(2.0, 8.0), 123, QCPTextStyle(), QSize(10, 10)),
        }
        for name, call in calls.items():
            try:
                call()
            except (TypeError, ValueError) as error:
                errors[name] = error

    plot, rect, item, image = _draw_and_image(draw)
    assert set(errors) == {"position", "ragged", "shape", "colors", "fill", "errorbars", "ends", "text"}
    assert isinstance(errors["position"], TypeError)
    assert "position" in str(errors["position"]).lower() or "QCP.Data" in str(errors["position"])
    assert isinstance(errors["text"], TypeError)
    assert "text" in str(errors["text"]).lower() or "QString" in str(errors["text"])
    for name in ("ragged", "shape", "colors", "fill", "errorbars", "ends"):
        assert isinstance(errors[name], ValueError), (name, errors[name])
    assert _has_ink(image, rect, 5.0, 5.0, radius=1)
    _save(plot, tmp_path)



def test_replacing_a_theme_leaves_the_old_wrapper_usable(qapp):
    themes = []

    def draw(context):
        themes.append(context.theme())
        context.rect(QRectF(1.0, 1.0, 2.0, 2.0), _pen(RED), _brush(RED))

    plot, rect = _shown_plot()
    first = NeoQCP.QCPTheme()
    plot.setTheme(first)
    item = DrawItem(draw)
    assert plot.add(item) is item
    plot.replot()
    kept = themes[-1]
    assert isinstance(kept.background(), QColor)

    second = NeoQCP.QCPTheme.dark(plot)
    plot.setTheme(second)
    assert isinstance(kept.background(), QColor)

    t1 = plot.theme()
    assert plot.setTheme(first) is None
    assert isinstance(t1.background(), QColor)
    assert plot.setTheme(t1) is None
    assert plot.theme() is t1


def test_theme_of_a_themeless_extent_draw_is_a_fresh_default(qapp):
    themes = []

    class ThemeItem(QCPItem):
        def __init__(self):
            super().__init__()
            self._anchor = self.createPosition("anchor")
            self._anchor.set(QCP.Data(1.0, 2.0))

        def draw(self, context):
            theme = context.theme()
            themes.append(theme)
            if len(themes) == 1:
                theme.setBackground(QColor(1, 2, 3))
            context.rect(QRectF(1.0, 1.0, 2.0, 2.0), _pen(RED), _brush(RED))

    first, second = ThemeItem(), ThemeItem()
    first.dataRect()
    second.dataRect()
    assert len(themes) == 2
    assert themes[0] is not themes[1]
    assert themes[0].background() == QColor(1, 2, 3)
    assert themes[1].background() != QColor(1, 2, 3)
    assert themes[1].background() == NeoQCP.QCPTheme().background()


def test_deleting_the_plot_invalidates_kept_theme_wrappers(qapp):
    themes = []

    def draw(context):
        themes.append(context.theme())
        context.rect(QRectF(1.0, 1.0, 2.0, 2.0), _pen(RED), _brush(RED))

    plot, rect = _shown_plot()
    item = DrawItem(draw)
    assert plot.add(item) is item
    t1 = plot.theme()
    plot.replot()
    kept = themes[-1]
    assert isinstance(kept.background(), QColor)
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        kept.background()
    with pytest.raises(RuntimeError):
        t1.background()



def test_nan_points_are_a_gap_and_a_nan_position_does_not_crash(qapp, tmp_path):
    def draw(context):
        context.polyline([[1.5, 8.5], [3.5, 8.5], [float("nan"), float("nan")],
                          [6.5, 8.5], [8.5, 8.5]], _pen(RED, 7))
        style = QCPScatterStyle(QCPScatterStyle.ssDisc, RED, 14)
        context.markers(np.array([[2.0, 5.5], [np.nan, np.nan], [8.0, 5.5]]), style)
        context.line(QCP.Data(float("nan"), 2.0), QCP.Data(8.0, 2.0), _pen(GREEN, 3))
        context.rect(QRectF(1.0, 0.5, 2.0, 1.5), _pen(BLUE), _brush(BLUE))

    plot, rect, item, image = _draw_and_image(draw)
    assert item.calls == 1
    assert _has_ink(image, rect, 2.5, 8.5, radius=1)
    assert not _has_ink(image, rect, 5.0, 8.5, radius=1)
    assert _has_ink(image, rect, 7.5, 8.5, radius=1)
    assert _has_ink(image, rect, 2.0, 5.5, radius=2)
    assert not _has_ink(image, rect, 5.0, 5.5, radius=1)
    assert _has_ink(image, rect, 8.0, 5.5, radius=2)
    assert _has_ink(image, rect, 2.0, 1.25, radius=2)
    _save(plot, tmp_path)


def test_colors_none_means_no_colors(qapp, tmp_path):
    def draw(context):
        style = QCPScatterStyle(QCPScatterStyle.ssDisc, RED, 14)
        context.polyline(np.array([[1.5, 8.0], [8.5, 8.0]]), None, _pen(GREEN, 5))
        context.markers(np.array([[2.0, 4.5], [8.0, 4.5]]), None, style)
        context.polyline([QCP.Data(1.5, 1.5), QCP.Data(8.5, 1.5)], None, _pen(BLUE, 5))

    plot, rect, item, image = _draw_and_image(draw)
    assert item.calls == 1
    assert _has_ink(image, rect, 5.0, 8.0, radius=2)
    assert _has_ink(image, rect, 2.0, 4.5, radius=3)
    assert _has_ink(image, rect, 5.0, 1.5, radius=2)
    _save(plot, tmp_path)


def test_empty_point_arrays_and_position_lists_record_nothing(qapp, tmp_path):
    def draw(context):
        style = QCPScatterStyle(QCPScatterStyle.ssDisc, RED, 14)
        context.polyline([], _pen(RED))
        context.polyline(np.zeros((0, 2)), _pen(RED))
        context.polyline([], None, _pen(RED))
        context.polygon([], _pen(RED), _brush(RED))
        context.fillBetween([], [], _brush(BLUE))
        context.markers([], style)
        context.markers(np.zeros((0, 2)), style)
        context.errorBars([], [], _pen(RED))
        context.errorBars([], [], True, 5.0, 0.0, _pen(RED))

    plot, rect, item, image = _draw_and_image(draw)
    assert item.calls == 1
    assert image.pixelColor(_pixel(rect, 5.0, 5.0)).rgb() == _background(image, rect)
    _save(plot, tmp_path)


def test_translucent_marker_color_keeps_its_alpha(qapp, tmp_path):
    def draw(context):
        style = QCPScatterStyle(QCPScatterStyle.ssDisc, QColor(0, 0, 0), 24)
        context.markers(np.array([[5.0, 5.0]]), [QColor(255, 0, 0, 80)], style)

    plot, rect, item, image = _draw_and_image(draw)
    pixel = image.pixelColor(_pixel(rect, 5.0, 5.0))
    assert pixel.red() > 180
    assert pixel.green() > 30
    assert pixel.blue() > 30
    _save(plot, tmp_path)
