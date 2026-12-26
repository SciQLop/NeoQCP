"""Bubbles: pixel discs sized by a size range, coloured by value, with legend size rows."""

import numpy as np
import pytest

import NeoQCP
from NeoQCP import QCPBubbleSizeLegendItem, QCPBubbles, QCPColorGradient, QCPPolarArea, QCustomPlot


@pytest.fixture
def rect(qapp):
    plot = QCustomPlot()
    return plot.axisRect()


def test_bubbles_shortcut_takes_arrays(rect):
    x = np.array([0.0, 1.0, 2.0])
    y = np.array([1.0, 2.0, 1.0])
    sizes = np.array([1.0, 4.0, 9.0])
    values = np.array([0.0, 1.0, 2.0])
    bubbles = rect.bubbles(x, y, sizes, values=values, diameters=(4, 40), name="b")
    assert isinstance(bubbles, QCPBubbles)
    assert bubbles.dataCount() == 3
    assert bubbles.at(0).size == 1.0
    assert bubbles.name() == "b"
    assert bubbles.sizeRange().lower == 1.0
    assert bubbles.sizeRange().upper == 9.0
    assert bubbles.diameterForSize(1.0) == 4.0
    assert bubbles.diameterForSize(9.0) == 40.0


def test_bubbles_without_values_use_the_cycle_colour(rect):
    bubbles = rect.bubbles([0.0, 1.0], [1.0, 2.0], [2.0, 3.0])
    assert bubbles.dataCount() == 2


def test_bubbles_set_size_range(rect):
    bubbles = rect.bubbles([0.0, 1.0], [1.0, 2.0], [1.0, 9.0])
    bubbles.setSizeRange(0.0, 100.0)
    assert bubbles.sizeRange().lower == 0.0
    assert bubbles.diameterForSize(0.0) == 4.0
    assert bubbles.diameterForSize(100.0) == 40.0


def test_bubbles_data_calls_and_feed(rect, qapp):
    bubbles = QCPBubbles()
    bubbles.setData([0.0, 1.0], [1.0, 2.0], [1.0, 2.0], [0.5, 0.5])
    assert bubbles.dataCount() == 2
    bubbles.addData([2.0], [3.0], [4.0], [0.5])
    assert bubbles.dataCount() == 3
    bubbles.removeDataBefore(1.0)
    assert bubbles.dataCount() == 2
    feed = bubbles.feed()
    feed.setData([0.0], [1.0], [2.0], [0.5])
    for _ in range(20):
        qapp.processEvents()
    assert bubbles.dataCount() == 1
    assert bubbles.at(0).size == 2.0


def test_bubbles_bad_lengths_raise(rect):
    with pytest.raises(ValueError):
        rect.bubbles([0.0, 1.0], [1.0], [1.0, 2.0])


def test_bubbles_auto_size_range_follows_added_rows(rect):
    bubbles = rect.bubbles([0.0, 1.0], [1.0, 2.0], [1.0, 9.0])
    assert bubbles.diameterForSize(9.0) == 40.0
    bubbles.addData([2.0], [3.0], [99.0])
    assert bubbles.sizeRange().upper == 99.0
    assert bubbles.diameterForSize(9.0) < 40.0


def test_legend_add_sizes_makes_size_rows(qapp):
    plot = QCustomPlot()
    bubbles = plot.axisRect().bubbles([0.0, 1.0], [1.0, 2.0], [1.0, 9.0])
    legend = plot.legend()
    legend.addSizes(bubbles, [1.0, 9.0])
    rows = [legend.item(i) for i in range(legend.itemCount())
            if isinstance(legend.item(i), QCPBubbleSizeLegendItem)]
    assert len(rows) == 2
    assert rows[0].bubbles() is not None
    assert rows[0].diameter().px == 4.0
    assert rows[1].diameter().px == 40.0


def test_bubbles_on_a_polar_area(qapp):
    plot = QCustomPlot()
    plot.plotLayout().clear()
    area = QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    bubbles = area.bubbles(np.array([0.0, 1.0]), np.array([0.5, 1.0]), np.array([1.0, 4.0]))
    assert isinstance(bubbles, QCPBubbles)
    assert bubbles.dataCount() == 2


def test_bubbles_take_a_gradient(rect):
    bubbles = rect.bubbles([1, 2], [1, 2], [1, 4], values=[0.0, 1.0], gradient=QCPColorGradient.gpViridis)
    assert bubbles.gradient() == QCPColorGradient(QCPColorGradient.gpViridis)
    with pytest.raises(TypeError):
        rect.bubbles([1, 2], [1, 2], [1, 4], values=[0.0, 1.0], gradient=3.5)
