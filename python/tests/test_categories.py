"""Category axes: names at integer positions, and the shortcuts that take names."""

import numpy as np
import pytest

import NeoQCP


@pytest.fixture
def rect(qapp):
    plot = NeoQCP.QCustomPlot()
    return plot.axisRect()


def test_set_categories_installs_a_category_ticker(rect):
    axis = rect.xAxis()
    axis.setCategories(["apple", "pear", "fig"])
    assert isinstance(axis.ticker(), NeoQCP.QCPAxisTickerCategory)
    assert axis.categories() == ["apple", "pear", "fig"]
    assert axis.range().lower == -0.5
    assert axis.range().upper == 2.5


def test_category_index_finds_a_name(rect):
    axis = rect.xAxis()
    axis.setCategories(["apple", "pear"])
    assert axis.categoryIndex("pear") == 1
    assert axis.categoryIndex("fig") == -1


def test_ticker_category_labels_indices():
    ticker = NeoQCP.QCPAxisTickerCategory()
    ticker.setCategories(["a", "b"])
    assert ticker.categories() == ["a", "b"]
    assert ticker.categoryIndex("b") == 1
    assert ticker.categoryName(0) == "a"


def test_bar_takes_category_names(rect):
    bars = rect.bar(["apple", "pear"], np.array([3.0, 5.0]))
    assert isinstance(bars, NeoQCP.QCPBars)
    assert bars.dataCount() == 2
    assert rect.xAxis().categories() == ["apple", "pear"]
    assert bars.at(0).key == 0.0
    assert bars.at(1).key == 1.0


def test_line_scatter_boxplot_take_category_names(rect):
    assert rect.line(["a", "b"], [1.0, 2.0]).dataCount() == 2
    assert rect.scatter(["a", "b"], np.array([1.0, 2.0])).dataCount() == 2
    box = rect.boxplot(["a", "b"], [[1.0, 2.0, 3.0], [2.0, 4.0]])
    assert box.dataCount() == 2


def test_categories_huge_range_is_clamped(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.resize(300, 200)
    plot.axisRect().xAxis().setCategories(["a", "b", "c"])
    plot.axisRect().xAxis().setRange(1e300, 1.5e300)
    plot.replot()
    assert plot.axisRect().xAxis().categories() == ["a", "b", "c"]


def test_unknown_names_are_appended(rect):
    rect.xAxis().setCategories(["apple", "pear"])
    bars = rect.bar(["pear", "fig"], [1.0, 2.0])
    assert rect.xAxis().categories() == ["apple", "pear", "fig"]
    assert [(row.key, row.value) for row in bars.rows()] == [(1.0, 1.0), (2.0, 2.0)]


@pytest.mark.parametrize("names", [[], (), np.array([], dtype=str)])
def test_categories_can_be_emptied(rect, names):
    rect.xAxis().setCategories(["a"])
    rect.xAxis().setCategories(names)
    assert rect.xAxis().categories() == []


def test_categories_take_an_array_of_strings(rect):
    names = np.array(["a", "b"])
    rect.xAxis().setCategories(names)
    assert rect.xAxis().categories() == ["a", "b"]
    assert rect.bar(names, [1.0, 2.0]).at(1).key == 1.0


@pytest.mark.parametrize("names", [[1, 2], ["a", 2], 3, "ab"])
def test_categories_must_be_strings(rect, names):
    with pytest.raises(TypeError):
        rect.xAxis().setCategories(names)
