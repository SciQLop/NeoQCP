"""The small value types a draw needs: PixelLength, the text style keywords, graph data,
data ranges and selections, the key window, the data box and the transform."""

import math

import numpy as np
import pytest
from PySide6.QtCore import QMarginsF, QPointF, QRectF, Qt
from PySide6.QtGui import QBrush, QColor, QFont, QPen

import NeoQCP
from NeoQCP import (QCP, QCPDataBox, QCPDataRange, QCPDataSelection, QCPGraphData, QCPKeyWindow,
                    QCPPolarArea, QCPRange, QCPScale, QCPTextStyle, QCPTransform, QCustomPlot)


def test_pixel_length_constructs_from_a_number():
    length = QCP.PixelLength(5)
    assert length.px == 5.0
    assert not hasattr(length, "value")
    assert length == QCP.PixelLength(5)
    assert length != QCP.PixelLength(6)
    assert QCP.PixelLength().px == 0.0
    assert float(length) == 5.0
    assert repr(length) == "QCP.PixelLength(5)"


def test_value_types_construct_and_compare(qapp):
    degrees = QCP.Degrees(45)
    assert degrees.degrees == 45.0
    assert degrees == QCP.Degrees(45)
    assert degrees != QCP.Degrees(90)
    assert QCP.Degrees().degrees == 0.0
    assert float(degrees) == 45.0
    assert repr(degrees) == "QCP.Degrees(45)"
    with pytest.raises(TypeError):
        QCP.Degrees("45")

    viewport = QCP.ViewportRatio(0.25, 0.75)
    assert (viewport.x, viewport.y) == (0.25, 0.75)
    assert viewport == QCP.ViewportRatio(0.25, 0.75)
    assert repr(viewport) == "QCP.ViewportRatio(0.25, 0.75)"
    ratio_offset = QCP.RatioOffset(QCP.AxisRatio(0.5, 0.5), QCP.PixelOffset(10, -4))
    assert ratio_offset.at == QCP.AxisRatio(0.5, 0.5)
    assert ratio_offset.offset == QCP.PixelOffset(10, -4)
    assert ratio_offset == QCP.RatioOffset(QCP.AxisRatio(0.5, 0.5), QCP.PixelOffset(10, -4))

    ratio = QCP.RatioLength(0.25)
    assert ratio.ratio == 0.25
    assert ratio == QCP.RatioLength(0.25)
    assert ratio != QCP.RatioLength(0.5)

    cell = QCP.CellIndex(1, 2)
    assert (cell.key, cell.value) == (1, 2)
    assert cell == QCP.CellIndex(1, 2)
    assert cell != QCP.CellIndex(2, 1)
    with pytest.raises(OverflowError):
        QCustomPlot().addColorMap().data().cellToCoord((2**40, 0))
    assert (QCP.CellIndex().key, QCP.CellIndex().value) == (0, 0)

    grid = QCP.GridSize(3, 4)
    assert (grid.key, grid.value) == (3, 4)
    assert grid == QCP.GridSize(3, 4)
    assert grid != QCP.GridSize(4, 3)

    extent = QCP.Extent(QCPRange(0, 1), QCPRange(2, 3))
    assert extent.key == QCPRange(0, 1)
    assert extent.value == QCPRange(2, 3)
    assert extent == QCP.Extent(QCPRange(0, 1), QCPRange(2, 3))
    assert extent != QCP.Extent(QCPRange(0, 2), QCPRange(2, 3))

    number_format = QCP.NumberFormat()
    assert number_format.format == "g"
    assert number_format.beautiful is True
    assert number_format.multiplyCross is False
    assert QCP.NumberFormat("g") == number_format
    assert QCP.NumberFormat(format="f", beautiful=False, multiplyCross=True) != number_format
    for name, value in (("format", "f"), ("beautiful", False), ("multiplyCross", True)):
        with pytest.raises(AttributeError):
            setattr(number_format, name, value)


def test_single_number_types_accept_numbers_and_refuse_wrong_types(qapp):
    plot = QCustomPlot()
    line = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    line.setPenWidth(3)
    line.setPenWidth(QCP.PixelLength(3))
    with pytest.raises(TypeError):
        line.setPenWidth("3")

    axis_rect = plot.axisRect()
    axis_rect.setColorScaleGap(4)
    assert axis_rect.colorScaleGap().px == 4.0
    axis_rect.setColorScaleGap(QCP.PixelLength(4))
    assert axis_rect.colorScaleGap() == QCP.PixelLength(4)
    with pytest.raises(TypeError):
        axis_rect.setColorScaleGap(object())


