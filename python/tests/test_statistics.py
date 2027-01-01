"""The statistics plots and the decorations of graph columns."""
import numpy as np
import pytest
from PySide6.QtCore import Qt
from PySide6.QtGui import QBrush, QColor, QPen

from NeoQCP import QCP, QCPGraph, QCustomPlot

SAMPLES = [1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0]


@pytest.fixture
def rect(qapp):
    return QCustomPlot().axisRect()


def test_boxplot_notch(rect):
    box = rect.boxplot([1.0], [SAMPLES], notch=True)
    assert box.notch(1.0) == pytest.approx(1.942775881310039)  # matplotlib's cihi - median
    assert rect.boxplot([1.0], [SAMPLES]).notch(1.0) == 0
    box.setNotches([1.0], [0.5])
    assert box.notch(1.0) == 0.5


def test_violin_marks(rect):
    violin = rect.violin([0.0], [SAMPLES], mean=True, extrema=True)
    assert violin.mean() and violin.extrema()
    violin = rect.violin([0.0], [SAMPLES])
    assert not violin.mean() and not violin.extrema()


def test_hexbin_reduce(rect):
    bins = rect.hexbin([1.0, 1.0, 5.0], [1.0, 1.0, 5.0], values=[1.0, 3.0, 4.0], reduce=QCP.Reduce.Maximum)
    assert bins.reduce() == QCP.Reduce.Maximum
    bins.setReduce(QCP.Reduce.Sum)
    assert bins.reduce() == QCP.Reduce.Sum


def test_stem(rect):
    stems = rect.stem([1.0, 2.0], [3.0, 1.0], baseline=2.0, pen=QPen(Qt.red), name="s")
    assert stems.lineStyle() == QCPGraph.LineStyle.lsImpulse
    assert (stems.baseline(), stems.name(), stems.dataCount()) == (2.0, "s", 2)
    with pytest.raises(ValueError):
        rect.stem([1.0], [1.0, 2.0])


def test_kde(rect):
    x, y = [1, 2, 2.5, 3, 4, 4.5, 6, 7], [10, 14, 11, 18, 17, 25, 22, 30]
    assert rect.kde(x, y).contourFill() == QCP.ContourFill.BetweenLevels
    assert rect.kde(x, y, filled=False, levels=[0.01], bandwidth=0.4, cells=32).contourFill() == 0


def test_component_fill_and_error_bars(rect):
    graph = rect.line([0.0, 1.0], np.array([[1.0, 0.0, 2.0], [2.0, 1.0, 3.0]]))
    assert graph.componentFill(0) is None and graph.componentErrorBars(0) is None
    graph.setComponentFill(0, target=-1.0, brush=QBrush(Qt.red))
    fill = graph.componentFill(0)
    assert (fill["owner"], fill["target"], fill["brush"].color()) == (0, -1.0, QColor(Qt.red))
    graph.setComponentErrorBars(0, 1, 2, capWidth=9.0)
    bars = graph.componentErrorBars(0)
    assert (bars["lower"], bars["upper"], bars["pen"], bars["capWidth"]) == (1, 2, None, 9.0)
    graph.setComponentErrorBars(0, 1, 2, pen=QPen(Qt.blue))
    assert graph.componentErrorBars(0)["pen"].color() == QColor(Qt.blue)
