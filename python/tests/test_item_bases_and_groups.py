"""The rest of the public API (13e part 2): the item bases and the position-type enum, the polar grid, alignment
and plottable groups with their legend rows, lanes and intervals, the waterfall, and the busy indicator."""

import gc

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, QPointF
from PySide6.QtGui import QBrush, QColor, QPen

from NeoQCP import (MisuseWarning, QCP, QCPAlignmentGroup, QCPGraph, QCPGroupLegendItem, QCPIntervals,
                    QCPIntervalsLegendItem, QCPItem, QCPItemPosition, QCPLaneLayout, QCPPlottableGroup,
                    QCPPlottableGroupLegendItem, QCPPolarArea, QCPPolarGrid, QCPRange, QCPSpanItem,
                    QCPWaterfallGraph, QCustomPlot)

RED = QColor(200, 0, 0)
PT = QCPItemPosition.PositionType


def plot_with_two_rects():
    plot = QCustomPlot()
    return plot, plot.axisRect(), plot.createAxisRect()


def run_deferred_deletes():
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)


# --- item bases ---------------------------------------------------------------------------------------------

def test_every_item_is_a_qcp_item_and_the_bases_have_no_python_constructor(qapp):
    plot = QCustomPlot()
    assert isinstance(plot.addLine(), QCPItem)
    assert isinstance(plot.addRSpan(), QCPSpanItem)
    assert isinstance(plot.axisRect().axvspan(1.0, 2.0), QCPSpanItem)
    for base in (QCPItem, QCPSpanItem):
        with pytest.raises((TypeError, NotImplementedError)):
            base()


def test_the_shared_item_methods_work_through_the_base(qapp):
    plot = QCustomPlot()
    line = plot.addLine()
    line.setClipToAxisRect(False)
    assert line.clipToAxisRect() is False
    line.setClipAxisRect(plot.axisRect())
    assert line.clipAxisRect() is plot.axisRect()
    line.setSelected(True)
    assert line.selected() is True
    assert line.firstPosition is not None


def test_the_shared_span_methods_work_through_the_base(qapp):
    span = QCustomPlot().axisRect().axvspan(1.0, 2.0)
    span.setBrush(QBrush(RED))
    span.setBorderPen(QPen(RED))
    span.setMovable(False)
    assert span.brush().color() == RED
    assert span.borderPen().color() == RED
    assert span.movable() is False


# --- the position type ---------------------------------------------------------------------------------------

def test_position_type_is_an_enum_that_set_type_takes_and_type_returns(qapp):
    assert PT.ptAxisRectAbsolute == 4
    line = QCustomPlot().addLine()
    for kind in (PT.ptAbsolute, PT.ptViewportRatio, PT.ptAxisRectRatio, PT.ptAxisRectAbsolute):
        line.start.setType(kind)
        assert line.start.type() == kind
    line.start.setTypeX(PT.ptAbsolute)
    line.start.setTypeY(PT.ptViewportRatio)
    assert (line.start.typeX(), line.start.typeY()) == (PT.ptAbsolute, PT.ptViewportRatio)


# --- polar grid ------------------------------------------------------------------------------------------------

def test_polar_grid_is_the_areas_grid_with_its_types_and_pens(qapp):
    plot = QCustomPlot()
    plot.plotLayout().clear()
    area = plot.polarArea()
    grid = area.grid()
    assert isinstance(grid, QCPPolarGrid)
    assert area.grid() is grid
    grid.setType(QCPPolarGrid.GridType.gtAngular)
    assert grid.type() == QCPPolarGrid.GridType.gtAngular
    grid.setRadialPen(QPen(RED))
    assert grid.radialPen().color() == RED
    assert grid.radialAxis() is area.radialAxis()
    with pytest.raises((TypeError, NotImplementedError)):
        QCPPolarGrid()


# --- alignment groups --------------------------------------------------------------------------------------------

def test_alignment_group_joins_elements_and_each_knows_its_group(qapp):
    plot, a, b = plot_with_two_rects()
    group = QCPAlignmentGroup.create([a, b], QCP.MarginSide.msLeft | QCP.MarginSide.msRight)
    assert isinstance(group, QCPAlignmentGroup)
    assert group.sides() == QCP.MarginSide.msLeft | QCP.MarginSide.msRight
    assert group.elements() == [a, b]
    assert a.alignmentGroup(QCP.MarginSide.msLeft) is group
    assert a.alignmentGroup(QCP.MarginSide.msTop) is None
    group.remove(b)
    assert group.elements() == [a]
    assert b.alignmentGroup(QCP.MarginSide.msLeft) is None
    group.add(b)
    assert group.elements() == [a, b]


def test_alignment_group_refuses_what_is_not_a_layout_element(qapp):
    with pytest.raises(TypeError):
        QCPAlignmentGroup.create([1, 2])


