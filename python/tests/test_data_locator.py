"""QCPDataLocator: finding a graph's datum under a pixel or key from Python."""

import math

import pytest
from PySide6.QtCore import QPointF
from PySide6.QtTest import QTest

import NeoQCP
from NeoQCP import QCP


def _shown_plot():
    plot = NeoQCP.QCustomPlot()
    plot.resize(640, 480)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    rect = plot.axisRect()
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-2.0, 2.0)
    return plot, rect


def test_default_locator_is_empty(qapp):
    locator = NeoQCP.QCPDataLocator()
    assert locator.isValid() is False
    assert locator.plottable() is None
    assert locator.hitPlottable() is None
    assert locator.dataIndex() == -1
    assert math.isnan(locator.data())
    assert locator.locate(QPointF(0.5, 0.5)) is False
    assert locator.isValid() is False


def test_locator_finds_a_graph_at_a_pixel_and_a_key(qapp):
    plot, rect = _shown_plot()
    graph = rect.line([0.0, 1.0, 2.0, 3.0], [0.0, 1.0, 0.0, -1.0])
    plot.replot()
    pixel = QPointF(rect.xAxis().coordToPixel(1.0), rect.yAxis().coordToPixel(1.0))
    locator = NeoQCP.QCPDataLocator()
    locator.setPlottable(graph)
    assert locator.locate(pixel) is True
    assert locator.isValid() is True
    assert locator.plottable() is graph
    assert locator.hitPlottable() is graph
    assert locator.key() == pytest.approx(1.0, abs=1e-6)
    assert locator.value() == pytest.approx(1.0, abs=1e-6)
    assert locator.dataIndex() == 1

    assert locator.locateAtKey(graph, 1.0) is True
    assert locator.isValid() is True
    assert locator.key() == pytest.approx(1.0)
    assert locator.value() == pytest.approx(1.0)
    assert locator.dataIndex() == 1
    values = locator.componentValues()
    assert isinstance(values, list)
    assert all(isinstance(value, float) for value in values)
    assert values == pytest.approx([1.0])
    assert locator.plottable() is graph
    assert locator.hitPlottable() is graph


def test_an_empty_plot_area_leaves_the_locator_invalid(qapp):
    plot, rect = _shown_plot()
    graph = rect.line([], [])
    plot.replot()
    locator = NeoQCP.QCPDataLocator()
    assert locator.locate(QPointF(rect.rect().center())) is False
    locator.setPlottable(graph)
    assert locator.locate(QPointF(rect.rect().center())) is False
    assert locator.isValid() is False
    assert locator.hitPlottable() is None
    assert locator.locateAtKey(graph, 1.0) is False
    assert locator.isValid() is False
