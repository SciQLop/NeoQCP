import gc
import os
import subprocess
import sys
import textwrap

import numpy as np
import pytest

import NeoQCP


def offscreen_env():
    return {**os.environ, "QT_QPA_PLATFORM": "offscreen"}


def values_of(graph, count):
    return np.array([graph.componentValueAt(0, i) for i in range(count)])


def test_float64_is_not_copied(qapp):
    keys = np.arange(1000.0)
    values = np.sin(keys)
    rc = sys.getrefcount(values)
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().line(keys, values)
    assert sys.getrefcount(values) == rc + 1               # the guard holds it


@pytest.mark.parametrize("dtype", ["float32", "int64", "int32", "uint8"])
def test_other_numeric_dtypes_plot_their_values(qapp, dtype):
    values = np.arange(50).astype(dtype)
    keys = np.arange(50.0)
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(keys, values)
    assert np.array_equal(values_of(graph, 50), values.astype(float))


@pytest.mark.parametrize("values", [np.arange(10.0)[::-1], np.arange(20.0).reshape(10, 2)[:, 1]])
def test_strided_arrays_plot_the_right_numbers(qapp, values):
    keys = np.arange(10.0)
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(keys, values)
    assert np.array_equal(values_of(graph, 10), np.asarray(values, dtype=float))


@pytest.mark.parametrize("bad, error", [(b"abc", TypeError), (np.array([True, False]), TypeError),
                                        (np.array(["2020-01-01"], dtype="datetime64[s]"), TypeError),
                                        (np.ones((2, 2, 2)), ValueError)])
def test_refused_inputs(qapp, bad, error):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(error):
        plot.axisRect().line(np.arange(2.0), bad)


def test_unsorted_keys_are_sorted_as_before(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.array([2.0, 0.0, 1.0]), np.array([20.0, 0.0, 10.0]))
    assert [graph.dataMainKey(i) for i in range(3)] == [0.0, 1.0, 2.0]
    assert [graph.componentValueAt(0, i) for i in range(3)] == [0.0, 10.0, 20.0]


def test_set_data_takes_arrays(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0], [0.0])
    graph.setData(np.arange(5.0), np.arange(5.0) * 2)
    assert graph.dataCount() == 5
    assert graph.componentValueAt(0, 4) == 8.0


def test_dropping_the_array_while_a_worker_reads_it(qapp):
    count = 2_000_000
    keys = np.linspace(0.0, 1.0, count)
    values = np.sin(keys * 100.0)
    kept = values.copy()
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(keys, values)
    del keys, values
    gc.collect()
    for width in (800, 1200, 600, 1000):
        plot.resize(width, 500)
        plot.replot()
    sample = range(0, count, 997)
    assert np.array_equal([graph.componentValueAt(0, i) for i in sample], kept[::997])


def test_plot_alive_at_interpreter_exit(tmp_path):
    script = textwrap.dedent("""\
        import NeoQCP, numpy as np
        from PySide6.QtWidgets import QApplication
        app = QApplication([])
        p = NeoQCP.QCustomPlot(); p.axisRect().line(np.arange(5.), np.ones(5))
        """)
    assert subprocess.run([sys.executable, "-c", script], env=offscreen_env()).returncode == 0


def test_two_dimensional_values_make_one_component_per_column(qapp):
    values = np.arange(20.0).reshape(10, 2)
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.arange(10.0), values)
    assert [graph.componentValueAt(0, i) for i in range(10)] == list(values[:, 0])
    assert [graph.componentValueAt(1, i) for i in range(10)] == list(values[:, 1])


@pytest.mark.parametrize("dtype", [">f8", ">i4"])
def test_big_endian_arrays_plot_their_values(qapp, dtype):
    values = np.arange(5).astype(dtype)
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.arange(5.0), values)
    assert np.array_equal(values_of(graph, 5), values.astype(float))


