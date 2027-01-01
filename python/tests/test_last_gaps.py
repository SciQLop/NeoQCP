"""The last NeoQCP 3.0 members the Python bindings were missing: drawn data boxes and system getters."""

import contextlib
import gc
import sys
import weakref

import pytest
import shiboken6
from PySide6.QtCore import QPoint, QPointF, QRectF, Qt
from PySide6.QtGui import QBrush, QColor, QPen
from PySide6.QtTest import QTest

import NeoQCP
from NeoQCP import QCP, QCPDataRange, QCPDataSelection


@contextlib.contextmanager
def _unraisable_reports():
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


def _shown_plot():
    plot = NeoQCP.QCustomPlot()
    plot.resize(400, 300)
    plot.show()
    plot.replot()
    return plot


def test_a_line_reports_the_data_box_it_draws(qapp):
    plot = NeoQCP.QCustomPlot()
    line = plot.axisRect().line([0.0, 2.0], [1.0, 5.0])
    box = line.drawnDataRange()
    assert (box.keyLower, box.keyUpper, box.valueLower, box.valueUpper) == (0.0, 2.0, 1.0, 5.0)


def test_an_empty_plottable_has_no_data_box(qapp):
    plot = NeoQCP.QCustomPlot()
    assert plot.axisRect().line([], []).drawnDataRange() is None


def test_an_item_reports_its_data_box(qapp):
    plot = NeoQCP.QCustomPlot()
    item = plot.axisRect().rect(QCP.Data(1.0, 2.0), QCP.Data(3.0, 4.0))
    box = item.drawnDataRange()
    assert (box.keyLower, box.keyUpper, box.valueLower, box.valueUpper) == (1.0, 3.0, 2.0, 4.0)


def test_a_plottable_and_a_position_give_their_system(qapp):
    plot = NeoQCP.QCustomPlot()
    area = plot.axisRect()
    expected = area.system(area.xAxis(), area.yAxis())
    line = area.line([0.0, 2.0], [1.0, 5.0])
    assert line.system() is expected
    text = area.text(QCP.Data(0.3, 0.2), "x")
    assert text.position.system() is expected


def test_a_system_read_after_its_axes_are_removed_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    area = plot.axisRect()
    line = area.line([0.0, 2.0], [1.0, 5.0])
    kept = line.system()
    assert kept is not None
    area.removeAxis(area.xAxis())
    with pytest.raises(RuntimeError):
        kept.kind()


def test_a_position_system_after_its_item_dies(qapp):
    plot = NeoQCP.QCustomPlot()
    text = plot.axisRect().text(QCP.Data(0.3, 0.2), "x")
    position = text.position
    plot.removeItem(0)
    with pytest.warns(NeoQCP.MisuseWarning):
        assert position.system() is None


def test_a_position_passed_to_position_moved_gives_its_system(qapp):
    class RSpan(NeoQCP.QCPItemRSpan):
        def __init__(self):
            super().__init__()
            self.systems = []

        def positionMoved(self, position, before):
            self.systems.append(position.system())

    plot = NeoQCP.QCustomPlot()
    area = plot.axisRect()
    expected = area.system(area.xAxis(), area.yAxis())
    span = plot.add(RSpan())
    span.leftEdge.set(QCP.Data(3.0, 0.0))
    assert len(span.systems) == 1
    assert span.systems[0] is expected


def test_a_taken_line_moves_to_another_plot(qapp):
    a, b = NeoQCP.QCustomPlot(), NeoQCP.QCustomPlot()
    line = a.axisRect().line([0.0, 1.0], [0.0, 1.0])
    assert a.take(line) is line
    assert shiboken6.ownedByPython(line)
    assert a.plottableCount() == 0
    b.add(line)
    assert b.plottableCount() == 1


def test_a_taken_item_outlives_its_old_plot(qapp):
    plot = NeoQCP.QCustomPlot()
    item = plot.axisRect().rect(QCP.Data(1.0, 2.0), QCP.Data(3.0, 4.0))
    kept = plot.take(item)
    assert kept is item
    plot_ref = weakref.ref(plot)
    del plot
    gc.collect()
    assert plot_ref() is None
    assert shiboken6.isValid(item)
    assert item.visible()


def test_a_taken_object_dies_with_its_last_python_reference(qapp):
    plot = NeoQCP.QCustomPlot()
    line = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    destroyed = []
    line.destroyed.connect(lambda *_: destroyed.append(True))
    kept = plot.take(line)
    assert kept is line
    del line
    del kept
    gc.collect()
    assert destroyed == [True]


