"""Contour shortcuts: levels in colorMap options and contours without the colour map."""

import numpy as np
import pytest

from NeoQCP import QCPColorMap


@pytest.fixture
def rect(qapp):
    plot = None
    from NeoQCP import QCustomPlot
    plot = QCustomPlot()
    return plot.axisRect()


def test_color_map_shortcut_takes_contour_levels(rect):
    x = np.array([0.0, 1.0, 2.0])
    y = np.array([0.0, 1.0])
    z = np.arange(6.0).reshape(3, 2)
    cmap = rect.colorMap(x, y, z, contours=[1.5, 3.5])
    assert isinstance(cmap, QCPColorMap)
    assert list(cmap.contourLevels()) == [1.5, 3.5]


def test_color_map_shortcut_takes_contour_count(rect):
    cmap = rect.colorMap([0.0, 1.0, 2.0], [0.0, 1.0], [0.0, 1.0, 2.0, 3.0, 4.0, 5.0],
                         contours=4)
    assert isinstance(cmap, QCPColorMap)


def test_rect_contour_draws_without_colours(rect):
    cmap = rect.contour(np.array([0.0, 1.0, 2.0]), np.array([0.0, 1.0]),
                        np.arange(6.0).reshape(3, 2), [1.5, 3.5])
    assert isinstance(cmap, QCPColorMap)
    assert list(cmap.contourLevels()) == [1.5, 3.5]
    assert cmap.imageVisible() is False


def test_rect_contour_needs_levels(rect):
    with pytest.raises(ValueError):
        rect.contour([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0], [])
