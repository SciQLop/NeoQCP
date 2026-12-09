"""Layout and legend bindings (coverage rows 4, 11, 13, 15, 19, 21, 26): the plot's layout grid, a plot's
inset layout, the legend's rows, and the lifetime of the layout elements a Python caller holds."""

import gc

import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, Qt
from PySide6.QtGui import QFont

import NeoQCP
from NeoQCP import QCPLayoutGrid, QCPLayoutInset, QCPPlottableLegendItem, QCPTextStyle, QCustomPlot


def run_deferred_deletes():
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)


def plot_with_graph(qapp):
    plot = QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0], name="sine")
    return plot, graph


def test_plot_layout_is_the_plots_grid(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    assert isinstance(layout, QCPLayoutGrid)
    assert layout.element(0, 0) is plot.axisRect()


def test_python_grid_joins_the_plot_layout(qapp):
    layout = QCustomPlot().plotLayout()
    grid = QCPLayoutGrid()
    assert layout.addElement(1, 0, grid) is grid
    assert layout.element(1, 0) is grid
    assert layout.rowCount() == 2


def test_plot_rect_moves_into_a_grid(qapp):
    plot = QCustomPlot()
    layout = plot.plotLayout()
    rect = plot.axisRect()
    grid = layout.addElement(1, 0, QCPLayoutGrid())
    grid.addElement(0, 0, rect)
    assert layout.element(0, 0) is None
    assert grid.element(0, 0) is rect


def test_inset_layout_aligns_the_legend(qapp):
    plot = QCustomPlot()
    inset = plot.axisRect().insetLayout()
    assert isinstance(inset, QCPLayoutInset)
    index = next(i for i in range(inset.elementCount()) if inset.elementAt(i) is plot.legend())
    inset.setInsetAlignment(index, Qt.AlignTop | Qt.AlignLeft)
    assert inset.insetAlignment(index) == Qt.AlignTop | Qt.AlignLeft
    inset.setInsetAlignment(plot.legend(), Qt.AlignBottom | Qt.AlignRight)
    assert inset.insetAlignment(index) == Qt.AlignBottom | Qt.AlignRight


def test_text_style_takes_a_font_and_mathtext_by_keyword(qapp):
    plain = QCPTextStyle()
    assert QCPTextStyle(font=QFont("", 20), mathText=True) != plain
    assert QCPTextStyle(font=QFont("", 20), mathText=True) == QCPTextStyle(font=QFont("", 20), mathText=True)


def test_legend_is_a_grid_that_can_be_shown(qapp):
    legend = QCustomPlot().legend()
    assert isinstance(legend, QCPLayoutGrid)
    legend.setVisible(True)
    assert legend.visible()


def test_legend_row_for_a_plottable(qapp):
    plot, graph = plot_with_graph(qapp)
    legend = plot.legend()
    legend.clearItems()
    legend.addItem(graph)
    assert legend.itemCount() == 1
    row = legend.item(0)
    assert isinstance(row, QCPPlottableLegendItem)
    assert row.plottable() is graph
    assert legend.hasItemWithPlottable(graph)


def test_legend_click_hands_the_row_to_the_slot(qapp):
    plot, graph = plot_with_graph(qapp)
    legend = plot.legend()
    legend.clearItems()
    legend.addItem(graph)
    seen = []
    plot.legendClick.connect(lambda _legend, item, _event: seen.append(item))
    plot.legendClick.emit(legend, legend.item(0), None)
    assert isinstance(seen[0], QCPPlottableLegendItem)
    assert seen[0].plottable() is graph


def test_layout_lifetime_python_element_survives_gc_and_replot(qapp):
    plot = QCustomPlot()
    plot.plotLayout().addElement(1, 0, QCPLayoutGrid())   # the Python name is dropped at once
    gc.collect()
    plot.replot()
    assert isinstance(plot.plotLayout().element(1, 0), QCPLayoutGrid)


def test_layout_lifetime_removed_element_raises_after_deferred_delete(qapp):
    layout = QCustomPlot().plotLayout()
    grid = layout.addElement(1, 0, QCPLayoutGrid())
    layout.remove(grid)
    run_deferred_deletes()
    with pytest.raises(RuntimeError):
        grid.rect()


def test_layout_lifetime_deleted_plot_invalidates_a_python_element(qapp):
    plot = QCustomPlot()
    grid = plot.plotLayout().addElement(1, 0, QCPLayoutGrid())
    shiboken6.delete(plot)
    gc.collect()
    with pytest.raises(RuntimeError):
        grid.rect()


def test_layout_lifetime_deleted_plot_invalidates_a_held_element(qapp):
    plot = QCustomPlot()
    rect = plot.plotLayout().element(0, 0)
    shiboken6.delete(plot)
    gc.collect()
    with pytest.raises(RuntimeError):
        rect.rect()


def test_layout_lifetime_refused_python_element_is_invalid(qapp):
    grid = QCPLayoutGrid()
    with pytest.warns(NeoQCP.MisuseWarning):
        QCustomPlot().legend().addElement(0, 0, grid)   # a legend takes its own rows only
    with pytest.raises(RuntimeError):
        grid.rect()