def test_taking_an_object_of_another_plot_is_misuse(qapp):
    plot, other = NeoQCP.QCustomPlot(), NeoQCP.QCustomPlot()
    line = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    with pytest.warns(NeoQCP.MisuseWarning):
        assert other.take(line) is None
    assert other.plottableCount() == 0
    assert plot.plottableCount() == 1


def test_taking_what_is_not_a_plottable_or_item_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(TypeError):
        plot.take(plot.axisRect())
    with pytest.raises(TypeError):
        plot.take(None)
    assert plot.plottableCount() == 0
    assert plot.itemCount() == 0


def test_take_then_add_back_lists_the_object_once(qapp):
    plot = NeoQCP.QCustomPlot()
    line = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    assert plot.take(line) is line
    plot.add(line)
    assert plot.plottableCount() == 1


def test_a_moved_plottable_and_item_stay_valid(qapp):
    first, second = NeoQCP.QCustomPlot(), NeoQCP.QCustomPlot()
    line = first.axisRect().line([0.0, 1.0], [0.0, 1.0])
    moved = second.add(first.take(line))
    assert moved is line
    assert shiboken6.isValid(line)
    line.setVisible(False)
    assert not line.visible()
    assert second.plottable(0) is line

    item = first.axisRect().rect(QCP.Data(1.0, 2.0), QCP.Data(3.0, 4.0))
    moved_item = second.add(first.take(item))
    assert moved_item is item
    assert shiboken6.isValid(item)
    item.setVisible(False)
    assert not item.visible()

    back = first.axisRect().line([0.0, 2.0], [1.0, 3.0])
    assert first.take(back) is back
    assert first.add(back) is back
    assert shiboken6.isValid(back)
    back.setVisible(False)
    assert not back.visible()


def test_a_moved_plottable_does_not_keep_its_old_plot_alive(qapp):
    first, second = NeoQCP.QCustomPlot(), NeoQCP.QCustomPlot()
    line = first.axisRect().line([0.0, 1.0], [0.0, 1.0])
    moved = second.add(first.take(line))
    assert moved is line
    old_ref = weakref.ref(first)
    del first
    gc.collect()
    assert old_ref() is None
    line.setVisible(False)
    assert not line.visible()


def test_a_moved_graph_keeps_its_new_plot_alive(qapp):
    first, second = NeoQCP.QCustomPlot(), NeoQCP.QCustomPlot()
    graph = first.axisRect().line([0.0, 1.0], [0.0, 1.0])
    assert second.add(first.take(graph)) is graph
    new_ref = weakref.ref(second)
    del second
    gc.collect()
    plot = new_ref()
    assert plot is not None
    assert graph.parentPlot() is plot
    assert plot.plottableCount() == 1
    assert plot.plottable(0) is graph
    assert shiboken6.isValid(graph)


def test_a_moved_bars_keeps_its_bars_group_usable(qapp):
    first, second = NeoQCP.QCustomPlot(), NeoQCP.QCustomPlot()
    bars = first.axisRect().bar([0.0, 1.0], [1.0, 2.0])
    group = second.barsGroup()
    bars.setBarsGroup(group)
    assert bars.barsGroup() is group
    moved = second.add(first.take(bars))
    assert moved is bars
    assert shiboken6.isValid(bars)
    assert bars.barsGroup() is None
    assert shiboken6.isValid(group)
    group.setSpacing(7.0)
    assert group.spacing() == 7.0
    bars.setBarsGroup(group)
    assert bars.barsGroup() is group
    shiboken6.delete(second)
    assert not shiboken6.isValid(bars)
    assert not shiboken6.isValid(group)
    with pytest.raises(RuntimeError):
        group.spacing()


def test_a_python_made_bars_moves_between_plots(qapp):
    first, second = NeoQCP.QCustomPlot(), NeoQCP.QCustomPlot()
    bars = NeoQCP.QCPBars()
    assert first.add(bars) is bars
    assert second.add(first.take(bars)) is bars
    assert shiboken6.isValid(bars)
    assert second.plottableCount() == 1
    assert second.plottable(0) is bars
    assert first.plottableCount() == 0
    del first
    gc.collect()
    assert shiboken6.isValid(bars)
    assert second.plottableCount() == 1
    assert second.plottable(0) is bars


def test_adding_none_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(TypeError):
        plot.add(None)
    assert plot.plottableCount() == 0
    assert plot.itemCount() == 0


