"""The classic colour map (QCPColorMap): a regular grid of cells, the only map with setInterpolate. It is made by
QCPAxisRect.classicColorMap(), the Python form of add<QCPColorMap>(), and takes numpy arrays like colorMap()."""

import numpy as np
import pytest

from NeoQCP import QCPColorMap, QCPColorMapped, QCPColorScale, QCPRange, QCustomPlot

X = np.array([0.0, 1.0, 2.0])
Y = np.array([0.0, 1.0, 2.0])
Z = np.array([[0.0, 1.0, 0.0], [1.0, 4.0, 1.0], [0.0, 1.0, 0.0]])


def a_plot_with_the_map(**keywords):
    plot = QCustomPlot()
    plot.axisRect().xAxis().setRange(0.0, 2.0)
    plot.axisRect().yAxis().setRange(0.0, 2.0)
    return plot, plot.axisRect().classicColorMap(X, Y, Z, **keywords)


def test_the_classic_map_is_a_colour_map_with_the_data_range_of_its_cells(qapp):
    plot, colour_map = a_plot_with_the_map(name="classic")
    assert isinstance(colour_map, QCPColorMap)
    assert isinstance(colour_map, QCPColorMapped)
    assert colour_map.name() == "classic"
    assert isinstance(colour_map.namedColorScale(), QCPColorScale)
    assert (colour_map.dataRange().lower, colour_map.dataRange().upper) == (0.0, 4.0)


def test_a_map_without_a_bar_or_with_a_given_range_follows_the_keywords(qapp):
    _, colour_map = a_plot_with_the_map(colorBar=False, dataRange=QCPRange(-1.0, 9.0))
    assert colour_map.namedColorScale() is None
    assert colour_map.dataRange().upper == 9.0


def test_interpolate_and_tight_boundary_round_trip(qapp):
    _, colour_map = a_plot_with_the_map()
    assert colour_map.interpolate() is True
    colour_map.setInterpolate(False)
    colour_map.setTightBoundary(True)
    assert (colour_map.interpolate(), colour_map.tightBoundary()) == (False, True)


def test_the_interpolate_keyword_starts_the_map_that_way(qapp):
    _, colour_map = a_plot_with_the_map(interpolate=False)
    assert colour_map.interpolate() is False


def test_interpolation_changes_what_is_drawn(qapp):
    plot, colour_map = a_plot_with_the_map(colorBar=False)
    smooth = plot.toPixmap(60, 60).toImage()
    colour_map.setInterpolate(False)
    blocky = plot.toPixmap(60, 60).toImage()
    assert smooth != blocky


def test_set_data_replaces_the_cells(qapp):
    _, colour_map = a_plot_with_the_map()
    colour_map.setData(X, Y, Z * 2.0)
    colour_map.rescaleDataRange(True)
    assert colour_map.dataRange().upper == 8.0


@pytest.mark.parametrize("x, y, z, error", [
    ([0.0, 1.0, 2.0], [0.0, 1.0], [1.0, 2.0, 3.0], ValueError),
    ([0.0], [0.0, 1.0], [1.0, 2.0], ValueError),
    ([], [], [], ValueError),
    (b"abc", [0.0, 1.0], [1.0] * 6, TypeError),
])
def test_a_grid_that_is_no_regular_grid_of_cells_is_refused(qapp, x, y, z, error):
    with pytest.raises(error):
        QCustomPlot().axisRect().classicColorMap(x, y, z)

