"""Remaining plottables and items (coverage rows 1, 2, 7, 11, 12, 19): the plot-level item creators, a
statistical box from explicit quartiles, the 2-D histogram, the polar area and its graphs, and the text
element of a layout."""

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, QPointF, QRectF, Qt
from PySide6.QtGui import QColor, QPen

from NeoQCP import (QCP, QCPColorMap, QCPColorScale, QCPHistogram2D, QCPItemBracket, QCPItemCurve,
                    QCPItemLine, QCPItemPixmap, QCPItemPosition, QCPItemRect, QCPItemRichText, QCPItemRSpan,
                    QCPItemText, QCPItemZoomIndicator, QCPLayoutGrid, QCPPolarArea, QCPPolarGraph,
                    QCPRange, QCPStatisticalBox, QCPTextElement, QCustomPlot)
from NeoQCP import MisuseWarning

RED = QColor(200, 0, 0)
BLUE = QColor(0, 0, 200)


def test_add_line_returns_a_line_item_with_settable_ends(qapp):
    line = QCustomPlot().addLine()
    assert isinstance(line, QCPItemLine)
    line.start.set(QCP.Data(1.0, 2.0))
    assert line.start.coords() == QPointF(1.0, 2.0)


def test_add_rect_returns_a_rect_item_with_settable_corner(qapp):
    rect = QCustomPlot().addRect()
    assert isinstance(rect, QCPItemRect)
    rect.topLeft.set(QCP.Data(0.0, 1.0))
    assert rect.topLeft.coords() == QPointF(0.0, 1.0)


def test_add_text_returns_a_text_item_that_holds_its_text(qapp):
    text = QCustomPlot().addText()
    assert isinstance(text, QCPItemText)
    text.setText("ax1")
    assert text.text() == "ax1"


def test_add_curve_takes_a_pen(qapp):
    curve = QCustomPlot().addCurve()
    assert isinstance(curve, QCPItemCurve)
    curve.setPen(QPen(RED))
    assert curve.pen().color() == RED


def test_add_bracket_takes_a_length(qapp):
    bracket = QCustomPlot().addBracket()
    assert isinstance(bracket, QCPItemBracket)
    bracket.setLength(33.0)
    assert bracket.length().px == 33.0


def test_add_rich_text_holds_its_text(qapp):
    rich = QCustomPlot().addRichText()
    assert isinstance(rich, QCPItemRichText)
    rich.setText("<b>bold</b>")
    assert rich.text() == "<b>bold</b>"


def test_add_rspan_takes_a_value_range(qapp):
    span = QCustomPlot().addRSpan()
    assert isinstance(span, QCPItemRSpan)
    span.setValueRange(QCPRange(2.0, 6.0))
    assert (span.valueRange().lower, span.valueRange().upper) == (2.0, 6.0)


def test_add_pixmap_takes_the_scaled_flag(qapp):
    pixmap = QCustomPlot().addPixmap()
    assert isinstance(pixmap, QCPItemPixmap)
    assert pixmap.scaled() is False
    pixmap.setScaled(True)
    assert pixmap.scaled() is True


def test_add_zoom_indicator_takes_a_pen(qapp):
    indicator = QCustomPlot().addZoomIndicator()
    assert isinstance(indicator, QCPItemZoomIndicator)
    indicator.setPen(QPen(RED))
    assert indicator.pen().color() == RED


def zoom_indicator_of_an_inset(plot):
    rect = plot.axisRect()
    return rect, rect.zoomIndicator(rect.addInset(QCP.AxisRatio(0.5, 0.03), QCP.AxisRatio(0.97, 0.5)), pen=QPen(RED))


def test_zoom_indicator_returns_the_item_the_plot_owns(qapp):
    plot = QCustomPlot()
    _, item = zoom_indicator_of_an_inset(plot)
    assert isinstance(item, QCPItemZoomIndicator)
    assert item.pen().color() == RED
    item.setPen(QPen(BLUE))
    assert item.pen().color() == BLUE
    count = plot.itemCount()
    plot.removeItem(item)
    assert plot.itemCount() == count - 1


def test_remove_item_by_object_invalidates_the_old_wrapper(qapp):
    plot = QCustomPlot()
    text = plot.axisRect().text(QCP.Data(0.3, 0.2), "t")
    plot.removeItem(text)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    assert plot.itemCount() == 0
    assert not shiboken6.isValid(text)
    with pytest.raises(RuntimeError):
        text.text()


def test_remove_item_takes_items_only(qapp):
    with pytest.raises(TypeError):
        QCustomPlot().removeItem(QCustomPlot().axisRect())


def test_remove_item_of_another_plot_warns_and_removes_nothing(qapp):
    plot, other = QCustomPlot(), QCustomPlot()
    foreign = other.axisRect().text(QCP.Data(0.3, 0.2), "t")
    with pytest.warns(MisuseWarning):
        plot.removeItem(foreign)
    assert other.itemCount() == 1


