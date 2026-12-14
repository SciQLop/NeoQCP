"""Misuse reaches Python as NeoQCP.MisuseWarning: a warning, or under a warnings filter that makes it an
error, a report through sys.unraisablehook. Never an abort, and never an error left set for later code.
Each test is one program of the user test's misuse set (r3_*), with the outcome it expects: a warning,
a RuntimeError, or nothing."""

import contextlib
import ctypes
import os
import subprocess
import sys
import textwrap
import threading
import warnings

import pytest
import shiboken6
from PySide6.QtCore import QRectF, QTimer
from PySide6.QtTest import QTest

import NeoQCP

MisuseWarning = NeoQCP.MisuseWarning


@contextlib.contextmanager
def _unraisable_reports():
    """The exceptions reported through sys.unraisablehook while the block runs."""
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


def _catch(call):
    """The MisuseWarning the call raised as a warning, or None when it raised none."""
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        call()
    return next((w.message for w in caught if isinstance(w.message, MisuseWarning)), None)


def test_misuse_is_a_user_warning():
    assert issubclass(MisuseWarning, UserWarning)


def test_misuse_as_error_is_reported_unraisable_and_refuses(qapp):          # Review Focus 4
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    before = axis.range()
    with _unraisable_reports() as reports, warnings.catch_warnings():
        warnings.simplefilter("error")
        axis.setRange(NeoQCP.QCPRange(5, float("nan")))      # must not raise into the caller
    assert [type(error) for error in reports] == [MisuseWarning]
    assert (axis.range().lower, axis.range().upper) == (before.lower, before.upper)


