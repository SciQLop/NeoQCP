"""Mouse smoke tests for the interactive twins: every handler the twins override runs at least once."""

import contextlib
import sys

import pytest
from PySide6.QtCore import QPoint, Qt
from PySide6.QtTest import QTest

import asteroids
import brick_breaker
import lollipop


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


def test_clicking_the_asteroids_plot_without_a_mouse_handler_is_silent(qapp):
    plot = asteroids.make()
    rect = _shown(plot)

    with _unraisable_reports() as reports:
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         _pixel(rect, 50.0, 37.5))

    assert reports == []
