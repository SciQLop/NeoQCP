"""Violins: one Gaussian density per key, computed from the row's samples."""

import numpy as np
import pytest

import NeoQCP
from NeoQCP import QCPViolin, QCPViolinData, QCustomPlot


@pytest.fixture
def rect(qapp):
    plot = QCustomPlot()
    return plot.axisRect()


def test_violin_shortcut_takes_keys_and_samples(rect):
    violin = rect.violin([0.0, 1.0], [np.array([1.0, 2.0, 3.0, 4.0, 5.0]),
                                       np.array([10.0, 12.0, 14.0])],
                         width=0.6, median=True, quartiles=False, name="spread")
    assert isinstance(violin, QCPViolin)
    assert violin.dataCount() == 2
    row = violin.at(0)
    assert isinstance(row, QCPViolinData)
    assert row.median == 3.0
    assert row.minimum == 1.0
    assert row.maximum == 5.0
    assert violin.width() == 0.6
    assert violin.quartiles() is False
    assert len(violin.densityAt(0)) == 128


def test_violin_bandwidth(rect):
    violin = rect.violin([0.0], [np.array([1.0, 2.0, 3.0])])
    assert violin.bandwidth() is None
    scott = violin.densityAt(0)
    violin.setBandwidth(0.2)
    assert violin.bandwidth() == 0.2
    assert violin.densityAt(0) != scott
    violin.setBandwidth(None)
    assert violin.bandwidth() is None


def test_violin_names_use_the_category_axis(rect):
    violin = rect.violin(["alpha", "beta"], [[1.0, 2.0], [3.0, 4.0]])
    assert violin.dataCount() == 2
    assert rect.xAxis().categories() == ["alpha", "beta"]
    assert violin.at(1).key == 1.0


def test_violin_data_calls_and_feed(rect, qapp):
    violin = QCPViolin()
    violin.setData([0.0, 1.0], [[1.0, 2.0, 3.0], [4.0, 5.0]])
    assert violin.dataCount() == 2
    violin.addData([2.0], [[6.0, 7.0]])
    assert violin.dataCount() == 3
    violin.removeDataBefore(1.0)
    assert violin.dataCount() == 2
    feed = violin.feed()
    feed.setData([0.0], [[2.0, 4.0, 6.0]])
    for _ in range(20):
        qapp.processEvents()
    assert violin.dataCount() == 1
    assert violin.at(0).median == 4.0


def test_violin_duplicate_keys_keep_their_densities(rect):
    violin = rect.violin([0.0, 0.0], [[1.0, 2.0, 3.0], [10.0, 12.0, 14.0]])
    assert violin.dataCount() == 2
    assert violin.densityAt(0) != violin.densityAt(1)
    violin.addData([0.0], [[100.0, 102.0, 104.0]])
    assert violin.dataCount() == 3
    assert violin.densityAt(2) != violin.densityAt(0)
    assert violin.densityAt(2) != violin.densityAt(1)


def test_violin_bad_sample_count_raises(rect):
    with pytest.raises(ValueError):
        rect.violin([0.0, 1.0], [[1.0, 2.0]])


def test_violin_legend_row(rect):
    plot = QCustomPlot()
    violin = plot.axisRect().violin([0.0], [[1.0, 2.0, 3.0]], name="spread")
    legend = plot.legend()
    rows = [legend.item(i) for i in range(legend.itemCount())
            if isinstance(legend.item(i), NeoQCP.QCPPlottableLegendItem)]
    assert any(row.plottable() == violin for row in rows)


def test_violin_data_calls_need_one_list_per_key(rect):
    violin = rect.violin([0.0], [[1.0, 2.0, 3.0]])
    for call in (rect.violin, violin.setData, violin.addData, violin.feed().setData):
        with pytest.raises(ValueError):
            call([1.0, 2.0], [[1.0, 2.0, 3.0]])
