"""Removed parts and refused ranges: a rect a new grid removed, or a plot that was
deleted, raises RuntimeError from Python; a refused range warns and keeps the old range."""

import gc
import os
import subprocess
import sys
import textwrap

import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, QtMsgType, qInstallMessageHandler

import NeoQCP


def test_a_rect_removed_by_a_new_grid_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.setAxisRectGrid(2, 1)
    lower = plot.axisRect(1, 0)
    plot.setAxisRectGrid(1, 1)              # the lower rect leaves the plot, freed by deleteLater
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    with pytest.raises(RuntimeError):
        lower.xAxis()


def test_a_rect_of_a_deleted_plot_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    # `del plot` does not delete the plot: the rect keeps it alive, as an Axes keeps its Figure.
    shiboken6.delete(plot)
    gc.collect()
    with pytest.raises(RuntimeError):
        rect.xAxis()


def test_a_refused_range_warns_and_keeps_the_range(qapp):
    # capfd misses Qt's default handler output under pytest's fd capture, so the warning is
    # read through a message handler instead; it must be a warning, not an abort.
    messages = []
    previous = qInstallMessageHandler(lambda mode, context, message: messages.append((mode, message)))
    try:
        axis = NeoQCP.QCustomPlot().axisRect().xAxis()
        axis.setRange(0, 5)
        axis.setRange(1e300, 1e301)
    finally:
        qInstallMessageHandler(previous)
    r = axis.range()
    assert (r.lower, r.upper) == (0, 5)
    assert any(
        mode == QtMsgType.QtWarningMsg and "outside the bounds the axis can show" in message
        for mode, message in messages
    )


def test_a_rect_collected_in_a_cycle_does_not_crash_the_next_plot(qapp):
    # The cycle's garbage collection frees the rect's plot, whose C++ teardown invalidates the rect
    # wrapper while the collector is still clearing it.
    cycle = [NeoQCP.QCustomPlot().axisRect()]
    cycle.append(cycle)
    del cycle
    gc.collect()
    NeoQCP.QCustomPlot().axisRect().xAxis().range()


def test_a_new_rect_at_a_freed_address_is_usable(qapp):
    # A freed rect's address is reused by the next rect; the new rect must not get the dead wrapper.
    plot = NeoQCP.QCustomPlot()
    plot.setAxisRectGrid(2, 1)
    lower = plot.axisRect(1, 0)
    address = shiboken6.getCppPointer(lower)[0]
    plot.setAxisRectGrid(1, 1)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    for _ in range(100):
        plot.setAxisRectGrid(2, 1)
        rect = plot.axisRect(1, 0)
        if shiboken6.getCppPointer(rect)[0] == address:
            break
        plot.setAxisRectGrid(1, 1)
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    else:
        pytest.skip("the allocator never reused the freed rect's address (seen on macOS)")
    assert rect.xAxis() is not None
    del lower
    gc.collect()
    assert rect.xAxis() is not None


# A plottable that reaches Python only as a plottableClick argument, fired by a real mouse click
# from C++. The script runs in a subprocess: a use-after-free there crashes the child, not pytest.
CLICKED_THEN_REMOVED = textwrap.dedent("""
    import gc, sys
    from PySide6.QtCore import QCoreApplication, QEvent, QPoint, Qt
    from PySide6.QtTest import QTest
    from PySide6.QtWidgets import QApplication
    import NeoQCP

    app = QApplication([])
    plot = NeoQCP.QCustomPlot()
    plot.resize(400, 300)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    rect = plot.axisRect()
    x, y = rect.xAxis(), rect.yAxis()
    x.setRange(0, 10)
    y.setRange(-1, 1)
    rect.line([0.0, 10.0], [0.0, 0.0])
    plot.replot()
    stored = []
    plot.plottableClick.connect(lambda part, index, event: stored.append(part))
    pixel = QPoint(round(x.coordToPixel(5.0)), round(y.coordToPixel(0.0)))
    QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, pixel)
    if len(stored) != 1:
        sys.exit("NO_CLICK")
    gc.collect()
    plot.removePlottable(0)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    try:
        stored[0].name()
    except RuntimeError:
        print("RAISED")
        sys.exit(0)
    print("NO_ERROR")
    sys.exit(3)
""")


def test_a_part_from_a_cpp_click_is_invalidated_when_removed(qapp):
    result = subprocess.run(
        [sys.executable, "-c", CLICKED_THEN_REMOVED],
        capture_output=True, text=True, timeout=120,
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen"},
    )
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-500:])
    assert "RAISED" in result.stdout
