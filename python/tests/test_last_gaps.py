"""The last NeoQCP 3.0 members the Python bindings were missing: drawn data boxes and system getters."""

import pytest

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
