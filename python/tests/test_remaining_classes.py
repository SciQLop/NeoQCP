"""Remaining plottables and items (coverage rows 1, 2, 7, 11, 12, 19): the plot-level item creators, a
statistical box from explicit quartiles, the 2-D histogram, the polar area and its graphs, and the text
element of a layout."""

import numpy as np
from PySide6.QtCore import QPointF

from NeoQCP import (QCPHistogram2D, QCPItemBracket, QCPItemCurve, QCPItemLine, QCPItemPixmap, QCPItemRect,
                    QCPItemRichText, QCPItemRSpan, QCPItemText, QCPItemZoomIndicator, QCPLayoutGrid, QCPPolarArea,
                    QCPPolarGraph, QCPRange, QCPStatisticalBox, QCPTextElement, QCustomPlot)


def test_add_line_returns_a_line_item_with_settable_ends(qapp):
    line = QCustomPlot().addLine()
    assert isinstance(line, QCPItemLine)
    line.start.setCoords(QPointF(1.0, 2.0))
    assert line.start.coords() == QPointF(1.0, 2.0)


def test_add_rect_returns_a_rect_item_with_settable_corner(qapp):
    rect = QCustomPlot().addRect()
    assert isinstance(rect, QCPItemRect)
    rect.topLeft.setCoords(QPointF(0.0, 1.0))
    assert rect.topLeft.coords() == QPointF(0.0, 1.0)


def test_add_text_returns_a_text_item_that_holds_its_text(qapp):
    text = QCustomPlot().addText()
    assert isinstance(text, QCPItemText)
    text.setText("ax1")
    assert text.text() == "ax1"


def test_add_curve_bracket_rich_text_and_rspan_return_their_items(qapp):
    plot = QCustomPlot()
    assert isinstance(plot.addCurve(), QCPItemCurve)
    assert isinstance(plot.addBracket(), QCPItemBracket)
    rich = plot.addRichText()
    assert isinstance(rich, QCPItemRichText)
    rich.setText("<b>bold</b>")
    assert rich.text() == "<b>bold</b>"
    assert isinstance(plot.addRSpan(), QCPItemRSpan)


def test_add_pixmap_and_zoom_indicator_return_their_items(qapp):
    plot = QCustomPlot()
    assert isinstance(plot.addPixmap(), QCPItemPixmap)
    assert isinstance(plot.addZoomIndicator(), QCPItemZoomIndicator)


def test_statistical_box_takes_explicit_quartiles(qapp):
    box = QCustomPlot().axisRect().statisticalBox()
    assert isinstance(box, QCPStatisticalBox)
    box.addData(1.0, 0.0, 1.0, 2.0, 3.0, 4.0)
    box.addData(2.0, 0.0, 1.0, 2.0, 3.0, 4.0, np.array([5.0, -1.0]))
    assert box.dataCount() == 2


def test_histogram2d_bins_points_and_takes_a_data_range(qapp):
    rect = QCustomPlot().axisRect()
    x = np.linspace(0.0, 1.0, 100)
    hist = rect.histogram2D(x, x * 2.0, keyBins=10, valueBins=5)
    assert isinstance(hist, QCPHistogram2D)
    hist.setDataRange(QCPRange(0.0, 7.0))
    assert hist.dataRange().upper == 7.0


def test_polar_area_takes_its_axes_and_a_polar_graph(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    area = QCPPolarArea(plot)
    layout.addElement(0, 0, area)
    area.angularAxis().setRange(0.0, 360.0)
    area.angularAxis().setAngle(0.0)
    area.angularAxis().setRangeReversed(True)
    assert area.angularAxis().range().upper == 360.0
    assert area.angularAxis().rangeReversed() is True
    graph = area.polarGraph(np.array([0.0, 90.0, 180.0]), np.array([1.0, 2.0, 3.0]))
    assert isinstance(graph, QCPPolarGraph)
    assert graph.dataCount() == 3


def test_text_element_is_a_layout_row_with_its_text(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    title = QCPTextElement(plot, "GridSpec")
    layout.insertRow(0)
    assert layout.addElement(0, 0, title) is title
    assert title.text() == "GridSpec"
    assert isinstance(layout, QCPLayoutGrid)


def test_statistical_box_and_polar_graph_take_a_pen_and_a_brush(qapp):
    from PySide6.QtCore import Qt
    from PySide6.QtGui import QColor

    box = QCustomPlot().axisRect().statisticalBox()
    box.setBrush(QColor(31, 119, 180, 70))
    box.setPen(Qt.NoPen)
    plot = QCustomPlot()
    plot.plotLayout().clear()
    area = QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    graph = area.polarGraph([0.0, 90.0], [1.0, 2.0])
    graph.setBrush(QColor(200, 0, 0))
    graph.setPen(Qt.NoPen)
    assert graph.dataCount() == 2


def test_item_position_takes_an_axis_rect_and_a_placement(qapp):
    plot = QCustomPlot()
    line = plot.addLine()
    line.start.setAxisRect(plot.axisRect())
    line.start.setType(4)  # QCPItemPosition::ptAxisRectAbsolute
    line.start.setCoords(QPointF(3.0, 4.0))
    assert line.start.coords() == QPointF(3.0, 4.0)
