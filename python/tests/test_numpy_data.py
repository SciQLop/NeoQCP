from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
from NeoQCP import QCP
import gc
import os
import threading
import subprocess
import sys
import textwrap

import numpy as np
import pytest

import NeoQCP
import pictures
from PySide6.QtGui import QImage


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


@pytest.mark.parametrize("dtype", ["float32", "int8", "int32", "int64", "uint8", "uint64"])
def test_contiguous_native_number_types_are_not_copied(qapp, dtype):
    keys = np.arange(1000.0)
    values = np.arange(1000).astype(dtype)
    rc = sys.getrefcount(values)
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().line(keys, values)
    assert sys.getrefcount(values) == rc + 1               # the guard holds it: a view, not a copy


@pytest.mark.parametrize("dtype", ["float64", "float32", "int64"])
def test_every_dtype_is_sorted_checked_and_appended_to(qapp, dtype):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.array([3, 1, 2], dtype=dtype), np.array([30, 10, 20], dtype=dtype))
    assert [graph.dataMainKey(i) for i in range(3)] == [1.0, 2.0, 3.0]
    assert [graph.dataMainValue(i) for i in range(3)] == [10.0, 20.0, 30.0]
    with pytest.raises(ValueError):
        graph.setData(np.array([1, 2], dtype=dtype), np.array([1], dtype=dtype))
    graph.setData(np.array([1, 2, 3], dtype=dtype), np.array([10, 20, 30], dtype=dtype))
    graph.addData(np.array([5, 4], dtype=dtype), np.array([50, 40], dtype=dtype))
    graph.removeDataBefore(2)
    assert [graph.dataMainKey(i) for i in range(graph.dataCount())] == [2.0, 3.0, 4.0, 5.0]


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


@pytest.mark.parametrize("call", [lambda rect, bad: rect.curve(bad, [0.0], [0.0]),
                                  lambda rect, bad: rect.errorbar(bad, [0.0], [0.0])])
def test_a_bad_first_array_keeps_its_own_error(qapp, call):
    with pytest.raises(TypeError, match="must be numbers"):
        call(NeoQCP.QCustomPlot().axisRect(), b"abc")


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


def picture_of(tmp_path, x, y, z, **options):
    """The PNG of a plot whose one colour map is colorMap(x, y, z, **options)."""
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().colorMap(x, y, z, **options)
    return render(plot, tmp_path)


def render(plot, tmp_path):
    plot.resize(300, 200)
    plot.replot()
    png = tmp_path / "grid.png"
    assert plot.savePng(str(png), QCPExportOptions(size=QSize(300, 200)))
    return png.read_bytes()


def test_2d_float64_grid_is_not_copied(qapp):
    x, y = np.arange(4.0), np.arange(5.0)
    z = np.arange(20.0).reshape(4, 5)
    rc = sys.getrefcount(z)
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().colorMap(x, y, z)
    assert sys.getrefcount(z) == rc + 1                    # the guard holds it


def test_fortran_order_grid_plots_the_c_order_picture(qapp, tmp_path):
    x, y = np.arange(4.0), np.arange(3.0)
    z = np.arange(12.0).reshape(4, 3)
    assert picture_of(tmp_path, x, y, np.asfortranarray(z)) == picture_of(tmp_path, x, y, z)


def test_transposed_grid_plots_its_logical_values(qapp, tmp_path):
    x, y = np.arange(4.0), np.arange(3.0)
    stored = np.arange(12.0).reshape(3, 4)                 # z = stored.T, so z[i, j] = stored[j, i]
    assert picture_of(tmp_path, x, y, stored.T) == picture_of(tmp_path, x, y, np.ascontiguousarray(stored.T))


def test_strided_grid_plots_the_right_numbers(qapp, tmp_path):
    x, y = np.arange(4.0), np.arange(5.0)
    big = np.arange(80.0).reshape(8, 10)
    strided = big[::2, ::2]
    assert picture_of(tmp_path, x, y, strided) == picture_of(tmp_path, x, y, np.ascontiguousarray(strided))


def test_big_endian_grid_plots_its_values(qapp, tmp_path):
    x, y = np.arange(4.0), np.arange(5.0)
    z = np.arange(20).reshape(4, 5)
    assert picture_of(tmp_path, x, y, z.astype(">i4")) == picture_of(tmp_path, x, y, z)


