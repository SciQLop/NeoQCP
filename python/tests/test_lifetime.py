"""Removed parts and refused ranges: a rect a new grid removed, or a plot that was
deleted, raises RuntimeError from Python; a refused range warns and keeps the old range."""

import gc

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
    assert NeoQCP.QCustomPlot() is not None
