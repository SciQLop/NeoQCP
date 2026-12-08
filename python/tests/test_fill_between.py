"""fill-between: the Up and Down keys move the orange line by a tenth, and nothing else moves it."""

import numpy as np
import pytest
from PySide6.QtCore import Qt
from PySide6.QtGui import QColor, QPen
from PySide6.QtTest import QTest

import fill_between
import NeoQCP
from NeoQCP import QCPGraph, QCPScatterStyle, QCustomPlot


def orange_values(plot):
    graph = plot.plottable(1)   # first, second, then the fill
    return np.array([graph.dataMainValue(i) for i in range(graph.dataCount())])


@pytest.mark.parametrize("key, step", [(Qt.Key_Up, 0.1), (Qt.Key_Down, -0.1)])
def test_arrow_key_moves_the_orange_line(qapp, key, step):
    plot = fill_between.make()
    plot.show()
    before = orange_values(plot)
    QTest.keyClick(plot, key)
    np.testing.assert_allclose(orange_values(plot), before + step)


def test_other_keys_leave_the_orange_line(qapp):
    plot = fill_between.make()
    before = orange_values(plot)
    QTest.keyClick(plot, Qt.Key_A)
    np.testing.assert_array_equal(orange_values(plot), before)


def test_line_takes_every_line_option_as_a_keyword(qapp):
    plot = QCustomPlot()
    rect = plot.axisRect()
    graph = rect.line([0.0, 1.0], [0.0, 1.0], pen=QPen(QColor(31, 119, 180)), width=2.0, name="a",
                      scatterStyle=QCPScatterStyle(QCPScatterStyle.ssDisc, QColor(31, 119, 180), 7),
                      keyAxis=rect.xAxis(), valueAxis=rect.yAxis())
    assert isinstance(graph, QCPGraph)


def test_fill_below_brush_is_none_or_a_brush(qapp):
    plot = fill_between.make()
    first, second = plot.plottable(0), plot.plottable(1)
    plot.axisRect().fillBetween(first, second, brush=QColor(44, 160, 44, 76), belowBrush=None)
    with pytest.raises(TypeError, match="belowBrush"):
        plot.axisRect().fillBetween(first, second, belowBrush=3)


def test_fill_between_returns_the_fill_to_restyle_or_remove(qapp):
    plot = fill_between.make()
    first, second = plot.plottable(0), plot.plottable(1)
    fill = plot.axisRect().fillBetween(first, second, brush=QColor(44, 160, 44, 76))
    assert fill is not None
    count = plot.plottableCount()
    plot.removePlottable(fill)
    assert plot.plottableCount() == count - 1


def test_fill_between_returns_the_fill_part_type(qapp):
    plot = fill_between.make()
    fill = plot.axisRect().fillBetween(plot.plottable(0), plot.plottable(1))
    assert isinstance(fill, NeoQCP.QCPFillBetween)
