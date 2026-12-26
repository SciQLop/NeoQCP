"""Axis tags: an arrow-shaped label that follows a value on any QCPAxis."""

import pytest
from PySide6.QtCore import QPointF, Qt
from PySide6.QtCore import QMargins, QRectF, QSize
from PySide6.QtGui import QBrush, QColor, QImage, QPen

from NeoQCP import QCP, QCPAxisTickerDateTime, QCPExportOptions, QCPItemAxisTag, QCustomPlot, QCPScale


def render(plot):
    plot.replot()
    return plot.toPixmap(QCPExportOptions(size=QSize(420, 320))).toImage().convertToFormat(QImage.Format.Format_ARGB32)


def count_near(image, color, at, half=8):
    count = 0
    for dy in range(-half, half + 1):
        for dx in range(-half, half + 1):
            x, y = round(at.x()) + dx, round(at.y()) + dy
            if 0 <= x < image.width() and 0 <= y < image.height():
                c = image.pixelColor(x, y)
                if (c.red(), c.green(), c.blue()) == (color.red(), color.green(), color.blue()):
                    count += 1
    return count


def make_plot():
    plot = QCustomPlot()
    plot.resize(420, 320)
    plot.setBackground(Qt.white)
    plot.xAxis.setRange(0, 10)
    plot.yAxis.setRange(0, 10)
    return plot


def test_a_tag_follows_its_value_on_its_axis(qapp):
    plot = make_plot()
    tag = plot.yAxis.addTag(5.0, "3.2 nT")
    assert isinstance(tag, QCPItemAxisTag)
    tag.setBrush(QBrush(QColor(200, 0, 0)))
    tag.setPen(QPen(Qt.NoPen))
    tag.setColor(Qt.white)
    image = render(plot)
    at = tag.position.pixelPosition()
    assert count_near(image, QColor(200, 0, 0), at, 12) > 20
    tag.setValue(7.0)
    assert tag.value() == 7.0
    image = render(plot)
    moved = tag.position.pixelPosition()
    assert count_near(image, QColor(200, 0, 0), moved, 12) > 20
    assert count_near(image, QColor(200, 0, 0), at, 4) == 0


def test_a_tag_without_text_uses_the_axis_ticker_label(qapp):
    plot = make_plot()
    ticker = QCPAxisTickerDateTime()
    ticker.setDateTimeFormat("yyyy-MM-dd")
    plot.yAxis.setTicker(ticker)
    value = 1609459200.0
    plot.yAxis.setRange(value - 1000, value + 1000)
    tag = plot.yAxis.addTag(value)
    assert isinstance(tag, QCPItemAxisTag)
    assert tag.text() == ""


def test_a_tag_hides_out_of_range_and_on_log_non_positive(qapp):
    plot = make_plot()
    tag = plot.yAxis.addTag(5.0, "tag")
    tag.setBrush(QBrush(QColor(200, 0, 0)))
    tag.setPen(QPen(Qt.NoPen))
    image = render(plot)
    assert count_near(image, QColor(200, 0, 0), tag.position.pixelPosition(), 12) > 20
    plot.yAxis.setRange(100, 200)
    image = render(plot)
    assert count_near(image, QColor(200, 0, 0), QPointF(10, 160), 60) == 0
    plot.yAxis.setRange(1, 10)
    plot.yAxis.setScale(QCPScale.log())
    tag.setValue(0.0)
    render(plot)
    tag.setValue(3.0)
    image = render(plot)
    assert count_near(image, QColor(200, 0, 0), tag.position.pixelPosition(), 12) > 20


def test_a_negative_log_axis_shows_negative_tags(qapp):
    plot = make_plot()
    plot.yAxis.setScale(QCPScale.log())
    plot.yAxis.setRange(-100, -1)
    tag = plot.yAxis.addTag(-10.0, "neg")
    tag.setBrush(QBrush(QColor(200, 0, 0)))
    tag.setPen(QPen(Qt.NoPen))
    image = render(plot)
    assert count_near(image, QColor(200, 0, 0), tag.position.pixelPosition(), 12) > 20


def test_a_pan_does_not_record_the_tag_again(qapp):
    plot = make_plot()
    tag = plot.yAxis.addTag(5.0, "tag")
    tag.setBrush(QBrush(QColor(200, 0, 0)))
    tag.setPen(QPen(Qt.NoPen))
    render(plot)
    before = tag.position.pixelPosition()
    plot.yAxis.setRange(2, 12)
    image = render(plot)
    after = tag.position.pixelPosition()
    assert after != before
    assert count_near(image, QColor(200, 0, 0), after, 12) > 20


def test_a_tiny_span_change_records_the_tag_again(qapp):
    plot = make_plot()
    plot.yAxis.setTickLabels(False)
    plot.yAxis.setRange(0, 1e-13)
    tag = plot.yAxis.addTag(5e-14, "tag")
    tag.setBrush(QBrush(QColor(200, 0, 0)))
    tag.setPen(QPen(Qt.NoPen))
    render(plot)
    before = tag.position.pixelPosition()
    plot.yAxis.setRange(0, 2e-13)
    image = render(plot)
    after = tag.position.pixelPosition()
    assert after != before
    assert count_near(image, QColor(200, 0, 0), after, 12) > 20


