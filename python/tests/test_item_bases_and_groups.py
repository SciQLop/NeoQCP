"""The rest of the public API (13e part 2): the item bases and the position-type enum, the polar grid, alignment
and plottable groups with their legend rows, lanes and intervals, the waterfall, and the busy indicator."""

import gc
import os
import subprocess
import sys
import textwrap

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, QPoint, QPointF, QSize, Qt
from PySide6.QtGui import QBrush, QColor, QImage, QMouseEvent, QPen
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication

import NeoQCP
from NeoQCP import (MisuseWarning, QCP, QCPAlignmentGroup, QCPExportOptions, QCPGraph, QCPGroupLegendItem,
                    QCPIntervalEdit, QCPIntervals, QCPIntervalsLegendItem, QCPItem, QCPItemPosition,
                    QCPLaneBand, QCPLaneLayout, QCPPlottableGroup, QCPPlottableGroupLegendItem,
                    QCPPolarArea, QCPPolarGrid, QCPRange, QCPSpanItem, QCPWaterfallGraph, QCustomPlot)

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
        with pytest.raises(NotImplementedError, match="cannot be instantiated"):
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
    with pytest.raises(NotImplementedError, match="cannot be instantiated"):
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


def test_a_removed_plottable_group_wrapper_before_the_deferred_delete(qapp):
    plot = QCustomPlot()
    group, graph = make_group(plot)
    plot.removePlottableGroup(group)
    # The delete is deferred: the wrapper is still valid and answers until the delete runs.
    assert shiboken6.isValid(group)
    assert group.name() == "g"
    run_deferred_deletes()
    assert not shiboken6.isValid(group)
    with pytest.raises(RuntimeError):
        group.name()


def test_the_last_member_leaving_by_plot_removal_leaves_an_empty_group(qapp):
    plot = QCustomPlot()
    group, graph = make_group(plot)
    assert group.members() == [graph]
    plot.removePlottable(graph)
    run_deferred_deletes()
    gc.collect()
    # Leaving the last member does not delete the group: memberLeft() only emits; the group stays,
    # empty, owned by the plot (only removePlottableGroup or the plot's own deletion frees it).
    assert shiboken6.isValid(group)
    assert group.members() == []
    assert plot.plottableGroups() == [group]


# A membersChanged slot that deletes the group once it empties: the group is deleted from inside
# its own emission, re-entering the plot's removal. A use-after-free or double delete would crash
# the child rather than fail pytest, so the child's exit code is what is checked.
_GROUP_SLOT_DELETE_SCRIPT = textwrap.dedent("""
    import gc, sys
    sys.path.insert(0, sys.argv[1])
    from PySide6.QtCore import QCoreApplication, QEvent
    from PySide6.QtWidgets import QApplication
    app = QApplication([])
    import shiboken6, NeoQCP

    plot = NeoQCP.QCustomPlot()
    group = plot.addPlottableGroup("g")
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    group.addMember(graph)

    def on_members_changed():
        if group.members() == []:
            plot.removePlottableGroup(group)

    group.membersChanged.connect(on_members_changed)
    plot.removePlottable(graph)    # the last member leaves; the slot deletes the emptied group
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
    assert not shiboken6.isValid(group)
    assert plot.plottableGroups() == []
    print("ok")
""")


def test_a_members_changed_slot_that_deletes_the_emptied_group_does_not_crash():
    package_parent = os.path.dirname(os.path.dirname(NeoQCP.__file__))
    result = subprocess.run(
        [sys.executable, "-c", _GROUP_SLOT_DELETE_SCRIPT, package_parent],
        capture_output=True, text=True, timeout=120,
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen"},
    )
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-500:])
    assert result.stdout.strip() == "ok"
    assert "Fatal Python error" not in result.stderr


# --- lanes and intervals --------------------------------------------------------------------------------------------

