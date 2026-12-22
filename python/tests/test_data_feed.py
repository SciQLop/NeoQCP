"""graph.feed() and histogram.feed(): a worker thread sends data, the plot's thread shows it."""

import os
import subprocess
import sys
import textwrap
import threading
import weakref

import numpy as np
import pytest
import shiboken6

import NeoQCP
from NeoQCP import MisuseWarning, QCustomPlot


def in_a_thread(work):
    """Runs \a work on another thread and returns the exception it raised, or None."""
    raised = []

    def run():
        try:
            work()
        except Exception as error:
            raised.append(error)

    thread = threading.Thread(target=run)
    thread.start()
    thread.join()
    return raised[0] if raised else None


def rows_of(graph):
    return [[graph.componentValueAt(c, i) for c in range(graph.componentCount())] for i in range(graph.dataCount())]


@pytest.fixture
def plot(qapp):
    return QCustomPlot()


@pytest.fixture
def graph(plot):
    return plot.axisRect().line([0.0], [0.0])


@pytest.fixture
def histogram(plot):
    return plot.axisRect().histogram2D([0.0, 1.0], [0.0, 1.0], keyBins=2, valueBins=2)


def key_span(histogram):
    histogram.rescaleKeyAxis()
    span = histogram.keyAxis().range()
    return span.lower, span.upper


def test_a_thread_feeds_a_graph(qapp, graph):
    feed = graph.feed()

    def work():
        feed.setData(np.arange(3.0), np.array([1.0, 2.0, 3.0]))
        feed.addData(np.array([3.0, 4.0]), np.array([4.0, 5.0]))
        feed.addData(5.0, 6.0)

    assert in_a_thread(work) is None
    assert graph.dataCount() == 1                           # nothing changed before the event loop ran
    qapp.processEvents()
    assert rows_of(graph) == [[1.0], [2.0], [3.0], [4.0], [5.0], [6.0]]


def test_a_fed_array_is_read_in_place(qapp, graph):
    feed = graph.feed()
    values = np.array([1.0, 2.0, 3.0])
    alive = weakref.ref(values)
    assert in_a_thread(lambda: feed.setData(np.arange(3.0), values)) is None
    qapp.processEvents()
    del values
    assert alive() is not None                              # the graph's source holds it: a view, not a copy
    assert in_a_thread(lambda: feed.addData(np.array([3.0]), np.array([4.0]))) is None
    qapp.processEvents()
    assert rows_of(graph) == [[1.0], [2.0], [3.0], [4.0]]


def test_unsorted_keys_are_copied_and_sorted(qapp, graph):
    feed = graph.feed()
    assert in_a_thread(lambda: feed.setData(np.array([2.0, 0.0, 1.0]), np.array([20.0, 0.0, 10.0]))) is None
    qapp.processEvents()
    assert rows_of(graph) == [[0.0], [10.0], [20.0]]


@pytest.mark.parametrize("columns", [np.array([[3.0, 30.0], [4.0, 40.0]]),           # one component per column
                                     [np.array([3.0, 4.0]), np.array([30.0, 40.0])],
                                     ([3, 4], [30, 40])])
def test_a_block_of_several_components_is_appended(qapp, plot, columns):
    graph = plot.axisRect().line(np.arange(1.0), np.array([[2.0, 20.0]]))
    feed = graph.feed()
    assert in_a_thread(lambda: feed.addData(np.array([1.0, 2.0]), columns)) is None
    assert in_a_thread(lambda: feed.addData(3.0, [5.0, 50.0])) is None
    qapp.processEvents()
    assert rows_of(graph) == [[2.0, 20.0], [3.0, 30.0], [4.0, 40.0], [5.0, 50.0]]


@pytest.mark.parametrize("remove, left", [(lambda feed: feed.removeDataBefore(2.0), [2.0, 3.0, 4.0]),
                                          (lambda feed: feed.removeDataAfter(2.0), [0.0, 1.0, 2.0]),
                                          (lambda feed: feed.removeData(1.0, 3.0), [0.0, 4.0])])
def test_rows_are_removed_from_a_viewed_array(qapp, plot, remove, left):
    numbers = np.arange(5.0)
    graph = plot.axisRect().line(numbers, numbers)
    feed = graph.feed()
    assert in_a_thread(lambda: remove(feed)) is None
    qapp.processEvents()
    assert [row[0] for row in rows_of(graph)] == left
    assert numbers.tolist() == [0.0, 1.0, 2.0, 3.0, 4.0]