def test_text_style_keywords_and_defaults():
    font = QFont("serif", 14)
    color = QColor(10, 20, 30)
    pen = QPen(QColor(1, 2, 3), 2)
    brush = QBrush(QColor(4, 5, 6))
    alignment = Qt.AlignRight | Qt.AlignBottom
    padding = QMarginsF(1.0, 2.0, 3.0, 4.0)
    style = QCPTextStyle(font=font, color=color, pen=pen, brush=brush, alignment=alignment,
                         textFlags=int(Qt.AlignHCenter), rotation=45.0, padding=padding,
                         mathText=True)
    assert style.font == font
    assert style.color == color
    assert style.pen == pen
    assert style.brush == brush
    assert style.alignment == alignment
    assert style.textFlags == int(Qt.AlignHCenter)
    assert style.rotation == QCP.Degrees(45)
    assert style.padding == padding
    assert style.mathText is True
    assert style == QCPTextStyle(font=font, color=color, pen=pen, brush=brush, alignment=alignment,
                                 textFlags=int(Qt.AlignHCenter), rotation=45.0,
                                 padding=padding, mathText=True)
    assert style != QCPTextStyle()

    plain = QCPTextStyle()
    assert plain.font == QFont()
    assert plain.color == QColor()
    assert plain.pen.style() == Qt.NoPen
    assert plain.brush.style() == Qt.NoBrush
    assert plain.alignment == (Qt.AlignLeft | Qt.AlignTop)
    assert plain.textFlags == int(Qt.AlignLeft)
    assert plain.rotation == QCP.Degrees(0)
    assert plain.padding == QMarginsF()
    assert plain.mathText is None
    assert plain == QCPTextStyle()


def test_text_style_fields_write_as_attributes():
    style = QCPTextStyle()
    font = QFont("monospace", 9)
    color = QColor(30, 40, 50)
    pen = QPen(Qt.DashLine)
    brush = QBrush(QColor(60, 70, 80))
    style.font = font
    style.color = color
    style.pen = pen
    style.brush = brush
    style.alignment = Qt.AlignLeft | Qt.AlignVCenter
    style.textFlags = int(Qt.AlignRight)
    style.rotation = QCP.Degrees(12.5)
    style.padding = QMarginsF(5.0, 6.0, 7.0, 8.0)
    style.mathText = True
    assert style.mathText is True
    style.mathText = None
    assert style.mathText is None
    style.mathText = False
    assert style.font == font
    assert style.color == color
    assert style.pen == pen
    assert style.brush == brush
    assert style.alignment == (Qt.AlignLeft | Qt.AlignVCenter)
    assert style.textFlags == int(Qt.AlignRight)
    assert style.rotation == QCP.Degrees(12.5)
    assert style.padding == QMarginsF(5.0, 6.0, 7.0, 8.0)
    assert style.mathText is False


def test_graph_data_holds_key_and_value():
    point = QCPGraphData(1.5, -2.5)
    assert point.key == 1.5
    assert point.value == -2.5
    empty = QCPGraphData()
    assert (empty.key, empty.value) == (0.0, 0.0)
    point.key = 7.0
    point.value = 8.0
    assert (point.key, point.value) == (7.0, 8.0)


def test_data_range_methods_and_equality():
    data_range = QCPDataRange(2, 5)
    assert (data_range.begin(), data_range.end(), data_range.size(), data_range.length()) == (2, 5, 3, 3)
    assert data_range.isValid() and not data_range.isEmpty()
    assert data_range == QCPDataRange(2, 5)
    assert data_range != QCPDataRange(2, 4)
    data_range.setBegin(1)
    data_range.setEnd(4)
    assert (data_range.begin(), data_range.end()) == (1, 4)
    assert QCPDataRange(3, 3).isEmpty()
    assert QCPDataRange(1, 4).contains(QCPDataRange(2, 3))
    assert QCPDataRange(1, 4).intersection(QCPDataRange(3, 6)) == QCPDataRange(3, 4)