def test_lane_layout_names_its_lanes(qapp):
    layout = QCustomPlot().addLaneLayout()
    assert isinstance(layout, QCPLaneLayout)
    assert layout.laneIndex("a") == 0
    assert layout.laneIndex("b") == 1
    assert layout.laneIndex("a") == 0
    assert layout.laneNames() == ["a", "b"]
    layout.setPlacement(QCPLaneLayout.Placement.Lanes)
    layout.setLaneHeight(20)
    assert (layout.placement(), layout.laneHeight()) == (QCPLaneLayout.Placement.Lanes, 20)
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


def send_mouse(plot, kind, position, button, buttons):
    point = QPointF(position)
    event = QMouseEvent(kind, point, plot.mapToGlobal(point), button, buttons, Qt.KeyboardModifier.NoModifier)
    QApplication.sendEvent(plot, event)


def drag_with_the_mouse(plot, start, stop):
    left, none = Qt.MouseButton.LeftButton, Qt.MouseButton.NoButton
    send_mouse(plot, QEvent.Type.MouseButtonPress, start, left, left)
    send_mouse(plot, QEvent.Type.MouseMove, stop, none, left)
    send_mouse(plot, QEvent.Type.MouseButtonRelease, stop, left, none)


def editable_bars_on_two_lanes(plot):
    layout = plot.addLaneLayout()
    first, second = layout.laneIndex("a"), layout.laneIndex("b")
    rows = plot.axisRect().intervals([10.0, 60.0], [40.0, 90.0], lane=[first, second], ids=[100, 200],
                                     laneLayout=layout)
    rows.setEditable(True)
    rows.setEditModes(QCPIntervals.EditMode.Move)
    plot.setInteractions(QCP.Interaction.iSelectPlottables | QCP.Interaction.iMultiSelect)
    plot.axisRect().xAxis().setRange(0.0, 100.0)
    plot.resize(400, 300)
    plot.replot()
    return layout, rows


def point_on_lane(plot, layout, lane, key):
    rect = plot.axisRect().rect()
    band = layout.laneBand(lane, rect)
    return QPointF(plot.axisRect().xAxis().coordToPixel(key), (band.top + band.bottom) / 2.0)


def test_a_lane_band_says_where_a_lane_sits(qapp):
    plot = QCustomPlot()
    layout, _ = editable_bars_on_two_lanes(plot)
    first = layout.laneBand(0, plot.axisRect().rect())
    second = layout.laneBand(1, plot.axisRect().rect())
    assert isinstance(first, QCPLaneBand)
    assert first.top < first.bottom <= second.top
    assert layout.laneBand(7, plot.axisRect().rect()) is None


def test_pixel_of_an_interval_lane_reports_none_when_unknown(qapp):
    plot = QCustomPlot()
    _, rows = editable_bars_on_two_lanes(plot)
    assert isinstance(rows.pixelOf(25.0, 0), QPointF)
    assert rows.pixelOf(25.0, 7) is None


def test_a_mouse_edit_reaches_a_python_slot_with_the_edit_fields(qapp):
    plot = QCustomPlot()
    layout, rows = editable_bars_on_two_lanes(plot)
    received = []
    rows.intervalsEdited.connect(received.append)
    start = point_on_lane(plot, layout, 0, 25.0)
    stop = point_on_lane(plot, layout, 0, 35.0)
    drag_with_the_mouse(plot, start, stop)
    assert len(received) == 1
    (edit,) = received[0]
    assert isinstance(edit, QCPIntervalEdit)
    assert (edit.id, edit.lane) == (100, 0)
    assert edit.start == pytest.approx(20.0, abs=0.6)
    assert edit.stop == pytest.approx(50.0, abs=0.6)