@pytest.mark.parametrize("call", ["setData", "addData"])
@pytest.mark.parametrize("keys, values, error", [("ab", "cd", TypeError), (["a"], ["b"], TypeError),
                                                 (np.arange(2.0), ["a", "b"], TypeError),
                                                 (np.arange(3.0), np.arange(2.0), ValueError),
                                                 (np.arange(3.0), np.ones((2, 2)), ValueError)])
def test_bad_input_raises_in_the_worker(qapp, graph, call, keys, values, error):
    feed = graph.feed()
    assert isinstance(in_a_thread(lambda: getattr(feed, call)(keys, values)), error)
    qapp.processEvents()
    assert rows_of(graph) == [[0.0]]


@pytest.mark.parametrize("keys, values, error", [(np.arange(2.0), [[1.0, 2.0], ["a", "b"]], TypeError),
                                                 (np.arange(2.0), [[1.0, 2.0], [1.0]], ValueError),
                                                 (1.0, "a", TypeError), (1.0, True, TypeError),
                                                 (1.0, 10**400, OverflowError), (10**400, 1.0, OverflowError)])
def test_a_bad_append_raises_in_the_worker(qapp, graph, keys, values, error):
    feed = graph.feed()
    assert isinstance(in_a_thread(lambda: feed.addData(keys, values)), error)
    qapp.processEvents()
    assert rows_of(graph) == [[0.0]]


def test_an_append_the_graph_refuses_is_reported_on_the_plots_thread(qapp, graph, recwarn):
    feed = graph.feed()
    assert in_a_thread(lambda: feed.addData(float("inf"), 1.0)) is None
    assert not recwarn
    with pytest.warns(MisuseWarning, match="QCPGraphFeed.*addData.*keys must be finite"):
        qapp.processEvents()
    assert rows_of(graph) == [[0.0]]


def test_a_slot_may_delete_the_plot_during_an_append_to_a_viewed_array(qapp, plot, recwarn):
    numbers = np.arange(5.0)
    graph = plot.axisRect().line(numbers, numbers)
    feed = graph.feed()
    graph.dataCommitted.connect(lambda: shiboken6.isValid(plot) and shiboken6.delete(plot))
    feed.addData(5.0, 5.0)
    qapp.processEvents()
    assert not shiboken6.isValid(plot)
    assert not feed.connected()
    assert not recwarn                                      # the append did not go on with a deleted graph


def test_a_removed_graph_disconnects(qapp, plot, graph, recwarn):
    feed = graph.feed()
    assert feed.connected()
    plot.removePlottable(graph)
    assert not feed.connected()
    assert in_a_thread(lambda: feed.addData(np.arange(2.0), np.arange(2.0))) is None
    qapp.processEvents()
    assert not recwarn


def test_a_thread_feeds_a_histogram(qapp, plot, histogram):
    feed = histogram.feed()
    assert in_a_thread(lambda: feed.setData(np.array([5.0, 9.0, 7.0]), np.array([1, 2, 3]))) is None
    assert key_span(histogram) == (0.0, 1.0)
    qapp.processEvents()
    assert key_span(histogram) == (5.0, 9.0)
    plot.removePlottable(histogram)
    assert not feed.connected()
    assert in_a_thread(lambda: feed.setData(np.arange(2.0), np.arange(2.0))) is None


@pytest.mark.parametrize("keys, values, error", [("ab", "cd", TypeError), (np.arange(3.0), np.arange(2.0), ValueError)])
def test_bad_samples_raise_in_the_worker(qapp, histogram, keys, values, error):
    feed = histogram.feed()
    assert isinstance(in_a_thread(lambda: feed.setData(keys, values)), error)
    qapp.processEvents()
    assert key_span(histogram) == (0.0, 1.0)


@pytest.mark.parametrize("call", [lambda: NeoQCP.QCPGraphFeed().setData(np.arange(2.0), np.arange(2.0)),
                                  lambda: NeoQCP.QCPGraphFeed().setData([1.0, 0.0], [0.0, 1.0]),
                                  lambda: NeoQCP.QCPGraphFeed().addData(np.arange(2.0), np.arange(2.0)),
                                  lambda: NeoQCP.QCPGraphFeed().addData(1.0, 1.0),
                                  lambda: NeoQCP.QCPGraphFeed().removeDataBefore(1.0),
                                  lambda: NeoQCP.QCPGraphFeed().removeDataAfter(1.0),
                                  lambda: NeoQCP.QCPGraphFeed().removeData(1.0, 2.0),
                                  lambda: NeoQCP.QCPHistogram2DFeed().setData(np.arange(2.0), np.arange(2.0))])