@pytest.mark.parametrize("bad, error", [(np.arange(4.0), ValueError),
                                        (np.ones((2, 2, 2)), ValueError),
                                        (np.ones((4, 5), dtype=bool), TypeError),
                                        (np.array([["2020-01-01"]] * 4, dtype="datetime64[s]"), TypeError),
                                        (np.ones((4, 5), dtype=complex), TypeError),
                                        (b"abcd", TypeError)])
def test_refused_2d_inputs(qapp, bad, error):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(error):
        plot.axisRect().colorMap(np.arange(4.0), np.arange(5.0), bad)


def test_grid_shape_must_match_the_axes(qapp):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(ValueError):
        plot.axisRect().colorMap(np.arange(3.0), np.arange(5.0), np.ones((4, 5)))


def test_empty_grid_clears_the_map(qapp, tmp_path):
    cleared = NeoQCP.QCustomPlot()
    color_map = cleared.axisRect().colorMap(np.arange(4.0), np.arange(5.0), np.ones((4, 5)), colorBar=False)
    color_map.setData(np.array([]), np.array([]), np.empty((0, 0)))
    never_had_data = NeoQCP.QCustomPlot()
    never_had_data.axisRect().colorMap(np.array([]), np.array([]), np.empty((0, 0)), colorBar=False)
    pictures.assert_same_picture(render_image(cleared, tmp_path), render_image(never_had_data, tmp_path), tmp_path)


def test_empty_grid_with_axes_is_a_value_error(qapp):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(ValueError):
        plot.axisRect().colorMap(np.arange(4.0), np.arange(5.0), np.empty((0, 0)))


def test_colour_map_takes_every_option_as_a_keyword(qapp):
    plot = NeoQCP.QCustomPlot()
    color_map = plot.axisRect().colorMap(np.arange(4.0), np.arange(5.0), np.ones((4, 5)),
                                         gradient=NeoQCP.QCPColorGradient.gpJet, dataScale=NeoQCP.QCPScale.log(),
                                         colorBar=False, dataRange=NeoQCP.QCPRange(1.0, 2.0), name="grid")
    assert isinstance(color_map, NeoQCP.QCPColorMap)
    assert color_map.name() == "grid"


def test_dropping_a_2d_grid_while_a_worker_reads_it(qapp, tmp_path):
    x, y = np.linspace(0.0, 1.0, 2000), np.linspace(0.0, 1.0, 1000)
    z = np.sin(np.multiply.outer(x, y) * 40.0)             # 2e6 cells
    expected = picture_of(tmp_path, x.copy(), y.copy(), z.copy())
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().colorMap(x, y, z)
    del x, y, z
    gc.collect()
    for width in (800, 1200, 600, 1000):
        plot.resize(width, 500)
        plot.replot()
    assert render(plot, tmp_path) == expected


def render_image(plot, tmp_path):
    """The picture of a plot as a QImage."""
    plot.resize(300, 200)
    plot.replot()
    png = tmp_path / "axes.png"
    assert plot.savePng(str(png), QCPExportOptions(size=QSize(300, 200)))
    return QImage(str(png))


def picture_image(tmp_path, x, y, z):
    """The picture of a plot whose one colour map is colorMap(x, y, z), as a QImage."""
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().colorMap(x, y, z)
    return render_image(plot, tmp_path)


@pytest.mark.parametrize("axis", ["x", "y"])
def test_shuffled_axis_gives_the_sorted_picture(qapp, tmp_path, axis):
    x, y = np.arange(4.0) * 1.5, np.arange(5.0) * 0.5
    z = np.arange(20.0).reshape(4, 5)
    if axis == "x":
        perm = np.array([2, 0, 3, 1])
        shuffled = picture_image(tmp_path, x[perm], y, z[perm])
    else:
        perm = np.array([3, 0, 4, 1, 2])
        shuffled = picture_image(tmp_path, x, y[perm], z[:, perm])
    pictures.assert_same_picture(shuffled, picture_image(tmp_path, x, y, z), tmp_path)