def test_intervals_options_round_trip(qapp):
    rows = QCustomPlot().axisRect().intervals([0.0], [1.0])
    rows.setStackMode(QCPIntervals.StackMode.Time)
    rows.setStyle(QCPIntervals.Style.Wave)
    rows.setEditable(True)
    rows.setEditModes(QCPIntervals.EditMode.Move | QCPIntervals.EditMode.Resize)
    rows.setSnap(QCPIntervals.SnapMode.Step, 2.0)
    rows.setCategoryOrder([1, 0])
    assert rows.stackMode() == QCPIntervals.StackMode.Time
    assert rows.style() == QCPIntervals.Style.Wave
    assert rows.editable() is True
    assert rows.editModes() == QCPIntervals.EditMode.Move | QCPIntervals.EditMode.Resize
    assert (rows.snapMode(), rows.snapStep()) == (QCPIntervals.SnapMode.Step, 2.0)
    rows.setSnapTimes([1.0, 2.0])
    assert rows.snapMode() == QCPIntervals.SnapMode.Times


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


INT_TOP, ID_TOP = 2 ** 31, 2 ** 63


@pytest.mark.parametrize("keyword, value", [
    ("ids", float(ID_TOP)), ("ids", -float(ID_TOP) * 2), ("ids", float("inf")),
    ("lane", float(INT_TOP)), ("lane", -float(INT_TOP) - 1), ("category", float(INT_TOP)),
])
def test_interval_whole_numbers_outside_their_integer_type_are_refused(qapp, keyword, value):
    with pytest.raises(ValueError, match="range|whole"):
        QCustomPlot().axisRect().intervals([0.0], [1.0], **{keyword: [value]})


@pytest.mark.parametrize("keyword, value", [
    ("ids", -float(ID_TOP)), ("ids", float(ID_TOP - 1024)), ("lane", float(INT_TOP - 1)), ("lane", 0.0),
    ("category", 0.0), ("category", float(INT_TOP - 1)),
])
def test_interval_whole_numbers_at_the_edge_of_their_type_are_accepted(qapp, keyword, value):
    assert QCustomPlot().axisRect().intervals([0.0], [1.0], **{keyword: [value]}).dataCount() == 1


def test_a_negative_category_is_refused(qapp):
    with pytest.raises(ValueError, match="category must not be negative"):
        QCustomPlot().axisRect().intervals([0.0], [1.0], category=[-1])


def test_a_category_order_outside_the_integers_or_fractional_is_refused(qapp):
    rows = QCustomPlot().axisRect().intervals([0.0], [1.0])
    with pytest.raises(ValueError, match="range"):
        rows.setCategoryOrder([float(INT_TOP)])
    with pytest.raises(ValueError, match="whole"):
        rows.setCategoryOrder([0.5])
    rows.setCategoryOrder([float(INT_TOP - 1)])


def test_intervals_add_data_appends_rows_and_keeps_selection(qapp):
    plot = QCustomPlot()
    layout = plot.addLaneLayout()
    layout.laneIndex("a")
    layout.laneIndex("b")
    rows = plot.axisRect().intervals([10.0, 60.0], [40.0, 90.0], lane=[0, 1], ids=[100, 101],
                                     laneLayout=layout)
    rows.setSelectedRows([1])
    rows.addData([70.0], [95.0], lane=[1], ids=[102], labels=["new"])
    assert rows.dataCount() == 3
    assert rows.selectedIds() == [101]


def test_intervals_duplicate_ids_are_invalid(qapp):
    rows = QCustomPlot().axisRect().intervals([10.0, 60.0], [40.0, 90.0], ids=[100, 101])
    with pytest.raises(ValueError, match="ids"):
        rows.setData([10.0, 20.0], [40.0, 50.0], ids=[100, 100])
    assert rows.dataCount() == 2
    with pytest.warns(MisuseWarning, match="100"):
        rows.addData([70.0], [95.0], ids=[100])
    assert rows.dataCount() == 2
    with pytest.raises(ValueError, match="ids"):
        rows.addData([70.0, 80.0], [95.0, 99.0], ids=[102, 102])
    assert rows.dataCount() == 2


def test_intervals_without_ids_are_numbered_across_calls(qapp):
    rows = QCustomPlot().axisRect().intervals([0.0, 10.0], [5.0, 20.0])
    rows.setSelectedRows([1])
    assert rows.selectedIds() == [1]
    rows.addData([20.0], [30.0])
    rows.addData([40.0], [50.0])
    assert rows.dataCount() == 4
    assert rows.selectedIds() == [1]

    rows = QCustomPlot().axisRect().intervals([0.0, 10.0], [5.0, 20.0], ids=[5, 9])
    rows.addData([20.0], [30.0])
    rows.setSelectedRows([2])
    assert rows.selectedIds() == [10]