def _line_plot():
    plot = _shown_plot()
    area = plot.axisRect()
    area.xAxis().setRange(0.0, 4.0)
    area.yAxis().setRange(-1.0, 1.0)
    line = area.line([0.0, 1.0, 2.0], [0.0, 0.0, 0.0])
    plot.replot()
    return plot, area, line


def test_select_test_on_a_line_gives_the_point_hit(qapp):
    plot, area, line = _line_plot()
    pixel = QPointF(area.xAxis().coordToPixel(1.0), area.yAxis().coordToPixel(0.0))
    distance, details = line.selectTest(pixel, False)
    assert distance < 5.0
    assert details["dataIndex"] == 1
    assert details["key"] == 1.0
    assert details["value"] == 0.0
    curve = area.curve([0.0, 1.0, 2.0], [0.0, 1.0, 2.0], [0.0, 0.0, 0.0])
    plot.replot()
    distance, details = curve.selectTest(pixel, False)
    assert distance < 5.0
    assert details == QCPDataSelection(QCPDataRange(1, 2))


def test_select_test_far_away_gives_minus_one_and_none(qapp):
    _, area, line = _line_plot()
    far = QPointF(area.xAxis().coordToPixel(8.0), area.yAxis().coordToPixel(0.0))
    assert line.selectTest(far, False) == (-1.0, None)


def test_select_test_on_an_axis_gives_its_part_enum(qapp):
    _, area, _ = _line_plot()
    position = QPointF(area.xAxis().coordToPixel(1.0), area.rect().bottom())
    distance, part = area.xAxis().selectTest(position, False)
    assert distance >= 0.0
    assert type(part) is NeoQCP.QCPAxis.SelectablePart
    assert part == NeoQCP.QCPAxis.SelectablePart.spAxis


def test_select_test_on_the_legend_box_gives_its_part_enum(qapp):
    plot, _, line = _line_plot()
    legend = plot.legend()
    legend.clearItems()
    legend.addItem(line)
    legend.setVisible(True)
    plot.replot()
    center = legend.outerRect().center()
    distance, part = legend.selectTest(QPointF(center.x(), center.y()), False)
    assert distance >= 0.0
    assert type(part) is NeoQCP.QCPLegend.SelectablePart
    assert part == NeoQCP.QCPLegend.SelectablePart.spLegendBox


def test_select_test_on_a_span_gives_the_part_number(qapp):
    plot = _shown_plot()
    area = plot.axisRect()
    area.xAxis().setRange(0.0, 10.0)
    area.yAxis().setRange(0.0, 10.0)
    span = area.axvspan(2.0, 4.0)
    plot.replot()
    edge = QPointF(area.xAxis().coordToPixel(2.0), area.yAxis().coordToPixel(5.0))
    distance, details = span.selectTest(edge, False)
    assert distance <= 5.0
    assert isinstance(details, int)


def test_a_python_override_may_return_a_number_or_a_pair(qapp):
    class NumberItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()
            self.details = "unset"

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            return 2.0

        def mousePressEvent(self, event):
            self.details = event.details()
            event.accept()

    class PairItem(NumberItem):
        def selectTest(self, pos, onlySelectable):
            return (2.0, 7)

    pos = QPointF(50.0, 50.0)
    click = QPoint(50, 50)
    number_plot = _shown_plot()
    number = number_plot.add(NumberItem())
    with _unraisable_reports() as reports:
        assert number_plot.itemAt(pos, False) is number
        QTest.mouseClick(number_plot, Qt.MouseButton.LeftButton,
                         Qt.KeyboardModifier.NoModifier, click)
    assert reports == []
    assert number.details is None

    pair_plot = _shown_plot()
    pair = pair_plot.add(PairItem())
    with _unraisable_reports() as reports:
        assert pair_plot.itemAt(pos, False) is pair
        QTest.mouseClick(pair_plot, Qt.MouseButton.LeftButton,
                         Qt.KeyboardModifier.NoModifier, click)
    assert reports == []
    assert pair.details == 7
    assert type(pair.details) is int


def test_a_python_override_can_call_super_select_test(qapp):
    class SuperItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()

        def draw(self, context):
            context.rect(QRectF(4.8, -1.0, 0.4, 2.0), QPen(QColor(0, 0, 0), 2),
                         QBrush(QColor(0, 0, 0)))

        def selectTest(self, pos, onlySelectable):
            return super().selectTest(pos, onlySelectable)

    plot = _shown_plot()
    area = plot.axisRect()
    area.xAxis().setRange(0.0, 10.0)
    area.yAxis().setRange(-1.0, 1.0)
    item = plot.add(SuperItem())
    plot.replot()
    point = QPointF(area.xAxis().coordToPixel(5.2), area.yAxis().coordToPixel(0.0))
    with _unraisable_reports() as reports:
        distance, _ = item.selectTest(point, False)
    assert reports == []
    assert 0.0 <= distance < 5.0
    with _unraisable_reports() as reports:
        assert plot.itemAt(point, False) is item
    assert reports == []


