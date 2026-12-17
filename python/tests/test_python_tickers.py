"""Python ticker hooks: a QCPAxisTicker subclass supplies tick positions and labels."""

import contextlib
import sys

import numpy as np
import pytest

import NeoQCP
from NeoQCP import QCP, QCPAxisTicker, QCPAxisTickerFixed


@contextlib.contextmanager
def _unraisable_reports():
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


class KmTicker(QCPAxisTicker):
    def getTickStep(self, range):
        return 5.0

    def getSubTickCount(self, tickStep):
        return 0

    def getTickLabel(self, tick, locale, formatChar, precision):
        return f"{tick:g} km"

    def createTickVector(self, tickStep, range):
        return [0.0, 5.0, 10.0]

    def createSubTickVector(self, subTickCount, ticks):
        return []

    def createLabelVector(self, ticks, locale, formatChar, precision):
        return [f"{tick:g} km" for tick in ticks]


class KmFixedTicker(QCPAxisTickerFixed):
    def getTickLabel(self, tick, locale, formatChar, precision):
        return f"{tick:g} km"


def _plot_with_ticker(qapp, ticker):
    plot = NeoQCP.QCustomPlot()
    plot.resize(480, 320)
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(ticker)
    plot.replot()
    return plot, axis


def test_python_ticker_provides_tick_positions_and_labels(qapp):
    ticker = KmTicker()
    plot, axis = _plot_with_ticker(qapp, ticker)
    assert axis.ticker() is ticker
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert axis.tickVectorLabels() == ["0 km", "5 km", "10 km"]


def test_fixed_ticker_subclass_overriding_only_get_tick_label_keeps_its_step(qapp):
    ticker = KmFixedTicker()
    ticker.setTickStep(2.0)
    plot, axis = _plot_with_ticker(qapp, ticker)
    assert axis.tickVector() == pytest.approx([0.0, 2.0, 4.0, 6.0, 8.0, 10.0])
    assert axis.tickVectorLabels() == ["0 km", "2 km", "4 km", "6 km", "8 km", "10 km"]


def test_generate_is_not_a_python_override_point(qapp):
    class DefyingGenerate(KmTicker):
        def __init__(self):
            super().__init__()
            self.generate_calls = 0

        def generate(self, *args):
            self.generate_calls += 1
            return []

    ticker = DefyingGenerate()
    plot, axis = _plot_with_ticker(qapp, ticker)
    assert ticker.generate_calls == 0
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert axis.tickVectorLabels() == ["0 km", "5 km", "10 km"]


def _raising_ticker(hook):
    def fail(self, *args):
        raise RuntimeError(f"{hook} boom")

    return type(f"Raising_{hook}", (QCPAxisTicker,), {hook: fail})()


@pytest.mark.parametrize("hook", [
    "getTickStep", "getSubTickCount", "getTickLabel",
    "createTickVector", "createSubTickVector", "createLabelVector",
])
def test_a_raising_hook_reports_once_and_produces_no_ticks_or_labels(qapp, hook):
    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(_raising_ticker(hook))
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert f"{hook} boom" in str(reports[0])

    assert axis.tickVector() == []
    assert axis.subTickVector() == []
    assert axis.tickVectorLabels() == []

    # Positive control in the same plot: a working ticker draws ticks/labels.
    axis.setTicker(KmTicker())
    plot.replot()
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert axis.tickVectorLabels() == ["0 km", "5 km", "10 km"]


def _wrong_typed_ticker(hook, value):
    def bad(self, *args):
        return value

    return type(f"Wrong_{hook}", (QCPAxisTicker,), {hook: bad})()


@pytest.mark.parametrize("hook,value", [
    ("getTickStep", "bad"),
    ("getSubTickCount", "bad"),
    ("getTickLabel", 42),
    ("createTickVector", None),
    ("createSubTickVector", ["bad"]),
    ("createLabelVector", [object()]),
])
def test_a_wrong_typed_hook_reports_and_produces_no_ticks_or_labels(qapp, hook, value):
    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(_wrong_typed_ticker(hook, value))
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], TypeError)
    assert axis.tickVector() == []
    assert axis.subTickVector() == []
    assert axis.tickVectorLabels() == []

    axis.setTicker(KmTicker())
    plot.replot()
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert axis.tickVectorLabels() == ["0 km", "5 km", "10 km"]


def test_a_recovering_hook_is_called_again_on_the_next_frame(qapp):
    class RecoveringTicker(KmTicker):
        def __init__(self):
            super().__init__()
            self.calls = 0

        def createTickVector(self, tickStep, range):
            self.calls += 1
            if self.calls == 1:
                return None
            return [0.0, 5.0, 10.0]

    ticker = RecoveringTicker()
    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(ticker)
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], TypeError)
    assert axis.tickVector() == []
    with _unraisable_reports() as reports:
        plot.replot()
    assert reports == []
    assert ticker.calls == 2
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert axis.tickVectorLabels() == ["0 km", "5 km", "10 km"]