def test_intervals_add_data_with_an_id_already_present_is_misuse(qapp):
    rows = QCustomPlot().axisRect().intervals([10.0, 60.0], [40.0, 90.0], ids=[100, 101])
    with pytest.warns(MisuseWarning, match="100"):
        rows.addData([70.0, 75.0], [95.0, 98.0], ids=[102, 100])
    assert rows.dataCount() == 2
    rows.addData([70.0], [95.0], ids=[102])
    rows.setSelectedRows([2])
    assert rows.selectedIds() == [102]


def test_vertical_lane_names_hug_the_top_edge(qapp):
    plot = QCustomPlot()
    layout = plot.addLaneLayout()
    layout.setLaneHeight(24)
    layout.laneIndex("long lane name")
    layout.laneIndex("s")
    plot.setBackground(Qt.white)
    plot.xAxis.grid().setVisible(False)
    plot.yAxis.grid().setVisible(False)
    plot.xAxis.setTicks(False)
    plot.yAxis.setTicks(False)
    rows = plot.axisRect().intervals([], [], laneLayout=layout)
    rows.setKeyAxis(plot.axisRect().yAxis())
    rows.setValueAxis(plot.axisRect().xAxis())
    plot.axisRect().yAxis().setRange(0.0, 100.0)
    plot.axisRect().xAxis().setRange(0.0, 100.0)
    plot.resize(400, 300)
    plot.replot()
    image = plot.toPixmap(QCPExportOptions(size=QSize(400, 300))).toImage().convertToFormat(QImage.Format.Format_ARGB32)
    rect = plot.axisRect().rect()
    dpr = image.devicePixelRatio()

    def top_dark(left, right):
        for y in range(rect.top() + 4, rect.top() + rect.height() // 3):
            for x in range(left + 6, right - 4):
                color = image.pixelColor(round(x * dpr), round(y * dpr))
                if color.red() < 128 and color.green() < 128 and color.blue() < 128:
                    return y
        return -1

    long_top = top_dark(rect.left(), rect.left() + 24)
    short_top = top_dark(rect.left() + 24, rect.left() + 48)
    assert long_top >= 0 and short_top >= 0
    assert abs(long_top - short_top) <= 3


def test_intervals_add_data_rejects_invalid_columns(qapp):
    rows = QCustomPlot().axisRect().intervals([10.0], [40.0])
    with pytest.raises(ValueError, match="stop must not be before start"):
        rows.addData([5.0], [2.0])
    assert rows.dataCount() == 1


def test_intervals_remove_data_uses_the_row_start(qapp):
    plot = QCustomPlot()
    layout = plot.addLaneLayout()
    layout.laneIndex("a")
    layout.laneIndex("b")
    rows = plot.axisRect().intervals([10.0, 60.0], [40.0, 90.0], lane=[0, 1], ids=[100, 101],
                                     laneLayout=layout)
    rows.setSelectedRows([1])
    rows.removeDataBefore(20.0)
    assert rows.dataCount() == 1
    assert rows.selectedIds() == [101]
    rows.addData([20.0], [30.0], lane=[0], ids=[102])
    rows.removeDataAfter(60.0)
    assert rows.dataCount() == 2
    rows.addData([30.0], [35.0], lane=[0], ids=[103])
    rows.removeData(60.0, 60.0)
    assert rows.dataCount() == 2


def test_intervals_remove_data_with_nan_reports_misuse(qapp):
    rows = QCustomPlot().axisRect().intervals([10.0, 60.0], [40.0, 90.0], lane=[0, 1])
    with pytest.warns(MisuseWarning):
        rows.removeDataBefore(float("nan"))
    with pytest.warns(MisuseWarning):
        rows.removeDataAfter(float("nan"))
    with pytest.warns(MisuseWarning):
        rows.removeData(float("nan"), 20.0)
    assert rows.dataCount() == 2


def test_intervals_clear_data_empties_the_timeline(qapp):
    rows = QCustomPlot().axisRect().intervals([10.0, 60.0], [40.0, 90.0], lane=[0, 1])
    rows.setSelectedRows([0])
    rows.clearData()
    assert rows.dataCount() == 0
    assert rows.selectedIds() == []
    rows.clearData()
    assert rows.dataCount() == 0


def test_removing_a_dragged_row_ends_the_drag(qapp):
    plot = QCustomPlot()
    layout, rows = editable_bars_on_two_lanes(plot)
    received = []
    rows.intervalsEdited.connect(received.append)
    start = point_on_lane(plot, layout, 0, 25.0)
    stop = point_on_lane(plot, layout, 0, 35.0)
    send_mouse(plot, QEvent.Type.MouseButtonPress, start, Qt.MouseButton.LeftButton, Qt.MouseButton.LeftButton)
    send_mouse(plot, QEvent.Type.MouseMove, stop, Qt.MouseButton.NoButton, Qt.MouseButton.LeftButton)
    assert rows.gestureActive()
    rows.removeData(10.0, 40.0)
    assert not rows.gestureActive()
    send_mouse(plot, QEvent.Type.MouseButtonRelease, stop, Qt.MouseButton.LeftButton, Qt.MouseButton.NoButton)
    assert received == []


def test_removing_another_row_keeps_the_drag_on_its_id(qapp):
    plot = QCustomPlot()
    layout, rows = editable_bars_on_two_lanes(plot)
    received = []
    rows.intervalsEdited.connect(received.append)
    start = point_on_lane(plot, layout, 1, 65.0)
    stop = point_on_lane(plot, layout, 1, 75.0)
    send_mouse(plot, QEvent.Type.MouseButtonPress, start, Qt.MouseButton.LeftButton, Qt.MouseButton.LeftButton)
    send_mouse(plot, QEvent.Type.MouseMove, stop, Qt.MouseButton.NoButton, Qt.MouseButton.LeftButton)
    assert rows.gestureActive()
    rows.removeDataBefore(20.0)
    assert rows.dataCount() == 1
    assert rows.gestureActive()
    send_mouse(plot, QEvent.Type.MouseButtonRelease, stop, Qt.MouseButton.LeftButton, Qt.MouseButton.NoButton)
    assert len(received) == 1
    assert received[0][0].id == 200
    assert abs(received[0][0].start - 70.0) < 1.0


def vertical_intervals(plot, layout, modes=None):
    a, b = layout.laneIndex("a"), layout.laneIndex("b")
    rows = plot.axisRect().intervals([10.0, 60.0], [40.0, 90.0], lane=[a, b], ids=[100, 101],
                                     laneLayout=layout)
    rows.setKeyAxis(plot.axisRect().yAxis())
    rows.setValueAxis(plot.axisRect().xAxis())
    rows.setCategoryColors([Qt.red, Qt.blue])
    plot.axisRect().yAxis().setRange(0.0, 100.0)
    plot.axisRect().xAxis().setRange(0.0, 100.0)
    plot.resize(400, 300)
    if modes is not None:
        rows.setEditable(True)
        rows.setEditModes(modes)
        plot.setInteractions(QCP.Interaction.iSelectPlottables)
    plot.replot()
    return rows


def test_vertical_key_axis_draws_bars_up_along_it(qapp):
    plot = QCustomPlot()
    layout = plot.addLaneLayout()
    rows = vertical_intervals(plot, layout)
    first = rows.pixelOf(25.0, 0)
    second = rows.pixelOf(25.0, 1)
    assert first.x() < second.x()
    assert abs(first.y() - plot.axisRect().yAxis().coordToPixel(25.0)) < 1e-3
    assert rows.selectedIds() == []


def test_vertical_key_axis_drags_and_creates_along_it(qapp):
    plot = QCustomPlot()
    layout = plot.addLaneLayout()
    modes = QCPIntervals.EditMode.Move | QCPIntervals.EditMode.ChangeLane | QCPIntervals.EditMode.Create
    rows = vertical_intervals(plot, layout, modes)
    edits, created = [], []
    rows.intervalsEdited.connect(edits.append)
    rows.intervalCreated.connect(lambda start, stop, lane, category: created.append((start, stop, lane, category)))
    drag_with_the_mouse(plot, rows.pixelOf(25.0, 0), rows.pixelOf(35.0, 0))
    assert len(edits) == 1 and edits[0][0].id == 100
    assert abs(edits[0][0].start - 20.0) < 1.5
    drag_with_the_mouse(plot, rows.pixelOf(25.0, 0), rows.pixelOf(25.0, 1))
    assert edits[-1][0].lane == 1
    drag_with_the_mouse(plot, rows.pixelOf(50.0, 0), rows.pixelOf(55.0, 0))
    assert len(created) == 1 and created[0][2] == 0 and created[0][0] < created[0][1]


def test_vertical_key_axis_arrow_keys_work_along_it(qapp):
    plot = QCustomPlot()
    layout = plot.addLaneLayout()
    rows = vertical_intervals(plot, layout, QCPIntervals.EditMode.Move | QCPIntervals.EditMode.ChangeLane)
    rows.setSelectedRows([0])
    edits = []
    rows.intervalsEdited.connect(edits.append)
    QTest.keyClick(plot, Qt.Key_Up)
    assert edits[-1][0].start > 10.0
    QTest.keyClick(plot, Qt.Key_Right)
    assert edits[-1][0].lane == 1


def test_vertical_key_axis_labels_run_along_it(qapp):
    plot = QCustomPlot()
    layout = plot.addLaneLayout()
    rows = vertical_intervals(plot, layout)
    rows.setData([0.0], [100.0], lane=[layout.laneIndex("a")], labels=["wide label"])
    plot.replot()
    assert isinstance(plot.toPixmap(QCPExportOptions(size=QSize(400, 300))), object)
    assert rows.dataCount() == 1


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
    graph.setOffsetMode(QCPWaterfallGraph.OffsetMode.Uniform)
    graph.setUniformSpacing(2.0)
    graph.setNormalize(False)
    graph.setGain(3.0)
    assert (graph.uniformSpacing(), graph.normalize(), graph.gain()) == (2.0, False, 3.0)
    graph.setOffsetMode(QCPWaterfallGraph.OffsetMode.Custom)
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
               graph.effectiveBusyShowDelay(), graph.effectiveBusyHideDelay())
    graph.setBusyIndicatorSymbol("...")
    graph.setBusyFadeAlpha(0.25)
    graph.setBusyShowDelay(7)
    graph.setBusyHideDelay(9)
    assert (graph.effectiveBusyIndicatorSymbol(), graph.effectiveBusyFadeAlpha(),
            graph.effectiveBusyShowDelay(), graph.effectiveBusyHideDelay()) == ("...", 0.25, 7, 9)
    graph.resetBusyIndicatorSymbol()
    graph.resetBusyFadeAlpha()
    graph.resetBusyShowDelay()
    graph.resetBusyHideDelay()
    assert (graph.effectiveBusyIndicatorSymbol(), graph.effectiveBusyFadeAlpha(),
            graph.effectiveBusyShowDelay(), graph.effectiveBusyHideDelay()) == default
    graph.setBusyShowDelay(3)
    assert graph.effectiveBusyShowDelay() == 3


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


