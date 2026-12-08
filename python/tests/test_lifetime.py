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


# A part that reaches Python as a C++-emitted click argument, fired by a real mouse click. Each case
# runs in a subprocess: a use-after-free there crashes the child, not pytest.
# The script prints "RESULT <outcome>": RAISED (a stored part used after its part or plot is
# gone), KEPT VALID (the stored part keeps its plot alive and still works).
CLICK_SCRIPT = textwrap.dedent("""
    import gc, sys, weakref
    import shiboken6
    from PySide6.QtCore import QCoreApplication, QEvent, QPoint, Qt
    from PySide6.QtTest import QTest
    from PySide6.QtWidgets import QApplication
    import NeoQCP

    def scenario(case, mode):
        stored = []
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
        if case == "plottable":
            plot.plottableClick.connect(lambda part, index, event: stored.append(part))
            pixel = QPoint(round(x.coordToPixel(5.0)), round(y.coordToPixel(0.0)))
        else:
            plot.axisClick.connect(lambda axis, part, event: stored.append(axis))
            pixel = QPoint(round(x.coordToPixel(5.0)), rect.bottom() + 4)
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, pixel)
        if not stored:
            sys.exit("NO_CLICK")
        getattr(plot, "plottableClick" if case == "plottable" else "axisClick").disconnect()
        if mode == "remove":
            plot.removePlottable(0)
        return weakref.ref(plot), stored


    def touch(case, part):
        return part.name() if case == "plottable" else part.label()


    case, mode = sys.argv[1], sys.argv[2]
    app = QApplication([])
    plot_ref, stored = scenario(case, mode)
    gc.collect()
    part = stored[0]
    if mode == "remove":
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    if mode == "delete":
        shiboken6.delete(plot_ref())
    gc.collect()
    if mode == "keep":
        alive = plot_ref() is not None
        valid = touch(case, part) is not None
        print("RESULT", "KEPT VALID" if alive and valid else f"FREED alive={alive}")
        sys.exit(0)
    try:
        touch(case, part)
    except RuntimeError:
        print("RESULT RAISED")
        sys.exit(0)
    print("RESULT NO_ERROR")
    sys.exit(3)
""")


# axisClick's QCPAxis::SelectablePart argument cannot be converted to Python, so the signal never
# reaches the slot. Separate bug, see the findings file. Strict: flips to a failure once fixed.
AXIS_SIGNAL_XFAIL = pytest.mark.xfail(
    strict=True, reason="axisClick SelectablePart argument does not convert to Python (separate bug)")


@pytest.mark.parametrize(
    "case, mode, expected",
    [
        ("plottable", "remove", "RAISED"),
        ("plottable", "delete", "RAISED"),
        pytest.param("axis", "delete", "RAISED", marks=AXIS_SIGNAL_XFAIL),
    ],
)
def test_a_part_from_a_cpp_click_follows_its_plot(case, mode, expected):
    result = subprocess.run(
        [sys.executable, "-c", CLICK_SCRIPT, case, mode],
        capture_output=True, text=True, timeout=120,
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen"},
    )
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-500:])
    assert f"RESULT {expected}" in result.stdout, result.stdout


# A click part held by the caller, with the plot's only other reference dropped. Nothing else holds
# the plot here: the stored part must keep it alive, or the part is left pointing at a freed plot.
HELD_PART_SCRIPT = textwrap.dedent("""
    import gc, weakref
    from PySide6.QtCore import QPoint, Qt
    from PySide6.QtTest import QTest
    from PySide6.QtWidgets import QApplication
    import NeoQCP

    app = QApplication([])


    def clicked_part():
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
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         QPoint(round(x.coordToPixel(5.0)), round(y.coordToPixel(0.0))))
        plot.plottableClick.disconnect()
        return weakref.ref(plot), stored[0]


    plot_ref, part = clicked_part()
    gc.collect()
    if plot_ref() is None:
        print("RESULT FREED")
        raise SystemExit(0)
    print("RESULT", "KEPT VALID" if part.name() is not None else "INVALID")
""")


def test_a_held_click_part_keeps_its_plot_alive():
    result = subprocess.run(
        [sys.executable, "-c", HELD_PART_SCRIPT],
        capture_output=True, text=True, timeout=120,
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen"},
    )
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-500:])
    assert "RESULT KEPT VALID" in result.stdout, result.stdout