def test_a_python_subclass_calls_every_tick_hook_through_super(qapp):
    class ForwardingTicker(KmTicker):
        def getTickStep(self, range):
            return super().getTickStep(range)

        def getSubTickCount(self, tickStep):
            return super().getSubTickCount(tickStep)

        def getTickLabel(self, tick, locale, formatChar, precision):
            return super().getTickLabel(tick, locale, formatChar, precision)

        def createTickVector(self, tickStep, range):
            return super().createTickVector(tickStep, range)

        def createSubTickVector(self, subTickCount, ticks):
            return super().createSubTickVector(subTickCount, ticks)

        def createLabelVector(self, ticks, locale, formatChar, precision):
            return super().createLabelVector(ticks, locale, formatChar, precision)

    plot, axis = _plot_with_ticker(qapp, ForwardingTicker())
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert axis.tickVectorLabels() == ["0 km", "5 km", "10 km"]


class MatrixTicker(QCPAxisTicker):
    def getTickStep(self, range):
        return 5.0

    def getSubTickCount(self, tickStep):
        return 1

    def getTickLabel(self, tick, locale, formatChar, precision):
        return f"{tick:g}"

    def createTickVector(self, tickStep, range):
        return [0.0, 5.0, 10.0]

    def createSubTickVector(self, subTickCount, ticks):
        return [2.5, 7.5]


WRONG_VALUES = {
    "getTickStep": "bad",
    "getSubTickCount": "bad",
    "getTickLabel": 42,
    "createTickVector": None,
    "createSubTickVector": None,
    "createLabelVector": [object()],
}
HOOKS = list(WRONG_VALUES)


def _matrix_cases():
    cases = []
    for mode in ("raise", "wrong"):
        for hook in HOOKS:
            for labels in (True, False):
                for subticks in (True, False):
                    if hook in ("getTickLabel", "createLabelVector") and not labels:
                        continue
                    if hook in ("getSubTickCount", "createSubTickVector") and not subticks:
                        continue
                    cases.append(pytest.param(
                        hook, mode, labels, subticks,
                        id=f"{hook}-{mode}-labels-{int(labels)}-subticks-{int(subticks)}"))
    return cases


def _matrix_ticker(hook, mode):
    def init(self):
        MatrixTicker.__init__(self)
        self.calls = 0

    def method(self, *args):
        self.calls += 1
        if self.calls == 1:
            if mode == "raise":
                raise RuntimeError(f"{hook} boom")
            return WRONG_VALUES[hook]
        if hook == "createLabelVector":
            return [f"{tick:g}" for tick in args[0]]
        return getattr(MatrixTicker, hook)(self, *args)

    return type(f"Matrix_{hook}_{mode}", (MatrixTicker,), {"__init__": init, hook: method})()


@pytest.mark.parametrize("hook,mode,labels,subticks", _matrix_cases())
def test_every_hook_failure_clears_all_three_vectors_and_recovers(qapp, hook, mode, labels, subticks):
    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTickLabels(labels)
    axis.setSubTicks(subticks)
    ticker = _matrix_ticker(hook, mode)
    axis.setTicker(ticker)
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    expected_error = RuntimeError if mode == "raise" else TypeError
    assert isinstance(reports[0], expected_error)
    assert axis.tickVector() == []
    assert axis.subTickVector() == []
    assert axis.tickVectorLabels() == []

    with _unraisable_reports() as reports:
        plot.replot()
    assert reports == []
    assert ticker.calls >= 2
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert axis.subTickVector() == pytest.approx([2.5, 7.5] if subticks else [])
    assert axis.tickVectorLabels() == (["0", "5", "10"] if labels else [])


@pytest.mark.parametrize("value", [float("nan"), float("inf"), float("-inf"), 0.0, -1.0, 1e-12])
def test_a_bad_tick_step_is_a_reported_error_with_no_ticks(qapp, value):
    class BadStep(MatrixTicker):
        def getTickStep(self, range):
            return value

    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(BadStep())
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], ValueError)
    assert axis.tickVector() == []
    assert axis.subTickVector() == []
    assert axis.tickVectorLabels() == []


@pytest.mark.parametrize("value", [-1, 100001, 2 ** 31, 10 ** 9])
def test_a_negative_or_absurd_sub_tick_count_is_reported_with_no_ticks(qapp, value):
    class BadSubCount(MatrixTicker):
        def getSubTickCount(self, tickStep):
            return value

    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(BadSubCount())
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], ValueError)
    assert axis.tickVector() == []
    assert axis.subTickVector() == []
    assert axis.tickVectorLabels() == []


