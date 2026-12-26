"""Polar colour maps: a colour per angle and radius cell, coloured through the polar area's scale."""

import numpy as np
import pytest

from NeoQCP import QCPPolarArea, QCPPolarColorMap, QCustomPlot


def polar_area(plot):
    plot.plotLayout().clear()
    area = QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    area.angularAxis().setRange(0.0, 360.0)
    area.radialAxis().setRange(0.0, 1.0)
    return area


def test_color_map_shortcut_takes_arrays(qapp):
    plot = QCustomPlot()
    area = polar_area(plot)
    angles = np.array([0.0, 90.0, 180.0, 270.0])
    radii = np.array([0.25, 0.75])
    z = np.arange(8.0).reshape(4, 2)
    heat = area.colorMap(angles, radii, z, name="heat")
    assert isinstance(heat, QCPPolarColorMap)
    assert heat.name() == "heat"
    assert heat.colorScale() is not None
    assert heat.colorScale() == area.colorScale()
    assert heat.dataRange().lower == 0.0
    assert heat.dataRange().upper == 7.0


def test_color_map_set_data_replaces_the_grid(qapp):
    plot = QCustomPlot()
    area = polar_area(plot)
    heat = area.colorMap([0.0, 180.0], [0.5], [1.0, 2.0])
    heat.setData(np.array([0.0, 90.0, 180.0, 270.0]), np.array([0.25, 0.75]),
                 np.full((4, 2), 3.0))
    heat.rescaleDataRange(True)
    assert heat.dataRange().upper == 3.0


def test_color_map_bad_grid_raises(qapp):
    plot = QCustomPlot()
    area = polar_area(plot)
    with pytest.raises(ValueError):
        area.colorMap([0.0, 90.0], [0.25, 0.75], [1.0, 2.0, 3.0])
