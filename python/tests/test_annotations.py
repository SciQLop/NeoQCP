"""annotation(): each connector style of the twin is set from Python and read back, and an annotation
can be dropped without crashing gc."""

import gc

import pytest
from PySide6.QtGui import QBrush, QColor

import annotations
from NeoQCP import QCP, QCPConnector, QCPLineEnding, QCPTextStyle, QCustomPlot


@pytest.mark.parametrize("row, column, connector, name", annotations.DEMOS, ids=[d[3] for d in annotations.DEMOS])
def test_connector_style_is_set_and_read_back(qapp, row, column, connector, name):
    rect = QCustomPlot().axisRect()
    item = rect.annotation(QCP.Data(0.3, 0.2), QCP.Data(0.8, 0.6), "", connector=connector)
    assert item.connector() == connector


def test_annotation_keeps_its_text_and_head(qapp):
    rect = QCustomPlot().axisRect()
    item = rect.annotation(QCP.Data(0.3, 0.2), QCP.Data(0.8, 0.6), "text and\narrow", connector=QCPConnector.arc(0),
                           head=QCPLineEnding(QCPLineEnding.esLineArrow), shrink=5,
                           textStyle=QCPTextStyle(brush=QBrush(QColor(255, 255, 255))))
    assert item.text() == "text and\narrow"
    assert item.head().style() == QCPLineEnding.esLineArrow


def test_text_keeps_its_text(qapp):
    rect = QCustomPlot().axisRect()
    item = rect.text(QCP.AxisRatio(0.05, 0.05), "label")
    assert item.text() == "label"


def test_position_must_be_a_data_or_axis_ratio_point(qapp):
    rect = QCustomPlot().axisRect()
    with pytest.raises(TypeError, match="QCP.Data"):
        rect.text((0.05, 0.05), "label")


def test_dropped_annotation_frees_without_crashing_gc(qapp):
    """An annotation's wrapper must not keep its rect in a cycle: gc crashed when it was dropped."""
    rect = QCustomPlot().axisRect()
    item = rect.annotation(QCP.Data(0.3, 0.2), QCP.Data(0.8, 0.6), "x", connector=QCPConnector.arc(0))
    del item, rect
    gc.collect()
