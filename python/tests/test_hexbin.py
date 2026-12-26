"""Hexagonal bins: scattered points coloured by count or by the mean of a third column."""

import numpy as np
import pytest

from NeoQCP import QCPColorGradient, QCPHexbin, QCustomPlot
from test_data_feed import in_a_thread, run_queued_calls, wait_until


@pytest.fixture
def rect(qapp):
    plot = QCustomPlot()
    plot.xAxis.setRange(0.0, 10.0)
    plot.yAxis.setRange(0.0, 10.0)
    return plot.axisRect()


def test_hexbin_shortcut_takes_arrays(rect):
    x = np.array([1.0, 1.1, 2.0, 8.0])
    y = np.array([1.0, 1.2, 2.0, 8.0])
    values = np.array([1.0, 3.0, 2.0, 9.0])
    bins = rect.hexbin(x, y, values=values, columns=12, minimumCount=1, name="bins")
    assert isinstance(bins, QCPHexbin)
    assert bins.name() == "bins"
    assert bins.columns() == 12
    assert bins.minimumCount() == 1


def test_hexbin_set_data_replaces_the_samples(rect):
    bins = rect.hexbin(np.array([1.0, 2.0]), np.array([1.0, 2.0]), columns=8)
    bins.setData(np.array([5.0, 5.1, 5.2]), np.array([5.0, 5.1, 5.2]))
    bins.rescaleDataRange(True)
    assert bins.columns() == 8


def test_hexbin_bad_lengths_raise(rect):
    with pytest.raises(ValueError):
        rect.hexbin([0.0, 1.0], [0.0])


def test_hexbin_bad_options_raise(rect):
    with pytest.raises(ValueError):
        rect.hexbin([0.0, 1.0], [0.0, 1.0], columns=0)


def test_hexbin_feed_sends_samples_from_a_thread(rect, qapp):
    bins = rect.hexbin(np.array([1.0, 2.0]), np.array([1.0, 2.0]), columns=8)
    feed = bins.feed()
    assert feed.connected()
    error = in_a_thread(lambda: feed.setData(
        np.array([1.0, 8.0]), np.array([1.0, 8.0]), np.array([10.0, 20.0])))
    assert error is None
    run_queued_calls(qapp)
    bins.rescaleDataRange(True)
    wait_until(qapp, lambda: not bins.busy() and bins.dataRange().upper == 20.0)
    assert bins.dataRange().lower == 10.0


def test_hexbin_shortcut_takes_a_gradient(rect):
    bins = rect.hexbin([1.0, 2.0], [1.0, 2.0], gradient=QCPColorGradient.gpHot)
    assert bins.gradient() == QCPColorGradient(QCPColorGradient.gpHot)


@pytest.mark.parametrize("wrong", [3.5, 3, "hot", object()])
def test_a_wrong_gradient_is_a_type_error(rect, wrong):
    with pytest.raises(TypeError):
        rect.hexbin([1.0, 2.0], [1.0, 2.0], gradient=wrong)
    with pytest.raises(TypeError):
        rect.colorMap([1, 2], [1, 2], [[1, 2], [3, 4]], gradient=wrong)