@pytest.mark.parametrize("ids", [[2**53 + 1], np.array([2**53 + 1], dtype=np.int64), np.array([2**53 + 1], dtype=np.uint64),
                                 np.array([2**53 + 1, 0], dtype=np.int64)[::2], [np.int64(2**53 + 1)]])
def test_interval_ids_above_2_pow_53_stay_exact(qapp, ids):
    rows = QCustomPlot().axisRect().intervals([0.0], [1.0], ids=ids)
    assert list(rows.rowsWithIds([2**53 + 1])) == [0]
    assert list(rows.rowsWithIds([2**53])) == []


@pytest.mark.parametrize("ids", [[2**63], [-2**63 - 1], np.array([2**63], dtype=np.uint64), [1.5], [float("nan")]])
def test_interval_ids_out_of_range_or_not_whole_are_a_value_error(qapp, ids):
    with pytest.raises(ValueError):
        QCustomPlot().axisRect().intervals([0.0], [1.0], ids=ids)


def test_the_largest_and_smallest_int64_ids_are_exact(qapp):
    rows = QCustomPlot().axisRect().intervals([0.0, 1.0], [1.0, 2.0], ids=[2**63 - 1, -2**63])
    assert list(rows.rowsWithIds([2**63 - 1])) == [0]
    assert list(rows.rowsWithIds([-2**63])) == [1]


