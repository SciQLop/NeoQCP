"""The rows of bars, curves, candles, boxes and polar graphs, the errors of error bars and the values of a histogram:
set, added, removed and read back, directly and through the feed that a worker thread uses."""

import numpy as np
import pytest

import NeoQCP
from NeoQCP import MisuseWarning, QCustomPlot
from test_data_feed import in_a_thread, run_queued_calls

MEMBERS = {
    "QCPBars": ["key", "value"],
    "QCPCurve": ["t", "key", "value"],
    "QCPFinancial": ["key", "open", "high", "low", "close"],
    "QCPStatisticalBox": ["key", "minimum", "lowerQuartile", "median", "upperQuartile", "maximum"],
    "QCPPolarGraph": ["key", "value"],
}
ROWS = {name: getattr(NeoQCP, "QCPGraphData" if name == "QCPPolarGraph" else name + "Data") for name in MEMBERS}


def as_tuples(plottable):
    members = MEMBERS[type(plottable).__name__]
    return [tuple(getattr(row, member) for member in members) for row in plottable.rows()]


@pytest.fixture(params=MEMBERS)
def plottable(request, qapp):
    return getattr(NeoQCP, request.param)()


@pytest.fixture(params=["direct", "feed"])
def data(request, qapp):
    """Calls a data method of a plottable, directly or through its feed on another thread."""
    def direct(plottable, method, *args, **kwargs):
        getattr(plottable, method)(*args, **kwargs)

    def through_the_feed(plottable, method, *args, **kwargs):
        feed = plottable.feed()
        error = in_a_thread(lambda: getattr(feed, method)(*args, **kwargs))
        run_queued_calls(qapp)
        if error:
            raise error

    return {"direct": direct, "feed": through_the_feed}[request.param]


def test_rows_are_set_added_removed_and_read(plottable, data):
    width = len(MEMBERS[type(plottable).__name__])
    row = lambda key: (float(key),) + tuple(key + 0.1 * i for i in range(1, width))
    columns = lambda *keys: [np.array(column) for column in zip(*map(row, keys))]

    data(plottable, "setData", *columns(3, 1))
    assert as_tuples(plottable) == [row(1), row(3)]              # sorted by key
    data(plottable, "addData", *columns(2, 5))
    data(plottable, "addData", *row(4))                          # one row, as numbers
    assert as_tuples(plottable) == [row(1), row(2), row(3), row(4), row(5)]
    data(plottable, "removeDataBefore", 2)
    data(plottable, "removeDataAfter", 4)
    data(plottable, "removeData", 3, 3)
    assert as_tuples(plottable) == [row(2), row(4)]
    assert plottable.dataCount() == 2


def test_row_objects_go_in_and_come_out(plottable, data):
    Row = ROWS[type(plottable).__name__]
    width = len(MEMBERS[type(plottable).__name__])
    rows = [Row(*(float(key + i) for i in range(width))) for key in (1, 2)]
    data(plottable, "setData", rows)
    data(plottable, "addData", plottable.rows())
    assert plottable.dataCount() == 4
    assert plottable.at(0).sortKey() == plottable.at(1).sortKey() == 1.0
    assert plottable.at(100).sortKey() == 2.0                    # outside: the nearest one


def test_bad_rows_are_refused(plottable, data):
    width = len(MEMBERS[type(plottable).__name__])
    with pytest.raises(ValueError, match="equal length"):
        data(plottable, "setData", *([[1.0, 2.0]] * (width - 1)), [1.0])
    with pytest.raises(TypeError):
        data(plottable, "setData", *(["ab"] * width))
    with pytest.raises(TypeError):
        data(plottable, "addData", 1.0, *([[1.0]] * (width - 1)))
    assert plottable.dataCount() == 0


def test_a_key_that_is_not_finite_is_refused(plottable):
    width = len(MEMBERS[type(plottable).__name__])
    with pytest.warns(MisuseWarning, match="finite"):
        plottable.addData(float("nan"), *([1.0] * (width - 1)))
    assert plottable.dataCount() == 0


def test_a_curve_counts_its_parameter(qapp, data):
    curve = NeoQCP.QCPCurve()
    data(curve, "setData", [5.0, 4.0], [1.0, 2.0])
    data(curve, "addData", [3.0], [3.0])
    data(curve, "addData", 2.0, 4.0)
    assert as_tuples(curve) == [(0, 5, 1), (1, 4, 2), (2, 3, 3), (3, 2, 4)]