def test_data_selection_holds_ranges_and_contains_points():
    empty = QCPDataSelection()
    assert empty.isEmpty()
    assert (empty.dataRangeCount(), empty.dataPointCount()) == (0, 0)
    selection = QCPDataSelection(QCPDataRange(2, 5))
    assert selection == QCPDataSelection(QCPDataRange(2, 5))
    assert selection != empty
    assert selection.contains(2)
    assert selection.contains(4)
    assert not selection.contains(5)
    assert selection.contains(QCPDataSelection(QCPDataRange(2, 4)))
    selection.addDataRange(QCPDataRange(5, 7))
    assert selection.dataRangeCount() == 1
    assert selection.dataPointCount() == 5
    assert selection.dataRange(0) == QCPDataRange(2, 7)
    selection.addDataRange(QCPDataRange(9, 10))
    assert selection.dataRangeCount() == 2
    assert selection.dataRange(1) == QCPDataRange(9, 10)
    selection.clear()
    assert selection.isEmpty()


def test_graph_selection_roundtrips_through_set_selection(qapp):
    graph = QCustomPlot().axisRect().line([0.0, 1.0, 2.0, 3.0], [0.0, 1.0, 0.0, 1.0])
    graph.setSelection(QCPDataSelection(QCPDataRange(1, 3)))
    selection = graph.selection()
    assert isinstance(selection, QCPDataSelection)
    assert selection.dataRangeCount() == 1
    assert selection.dataPointCount() == 2
    assert selection.contains(1)
    assert selection.contains(2)
    assert not selection.contains(0)
    assert not selection.contains(3)


def test_graph_component_selection_members(qapp):
    graph = QCustomPlot().axisRect().line([0.0, 1.0, 2.0, 3.0], [0.0, 1.0, 0.0, 1.0])
    graph.setSelection(QCPDataSelection(QCPDataRange(1, 3)))
    assert graph.componentSelection(0) == QCPDataSelection(QCPDataRange(1, 3))
    graph.setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 1)))
    assert graph.componentSelection(0) == QCPDataSelection(QCPDataRange(0, 1))
    with pytest.raises(TypeError, match="selectComponentRows is protected: call it from a QCPGraph subclass"):
        graph.selectComponentRows([QCPDataSelection(QCPDataRange(1, 2))], False)
    assert graph.componentSelection(0) == QCPDataSelection(QCPDataRange(0, 1))


def test_key_window_fields_roundtrip():
    window = QCPKeyWindow()
    assert (window.keys.lower, window.keys.upper) == (0.0, 0.0)
    assert window.pixelsPerKey == 0.0
    assert window.pixelsPerScale == 0.0
    window.keys = QCPRange(1.0, 9.0)
    window.pixelsPerKey = 2.5
    window.scale = QCPScale.log(10.0)
    window.pixelsPerScale = 3.5
    assert (window.keys.lower, window.keys.upper) == (1.0, 9.0)
    assert window.pixelsPerKey == 2.5
    assert window.scale == QCPScale.log(10.0)
    assert window.pixelsPerScale == 3.5


def test_transform_maps_inverts_and_translates():
    box = QCPDataBox()
    box.keyLower, box.keyUpper = 0.0, 10.0
    box.valueLower, box.valueUpper = 0.0, 20.0
    assert (box.keyLower, box.keyUpper, box.valueLower, box.valueUpper) == (0.0, 10.0, 0.0, 20.0)
    rect = QRectF(100.0, 50.0, 200.0, 100.0)
    transform = QCPTransform.fitted(box, rect)
    assert transform.valid()
    assert transform.kind() == QCPTransform.Kind.Cartesian
    assert transform.keyIsVertical() is False
    assert transform == QCPTransform.fitted(box, rect)
    assert transform != QCPTransform.fitted(box, QRectF(100.0, 50.0, 400.0, 100.0))

    for point in (QCP.Data(0.0, 0.0), QCP.Data(2.5, 15.0), QCP.Data(10.0, 20.0)):
        pixel = transform.map(point)
        assert isinstance(pixel, QCP.Pixels)
        back = transform.inverse(QPointF(pixel.x, pixel.y))
        assert isinstance(back, QCP.Data)
        assert back.x == pytest.approx(point.x)
        assert back.y == pytest.approx(point.y)

    keys = np.array([0.0, 2.5, 10.0])
    values = np.array([0.0, 15.0, 20.0])
    pixels = transform.map(keys, values)
    assert isinstance(pixels, np.ndarray)
    assert pixels.shape == (3, 2)
    for index in range(3):
        pixel = transform.map(QCP.Data(float(keys[index]), float(values[index])))
        assert pixels[index, 0] == pytest.approx(pixel.x)
        assert pixels[index, 1] == pytest.approx(pixel.y)

    moved = QCPTransform.fitted(box, QRectF(110.0, 50.0, 200.0, 100.0))
    translated, delta = transform.isTranslationOf(moved)
    assert translated is True
    assert isinstance(delta, QPointF)
    assert delta.x() == pytest.approx(-10.0)
    assert delta.y() == pytest.approx(0.0)
    assert transform.isTranslationOf(transform)[0] is True
    rescaled, rescaled_delta = transform.isTranslationOf(
        QCPTransform.fitted(box, QRectF(100.0, 50.0, 400.0, 100.0)))
    assert rescaled is False
    assert isinstance(rescaled_delta, QPointF)
    assert rescaled_delta == QPointF(0.0, 0.0)
    assert math.isnan(transform.polarFraction(1.0))
    assert math.isnan(transform.polarValue(0.5))


