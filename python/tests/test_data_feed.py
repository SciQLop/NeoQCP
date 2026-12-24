"""graph.feed() and histogram.feed(): a worker thread sends data, the plot's thread shows it. QCPGraph.addData reads
its arguments as the graph's feed does, so its cases are here too."""

import os
import subprocess
import sys
import textwrap
import threading
import time
import weakref
from collections import deque
from decimal import Decimal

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


def run_queued_calls(qapp):
    """A slow machine may need several turns of the event loop for a few calls."""
    for _ in range(20):
        qapp.processEvents()


@pytest.fixture(params=["graph", "feed"])
def add_data(request, qapp):
    """addData on a graph, directly or through its feed on another thread, with the queued call run."""
    def on_the_graph(graph, *args, **kwargs):
        graph.addData(*args, **kwargs)

    def through_the_feed(graph, *args, **kwargs):
        feed = graph.feed()
        error = in_a_thread(lambda: feed.addData(*args, **kwargs))
        run_queued_calls(qapp)
        if error:
            raise error

    return {"graph": on_the_graph, "feed": through_the_feed}[request.param]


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
    run_queued_calls(qapp)
    assert rows_of(graph) == [[1.0], [2.0], [3.0], [4.0], [5.0], [6.0]]


def test_a_fed_array_is_read_in_place(qapp, graph):
    feed = graph.feed()
    values = np.array([1.0, 2.0, 3.0])
    alive = weakref.ref(values)
    assert in_a_thread(lambda: feed.setData(np.arange(3.0), values)) is None
    run_queued_calls(qapp)
    del values
    assert alive() is not None                              # the graph's source holds it: a view, not a copy
    assert in_a_thread(lambda: feed.addData(np.array([3.0]), np.array([4.0]))) is None
    run_queued_calls(qapp)
    assert rows_of(graph) == [[1.0], [2.0], [3.0], [4.0]]


