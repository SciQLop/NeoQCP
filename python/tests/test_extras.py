"""Barbs, pies, broken axes, resetView, tight exports, interpolation and the crosshair."""
import pytest
from PySide6.QtCore import QPointF, QSize
from PySide6.QtGui import QColor, QGuiApplication

from NeoQCP import QCP, QCPColorMap, QCPExportOptions, QCPItemCrosshair, QCPRange, QCPVectorField, QCustomPlot


@pytest.fixture
def plot(qapp):
    plot = QCustomPlot()
    plot.resize(600, 400)
    return plot


def test_barbs(plot):
    field = plot.axisRect().barbs([0.0, 1.0], [0.0, 1.0], [10.0, 50.0], [0.0, 5.0], length=40, name="wind")
    assert field.shape() == QCPVectorField.Shape.Barb
    assert field.pivot() == QCPVectorField.Pivot.Tip
    assert field.name() == "wind"
    plot.replot()


def test_pie(plot):
    wedges = plot.polarArea().pie([1, 2, 1], names=["a", "b", "c"], explode=[0, 0.1, 0], shares=True,
                                  brushes=[QColor("red"), QColor("green"), QColor("blue")])
    assert [wedge.name() for wedge in wedges] == ["a", "b", "c"]
    assert [wedge.explode() for wedge in wedges] == [0, 0.1, 0]
    assert wedges[1].brush().color() == QColor("green")
    plot.replot()


def test_a_pie_refuses_none_as_a_brush(plot):
    with pytest.raises(TypeError):
        plot.polarArea().pie([1, 2], brushes=[QColor("red"), None])


def test_a_broken_axis(plot):
    left, right = plot.setBrokenX([QCPRange(0, 1), QCPRange(9, 10)])
    assert right.xAxis().range().lower == 9
    plot.replot()
    assert left.rect().right() < right.rect().left()


def test_reset_view_undoes_nothing_the_program_did(plot):
    plot.xAxis.setRange(2, 3)
    plot.resetView()
    assert plot.xAxis.range().lower == 2


def test_tight_picture(plot):
    plot.replot()
    options = QCPExportOptions(tight=4)
    assert options.tight() == 4
    assert QCPExportOptions().tight() is None
    tight = plot.toPixmap(options)
    assert tight.width() < 600 and tight.height() < 400


def test_clipboard(plot):
    plot.copyToClipboard(QCPExportOptions(size=QSize(200, 100)))
    assert QGuiApplication.clipboard().pixmap().size() == QSize(200, 100)


def test_interpolation(plot):
    map = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0])
    assert isinstance(map, QCPColorMap)
    map.setInterpolation(QCP.Interpolation.Cubic)
    assert map.interpolation() == QCP.Interpolation.Cubic and map.interpolate()


def test_crosshair(plot):
    rect = plot.axisRect()
    line = rect.line([0.0, 1.0, 2.0], [0.0, 10.0, 20.0])
    cross = rect.crosshair(plottable=line)
    assert isinstance(cross, QCPItemCrosshair) and cross.plottable() is line
    plot.replot()
    assert cross.at() is None
    cross.moveTo(QPointF(plot.xAxis.coordToPixel(0.9), plot.yAxis.coordToPixel(10)))
    assert cross.at() == pytest.approx((1, 10))
    assert cross.label() == "1, 10"
