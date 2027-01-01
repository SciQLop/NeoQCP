"""Where the legend goes, what its rows do, and the legend of one axis rect."""
import pytest
from PySide6.QtCore import Qt
from PySide6.QtTest import QTest

from NeoQCP import QCPLegend, QCustomPlot


@pytest.fixture
def plot(qapp):
    plot = QCustomPlot()
    plot.resize(600, 400)
    plot.legend().setVisible(True)
    return plot


def test_best_placement_leaves_the_line_free(plot):
    plot.axisRect().line([0.0, 1.0], [0.0, 1.0], name="line")
    plot.rescaleAxes()
    plot.legend().setPlacement(QCPLegend.Placement.Best)
    plot.replot()
    assert plot.legend().placement() == QCPLegend.Placement.Best
    assert plot.legend().outerRect().center().x() < plot.axisRect().rect().center().x()


def test_a_click_hides_the_line(plot):
    line = plot.axisRect().line([0.0, 1.0], [0.0, 1.0], name="line")
    plot.legend().setTogglesPlottables(True)
    plot.legend().setDraggable(True)
    plot.show()
    plot.replot()
    QTest.mouseClick(plot, Qt.LeftButton, Qt.NoModifier, plot.legend().item(0).outerRect().center())
    assert not line.visible()


def test_a_rect_has_its_own_legend(plot):
    rect = plot.axisRect()
    line = rect.line([0.0, 1.0], [0.0, 1.0], name="line")
    assert rect.legend() is None
    own = rect.addLegend()
    assert isinstance(own, QCPLegend) and own is rect.legend()
    assert own.hasItemWithPlottable(line) and plot.legend().itemCount() == 0
