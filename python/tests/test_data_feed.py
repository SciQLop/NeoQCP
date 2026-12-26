"""graph.feed(), histogram.feed() and colormap.feed(): a worker thread sends data, the plot's thread shows it. QCPGraph.addData reads
its arguments as the graph's feed does, so its cases are here too."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
from NeoQCP import QCP
import os
import subprocess
import sys
import textwrap
import threading
import time
import weakref
from collections import Counter, deque
from concurrent.futures import ThreadPoolExecutor
from decimal import Decimal

import numpy as np
import pytest
import shiboken6
from PySide6.QtGui import QColor

import NeoQCP
from NeoQCP import MisuseWarning, QCustomPlot
from pictures import pixels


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


def wait_until(qapp, done):
    deadline = time.monotonic() + 30
    while not done() and time.monotonic() < deadline:
        qapp.processEvents()
        time.sleep(0.001)                                   # a worker that frees an array needs the GIL
    assert done()


def viewed_line(qapp, plot, rows):
    """A graph drawn from its summary, on screen with every row, that views one array for its keys and values."""
    numbers = np.arange(float(rows))
    graph = plot.axisRect().line(numbers, numbers)
    wait_until(qapp, lambda: not graph.busy())
    plot.rescaleAxes()
    plot.replot(QCustomPlot.rpImmediateRefresh)
    return graph


def has_red(image):
    red, green, blue = (pixels(image)[..., channel].astype(int) for channel in range(3))
    return bool(np.any((red > 150) & (green < 120) & (blue < 120)))


# Of a graph of so many rows. None of them reaches a row far from the ends.
FIRST_EDITS = pytest.mark.parametrize("edit", [
    lambda target, rows: target.addData(np.array([float(rows)]), np.array([7.0])),
    lambda target, rows: target.removeDataBefore(10.0),
    lambda target, rows: target.removeDataAfter(rows - 10.0),
    lambda target, rows: target.removeData(rows - 20.0, rows - 10.0)],
    ids=["addData", "removeDataBefore", "removeDataAfter", "removeData"])


@FIRST_EDITS
def test_the_first_append_copies_nothing_on_the_plots_thread(qapp, plot, edit):
    rows = 8_000_000                                        # the copy must dwarf the noise of a fast machine

    def longest_pass():
        graph = viewed_line(qapp, plot, rows)
        edit(graph.feed(), rows)
        longest, last = 0.0, time.perf_counter()
        deadline = last + 30
        while graph.dataCount() == rows and last < deadline:
            qapp.processEvents()
            now = time.perf_counter()
            longest, last = max(longest, now - last), now
        assert graph.dataCount() != rows
        plot.removePlottable(graph)
        return longest

    graph = viewed_line(qapp, plot, rows)
    start = time.perf_counter()
    graph.addData(np.array([float(rows)]), np.array([7.0]))
    one_copy = time.perf_counter() - start
    plot.removePlottable(graph)
    passes = [longest_pass() for _ in range(3)]             # a busy machine may stop any one of them
    assert min(passes) < one_copy / 3, (passes, one_copy)


@FIRST_EDITS
def test_the_line_stays_while_the_graph_takes_over_its_rows(qapp, plot, edit):
    rows = 1_000_000
    plot.resize(200, 150)
    plot.show()
    # Alone on its layer, a graph with nothing to draw yet would leave the old frame on screen.
    plot.axisRect().line(np.array([0.0, 1.0]), np.array([0.0, 0.0]))
    graph = viewed_line(qapp, plot, rows)
    graph.setPen(QColor("red"))

    def shows_the_line():
        qapp.processEvents()
        plot.replot(QCustomPlot.rpImmediateRefresh)
        frame = plot.grabFramebuffer()
        # The offscreen platform has no screen to look at: ask what a frame would draw from.
        return graph.canProduceContent() if frame.isNull() else has_red(frame)

    assert shows_the_line()
    edit(graph.feed(), rows)
    looks = []
    deadline = time.monotonic() + 30
    while graph.dataCount() == rows and time.monotonic() < deadline:
        looks.append(shows_the_line())
    assert graph.dataCount() != rows
    looks += [shows_the_line() for _ in range(20)]
    assert all(looks), (looks.count(False), len(looks))


# The line is a step from 0 to 0.8 at the middle row. The view holds rows before it, until they are changed.
@FIRST_EDITS
@pytest.mark.parametrize("through_the_feed", [False, True], ids=["graph", "feed"])
@pytest.mark.parametrize("changed", ["values", "keys"])
def test_what_changed_in_place_shows_after_the_first_edit(qapp, plot, edit, through_the_feed, changed):
    rows = 300_000
    keys = np.arange(float(rows))
    values = np.where(keys < rows / 2, 0.0, 0.8)
    graph = plot.axisRect().line(keys, values)
    graph.setPen(QColor("red"))
    wait_until(qapp, lambda: not graph.busy())
    plot.xAxis.setRange(0.3 * rows, 0.45 * rows)
    plot.yAxis.setRange(-1.0, 1.0)

    def is_high():
        return has_red(plot.toPixmap(QCPExportOptions(size=QSize(200, 150))).toImage().copy(0, 0, 200, 50))

    assert not is_high()
    if changed == "values":
        values[:] = 0.8
    else:
        keys[:] = np.interp(keys, [0.0, rows / 2, rows], [0.0, rows / 4, rows])
    edit(graph.feed() if through_the_feed else graph, rows)
    wait_until(qapp, lambda: graph.dataCount() != rows and not graph.busy())
    assert is_high()


# The first edit lets go of the array on a worker, which needs the GIL while Python ends.
EDITS_AND_ENDS = """
    import sys
    sys.path.insert(0, sys.argv[1])
    import numpy as np
    from PySide6.QtWidgets import QApplication
    app = QApplication([])
    import NeoQCP
    plot = NeoQCP.QCustomPlot()
    numbers = np.arange(300_000.0)
    graph = plot.axisRect().line(numbers, numbers)
    while graph.busy():
        app.processEvents()
    graph.addData(300_000.0, 7.0)