def test_alignment_group_of_nothing_is_a_misuse_and_none(qapp):
    with pytest.warns(MisuseWarning):
        assert QCPAlignmentGroup.create([]) is None


def test_alignment_group_wrapper_is_invalid_once_its_members_are_gone(qapp):
    plot, a, b = plot_with_two_rects()
    group = QCPAlignmentGroup.create([a, b])
    del a, b
    shiboken6.delete(plot)
    run_deferred_deletes()
    gc.collect()
    assert not shiboken6.isValid(group)
    with pytest.raises(RuntimeError):
        group.sides()


# --- plottable groups ----------------------------------------------------------------------------------------------

def make_group(plot, name="g"):
    group = plot.addPlottableGroup(name)
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    group.addMember(graph)
    return group, graph


def test_plottable_group_holds_members_and_shows_as_one_legend_row(qapp):
    plot = QCustomPlot()
    group, graph = make_group(plot)
    assert isinstance(group, QCPPlottableGroup)
    assert group.name() == "g"
    assert group.members() == [graph]
    assert plot.plottableGroups() == [group]
    rows = [plot.legend().item(i) for i in range(plot.legend().itemCount())]
    group_rows = [row for row in rows if isinstance(row, QCPPlottableGroupLegendItem)]
    assert len(group_rows) == 1
    assert group_rows[0].group() is group
    group.removeMember(graph)
    assert group.members() == []


def test_plottable_group_visibility_and_name(qapp):
    plot = QCustomPlot()
    group, graph = make_group(plot)
    group.setName("renamed")
    group.setVisible(False)
    assert (group.name(), group.visible()) == ("renamed", False)
    assert graph.visible() is False


def test_removing_a_plottable_group_invalidates_its_wrapper(qapp):
    plot = QCustomPlot()
    group, graph = make_group(plot)
    plot.removePlottableGroup(group)
    assert plot.plottableGroups() == []
    run_deferred_deletes()
    assert not shiboken6.isValid(group)


# --- lanes and intervals --------------------------------------------------------------------------------------------

def test_lane_layout_names_its_lanes(qapp):
    layout = QCustomPlot().addLaneLayout()
    assert isinstance(layout, QCPLaneLayout)
    assert layout.laneIndex("a") == 0
    assert layout.laneIndex("b") == 1
    assert layout.laneIndex("a") == 0
    assert layout.laneNames() == ["a", "b"]
    layout.setPlacement(QCPLaneLayout.Placement.plLanes)
    layout.setLaneHeight(20)
    assert (layout.placement(), layout.laneHeight()) == (QCPLaneLayout.Placement.plLanes, 20)
    layout.renameLane("a", "z")
    assert layout.laneNames() == ["z", "b"]


def test_intervals_take_rows_lanes_and_a_shared_layout(qapp):
    plot = QCustomPlot()
    layout = plot.addLaneLayout()
    layout.laneIndex("a")
    layout.laneIndex("b")
    rows = plot.axisRect().intervals([0.0, 10.0], [5.0, 20.0], lane=[0, 1], category=[0, 1], labels=["x", "y"],
                                     laneLayout=layout, name="iv")
    assert isinstance(rows, QCPIntervals)
    assert rows.dataCount() == 2
    assert rows.laneLayout() is layout
    rows.setSelectedRows([1])
    assert rows.selectedRows() == [1]
    assert rows.selectedIds() == [1]
    plot.resize(300, 200)
    plot.replot()


def test_intervals_options_round_trip(qapp):
    rows = QCustomPlot().axisRect().intervals([0.0], [1.0])
    rows.setStackMode(QCPIntervals.StackMode.skTime)
    rows.setStyle(QCPIntervals.Style.stWave)
    rows.setEditable(True)
    rows.setEditModes(QCPIntervals.EditMode.emMove | QCPIntervals.EditMode.emResize)
    rows.setSnap(QCPIntervals.SnapMode.snStep, 2.0)
    rows.setCategoryOrder([1, 0])
    assert rows.stackMode() == QCPIntervals.StackMode.skTime
    assert rows.style() == QCPIntervals.Style.stWave
    assert rows.editable() is True
    assert rows.editModes() == QCPIntervals.EditMode.emMove | QCPIntervals.EditMode.emResize
    assert (rows.snapMode(), rows.snapStep()) == (QCPIntervals.SnapMode.snStep, 2.0)
    rows.setSnapTimes([1.0, 2.0])
    assert rows.snapMode() == QCPIntervals.SnapMode.snTimes


def test_intervals_set_data_replaces_the_rows(qapp):
    rows = QCustomPlot().axisRect().intervals([0.0], [1.0])
    rows.setData(np.array([0.0, 1.0, 2.0]), np.array([0.5, 1.5, 2.5]))
    assert rows.dataCount() == 3


