"""Handles and ownership: empty handles are None, a returned object keeps its plot alive,
and the plot's own deletion or re-gridding invalidates a held object without a crash."""

import gc
import weakref

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent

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
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        held.objectName()


def test_generic_handle_return_keeps_plot_alive(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    graph = rect.line([0, 1], [0, 1])
    assert isinstance(graph.keyAxis(), NeoQCP.QCPAxis)
    gc.collect()
    assert graph.keyAxis().range().upper >= 1


def test_signal_part_argument_after_removal_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    stored = []
    plot.plottableClick.connect(lambda plottable, index, event: stored.append(plottable))
    plot.plottableClick.emit(graph, 0, None)
    assert stored[0].name() == graph.name()
    plot.removePlottable(0)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    with pytest.raises(RuntimeError):
        stored[0].name()


def test_destroyed_hook_finds_every_wrapper_at_an_address(qapp):
    # A wrapper kept by the user outlives its object's address, so a second wrapper can
    # be made at the same address. The destruction hook must invalidate both.
    old_plot = NeoQCP.QCustomPlot()
    old_rect = old_plot.axisRect()
    shiboken6.delete(old_plot)
    new_plot = NeoQCP.QCustomPlot()
    new_rect = new_plot.axisRect()
    shiboken6.delete(new_plot)
    with pytest.raises(RuntimeError):
        new_rect.xAxis()
    with pytest.raises(RuntimeError):
        old_rect.xAxis()



def test_raw_part_return_keeps_plot_alive_and_is_invalidated(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.firstAxisRect()
    gc.collect()
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        rect.xAxis()


def test_added_layer_is_an_owned_object(qapp):
    plot = NeoQCP.QCustomPlot()
    layer = plot.addLayer("extra")
    assert isinstance(layer, NeoQCP.QCPLayer)
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        layer.name()