"""


# No other thread takes the GIL while the script spins: a worker that needs it waits. A busy machine may take long to
# start that worker.
def run_until_the_end_of_python(script):
    prologue = """
        import ctypes, sys, threading, time, warnings, weakref
        import numpy as np
        import NeoQCP

        def spin():
            end = time.perf_counter() + 1.5
            while time.perf_counter() < end:
                pass

        def view_and_let_go(on_free):
            plot = NeoQCP.QCustomPlot()
            keys, values = np.arange(1000.0), np.arange(1000.0)
            for array, name in ((keys, "keys"), (values, "values")):
                weakref.finalize(array, on_free, name)
            graph = plot.axisRect().line(keys, values)
            del keys, values, array
            graph.addData(1000.0, 7.0)
            return plot

        sys.setswitchinterval(100)
    """
    done = subprocess.run([sys.executable, "-c", textwrap.dedent(prologue) + textwrap.dedent(script)],
                          capture_output=True, text=True, timeout=60,
                          env={**os.environ, "QT_QPA_PLATFORM": "offscreen",
                               "PYTHONPATH": os.path.dirname(os.path.dirname(NeoQCP.__file__))})
    assert done.returncode == 0, done.stderr


# The worker is past the check that Python is there, for the first of the two arrays, and waits for the GIL. It leaves
# the second one alone.
def test_the_end_of_python_waits_for_a_worker_that_frees_an_array():
    run_until_the_end_of_python("""
        freed = []
        plot = view_and_let_go(freed.append)
        spin()
        assert not freed
        NeoQCP.NeoQCPBindings.stopPythonWork()
        assert len(freed) == 1, freed
    """)


def test_the_end_of_python_does_not_wait_for_ever():
    run_until_the_end_of_python("""
        lock = threading.Lock()
        def wait_for_the_lock(name):
            with lock:
                pass
        lock.acquire()
        plot = view_and_let_go(wait_for_the_lock)
        spin()
        start = time.perf_counter()
        NeoQCP.NeoQCPBindings.stopPythonWork()
        waited = time.perf_counter() - start
        lock.release()
        assert 4 < waited < 30, waited
    """)


# A thread of C++, as those of the pipelines: it has no Python state, and makes a report.
def test_the_end_of_python_waits_for_a_warning_of_a_worker(bindings_library):
    run_until_the_end_of_python("""
        shown = []
        warnings.showwarning = lambda *report: shown.append(report)
        warnings.simplefilter("always")
        misuse = ctypes.PyDLL(NeoQCP.NeoQCPBindings.__file__)._ZN11QCustomPlot21setMaxPipelineThreadsEi
        thread = ctypes.c_void_p()
        assert ctypes.PyDLL(None).pthread_create(ctypes.byref(thread), None, misuse, None) == 0
        spin()
        assert not shown
        NeoQCP.NeoQCPBindings.stopPythonWork()
        assert len(shown) == 1, shown
    """)


def test_python_may_end_right_after_a_first_edit():
    package_parent = os.path.dirname(os.path.dirname(NeoQCP.__file__))
    environment = {**os.environ, "QT_QPA_PLATFORM": "offscreen"}

    def exit_code(_):
        return subprocess.run([sys.executable, "-c", textwrap.dedent(EDITS_AND_ENDS), package_parent], env=environment,
                              capture_output=True, timeout=60).returncode

    with ThreadPoolExecutor(min(8, os.cpu_count())) as pool:
        codes = list(pool.map(exit_code, range(int(os.environ.get("NEOQCP_EXIT_RUNS", "24")))))
    assert not any(codes), Counter(codes)


@FIRST_EDITS
@pytest.mark.parametrize("through_the_feed", [False, True], ids=["graph", "feed"])
@pytest.mark.parametrize("rows", [1000, 300_000])
def test_a_viewed_array_is_freed_on_a_worker(qapp, plot, edit, through_the_feed, rows):
    freeing_threads = []
    numbers = np.arange(float(rows))
    weakref.finalize(numbers, lambda: freeing_threads.append(threading.get_ident()))
    graph = plot.axisRect().line(numbers, numbers)
    del numbers
    wait_until(qapp, lambda: not graph.busy())
    assert not freeing_threads
    edit(graph.feed() if through_the_feed else graph, rows)
    wait_until(qapp, lambda: freeing_threads and graph.dataCount() != rows)
    assert freeing_threads != [threading.get_ident()]


@pytest.mark.parametrize("through_the_feed", [False, True], ids=["graph", "feed"])
@pytest.mark.parametrize("rows", [1000, 300_000])
@pytest.mark.parametrize("key_type, value_type", [(np.float32, np.int64), (np.int32, np.float32), (np.float64, np.uint8)])
def test_a_viewed_array_of_any_type_is_taken_over(qapp, plot, through_the_feed, rows, key_type, value_type):
    keys = np.arange(rows).astype(key_type)
    values = np.asfortranarray(np.stack([np.arange(rows) % 251, np.arange(rows) % 7], axis=1).astype(value_type))
    graph = plot.axisRect().line(keys, values)
    (graph.feed() if through_the_feed else graph).addData(float(rows), [-1.0, -2.0])
    wait_until(qapp, lambda: graph.dataCount() == rows + 1)
    for row in [0, 1, rows // 2, rows - 1]:
        assert [graph.componentValueAt(c, row) for c in range(2)] == [row % 251, row % 7]
        assert graph.dataMainKey(row) == row
    assert [graph.componentValueAt(c, rows) for c in range(2)] == [-1.0, -2.0]


# The graph trusts a viewed array to stay sorted. One that did not is copied and sorted, as setData() does.
@pytest.mark.parametrize("through_the_feed", [False, True], ids=["graph", "feed"])
@pytest.mark.parametrize("rows", [1000, 300_000])
def test_a_viewed_array_that_lost_its_order_is_sorted(qapp, plot, recwarn, through_the_feed, rows):
    keys, values = np.arange(float(rows)), np.arange(float(rows))
    graph = plot.axisRect().line(keys, values)
    keys[[0, 1]] = keys[[1, 0]]
    target = graph.feed() if through_the_feed else graph
    target.addData(float(rows), -1.0)
    target.addData(float(rows), -2.0)                       # a call behind the one that waited
    wait_until(qapp, lambda: graph.dataCount() == rows + 2)
    assert [graph.componentValueAt(0, i) for i in (0, 1, 2, rows - 1)] == [1.0, 0.0, 2.0, rows - 1.0]
    assert sorted(graph.componentValueAt(0, i) for i in (rows, rows + 1)) == [-2.0, -1.0]
    assert not recwarn


@pytest.mark.parametrize("rows", [1000, 300_000])
def test_a_viewed_array_that_got_a_nan_key_refuses_the_edit_only(qapp, plot, rows):
    keys = np.arange(float(rows))
    graph = plot.axisRect().line(keys, keys.copy())
    keys[3] = np.nan
    feed = graph.feed()
    feed.addData(float(rows), -1.0)
    feed.setData(np.arange(2.0), np.arange(2.0))
    with pytest.warns(MisuseWarning):
        wait_until(qapp, lambda: graph.dataCount() == 2)
    assert rows_of(graph) == [[0.0], [1.0]]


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
                                  lambda: NeoQCP.QCPHistogram2DFeed().setData(np.arange(2.0), np.arange(2.0)),
                                  lambda: NeoQCP.QCPColorMapFeed().setData(np.arange(2.0), np.arange(2.0), np.eye(2))])
def test_a_feed_made_without_a_plottable_reports_every_call(qapp, call):
    with pytest.warns(MisuseWarning, match="names no plottable"):
        call()


@pytest.mark.parametrize("name", ["QCPGraphFeed", "QCPHistogram2DFeed", "QCPColorMapFeed", "QCPEventsFeed", "QCPStackedAreasFeed", "QCPBubblesFeed", "QCPViolinFeed", "QCPVectorFieldFeed"])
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


def test_a_thread_feeds_a_colour_map(qapp, plot):
    colormap = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], np.zeros((2, 2)))
    feed = colormap.feed()
    frame = np.array([[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]])
    assert in_a_thread(lambda: feed.setData([5.0, 9.0], [0.0, 1.0, 2.0], frame)) is None
    assert key_span(colormap) == (0.0, 1.0)
    run_queued_calls(qapp)
    assert key_span(colormap) == (5.0, 9.0)
    colormap.rescaleDataRange(True)
    assert (colormap.dataRange().lower, colormap.dataRange().upper) == (1.0, 6.0)
    assert in_a_thread(lambda: feed.setData([0.0, 1.0, 10.0], [0.0, 2.0],
                                            np.array([1.0, 2.0, 3.0, 4.0]))) is None
    run_queued_calls(qapp)
    assert key_span(colormap) == (0.0, 10.0)
    plot.removePlottable(colormap)
    assert not feed.connected()
    assert in_a_thread(lambda: feed.setData([0.0, 1.0], [0.0, 1.0], np.eye(2))) is None


@pytest.mark.parametrize("x, y, z, error", [("ab", [0.0], [1.0], TypeError), ([0.0, 1.0], [0.0, 1.0], np.zeros((2, 3)), ValueError),
                                            ([0.0, 1.0], [0.0, 1.0], [], ValueError)])
def test_a_bad_grid_raises_in_the_worker(qapp, plot, x, y, z, error):
    colormap = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], np.zeros((2, 2)))
    feed = colormap.feed()
    assert isinstance(in_a_thread(lambda: feed.setData(x, y, z)), error)
    run_queued_calls(qapp)
    assert key_span(colormap) == (0.0, 1.0)


def test_empty_arrays_from_a_thread_clear_the_map(qapp, plot):
    colormap = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], np.zeros((2, 2)))
    feed = colormap.feed()
    assert in_a_thread(lambda: feed.setData([], [], [])) is None
    run_queued_calls(qapp)
    colormap.keyAxis().setRange(NeoQCP.QCPRange(3.0, 4.0))
    assert key_span(colormap) == (3.0, 4.0)                 # nothing left to fit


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