def test_zoom_indicator_of_a_rect_that_is_not_an_inset_warns_and_adds_nothing(qapp):
    plot = QCustomPlot()
    other = plot.createAxisRect()
    count = plot.itemCount()
    with pytest.warns(MisuseWarning):
        assert plot.axisRect().zoomIndicator(other) is None
    assert plot.itemCount() == count


def test_statistical_box_takes_explicit_quartiles(qapp):
    box = QCustomPlot().axisRect().statisticalBox()
    assert isinstance(box, QCPStatisticalBox)
    box.addData(1.0, 0.0, 1.0, 2.0, 3.0, 4.0)
    box.addData(2.0, 0.0, 1.0, 2.0, 3.0, 4.0, np.array([5.0, -1.0]))
    assert box.dataCount() == 2


def test_histogram2d_bins_points_and_takes_a_data_range(qapp):
    rect = QCustomPlot().axisRect()
    x = np.linspace(0.0, 1.0, 100)
    hist = rect.histogram2D(x, x * 2.0, keyBins=10, valueBins=5)
    assert isinstance(hist, QCPHistogram2D)
    assert (hist.keyBins(), hist.valueBins()) == (10, 5)
    hist.setDataRange(QCPRange(0.0, 7.0))
    assert hist.dataRange().upper == 7.0


def test_polar_area_takes_its_axes_and_a_polar_graph(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    area = QCPPolarArea(plot)
    layout.addElement(0, 0, area)
    area.angularAxis().setRange(0.0, 360.0)
    area.angularAxis().setAngle(0.0)
    area.angularAxis().setRangeReversed(True)
    assert area.angularAxis().range().upper == 360.0
    assert area.angularAxis().rangeReversed() is True
    graph = area.polarGraph(np.array([0.0, 90.0, 180.0]), np.array([1.0, 2.0, 3.0]))
    assert isinstance(graph, QCPPolarGraph)
    assert graph.dataCount() == 3


def test_text_element_is_a_layout_row_with_its_text(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    title = QCPTextElement(plot, "GridSpec")
    layout.insertRow(0)
    assert layout.addElement(0, 0, title) is title
    assert title.text() == "GridSpec"
    assert isinstance(layout, QCPLayoutGrid)


def test_statistical_box_takes_a_pen_and_a_brush(qapp):
    box = QCustomPlot().axisRect().statisticalBox()
    box.setBrush(QColor(31, 119, 180, 70))
    box.setPen(QPen(RED))
    assert box.brush().color() == QColor(31, 119, 180, 70)
    assert box.pen().color() == RED


def test_polar_graph_takes_a_pen_and_a_brush(qapp):
    plot = QCustomPlot()
    graph = polar_area_of(plot).polarGraph([0.0, 90.0], [1.0, 2.0])
    graph.setBrush(RED)
    graph.setPen(Qt.NoPen)
    assert graph.brush().color() == RED
    assert graph.pen().style() == Qt.NoPen


def test_item_position_takes_an_axis_rect_and_a_placement(qapp):
    plot = QCustomPlot()
    line = plot.addLine()
    line.start.setAxisRect(plot.axisRect())
    line.start.setType(QCPItemPosition.PositionType.ptAxisRectAbsolute)
    line.start.set(QCP.Data(3.0, 4.0))
    assert line.start.coords() == QPointF(3.0, 4.0)


def polar_area_of(plot):
    plot.plotLayout().clear()
    area = QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    return area


def histogram_of(x, y, **bins):
    return QCustomPlot().axisRect().histogram2D(x, y, **bins)


def polar_graph_of(x, y):
    plot = QCustomPlot()
    graph = polar_area_of(plot).polarGraph(x, y)
    graph.plot_for_the_test = plot  # the Python-made polar area does not keep its plot alive
    return graph


def box_outliers(outliers):
    box = QCustomPlot().axisRect().statisticalBox()
    box.addData(1.0, 0.0, 1.0, 2.0, 3.0, 4.0, outliers)
    return box


PAIR_CREATORS = [histogram_of, polar_graph_of]


@pytest.mark.parametrize("make", PAIR_CREATORS)
def test_unequal_lengths_are_a_value_error(qapp, make):
    with pytest.raises(ValueError, match="equal length"):
        make([0.0, 1.0], [0.0])


@pytest.mark.parametrize("make", PAIR_CREATORS)
@pytest.mark.parametrize("bad", [b"abc", "ab", ["a", "b"], np.array([True, False]), np.array([1 + 1j, 2j])])
def test_non_numeric_arrays_are_a_type_error_whichever_argument_is_bad(qapp, make, bad):
    good = [0.0, 1.0]
    with pytest.raises(TypeError):
        make(bad, good)
    with pytest.raises(TypeError):
        make(good, bad)


@pytest.mark.parametrize("make", PAIR_CREATORS)
def test_a_matrix_is_a_value_error(qapp, make):
    with pytest.raises(ValueError, match="1-dimensional"):
        make(np.ones((2, 2)), np.ones((2, 2)))


def test_empty_arrays_make_an_empty_histogram_and_polar_graph(qapp):
    assert isinstance(histogram_of([], []), QCPHistogram2D)
    assert polar_graph_of([], []).dataCount() == 0


def test_polar_graph_refuses_a_non_finite_angle(qapp):
    plot = QCustomPlot()
    with pytest.warns(MisuseWarning, match="finite"):
        polar_area_of(plot).polarGraph([0.0, np.nan], [1.0, 2.0])


def test_polar_graph_with_non_finite_values_draws_quietly(qapp, recwarn):
    plot = QCustomPlot()
    graph = polar_area_of(plot).polarGraph([0.0, 45.0, 90.0, 135.0], [1.0, np.inf, np.nan, 4.0])
    assert graph.dataCount() == 4
    plot.resize(200, 200)
    plot.replot()
    assert [w for w in recwarn if issubclass(w.category, MisuseWarning)] == []


def test_histogram_with_non_finite_points_draws_quietly(qapp, recwarn):
    plot = QCustomPlot()
    plot.axisRect().histogram2D([0.0, np.nan, 1.0, np.inf], [0.0, 1.0, np.inf, 0.5])
    plot.resize(200, 200)
    plot.replot()
    assert [w for w in recwarn if issubclass(w.category, MisuseWarning)] == []


@pytest.mark.parametrize("bad, error", [(b"abc", TypeError), (["a"], TypeError), (np.array([True]), TypeError),
                                        (np.ones((2, 2)), ValueError)])
def test_box_outliers_refuse_what_is_not_a_list_of_numbers(qapp, bad, error):
    with pytest.raises(error):
        box_outliers(bad)


def test_box_outliers_may_be_empty_or_non_finite(qapp):
    assert box_outliers([]).dataCount() == 1
    assert box_outliers(np.array([np.nan, 5.0])).dataCount() == 1


@pytest.mark.parametrize("keyBins, valueBins", [(0, 4), (4, 0), (-3, 4)])
def test_histogram_without_a_bin_is_a_misuse_warning_and_keeps_the_default_bins(qapp, keyBins, valueBins):
    with pytest.warns(MisuseWarning, match="at least one bin"):
        hist = histogram_of([0.0, 1.0], [0.0, 1.0], keyBins=keyBins, valueBins=valueBins)
    assert (hist.keyBins(), hist.valueBins()) == (100, 100)


def test_plot_polar_area_takes_the_cell_it_names(qapp):
    plot = QCustomPlot()
    area = plot.polarArea()  # in the place of the unused axis rect
    assert isinstance(area, QCPPolarArea)
    assert plot.plotLayout().element(0, 0) is area
    assert plot.polarArea() is area
    area.angularAxis().setRange(0.0, 360.0)
    assert area.polarGraph([0.0, 90.0], [1.0, 2.0]).dataCount() == 2


def test_plot_polar_area_in_a_used_cell_is_a_misuse_and_none(qapp):
    plot = QCustomPlot()
    plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    with pytest.warns(MisuseWarning, match="in use"):
        assert plot.polarArea() is None


def test_plot_color_scale_takes_the_cell_it_names_and_a_map_joins_it(qapp):
    plot = QCustomPlot()
    scale = plot.colorScale(0, 1)
    assert isinstance(scale, QCPColorScale)
    assert plot.plotLayout().element(0, 1) is scale
    colour_map = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0], colorBar=False)
    colour_map.setColorScale(scale)
    assert colour_map.namedColorScale() is scale


