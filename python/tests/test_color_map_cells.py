"""The cells of a colour map: add<QCPColorMap>() is addColorMap(), and its cells are set through data()
(QCPColorMapData), exactly as docs/colormaps.md shows it for C++."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
import math

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent

from NeoQCP import QCP, QCPColorGradient, QCPColorMap, QCPColorMapData, QCPColorMapped, QCPColorScale, QCPRange, QCustomPlot, MisuseWarning


def run_deferred_deletes():
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)


def the_documented_example(plot):
    """docs/snippets/colormaps.cpp, [colormaps_cells], line for line."""
    map = plot.addColorMap()
    map.data().setSize((200, 150))
    map.data().setRange((QCPRange(-4, 4), QCPRange(-3, 3)))
    for x_index in range(200):
        for y_index in range(150):
            x, y = map.data().cellToCoord(QCP.CellIndex(x_index, y_index))
            map.data().setCell(QCP.CellIndex(x_index, y_index), math.sin(2 * x) * math.cos(2 * y) * math.exp(-(x * x + y * y) / 8))
    plot.axisRect().colorScale().setLabel("amplitude")
    map.setGradient(QCPColorGradient.gpViridis)
    map.rescaleDataRange()
    plot.rescaleAxes()
    return map


def test_the_documented_example_runs_and_draws_its_cells(qapp):
    plot = QCustomPlot()
    map = the_documented_example(plot)
    assert isinstance(map, QCPColorMap) and isinstance(map, QCPColorMapped)
    data = map.data()
    assert isinstance(data, QCPColorMapData)
    assert (data.keySize(), data.valueSize()) == (200, 150)
    assert data.cell(QCP.CellIndex(100, 75)) == pytest.approx(math.sin(2 * data.cellToCoord(QCP.CellIndex(100, 75))[0]) * math.cos(2 * data.cellToCoord(QCP.CellIndex(100, 75))[1])
                                              * math.exp(-sum(c * c for c in data.cellToCoord(QCP.CellIndex(100, 75))) / 8))
    assert map.dataRange().lower < 0.0 < map.dataRange().upper
    image = plot.toPixmap(QCPExportOptions(size=QSize(300, 200))).toImage()
    assert len({image.pixelColor(x, 100).rgb() for x in range(40, 260, 3)}) > 10


def test_cells_are_placed_where_the_range_puts_them(qapp):
    data = QCustomPlot().addColorMap().data()
    data.setSize(QCP.GridSize(3, 2))
    data.setRange(QCP.Extent(QCPRange(0.0, 10.0), QCPRange(0.0, 1.0)))
    assert data.cellToCoord((0, 0)) == (0.0, 0.0)
    assert data.cellToCoord((1, 0)) == (5.0, 0.0)
    assert data.cellToCoord((2, 1)) == (10.0, 1.0)
    assert data.coordToCell((5.2, 0.1)) == (1, 0)
    data.setCell(QCP.CellIndex(1, 1), 7.0)
    assert data.cell(QCP.CellIndex(1, 1)) == 7.0
    assert data.cell((1, 1)) == 7.0                               # a plain tuple is a cell index
    assert data.cellToCoord((1, 1)) == data.cellToCoord(QCP.CellIndex(1, 1))
    assert data.data(QCP.Data(5.0, 1.0)) == 7.0
    data.recalculateDataBounds()
    assert (data.dataBounds().lower, data.dataBounds().upper) == (0.0, 7.0)


def test_the_data_setters_and_alpha_round_trip(qapp):
    data = QCustomPlot().addColorMap().data()
    data.setSize((2, 2))
    data.setKeyRange(QCPRange(1.0, 2.0))
    data.setValueRange(QCPRange(3.0, 4.0))
    assert (data.keyRange().lower, data.valueRange().upper) == (1.0, 4.0)
    data.setData(QCP.Data(1.0, 3.0), 5.0)
    assert data.cell((0, 0)) == 5.0
    data.fill(2.0)
    assert data.cell(QCP.CellIndex(1, 1)) == 2.0
    data.setAlpha(QCP.CellIndex(0, 0), 10)
    assert data.alpha((0, 0)) == 10
    data.clear()
    assert data.cell(QCP.CellIndex(1, 1)) == 0.0


def test_interpolate_and_tight_boundary_round_trip(qapp):
    map = QCustomPlot().addColorMap()
    assert map.interpolate() is False
    map.setInterpolate(True)
    map.setTightBoundary(True)
    assert (map.interpolate(), map.tightBoundary()) == (True, True)


def test_interpolation_changes_what_is_drawn(qapp):
    plot = QCustomPlot()
    plot.axisRect().xAxis().setRange(0.0, 2.0)
    plot.axisRect().yAxis().setRange(0.0, 2.0)
    map = plot.addColorMap()
    map.data().setSize((3, 3))
    map.data().setRange((0.0, 2.0, 0.0, 2.0))
    map.data().setCell((1, 1), 4.0)
    map.rescaleDataRange(True)
    map.setColorScale(None)
    sharp = plot.toPixmap(QCPExportOptions(size=QSize(60, 60))).toImage()
    map.setInterpolate(True)
    assert plot.toPixmap(QCPExportOptions(size=QSize(60, 60))).toImage() != sharp


def test_the_rect_creator_takes_both_axes_or_neither(qapp):
    plot = QCustomPlot()
    rect = plot.axisRect()
    assert isinstance(rect.addColorMap(rect.xAxis(), rect.yAxis()), QCPColorMap)
    with pytest.raises(ValueError, match="both axes"):
        rect.addColorMap(rect.xAxis())
    with pytest.raises(ValueError, match="both axes"):
        rect.addColorMap(valueAxis=rect.yAxis())


def test_arrays_replace_the_cells_and_back(qapp):
    plot = QCustomPlot()
    map = plot.addColorMap()
    data = map.data()
    data.setSize((3, 3))
    data.fill(1.0)
    map.setData(np.array([0.0, 1.0]), np.array([0.0, 1.0]), np.array([[1.0, 2.0], [3.0, 4.0]]))
    assert map.data() is data and data.isEmpty()
    map.rescaleDataRange()
    assert (map.dataRange().lower, map.dataRange().upper) == (1.0, 4.0)
    data.setSize((2, 2))
    data.setCell(QCP.CellIndex(1, 1), 9.0)
    map.rescaleDataRange()
    assert (map.dataRange().lower, map.dataRange().upper) == (0.0, 9.0)


def test_arrays_take_the_cell_edges(qapp):
    plot = QCustomPlot()
    colour_map = plot.axisRect().colorMap(np.array([0.0, 1.0, 10.0]), np.array([0.0, 2.0]),
                                          np.array([1.0, 2.0, 3.0, 4.0]), colorBar=False)
    plot.rescaleAxes()
    assert (plot.axisRect().xAxis().range().lower, plot.axisRect().xAxis().range().upper) == (0.0, 10.0)
    assert (plot.axisRect().yAxis().range().lower, plot.axisRect().yAxis().range().upper) == (0.0, 2.0)
    colour_map.setData(np.array([0.0, 1.0, 10.0]), np.array([0.0, 2.0]),
                       np.array([1.0, 2.0, 3.0, 4.0]))
    assert plot.toPixmap(QCPExportOptions(size=QSize(80, 80))) is not None


def test_a_single_centre_along_an_axis_is_accepted_with_a_warning(qapp):
    plot = QCustomPlot()
    colour_map = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], np.ones((2, 2)), colorBar=False)
    with pytest.warns(MisuseWarning, match="edge"):
        colour_map.setData([5.0], [0.0, 1.0], [1.0, 2.0])
    colour_map.rescaleDataRange(True)
    assert (colour_map.dataRange().lower, colour_map.dataRange().upper) == (1.0, 2.0)
    with pytest.warns(MisuseWarning, match="edge"):
        second = plot.axisRect().colorMap([5.0], [0.0, 1.0], [1.0, 2.0], colorBar=False)
    assert second is not None


def test_an_edit_shows_in_the_export_that_follows(qapp):
    plot = QCustomPlot()
    map = plot.addColorMap()
    map.data().setSize((3, 3))
    map.setDataRange(QCPRange(0.0, 1.0))
    plot.rescaleAxes()
    before = plot.toPixmap(QCPExportOptions(size=QSize(120, 120))).toImage()
    map.data().setCell(QCP.CellIndex(1, 1), 1.0)
    assert plot.toPixmap(QCPExportOptions(size=QSize(120, 120))).toImage() != before


def test_the_data_cannot_be_made_in_python(qapp):
    with pytest.raises(TypeError):
        QCPColorMapData(2, 2, QCPRange(0, 1), QCPRange(0, 1))


def test_the_data_goes_with_its_map(qapp):
    plot = QCustomPlot()
    map = plot.addColorMap()
    data = map.data()
    assert map.data() is data
    shiboken6.delete(plot)
    run_deferred_deletes()
    assert not shiboken6.isValid(map)
    assert not shiboken6.isValid(data)
    with pytest.raises(RuntimeError):
        data.keySize()

def test_an_ambiguous_array_shape_names_both_forms(qapp):
    plot = QCustomPlot()
    with pytest.raises(ValueError) as error:
        plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0], colorBar=False)
    assert "2-D" in str(error.value) and "columns" in str(error.value)
    with pytest.raises(ValueError) as error:
        plot.addColorMap().setData([0.0, 1.0], [0.0, 1.0], [1.0, 2.0])
    assert "2-D" in str(error.value) and "columns" in str(error.value)
    x_centres = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], np.array([[1.0], [2.0]]), colorBar=False)
    x_edges = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], np.array([[1.0, 2.0]]), colorBar=False)
    assert x_centres is not None and x_edges is not None
    assert plot.toPixmap(QCPExportOptions(size=QSize(80, 80))) is not None


def test_rows_that_drift_take_a_y_per_cell(qapp):
    x = np.arange(4.0)
    y = np.array([[0.0, 1.0], [1.0, 2.0], [2.0, 3.0], [3.0, 4.0]])
    z = np.arange(8.0).reshape(4, 2)

    def drawn(x, y, z):
        plot = QCustomPlot()
        plot.axisRect().colorMap(x, y, z, colorBar=False)
        plot.xAxis.setRange(-1, 5)
        plot.yAxis.setRange(-1, 5)
        return plot.toPixmap(QCPExportOptions(size=QSize(120, 120))).toImage()

    drifting = drawn(x, y, z)
    for rows, cells in ((y.ravel(), z.ravel()), (y.ravel(), z), (y, z.ravel()), (np.asfortranarray(y), z)):
        assert drawn(x, rows, cells) == drifting
    assert drawn(x, y[0], z) != drifting
    assert drawn(np.arange(5.0) - 0.5, y, z) == drifting          # the same columns, by their edges

    plot = QCustomPlot()
    with pytest.raises(ValueError, match="rows of each column"):
        plot.axisRect().colorMap(x, y.T, z, colorBar=False)
    with pytest.raises(ValueError, match="sorted"):
        plot.axisRect().colorMap(x[::-1], y, z, colorBar=False)
