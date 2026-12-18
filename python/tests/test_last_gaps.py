"""The last NeoQCP 3.0 members the Python bindings were missing: drawn data boxes and system getters."""

import gc
import weakref

import pytest
import shiboken6

import NeoQCP
from NeoQCP import QCP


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


def test_adding_none_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(TypeError):
        plot.add(None)
    assert plot.plottableCount() == 0
    assert plot.itemCount() == 0
