"""fill-between: the Up and Down keys move the orange line by a tenth, and nothing else moves it."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
from NeoQCP import QCP
import numpy as np
import pytest
from PySide6.QtCore import Qt
from PySide6.QtGui import QBrush, QColor, QPen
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


def test_fill_below_brush_is_read_back_and_set(qapp):
    plot = fill_between.make()
    fill = plot.axisRect().fillBetween(plot.plottable(0), plot.plottable(1))
    assert fill.belowBrush() is None
    fill.setBelowBrush(QColor(200, 0, 0))
    assert fill.belowBrush().color() == QColor(200, 0, 0)
    with pytest.raises(TypeError, match="brush"):
        fill.setBelowBrush(3)
    fill.setBelowBrush(None)
    assert fill.belowBrush() is None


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


# The fill's brush colours the side where the first line is on top, the below brush the side where it
# is below: read the pixels of a crossing pair to pin which colour lands where.
RED = QColor(200, 0, 0).rgb()
BLUE = QColor(0, 0, 200).rgb()


def crossing_plot(below):
    plot = QCustomPlot()
    plot.resize(300, 200)
    rect = plot.axisRect()
    rect.xAxis().setRange(0.0, 1.0)
    rect.yAxis().setRange(0.0, 1.0)
    first = rect.line([0.0, 1.0], [0.0, 1.0])
    second = rect.line([0.0, 1.0], [1.0, 0.0])
    rect.fillBetween(first, second, brush=QColor(200, 0, 0), belowBrush=below)
    return plot, rect


def pixel_at(plot, rect, x, y):
    plot.replot()
    image = plot.toPixmap(QCPExportOptions(size=QSize(300, 200))).toImage()
    return image.pixel(int(rect.xAxis().coordToPixel(x)), int(rect.yAxis().coordToPixel(y)))


def test_below_brush_colour_lands_on_the_lower_side(qapp):
    plot, rect = crossing_plot(QColor(0, 0, 200))
    assert pixel_at(plot, rect, 0.75, 0.5) == RED   # the first line is on top here
    assert pixel_at(plot, rect, 0.25, 0.5) == BLUE  # the first line is below here


def test_below_brush_none_keeps_the_main_brush_on_both_sides(qapp):
    plot, rect = crossing_plot(None)
    assert pixel_at(plot, rect, 0.75, 0.5) == RED
    assert pixel_at(plot, rect, 0.25, 0.5) == RED   # no distinct fill below


def test_below_brush_no_brush_leaves_the_lower_side_open(qapp):
    plot, rect = crossing_plot(QBrush(Qt.BrushStyle.NoBrush))
    background = pixel_at(plot, rect, 0.5, 0.95)   # above both lines: unfilled
    assert pixel_at(plot, rect, 0.75, 0.5) == RED
    assert pixel_at(plot, rect, 0.25, 0.5) == background   # no fill below: the background shows