@pytest.mark.parametrize("axis, bad", [("x", np.nan), ("y", np.nan), ("y", np.inf)])
def test_non_finite_axis_entry_drops_its_row_or_column(qapp, tmp_path, axis, bad):
    x, y = np.arange(4.0), np.arange(5.0)
    z = np.arange(20.0).reshape(4, 5)
    if axis == "x":
        dirty = picture_image(tmp_path, np.array([0.0, 1.0, bad, 3.0]), y, z)
        clean = picture_image(tmp_path, np.array([0.0, 1.0, 3.0]), y, z[[0, 1, 3]])
    else:
        dirty = picture_image(tmp_path, x, np.array([0.0, 1.0, bad, 3.0, 4.0]), z)
        clean = picture_image(tmp_path, x, np.array([0.0, 1.0, 3.0, 4.0]), z[:, [0, 1, 3, 4]])
    pictures.assert_same_picture(dirty, clean, tmp_path)


def test_append_after_a_pending_swap_extends_the_pending_data(qapp):
    # A is on screen, B waits for the debounced swap: the append must extend B, not a copy of A
    plot = NeoQCP.QCustomPlot()
    plot.resize(200, 150)
    graph = plot.axisRect().line(np.arange(3.0), np.arange(3.0))
    graph.setDeferredDataSwap(True)
    plot.replot()
    graph.setData(np.arange(10.0, 14.0), np.arange(4.0))
    graph.addData(20.0, 9.0)
    assert graph.commitPendingData()
    assert [graph.dataMainKey(i) for i in range(graph.dataCount())] == [10.0, 11.0, 12.0, 13.0, 20.0]


@pytest.mark.parametrize("x, y, z", [
    (np.array([np.nan, np.nan]), np.arange(5.0), np.ones((2, 5))),
    (np.arange(4.0), np.array([np.inf] * 5), np.ones((4, 5))),
    (np.array([]), np.arange(5.0), np.array([])),
    (np.arange(4.0), np.array([]), np.array([])),
])
def test_axis_without_finite_entries_or_empty_grid_is_a_value_error(qapp, x, y, z):
    plot = NeoQCP.QCustomPlot()
    with pytest.raises(ValueError):
        plot.axisRect().colorMap(x, y, z)


def test_unsorted_axis_with_a_non_finite_entry_gives_the_clean_picture(qapp, tmp_path):
    y, z = np.arange(5.0), np.arange(20.0).reshape(4, 5)
    dirty = picture_image(tmp_path, np.array([3.0, np.nan, 0.0, 2.0]), y, z)
    clean = picture_image(tmp_path, np.array([0.0, 2.0, 3.0]), y, z[[2, 3, 0]])
    pictures.assert_same_picture(dirty, clean, tmp_path)


def test_one_row_appends_at_one_key_across_components(qapp):
    values = np.asfortranarray(np.arange(20.0).reshape(10, 2))     # a numpy view, not a copy
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(np.arange(10.0), values)
    graph.addData(10.0, np.array([7.0, 8.0]))
    assert graph.componentValueAt(0, 10) == 7.0
    assert graph.componentValueAt(1, 10) == 8.0
    assert graph.componentValueAt(1, 9) == values[9, 1]


@pytest.mark.parametrize("dtype", [np.int64, np.int32, np.uint8, np.float32, np.float16])
def test_a_numpy_scalar_is_one_value_at_one_key(qapp, dtype):
    keys = np.arange(5.0)
    values = (np.arange(5) * 3).astype(dtype)
    graph = NeoQCP.QCustomPlot().axisRect().line([0.0], [0.0])
    for t, v in zip(keys[1:], values[1:]):
        graph.addData(t, v)
    assert graph.dataCount() == 5
    assert [graph.componentValueAt(0, i) for i in range(1, 5)] == [3.0, 6.0, 9.0, 12.0]


def test_a_zero_dimensional_array_is_one_value(qapp):
    graph = NeoQCP.QCustomPlot().axisRect().line([0.0], [0.0])
    graph.addData(1.0, np.array(4.0))
    assert graph.componentValueAt(0, 1) == 4.0


@pytest.mark.parametrize("flag", [True, np.True_])
def test_a_boolean_scalar_is_not_a_value(qapp, flag):
    graph = NeoQCP.QCustomPlot().axisRect().line([0.0], [0.0])
    with pytest.raises(TypeError):
        graph.addData(1.0, flag)
    assert graph.dataCount() == 1


