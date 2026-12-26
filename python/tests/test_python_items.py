"""Python items: a QCPItem subclass records through QCPDrawContext, receives
QCPMouseEvent handlers, and joins a plot with QCustomPlot.add."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
import contextlib
import gc
import sys
import warnings
import weakref

import pytest
import shiboken6
from PySide6.QtCore import (QCoreApplication, QEvent, QEventLoop, QPoint, QPointF, QRectF, Qt,
                            QTimer)
from PySide6.QtGui import QBrush, QColor, QPen
from PySide6.QtTest import QTest

import NeoQCP
from NeoQCP import QCP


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
    rect = plot.axisRect()
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    plot.replot()
    return plot, rect


def _pixel(rect, key, value):
    return QPoint(
        round(rect.xAxis().coordToPixel(key)),
        round(rect.yAxis().coordToPixel(value)),
    )


def _image(plot):
    return plot.toPixmap(QCPExportOptions(size=QSize(640, 480))).toImage()


def _is_red(image, point):
    color = image.pixelColor(point.x(), point.y())
    return color.red() > 180 and color.green() < 100 and color.blue() < 100


class BarItem(NeoQCP.QCPItem):
    def __init__(self, x=5.0, width=0.4, color=QColor(214, 39, 40)):
        super().__init__()
        self.x_pos = self.createPosition("x")
        self.x_pos.set(QCP.Data(x, 0.0))
        self.width = width
        self.color = color
        self.draws = []
        self.legend_contexts = []

    def draw(self, context):
        x = self.x_pos.key()
        self.draws.append(x)
        context.rect(
            QRectF(x - self.width / 2.0, -1.0, self.width, 2.0),
            QPen(self.color, 2),
            QBrush(self.color),
        )

    def drawLegendIcon(self, context):
        self.legend_contexts.append(context)
        context.rect(QRectF(0.0, 0.0, 1.0, 1.0), QPen(self.color), QBrush(self.color))


class KeptContextItem(BarItem):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.kept_context = None

    def draw(self, context):
        super().draw(context)
        self.kept_context = context


class RaisingItem(BarItem):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.calls = 0
        self.raise_now = False

    def draw(self, context):
        self.calls += 1
        if self.raise_now:
            raise ValueError("draw boom")
        super().draw(context)


class SelfUpdatingItem(BarItem):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.calls = 0

    def draw(self, context):
        self.calls += 1
        self.update()
        super().draw(context)


class NoDrawItem(NeoQCP.QCPItem):
    def __init__(self):
        super().__init__()


class WrongArgsItem(BarItem):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.error = None

    def draw(self, context):
        try:
            context.rect("not a rect", QPen(), QBrush())
        except TypeError as error:
            self.error = error
        context.rect(QRectF(float("nan"), 0.0, 1.0, 1.0), QPen(self.color), QBrush(self.color))
        context.rect(QRectF(), QPen(self.color), QBrush(self.color))
        super().draw(context)


class MouseItem(BarItem):
    def __init__(self, *args, **kwargs):
        kwargs.setdefault("width", 2.0)
        super().__init__(*args, **kwargs)
        self.events = []

    def _snapshot(self, event):
        data = event.data()
        last = event.lastData()
        pixels = event.pixels()
        last_pixels = event.lastPixels()
        moved = event.moved()
        return {
            "data": (data.x, data.y),
            "lastData": (last.x, last.y),
            "pixels": (pixels.x, pixels.y),
            "lastPixels": (last_pixels.x, last_pixels.y),
            "moved": (moved.dx, moved.dy),
            "part": event.part(),
            "button": event.button(),
            "buttons": event.buttons(),
            "modifiers": event.modifiers(),
            "isAccepted": event.isAccepted(),
            "details": event.details(),
        }

    def _record(self, kind, event):
        event.accept()
        self.events.append((kind, self._snapshot(event)))

    def mousePressEvent(self, event):
        accepted_at_entry = event.isAccepted()
        event.ignore()
        ignored = not event.isAccepted()
        event.accept()
        snapshot = self._snapshot(event)
        snapshot["accepted_at_entry"] = accepted_at_entry
        snapshot["ignored"] = ignored
        self.events.append(("press", snapshot))

    def mouseMoveEvent(self, event):
        self._record("move", event)

    def mouseReleaseEvent(self, event):
        self._record("release", event)

    def mouseDoubleClickEvent(self, event):
        self._record("double", event)


class RaisingMouseItem(MouseItem):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.raise_press = True

    def mousePressEvent(self, event):
        if self.raise_press:
            self.raise_press = False
            raise ValueError("mouse press boom")
        super().mousePressEvent(event)


class KeptEventItem(MouseItem):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.kept = None

    def mousePressEvent(self, event):
        self.kept = event
        event.accept()


def _events(item, kind):
    return [payload for name, payload in item.events if name == kind]


def test_a_python_item_draws_and_update_redraws(qapp):
    plot, rect = _shown_plot()
    item = BarItem(x=5.0)
    assert plot.add(item) is item
    plot.replot()

    point = _pixel(rect, 5.0, 0.0)
    image = _image(plot)
    assert _is_red(image, point)

    item.x_pos.set(QCP.Data(8.0, 0.0))
    item.update()
    plot.replot()
    image = _image(plot)
    assert _is_red(image, _pixel(rect, 8.0, 0.0))
    assert not _is_red(image, point)


def test_data_rect_reflects_the_recording(qapp):
    plot, _ = _shown_plot()
    item = BarItem(x=5.0, width=0.4)
    assert plot.add(item) is item
    plot.replot()
    box = item.dataRect()
    assert (box.x(), box.y(), box.width(), box.height()) == pytest.approx((4.8, -1.0, 0.4, 2.0), abs=1e-6)


def test_plot_add_refuses_parts_that_already_belong_to_a_plot(qapp):
    plot = NeoQCP.QCustomPlot()
    line = plot.addLine()
    count = plot.itemCount()
    with pytest.warns(NeoQCP.MisuseWarning):
        assert plot.add(line) is None
    assert plot.itemCount() == count
    assert isinstance(line.dataRect(), QRectF)

    plot, rect = _shown_plot()
    item = BarItem(x=5.0)
    assert plot.add(item) is item
    with pytest.warns(NeoQCP.MisuseWarning):
        assert plot.add(item) is None
    plot.replot()
    assert _is_red(_image(plot), _pixel(rect, 5.0, 0.0))
    assert item.draws

    other = NeoQCP.QCustomPlot()
    with pytest.warns(NeoQCP.MisuseWarning):
        assert other.add(item) is None
    assert other.itemCount() == 0
    assert item.x_pos.key() == pytest.approx(5.0)


def test_plot_add_refuses_an_object_of_the_wrong_type(qapp):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(TypeError):
        plot.add(42)


def test_plot_add_adopts_a_python_plottable_and_refuses_it_twice(qapp):
    class PlainPlottable(NeoQCP.QCPPlottable):
        def draw(self, context):
            pass

    plot = NeoQCP.QCustomPlot()
    plottable = PlainPlottable()
    count = plot.plottableCount()
    assert plot.add(plottable) is plottable
    assert plot.plottableCount() == count + 1
    with pytest.warns(NeoQCP.MisuseWarning):
        assert plot.add(plottable) is None
    assert plot.plottableCount() == count + 1


def test_a_raising_draw_is_unraisable_and_other_items_still_paint(qapp):
    plot, rect = _shown_plot()
    good = BarItem(x=3.0)
    bad = RaisingItem(x=7.0)
    assert plot.add(good) is good
    assert plot.add(bad) is bad
    bad.raise_now = True

    with _unraisable_reports() as reports:
        plot.replot()
    assert any(isinstance(error, ValueError) for error in reports)
    assert good.draws
    assert bad.calls >= 1
    assert _is_red(_image(plot), _pixel(rect, 3.0, 0.0))

    calls = bad.calls
    bad.raise_now = False
    bad.update()
    plot.replot()
    assert bad.calls > calls
    assert _is_red(_image(plot), _pixel(rect, 7.0, 0.0))


def test_a_raising_draw_under_a_blocking_event_loop_goes_through_excepthook(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.resize(400, 300)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    item = RaisingItem(x=7.0)
    item.raise_now = True
    assert plot.add(item) is item

    exceptions = []
    previous_excepthook = sys.excepthook
    sys.excepthook = lambda exc_type, exc, traceback: exceptions.append(exc)
    try:
        loop = QEventLoop()
        QTimer.singleShot(0, plot.replot)
        QTimer.singleShot(50, loop.quit)
        with _unraisable_reports() as unraisable:
            loop.exec()
    finally:
        sys.excepthook = previous_excepthook

    assert len(exceptions) == 1
    assert isinstance(exceptions[0], ValueError)
    assert unraisable == []
    assert item.calls >= 1


def test_update_inside_draw_is_misuse_and_draw_runs_again_after_update(qapp):
    plot, rect = _shown_plot()
    good = BarItem(x=3.0)
    item = SelfUpdatingItem(x=7.0)
    assert plot.add(good) is good
    assert plot.add(item) is item

    with _unraisable_reports() as reports, warnings.catch_warnings():
        warnings.simplefilter("error")
        plot.replot()
    assert any(isinstance(error, NeoQCP.MisuseWarning) for error in reports)
    assert item.calls >= 1
    assert _is_red(_image(plot), _pixel(rect, 3.0, 0.0))

    calls = item.calls
    item.update()
    with pytest.warns(NeoQCP.MisuseWarning):
        plot.replot()
    assert item.calls > calls


def test_a_deleted_plot_frees_a_python_item_and_invalidates_its_wrapper(qapp):
    plot = NeoQCP.QCustomPlot()
    item = BarItem(x=5.0)
    assert plot.add(item) is item
    plot_ref = weakref.ref(plot)
    del plot
    gc.collect()
    assert plot_ref() is None
    with pytest.raises(RuntimeError):
        item.dataRect()


def test_dropping_the_last_python_reference_keeps_the_item_in_the_plot(qapp):
    plot, rect = _shown_plot()
    item = BarItem(x=5.0)
    assert plot.add(item) is item
    del item
    gc.collect()
    assert plot.itemCount() == 1
    plot.replot()
    assert _is_red(_image(plot), _pixel(rect, 5.0, 0.0))


def test_remove_item_invalidates_the_python_object(qapp):
    plot, _ = _shown_plot()
    item = BarItem(x=5.0)
    assert plot.add(item) is item
    plot.removeItem(item)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
    assert plot.itemCount() == 0
    with pytest.raises(RuntimeError):
        item.dataRect()


def test_kept_draw_context_raises_after_draw(qapp):
    plot, _ = _shown_plot()
    item = KeptContextItem(x=5.0)
    assert plot.add(item) is item
    plot.replot()
    assert item.kept_context is not None
    with pytest.raises(RuntimeError):
        item.kept_context.rect(QRectF(0.0, 0.0, 1.0, 1.0), QPen(), QBrush())


def test_kept_mouse_event_raises_after_the_handler(qapp):
    plot, rect = _shown_plot()
    item = KeptEventItem(x=5.0)
    assert plot.add(item) is item
    plot.replot()
    QTest.mousePress(
        plot,
        Qt.MouseButton.LeftButton,
        Qt.KeyboardModifier.NoModifier,
        _pixel(rect, 5.0, 0.0),
    )
    assert item.kept is not None
    with pytest.raises(RuntimeError):
        item.kept.data()


def test_synthetic_press_move_release_reaches_the_item_overrides(qapp):
    plot, rect = _shown_plot()
    item = MouseItem(x=5.0)
    assert plot.add(item) is item
    plot.replot()

    press_pixel = _pixel(rect, 5.0, 0.0)
    move_pixel = _pixel(rect, 6.0, 0.5)
    release_pixel = _pixel(rect, 6.5, 0.2)

    QTest.mousePress(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, press_pixel)
    QTest.mouseMove(plot, move_pixel)
    QTest.mouseRelease(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, release_pixel)

    presses = _events(item, "press")
    moves = _events(item, "move")
    releases = _events(item, "release")
    assert presses and moves and releases

    press = presses[0]
    assert press["data"] == pytest.approx((5.0, 0.0), abs=0.08)
    assert press["lastData"] == pytest.approx((5.0, 0.0), abs=0.08)
    assert press["pixels"] == (press_pixel.x(), press_pixel.y())
    assert press["lastPixels"] == (press_pixel.x(), press_pixel.y())
    assert press["part"] == -1
    assert press["accepted_at_entry"] is True
    assert press["ignored"] is True
    assert press["isAccepted"] is True
    assert press["button"] == Qt.MouseButton.LeftButton
    assert press["modifiers"] == Qt.KeyboardModifier.NoModifier

    move = moves[0]
    assert move["data"] == pytest.approx((6.0, 0.5), abs=0.08)
    assert move["lastData"] == pytest.approx((5.0, 0.0), abs=0.08)
    assert move["pixels"] == (move_pixel.x(), move_pixel.y())
    assert move["moved"] == (move_pixel.x() - press_pixel.x(), move_pixel.y() - press_pixel.y())

    release = releases[0]
    assert release["data"] == pytest.approx((6.5, 0.2), abs=0.08)
    assert release["lastData"] == pytest.approx((6.0, 0.5), abs=0.08)


def test_a_raising_mouse_handler_is_unraisable_and_the_next_press_reaches_it(qapp):
    plot, rect = _shown_plot()
    item = RaisingMouseItem(x=5.0)
    assert plot.add(item) is item
    plot.replot()
    press_pixel = _pixel(rect, 5.0, 0.0)
    with _unraisable_reports() as reports:
        QTest.mousePress(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         press_pixel)
        QTest.mouseRelease(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                           press_pixel)
    assert len(reports) == 1
    assert isinstance(reports[0], ValueError)
    assert _events(item, "press") == []
    with _unraisable_reports() as reports:
        QTest.mousePress(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         press_pixel)
        QTest.mouseRelease(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                           press_pixel)
    assert reports == []
    assert len(_events(item, "press")) == 1


def test_synthetic_double_click_reaches_the_item_override(qapp):
    plot, rect = _shown_plot()
    item = MouseItem(x=5.0)
    assert plot.add(item) is item
    plot.replot()
    press_pixel = _pixel(rect, 5.0, 0.0)
    QTest.mouseDClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, press_pixel)
    doubles = _events(item, "double")
    assert doubles
    assert doubles[0]["data"] == pytest.approx((5.0, 0.0), abs=0.08)


def test_wrong_context_arguments_raise_and_leave_the_recording_usable(qapp):
    plot, rect = _shown_plot()
    item = WrongArgsItem(x=5.0)
    assert plot.add(item) is item
    plot.replot()
    assert isinstance(item.error, TypeError)
    assert _is_red(_image(plot), _pixel(rect, 5.0, 0.0))


def test_a_missing_draw_reports_unraisable_and_other_items_still_paint(qapp):
    plot, rect = _shown_plot()
    good = BarItem(x=3.0)
    bad = NoDrawItem()
    assert plot.add(good) is good
    assert plot.add(bad) is bad
    with _unraisable_reports() as reports:
        plot.replot()
        image = _image(plot)
    assert any(isinstance(error, NotImplementedError) for error in reports)
    assert _is_red(image, _pixel(rect, 3.0, 0.0))


def test_draw_context_and_mouse_event_have_no_python_constructor():
    with pytest.raises((TypeError, NotImplementedError)):
        NeoQCP.QCPDrawContext()
    with pytest.raises((TypeError, NotImplementedError)):
        NeoQCP.QCPMouseEvent()


def test_base_item_is_still_abstract():
    with pytest.raises(NotImplementedError, match="cannot be instantiated"):
        NeoQCP.QCPItem()
