"""Axes, tickers, pens, colour gradients, error bars, bar groups and linked axes (coverage rows 3, 5, 8,
9, 16, 17, 22, 24, 25, 26, 29)."""

import gc
import os
import subprocess
import sys
import warnings
import weakref

import numpy as np
import pytest
import shiboken6
from PySide6.QtCore import QSize, Qt
from PySide6.QtGui import QColor, QPen
from PySide6.QtTest import QTest

from NeoQCP import QCPExportOptions
import NeoQCP
from NeoQCP import NeoQCPBindings as B
from pictures import pixels


def graph_on(rect):
    return rect.line([0.0, 1.0, 2.0], [0.0, 1.0, 0.5])


# Handles: a setter that takes a handle also takes the axis itself.


def test_handle_setters_take_the_axis_itself(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    graph = graph_on(rect)
    top = rect.axis(NeoQCP.QCPAxis.atTop)
    graph.setKeyAxis(top)
    graph.setValueAxis(top)
    assert graph.keyAxis() is top
    assert graph.valueAxis() is top


def test_handle_setters_still_take_a_handle(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    graph = graph_on(rect)
    right = rect.axis(NeoQCP.QCPAxis.atRight)
    graph.setValueAxis(right)
    assert graph.valueAxis() is right


# Grid: the visibility setters flip their getter and change what is drawn.


def test_grid_visibility_setters_change_the_picture(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.resize(300, 200)
    rect = plot.axisRect()
    rect.xAxis().setRange(-1.0, 1.0)
    rect.yAxis().setRange(-1.0, 1.0)
    graph_on(rect)
    grid = rect.xAxis().grid()

    def picture():
        plot.replot()
        return pixels(plot.toPixmap(QCPExportOptions(size=QSize(300, 200))).toImage())

    off_line = (int(rect.xAxis().coordToPixel(0.25)), int(rect.yAxis().coordToPixel(0.75)))
    grid.setVisible(True)
    shown = picture()
    grid.setVisible(False)
    hidden = picture()
    assert grid.visible() is False
    background = hidden[off_line[1], off_line[0]]
    # only the grid lines change: a changed pixel is background when hidden and drawn when shown,
    # while an off-line pixel stays the background in both
    changed = np.argwhere(np.any(shown != hidden, axis=2))
    assert len(changed) > 0
    row, col = changed[0]
    assert np.array_equal(hidden[row, col], background)
    assert not np.array_equal(shown[row, col], background)
    assert np.array_equal(shown[off_line[1], off_line[0]], background)
    grid.setVisible(True)

    grid.setSubGridVisible(True)
    with_sub = picture()
    grid.setSubGridVisible(False)
    assert grid.subGridVisible() is False
    assert not np.array_equal(with_sub, picture())
    grid.setSubGridVisible(True)

    grid.setZeroLinePen(QPen(QColor(0, 0, 0)))
    with_zero = picture()
    grid.setZeroLinePen(QPen(Qt.NoPen))
    assert grid.zeroLinePen().style() == Qt.PenStyle.NoPen
    assert not np.array_equal(with_zero, picture())


# Pens: a pen argument takes a QPen, a Qt.PenStyle, a QColor or None.


@pytest.mark.parametrize("pen", [Qt.NoPen, QColor(255, 0, 0), None])
def test_pen_argument_takes_a_style_a_colour_or_none(qapp, pen):
    rect = NeoQCP.QCustomPlot().axisRect()
    rect.line([0.0, 1.0], [0.0, 1.0], pen=pen)
    rect.axhline(0.5, pen=pen)


# Brushes: a brush argument takes a QBrush, a QColor or None, like a pen takes a QColor.


@pytest.mark.parametrize("brush", [QColor(31, 119, 180), None])
def test_brush_argument_takes_a_colour_or_none(qapp, brush):
    rect = NeoQCP.QCustomPlot().axisRect()
    rect.bar([0.0, 1.0], [2.0, 3.0], brush=brush)


def test_pen_argument_refuses_a_string(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    with pytest.raises(TypeError):
        rect.line([0.0, 1.0], [0.0, 1.0], pen="red")


# Tickers: an axis takes a ticker; the text and date ticker are classes of their own.


def test_tickers_are_axis_tickers(qapp):
    assert isinstance(NeoQCP.QCPAxisTickerText(), NeoQCP.QCPAxisTicker)
    assert isinstance(NeoQCP.QCPAxisTickerDateTime(), NeoQCP.QCPAxisTicker)


def test_axis_takes_a_text_ticker(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    ticker = NeoQCP.QCPAxisTickerText()
    ticker.addTick(1.0, "Mon")
    axis.setTicker(ticker)


def test_text_ticker_takes_positions_and_labels_as_in_cpp(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    ticker = NeoQCP.QCPAxisTickerText()
    ticker.addTicks([1.0, 2.0], ["Mon", "Tue"])
    axis.setTicker(ticker)


def test_the_python_only_from_ticks_name_is_gone():
    assert not hasattr(NeoQCP.QCPAxisTickerText, "fromTicks")


def test_axis_takes_a_date_time_ticker(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    axis.setTicker(NeoQCP.QCPAxisTickerDateTime())


def test_a_ticker_is_kept_alive_by_the_axis_that_takes_it(qapp):
    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    ticker = NeoQCP.QCPAxisTickerText()
    ticker.addTick(1.0, "one")
    axis.setTicker(ticker)
    ref = weakref.ref(ticker)
    del ticker
    gc.collect()
    assert ref() is not None
    axis.range()


# Linked axes: the link functions are Python callables.


def test_linked_axis_follows_through_python_callables(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    source = rect.axis(NeoQCP.QCPAxis.atLeft)
    follower = rect.axis(NeoQCP.QCPAxis.atRight)
    follower.linkTo(source, lambda c: 2.0 * c, lambda f: f / 2.0)
    source.setRange(NeoQCP.QCPRange(0, 10))
    assert follower.range().upper == pytest.approx(20.0)


def test_link_source_is_none_before_linking_and_the_source_after(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    source = rect.axis(NeoQCP.QCPAxis.atLeft)
    follower = rect.axis(NeoQCP.QCPAxis.atRight)
    assert follower.linkSource() is None
    follower.linkTo(source, lambda c: 2.0 * c, lambda f: f / 2.0)
    assert follower.linkSource() is source


def test_callables_of_a_dead_plot_are_released(qapp):
    class Token:
        pass

    token = Token()
    ref = weakref.ref(token)
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    source = rect.axis(NeoQCP.QCPAxis.atLeft)
    follower = rect.axis(NeoQCP.QCPAxis.atRight)
    follower.linkTo(source, lambda c, keep=token: c, lambda f: f)
    del token
    del source, follower, rect, plot
    gc.collect()
    QTest.qWait(0)
    assert ref() is None


def link_with_callable_closing_over_its_plot():
    """Returns only a weakref to the plot: `del plot` in the caller would empty the closure cell and hide the cycle."""
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    source = rect.axis(NeoQCP.QCPAxis.atLeft)
    follower = rect.axis(NeoQCP.QCPAxis.atRight)
    follower.linkTo(source, lambda c: (plot, c)[1], lambda f: f)
    source.setRange(NeoQCP.QCPRange(0, 10))
    return weakref.ref(plot)


def test_link_callable_closing_over_its_plot_does_not_keep_the_plot_alive(qapp):
    plot_ref = link_with_callable_closing_over_its_plot()
    gc.collect()
    assert plot_ref() is None


def test_linked_plot_survives_interpreter_exit(tmp_path):
    script = tmp_path / "linked_at_exit.py"
    script.write_text(
        "import NeoQCP\n"
        "from PySide6.QtWidgets import QApplication\n"
        "app = QApplication([])\n"
        "plot = NeoQCP.QCustomPlot()\n"
        "rect = plot.axisRect()\n"
        "source = rect.axis(NeoQCP.QCPAxis.atLeft)\n"
        "follower = rect.axis(NeoQCP.QCPAxis.atRight)\n"
        "follower.linkTo(source, lambda c: 2.0 * c, lambda f: f / 2.0)\n"
        "source.setRange(NeoQCP.QCPRange(0, 10))\n"
        "import numpy as np\n"
        "graph = rect.line(np.linspace(0.0, 1.0, 5), np.linspace(0.0, 1.0, 5))\n"
    )
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    result = subprocess.run([sys.executable, str(script)], env=env, timeout=60, capture_output=True)
    assert result.returncode == 0, result.stderr.decode(errors="replace")


def test_axis_of_another_plot_given_to_a_handle_setter_warns_and_does_not_crash(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    other_axis = NeoQCP.QCustomPlot().axisRect().axis(NeoQCP.QCPAxis.atLeft)
    with pytest.warns(NeoQCP.MisuseWarning):
        graph.setValueAxis(other_axis)
    assert graph.valueAxis() is not other_axis


def test_refused_relink_keeps_the_working_link(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    source = rect.axis(NeoQCP.QCPAxis.atLeft)
    follower = rect.axis(NeoQCP.QCPAxis.atRight)
    follower.linkTo(source, lambda c: 2.0 * c, lambda f: f / 2.0)
    with pytest.warns(NeoQCP.MisuseWarning):
        follower.linkTo(follower, lambda c: 100.0 * c, lambda f: f)
    source.setRange(NeoQCP.QCPRange(0, 10))
    assert follower.range().upper == pytest.approx(20.0)


def test_interpreter_is_not_stopping_during_a_normal_run(qapp):
    assert not B.interpreterIsStopping()


def test_relinking_keeps_one_link_state_on_the_plot(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    source = rect.axis(NeoQCP.QCPAxis.atLeft)
    follower = rect.axis(NeoQCP.QCPAxis.atRight)

    def link_tuples():
        return sum(1 for item in gc.get_referents(plot) if type(item) is tuple)

    follower.linkTo(source, lambda c: c, lambda f: f)
    assert link_tuples() == 1
    follower.linkTo(source, lambda c: 2.0 * c, lambda f: f / 2.0)
    follower.linkTo(source, lambda c: 3.0 * c, lambda f: f / 3.0)
    assert link_tuples() == 1


def test_link_after_the_stop_flag_answers_without_the_gil(tmp_path):
    script = tmp_path / "linked_after_stop.py"
    script.write_text(
        "import NeoQCP\n"
        "from NeoQCP import NeoQCPBindings as B\n"
        "from PySide6.QtWidgets import QApplication\n"
        "app = QApplication([])\n"
        "plot = NeoQCP.QCustomPlot()\n"
        "rect = plot.axisRect()\n"
        "source = rect.axis(NeoQCP.QCPAxis.atLeft)\n"
        "follower = rect.axis(NeoQCP.QCPAxis.atRight)\n"
        "follower.linkTo(source, lambda c: 2.0 * c, lambda f: f / 2.0)\n"
        "B.stopPythonWork()\n"
        "source.setRange(NeoQCP.QCPRange(0, 10))\n"
        "print('done')\n"
    )
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    result = subprocess.run([sys.executable, str(script)], env=env, timeout=60, capture_output=True)
    assert result.returncode == 0, result.stderr.decode(errors="replace")
    assert b"done" in result.stdout


def test_callable_that_raises_is_reported_not_fatal(qapp, monkeypatch):
    reported = []
    monkeypatch.setattr(sys, "unraisablehook", reported.append)
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    source = rect.axis(NeoQCP.QCPAxis.atLeft)
    follower = rect.axis(NeoQCP.QCPAxis.atRight)

    def broken(_):
        raise ZeroDivisionError("linked on purpose")

    follower.linkTo(source, broken, lambda f: f)
    source.setRange(NeoQCP.QCPRange(0, 10))
    assert any(isinstance(item.exc_value, ZeroDivisionError) for item in reported)


def axes_of(plot):
    rect = plot.axisRect()
    return rect.axis(NeoQCP.QCPAxis.atLeft), rect.axis(NeoQCP.QCPAxis.atRight)


class Weighty:
    pass


def test_ticker_none_is_a_type_error_and_the_ticker_stays(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    ticker = NeoQCP.QCPAxisTickerText()
    axis.setTicker(ticker)
    with pytest.raises(TypeError):
        axis.setTicker(None)
    ref = weakref.ref(ticker)
    del ticker
    gc.collect()
    assert ref() is not None


def test_replacing_a_ticker_frees_the_old_one(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    old = NeoQCP.QCPAxisTickerText()
    axis.setTicker(old)
    axis.setTicker(NeoQCP.QCPAxisTickerText())
    ref = weakref.ref(old)
    del old
    gc.collect()
    assert ref() is None


def test_a_ticker_shared_by_two_axes_lives_until_both_let_go(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    first, second = rect.xAxis(), rect.yAxis()
    shared = NeoQCP.QCPAxisTickerText()
    first.setTicker(shared)
    second.setTicker(shared)
    ref = weakref.ref(shared)
    del shared
    first.setTicker(NeoQCP.QCPAxisTickerText())
    gc.collect()
    assert ref() is not None
    second.setTicker(NeoQCP.QCPAxisTickerText())
    gc.collect()
    assert ref() is None


def test_set_key_axis_none_detaches_silently_and_the_graph_is_then_not_drawn(qapp, recwarn):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    graph.setKeyAxis(None)
    assert not recwarn
    assert graph.keyAxis() is None
    with pytest.warns(NeoQCP.MisuseWarning, match="not drawn"):
        plot.replot()


def test_a_non_callable_link_function_is_a_type_error_and_links_nothing(qapp):
    source, follower = axes_of(NeoQCP.QCustomPlot())
    with pytest.raises(TypeError):
        follower.linkTo(source, 5, lambda f: f)
    with pytest.raises(TypeError):
        follower.linkTo(source, lambda c: c, "inverse")
    assert follower.linkSource() is None


def test_none_link_functions_make_an_identity_link(qapp):
    source, follower = axes_of(NeoQCP.QCustomPlot())
    follower.linkTo(source, None, None)
    source.setRange(NeoQCP.QCPRange(1, 3))
    assert follower.range().lower == pytest.approx(1.0)
    assert follower.range().upper == pytest.approx(3.0)


def test_a_forward_function_without_its_inverse_is_refused_with_a_warning(qapp):
    source, follower = axes_of(NeoQCP.QCustomPlot())
    with pytest.warns(NeoQCP.MisuseWarning):
        follower.linkTo(source, lambda c: 2.0 * c)
    assert follower.linkSource() is None


def test_a_link_function_returning_a_non_number_is_reported_not_fatal(qapp, monkeypatch):
    reported = []
    monkeypatch.setattr(sys, "unraisablehook", reported.append)
    source, follower = axes_of(NeoQCP.QCustomPlot())
    follower.linkTo(source, lambda c: "not a number", lambda f: f)
    source.setRange(NeoQCP.QCPRange(0, 10))
    assert any(isinstance(item.exc_value, TypeError) for item in reported)


def test_a_link_function_that_links_again_does_not_crash_or_leave_nan(qapp):
    source, follower = axes_of(NeoQCP.QCustomPlot())
    calls = []

    def relinking(c):
        if not calls:
            calls.append(c)
            follower.linkTo(source, lambda x: 3.0 * x, lambda y: y / 3.0)
        return 2.0 * c

    follower.linkTo(source, relinking, lambda f: f / 2.0)
    source.setRange(NeoQCP.QCPRange(0, 10))
    assert follower.range().lower == pytest.approx(0.0)
    assert follower.range().upper == pytest.approx(20.0)


def test_a_range_slot_that_links_again_does_not_crash_or_leave_nan(qapp):
    source, follower = axes_of(NeoQCP.QCustomPlot())
    follower.linkTo(source, lambda c: 2.0 * c, lambda f: f / 2.0)
    seen = []

    def relink(_):
        if not seen:
            seen.append(True)
            follower.linkTo(source, lambda c: 3.0 * c, lambda f: f / 3.0)

    follower.rangeChanged.connect(relink)
    source.setRange(NeoQCP.QCPRange(0, 10))
    assert follower.range().upper == pytest.approx(30.0)


def linked_pair_with_weighty_callable():
    plot = NeoQCP.QCustomPlot()
    source, follower = axes_of(plot)
    weighty = Weighty()
    follower.linkTo(source, lambda c, keep=weighty: c, lambda f: f)
    return plot, source, follower, weakref.ref(weighty)


def test_unlink_releases_the_link_callables(qapp):
    plot, source, follower, ref = linked_pair_with_weighty_callable()
    gc.collect()
    assert ref() is not None
    follower.unlink()
    gc.collect()
    assert ref() is None


def test_a_removed_follower_releases_its_link_callables(qapp):
    plot, source, follower, ref = linked_pair_with_weighty_callable()
    plot.axisRect().removeAxis(follower)
    shiboken6.delete(follower)
    del follower
    gc.collect()
    QTest.qWait(0)
    assert ref() is None
    source.setRange(NeoQCP.QCPRange(0, 1))


def test_a_link_function_that_unlinks_then_returns_is_safe(qapp):
    source, follower = axes_of(NeoQCP.QCustomPlot())

    def unlinking(c):
        follower.unlink()
        return c

    follower.linkTo(source, unlinking, lambda f: f)
    source.setRange(NeoQCP.QCPRange(0, 10))
    gc.collect()


def test_a_link_function_that_unlinks_then_raises_is_safe(qapp, monkeypatch):
    monkeypatch.setattr(sys, "unraisablehook", lambda _: None)
    source, follower = axes_of(NeoQCP.QCustomPlot())

    def unlinking(c):
        follower.unlink()
        gc.collect()
        raise ZeroDivisionError("after unlink")

    follower.linkTo(source, unlinking, lambda f: f)
    source.setRange(NeoQCP.QCPRange(0, 10))
    gc.collect()


def test_a_link_object_held_only_by_the_link_that_links_again_is_safe(qapp):
    source, follower = axes_of(NeoQCP.QCustomPlot())

    class Relinker:
        def __call__(self, c):
            follower.linkTo(source, lambda x: x, lambda y: y)
            gc.collect()
            return c

    follower.linkTo(source, Relinker(), lambda f: f)
    source.setRange(NeoQCP.QCPRange(0, 10))
    gc.collect()
    assert follower.range().upper == pytest.approx(10.0)


def test_a_source_removed_while_linked_leaves_the_follower_finite(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    source = rect.axis(NeoQCP.QCPAxis.atLeft)
    follower = rect.axis(NeoQCP.QCPAxis.atRight)
    follower.linkTo(source, lambda c: 2.0 * c, lambda f: f / 2.0)
    source.setRange(NeoQCP.QCPRange(0, 10))
    rect.removeAxis(source)
    shiboken6.delete(source)
    del source
    gc.collect()
    QTest.qWait(0)
    plot.replot()
    assert np.isfinite(follower.range().lower) and np.isfinite(follower.range().upper)


def test_unlink_relink_then_follower_death_drops_the_state(qapp):
    plot, source, follower, ref = linked_pair_with_weighty_callable()
    follower.unlink()
    follower.linkTo(source, lambda c: c, lambda f: f)
    plot.axisRect().removeAxis(follower)
    shiboken6.delete(follower)
    del follower
    gc.collect()
    QTest.qWait(0)
    assert ref() is None


def delete_axis(plot, axis):
    plot.axisRect().removeAxis(axis)
    shiboken6.delete(axis)


def test_a_forward_function_that_deletes_its_own_axis_is_safe(qapp):
    plot = NeoQCP.QCustomPlot()
    source, follower = axes_of(plot)
    armed = []

    def deleting(c):
        if armed:
            armed.clear()
            delete_axis(plot, follower)
        return 2.0 * c

    follower.linkTo(source, deleting, lambda f: f / 2.0)
    armed.append(True)
    source.setRange(NeoQCP.QCPRange(0, 10))
    assert not shiboken6.isValid(follower)
    source.setRange(NeoQCP.QCPRange(0, 5))


def test_an_inverse_function_that_deletes_its_own_axis_is_safe(qapp):
    plot = NeoQCP.QCustomPlot()
    source, follower = axes_of(plot)
    armed = []

    def deleting(f):
        if armed:
            armed.clear()
            delete_axis(plot, follower)
        return f / 2.0

    follower.linkTo(source, lambda c: 2.0 * c, deleting)
    armed.append(True)
    follower.setRange(NeoQCP.QCPRange(0, 20))
    assert not armed
    source.setRange(NeoQCP.QCPRange(0, 5))


# Colour gradients: a gradient object drives a colour map as well as a preset does.


def test_gradient_object_has_stops_and_colours(qapp):
    gradient = NeoQCP.QCPColorGradient(NeoQCP.QCPColorGradient.gpCold)
    gradient.setColorStops({0.0: QColor(255, 255, 255), 1.0: QColor(0, 0, 0)})
    assert isinstance(gradient.color(0.5, NeoQCP.QCPRange(0, 1)), int)


def test_colour_map_takes_a_gradient_object(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    gradient = NeoQCP.QCPColorGradient()
    gradient.setColorStops({0.0: QColor(0, 0, 255), 1.0: QColor(255, 0, 0)})
    x = np.arange(3.0)
    colour_map = rect.colorMap(x, x, np.ones((3, 3)), gradient=gradient)
    assert colour_map is not None


def test_colour_map_takes_a_preset(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    x = np.arange(3.0)
    assert rect.colorMap(x, x, np.ones((3, 3)), gradient=NeoQCP.QCPColorGradient.gpInferno) is not None


# Error bars: attached to a plottable, the errors are numpy arrays.


def test_error_bars_attach_to_a_plottable(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    graph = graph_on(rect)
    bars = NeoQCP.QCPErrorBars.attachTo(graph, errorType=NeoQCP.QCPErrorBars.etKeyError)
    assert isinstance(bars, NeoQCP.QCPErrorBars)


def test_error_bars_take_one_or_two_numpy_error_arrays(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    graph = graph_on(rect)
    bars = NeoQCP.QCPErrorBars.attachTo(graph, errorType=NeoQCP.QCPErrorBars.etValueError)
    bars.setData(np.array([0.1, 0.2, 0.3]))
    bars.setData(np.array([0.1, 0.2, 0.3]), np.array([0.2, 0.2, 0.2]))


def test_error_bars_refuse_minus_and_plus_of_different_lengths(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    bars = NeoQCP.QCPErrorBars.attachTo(graph_on(rect))
    with pytest.warns(NeoQCP.MisuseWarning):
        bars.setData(np.array([0.1, 0.2]), np.array([0.1, 0.2, 0.3]))


# Bar groups: a plot makes the group and the bars join it.


def test_bars_join_a_bars_group(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    a = rect.bar([0.0, 1.0], [1.0, 2.0])
    b = rect.bar([0.0, 1.0], [2.0, 1.0])
    group = plot.barsGroup()
    assert isinstance(group, NeoQCP.QCPBarsGroup)
    a.setBarsGroup(group)
    b.setBarsGroup(group)


def axis_on(scale, lower, upper):
    plot = NeoQCP.QCustomPlot()
    plot.resize(400, 300)
    axis = plot.axisRect().xAxis()
    axis.setScale(scale)
    axis.setRange(lower, upper)
    plot.replot()
    return axis


def test_a_log_axis_spaces_decades_equally(qapp):
    axis = axis_on(NeoQCP.QCPScale.log(), 1.0, 100.0)
    one, ten, hundred = (axis.coordToPixel(v) for v in (1.0, 10.0, 100.0))
    assert ten - one == pytest.approx(hundred - ten)
    assert one < ten < hundred


def test_a_symlog_axis_is_odd_around_zero(qapp):
    axis = axis_on(NeoQCP.QCPScale.symlog(), -100.0, 100.0)
    zero = axis.coordToPixel(0.0)
    for value in (1.0, 10.0, 100.0):
        assert axis.coordToPixel(value) - zero == pytest.approx(zero - axis.coordToPixel(-value))
    assert axis.coordToPixel(-100.0) < axis.coordToPixel(-10.0) < zero < axis.coordToPixel(10.0)


# Reading an axis's ticker back.


def test_a_new_axis_has_a_plain_ticker(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    assert type(axis.ticker()) is NeoQCP.QCPAxisTicker


def test_the_ticker_read_back_is_the_one_that_was_set(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    ticker = NeoQCP.QCPAxisTickerDateTime()
    axis.setTicker(ticker)
    assert axis.ticker() is ticker


def test_a_default_ticker_read_back_is_the_axis_own_ticker(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    axis.ticker().setTickStepStrategy(NeoQCP.QCPAxisTicker.TickStepStrategy.tssMeetTickCount)
    assert axis.ticker().tickStepStrategy() == NeoQCP.QCPAxisTicker.TickStepStrategy.tssMeetTickCount


def test_a_default_ticker_read_back_outlives_its_replacement(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    old = axis.ticker()
    axis.setTicker(NeoQCP.QCPAxisTickerText())
    gc.collect()
    old.setTickStepStrategy(NeoQCP.QCPAxisTicker.TickStepStrategy.tssMeetTickCount)
    assert old.tickStepStrategy() == NeoQCP.QCPAxisTicker.TickStepStrategy.tssMeetTickCount


def test_a_default_ticker_read_back_outlives_its_plot(qapp):
    plot = NeoQCP.QCustomPlot()
    ticker = plot.axisRect().xAxis().ticker()
    shiboken6.delete(plot)
    gc.collect()
    ticker.setTickStepStrategy(NeoQCP.QCPAxisTicker.TickStepStrategy.tssMeetTickCount)
    assert ticker.tickStepStrategy() == NeoQCP.QCPAxisTicker.TickStepStrategy.tssMeetTickCount


def test_the_ticker_signal_and_property_give_the_ticker(qapp):
    plot = NeoQCP.QCustomPlot()
    axis = plot.xAxis
    heard = []
    axis.tickerChanged.connect(lambda ticker: heard.append(ticker))
    ticker = NeoQCP.QCPAxisTickerLog()
    axis.setTicker(ticker)
    assert heard == [ticker]
    assert axis.property("ticker") is ticker


def test_a_ticker_read_back_can_be_given_to_another_axis(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    first, second = rect.xAxis(), rect.yAxis()
    second.setTicker(first.ticker())
    assert second.ticker() is first.ticker()
    second.setTicker(NeoQCP.QCPAxisTickerText())
    gc.collect()
    first.ticker().tickStepStrategy()


# Selection look: the decorator handle a plottable hands out changes the pen and brush.


def test_the_selection_decorator_handle_changes_pen_and_brush(qapp):
    from PySide6.QtGui import QBrush, QColor, QPen

    plot = NeoQCP.QCustomPlot()
    line = plot.axisRect().line([1.0, 2.0], [3.0, 4.0])
    line.selectionDecorator().setPen(QPen(QColor("red"), 3))
    line.selectionDecorator().setBrush(QBrush(QColor("blue")))
    assert line.selectionDecorator().pen().color() == QColor("red")
    assert line.selectionDecorator().pen().width() == 3
    assert line.selectionDecorator().brush().color() == QColor("blue")


def test_a_decorator_remembers_it_was_styled_and_copies_the_flag(qapp):
    from PySide6.QtGui import QPen

    decorator = NeoQCP.QCPSelectionDecorator()
    assert decorator.isStyled() is False
    decorator.setPen(QPen(QColor("red")))
    assert decorator.isStyled() is True
    copy = NeoQCP.QCPSelectionDecorator()
    copy.copyFrom(decorator)
    assert copy.isStyled() is True
    fresh = NeoQCP.QCPSelectionDecorator()
    copy.copyFrom(fresh)
    assert copy.isStyled() is False
    bracket = NeoQCP.QCPSelectionDecoratorBracket()
    assert bracket.isStyled() is False
    bracket.setBracketWidth(8)
    assert bracket.isStyled() is True


def test_fresh_decorators_stay_unstyled(qapp):
    from PySide6.QtGui import QColor

    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    plottables = (rect.line([0.0, 1.0], [0.0, 1.0]),
                  rect.curve([0.0, 1.0], [0.0, 1.0], [0.0, 1.0]),
                  rect.bar([0.0, 1.0], [1.0, 2.0]),
                  rect.candlestick([0.0, 1.0], [1.0, 2.0], [2.0, 3.0], [0.5, 1.5], [1.5, 2.5]))
    assert all(plottable.selectionDecorator().isStyled() is False for plottable in plottables)
    assert plottables[2].selectionDecorator().brush().color() == QColor(160, 160, 255)
    plot.setTheme(NeoQCP.QCPTheme.dark(plot))
    assert all(plottable.selectionDecorator().isStyled() is False for plottable in plottables)


# Label renderers: an axis names the typesetter of its label; None gives the default one.


def test_an_axis_label_renderer_is_never_none(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    assert isinstance(axis.labelRenderer(), NeoQCP.QCPLabelRenderer)
    axis.setLabelRenderer(None)
    assert isinstance(axis.labelRenderer(), NeoQCP.QCPLabelRenderer)


def test_a_label_renderer_measures_text(qapp):
    from PySide6.QtGui import QFont

    renderer = NeoQCP.QCustomPlot().axisRect().xAxis().labelRenderer()
    short, long = renderer.measure(QFont(), "a"), renderer.measure(QFont(), "a much longer label")
    assert 0 < short.width() < long.width()


def test_plain_measure_and_elide_take_none_for_the_renderer(qapp):
    from PySide6.QtGui import QFont, QFontMetrics

    font = QFont()
    assert NeoQCP.QCPLabelRenderer.measureWith(None, font, "label").width() >= QFontMetrics(font).horizontalAdvance("label")
    assert NeoQCP.QCPLabelRenderer.elideWith(None, font, "a long label", 5) != "a long label"


def test_an_axis_takes_a_label_renderer_read_from_another_axis(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    rect.yAxis().setLabelRenderer(rect.xAxis().labelRenderer())
    rect.yAxis().setLabelRenderer(None)


def test_a_label_renderer_must_be_a_label_renderer_or_none(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    with pytest.raises(TypeError):
        axis.setLabelRenderer("plain")


def test_a_selection_decorator_is_invalid_once_its_plot_is_gone(qapp):
    plot = NeoQCP.QCustomPlot()
    decorator = plot.axisRect().line([1.0, 2.0], [3.0, 4.0]).selectionDecorator()
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        decorator.pen()




# Installing a selection decorator: the plottable owns it from then on.


def a_line(plot):
    return plot.axisRect().line([1.0, 2.0], [3.0, 4.0])


def test_an_installed_bracket_is_read_back_as_the_same_object(qapp):
    plot = NeoQCP.QCustomPlot()
    line = a_line(plot)
    bracket = NeoQCP.QCPSelectionDecoratorBracket()
    bracket.setBracketStyle(NeoQCP.QCPSelectionDecoratorBracket.BracketStyle.bsPlus)
    bracket.setBracketWidth(11)
    line.setSelectionDecorator(bracket)
    assert line.selectionDecorator() is bracket
    assert bracket.bracketWidth().px == 11.0
    assert bracket.bracketStyle() == NeoQCP.QCPSelectionDecoratorBracket.BracketStyle.bsPlus


def test_a_replaced_decorator_raises_instead_of_crashing(qapp):
    plot = NeoQCP.QCustomPlot()
    line = a_line(plot)
    old = line.selectionDecorator()
    line.setSelectionDecorator(NeoQCP.QCPSelectionDecoratorBracket())
    with pytest.raises(RuntimeError):
        old.pen()
    first = NeoQCP.QCPSelectionDecoratorBracket()
    line.setSelectionDecorator(first)
    line.setSelectionDecorator(NeoQCP.QCPSelectionDecorator())
    with pytest.raises(RuntimeError):
        first.bracketWidth()


def test_an_installed_decorator_raises_once_its_plot_is_deleted(qapp):
    plot = NeoQCP.QCustomPlot()
    bracket = NeoQCP.QCPSelectionDecoratorBracket()
    a_line(plot).setSelectionDecorator(bracket)
    shiboken6.delete(plot)
    with pytest.raises(RuntimeError):
        bracket.bracketWidth()


def test_an_installed_decorator_raises_once_its_plottable_is_removed(qapp):
    from PySide6.QtCore import QCoreApplication, QEvent

    plot = NeoQCP.QCustomPlot()
    line = a_line(plot)
    bracket = NeoQCP.QCPSelectionDecoratorBracket()
    line.setSelectionDecorator(bracket)
    plot.removePlottable(line)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
    with pytest.raises(RuntimeError):
        bracket.bracketWidth()


def test_the_default_decorator_raises_once_its_plottable_is_removed(qapp):
    from PySide6.QtCore import QCoreApplication, QEvent

    plot = NeoQCP.QCustomPlot()
    line = a_line(plot)
    decorator = line.selectionDecorator()
    plot.removePlottable(line)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
    with pytest.raises(RuntimeError):
        decorator.pen()


def test_setting_none_removes_the_decorator(qapp):
    plot = NeoQCP.QCustomPlot()
    line = a_line(plot)
    old = line.selectionDecorator()
    line.setSelectionDecorator(None)
    assert line.selectionDecorator() is None
    with pytest.raises(RuntimeError):
        old.pen()


def test_a_decorator_must_be_a_decorator(qapp):
    line = a_line(NeoQCP.QCustomPlot())
    with pytest.raises(TypeError):
        line.setSelectionDecorator("bracket")
    assert line.selectionDecorator() is not None


def test_a_decorator_installed_on_one_plottable_is_refused_on_another(qapp):
    plot = NeoQCP.QCustomPlot()
    first, second = a_line(plot), a_line(plot)
    bracket = NeoQCP.QCPSelectionDecoratorBracket()
    first.setSelectionDecorator(bracket)
    with pytest.raises(ValueError, match="already installed"):
        second.setSelectionDecorator(bracket)
    with pytest.raises(ValueError, match="already installed"):
        second.setSelectionDecorator(first.selectionDecorator())
    assert first.selectionDecorator() is bracket
    bracket.bracketWidth()


def test_installing_the_installed_decorator_again_changes_nothing(qapp):
    line = a_line(NeoQCP.QCustomPlot())
    bracket = NeoQCP.QCPSelectionDecoratorBracket()
    line.setSelectionDecorator(bracket)
    line.setSelectionDecorator(bracket)
    assert line.selectionDecorator() is bracket
    bracket.bracketWidth()


def test_a_python_ticker_survives_the_deletion_of_its_plot(qapp):
    plot = NeoQCP.QCustomPlot()
    ticker = NeoQCP.QCPAxisTickerText()
    plot.axisRect().xAxis().setTicker(ticker)
    shiboken6.delete(plot)
    gc.collect()
    ticker.addTick(1.0, "one")


def test_a_decorator_reusing_a_removed_decorators_address_stays_valid_after_the_plot_dies(qapp):
    plot = NeoQCP.QCustomPlot()
    line = a_line(plot)
    first = NeoQCP.QCPSelectionDecorator()
    line.setSelectionDecorator(first)
    old_address = shiboken6.getCppPointer(first)[0]
    line.setSelectionDecorator(None)
    del first
    kept = []
    for _ in range(200):
        fresh = NeoQCP.QCPSelectionDecorator()
        if shiboken6.getCppPointer(fresh)[0] == old_address:
            break
        kept.append(fresh)
    else:
        pytest.skip("the allocator did not reuse the freed address within 200 allocations (ASan quarantines freed memory; "
                    "other platforms differ): the case is not exercised")
    shiboken6.delete(plot)
    fresh.pen()


# QObject.setProperty reaches Q_PROPERTY writers the bindings keep private. For the properties whose writer takes
# ownership (selectionDecorator) it goes through the same glue as setSelectionDecorator; every other pointer-valued
# property takes a part the plot already owns, and is pinned as safe (the probe runs in a fresh interpreter so a
# crash fails the test, not the run).

SET_PROPERTY_PROBE = """
import gc, os, sys
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
import shiboken6
from PySide6.QtWidgets import QApplication
import NeoQCP as P

app = QApplication([])
plot = P.QCustomPlot()
line = plot.axisRect().line([1.0, 2.0], [3.0, 4.0])
old = line.selectionDecorator()
case = sys.argv[1]
if case == "install_then_drop":
    d = P.QCPSelectionDecorator()
    assert line.setProperty("selectionDecorator", d) is True
    assert line.selectionDecorator() is d
    del d
    gc.collect()
elif case == "replaced_wrapper":
    assert line.setProperty("selectionDecorator", P.QCPSelectionDecorator()) is True
    try:
        old.pen()
    except RuntimeError:
        pass
    else:
        raise SystemExit("the replaced wrapper still answers")
elif case == "none":
    assert line.setProperty("selectionDecorator", None) is True
    assert line.selectionDecorator() is None
elif case == "wrong_type":
    try:
        line.setProperty("selectionDecorator", "bracket")
    except TypeError:
        pass
    else:
        raise SystemExit("no TypeError")
elif case == "already_installed":
    other = plot.axisRect().line([1.0, 2.0], [3.0, 4.0])
    try:
        other.setProperty("selectionDecorator", line.selectionDecorator())
    except ValueError:
        pass
    else:
        raise SystemExit("no ValueError")
elif case == "ordinary":
    assert line.setProperty("visible", False) is True
    assert line.visible() is False
shiboken6.delete(plot)
gc.collect()
print("DONE")
"""


@pytest.mark.parametrize("case", ["install_then_drop", "replaced_wrapper", "none", "wrong_type",
                                  "already_installed", "ordinary"])
def test_set_property_on_selection_decorator_goes_through_the_setter(case):
    import subprocess
    import sys

    result = subprocess.run([sys.executable, "-c", SET_PROPERTY_PROBE, case], capture_output=True, text=True, timeout=300)
    assert result.returncode == 0, result.stderr[-600:]
    assert result.stdout.strip().endswith("DONE")


OTHER_POINTER_PROPERTIES = """
import gc, os
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
import shiboken6
from PySide6.QtWidgets import QApplication
import NeoQCP as P

app = QApplication([])


def fresh():
    plot = P.QCustomPlot()
    rect = plot.axisRect()
    return dict(plot=plot, rect=rect, x=rect.xAxis(), y=rect.yAxis(), line=rect.line([1.0, 2.0], [3.0, 4.0]),
                layer=plot.layer(0), theme=P.QCPTheme(), cscale=P.QCPColorScale(plot), cmap=rect.addColorMap(),
                item=plot.addRect(), rect2=plot.createAxisRect(), zoom=plot.addZoomIndicator(),
                tracer=P.QCPItemTracer(plot))

CASES = [("plot", "theme", "theme"), ("plot", "theme", None), ("plot", "currentLayer", "layer"),
         ("x", "labelRenderer", None), ("line", "colorScale", "cscale"), ("cmap", "colorScale", None),
         ("line", "keyAxis", "y"), ("line", "valueAxis", "x"), ("line", "layer", "layer"),
         ("item", "clipAxisRect", "rect2"), ("item", "clipAxisRect", None), ("zoom", "inset", "rect2"),
         ("tracer", "target", None)]
for owner, name, value in CASES:
    z = fresh()
    assert z[owner].setProperty(name, z[value] if value else None) in (True, False)
    shiboken6.delete(z["plot"])
    z.clear()
    gc.collect()
try:
    fresh()["line"].setProperty("system", None)
except RuntimeError:
    pass
print("DONE")
"""


def test_set_property_on_the_other_pointer_properties_is_safe():
    import subprocess
    import sys

    result = subprocess.run([sys.executable, "-c", OTHER_POINTER_PROPERTIES], capture_output=True, text=True, timeout=300)
    assert result.returncode == 0, result.stderr[-600:]
    assert result.stdout.strip().endswith("DONE")


def test_set_property_with_an_unknown_name_sets_a_dynamic_property_like_qobject(qapp):
    from PySide6.QtCore import QObject

    line = a_line(NeoQCP.QCustomPlot())
    plain = QObject()
    assert line.setProperty("nope", 5) is plain.setProperty("nope", 5) is False
    assert line.property("nope") == plain.property("nope") == 5


def test_set_property_with_an_unconvertible_value_returns_false_and_changes_nothing(qapp):
    line = a_line(NeoQCP.QCustomPlot())
    assert line.setProperty("visible", object()) is False
    assert line.visible() is True


SNAKE_CASE_PROBE = """
import gc, os, sys
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
import shiboken6
from PySide6.QtWidgets import QApplication
import NeoQCP as P
from __feature__ import snake_case
if sys.argv[1] == "true_property":
    from __feature__ import true_property

app = QApplication([])
plot = P.QCustomPlot()
line = plot.axis_rect().line([1.0, 2.0], [3.0, 4.0])
d = P.QCPSelectionDecorator()
assert line.set_property("selectionDecorator", d) is True
try:
    line.set_property("selectionDecorator", "bracket")
except TypeError:
    pass
else:
    raise SystemExit("set_property skipped the glue: no TypeError")
del d
gc.collect()
shiboken6.delete(plot)
gc.collect()
print("DONE")
"""


@pytest.mark.parametrize("features", ["snake_case", "true_property"])
def test_the_snake_case_set_property_takes_the_same_route(features):
    import subprocess
    import sys

    result = subprocess.run([sys.executable, "-c", SNAKE_CASE_PROBE, features], capture_output=True, text=True, timeout=300)
    assert result.returncode == 0, result.stderr[-600:]
    assert result.stdout.strip().endswith("DONE")


# Nothing a Python-made part installed on a plot may keep the plot alive once Python drops every name.


def plot_dies_after(build):
    import weakref

    plot = NeoQCP.QCustomPlot()
    build(plot)
    ref = weakref.ref(plot)
    del plot
    gc.collect()
    return ref() is None


def test_an_installed_decorator_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        a_line(plot).setSelectionDecorator(NeoQCP.QCPSelectionDecoratorBracket())

    assert plot_dies_after(build)


def test_a_read_back_installed_decorator_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        line = a_line(plot)
        line.setSelectionDecorator(NeoQCP.QCPSelectionDecoratorBracket())
        line.selectionDecorator().pen()

    assert plot_dies_after(build)


def test_a_replaced_decorator_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        line = a_line(plot)
        line.setSelectionDecorator(NeoQCP.QCPSelectionDecoratorBracket())
        line.setSelectionDecorator(NeoQCP.QCPSelectionDecoratorBracket())

    assert plot_dies_after(build)


def test_a_decorator_set_to_none_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        line = a_line(plot)
        line.setSelectionDecorator(NeoQCP.QCPSelectionDecoratorBracket())
        line.setSelectionDecorator(None)

    assert plot_dies_after(build)


def test_a_python_made_selection_rect_read_back_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        plot.setSelectionRect(NeoQCP.QCPSelectionRect(plot))
        plot.selectionRect()

    assert plot_dies_after(build)


def test_a_python_made_bars_group_read_back_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        bars = plot.axisRect().bar([0.0, 1.0], [1.0, 2.0])
        bars.setBarsGroup(NeoQCP.QCPBarsGroup(plot))
        bars.barsGroup()

    assert plot_dies_after(build)


def test_a_replaced_decorator_is_refused_as_dead_not_as_installed(qapp):
    plot = NeoQCP.QCustomPlot()
    line, other = a_line(plot), a_line(plot)
    first = NeoQCP.QCPSelectionDecoratorBracket()
    line.setSelectionDecorator(first)
    line.setSelectionDecorator(NeoQCP.QCPSelectionDecoratorBracket())
    with pytest.raises(RuntimeError):
        other.setSelectionDecorator(first)
    default = line.selectionDecorator()
    line.setSelectionDecorator(NeoQCP.QCPSelectionDecoratorBracket())
    with pytest.raises(RuntimeError):
        other.setSelectionDecorator(default)


# The leak depends on the wrapper's state (a Python-made part C++ adopted), not on the part's type.


def test_a_python_made_theme_read_back_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        plot.setTheme(NeoQCP.QCPTheme(plot))
        plot.theme()

    assert plot_dies_after(build)


def test_a_python_made_title_read_back_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        plot.plotLayout().addElement(0, 0, NeoQCP.QCPTextElement(plot, "Title"))
        plot.plotLayout().element(0, 0)

    assert plot_dies_after(build)


def test_a_python_made_polar_area_read_back_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        plot.plotLayout().clear()
        plot.plotLayout().addElement(0, 0, NeoQCP.QCPPolarArea(plot))
        plot.plotLayout().element(0, 0)

    assert plot_dies_after(build)


def test_a_selection_rect_read_back_through_find_children_does_not_keep_the_plot_alive(qapp):
    def build(plot):
        plot.setSelectionRect(NeoQCP.QCPSelectionRect(plot))
        plot.findChildren(NeoQCP.QCPSelectionRect)

    assert plot_dies_after(build)


def test_a_dead_python_made_part_raises_instead_of_crashing(qapp):
    import weakref

    plot = NeoQCP.QCustomPlot()
    title = NeoQCP.QCPTextElement(plot, "Title")
    plot.plotLayout().addElement(0, 0, title)
    ref = weakref.ref(plot)
    del plot
    gc.collect()
    assert ref() is None
    with pytest.raises(RuntimeError):
        title.text()


def test_a_removed_axis_beside_a_live_one_raises(qapp):
    from PySide6.QtCore import QCoreApplication, QEvent

    rect = NeoQCP.QCustomPlot().axisRect()
    top = rect.axis(NeoQCP.QCPAxis.atTop)
    rect.removeAxis(top)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    before = rect.rangeDragAxes(Qt.Horizontal)
    with pytest.raises(RuntimeError):
        rect.setRangeDragAxes([top], [rect.axis(NeoQCP.QCPAxis.atLeft)])
    assert rect.rangeDragAxes(Qt.Horizontal) == before
    with pytest.raises(RuntimeError):
        rect.removeAxis(top)


def test_rescales_take_named_options(qapp):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0, 2.0, 10.0], [0.0, 1.0, 2.0, 10.0])
    axis = plot.axisRect().xAxis()
    axis.rescale(margin=0.1)
    assert (axis.range().lower, axis.range().upper) == pytest.approx((-1.0, 11.0))
    plot.rescaleAxes(margin=0)
    assert (axis.range().lower, axis.range().upper) == pytest.approx((0.0, 10.0))

    axis.setRange(-20, 2)
    graph.rescaleValueAxis(inKeyRange=True)
    assert plot.axisRect().yAxis().range().upper == pytest.approx(2.1)
    graph.rescaleAxes(onlyEnlarge=True)
    assert axis.range().lower <= -20

    graph.setVisible(False)
    axis.setRange(3, 4)
    axis.rescale()
    assert axis.range().lower == 3
    axis.rescale(onlyVisible=False)
    assert axis.range().lower == pytest.approx(-0.5)


@pytest.mark.parametrize("call", [
    lambda plot, graph: plot.rescaleAxes(0.1),
    lambda plot, graph: plot.axisRect().xAxis().rescale(0.1),
    lambda plot, graph: graph.rescaleAxes(0.1),
    lambda plot, graph: graph.rescaleValueAxis(0.1),
    lambda plot, graph: plot.axisRect().colorScale().rescaleDataRange(0.1),
    lambda plot, graph: plot.rescaleAxes(margin="wide"),
])
def test_a_rescale_refuses_a_bare_number(qapp, call):
    plot = NeoQCP.QCustomPlot()
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    with pytest.raises(TypeError):
        call(plot, graph)
