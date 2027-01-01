"""The matplotlib-named shortcuts of an axis rect: each returns its item, and one of its options is seen on it."""

import array

import numpy as np
import pytest
from PySide6.QtCore import QRectF, Qt
from PySide6.QtGui import QBrush, QColor, QPen

import NeoQCP

from NeoQCP import (QCP, QCPBars, QCPCurve, QCPFinancial, QCPGraph, QCPHistogram, QCPItemAnnotation,
                    QCPItemEllipse, QCPItemLine, QCPItemRect, QCPItemSpan, QCPItemStraightLine, QCPItemText,
                    QCPItemTracer, QCPPolarArea, QCPRange, QCPStatisticalBox, QCPTextStyle, QCustomPlot)


@pytest.fixture
def rect(qapp):
    plot = QCustomPlot()
    axis_rect = plot.axisRect()
    axis_rect.xAxis().setRange(0, 10)
    axis_rect.yAxis().setRange(-1, 4)
    return axis_rect


def test_bar_makes_one_bar_per_key(rect):
    bars = rect.bar([0.0, 1.0, 2.0], [1.0, 2.0, 3.0], width=0.5)
    assert isinstance(bars, QCPBars)
    assert bars.dataCount() == 3


def test_scatter_draws_markers_without_a_line(rect):
    graph = rect.scatter([0.0, 1.0], [1.0, 2.0])
    assert isinstance(graph, QCPGraph)
    assert graph.lineStyle() == QCPGraph.lsNone


def test_errorbar_joins_the_values_unless_line_is_false(rect):
    joined = rect.errorbar([0.0, 1.0], [1.0, 2.0], [0.5, 0.5])
    bars_only = rect.errorbar([0.0, 1.0], [1.0, 2.0], [0.5, 0.5], line=False)
    assert isinstance(joined, QCPGraph)
    assert joined.componentLineStyle(0) == QCPGraph.lsLine
    assert bars_only.componentLineStyle(0) == QCPGraph.lsNone


def test_hist_bins_the_samples(rect):
    hist = rect.hist([0.1, 0.5, 0.9, 1.5], bins=4)
    assert isinstance(hist, QCPHistogram)
    assert hist.bins() == 4


def test_hist_takes_its_normalization_and_range(rect):
    hist = rect.hist([0.5, 1.5, 1.6, 3.5], bins=4, range=QCPRange(0, 8),
                     normalization=QCP.HistogramNormalization.Density)
    assert hist.normalization() == QCP.HistogramNormalization.Density
    assert (hist.fixedRange().lower, hist.fixedRange().upper) == (0, 8)
    plain = rect.hist([0.5, 1.5], range=None)
    assert plain.normalization() == QCP.HistogramNormalization.Count
    assert plain.fixedRange() is None
    plain.setFixedRange(QCPRange(0, 8))
    assert plain.fixedRange().upper == 8
    plain.setFixedRange(None)
    assert plain.fixedRange() is None


def test_boxplot_has_one_box_per_key_with_samples(rect):
    box = rect.boxplot([0.0, 1.0], [[1.0, 2.0, 3.0], [2.0, 4.0]])
    assert isinstance(box, QCPStatisticalBox)
    assert box.dataCount() == 2


def test_curve_has_one_point_per_sample(rect):
    curve = rect.curve([0.0, 1.0, 2.0], [0.0, 1.0, 2.0], [1.0, 0.0, 1.0])
    assert isinstance(curve, QCPCurve)
    assert curve.dataCount() == 3


def test_candlestick_has_one_candle_per_key(rect):
    candles = rect.candlestick([0.0, 1.0], [1.0, 2.0], [2.0, 3.0], [0.5, 1.5], [1.5, 2.5])
    assert isinstance(candles, QCPFinancial)
    assert candles.dataCount() == 2


def test_tracer_takes_its_size_as_a_keyword(rect):
    graph = rect.line([0.0, 1.0, 2.0], [0.0, 1.0, 2.0])
    tracer = rect.tracer(graph, 1.0, size=9)
    assert isinstance(tracer, QCPItemTracer)
    assert tracer.size().px == 9.0


def test_tracer_takes_its_style_as_a_keyword(rect):
    graph = rect.line([0.0, 1.0, 2.0], [0.0, 1.0, 2.0])
    tracer = rect.tracer(graph, 1.0, style=QCPItemTracer.tsCircle)
    assert tracer.style() == QCPItemTracer.tsCircle


def test_tracer_follows_a_curve_and_a_graph(rect):
    curve = rect.curve([0.0, 1.0, 2.0], [0.0, 1.0, 0.0], [0.0, 1.0, 0.0])
    tracer = rect.tracer(curve, 1.5)
    assert tracer.target() is curve
    assert tracer.key() == 1.5
    tracer.setKey(2.0)
    assert tracer.key() == 2.0
    graph = rect.line([0.0, 1.0], [0.0, 1.0])
    tracer.follow(graph)
    assert tracer.target() is graph


def test_a_tracer_interpolates_epoch_second_keys_closer_than_a_millisecond(qapp):
    first = 1.7e9
    second = first + 0.0005
    middle = first + 0.00025
    plot = QCustomPlot()
    rect = plot.axisRect()
    graph = rect.line([first, second], [0.0, 1.0])
    tracer = rect.tracer(graph, middle, style=QCPItemTracer.tsNone)
    tracer.setInterpolating(True)
    plot.replot()
    coords = tracer.position.coords()
    assert coords.x() == pytest.approx(middle)
    assert coords.y() == pytest.approx((middle - first) / (second - first))  # doubles are 0.2 us apart there


