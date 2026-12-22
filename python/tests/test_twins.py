"""Smoke tests for the interactive twins: every handler the twins override runs at least once, and the
streaming twin's worker fills its graph and ends."""

import contextlib
import sys
import threading

import pytest
import shiboken6
from PySide6.QtCore import QPoint, Qt
from PySide6.QtTest import QTest

import brick_breaker
import lollipop
import streaming


@contextlib.contextmanager
def _unraisable_reports():
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


def _pixel(rect, x, y):
    return QPoint(
        round(rect.xAxis().coordToPixel(x)),
        round(rect.yAxis().coordToPixel(y)),
    )


def _shown(plot):
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    plot.replot()
    return plot.axisRect()


def test_dragging_the_brick_breaker_paddle_moves_it_without_an_unraisable(qapp):
    plot, _game, paddle, _ball, _bricks = brick_breaker._scene()
    rect = _shown(plot)
    assert paddle.centre() == pytest.approx(50.0)

    with _unraisable_reports() as reports:
        QTest.mousePress(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         _pixel(rect, 50.0, 2.75))
        QTest.mouseMove(plot, _pixel(rect, 80.0, 2.75))
        QTest.mouseRelease(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                           _pixel(rect, 80.0, 2.75))

    assert reports == []
    assert paddle.centre() == pytest.approx(80.0, abs=0.5)


def test_clicking_the_lollipop_selects_the_disc_under_the_cursor_without_an_unraisable(qapp):
    plot = lollipop.make()
    plot.rescaleAxes()
    rect = _shown(plot)

    with _unraisable_reports() as reports:
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         _pixel(rect, 3.0, 55.0))

    assert reports == []
    plottable = plot.plottable(0)
    assert plottable.selection().contains(2)



def test_the_streaming_worker_fills_the_graph_and_ends_with_the_plot(qapp, qtbot):
    plot, graph = streaming.make()
    worker = threading.Thread(target=streaming.stream, args=(graph.feed(),), daemon=True)
    worker.start()
    qtbot.waitUntil(lambda: graph.dataCount() > 0)
    shiboken6.delete(plot)
    worker.join(timeout=10)
    assert not worker.is_alive()
