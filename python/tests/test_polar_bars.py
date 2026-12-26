"""Polar bars: wedges between a base and a radius across an angular width."""

import numpy as np
import pytest
from PySide6.QtCore import Qt
from PySide6.QtGui import QColor

from NeoQCP import QCPPolarArea, QCPPolarBars, QCustomPlot


def polar_area(plot):
    plot.plotLayout().clear()
    area = QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    area.angularAxis().setRange(0.0, 360.0)
    area.radialAxis().setRange(0.0, 2.0)
    return area


def test_bar_shortcut_takes_arrays(qapp):
    plot = QCustomPlot()
    area = polar_area(plot)
    angles = np.array([0.0, 90.0, 180.0])
    radii = np.array([1.0, 0.5, 1.5])
    bars = area.bar(angles, radii, width=20.0, base=0.25, name="rose")
    assert isinstance(bars, QCPPolarBars)
    assert bars.dataCount() == 3
    assert bars.name() == "rose"
    assert bars.at(0).angle == 0.0
    assert bars.at(1).radius == 0.5
    assert bars.at(2).width == 20.0
    assert bars.at(0).base == 0.25


def test_bar_shortcut_takes_a_pen_and_a_brush(qapp):
    plot = QCustomPlot()
    bars = polar_area(plot).bar([0.0, 90.0], [1.0, 0.5], brush=QColor("green"), pen=Qt.NoPen)
    assert bars.brush().color() == QColor("green")
    assert bars.pen().style() == Qt.NoPen


def test_bar_data_calls_and_feed(qapp):
    bars = QCPPolarBars()
    bars.setData([0.0, 90.0], [1.0, 0.5], [10.0, 10.0], [0.0, 0.2])
    assert bars.dataCount() == 2
    bars.addData([180.0], [1.5], [10.0], [0.0])
    assert bars.dataCount() == 3
    bars.removeDataBefore(90.0)
    assert bars.dataCount() == 2
    feed = bars.feed()
    feed.setData(np.array([10.0, 20.0]), np.array([0.4, 0.6]),
                 np.array([5.0, 5.0]), np.array([0.1, 0.1]))
    for _ in range(20):
        qapp.processEvents()
    assert bars.dataCount() == 2
    assert bars.at(1).radius == 0.6


def test_bar_bad_lengths_raise(qapp):
    plot = QCustomPlot()
    area = polar_area(plot)
    with pytest.raises(ValueError):
        area.bar([0.0, 1.0], [1.0], width=10.0)