def test_a_feed_made_without_a_plottable_reports_every_call(qapp, call):
    with pytest.warns(MisuseWarning, match="names no plottable"):
        call()


@pytest.mark.parametrize("name", ["QCPGraphFeed", "QCPHistogram2DFeed"])
def test_a_feed_made_without_a_plottable_is_not_connected(name):
    assert not getattr(NeoQCP, name)().connected()


@pytest.mark.parametrize("part", ["graph", "histogram"])
def test_a_copied_feed_reaches_the_same_plottable_and_may_die_on_a_worker(qapp, request, part):
    feeds = [request.getfixturevalue(part).feed()]
    copies = [type(feeds[0])(feeds[0]), feeds[0].__copy__()]
    feeds.clear()
    assert all(copy.connected() for copy in copies)
    assert in_a_thread(lambda: [copy.setData(np.arange(2.0), np.arange(2.0)) for copy in copies]) is None
    assert in_a_thread(copies.clear) is None                # the calls are still queued
    qapp.processEvents()


def run_script(script, timeout):
    package_parent = os.path.dirname(os.path.dirname(NeoQCP.__file__))
    return subprocess.run([sys.executable, "-X", "faulthandler", "-c", textwrap.dedent(script), package_parent],
                          capture_output=True, text=True, timeout=timeout,
                          env={**os.environ, "QT_QPA_PLATFORM": "offscreen"})


# The plot dies inside the Qt loop, which runs without the GIL: closing the feed frees the queued arrays, each
# taking the GIL, while the worker holds the GIL and asks for the queue's lock. Freed under that lock, the two
# threads wait for each other for good. shiboken6.delete would hold the GIL and prove nothing, and a plain
# processEvents() leaves a deferred delete alone, so an event loop runs until the plot is gone. The worker rests
# between calls until then: at full speed it queues calls faster than the plot's thread, which waits for the GIL
# at each array it frees, can run them.
DELETED_WHILE_FED = """
    import sys, threading, time
    sys.path.insert(0, sys.argv[1])
    import numpy as np
    from PySide6.QtCore import QEventLoop
    from PySide6.QtWidgets import QApplication
    app = QApplication([])
    import NeoQCP

    def feed_until_disconnected(feed, sent, at_full_speed):
        while feed.connected():
            feed.setData(np.arange(100.0), np.arange(100.0))
            feed.addData(np.arange(100.0, 110.0), np.arange(10.0))
            sent.set()
            if not at_full_speed.is_set():
                time.sleep(0.001)

    for _ in range(12):
        plot = NeoQCP.QCustomPlot()
        sent, at_full_speed = threading.Event(), threading.Event()
        graph = plot.axisRect().line([0.0], [0.0])
        worker = threading.Thread(target=feed_until_disconnected, args=(graph.feed(), sent, at_full_speed))
        worker.start()
        sent.wait()
        for _ in range(5):
            app.processEvents()
        assert graph.dataCount() > 1
        gone = QEventLoop()
        plot.destroyed.connect(gone.quit)
        at_full_speed.set()
        plot.deleteLater()
        gone.exec()
        worker.join()
    print("done")
"""


def test_feeding_while_the_plot_is_deleted():
    result = run_script(DELETED_WHILE_FED, timeout=90)
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-1500:])
    assert result.stdout.strip() == "done"
    assert "Warning" not in result.stderr


# The calls are still queued when the interpreter ends: the plot and its queue go with it, or are left alone.
EXIT_WITH_QUEUED_CALLS = """
    import sys, threading
    sys.path.insert(0, sys.argv[1])
    import numpy as np
    from PySide6.QtWidgets import QApplication
    app = QApplication([])
    import NeoQCP
    plot = NeoQCP.QCustomPlot()
    feed = plot.axisRect().line([0.0], [0.0]).feed()
    worker = threading.Thread(target=lambda: [feed.setData(np.arange(9.0), np.arange(9.0)) for _ in range(100)])
    worker.start()
    worker.join()
    print("done")
"""


def test_exit_with_queued_calls_is_clean():
    result = run_script(EXIT_WITH_QUEUED_CALLS, timeout=60)
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-1500:])
    assert result.stdout.strip() == "done"