@pytest.mark.parametrize("values", [[True, False, True], [1.0, True, 2.0], [np.True_, 1.0, 2.0]])
def test_a_list_with_booleans_is_refused_like_a_boolean_array(qapp, values):
    with pytest.raises(TypeError):
        NeoQCP.QCustomPlot().axisRect().line([0.0, 1.0, 2.0], values)


def test_an_off_thread_append_is_refused_before_the_data_is_touched(qapp):
    keys, values = np.arange(10.0), np.arange(10.0)
    graph = NeoQCP.QCustomPlot().axisRect().line(keys, values)
    held = sys.getrefcount(values)
    worker = threading.Thread(target=lambda: graph.addData(10.0, 1.0))
    worker.start()
    worker.join()
    assert sys.getrefcount(values) == held                  # still a view: no copy was taken
    assert graph.dataCount() == 10


def test_a_graph_reads_the_values_changed_in_place(qapp):
    keys, values = np.arange(10.0), np.zeros(10)
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line(keys, values)
    values[:] = np.arange(10.0) * 2
    assert values_of(graph, 10).tolist() == (np.arange(10.0) * 2).tolist()


@pytest.mark.parametrize("damage", [lambda k: k.__setitem__(slice(None), k[::-1].copy()),
                                    lambda k: k.__setitem__(3, np.nan),
                                    lambda k: k.__setitem__(3, np.inf)])
def test_keys_broken_in_place_after_plotting_do_not_crash(qapp, damage):
    keys, values = np.arange(1000.0), np.sin(np.arange(1000.0))
    plot = NeoQCP.QCustomPlot()
    plot.resize(300, 200)
    plot.axisRect().line(keys, values)
    damage(keys)
    plot.replot()
    plot.rescaleAxes()
    plot.replot()


def test_a_strided_1d_column_is_copied_once(qapp):
    keys = np.arange(20.0)
    rc = sys.getrefcount(keys)
    graph = NeoQCP.QCustomPlot().axisRect().line(keys[::2], np.arange(10.0))
    assert sys.getrefcount(keys) == rc
    assert [graph.componentValueAt(0, i) for i in range(10)] == list(np.arange(10.0))
    assert graph.dataCount() == 10


def test_a_transposed_grid_is_copied_once(qapp, tmp_path):
    x, y = np.arange(4.0), np.arange(5.0)
    z = np.arange(20.0).reshape(5, 4).T
    rc = sys.getrefcount(z)
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().colorMap(x, y, z)
    assert sys.getrefcount(z) == rc
    assert render(plot, tmp_path) == picture_of(tmp_path, x, y, np.ascontiguousarray(z))


def test_an_f_order_grid_is_copied_once(qapp, tmp_path):
    x, y = np.arange(4.0), np.arange(5.0)
    z = np.asfortranarray(np.arange(20.0).reshape(4, 5))
    rc = sys.getrefcount(z)
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().colorMap(x, y, z)
    assert sys.getrefcount(z) == rc
    assert render(plot, tmp_path) == picture_of(tmp_path, x, y, np.ascontiguousarray(z))


@pytest.mark.parametrize("components, row", [(1, [1.0, 2.0]), (1, []), (2, [1.0]), (2, [1.0, 2.0, 3.0])])
def test_a_row_of_the_wrong_length_is_refused_and_changes_nothing(qapp, components, row):
    values = np.arange(3.0 * components).reshape(3, components) if components > 1 else np.arange(3.0)
    graph = NeoQCP.QCustomPlot().axisRect().line(np.arange(3.0), values)
    with pytest.warns(NeoQCP.MisuseWarning):
        graph.addData(3.0, np.array(row))
    assert graph.dataCount() == 3


def test_numpy_scalars_and_python_numbers_in_a_list_are_read_as_numbers(qapp):
    graph = NeoQCP.QCustomPlot().axisRect().line(
        [np.float64(0.0), 1, np.float32(2.0), np.int64(3), 4], [1.0, 2.0, 3.0, 4.0, 5.0])
    assert graph.dataCount() == 5
    with pytest.raises(TypeError):
        NeoQCP.QCustomPlot().axisRect().line([0.0, True], [1.0, 2.0])
