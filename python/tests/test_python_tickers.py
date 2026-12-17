"""Python ticker hooks: a QCPAxisTicker subclass supplies tick positions and labels."""

import contextlib
import sys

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
    if hook == "getTickLabel":
        assert all(label == "" for label in axis.tickVectorLabels())
    else:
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
def test_a_wrong_typed_hook_warns_and_produces_no_ticks_or_labels(qapp, hook, value):
    plot = NeoQCP.QCustomPlot()
    axis = plot.axisRect().xAxis()
    axis.setRange(0.0, 10.0)
    axis.setTicker(_wrong_typed_ticker(hook, value))
    with _unraisable_reports() as reports:
        plot.replot()
    assert len(reports) == 1
    assert isinstance(reports[0], TypeError)
    assert axis.tickVector() == []
    if hook == "getTickLabel":
        assert all(label == "" for label in axis.tickVectorLabels())
    else:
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