def test_a_colour_map_without_a_bar_has_no_colour_scale_and_takes_contour_levels(qapp):
    colour_map = QCustomPlot().axisRect().colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0],
                                                     colorBar=False, dataRange=QCPRange(0.0, 5.0), name="z")
    assert isinstance(colour_map, QCPColorMap)
    assert colour_map.namedColorScale() is None
    assert colour_map.dataRange().upper == 5.0
    colour_map.setContourLevels([1.5, 2.5])
    assert list(colour_map.contourLevels()) == [1.5, 2.5]


def test_a_colour_map_refuses_a_grid_that_does_not_match_its_axes(qapp):
    with pytest.raises(ValueError):
        QCustomPlot().axisRect().colorMap([0.0, 1.0, 2.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0, 5.0], colorBar=False)


@pytest.mark.parametrize("quartiles", [(float("nan"),) * 3, (float("inf"),) * 3, (1.0, float("nan"), 3.0)])
def test_a_box_with_non_finite_quartiles_is_stored_quietly(qapp, recwarn, quartiles):
    plot = QCustomPlot()
    box = plot.axisRect().statisticalBox()
    box.addData(1.0, 0.0, *quartiles, 4.0)
    plot.resize(300, 200)
    plot.replot()
    assert box.dataCount() == 1
    assert len(recwarn) == 0