def test_a_super_select_test_on_an_axis_rect_subclass_returns_the_base_answer(qapp):
    class RectWithSelectTest(NeoQCP.QCPAxisRect):
        def __init__(self, plot):
            super().__init__(plot)

        def selectTest(self, pos, onlySelectable):
            return super().selectTest(pos, onlySelectable)

    plot = _shown_plot()
    plot.plotLayout().clear()
    rect = RectWithSelectTest(plot)
    plot.plotLayout().addElement(0, 0, rect)
    with _unraisable_reports() as reports:
        assert rect.selectTest(QPointF(5.0, 5.0), False) == (-1.0, None)
    assert reports == []


def test_a_cyclic_details_dict_is_reported_once(qapp):
    class CyclicItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            details = {}
            details["self"] = details
            return (1.0, details)

    pos = QPointF(50.0, 50.0)
    plot = _shown_plot()
    plot.add(CyclicItem())
    with _unraisable_reports() as reports:
        assert plot.itemAt(pos, False) is None
    assert len(reports) == 1
    assert isinstance(reports[0], RecursionError)


def test_a_deep_details_dict_is_reported_once(qapp):
    class DeepItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            details = {}
            current = details
            for _ in range(100):
                child = {}
                current["next"] = child
                current = child
            return (1.0, details)

    pos = QPointF(50.0, 50.0)
    plot = _shown_plot()
    plot.add(DeepItem())
    with _unraisable_reports() as reports:
        assert plot.itemAt(pos, False) is None
    assert len(reports) == 1
    assert isinstance(reports[0], RecursionError)


def test_a_python_override_details_dict_round_trips(qapp):
    class DictItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()
            self.details = "unset"

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            return (2.0, {"dataIndex": 3, "key": 1.5})

        def mousePressEvent(self, event):
            self.details = event.details()
            event.accept()

    pos = QPointF(50.0, 50.0)
    plot = _shown_plot()
    item = plot.add(DictItem())
    with _unraisable_reports() as reports:
        assert plot.itemAt(pos, False) is item
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton,
                         Qt.KeyboardModifier.NoModifier, QPoint(50, 50))
    assert reports == []
    assert item.details == {"dataIndex": 3, "key": 1.5}
    assert type(item.details["dataIndex"]) is int
    assert type(item.details["key"]) is float


def _details_after_a_python_override(value):
    class DetailsItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()
            self.details = "unset"

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            return (2.0, value)

        def mousePressEvent(self, event):
            self.details = event.details()
            event.accept()

    pos = QPointF(50.0, 50.0)
    plot = _shown_plot()
    item = plot.add(DetailsItem())
    with _unraisable_reports() as reports:
        assert plot.itemAt(pos, False) is item
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton,
                         Qt.KeyboardModifier.NoModifier, QPoint(50, 50))
    assert reports == []
    return item.details


def test_a_python_override_details_bool_round_trips(qapp):
    details = _details_after_a_python_override(True)
    assert type(details) is bool
    assert details is True


def test_a_python_override_details_str_round_trips(qapp):
    details = _details_after_a_python_override("hit")
    assert type(details) is str
    assert details == "hit"


def test_a_python_override_details_big_int_round_trips(qapp):
    details = _details_after_a_python_override(2**40)
    assert type(details) is int
    assert details == 2**40


def test_a_python_override_details_float_round_trips(qapp):
    details = _details_after_a_python_override(1.5)
    assert type(details) is float
    assert details == 1.5


@pytest.mark.parametrize("value,round_trips", [
    (-2**63, True),
    (-2**31 - 1, True),
    (2**63, False),
])
def test_a_python_override_details_int_boundaries(qapp, value, round_trips):
    if round_trips:
        details = _details_after_a_python_override(value)
        assert type(details) is int
        assert details == value
        return

    class OverflowItem(NeoQCP.QCPItem):
        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            return (2.0, value)

    pos = QPointF(50.0, 50.0)
    plot = _shown_plot()
    plot.add(OverflowItem())
    with _unraisable_reports() as reports:
        assert plot.itemAt(pos, False) is None
    assert len(reports) == 1
    assert isinstance(reports[0], OverflowError)