def test_outliers_belong_to_one_box(qapp, data):
    boxes = NeoQCP.QCPStatisticalBox()
    data(boxes, "addData", 1, 0, 1, 2, 3, 4, [9.0, -9.0])
    assert boxes.outliers(1.0) == [9.0, -9.0]
    with pytest.raises(ValueError, match="one box"):
        data(boxes, "addData", *([[2.0, 3.0]] * 6), [9.0])
    assert boxes.dataCount() == 1


def test_the_errors_of_a_rolling_window(qapp, data):
    errors = NeoQCP.QCPErrorBars()
    data(errors, "setData", [1.0, 2.0], [3.0, 4.0])
    data(errors, "addData", 5.0)
    data(errors, "addData", [6.0], [7.0])
    data(errors, "removeFirst", 1)
    assert [(errors.at(i).errorMinus, errors.at(i).errorPlus) for i in range(errors.dataCount())] == [
        (2.0, 4.0), (5.0, 5.0), (6.0, 7.0)]


def counted(qtbot, histogram, change):
    with qtbot.waitSignal(histogram.dataCommitted, timeout=5000):
        change()
    return [sum(heights) for heights in histogram.histogram().heights()]


def test_a_histogram_counts_what_it_is_given(qtbot, qapp, data):
    plot = QCustomPlot()
    histogram = NeoQCP.QCPHistogram()
    plot.add(histogram)
    count = lambda method, *args: counted(qtbot, histogram, lambda: data(histogram, method, *args))
    assert count("setData", np.arange(5.0)) == [5]
    assert count("addData", 2.0) == [6]
    assert count("addData", np.array([1.0, 3.0], dtype=np.float32)) == [8]
    assert count("removeFirst", 3) == [5]
    assert count("setData", np.zeros((4, 2))) == [4, 4]          # one histogram per column
    assert count("addData", [[1.0], [2.0]]) == [5, 5]
    bins = histogram.histogram()
    assert len(bins.edges()) == bins.binCount() + 1
    assert bins.counted() == [5, 5]
    with pytest.raises(ValueError, match="equal length"):
        data(histogram, "setData", [[1.0, 2.0], [1.0]])


def test_intervals_are_fed(qapp):
    plot = QCustomPlot()
    intervals = plot.axisRect().intervals([0.0], [1.0])
    feed = intervals.feed()
    assert in_a_thread(lambda: feed.setData([0.0, 1.0, 2.0], [1.0, 2.0, 3.0])) is None
    run_queued_calls(qapp)
    assert intervals.rowCount() == 3
    assert isinstance(in_a_thread(lambda: feed.setData([0.0, 1.0], [1.0])), ValueError)


def test_interval_data_calls_reach_the_plottable(qapp):
    plot = QCustomPlot()
    intervals = plot.axisRect().intervals([0.0], [1.0], ids=[7])

    feed = intervals.feed()

    def calls():
        feed.addData([10.0], [11.0], ids=[8])
        feed.removeDataBefore(5.0)
        feed.removeDataAfter(20.0)
        feed.addData([20.0], [21.0], ids=[9])
        feed.removeData(20.0, 20.0)
        feed.clearData()
        feed.addData([10.0], [11.0], ids=[8])

    assert in_a_thread(calls) is None
    run_queued_calls(qapp)
    assert intervals.rowCount() == 1
    assert isinstance(in_a_thread(lambda: feed.addData([5.0], [2.0])), ValueError)


def test_a_feed_outlives_its_plottable(qapp):
    bars = NeoQCP.QCPBars()
    feed = bars.feed()
    assert feed.connected()
    assert isinstance(feed, NeoQCP.QCPDataFeed)
    del bars
    assert not feed.connected()
    assert in_a_thread(lambda: feed.addData(1.0, 1.0)) is None
    run_queued_calls(qapp)


def test_a_python_plot_type_has_the_data_calls(qapp, data):
    class Points(NeoQCP.QCPGraphPlottable1D):
        def draw(self, context):
            pass

        def drawLegendIcon(self, context):
            pass

    points = Points([1.0], [1.0])
    data(points, "addData", [2.0, 3.0], [2.0, 3.0])
    data(points, "removeDataBefore", 2.0)
    assert [(row.key, row.value) for row in points.rows()] == [(2.0, 2.0), (3.0, 3.0)]
