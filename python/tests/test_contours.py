"""Contour shortcuts: levels in colorMap options and contours without the colour map."""

import numpy as np
import pytest
from PySide6.QtGui import QColor, QPen

from NeoQCP import QCP, QCPAxis, QCPColorGradient, QCPColorMap, QCPHistogram2D, QCPRange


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


def test_rect_contour_without_levels_draws_five(rect):
    assert rect.contour([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0]).autoContourLevelCount() == 5
    assert rect.contour([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0], levels=3).autoContourLevelCount() == 3


def test_rect_contour_takes_its_options_as_keywords(rect):
    top, right = rect.axis(QCPAxis.atTop), rect.axis(QCPAxis.atRight)
    cmap = rect.contour([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0], levels=[1, 2],
                        pen=QPen(QColor(200, 0, 0), 2), styles=[{"level": 1, "label": "one"}],
                        labelFormat={"format": "f", "precision": 1}, labels=True, name="lines",
                        keyAxis=top, valueAxis=right)
    assert list(cmap.contourLevels()) == [1.0, 2.0]
    assert cmap.contourPen() == QPen(QColor(200, 0, 0), 2)
    assert [style["label"] for style in cmap.contourStyles()] == ["one"]
    assert cmap.contourLabelFormat() == {"format": "f", "precision": 1}
    assert cmap.contourLabelEnabled() is True
    assert cmap.name() == "lines"
    assert cmap.keyAxis() is top
    assert cmap.valueAxis() is right


def test_color_map_takes_its_axes(rect):
    top, right = rect.axis(QCPAxis.atTop), rect.axis(QCPAxis.atRight)
    cmap = rect.colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0], keyAxis=top, valueAxis=right)
    assert cmap.keyAxis() is top
    assert cmap.valueAxis() is right


def contour_plots(rect):
    cmap = rect.colorMap([0.0, 1.0], [0.0, 1.0], [0.0, 1.0, 2.0, 3.0])
    hist = rect.histogram2D([0.0, 1.0], [0.0, 1.0], keyBins=2, valueBins=2)
    return (cmap, hist)


@pytest.mark.parametrize("index", [0, 1])
def test_contour_styles_round_trip(rect, index):
    plot = contour_plots(rect)[index]
    assert isinstance(plot, (QCPColorMap, QCPHistogram2D))
    pen = QPen(QColor("#ff0000"), 3)
    plot.setContourStyles([{"level": 0.5, "pen": pen, "label": "half"},
                           {"level": 1.5}])
    styles = plot.contourStyles()
    assert len(styles) == 2
    assert styles[0]["level"] == 0.5
    assert styles[0]["pen"].color() == QColor("#ff0000")
    assert styles[0]["pen"].width() == 3
    assert styles[0]["label"] == "half"
    assert styles[1]["level"] == 1.5
    assert styles[1]["pen"] is None
    assert styles[1]["label"] == ""


@pytest.mark.parametrize("index", [0, 1])
def test_contour_label_format_round_trips(rect, index):
    plot = contour_plots(rect)[index]
    plot.setContourLabelFormat({"format": "f", "precision": 1})
    assert plot.contourLabelFormat() == {"format": "f", "precision": 1}
    plot.setContourLabelFormat(format="e", precision=2)
    assert plot.contourLabelFormat() == {"format": "e", "precision": 2}
    plot.setContourLabelFormat("g", 3)
    assert plot.contourLabelFormat() == {"format": "g", "precision": 3}


def test_contourf_fills_between_round_levels(rect):
    cmap = rect.contourf([0.0, 1.0], [0.0, 1.0], [-1.3, 0.0, 1.0, 2.2])
    assert cmap.contourFill() == QCP.ContourFill.BetweenLevels
    assert list(cmap.contourFillLevels()) == [-1.5, -1.0, -0.5, 0.0, 0.5, 1.0, 1.5, 2.0, 2.5]
    assert cmap.dataRange() == QCPRange(-1.5, 2.5)
    assert cmap.colorScale() is not None


def test_contourf_takes_its_options_as_keywords(rect):
    cmap = rect.contourf([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0], levels=[1, 2, 3], fill=QCP.ContourFill.AndAbove,
                         gradient=QCPColorGradient.gpHot, colorBar=False, dataRange=QCPRange(0, 9),
                         pen=QPen(QColor(200, 0, 0), 2), labels=True, name="areas")
    assert list(cmap.contourFillLevels()) == [1.0, 2.0, 3.0]
    assert cmap.contourFill() == QCP.ContourFill.AndAbove
    assert cmap.dataRange() == QCPRange(0, 9)
    assert cmap.contourPen() == QPen(QColor(200, 0, 0), 2)
    assert cmap.contourLabelEnabled() is True
    assert cmap.colorScale() is None
    assert cmap.name() == "areas"


def test_contourf_needs_levels(rect):
    with pytest.raises(ValueError):
        rect.contourf([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0], [])