@pytest.mark.parametrize("args, error, message", [
    (([0.0, 1.0], [1.0]), ValueError, "equal length"),
    (([2.0], [1.0]), ValueError, "stop must not be before start"),
    (([float("nan")], [1.0]), ValueError, "NaN"),
    (([0.0], [1.0], [0, 1]), ValueError, "same length"),
    (([0.0], [1.0], [0.5]), ValueError, "whole numbers"),
    (([0.0], [1.0], None, None, None, ["a", "b"]), ValueError, "labels"),
    ((b"abc", [1.0]), TypeError, "numbers"),
    (([0.0], [1.0], None, None, None, [1]), TypeError, "strings"),
])
def test_bad_interval_rows_are_refused(qapp, args, error, message):
    with pytest.raises(error, match=message):
        QCustomPlot().axisRect().intervals(*args)


def test_intervals_have_a_legend_row_of_their_own(qapp):
    plot = QCustomPlot()
    rows = plot.axisRect().intervals([0.0], [1.0], name="iv")
    legend = plot.legend()
    found = [legend.item(i) for i in range(legend.itemCount()) if isinstance(legend.item(i), QCPIntervalsLegendItem)]
    assert len(found) == 1
    assert found[0].intervals() is rows


# --- waterfall ---------------------------------------------------------------------------------------------------------

def test_waterfall_offsets_its_columns(qapp):
    plot = QCustomPlot()
    keys = np.arange(5.0)
    graph = plot.axisRect().waterfall(keys, np.column_stack([keys, keys * 2, keys * 3]), name="w")
    assert isinstance(graph, QCPWaterfallGraph)
    assert isinstance(graph, QCPGraph)
    assert graph.dataCount() == 5
    graph.setOffsetMode(QCPWaterfallGraph.OffsetMode.omUniform)
    graph.setUniformSpacing(2.0)
    graph.setNormalize(False)
    graph.setGain(3.0)
    assert (graph.uniformSpacing(), graph.normalize(), graph.gain()) == (2.0, False, 3.0)
    graph.setOffsetMode(QCPWaterfallGraph.OffsetMode.omCustom)
    graph.setOffsets([0.0, 5.0, 9.0])
    assert list(graph.offsets()) == [0.0, 5.0, 9.0]
    plot.resize(300, 200)
    plot.replot()


def test_waterfall_refuses_unequal_lengths_and_appends(qapp):
    rect = QCustomPlot().axisRect()
    with pytest.raises(ValueError):
        rect.waterfall(np.arange(3.0), np.ones((2, 2)))
    graph = rect.waterfall(np.arange(3.0), np.ones((3, 2)))
    with pytest.warns(MisuseWarning):
        graph.addData(9.0, [1.0, 1.0])
    assert graph.dataCount() == 3


# --- busy indicator ----------------------------------------------------------------------------------------------------

def test_busy_indicator_options_have_defaults_and_resets(qapp):
    graph = QCustomPlot().axisRect().line([0.0, 1.0], [0.0, 1.0])
    default = (graph.effectiveBusyIndicatorSymbol(), graph.effectiveBusyFadeAlpha(),
               graph.effectiveBusyShowDelayMs(), graph.effectiveBusyHideDelayMs())
    graph.setBusyIndicatorSymbol("...")
    graph.setBusyFadeAlpha(0.25)
    graph.setBusyShowDelayMs(7)
    graph.setBusyHideDelayMs(9)
    assert (graph.effectiveBusyIndicatorSymbol(), graph.effectiveBusyFadeAlpha(),
            graph.effectiveBusyShowDelayMs(), graph.effectiveBusyHideDelayMs()) == ("...", 0.25, 7, 9)
    graph.resetBusyIndicatorSymbol()
    graph.resetBusyFadeAlpha()
    graph.resetBusyShowDelayMs()
    graph.resetBusyHideDelayMs()
    assert (graph.effectiveBusyIndicatorSymbol(), graph.effectiveBusyFadeAlpha(),
            graph.effectiveBusyShowDelayMs(), graph.effectiveBusyHideDelayMs()) == default


def test_busy_flag_is_reported_by_busy_and_its_signal(qapp):
    graph = QCustomPlot().axisRect().line([0.0, 1.0], [0.0, 1.0])
    seen = []
    graph.busyChanged.connect(seen.append)
    assert graph.busy() is False
    graph.setBusy(True)
    assert graph.busy() is True
    graph.setBusy(False)
    assert seen == [True, False]


# --- the legend row of a multi-column graph ---------------------------------------------------------------------------

def test_a_multi_column_graph_has_an_expandable_group_row(qapp):
    plot = QCustomPlot()
    keys = np.arange(4.0)
    graph = plot.axisRect().line(keys, np.column_stack([keys, keys * 2]), name="two")
    legend = plot.legend()
    rows = [legend.item(i) for i in range(legend.itemCount()) if isinstance(legend.item(i), QCPGroupLegendItem)]
    assert len(rows) == 1
    assert rows[0].graph() is graph
    rows[0].setExpanded(True)
    assert rows[0].expanded() is True
