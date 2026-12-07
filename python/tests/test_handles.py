"""Handles and ownership: empty handles are None, a returned object keeps its plot alive,
and the plot's own deletion or re-gridding invalidates a held object without a crash."""

import gc
import weakref

import numpy as np
import pytest
import shiboken6
from PySide6.QtWidgets import QApplication

import NeoQCP


def test_axis_rect_out_of_range_is_none(qapp):
    plot = NeoQCP.QCustomPlot()
    assert plot.axisRect(5) is None
    assert plot.axisRect(9, 9) is None


def test_returned_rect_keeps_its_plot_alive(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    del plot
    gc.collect()
    assert isinstance(rect.line(np.arange(3.0), np.ones(3)), NeoQCP.QCPGraph)


def test_deleting_the_plot_invalidates_held_objects(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    axis = rect.xAxis()
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        rect.yAxis()
    with pytest.raises(RuntimeError):
        axis.range()


def test_regridding_the_plot_does_not_crash_a_held_rect(qapp):
    # NeoQCP retires the rect it drops rather than deleting it, so it stays usable.
    plot = NeoQCP.QCustomPlot()
    plot.setAxisRectGrid(2, 1)
    rect = plot.axisRect(1, 0)
    plot.setAxisRectGrid(1, 1)
    QApplication.processEvents()
    try:
        rect.yAxis()
    except RuntimeError:
        pass


def test_base_classes_are_python_classes(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    assert isinstance(axis, NeoQCP.QCPAxisBase)
    assert isinstance(NeoQCP.QCustomPlot().axisRect().line([0.0], [1.0]), NeoQCP.QCPPlottable)


def test_layers_are_objects_or_none(qapp):
    plot = NeoQCP.QCustomPlot()
    assert plot.layer("no such layer") is None
    layer = plot.currentLayer()
    assert isinstance(layer, NeoQCP.QCPLayer)
    assert layer.parentPlot() is plot


def test_deleting_the_plot_invalidates_a_held_layer(qapp):
    plot = NeoQCP.QCustomPlot()
    layer = plot.currentLayer()
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        layer.name()


def test_parent_plot_does_not_keep_the_plot_alive_forever(qapp):
    def make_plot_with_parent_call():
        plot = NeoQCP.QCustomPlot()
        plot.currentLayer().parentPlot()
        return weakref.ref(plot)

    plot_ref = make_plot_with_parent_call()
    gc.collect()
    assert plot_ref() is None


def test_watcher_attaches_even_when_wrapper_came_from_find_children(qapp):
    plot = NeoQCP.QCustomPlot()
    held = plot.findChildren(NeoQCP.QCPAxisRect)[0]
    plot.axisRect()
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        held.objectName()