def test_numeric_hooks_accept_numeric_objects_and_reject_strings(qapp):
    class NumericTicker(MatrixTicker):
        def getTickStep(self, range):
            return np.float64(5.0)

        def getSubTickCount(self, tickStep):
            return np.int64(1)

    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(NumericTicker())
    plot.replot()
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert axis.subTickVector() == pytest.approx([2.5, 7.5])

    class FloatString(MatrixTicker):
        def getTickStep(self, range):
            return "5"

    axis.setTicker(FloatString())
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], TypeError)
    assert axis.tickVector() == []

    class IndexTicker(MatrixTicker):
        def __init__(self):
            super().__init__()
            self.count = 0

        def getTickStep(self, range):
            return 5  # int

        def getSubTickCount(self, tickStep):
            return 1  # int

    axis.setTicker(IndexTicker())
    plot.replot()
    assert axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])

    class StringListTicker(MatrixTicker):
        def createTickVector(self, tickStep, range):
            return ["0", "5", "10"]

    axis.setTicker(StringListTicker())
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], TypeError)
    assert axis.tickVector() == []


def test_builtin_cpp_fixed_ticker_guards_nonpositive_steps(qapp):
    fixed = QCPAxisTickerFixed()
    fixed.setTickStep(0.0)
    assert fixed.tickStep() == pytest.approx(1.0)
    fixed.setTickStep(-2.0)
    assert fixed.tickStep() == pytest.approx(1.0)


def test_two_axes_sharing_one_ticker_do_not_blank_each_other(qapp):
    class FailOnceTicker(MatrixTicker):
        def __init__(self):
            super().__init__()
            self.calls = 0

        def createTickVector(self, tickStep, range):
            self.calls += 1
            if self.calls == 1:
                return None
            return [0.0, 5.0, 10.0]

    ticker = FailOnceTicker()
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    x_axis = rect.xAxis()
    y_axis = rect.yAxis()
    for axis in (x_axis, y_axis):
        axis.setRange(0.0, 10.0)
        axis.setTicker(ticker)
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    vectors = [x_axis.tickVector(), y_axis.tickVector()]
    assert vectors.count([]) == 1
    assert any(v == pytest.approx([0.0, 5.0, 10.0]) for v in vectors if v)
    with _unraisable_reports() as reports:
        plot.replot()
    assert reports == []
    assert x_axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert y_axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])


def test_two_failing_tickers_in_one_frame_each_report_once(qapp):
    def raising_ticker():
        class Failing(MatrixTicker):
            def getTickStep(self, range):
                raise RuntimeError("tick fail")
        return Failing()

    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    x_axis = rect.xAxis()
    y_axis = rect.yAxis()
    for axis in (x_axis, y_axis):
        axis.setRange(0.0, 10.0)
        axis.setTicker(raising_ticker())
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 2
    assert all(isinstance(report, RuntimeError) for report in reports)
    assert x_axis.tickVector() == [] and y_axis.tickVector() == []
    assert x_axis.subTickVector() == [] and y_axis.subTickVector() == []
    assert x_axis.tickVectorLabels() == [] and y_axis.tickVectorLabels() == []


def test_nested_replot_from_a_hook_keeps_the_outer_frame_state(qapp):
    inner_plot = NeoQCP.QCustomPlot()
    inner_axis = inner_plot.axisRect().xAxis()
    inner_axis.setRange(0.0, 10.0)

    class InnerFailing(MatrixTicker):
        def getTickStep(self, range):
            raise RuntimeError("inner tick fail")

    inner_axis.setTicker(InnerFailing())

    class OuterTicker(MatrixTicker):
        def __init__(self):
            super().__init__()
            self.nested = False

        def getTickStep(self, range):
            if not self.nested:
                self.nested = True
                inner_plot.replot()
            return 5.0

    outer_plot = NeoQCP.QCustomPlot()
    outer_axis = outer_plot.axisRect().xAxis()
    outer_axis.setRange(0.0, 10.0)
    outer_axis.setTicker(OuterTicker())
    with _unraisable_reports() as reports:
        outer_plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert inner_axis.tickVector() == []
    assert outer_axis.tickVector() == pytest.approx([0.0, 5.0, 10.0])
    assert outer_axis.tickVectorLabels() == ["0", "5", "10"]


def test_a_raising_get_tick_label_on_a_fixed_ticker_subclass_recovers_next_frame(qapp):
    class RaisingFixedLabel(KmFixedTicker):
        def __init__(self):
            super().__init__()
            self.calls = 0
            self.fail = True

        def getTickLabel(self, tick, locale, formatChar, precision):
            self.calls += 1
            if self.fail:
                self.fail = False
                raise RuntimeError("fixed label boom")
            return super().getTickLabel(tick, locale, formatChar, precision)

    ticker = RaisingFixedLabel()
    ticker.setTickStep(2.0)
    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(ticker)
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "fixed label boom" in str(reports[0])
    assert axis.tickVector() == []
    assert axis.subTickVector() == []
    assert axis.tickVectorLabels() == []

    with _unraisable_reports() as reports:
        plot.replot()
    assert reports == []
    assert ticker.calls >= 2
    assert axis.tickVector() == pytest.approx([0.0, 2.0, 4.0, 6.0, 8.0, 10.0])
    assert axis.tickVectorLabels() == ["0 km", "2 km", "4 km", "6 km", "8 km", "10 km"]
