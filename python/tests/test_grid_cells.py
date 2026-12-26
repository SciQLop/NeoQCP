"""Grid cells cover spans, and rows and columns can be given explicit pixel sizes."""

import pytest
from PySide6.QtCore import QSize

from NeoQCP import (MisuseWarning, QCP, QCPAxisRect, QCPGridCell, QCPLayoutGrid,
                    QCustomPlot)


def cell(row=0, column=0, rowSpan=1, columnSpan=1):
    value = QCPGridCell()
    value.row = row
    value.column = column
    value.rowSpan = rowSpan
    value.columnSpan = columnSpan
    return value


def plain_rect(plot):
    rect = QCPAxisRect(plot)
    rect.setAutoMargins(QCP.MarginSide.msNone)
    return rect


def test_a_grid_cell_covers_its_whole_span(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    layout.setColumnSpacing(4)
    layout.setRowSpacing(3)
    plot.resize(400, 300)

    wide, right, bottom = plain_rect(plot), plain_rect(plot), plain_rect(plot)
    assert layout.addElement(cell(0, 0, 2, 2), wide) is wide
    assert layout.addElement(cell(0, 2), right) is right
    assert layout.addElement(cell(2, 0), bottom) is bottom
    assert (layout.rowCount(), layout.columnCount(), layout.elementCount()) == (3, 3, 9)
    for row in range(2):
        for column in range(2):
            assert layout.hasElement(row, column)
            assert layout.element(row, column) is wide
    assert layout.element(0, 2) is right
    assert layout.element(2, 0) is bottom
    assert layout.elementAt(0) is wide
    assert layout.elementAt(1) is None
    assert layout.span(wide).row == 0
    assert layout.span(wide).column == 0
    assert layout.span(wide).rowSpan == 2
    assert layout.span(wide).columnSpan == 2
    assert layout.span(right).column == 2
    assert layout.span(right).rowSpan == 1

    layout.setColumnWidth(0, 100)
    layout.setColumnWidth(1, 60)
    layout.setColumnWidth(2, 50)
    layout.setRowHeight(0, 40)
    layout.setRowHeight(1, 30)
    layout.setRowHeight(2, 20)
    plot.replot()
    assert wide.outerRect().width() == 100 + 4 + 60
    assert wide.outerRect().height() == 40 + 3 + 30
    assert right.outerRect().x() == wide.outerRect().right() + 1 + 4
    assert right.outerRect().width() == 50
    assert bottom.outerRect().y() == wide.outerRect().bottom() + 1 + 3
    assert bottom.outerRect().height() == 20


def test_a_grid_span_overlap_is_misuse(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    layout.addElement(cell(0, 0, 1, 2), QCPAxisRect(plot))
    with pytest.warns(MisuseWarning):
        assert layout.addElement(cell(0, 1), QCPAxisRect(plot)) is None
    with pytest.warns(MisuseWarning):
        assert layout.addElement(cell(0, 1, 2, 2), QCPAxisRect(plot)) is None
    other = QCPAxisRect(plot)
    assert layout.addElement(cell(1, 0), other) is other
    with pytest.warns(MisuseWarning):
        assert layout.addElement(cell(0, 1), other) is None
    assert layout.element(1, 0) is other
    with pytest.warns(MisuseWarning):
        assert layout.addElement(cell(0, 2, 0, 1), QCPAxisRect(plot)) is None
    with pytest.warns(MisuseWarning):
        assert layout.addElement(cell(0, 2, 1, 0), other) is None
    assert layout.element(1, 0) is other


def test_a_grid_span_follows_inserted_rows_and_columns(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    wide = QCPAxisRect(plot)
    assert layout.addElement(cell(0, 0, 2, 2), wide) is wide
    layout.insertRow(0)
    span = layout.span(wide)
    assert (span.row, span.rowSpan, layout.rowCount()) == (1, 2, 3)
    assert layout.hasElement(1, 1) and layout.hasElement(2, 1)
    assert not layout.hasElement(0, 0)
    layout.insertRow(2)
    span = layout.span(wide)
    assert (span.row, span.rowSpan, layout.rowCount()) == (1, 3, 4)
    for row in range(1, 4):
        assert layout.hasElement(row, 0)
        assert layout.element(row, 1) is wide
    assert layout.elementAt(layout.rowColToIndex(1, 0)) is wide
    assert layout.elementAt(layout.rowColToIndex(2, 0)) is None

    layout.clear()
    wide = QCPAxisRect(plot)
    layout.addElement(cell(0, 0, 2, 2), wide)
    layout.insertColumn(0)
    span = layout.span(wide)
    assert (span.column, span.columnSpan, layout.columnCount()) == (1, 2, 3)
    layout.insertColumn(2)
    span = layout.span(wide)
    assert (span.column, span.columnSpan, layout.columnCount()) == (1, 3, 4)
    for column in range(1, 4):
        assert layout.hasElement(0, column) and layout.hasElement(1, column)
        assert layout.element(1, column) is wide


def test_a_grid_simplify_keeps_covered_rows(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    wide = QCPAxisRect(plot)
    layout.addElement(cell(1, 1, 2, 2), wide)
    assert (layout.rowCount(), layout.columnCount()) == (3, 3)
    assert not layout.hasElement(0, 0)
    assert not layout.hasElement(1, 0)
    assert not layout.hasElement(0, 1)
    layout.simplify()
    assert (layout.rowCount(), layout.columnCount()) == (2, 2)
    span = layout.span(wide)
    assert (span.row, span.column, span.rowSpan, span.columnSpan) == (0, 0, 2, 2)
    for row in range(2):
        for column in range(2):
            assert layout.hasElement(row, column)
            assert layout.element(row, column) is wide


def test_a_grid_free_cell_skips_covered_cells(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    layout.addElement(cell(0, 0, 1, 2), QCPAxisRect(plot))
    next_rect = QCPAxisRect(plot)
    assert layout.addElement(next_rect) is next_rect
    span = layout.span(next_rect)
    assert (span.row, span.column, span.rowSpan, span.columnSpan) == (0, 2, 1, 1)

    layout.clear()
    layout.setWrap(2)
    layout.addElement(cell(0, 0, 1, 2), QCPAxisRect(plot))
    next_rect = QCPAxisRect(plot)
    assert layout.addElement(next_rect) is next_rect
    span = layout.span(next_rect)
    assert (span.row, span.column, layout.rowCount()) == (1, 0, 2)


def test_a_grid_fill_order_replaces_spans_and_wrap_keeps_cells(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    layout.setWrap(3)
    wide, first, second = QCPAxisRect(plot), QCPAxisRect(plot), QCPAxisRect(plot)
    layout.addElement(cell(0, 0, 1, 2), wide)
    layout.addElement(cell(0, 2), first)
    layout.addElement(cell(0, 3), second)

    layout.setFillOrder(QCPLayoutGrid.FillOrder.foColumnsFirst, True)
    span = layout.span(wide)
    assert (span.row, span.column, span.columnSpan) == (0, 0, 2)
    span = layout.span(first)
    assert (span.row, span.column) == (0, 2)
    span = layout.span(second)
    assert (span.row, span.column) == (1, 0)

    layout.setFillOrder(QCPLayoutGrid.FillOrder.foRowsFirst, True)
    span = layout.span(wide)
    assert (span.row, span.column, span.rowSpan, span.columnSpan) == (0, 0, 1, 2)
    span = layout.span(first)
    assert (span.row, span.column) == (1, 0)
    span = layout.span(second)
    assert (span.row, span.column) == (2, 0)
    assert (layout.rowCount(), layout.columnCount()) == (3, 2)

    layout.clear()
    lone = QCPAxisRect(plot)
    layout.addElement(cell(2, 0), lone)
    layout.setWrap(5)
    span = layout.span(lone)
    assert (span.row, span.column, layout.rowCount(), layout.columnCount()) == (2, 0, 3, 1)


def test_a_grid_fill_order_keeps_sizes_and_stretch_factors(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    layout.setWrap(2)
    for row in range(2):
        for column in range(2):
            assert layout.addElement(cell(row, column), QCPAxisRect(plot)) is not None
    layout.setRowHeight(1, 40)
    layout.setColumnWidth(1, 80)
    layout.setRowStretchFactor(1, 2.0)
    layout.setColumnStretchFactor(1, 3.0)

    layout.setFillOrder(QCPLayoutGrid.FillOrder.foRowsFirst, True)

    assert (layout.rowCount(), layout.columnCount()) == (2, 2)
    assert layout.rowHeight(1).px == 40.0
    assert layout.columnWidth(1).px == 80.0
    assert layout.rowStretchFactors()[1] == 2.0
    assert layout.columnStretchFactors()[1] == 3.0


def test_a_grid_fixed_sizes_win_over_elements(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    layout.setRowSpacing(0)
    layout.setColumnSpacing(0)
    plot.resize(300, 200)
    blocks = [[plain_rect(plot) for _ in range(2)] for _ in range(2)]
    for row in range(2):
        for column in range(2):
            assert layout.addElement(cell(row, column), blocks[row][column]) is blocks[row][column]
    corner = layout.element(0, 0)
    corner.setMinimumSize(QSize(120, 100))

    assert layout.columnWidth(0) is None
    assert layout.rowHeight(0) is None
    layout.setColumnWidth(0, QCP.PixelLength(80))
    layout.setRowHeight(0, 60)
    assert layout.columnWidth(0).px == 80.0
    assert layout.rowHeight(0).px == 60.0
    assert layout.columnWidth(2) is None
    assert layout.rowHeight(2) is None
    assert (layout.minimumOuterSizeHint().width(), layout.minimumOuterSizeHint().height()) == (80 + 50, 60 + 50)
    plot.replot()
    assert (corner.outerRect().width(), corner.outerRect().height()) == (80, 60)
    assert (layout.element(0, 1).outerRect().width(), layout.element(0, 1).outerRect().height()) == (220, 60)
    assert (layout.element(1, 0).outerRect().width(), layout.element(1, 0).outerRect().height()) == (80, 140)

    layout.setColumnWidth(0, None)
    layout.setRowHeight(0, None)
    assert layout.columnWidth(0) is None
    assert layout.rowHeight(0) is None
    assert layout.minimumOuterSizeHint().width() >= 120
    assert layout.minimumOuterSizeHint().height() >= 100
    layout.setColumnWidth(0, 80)
    layout.setColumnWidth(1, 40)
    layout.setRowHeight(0, 60)
    layout.setRowHeight(1, 30)
    assert (layout.minimumOuterSizeHint().width(), layout.minimumOuterSizeHint().height()) == (120, 90)
    assert (layout.maximumOuterSizeHint().width(), layout.maximumOuterSizeHint().height()) == (120, 90)


def test_a_grid_take_and_remove_free_their_span(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    layout.clear()
    wide = QCPAxisRect(plot)
    assert layout.addElement(cell(0, 0, 2, 2), wide) is wide
    assert layout.addElement(cell(2, 0), wide) is wide
    for row in range(2):
        for column in range(2):
            assert not layout.hasElement(row, column)
    span = layout.span(wide)
    assert (span.row, span.column, span.rowSpan, span.columnSpan) == (2, 0, 1, 1)
    assert layout.hasElement(2, 0)
    layout.remove(wide)
    for row in range(3):
        for column in range(2):
            assert not layout.hasElement(row, column)


def test_a_grid_span_of_another_layout_is_misuse(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    other = QCustomPlot()
    with pytest.warns(MisuseWarning):
        span = layout.span(other.axisRect())
    assert (span.row, span.column, span.rowSpan, span.columnSpan) == (0, 0, 1, 1)
    with pytest.warns(MisuseWarning):
        span = layout.span(None)
    assert (span.row, span.column, span.rowSpan, span.columnSpan) == (0, 0, 1, 1)