@pytest.mark.parametrize("make_keys", [lambda: np.arange(5.0), lambda: [0.0, 1.0, 2.0, 3.0, 4.0],
                                       lambda: np.array([4.0, 0.0, 2.0, 1.0, 3.0])])
def test_append_after_plotting_shows_the_new_point(qapp, make_keys):
    keys = make_keys()
    values = np.asarray(keys, dtype=float) * 10.0
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(keys, values)
    graph.addData(5.0, 50.0)
    assert graph.dataCount() == 6
    assert graph.dataMainKey(5) == 5.0
    assert graph.componentValueAt(0, 5) == 50.0


def test_removing_rows_from_a_plotted_array_works(qapp):
    keys = np.arange(5.0)
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(keys, keys * 10)
    graph.removeDataBefore(2.0)
    assert graph.dataCount() == 3


def test_fortran_order_2d_values_are_viewed(qapp):
    values = np.asfortranarray(np.arange(20.0).reshape(10, 2))
    rc = sys.getrefcount(values)
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.arange(10.0), values)
    assert sys.getrefcount(values) > rc
    assert [graph.componentValueAt(1, i) for i in range(10)] == list(values[:, 1])


def test_c_order_2d_values_are_copied_once(qapp):
    values = np.arange(20.0).reshape(10, 2)
    rc = sys.getrefcount(values)
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.arange(10.0), values)
    assert sys.getrefcount(values) == rc
    assert [graph.componentValueAt(0, i) for i in range(10)] == list(values[:, 0])
    assert [graph.componentValueAt(1, i) for i in range(10)] == list(values[:, 1])


def test_plots_torn_down_while_replotted_do_not_hang(tmp_path):
    script = textwrap.dedent("""\
        import numpy as np, NeoQCP
        from PySide6.QtWidgets import QApplication
        app = QApplication([])
        for _ in range(200):
            keys = np.linspace(0.0, 1.0, 2_000_000)
            values = np.sin(keys)
            plot = NeoQCP.QCustomPlot()
            plot.resize(800, 500)
            plot.axisRect().line(keys, values)
            plot.replot()
            del plot, keys, values
        print("done")
        """)
    result = subprocess.run([sys.executable, "-c", script], env=offscreen_env(),
                            capture_output=True, text=True, timeout=120)
    assert result.returncode == 0 and "done" in result.stdout, result.stderr


def test_color_values_take_numpy_and_refuse_bad_input(qapp):
    graph = NeoQCP.QCustomPlot().axisRect().line(np.arange(3.0), np.arange(3.0))
    graph.setColorValues(np.arange(3.0))
    assert graph.hasColorValues()
    with pytest.raises(TypeError):
        graph.setColorValues(["a", "b", "c"])


def test_color_values_length_mismatch_is_refused(qapp):
    graph = NeoQCP.QCustomPlot().axisRect().line(np.arange(3.0), np.arange(3.0))
    with pytest.warns(NeoQCP.MisuseWarning):
        graph.setColorValues(np.arange(2.0))
    assert not graph.hasColorValues()


def test_complex_values_are_refused(qapp):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(TypeError):
        plot.axisRect().line(np.arange(2.0), np.array([1 + 1j, 2j]))


def test_empty_arrays_make_an_empty_graph(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.array([]), np.array([]))
    assert graph.dataCount() == 0
    graph.setData(np.array([]), np.array([]))
    assert graph.dataCount() == 0


def test_length_mismatch_is_a_value_error_for_line_and_set_data(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0], [0.0])
    with pytest.raises(ValueError):
        plot.axisRect().line(np.arange(3.0), np.arange(2.0))
    with pytest.raises(ValueError):
        graph.setData(np.arange(3.0), np.arange(2.0))


def test_nan_key_is_refused_without_a_crash(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.array([0.0, np.nan, 1.0]), np.array([1.0, 2.0, 3.0]))
    assert graph.dataCount() == 0
