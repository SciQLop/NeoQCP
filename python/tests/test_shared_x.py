"""Task 2: the shared-x example runs from Python (make, axisRect, line, range)."""

import array

import numpy as np
import pytest
from PySide6.QtGui import QColor, QPen

import NeoQCP
import shared_x


def test_shared_x_builds_two_panels(qapp):
    plot = shared_x.make()
    ax1, ax2 = plot.axisRect(0, 0), plot.axisRect(1, 0)
    assert isinstance(ax1, NeoQCP.QCPAxisRect) and isinstance(ax2, NeoQCP.QCPAxisRect)
    assert ax1.yAxis().label() == "Signal 1"
    assert ax2.yAxis().label() == "Signal 2"
    assert ax2.xAxis().label() == "Time (s)"


def test_shared_x_shares_the_x_range(qapp):
    plot = shared_x.make()
    plot.replot()
    r1, r2 = plot.axisRect(0, 0).xAxis().range(), plot.axisRect(1, 0).xAxis().range()
    assert (r1.lower, r1.upper) == (r2.lower, r2.upper)
    assert r1.lower <= 0 and r1.upper >= 10      # the union of 0..8 and 2..10


def test_line_takes_numpy_lists_and_buffers(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    for keys, values in [(np.arange(5.0), np.ones(5)), ([0, 1, 2], [3.0, 4.0, 5.0]),
                         (array.array("d", [0, 1]), array.array("d", [2, 3]))]:
        assert isinstance(rect.line(keys, values, pen=QPen(QColor(31, 119, 180), 1.5)), NeoQCP.QCPGraph)


@pytest.mark.parametrize("keys, values, error", [
    (np.arange(5.0), np.ones(4), ValueError),            # lengths differ
    (np.arange(4.0), np.ones((2, 2)), ValueError),       # not 1-D
    (["a", 2.0], [1.0, 2.0], TypeError),                 # neither numbers nor names
])
def test_line_refuses_bad_data(qapp, keys, values, error):
    rect = NeoQCP.QCustomPlot().axisRect()
    with pytest.raises(error):
        rect.line(keys, values)