def test_transform_map_refuses_mismatched_lengths():
    transform = QCPTransform.fitted(_box(), QRectF(100.0, 50.0, 200.0, 100.0))
    with pytest.raises(ValueError, match="keys and values must have equal length"):
        transform.map([0.0, 1.0], [0.0])
    with pytest.raises(ValueError, match="keys and values must have equal length"):
        transform.map(np.array([0.0]), np.array([0.0, 1.0]))


def test_transform_map_of_empty_arrays_has_an_empty_two_column_shape():
    transform = QCPTransform.fitted(_box(), QRectF(100.0, 50.0, 200.0, 100.0))
    for keys, values in [([], []), (np.array([], dtype=float), np.array([], dtype=float))]:
        pixels = transform.map(keys, values)
        assert isinstance(pixels, np.ndarray)
        assert pixels.shape == (0, 2)


def test_transform_map_keeps_nan_coordinates_nan_without_crashing():
    transform = QCPTransform.fitted(_box(), QRectF(100.0, 50.0, 200.0, 100.0))
    pixels = transform.map(np.array([np.nan, 5.0, 5.0]), np.array([5.0, np.nan, 5.0]))
    assert pixels.shape == (3, 2)
    assert np.isnan(pixels[0, 0]) and np.isfinite(pixels[0, 1])
    assert np.isfinite(pixels[1, 0]) and np.isnan(pixels[1, 1])
    assert np.all(np.isfinite(pixels[2]))


def test_transform_map_refuses_two_dimensional_and_non_numeric_inputs():
    transform = QCPTransform.fitted(_box(), QRectF(100.0, 50.0, 200.0, 100.0))
    for keys, values in [
        (np.zeros((2, 2)), np.zeros(2)),
        (np.zeros(2), np.zeros((2, 2))),
        (["a", "b"], [1.0, 2.0]),
        ([1.0, 2.0], [True, False]),
    ]:
        with pytest.raises((TypeError, ValueError)):
            transform.map(keys, values)


def test_transform_custom_is_bound():
    assert hasattr(QCPTransform, "custom")


def test_transform_polar_maps_a_point_and_converts_fractions(qapp):
    plot = QCustomPlot()
    plot.resize(400, 300)
    plot.plotLayout().clear()
    area = QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    angular = area.angularAxis()
    radial = area.radialAxis()
    angular.setRange(0.0, 360.0)
    angular.setAngle(0.0)
    radial.setRange(0.0, 10.0)
    plot.replot()
    transform = QCPTransform.polar(angular, radial)
    assert transform.kind() == QCPTransform.Kind.Polar
    assert transform.valid()
    point = QCP.Data(90.0, 4.0)
    pixel = transform.map(point)
    assert np.isfinite(pixel.x) and np.isfinite(pixel.y)
    back = transform.inverse(QPointF(pixel.x, pixel.y))
    assert back.x == pytest.approx(point.x)
    assert back.y == pytest.approx(point.y)
    fraction = transform.polarFraction(point.y)
    assert fraction == pytest.approx(0.4)
    assert transform.polarValue(fraction) == pytest.approx(point.y)


def _box():
    box = QCPDataBox()
    box.keyLower, box.keyUpper = 0.0, 10.0
    box.valueLower, box.valueUpper = 0.0, 20.0
    return box