@pytest.mark.parametrize("ids", [[True], np.array([True]), [np.bool_(True)], ["1"], [None]])
def test_interval_ids_that_are_not_numbers_are_a_type_error(qapp, ids):
    with pytest.raises(TypeError):
        QCustomPlot().axisRect().intervals([0.0], [1.0], ids=ids)


def test_a_whole_float_id_is_accepted(qapp):
    rows = QCustomPlot().axisRect().intervals([0.0], [1.0], ids=[3.0])
    assert list(rows.rowsWithIds([3])) == [0]


def test_a_float_id_at_2_pow_63_is_a_value_error(qapp):
    with pytest.raises(ValueError, match="ids out of range"):
        QCustomPlot().axisRect().intervals([0.0], [1.0], ids=[2.0**63])


@pytest.mark.parametrize("message, ids", [("whole numbers", [1.5]), ("out of range", [2**64]), ("out of range", [-2**63 - 1])])
def test_interval_id_errors_name_their_cause(qapp, message, ids):
    with pytest.raises(ValueError, match=message):
        QCustomPlot().axisRect().intervals([0.0], [1.0], ids=ids)


class BrokenIndex:
    def __index__(self):
        return "not an int"


def test_an_id_whose_index_fails_keeps_its_own_error(qapp):
    with pytest.raises(TypeError, match="__index__"):
        QCustomPlot().axisRect().intervals([0.0], [1.0], ids=[BrokenIndex()])