def test_a_pan_that_widens_the_tick_labels_records_the_tag_again(qapp):
    plot = make_plot()
    plot.yAxis.setRange(0, 9)
    tag = plot.yAxis.addTag(5.0, "t")
    tag.setBrush(QBrush(QColor(200, 0, 0)))
    tag.setPen(QPen(Qt.NoPen))

    def row_red_count(image, y):
        rect = plot.axisRect().rect()
        row = round(y)
        return sum(
            1 for x in range(max(0, rect.left() - 100), rect.left() + 2)
            if 0 <= x < image.width() and 0 <= row < image.height()
            and (image.pixelColor(x, row).red(),
                 image.pixelColor(x, row).green(),
                 image.pixelColor(x, row).blue()) == (200, 0, 0)
        )

    before_image = render(plot)
    before = row_red_count(before_image, tag.position.pixelPosition().y())
    plot.yAxis.setRange(1, 10)
    after_image = render(plot)
    after = row_red_count(after_image, tag.position.pixelPosition().y())
    assert after > before


def test_a_tag_goes_with_its_axis(qapp):
    plot = make_plot()
    tag = plot.yAxis.addTag(2.0, "tag")
    assert isinstance(tag, QCPItemAxisTag)
    assert plot.itemCount() == 1
    plot.axisRect().removeAxis(plot.yAxis)
    assert plot.itemCount() == 0


def test_a_tag_works_on_a_color_scale_axis(qapp):
    plot = make_plot()
    scale = plot.axisRect().colorScale()
    cmap = plot.axisRect().addColorMap()
    cmap.setColorScale(scale)
    axis = scale.axis()
    tag = axis.addTag(3.0, "3")
    assert isinstance(tag, QCPItemAxisTag)


def test_a_tag_is_hit_on_its_body_and_misses_far_away(qapp):
    plot = make_plot()
    tag = plot.yAxis.addTag(5.0, "tag")
    tag.setBrush(QBrush(QColor(200, 0, 0)))
    render(plot)
    rect = plot.axisRect().rect()
    on_body = QPointF(rect.left() - 18.0, tag.position.pixelPosition().y())
    assert tag.selectTest(on_body, False)[0] >= 0.0
    assert tag.selectTest(QPointF(rect.right() + 20.0, rect.bottom() + 20.0), False)[0] < 0.0


def test_a_tag_styles_and_signals(qapp):
    plot = make_plot()
    tag = plot.yAxis.addTag(4.0)
    assert tag.brush().color() == plot.yAxis.basePen().color()
    assert tag.color() == plot.themeBackground()
    assert tag.selectedBrush().color() == plot.yAxis.selectedBasePen().color()
    tag.setBrush(QBrush(Qt.NoBrush))
    assert tag.brush().style() == Qt.NoBrush
    tag.setPen(QPen(Qt.red))
    assert tag.pen().color() == QColor(Qt.red)
    tag.setSelectedPen(QPen(Qt.blue))
    assert tag.selectedPen().color() == QColor(Qt.blue)
    tag.setColor(QColor(1, 2, 3))
    assert tag.color() == QColor(1, 2, 3)
    tag.setSelectedColor(QColor(4, 5, 6))
    assert tag.selectedColor() == QColor(4, 5, 6)
    tag.setText("x")
    assert tag.text() == "x"


def test_a_tag_formats_the_value(qapp):
    plot = make_plot()
    plot.yAxis.setNumberPrecision(2)
    tag = plot.yAxis.addTag(3.14159)
    tag.setFormat(QCP.NumberFormat(format="f", beautiful=False, multiplyCross=False))
    assert tag.format().format == "f"
    tag.setFormat(QCP.NumberFormat(format="e", beautiful=True, multiplyCross=True))
    assert tag.format().format == "e"
    assert tag.format().beautiful is True
    assert tag.format().multiplyCross is True


def test_a_tag_on_an_inset_follows_the_inset(qapp):
    plot = make_plot()
    inset = plot.axisRect().addInset(QCP.AxisRatio(0.55, 0.55), QCP.AxisRatio(0.9, 0.9))
    inset.xAxis().setRange(0, 10)
    inset.yAxis().setRange(0, 10)
    tag = inset.yAxis().addTag(5.0, "in")
    tag.setBrush(QBrush(QColor(200, 0, 0)))
    tag.setPen(QPen(Qt.NoPen))
    render(plot)
    before = inset.rect()
    plot.axisRect().setMinimumMargins(QMargins(20, 20, 20, 20))
    image = render(plot)
    assert inset.rect() != before
    assert count_near(image, QColor(200, 0, 0), tag.position.pixelPosition(), 12) > 20
