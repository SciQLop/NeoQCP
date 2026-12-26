"""Handles and ownership: empty handles are None, a returned object keeps its plot alive,
and the plot's own deletion or re-gridding invalidates a held object without a crash."""

import gc
import weakref

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, QPoint, Qt
from PySide6.QtGui import QColor
from PySide6.QtTest import QTest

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
    points = []
    plot.plottableClick.connect(lambda plottable, point, event: (stored.append(plottable), points.append(point)))
    point = NeoQCP.QCPDataPoint()
    point.row = 0
    point.component = 0
    plot.plottableClick.emit(graph, point, None)
    assert stored[0].name() == graph.name()
    assert (points[0].row, points[0].component) == (0, 0)
    plot.removePlottable(0)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    with pytest.raises(RuntimeError):
        stored[0].name()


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


def test_selection_rect_is_a_readable_part(qapp):
    plot = NeoQCP.QCustomPlot()
    assert isinstance(plot.selectionRect(), NeoQCP.QCPSelectionRect)


def test_a_selection_rect_a_slot_kept_raises_once_its_plot_is_deleted(qapp):
    plot = NeoQCP.QCustomPlot()
    kept = []
    plot.selectionRectChanged.connect(kept.append)
    plot.setSelectionRect(NeoQCP.QCPSelectionRect(plot))
    assert len(kept) == 1 and isinstance(kept[0], NeoQCP.QCPSelectionRect)
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        kept[0].pen()


def test_setting_a_second_selection_rect_deletes_the_first(qapp):
    plot = NeoQCP.QCustomPlot()
    first = NeoQCP.QCPSelectionRect(plot)
    plot.setSelectionRect(first)
    second = NeoQCP.QCPSelectionRect(plot)
    plot.setSelectionRect(second)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
    assert plot.selectionRect() is second
    with pytest.raises(RuntimeError):
        first.pen()