def test_a_python_override_details_enum_is_an_int(qapp):
    class EnumItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()
            self.details = "unset"

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            return (2.0, NeoQCP.QCPAxis.SelectablePart.spAxis)

        def mousePressEvent(self, event):
            self.details = event.details()
            event.accept()

    pos = QPointF(50.0, 50.0)
    plot = _shown_plot()
    item = plot.add(EnumItem())
    with _unraisable_reports() as reports:
        assert plot.itemAt(pos, False) is item
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton,
                         Qt.KeyboardModifier.NoModifier, QPoint(50, 50))
    assert reports == []
    assert item.details == 1
    assert type(item.details) is int


def test_a_wrong_select_test_return_is_reported_once(qapp):
    class BadItem(NeoQCP.QCPItem):
        def __init__(self, value):
            super().__init__()
            self.value = value

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            return self.value

    pos = QPointF(50.0, 50.0)
    for value in ("x", (1.0, 2.0, 3.0), (1.0, object())):
        plot = _shown_plot()
        plot.add(BadItem(value))
        with _unraisable_reports() as reports:
            assert plot.itemAt(pos, False) is None
        assert len(reports) == 1


def test_a_select_test_distance_too_big_for_a_double_is_reported_once(qapp):
    class BigDistanceItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            return (10**400, None)

    pos = QPointF(50.0, 50.0)
    plot = _shown_plot()
    plot.add(BigDistanceItem())
    with _unraisable_reports() as reports:
        assert plot.itemAt(pos, False) is None
    assert len(reports) == 1
    assert isinstance(reports[0], OverflowError)


def test_a_select_test_distance_too_big_keeps_its_overflow_error(qapp):
    class BigDistanceBadDetailsItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()

        def draw(self, context):
            pass

        def selectTest(self, pos, onlySelectable):
            return (10**400, object())

    pos = QPointF(50.0, 50.0)
    plot = _shown_plot()
    plot.add(BigDistanceBadDetailsItem())
    with _unraisable_reports() as reports:
        assert plot.itemAt(pos, False) is None
    assert len(reports) == 1
    assert isinstance(reports[0], OverflowError)


def test_plottable_at_gives_the_plottable_and_its_data_point(qapp):
    plot, area, line = _line_plot()
    pixel = QPointF(area.xAxis().coordToPixel(2.0), area.yAxis().coordToPixel(0.0))
    hit, point = plot.plottableAt(pixel, False)
    assert hit is line
    assert (point.row, point.component) == (2, 0)


def test_plottable_at_on_empty_space_gives_none_and_minus_one_row(qapp):
    plot, area, _ = _line_plot()
    empty = QPointF(area.xAxis().coordToPixel(3.0), area.yAxis().coordToPixel(0.5))
    hit, point = plot.plottableAt(empty, False)
    assert hit is None and (point.row, point.component) == (-1, -1)


def test_plottable_at_only_selectable_skips_an_unselectable_graph(qapp):
    plot, area, line = _line_plot()
    line.setSelectable(QCP.SelectionType.stNone)
    pixel = QPointF(area.xAxis().coordToPixel(2.0), area.yAxis().coordToPixel(0.0))
    hit, point = plot.plottableAt(pixel, True)
    assert hit is None and (point.row, point.component) == (-1, -1)
    hit, point = plot.plottableAt(pixel, False)
    assert hit is line
    assert (point.row, point.component) == (2, 0)


def test_every_plottable_has_system_drawn_data_range_and_select_test():
    plottable_classes = [
        "QCPPlottable",
        "QCPColorMapped",
        "QCPContoured",
        "QCPColorMap",
        "QCPColorMap",
        "QCPHistogram2D",
        "QCPLine",
        "QCPGraph",
        "QCPWaterfallGraph",
        "QCPFillBetween",
        "QCPHistogram",
        "QCPErrorBars",
        "QCPIntervals",
        "QCPBars",
        "QCPCurve",
        "QCPFinancial",
        "QCPStatisticalBox",
        "QCPPolarGraph",
        "QCPGraphPlottable1D",
        "QCPBubbles",
        "QCPEvents",
        "QCPHexbin",
        "QCPTriangleMap",
        "QCPPolarBars",
        "QCPPolarColorMap",
        "QCPStackedAreas",
        "QCPStreamlines",
        "QCPVectorField",
        "QCPViolin",
    ]
    for name in dir(NeoQCP):
        member = getattr(NeoQCP, name)
        if isinstance(member, type) and issubclass(member, NeoQCP.QCPPlottable):
            assert name in plottable_classes
    missing = {}
    for name in plottable_classes:
        plottable = getattr(NeoQCP, name)
        absent = [member for member in ("system", "drawnDataRange", "selectTest")
                  if not hasattr(plottable, member)]
        if absent:
            missing[name] = absent
    assert missing == {}


