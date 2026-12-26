"""Stacked areas: one area per column, through the shortcut and the plottable."""

import numpy as np
import pytest
from PySide6.QtGui import QColor, QPen

import NeoQCP


@pytest.fixture
def rect(qapp):
    plot = NeoQCP.QCustomPlot()
    return plot.axisRect()


def test_stack_makes_one_area_per_column(rect):
    keys = np.array([0.0, 1.0, 2.0])
    columns = np.array([[1.0, 2.0], [2.0, 1.0], [1.0, 3.0]])  # one row per key
    plot = rect.stack(keys, columns, names=["H", "He"])
    assert isinstance(plot, NeoQCP.QCPStackedAreas)
    assert plot.columnCount() == 2
    assert plot.rowCount() == 3
    assert plot.names() == ["H", "He"]
    assert plot.valueAt(0, 1) == 2.0
    assert plot.valueAt(2, 1) == 3.0
    assert plot.baseline() == NeoQCP.QCPStackedAreas.Baseline.Zero


def test_stack_takes_a_column_list_and_baseline(rect):
    plot = rect.stack([0.0, 1.0], [[1.0, 2.0], [2.0, 3.0]],
                      baseline=NeoQCP.QCPStackedAreas.Baseline.Centered)
    assert plot.baseline() == NeoQCP.QCPStackedAreas.Baseline.Centered
    assert plot.rowCount() == 2


def test_plottable_data_calls_replace_and_add_rows(rect):
    plot = NeoQCP.QCPStackedAreas()
    plot.setData([0.0, 1.0], [[1.0, 2.0], [2.0, 3.0]])
    assert plot.dataCount() == 2
    plot.addData([2.0], [[3.0], [4.0]])
    assert plot.dataCount() == 3
    plot.removeDataBefore(1.0)
    assert plot.dataCount() == 2


def test_legend_has_one_row_per_column(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().stack([0.0, 1.0], [[1.0, 2.0], [2.0, 3.0]], names=["a", "b"])
    legend = plot.legend()
    rows = [legend.item(i) for i in range(legend.itemCount())
            if isinstance(legend.item(i), NeoQCP.QCPStackedAreasLegendItem)]
    assert len(rows) == 2
    assert rows[0].stackedAreas() is not None


def test_stack_fixes_columns_and_pen(rect, qapp):
    plot = rect.stack([0.0], [[1.0]])
    plot.setData([0.0, 1.0], [[1.0, 2.0], [3.0, 4.0]])
    assert plot.columnCount() == 2
    assert plot.rowCount() == 2
    plot.setPen(QPen(QColor("red")))
    qapp.processEvents()


def test_feed_replaces_rows(rect, qapp):
    plot = rect.stack([0.0], [[1.0], [2.0]])
    feed = plot.feed()
    feed.setData([0.0, 1.0], [[4.0, 5.0], [6.0, 7.0]])
    for _ in range(20):
        qapp.processEvents()
    assert plot.rowCount() == 2
    assert plot.valueAt(1, 1) == 7.0


def test_one_string_is_not_a_list_of_names(rect):
    with pytest.raises(TypeError):
        rect.stack([0.0, 1.0], [[1.0, 2.0], [2.0, 3.0]], names="AB")