def test_dropping_the_python_name_of_a_set_rect_then_drag_selecting_does_not_crash(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.resize(400, 300)
    plot.show()
    rect = plot.axisRect()
    rect.xAxis().setRange(0, 10)
    rect.yAxis().setRange(-1, 1)
    plot.replot()
    r = NeoQCP.QCPSelectionRect(plot)
    plot.setSelectionRect(r)
    del r
    gc.collect()
    accepted = []
    plot.selectionRect().accepted.connect(lambda rect, event: accepted.append(rect))
    plot.setSelectionRectMode(NeoQCP.QCP.SelectionRectMode.srmSelect)
    start = plot.axisRect().rect().center()    # inside the axis rect
    left, none = Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier
    QTest.mousePress(plot, left, none, start)
    QTest.mouseMove(plot, start + QPoint(30, 20))
    QTest.mouseRelease(plot, left, none, start + QPoint(30, 20))
    assert len(accepted) == 1 and not accepted[0].isNull()    # the drag really engaged
    assert plot.selectionRect() is not None
    plot.selectionRect().pen()


class _Rect(NeoQCP.QCPSelectionRect):
    pass


@pytest.mark.parametrize("make", [NeoQCP.QCPSelectionRect, _Rect])
def test_a_python_made_selection_rect_stays_with_the_plot_once_python_drops_it(qapp, make):
    plot = NeoQCP.QCustomPlot()
    plot.setSelectionRect(make(plot))
    gc.collect()
    assert isinstance(plot.selectionRect(), make)


def test_a_python_made_bars_group_stays_with_the_bars_once_python_drops_it(qapp):
    plot = NeoQCP.QCustomPlot()
    bars = plot.axisRect().bar([0.0, 1.0], [1.0, 2.0])
    group = NeoQCP.QCPBarsGroup(plot)
    group.setSpacing(7)
    bars.setBarsGroup(group)
    group_ref = weakref.ref(group)
    del group
    gc.collect()
    assert group_ref() is not None and group_ref().spacing() == 7
    plot.replot()


def test_a_python_made_theme_stays_with_the_plot_once_python_drops_it(qapp):
    plot = NeoQCP.QCustomPlot()
    theme = NeoQCP.QCPTheme(plot)
    theme.setBackground(QColor(1, 2, 3))
    plot.setTheme(theme)
    del theme
    gc.collect()
    assert plot.themeBackground() == QColor(1, 2, 3)
    plot.replot()


def test_a_python_made_part_with_no_plot_stays_python_s(qapp):
    # Made with no parent, nothing in C++ owns it: it stays Python's, and the setter keeps it alive while installed.
    plot = NeoQCP.QCustomPlot()
    theme = NeoQCP.QCPTheme()
    theme.setBackground(QColor(1, 2, 3))
    plot.setTheme(theme)
    assert shiboken6.ownedByPython(theme)
    del theme
    gc.collect()
    assert plot.themeBackground() == QColor(1, 2, 3)
    plot.replot()


def test_a_parentless_theme_is_kept_alive_while_installed(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.setTheme(NeoQCP.QCPTheme())
    gc.collect()
    assert plot.theme() is not None
    plot.replot()


def test_a_parentless_bars_group_is_kept_alive_while_installed(qapp):
    plot = NeoQCP.QCustomPlot()
    bars = plot.axisRect().bar([0.0, 1.0], [1.0, 2.0])
    bars.setBarsGroup(NeoQCP.QCPBarsGroup(None))
    gc.collect()
    assert bars.barsGroup() is not None
    plot.replot()


def test_bars_group_reader_reports_the_installed_group(qapp):
    plot = NeoQCP.QCustomPlot()
    bars = plot.axisRect().bar([0.0, 1.0], [1.0, 2.0])
    assert bars.barsGroup() is None
    group = plot.barsGroup()
    bars.setBarsGroup(group)
    assert bars.barsGroup() is group
    bars.setBarsGroup(None)
    assert bars.barsGroup() is None
    plot.replot()


def test_replacing_the_theme_releases_the_first_one(qapp):
    plot = NeoQCP.QCustomPlot()
    first = NeoQCP.QCPTheme()
    plot.setTheme(first)
    first_ref = weakref.ref(first)
    plot.setTheme(NeoQCP.QCPTheme())
    del first
    gc.collect()
    assert first_ref() is None
    assert plot.theme() is not None
    plot.replot()


def test_setting_no_theme_releases_the_kept_theme(qapp):
    # A null theme falls back to the plot's own default theme: the plot never has no theme.
    plot = NeoQCP.QCustomPlot()
    theme = NeoQCP.QCPTheme()
    plot.setTheme(theme)
    theme_ref = weakref.ref(theme)
    gc.collect()
    assert theme_ref() is not None
    plot.setTheme(None)
    assert plot.theme() is not None and plot.theme() is not theme
    del theme
    gc.collect()
    assert theme_ref() is None


def test_replacing_or_clearing_the_bars_group_releases_the_previous_one(qapp):
    plot = NeoQCP.QCustomPlot()
    bars = plot.axisRect().bar([0.0, 1.0], [1.0, 2.0])
    first = NeoQCP.QCPBarsGroup(None)
    bars.setBarsGroup(first)
    first_ref = weakref.ref(first)
    second = NeoQCP.QCPBarsGroup(None)
    bars.setBarsGroup(second)
    second_ref = weakref.ref(second)
    del first
    gc.collect()
    assert first_ref() is None
    assert bars.barsGroup() is second
    bars.setBarsGroup(None)
    del second
    gc.collect()
    assert second_ref() is None
    assert bars.barsGroup() is None
    plot.replot()


def test_deleting_the_plot_releases_the_kept_theme(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.setTheme(NeoQCP.QCPTheme())
    theme = plot.theme()
    theme_ref = weakref.ref(theme)
    gc.collect()
    assert theme_ref() is not None
    shiboken6.delete(plot)
    del theme
    gc.collect()
    assert theme_ref() is None

def test_a_default_data_point_is_a_miss(qapp):
    point = NeoQCP.QCPDataPoint()
    assert (point.row, point.component) == (-1, -1)


def test_a_click_hands_its_handle_and_data_point(qapp):
    from PySide6.QtTest import QTest
    plot = NeoQCP.QCustomPlot()
    plot.resize(400, 300)
    rect = plot.axisRect()
    rect.xAxis().setRange(0, 10)
    rect.yAxis().setRange(0, 10)
    graph = rect.line([2.0, 5.0, 8.0], [5.0, 5.0, 5.0])
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    plot.replot()
    seen = []
    plot.plottableClick.connect(lambda plottable, point, event: seen.append((plottable, point)))
    pixel = QPoint(round(rect.xAxis().coordToPixel(8.0)), round(rect.yAxis().coordToPixel(5.0)))
    QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, pixel)
    assert seen
    assert seen[0][0] is graph
    assert (seen[0][1].row, seen[0][1].component) == (2, 0)


@pytest.mark.parametrize("make", [
    lambda rect: rect.curve([0.0, 1.0], [0.0, 1.0], [0.0, 1.0]),
    lambda rect: rect.bar([0.0, 1.0], [1.0, 2.0]),
    lambda rect: rect.candlestick([0.0, 1.0], [1.0, 2.0], [2.0, 3.0], [0.5, 1.5], [1.5, 2.5]),
    lambda rect: rect.statisticalBox(),
    lambda rect: rect.quiver([0.0, 1.0], [0.0, 1.0], [1.0, 1.0], [0.0, 1.0]),
    lambda rect: rect.violin([0.0], [[1.0, 2.0, 3.0]]),
    lambda rect: rect.bubbles([0.0, 1.0], [1.0, 2.0], [1.0, 4.0]),
    lambda rect: rect.events([[0.2, 0.4]]),
], ids=["curve", "bar", "candlestick", "statisticalBox", "quiver", "violin", "bubbles", "events"])
def test_a_row_plottable_is_a_plottable(qapp, make):
    plot = NeoQCP.QCustomPlot()
    plottable = make(plot.axisRect())
    assert isinstance(plottable, NeoQCP.QCPPlottable)
    names = []
    plottable.nameChanged.connect(names.append)
    plottable.setName("mine")
    assert (plottable.name(), names) == ("mine", ["mine"])
    plottable.setVisible(False)
    assert not plottable.visible()
    plot.removePlottable(plottable)
    assert plot.plottableCount() == 0


def test_a_curve_is_a_line_and_a_polar_graph_a_plottable(qapp):
    assert issubclass(NeoQCP.QCPCurve, NeoQCP.QCPLine)
    assert issubclass(NeoQCP.QCPPolarGraph, NeoQCP.QCPPlottable)
    assert issubclass(NeoQCP.QCPPolarBars, NeoQCP.QCPPlottable)


def test_an_inset_outlives_the_wrapper_of_the_rect_it_was_asked_of(qapp):
    plot = NeoQCP.QCustomPlot()
    inset = plot.axisRect().addInset(NeoQCP.QCP.AxisRatio(0.5, 0.1), NeoQCP.QCP.AxisRatio(0.9, 0.5))
    inset.xAxis().setRange(0, 10)
    assert inset.xAxis().range().upper == 10