def _bars_case(plot):
    area = plot.axisRect()
    area.xAxis().setRange(0.0, 4.0)
    area.yAxis().setRange(0.0, 4.0)
    bars = area.bar([0.0, 1.0, 2.0], [1.0, 2.0, 3.0], width=0.5)
    point = QPointF(area.xAxis().coordToPixel(1.0), area.yAxis().coordToPixel(1.0))
    return bars, area.system(area.xAxis(), area.yAxis()), point


def _curve_case(plot):
    area = plot.axisRect()
    area.xAxis().setRange(0.0, 4.0)
    area.yAxis().setRange(0.0, 4.0)
    curve = area.curve([0.0, 1.0, 2.0], [0.0, 1.0, 2.0], [1.0, 2.0, 1.0])
    point = QPointF(area.xAxis().coordToPixel(1.0), area.yAxis().coordToPixel(2.0))
    return curve, area.system(area.xAxis(), area.yAxis()), point


def _financial_case(plot):
    area = plot.axisRect()
    area.xAxis().setRange(0.0, 4.0)
    area.yAxis().setRange(0.0, 4.0)
    candles = area.candlestick([0.0, 1.0, 2.0], [1.0, 2.0, 1.0], [2.0, 3.0, 2.0],
                               [0.0, 1.0, 0.0], [1.5, 2.5, 1.5])
    point = QPointF(area.xAxis().coordToPixel(1.0), area.yAxis().coordToPixel(2.25))
    return candles, area.system(area.xAxis(), area.yAxis()), point


def _statistical_box_case(plot):
    area = plot.axisRect()
    area.xAxis().setRange(0.0, 4.0)
    area.yAxis().setRange(0.0, 4.0)
    box = area.statisticalBox()
    box.addData(1.0, 0.0, 1.0, 2.0, 3.0, 4.0)
    point = QPointF(area.xAxis().coordToPixel(1.0), area.yAxis().coordToPixel(2.0))
    return box, area.system(area.xAxis(), area.yAxis()), point


def _polar_graph_case(plot):
    plot.plotLayout().clear()
    area = NeoQCP.QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    area.angularAxis().setRange(0.0, 360.0)
    area.angularAxis().setAngle(0.0)
    area.angularAxis().setRangeReversed(True)
    area.radialAxis().setRange(0.0, 4.0)
    graph = area.polarGraph([0.0, 90.0, 180.0], [1.0, 2.0, 3.0])
    plot.replot()
    point = area.angularAxis().coordToPixel(90.0, 2.0)
    return graph, area.system(area.angularAxis(), area.radialAxis()), point


@pytest.mark.parametrize("make_case", [
    _bars_case,
    _curve_case,
    _financial_case,
    _statistical_box_case,
    _polar_graph_case,
], ids=["QCPBars", "QCPCurve", "QCPFinancial", "QCPStatisticalBox", "QCPPolarGraph"])
def test_a_template_plottable_reports_its_system_data_box_and_hit(qapp, make_case):
    plot = _shown_plot()
    plottable, system, point = make_case(plot)
    plot.replot()
    assert plottable.system() is system
    box = plottable.drawnDataRange()
    assert isinstance(box, NeoQCP.QCPDataBox)
    distance, details = plottable.selectTest(point, False)
    assert 0.0 <= distance < 8.0
    assert details is not None


def test_a_taken_python_made_part_is_freed_when_dropped(qapp):
    plot = NeoQCP.QCustomPlot()
    bars = NeoQCP.QCPBars()
    assert plot.add(bars) is bars
    assert plot.take(bars) is bars
    bars_ref = weakref.ref(bars)
    del bars
    gc.collect()
    assert bars_ref() is None

    class TextItem(NeoQCP.QCPItemText):
        pass

    item = TextItem()
    destroyed = []
    item.destroyed.connect(lambda *_: destroyed.append(True))
    assert plot.add(item) is item
    assert plot.take(item) is item
    item_ref = weakref.ref(item)
    del item
    gc.collect()
    assert item_ref() is None
    assert destroyed == [True]
