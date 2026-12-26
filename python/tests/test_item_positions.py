"""Item positions and anchors: every QCP.Position form can be built and read back, positions and anchors can be
read and moved, and the style and title setters that were removed for shiboken come back."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
import gc
import math
import warnings
import weakref

import pytest
from PySide6.QtCore import QPointF, Qt
from PySide6.QtGui import QBrush, QColor, QPen

from NeoQCP import QCP, QCPItemAnnotation, QCPItemText, QCPTextStyle, QCustomPlot
from NeoQCP import MisuseWarning


def _catch(call):
    """The MisuseWarning the call raised as a warning, or None when it raised none."""
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        call()
    return next((w.message for w in caught if isinstance(w.message, MisuseWarning)), None)


def rect_with_text():
    rect = QCustomPlot().axisRect()
    return rect, rect.text(QCP.Data(0.3, 0.2), "anchor")


def form_builders(anchor):
    return {
        "Data": lambda: QCP.Data(0.3, 0.2),
        "AxisRatio": lambda: QCP.AxisRatio(0.1, 0.2),
        "ViewportRatio": lambda: QCP.ViewportRatio(0.1, 0.2),
        "Pixels": lambda: QCP.Pixels(10, 20),
        "AnchorOffset": lambda: QCP.AnchorOffset(anchor, QCP.PixelOffset(0, -5)),
        "DataOffset": lambda: QCP.DataOffset(QCP.Data(0.3, 0.2), QCP.PixelOffset(5, 5)),
        "RatioOffset": lambda: QCP.RatioOffset(QCP.AxisRatio(0.1, 0.2), QCP.PixelOffset(5, 5)),
        "DataXRatioY": lambda: QCP.DataXRatioY(0.3, 0.2),
        "RatioXDataY": lambda: QCP.RatioXDataY(0.3, 0.2),
    }


@pytest.mark.parametrize("form", ["Data", "AxisRatio", "ViewportRatio", "Pixels", "AnchorOffset",
                                  "DataOffset", "RatioOffset", "DataXRatioY", "RatioXDataY"])
def test_every_position_form_places_a_text_and_reads_back(qapp, form):
    rect, anchor_text = rect_with_text()
    make = form_builders(anchor_text.top)[form]
    text = rect.text(make(), "x")
    assert isinstance(text, QCPItemText)
    assert type(text.position.asPosition()).__name__ == form


def test_an_anchor_offset_places_a_text_on_another_items_anchor(qapp):
    rect, anchor_text = rect_with_text()
    text = rect.text(QCP.AnchorOffset(anchor_text.position.asAnchor(), QCP.PixelOffset(0, -5)), "above")
    assert type(text.position.asPosition()).__name__ == "AnchorOffset"


def test_position_reads_its_coordinates_and_name(qapp):
    _, text = rect_with_text()
    assert text.position.coords() == QPointF(0.3, 0.2)
    assert text.position.key() == 0.3
    assert text.position.value() == 0.2


def test_anchors_are_readable(qapp):
    _, text = rect_with_text()
    assert text.top.name() != ""
    assert text.top.pixelPosition() == text.top.pixelPosition()


def test_annotation_exposes_its_target_and_position(qapp):
    rect = QCustomPlot().axisRect()
    item = rect.annotation(QCP.Data(0.3, 0.2), QCP.AxisRatio(0.8, 0.6), "label")
    assert isinstance(item, QCPItemAnnotation)
    assert type(item.target.asPosition()).__name__ == "Data"
    assert type(item.position.asPosition()).__name__ == "AxisRatio"


def test_a_position_moves_after_creation(qapp):
    _, text = rect_with_text()
    text.position.set(QCP.Data(0.5, 0.6))
    assert text.position.key() == 0.5
    text.setPosition(QCP.Pixels(12, 34))
    assert type(text.position.asPosition()).__name__ == "Pixels"


def test_a_position_must_be_a_qcp_position(qapp):
    _, text = rect_with_text()
    with pytest.raises(TypeError, match="QCP.Data"):
        text.setPosition((0.1, 0.2))


def test_annotation_text_style_is_set_and_read_back(qapp):
    rect = QCustomPlot().axisRect()
    item = rect.annotation(QCP.Data(0.3, 0.2), QCP.Data(0.8, 0.6), "x")
    style = QCPTextStyle(brush=QBrush(QColor(255, 255, 255)))
    item.setTextStyle(style)
    assert item.textStyle() == style


def test_title_takes_a_text_style(qapp):
    rect = QCustomPlot().axisRect()
    style = QCPTextStyle(brush=QBrush(QColor(255, 255, 255)))
    rect.setTitle("title", style)
    assert rect.titleStyle() == style


def test_text_style_copies_and_compares(qapp):
    style = QCPTextStyle(brush=QBrush(QColor(255, 255, 255)))
    assert QCPTextStyle(style) == style
    assert QCPTextStyle() == QCPTextStyle()
    assert QCPTextStyle() != style


def test_data_copies(qapp):
    data = QCP.Data(0.3, 0.2)
    assert QCP.Data(data).x == 0.3


def test_dropped_text_frees_without_crashing_gc(qapp):
    rect = QCustomPlot().axisRect()
    text = rect.text(QCP.AxisRatio(0.5, 0.5), "x")
    text_ref = weakref.ref(text)
    del text, rect
    gc.collect()
    assert text_ref() is None


@pytest.mark.parametrize("creator", ["annotation", "ellipse", "rect", "arrow"])
def test_a_bad_position_is_reported_before_a_bad_pen(qapp, creator):
    rect = QCustomPlot().axisRect()
    with pytest.raises(TypeError, match="position"):
        getattr(rect, creator)(42, QCP.Data(0.8, 0.6), *(["x"] if creator == "annotation" else []), pen="not a pen")


def test_a_negative_shrink_is_accepted(qapp):
    rect = QCustomPlot().axisRect()
    item = rect.annotation(QCP.Data(0.3, 0.2), QCP.Data(0.8, 0.6), "x", shrink=-1)
    assert isinstance(item, QCPItemAnnotation)
    assert item.shrink().px == -1.0  # kept as given: a negative shrink counts as zero only when drawn


def test_a_nan_shrink_is_kept_as_given(qapp):
    rect = QCustomPlot().axisRect()
    item = rect.annotation(QCP.Data(0.3, 0.2), QCP.Data(0.8, 0.6), "x", shrink=math.nan)
    assert isinstance(item, QCPItemAnnotation)
    assert math.isnan(item.shrink().px)


def test_a_nan_shrink_draws_as_a_zero_shrink(qapp):
    def picture(shrink):
        plot = QCustomPlot()
        plot.axisRect().annotation(QCP.Data(0.3, 0.2), QCP.Data(0.8, 0.6), "x", shrink=shrink)
        return plot.toPixmap(QCPExportOptions(size=QSize(200, 150))).toImage()

    assert picture(math.nan) == picture(0.0)


def test_text_style_takes_a_pen_then_a_brush_positionally(qapp):
    assert QCPTextStyle(QPen(Qt.GlobalColor.red)).pen.color() == QColor(Qt.GlobalColor.red)
    style = QCPTextStyle(QPen(Qt.GlobalColor.red), QBrush(Qt.GlobalColor.blue))
    assert style.brush.color() == QColor(Qt.GlobalColor.blue)


def test_anchor_of_a_deleted_item_is_misuse_and_reads_the_default(qapp):
    plot = QCustomPlot()
    anchor = plot.axisRect().text(QCP.Data(0.3, 0.2), "anchor").top
    plot.removeItem(0)  # the text is the plot's only item
    assert _catch(lambda: anchor.pixelPosition()) is not None
    assert anchor.pixelPosition() == QPointF(0, 0)
    assert _catch(lambda: anchor.name()) is not None
    assert anchor.name() == ""


def test_text_style_without_a_pen_has_no_pen(qapp):
    assert QCPTextStyle().pen.style() == Qt.NoPen
    assert QCPTextStyle(pen=None).pen.style() == Qt.NoPen
    assert QCPTextStyle(Qt.DashLine).pen.style() == Qt.DashLine
    with pytest.raises(TypeError):
        QCPTextStyle(pen="red")


def test_positional_pen_is_the_pen_not_a_copied_style(qapp):
    pen = QPen(QColor(255, 0, 0))
    assert QCPTextStyle(pen) == QCPTextStyle(pen=pen)
    assert QCPTextStyle(pen) != QCPTextStyle()