# Too many rows to be moved by the append that finds no room: the first append waits for a worker's copy.
@pytest.mark.parametrize("shuffled", [False, True], ids=["a viewed array", "the graph's own data"])
def test_a_stream_into_a_big_graph_arrives_whole(qapp, graph, shuffled):
    rows, batches, batch_rows = 300_000, 20, 1000
    feed = graph.feed()
    freed = []

    def tracked(array, name):
        weakref.finalize(array, freed.append, name)
        return array

    def work():
        keys = np.arange(float(rows))
        if shuffled:
            keys[[0, 1]] = keys[[1, 0]]
        feed.setData(keys, tracked(keys.copy(), "first"))
        for batch in range(batches):
            block = np.arange(rows + batch * batch_rows, rows + (batch + 1) * batch_rows, dtype=float)
            feed.addData(block, tracked(block.copy(), batch))

    assert in_a_thread(work) is None
    everything = rows + batches * batch_rows
    deadline = time.monotonic() + 30
    while graph.dataCount() < everything and time.monotonic() < deadline:
        qapp.processEvents()
    run_queued_calls(qapp)
    assert graph.dataCount() == everything
    around_the_blocks = [0, rows - 1, *range(rows, everything, batch_rows // 2), everything - 1]
    assert [graph.componentValueAt(0, i) for i in around_the_blocks] == around_the_blocks
    while len(freed) < batches + 1 and time.monotonic() < deadline:     # a worker's job may still view the first
        qapp.processEvents()
    assert sorted(freed, key=str) == sorted(["first", *range(batches)], key=str)


# The copy of so many rows takes far longer than one pass over the events.
@pytest.mark.parametrize("direct", [False, True], ids=["feed", "graph"])
@pytest.mark.parametrize("viewed", [False, True], ids=["the graph's own data", "a viewed array"])
def test_only_an_append_of_a_feed_waits_for_room(qapp, plot, direct, viewed):
    rows = 3_000_000
    keys = np.arange(float(rows))
    if not viewed:
        keys[[0, 1]] = keys[[1, 0]]
    graph = plot.axisRect().line(keys, keys)
    deadline = time.monotonic() + 30
    while graph.busy() and time.monotonic() < deadline:
        qapp.processEvents()
    (graph if direct else graph.feed()).addData(np.array([float(rows)]), np.array([7.0]))
    if not direct:
        qapp.processEvents()
    assert graph.dataCount() == rows + direct
    while graph.dataCount() == rows and time.monotonic() < deadline:
        qapp.processEvents()
    assert graph.dataCount() == rows + 1
    assert graph.componentValueAt(0, rows) == 7.0


# The first append copies the viewed array into the graph, waits, and only then lets dataCommitted out.
@pytest.mark.parametrize("edit, count, first_values, last_values", [
    (lambda graph: shiboken6.delete(graph), None, None, None),
    (lambda graph: graph.addData(300_000.0, -3.0), 300_004,
     [0.0, 1.0], [299_999.0, -3.0, -1.0, -1.5, -2.0]),
    (lambda graph: graph.setData(np.array([0.0, 1.0]), np.array([5.0, 6.0])), 5,
     [5.0, 6.0], [5.0, 6.0, -1.0, -1.5, -2.0])],
    ids=["deletes the graph", "appends", "sets new data"])
def test_a_slot_acts_while_the_first_append_waits(qapp, plot, recwarn, edit, count, first_values,
                                                       last_values):
    freed = []

    def tracked(array, name):
        weakref.finalize(array, freed.append, name)
        return array

    numbers = tracked(np.arange(300_000.0), "viewed")
    graph = plot.axisRect().line(numbers, numbers)
    del numbers
    deadline = time.monotonic() + 30
    while graph.busy() and time.monotonic() < deadline:
        qapp.processEvents()
    feed = graph.feed()
    rows_seen = []

    def act():
        if not rows_seen:
            rows_seen.append(graph.dataCount())
            edit(graph)

    graph.dataCommitted.connect(act)

    def work():
        feed.addData(np.array([300_000.0, 300_000.0]), tracked(np.array([-1.0, -1.5]), "first"))
        feed.addData(np.array([300_000.0]), tracked(np.array([-2.0]), "second"))

    assert in_a_thread(work) is None
    while (not rows_seen or len(freed) < 3) and time.monotonic() < deadline:
        qapp.processEvents()
    run_queued_calls(qapp)
    assert rows_seen == [300_000]                           # copied, and nothing appended yet
    assert sorted(freed) == ["first", "second", "viewed"]
    assert not recwarn
    if count is None:
        assert not shiboken6.isValid(graph)
        assert not feed.connected()
        return
    while graph.dataCount() < count and time.monotonic() < deadline:
        qapp.processEvents()
    run_queued_calls(qapp)
    assert graph.dataCount() == count
    assert [graph.componentValueAt(0, i) for i in range(2)] == first_values
    assert [graph.componentValueAt(0, i) for i in range(count - 5, count)] == last_values


def test_unsorted_keys_are_copied_and_sorted(qapp, graph):
    feed = graph.feed()
    assert in_a_thread(lambda: feed.setData(np.array([2.0, 0.0, 1.0]), np.array([20.0, 0.0, 10.0]))) is None
    run_queued_calls(qapp)
    assert rows_of(graph) == [[0.0], [10.0], [20.0]]


@pytest.mark.parametrize("columns", [np.array([[3.0, 30.0], [4.0, 40.0]]),           # one component per column
                                     [np.array([3.0, 4.0]), np.array([30.0, 40.0])],
                                     ([3, 4], [30, 40]),
                                     deque([np.array([3.0, 4.0]), deque([30.0, 40.0])])])
def test_a_block_of_several_components_is_appended(plot, add_data, columns):
    graph = plot.axisRect().line(np.arange(1.0), np.array([[2.0, 20.0]]))
    add_data(graph, np.array([1.0, 2.0]), columns)
    add_data(graph, 3.0, [5.0, 50.0])
    assert rows_of(graph) == [[2.0, 20.0], [3.0, 30.0], [4.0, 40.0], [5.0, 50.0]]


@pytest.mark.parametrize("make_arguments, added", [
    (lambda: (np.array([1.0, 2.0]), np.array([3, 4])), [3.0, 4.0]),
    (lambda: (np.array([1.0]), np.array([3.0])), [3.0]),
    (lambda: ([1, 2], [3, 4]), [3.0, 4.0]),
    (lambda: ((k for k in (1.0, 2.0)), (v for v in (3.0, 4.0))), [3.0, 4.0]),
    (lambda: ([], []), []),
    (lambda: (np.array([]), np.array([])), []),
    (lambda: (np.float32(1.0), 3.0), [3.0]),
    (lambda: (np.array(1.0), np.array(3.0)), [3.0]),
    (lambda: (np.int64(1), [3.0]), [3.0]),
    (lambda: (Decimal(1), 3.0), [3.0])],
    ids=["arrays", "arrays of one", "lists", "generators", "empty lists", "empty arrays", "numpy scalar key", "0-d key",
         "integer key", "decimal key"])
def test_the_forms_an_append_takes(graph, add_data, recwarn, make_arguments, added):
    add_data(graph, *make_arguments())
    assert [row[0] for row in rows_of(graph)] == [0.0, *added]
    assert not recwarn


@pytest.mark.parametrize("args, kwargs", [((True,), {}), ((), {"alreadySorted": True})])
def test_an_append_takes_already_sorted_by_position_and_by_name(graph, add_data, args, kwargs):
    add_data(graph, np.array([1.0, 2.0]), np.array([3.0, 4.0]), *args, **kwargs)
    assert rows_of(graph) == [[0.0], [3.0], [4.0]]


@pytest.mark.parametrize("remove, left", [(lambda feed: feed.removeDataBefore(2.0), [2.0, 3.0, 4.0]),
                                          (lambda feed: feed.removeDataAfter(2.0), [0.0, 1.0, 2.0]),
                                          (lambda feed: feed.removeData(1.0, 3.0), [0.0, 4.0])])
def test_rows_are_removed_from_a_viewed_array(qapp, plot, remove, left):
    numbers = np.arange(5.0)
    graph = plot.axisRect().line(numbers, numbers)
    feed = graph.feed()
    assert in_a_thread(lambda: remove(feed)) is None
    run_queued_calls(qapp)
    assert [row[0] for row in rows_of(graph)] == left
    assert numbers.tolist() == [0.0, 1.0, 2.0, 3.0, 4.0]


BAD_BLOCKS = [("ab", "cd", TypeError), (["a"], ["b"], TypeError), (np.arange(2.0), ["a", "b"], TypeError),
              (np.arange(2.0), "ab", TypeError), (None, None, TypeError), (np.arange(2.0), None, TypeError),
              (np.arange(3.0), np.arange(2.0), ValueError), (np.arange(3.0), np.ones((2, 2)), ValueError)]


@pytest.mark.parametrize("keys, values, error", BAD_BLOCKS)
def test_a_bad_set_data_raises_in_the_worker(qapp, graph, keys, values, error):
    feed = graph.feed()
    assert isinstance(in_a_thread(lambda: feed.setData(keys, values)), error)
    run_queued_calls(qapp)
    assert rows_of(graph) == [[0.0]]


@pytest.mark.parametrize("keys, values, error", BAD_BLOCKS + [
    (np.arange(2.0), [[1.0, 2.0], ["a", "b"]], TypeError), (np.arange(2.0), [[1.0, 2.0], [1.0]], ValueError),
    (None, 1.0, TypeError), (1.0, None, TypeError), (1.0, "a", TypeError), (1.0, True, TypeError),
    (True, 1.0, TypeError), (np.True_, 1.0, TypeError), (np.array([1.0]), 1.0, TypeError),
    (1.0, 10**400, OverflowError), (10**400, 1.0, OverflowError)])
def test_a_bad_append_raises_and_changes_nothing(graph, add_data, keys, values, error):
    with pytest.raises(error):
        add_data(graph, keys, values)
    assert rows_of(graph) == [[0.0]]


UNORDERED = [{0.0: 5.0, 1.0: 6.0}, {5.0, 6.0}, frozenset({5.0, 6.0})]


@pytest.mark.parametrize("name", ["setData", "addData"])
@pytest.mark.parametrize("through_the_feed", [False, True])
@pytest.mark.parametrize("bad", UNORDERED, ids=["dict", "set", "frozenset"])
@pytest.mark.parametrize("arguments", [lambda bad: (bad, [1.0, 2.0]), lambda bad: ([1.0, 2.0], bad)],
                         ids=["keys", "values"])
def test_a_dict_or_a_set_is_no_column(qapp, graph, name, through_the_feed, bad, arguments):
    call = getattr(graph.feed() if through_the_feed else graph, name)
    with pytest.raises(TypeError, match=f"must be numbers, not {type(bad).__name__}"):
        call(*arguments(bad))
    run_queued_calls(qapp)
    assert rows_of(graph) == [[0.0]]


@pytest.mark.parametrize("bad", UNORDERED, ids=["dict", "set", "frozenset"])
def test_a_dict_or_a_set_is_no_row_and_no_inner_column(graph, add_data, bad):
    for keys, values in [(1.0, bad), ([1.0, 2.0], [[1.0, 2.0], bad])]:
        with pytest.raises(TypeError, match="must be numbers"):
            add_data(graph, keys, values)
    assert rows_of(graph) == [[0.0]]


def test_an_append_the_graph_refuses_is_reported_on_the_plots_thread(qapp, graph, recwarn):
    feed = graph.feed()
    assert in_a_thread(lambda: feed.addData(float("inf"), 1.0)) is None
    assert not recwarn
    with pytest.warns(MisuseWarning, match="QCPGraphFeed.*addData.*keys must be finite"):
        run_queued_calls(qapp)
    assert rows_of(graph) == [[0.0]]


@pytest.mark.parametrize("edit", [lambda target: target.addData(5.0, 5.0),
                                  lambda target: target.addData(np.array([5.0, 6.0]), np.array([5.0, 6.0])),
                                  lambda target: target.removeData(1.0, 2.0),
                                  lambda target: target.removeDataBefore(1.0),
                                  lambda target: target.removeDataAfter(1.0)])
@pytest.mark.parametrize("through_the_feed", [False, True])
def test_a_slot_may_delete_the_plot_during_an_edit_of_a_viewed_array(qapp, plot, recwarn, edit, through_the_feed):
    numbers = np.arange(5.0)
    graph = plot.axisRect().line(numbers, numbers)
    feed = graph.feed()
    graph.dataCommitted.connect(lambda: shiboken6.isValid(plot) and shiboken6.delete(plot))
    edit(feed if through_the_feed else graph)
    run_queued_calls(qapp)
    assert not shiboken6.isValid(plot)
    assert not feed.connected()
    assert not recwarn                                      # the edit did not go on with a deleted graph


def test_a_removed_graph_disconnects(qapp, plot, graph, recwarn):
    feed = graph.feed()
    assert feed.connected()
    plot.removePlottable(graph)
    assert not feed.connected()
    assert in_a_thread(lambda: feed.addData(np.arange(2.0), np.arange(2.0))) is None
    run_queued_calls(qapp)
    assert not recwarn


@pytest.mark.parametrize("name", ["feedChannel", "closeFeed", "isBeingFed", "runFeedCall"])
@pytest.mark.parametrize("part", ["graph", "histogram"])
def test_the_inner_side_of_a_feed_is_not_public(request, part, name):
    assert not hasattr(request.getfixturevalue(part), name)


def test_a_thread_feeds_a_histogram(qapp, plot, histogram):
    feed = histogram.feed()
    assert in_a_thread(lambda: feed.setData(np.array([5.0, 9.0, 7.0]), np.array([1, 2, 3]))) is None
    assert key_span(histogram) == (0.0, 1.0)
    run_queued_calls(qapp)
    assert key_span(histogram) == (5.0, 9.0)
    plot.removePlottable(histogram)
    assert not feed.connected()
    assert in_a_thread(lambda: feed.setData(np.arange(2.0), np.arange(2.0))) is None


@pytest.mark.parametrize("keys, values, error", [("ab", "cd", TypeError), (np.arange(3.0), np.arange(2.0), ValueError),
                                                 ([0.0, 1.0], {0.0: 5.0, 1.0: 6.0}, TypeError)])
def test_bad_samples_raise_in_the_worker(qapp, histogram, keys, values, error):
    feed = histogram.feed()
    assert isinstance(in_a_thread(lambda: feed.setData(keys, values)), error)
    run_queued_calls(qapp)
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
    run_queued_calls(qapp)


def run_script(script, timeout, *args):
    package_parent = os.path.dirname(os.path.dirname(NeoQCP.__file__))
    return subprocess.run([sys.executable, "-X", "faulthandler", "-c", textwrap.dedent(script), package_parent, *args],
                          capture_output=True, text=True, timeout=timeout,
                          env={**os.environ, "QT_QPA_PLATFORM": "offscreen"})


# The plot is deleted without the GIL: by an event loop, or by Shiboken, which releases it around a C++ destructor.
# Closing the feed frees the queued arrays, each taking the GIL, while the worker holds the GIL and asks for the
# queue's lock. Freed under that lock, the two threads wait for each other for good. A plain processEvents() leaves a
# deferred delete alone, hence the loop. The worker runs at full speed at the end only, to fill the queue.
DELETED_WHILE_FED = """
    import sys, threading, time
    sys.path.insert(0, sys.argv[1])
    import numpy as np
    import shiboken6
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
        feed = graph.feed()
        worker = threading.Thread(target=feed_until_disconnected, args=(feed, sent, at_full_speed), daemon=True)
        worker.start()
        sent.wait()
        for _ in range(5):
            app.processEvents()
        assert graph.dataCount() > 1
        at_full_speed.set()
        time.sleep(0.005)
        if sys.argv[2] == "deleteLater":
            gone = QEventLoop()
            plot.destroyed.connect(gone.quit)
            plot.deleteLater()
            gone.exec()
        elif sys.argv[2] == "shiboken6.delete":
            shiboken6.delete(plot)
        else:
            del graph, plot
        assert not feed.connected()
        worker.join()
    print("done")
"""


@pytest.mark.parametrize("way", ["deleteLater", "shiboken6.delete", "del"])
def test_feeding_while_the_plot_is_deleted(way):
    result = run_script(DELETED_WHILE_FED, 90, way)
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