def test_tracer_refuses_a_target_it_cannot_follow(rect):
    bars = rect.bar([0.0, 1.0], [1.0, 2.0])
    with pytest.warns(NeoQCP.MisuseWarning, match="QCPGraph"):
        assert rect.tracer(bars, 1.0) is None


def test_polar_area_tracer_follows_its_polar_graph(qapp):
    plot = QCustomPlot()
    plot.plotLayout().clear()
    area = QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    graph = area.polarGraph([0.0, 90.0], [1.0, 2.0])
    tracer = area.tracer(graph, 45.0)
    assert isinstance(tracer, QCPItemTracer)
    assert tracer.target() is graph
    assert tracer.key() == 45.0


def test_rect_takes_its_pen_as_a_keyword(rect):
    shape = rect.rect(QCP.AxisRatio(0.1, 0.1), QCP.AxisRatio(0.9, 0.9), pen=QPen(QColor("red")))
    assert isinstance(shape, QCPItemRect)
    assert shape.pen().color() == QColor("red")


def test_ellipse_is_an_item_with_its_brush(rect):
    shape = rect.ellipse(QCP.AxisRatio(0.1, 0.1), QCP.AxisRatio(0.9, 0.9), brush=QBrush(QColor("blue")))
    assert isinstance(shape, QCPItemEllipse)
    assert shape.brush().color() == QColor("blue")


def test_arrow_is_a_line_item(rect):
    arrow = rect.arrow(QCP.AxisRatio(0.1, 0.1), QCP.AxisRatio(0.9, 0.9), pen=QPen(QColor("green")))
    assert isinstance(arrow, QCPItemLine)
    assert arrow.pen().color() == QColor("green")


def test_an_item_keeps_the_look_its_keywords_leave_out(rect):
    default_span = QCPItemSpan(Qt.Vertical)
    span = rect.axvspan(1.0, 2.0)
    assert span.borderPen() == default_span.borderPen()
    assert span.brush() == default_span.brush()
    assert rect.ellipse(QCP.Data(1, 0), QCP.Data(2, 1), brush=QColor(200, 0, 0)).pen() == QCPItemEllipse().pen()
    assert rect.arrow(QCP.Data(1, 0), QCP.Data(2, 1)).pen() == QCPItemLine().pen()
    assert rect.axhline(1.0).pen() == QCPItemStraightLine().pen()


def test_a_text_typesets_its_formula_unless_told_not_to(rect):
    assert rect.text(QCP.Data(1, 1), "$x^2$").mathText() is True
    assert rect.text(QCP.Data(1, 1), "$x^2$", QCPTextStyle(mathText=False)).mathText() is False
    with pytest.raises(TypeError, match="mathText"):
        QCPTextStyle(mathText="yes")


def test_axvline_spans_the_rect_through_its_key(rect):
    line = rect.axvline(3.0, pen=QPen(QColor("red")))
    assert isinstance(line, QCPItemStraightLine)
    assert line.pen().color() == QColor("red")


def test_axhline_is_a_straight_line_item(rect):
    assert isinstance(rect.axhline(1.0), QCPItemStraightLine)


def test_axvspan_covers_the_keys_in_either_order(rect):
    span = rect.axvspan(5.0, 2.0)
    assert isinstance(span, QCPItemSpan)
    assert span.range().lower == 2.0
    assert span.range().upper == 5.0


def test_axhspan_is_a_span_item(rect):
    assert isinstance(rect.axhspan(0.0, 1.0, brush=QBrush(QColor("grey"))), QCPItemSpan)


def column(kind, values):
    """The same values as a list, a numpy float64 array, or an array.array of doubles."""
    make = {"list": list, "numpy": lambda v: np.array(v, dtype=np.float64),
            "array": lambda v: array.array("d", v)}[kind]
    return make(values)


@pytest.mark.parametrize("kind", ["list", "numpy", "array"])
def test_shortcuts_take_every_kind_of_column(rect, kind):
    keys, values = column(kind, [0.0, 1.0, 2.0]), column(kind, [1.0, 2.0, 3.0])
    assert rect.bar(keys, values).dataCount() == 3
    assert rect.scatter(keys, values).dataCount() == 3
    assert rect.errorbar(keys, values, column(kind, [0.5, 0.5, 0.5])).dataCount() == 3
    assert rect.hist(column(kind, [0.1, 0.5, 0.9]), bins=2).bins() == 2
    assert rect.boxplot(keys[:2], [column(kind, [1.0, 2.0, 3.0]), column(kind, [2.0, 4.0])]).dataCount() == 2
    assert rect.curve(keys, values, values).dataCount() == 3
    assert rect.candlestick(keys, values, values, values, values).dataCount() == 3

def test_polar_area_takes_items_and_shortcuts(qapp):
    plot = QCustomPlot()
    plot.plotLayout().clear()
    area = QCPPolarArea(plot)
    plot.plotLayout().addElement(0, 0, area)
    area.angularAxis().setRange(0, 360)
    area.radialAxis().setRange(0, 1)
    label = area.text(NeoQCP.QCP.Data(45.0, 0.7), "label")
    assert isinstance(label, QCPItemText)
    arrow = area.arrow(NeoQCP.QCP.AxisRatio(0.1, 0.1), NeoQCP.QCP.AxisRatio(0.9, 0.9))
    assert isinstance(arrow, QCPItemLine)
    note = area.annotation(NeoQCP.QCP.Data(10.0, 0.2), NeoQCP.QCP.Data(60.0, 0.6), "note")
    assert isinstance(note, QCPItemAnnotation)
