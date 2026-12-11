"""Layout and legend bindings (coverage rows 4, 11, 13, 15, 19, 21, 26): the plot's layout grid, a plot's
inset layout, the legend's rows, and the lifetime of the layout elements a Python caller holds."""

import gc

import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, Qt
from PySide6.QtGui import QFont
from PySide6.QtTest import QTest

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
    legend.setVisible(True)   # a plot's legend starts hidden; a hidden one takes no click
    plot.resize(400, 300)
    plot.show()
    plot.replot()
    seen = []
    plot.legendClick.connect(lambda _legend, item, _event: seen.append(item))
    QTest.mouseClick(plot, Qt.LeftButton, Qt.NoModifier, legend.item(0).outerRect().center())
    assert seen, "the click reached no legend row"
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


def test_layout_readding_an_adopted_element_to_its_cell_is_refused(qapp):
    grid = QCPLayoutGrid()
    element = QCPLayoutGrid()
    grid.addElement(0, 0, element)
    with pytest.warns(NeoQCP.MisuseWarning):
        assert grid.addElement(0, 0, element) is None
    gc.collect()
    assert grid.element(0, 0) is element
    element.rect()


def test_layout_taking_an_element_another_plotless_layout_holds_is_refused(qapp):
    first = QCPLayoutGrid()
    element = QCPLayoutGrid()
    first.addElement(0, 0, element)
    second = QCPLayoutGrid()
    with pytest.warns(NeoQCP.MisuseWarning):
        assert second.addElement(0, 0, element) is None
    del second
    gc.collect()
    assert first.element(0, 0) is element


def test_layout_readd_element_to_a_second_layout_moves_it(qapp):
    layout = QCustomPlot().plotLayout()
    grid = layout.addElement(1, 0, QCPLayoutGrid())
    inner = layout.addElement(2, 0, QCPLayoutGrid())
    assert inner.addElement(0, 0, grid) is grid
    assert layout.element(1, 0) is None
    assert inner.element(0, 0) is grid


def test_layout_adding_the_same_element_twice_keeps_it_in_its_cell(qapp):
    layout = QCustomPlot().plotLayout()
    grid = layout.addElement(1, 0, QCPLayoutGrid())
    assert layout.addElement(1, 0, grid) is grid
    assert layout.element(1, 0) is grid


def test_layout_refuses_an_element_of_another_plot(qapp):
    layout = QCustomPlot().plotLayout()
    other_plot = QCustomPlot()
    other = other_plot.axisRect()
    with pytest.warns(NeoQCP.MisuseWarning):
        assert layout.addElement(1, 0, other) is None
    assert layout.element(1, 0) is None
    assert other_plot.axisRect() is other


def test_legend_add_item_none_is_a_misuse(qapp):
    legend = QCustomPlot().legend()
    legend.clearItems()
    with pytest.warns(NeoQCP.MisuseWarning):
        legend.addItem(None)
    assert legend.itemCount() == 0


def test_legend_add_item_of_another_plots_plottable_is_a_misuse(qapp):
    _plot, graph = plot_with_graph(qapp)
    other_legend = QCustomPlot().legend()
    other_legend.clearItems()
    with pytest.warns(NeoQCP.MisuseWarning):
        other_legend.addItem(graph)
    assert not other_legend.hasItemWithPlottable(graph)


def test_legend_row_raises_after_its_plottable_is_removed(qapp):
    plot, graph = plot_with_graph(qapp)
    legend = plot.legend()
    legend.clearItems()
    legend.addItem(graph)
    row = legend.item(0)
    plot.removePlottable(graph)
    run_deferred_deletes()
    run_deferred_deletes()
    with pytest.raises(RuntimeError):
        row.plottable()


def test_axis_rect_title_takes_a_style_by_keyword_and_by_position(qapp):
    plot = QCustomPlot()
    rect = plot.axisRect()
    style = QCPTextStyle(font=QFont("", 20))
    rect.setTitle("keyword", style=style)
    rect.setTitle("position", style)
    assert rect.titleStyle() == style


def test_legend_title_takes_a_style_by_keyword_and_by_position(qapp):
    plot = QCustomPlot()
    legend = plot.legend()
    style = QCPTextStyle(font=QFont("", 20))
    legend.setTitle("keyword", style=style)
    legend.setTitle("position", style)
    assert legend.titleStyle() == style


def test_title_rejects_a_wrong_style_and_none_keeps_the_stored_one(qapp):
    plot = QCustomPlot()
    big = QCPTextStyle(font=QFont("", 20))
    for owner in (plot.axisRect(), plot.legend()):
        before_title, before_style = owner.title(), owner.titleStyle()
        with pytest.raises(TypeError, match="style"):
            owner.setTitle("a", style=3)
        assert owner.title() == before_title
        assert owner.titleStyle() == before_style
        owner.setTitle("a", style=big)
        owner.setTitle("b", style=None)
        assert owner.title() == "b"
        assert owner.titleStyle() == big


def test_title_positional_without_a_style_keeps_the_stored_one(qapp):
    plot = QCustomPlot()
    big = QCPTextStyle(font=QFont("", 20))
    for owner in (plot.axisRect(), plot.legend()):
        owner.setTitle("a", big)
        owner.setTitle("b")
        assert owner.title() == "b"
        assert owner.titleStyle() == big
