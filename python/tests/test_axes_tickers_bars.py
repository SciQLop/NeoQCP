"""Axes, tickers, pens, colour gradients, error bars, bar groups and linked axes (coverage rows 3, 5, 8,
9, 16, 17, 22, 24, 25, 26, 29)."""

import gc
import sys
import weakref

import numpy as np
import pytest
from PySide6.QtCore import Qt
from PySide6.QtGui import QColor
from PySide6.QtTest import QTest

import NeoQCP


def graph_on(rect):
    return rect.line([0.0, 1.0, 2.0], [0.0, 1.0, 0.5])


# Handles: a setter that takes a handle also takes the axis itself.


def test_handle_setters_take_the_axis_itself(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    graph = graph_on(rect)
    top = rect.axis(NeoQCP.QCPAxis.atTop)
    graph.setKeyAxis(top)
    graph.setValueAxis(top)
    assert graph.keyAxis() is top
    assert graph.valueAxis() is top


def test_handle_setters_still_take_a_handle(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    graph = graph_on(rect)
    right = rect.axis(NeoQCP.QCPAxis.atRight)
    graph.setValueAxis(right)
    assert graph.valueAxis() is right


# Pens: a pen argument takes a QPen, a Qt.PenStyle, a QColor or None.


@pytest.mark.parametrize("pen", [Qt.NoPen, QColor(255, 0, 0), None])
def test_pen_argument_takes_a_style_a_colour_or_none(qapp, pen):
    rect = NeoQCP.QCustomPlot().axisRect()
    rect.line([0.0, 1.0], [0.0, 1.0], pen=pen)
    rect.axhline(0.5, pen=pen)


def test_pen_argument_refuses_a_string(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    with pytest.raises(TypeError):
        rect.line([0.0, 1.0], [0.0, 1.0], pen="red")