def test_call_from_another_thread_warns_not_crashes(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    errors = []
    t = threading.Thread(target=lambda: errors.append(_catch(lambda: rect.line([0, 1], [0, 1]))))
    t.start()
    t.join()
    assert isinstance(errors[0], MisuseWarning)   # recorded as a warning in that thread


def test_non_finite_key_is_a_warning_not_an_abort(qapp):
    # A debug build aborts on this misuse unless the package's handler is installed, so this test
    # passes on either build only because the handler turns the abort into the warning checked here.
    graph = NeoQCP.QCustomPlot().axisRect().line([0.0], [1.0])
    with pytest.warns(MisuseWarning, match="addData"):
        graph.addData(float("inf"), 2.0)
    assert graph.dataCount() == 1


@pytest.mark.skipif(not NeoQCP.NeoQCPBindings.isDebugBuild(),
                    reason="a release module does not abort on misuse, so there is nothing to prove")
def test_debug_module_without_the_handler_aborts_on_misuse():
    # The bare extension module skips the package's __init__, so no handler is installed: the default
    # debug handler must abort the process. This is the abort the package's handler replaces.
    # The PySide6 imports mirror python/NeoQCP/__init__.py: the bindings link against those Qt libraries.
    package_dir = os.path.dirname(NeoQCP.__file__)
    script = textwrap.dedent(f"""
        import sys
        sys.path.insert(0, {package_dir!r})
        import PySide6.QtGui, PySide6.QtWidgets, PySide6.QtPrintSupport, PySide6.QtSvg
        app = PySide6.QtWidgets.QApplication([])
        import NeoQCPBindings
        NeoQCPBindings.QCustomPlot().axisRect().line([0.0], [1.0]).addData(float("inf"), 2.0)
        print("survived")
        """)
    result = subprocess.run([sys.executable, "-c", script], capture_output=True, text=True, timeout=120)
    assert result.returncode != 0
    assert "survived" not in result.stdout
    assert "keys must be finite" in result.stderr


def test_misuse_from_a_worker_under_an_error_filter_is_unraisable_and_leaves_nothing_set(qapp):
    # The worker's refused call returns normally; the report goes to the unraisable hook. Nothing is
    # left set on any thread, so the main thread's next bound call returns normally too.
    rect = NeoQCP.QCustomPlot().axisRect()
    returned = []

    def worker():
        returned.append(rect.line([0, 1], [0, 1]))

    with _unraisable_reports() as reports, warnings.catch_warnings():
        warnings.simplefilter("error")
        thread = threading.Thread(target=worker)
        thread.start()
        thread.join()
        graph = rect.line([0, 1], [0, 1])
    assert [type(error) for error in reports] == [MisuseWarning]
    assert len(returned) == 1
    assert graph is not None


def test_misuse_in_an_event_loop_slot_is_unraisable_and_later_slots_run(qapp):
    # Python pumps the event loop; the misuse happens in a slot the loop runs, while Python code is
    # on the stack below it. Each misuse is reported, and the slot after it runs without SystemError.
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    ran = []

    def misuse():
        axis.setRange(NeoQCP.QCPRange(5, float("nan")))

    with _unraisable_reports() as reports, warnings.catch_warnings():
        warnings.simplefilter("error")
        QTimer.singleShot(0, misuse)
        QTimer.singleShot(0, misuse)
        QTimer.singleShot(0, lambda: ran.append(axis.range()))
        QTest.qWait(50)
    assert [type(error) for error in reports] == [MisuseWarning, MisuseWarning]
    assert len(ran) == 1
    assert NeoQCP.QCustomPlot().axisRect().line([0, 1], [0, 1]) is not None


def _exported_report(library):
    report = library._ZN3qcp12reportMisuseEPKcS1_
    report.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
    report.restype = None
    return report


def test_a_report_made_through_the_exported_function_is_a_warning(qapp, bindings_library):
    # The C++ entry the library's checks call, reached through ctypes. It cannot be reached with another error
    # set: ctypes raises a pending error as soon as a PyDLL call returns, so no ctypes program can keep one
    # set across two calls. The pending-error path of warnMisuse (take the error, report, put it back) is
    # therefore defensive code that no test covers.
    message = _catch(lambda: _exported_report(bindings_library)(b"here", b"something misused"))
    assert isinstance(message, MisuseWarning)
    assert "here: something misused" in str(message)


def test_a_report_made_as_an_error_leaves_no_error_set(qapp, bindings_library):
    # A PyDLL call raises whatever error the C function left set, so a report that left its warning set would
    # raise here; it must go to sys.unraisablehook instead.
    report = _exported_report(bindings_library)
    with _unraisable_reports() as reports, warnings.catch_warnings():
        warnings.simplefilter("error")
        report(b"here", b"misused as an error")
    assert [type(error) for error in reports] == [MisuseWarning]


def test_daemon_thread_misusing_during_exit_does_not_hang_the_interpreter():
    # A daemon thread keeps misusing while the interpreter exits. Without the atexit stop it would take
    # the GIL during finalization, which can hang or kill the process.
    package_parent = os.path.dirname(os.path.dirname(NeoQCP.__file__))
    script = textwrap.dedent(f"""
        import sys, threading, time, warnings
        sys.path.insert(0, {package_parent!r})
        from PySide6.QtWidgets import QApplication
        app = QApplication([])
        import NeoQCP
        warnings.simplefilter("ignore")
        rect = NeoQCP.QCustomPlot().axisRect()
        def spin():
            while True:
                rect.line([0, 1], [0, 1])
        threading.Thread(target=spin, daemon=True).start()
        time.sleep(0.2)
        """)
    result = subprocess.run([sys.executable, "-c", script], capture_output=True, text=True, timeout=120)
    assert result.returncode == 0, result.stderr
    assert "Fatal Python error" not in result.stderr
    assert "terminate called" not in result.stderr


# r3_delete_from_slot: removal from a mouse slot does nothing wrong. The mouse signals are not bound.
def test_delete_from_slot_is_quiet(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    plot.mousePress.connect(lambda event: plot.removePlottable(graph))
    assert _catch(lambda: plot.mousePress.emit(None)) is None
    assert plot.plottableCount() == 0


# r3_empty_data: an empty graph and a rescale with nothing to fit draw nothing and warn nothing.
def test_empty_data_rescales_quietly(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([], [])
    assert _catch(lambda: (plot.rescaleAxes(), plot.replot())) is None
    assert graph.dataCount() == 0


# r3_huge: a range the axis cannot show is refused with a warning.
@pytest.mark.parametrize("lower, upper", [(1e300, 1e300 + 1e290), (1e-308, 1e308)])
def test_range_past_the_bounds_warns_and_keeps_the_range(qapp, lower, upper):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    before = axis.range()
    with pytest.warns(MisuseWarning, match="outside the bounds"):
        axis.setRange(lower, upper)
    assert (axis.range().lower, axis.range().upper) == (before.lower, before.upper)


def test_zero_span_range_warns_and_keeps_the_range(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    before = axis.range()
    with pytest.warns(MisuseWarning, match="is empty"):
        axis.setRange(0, 0)
    assert (axis.range().lower, axis.range().upper) == (before.lower, before.upper)


def test_narrow_span_range_warns_and_keeps_the_range(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    before = axis.range()
    with pytest.warns(MisuseWarning, match="narrower than the smallest span"):
        axis.setRange(1e-300, 2e-300)
    assert (axis.range().lower, axis.range().upper) == (before.lower, before.upper)


# r3_log_negative: values a log axis cannot show are kept, drawn outside the rect, and not reported.
def test_log_axis_with_negative_values_is_quiet(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    graph = rect.line([0.0, 1.0, 2.0, 3.0], [2.0, 1.0, 0.0, -1.0])
    rect.yAxis().setScale(NeoQCP.QCPScale.log())
    assert _catch(plot.replot) is None
    assert graph.dataCount() == 4


# r3_nan_inf: an infinite value is stored and the fit ignores it; a NaN value breaks the line.
def test_non_finite_values_are_quiet_and_the_fit_ignores_them(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    keys = [float(x) for x in range(11)]
    values = [1.0 / (x - 5) if x != 5 else float("inf") for x in range(11)]
    graph = rect.line(keys, values)
    assert _catch(lambda: (plot.rescaleAxes(), plot.replot())) is None
    assert graph.dataCount() == 11
    assert rect.yAxis().range().lower <= -1.0 and rect.yAxis().range().upper >= 1.0


# r3_one_point: a single point rescales to a widened span around it, quietly.
def test_one_point_rescales_quietly(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([3.0], [4.0])
    assert _catch(lambda: graph.rescaleAxes()) is None
    x = plot.axisRect().xAxis().range()
    assert x.lower < 3.0 < x.upper


# r3_remove_twice: a second removal of the same plottable does nothing.
def test_removing_a_plottable_twice_is_quiet(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    assert _catch(lambda: (plot.removePlottable(graph), plot.removePlottable(graph))) is None


def test_removing_a_plottable_object_takes_it_out(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    plot.removePlottable(graph)
    assert plot.plottableCount() == 0


# r3_resize_0x0: a replot at 0x0 is quiet; an export at 0x0 is refused as a misuse.
def test_resize_to_zero_replots_quietly_and_savepng_warns(qapp, tmp_path):
    plot = NeoQCP.QCustomPlot()
    plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    plot.resize(0, 0)
    assert _catch(plot.replot) is None
    with pytest.warns(MisuseWarning):
        assert plot.savePng(str(tmp_path / "empty.png")) is False
    plot.resize(640, 480)
    plot.replot()
    assert plot.savePng(str(tmp_path / "back.png"))


# r3_same_object_two_plots: an object moves between plots (take, then add); it is not shared.
@pytest.mark.xfail(strict=True, reason="QCustomPlot.take and add(object) are not bound: handing a part's ownership to Python and back is not designed (docs/plans/neoqcp-3/python-step2-coverage.md)")
def test_moving_a_graph_between_plots_is_quiet(qapp):
    first = NeoQCP.QCustomPlot()
    second = NeoQCP.QCustomPlot()
    graph = first.axisRect().line([0.0, 1.0], [0.0, 1.0])
    assert _catch(lambda: second.add(first.take(graph))) is None
    assert (first.plottableCount(), second.plottableCount()) == (0, 1)


# r3_same_object_two_plots: a colour scale of one plot attached to a colour map of another.
def test_sharing_a_colour_scale_across_plots_is_quiet(qapp):
    first = NeoQCP.QCustomPlot()
    second = NeoQCP.QCustomPlot()
    scale = first.axisRect().colorScale()
    color_map = second.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], [10.0, 20.0, 30.0, 40.0])
    assert _catch(lambda: color_map.setColorScale(scale)) is None


# r3_thousand_plots: a thousand plots replot without a misuse.
def test_a_thousand_plots_replot_quietly(qapp):
    plots = []
    for i in range(1000):
        plot = NeoQCP.QCustomPlot()
        plot.resize(200, 150)
        plot.axisRect().line([float(j) for j in range(100)], [float((j + i) % 7) for j in range(100)])
        plots.append(plot)
    assert _catch(lambda: [plot.replot() for plot in plots]) is None


# r3_use_after_plot_gone: a graph of a deleted plot raises from Python instead of reading freed memory.
def test_graph_of_a_deleted_plot_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [1.0, 2.0])
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        graph.dataCount()


def test_setting_no_colour_scale_drops_the_map_scale(qapp):
    plot = NeoQCP.QCustomPlot()
    color_map = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0])
    assert _catch(lambda: color_map.setColorScale(None)) is None
    assert color_map.namedColorScale() is None


def test_deleted_colour_scale_is_refused_not_used(qapp):
    plot = NeoQCP.QCustomPlot()
    scale = plot.axisRect().colorScale()
    color_map = plot.axisRect().colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0])
    shiboken6.delete(scale)
    with pytest.raises(RuntimeError):
        color_map.setColorScale(scale)


def test_line_on_an_axis_of_another_plot_is_misuse_and_adds_nothing(qapp):
    first = NeoQCP.QCustomPlot()
    second = NeoQCP.QCustomPlot()
    rect = first.axisRect()
    foreign = second.axisRect().xAxis()
    message = _catch(lambda: rect.line([0.0, 1.0], [0.0, 1.0], keyAxis=foreign, valueAxis=rect.yAxis()))
    assert message is not None
    assert first.plottableCount() == 0


def test_rejected_inset_is_misuse_and_gives_none(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    assert _catch(lambda: rect.addInset(QRectF(0.5, 0.5, 0.0, 0.3))) is not None
    assert rect.addInset(QRectF(0.5, 0.5, 0.0, 0.3)) is None