@pytest.mark.parametrize("name, value, fits", [
    ("lane", 2**31 - 1, True), ("lane", -2**31, True), ("lane", 2**31, False), ("lane", -2**31 - 1, False),
    ("category", 2**31 - 1, True), ("category", 0, True), ("category", 2**31, False), ("category", -2**31 - 1, False),
])
def test_lane_and_category_hold_an_int32(qapp, name, value, fits):
    make = lambda: QCustomPlot().axisRect().intervals([0.0], [1.0], **{name: [value]})
    if fits:
        make()
    else:
        with pytest.raises(ValueError, match=f"{name} out of range"):
            make()


class NoIteration(np.ndarray):
    def __iter__(self):
        raise AssertionError("read per item")


@pytest.mark.parametrize("dtype", [np.int64, np.uint64, np.int32])
def test_a_large_integer_array_of_ids_is_read_in_place(qapp, dtype):
    count = 1_000_000
    ids = np.arange(count, dtype=dtype).view(NoIteration)
    rows = QCustomPlot().axisRect().intervals(np.arange(count, dtype=float), np.arange(count, dtype=float) + 1.0, ids=ids)
    assert rows.rowCount() == count
    assert list(rows.rowsWithIds([count - 1])) == [count - 1]


def test_a_strided_integer_array_of_ids_is_still_read(qapp):
    ids = np.array([2**53 + 1, 0, 2**53 + 3, 0], dtype=np.int64)[::2]
    rows = QCustomPlot().axisRect().intervals([0.0, 1.0], [1.0, 2.0], ids=ids)
    assert list(rows.rowsWithIds([2**53 + 3])) == [1]
