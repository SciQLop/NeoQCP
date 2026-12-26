"""Python plottables: a QCPPlottable subclass draws through QCPDrawContext and keeps its
data in QCPGraphPlottable1D, the Python name of QCPPlottable1D<QCPGraphData>."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
import contextlib
import gc
import sys
import weakref

import numpy as np
import pytest
from PySide6.QtCore import QCoreApplication, QEvent, QPoint, QRectF, Qt
from PySide6.QtGui import QBrush, QColor, QPen
from PySide6.QtTest import QTest

import NeoQCP
from NeoQCP import QCP, QCPDataRange, QCPDataSelection, QCPGraphData


RED = QColor(214, 39, 40)
GREEN = QColor(44, 160, 44)


@contextlib.contextmanager
def _unraisable_reports():
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


def _shown_plot():
    plot = NeoQCP.QCustomPlot()
    plot.resize(640, 480)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    rect = plot.axisRect()
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    plot.replot()
    return plot, rect


def _pixel(rect, key, value):
    return QPoint(
        round(rect.xAxis().coordToPixel(key)),
        round(rect.yAxis().coordToPixel(value)),
    )


def _image(plot):
    return plot.toPixmap(QCPExportOptions(size=QSize(640, 480))).toImage()


def _is_red(image, point):
    color = image.pixelColor(point.x(), point.y())
    return color.red() > 180 and color.green() < 100 and color.blue() < 100


def _has_red_in(image, box):
    for x in range(max(0, int(box.left())), min(image.width(), int(box.right()) + 1)):
        for y in range(max(0, int(box.top())), min(image.height(), int(box.bottom()) + 1)):
            if _is_red(image, QPoint(x, y)):
                return True
    return False


class Discs(NeoQCP.QCPGraphPlottable1D):
    def __init__(self, keys=None, values=None, color=RED):
        if keys is None:
            super().__init__()
        else:
            super().__init__(keys, values)
        self.color = color
        self.draws = 0
        self.legend_calls = 0
        self.legend_contexts = []

    def draw(self, context):
        self.draws += 1
        for index in range(self.dataCount()):
            data = self.at(index)
            context.setDataIndex(index)
            context.circle(QCP.Data(data.key, data.value), QCP.PixelLength(10),
                           QPen(Qt.PenStyle.NoPen), QBrush(self.color))

    def drawLegendIcon(self, context):
        self.legend_calls += 1
        self.legend_contexts.append(context)
        context.rect(QRectF(0.0, 0.0, 1.0, 1.0), QPen(Qt.PenStyle.NoPen), QBrush(self.color))


def test_a_plottable_subclass_draws_one_disc_per_point(qapp):
    plot, rect = _shown_plot()
    discs = Discs([2.0, 8.0], [0.0, 0.0])
    assert plot.add(discs) is discs
    plot.replot()

    image = _image(plot)
    assert discs.draws >= 1
    assert _is_red(image, _pixel(rect, 2.0, 0.0))
    assert _is_red(image, _pixel(rect, 8.0, 0.0))
    assert not _is_red(image, _pixel(rect, 5.0, 0.0))


def test_the_legend_icon_comes_from_draw_legend_icon(qapp):
    plot, _ = _shown_plot()
    discs = Discs([2.0, 8.0], [0.0, 0.0])
    assert plot.add(discs) is discs
    legend = plot.legend()
    legend.clearItems()
    legend.addItem(discs)
    legend.setVisible(True)
    plot.replot()

    assert discs.legend_calls >= 1
    row = legend.item(0)
    assert _has_red_in(_image(plot), row.outerRect())


def test_autoscale_fits_the_drawn_data(qapp):
    plot, _ = _shown_plot()
    discs = Discs([2.0, 8.0], [-0.5, 0.75])
    assert plot.add(discs) is discs
    plot.replot()
    plot.rescaleAxes()

    x_range = plot.axisRect().xAxis().range()
    y_range = plot.axisRect().yAxis().range()
    assert x_range.lower == pytest.approx(2.0, abs=0.5)
    assert x_range.upper == pytest.approx(8.0, abs=0.5)
    assert y_range.lower == pytest.approx(-0.5, abs=0.2)
    assert y_range.upper == pytest.approx(0.75, abs=0.2)


def test_clicking_one_disc_selects_that_one_index(qapp):
    plot, rect = _shown_plot()
    discs = Discs([2.0, 8.0], [0.0, 0.0])
    assert plot.add(discs) is discs
    plot.setInteractions(QCP.Interaction.iSelectPlottables)
    plot.replot()

    QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                     _pixel(rect, 8.0, 0.0))
    selection = discs.selection()
    assert isinstance(selection, QCPDataSelection)
    assert selection.contains(1)
    assert not selection.contains(0)
    assert selection.dataPointCount() == 1


def test_graph_plottable_constructors_and_members(qapp):
    empty = Discs()
    assert empty.dataCount() == 0

    from_sequence = Discs([2.0, 0.0], [20.0, 0.0])
    assert from_sequence.dataCount() == 2
    first = from_sequence.at(0)
    assert isinstance(first, QCPGraphData)
    assert (first.key, first.value) == (0.0, 0.0)
    second = from_sequence.at(1)
    assert (second.key, second.value) == (2.0, 20.0)

    from_numpy = Discs(np.array([1.0, 3.0]), np.array([2.0, 4.0]))
    assert from_numpy.dataCount() == 2
    assert (from_numpy.at(0).key, from_numpy.at(0).value) == (1.0, 2.0)

    from_numpy.setPen(QPen(GREEN, 3))
    assert from_numpy.pen().width() == 3
    from_numpy.setBrush(QBrush(GREEN))
    assert from_numpy.brush().color() == GREEN
    from_numpy.setSelection(QCPDataSelection(QCPDataRange(0, 1)))
    assert from_numpy.selection().contains(0)
    assert not from_numpy.selection().contains(1)


BAD_PAIRS = [
    (([0.0, 1.0], [1.0]), ValueError, "equal length"),
    ((b"abc", [0.0]), TypeError, "must be numbers"),
    (([0.0], b"abc"), TypeError, "must be numbers"),
    ((["a", "b"], [0.0, 1.0]), TypeError, "must be numbers"),
    (([0.0, 1.0], ["a", "b"]), TypeError, "must be numbers"),
    ((np.array([True, False]), [0.0, 1.0]), TypeError, "must be numbers"),
    (([0.0, 1.0], np.array([True, False])), TypeError, "must be numbers"),
    ((np.ones((2, 2)), np.ones((2, 2))), ValueError, "1-dimensional"),
    ((np.ones(2), np.ones((2, 2))), ValueError, "1-dimensional"),
]


@pytest.mark.parametrize("pair, error, message", BAD_PAIRS)
def test_wrong_keys_and_values_are_refused(qapp, pair, error, message):
    with pytest.raises(error, match=message):
        Discs(*pair)


class RaisingDiscs(Discs):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.raise_now = False

    def draw(self, context):
        if self.raise_now:
            raise ValueError("draw boom")
        super().draw(context)


class NoDrawPlottable(NeoQCP.QCPPlottable):
    pass


class KeptDrawDiscs(Discs):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.kept_context = None

    def draw(self, context):
        self.kept_context = context
        super().draw(context)


def test_a_raising_draw_is_unraisable_and_others_still_paint(qapp):
    plot, rect = _shown_plot()
    good = Discs([2.0, 8.0], [0.0, 0.0])
    bad = RaisingDiscs([5.0], [0.0])
    bad.raise_now = True
    assert plot.add(good) is good
    assert plot.add(bad) is bad

    with _unraisable_reports() as reports:
        plot.replot()
        image = _image(plot)
    assert any(isinstance(error, ValueError) for error in reports)
    assert _is_red(image, _pixel(rect, 2.0, 0.0)) or _is_red(image, _pixel(rect, 8.0, 0.0))


def test_a_missing_draw_is_unraisable_and_other_plottables_still_paint(qapp):
    plot, rect = _shown_plot()
    good = Discs([2.0, 8.0], [0.0, 0.0])
    bad = NoDrawPlottable()
    assert plot.add(good) is good
    assert plot.add(bad) is bad

    with _unraisable_reports() as reports:
        plot.replot()
        image = _image(plot)
    assert any(isinstance(error, NotImplementedError) for error in reports)
    assert _is_red(image, _pixel(rect, 2.0, 0.0))


def test_a_kept_draw_context_raises_after_draw(qapp):
    plot, _ = _shown_plot()
    discs = KeptDrawDiscs([2.0], [0.0])
    assert plot.add(discs) is discs
    plot.replot()
    assert discs.kept_context is not None
    with pytest.raises(RuntimeError):
        discs.kept_context.rect(QRectF(0.0, 0.0, 1.0, 1.0), QPen(), QBrush())


def test_a_kept_legend_icon_context_raises_after_the_replot(qapp):
    plot, _ = _shown_plot()
    discs = Discs([2.0], [0.0])
    assert plot.add(discs) is discs
    legend = plot.legend()
    legend.clearItems()
    legend.addItem(discs)
    legend.setVisible(True)
    plot.replot()
    assert discs.legend_contexts
    with pytest.raises(RuntimeError):
        discs.legend_contexts[0].rect(QRectF(0.0, 0.0, 1.0, 1.0), QPen(), QBrush())


class DirectPlottable(NeoQCP.QCPPlottable):
    def __init__(self, color=RED):
        super().__init__()
        self.color = color
        self.draws = 0
        self.legend_calls = 0

    def draw(self, context):
        self.draws += 1
        context.circle(QCP.Data(5.0, 0.0), QCP.PixelLength(10),
                       QPen(Qt.PenStyle.NoPen), QBrush(self.color))

    def drawLegendIcon(self, context):
        self.legend_calls += 1
        context.rect(QRectF(0.0, 0.0, 1.0, 1.0), QPen(Qt.PenStyle.NoPen), QBrush(self.color))


def test_a_direct_plottable_subclass_draws_and_uses_its_draw_legend_icon(qapp):
    plot, rect = _shown_plot()
    plottable = DirectPlottable()
    assert plot.add(plottable) is plottable
    legend = plot.legend()
    legend.clearItems()
    legend.addItem(plottable)
    legend.setVisible(True)
    plot.replot()

    image = _image(plot)
    assert plottable.draws >= 1
    assert plottable.legend_calls >= 1
    assert _is_red(image, _pixel(rect, 5.0, 0.0))
    assert _has_red_in(image, legend.item(0).outerRect())


class RaisingDirectPlottable(DirectPlottable):
    def draw(self, context):
        raise ValueError("direct draw boom")


def test_a_raising_direct_plottable_draw_is_unraisable(qapp):
    plot, rect = _shown_plot()
    good = DirectPlottable()
    bad = RaisingDirectPlottable()
    assert plot.add(good) is good
    assert plot.add(bad) is bad

    with _unraisable_reports() as reports:
        plot.replot()
        image = _image(plot)
    assert any(isinstance(error, ValueError) for error in reports)
    assert _is_red(image, _pixel(rect, 5.0, 0.0))


def test_dropping_the_last_python_reference_keeps_the_plottable_drawn(qapp):
    plot, rect = _shown_plot()
    discs = Discs([5.0], [0.0])
    assert plot.add(discs) is discs
    del discs
    gc.collect()
    assert plot.plottableCount() == 1
    plot.replot()
    assert _is_red(_image(plot), _pixel(rect, 5.0, 0.0))


def test_remove_plottable_invalidates_the_python_object(qapp):
    plot, _ = _shown_plot()
    discs = Discs([5.0], [0.0])
    assert plot.add(discs) is discs
    plot.removePlottable(discs)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
    assert plot.plottableCount() == 0
    with pytest.raises(RuntimeError):
        discs.dataCount()


def test_deleting_the_plot_invalidates_a_python_plottable(qapp):
    plot = NeoQCP.QCustomPlot()
    discs = Discs([5.0], [0.0])
    assert plot.add(discs) is discs
    reference = weakref.ref(plot)
    del plot
    gc.collect()
    assert reference() is None
    with pytest.raises(RuntimeError):
        discs.dataCount()


def test_plot_add_refuses_a_python_plottable_that_already_belongs_somewhere(qapp):
    plot, rect = _shown_plot()
    discs = Discs([5.0], [0.0])
    assert plot.add(discs) is discs
    with pytest.warns(NeoQCP.MisuseWarning):
        assert plot.add(discs) is None
    assert plot.plottableCount() == 1

    other = NeoQCP.QCustomPlot()
    with pytest.warns(NeoQCP.MisuseWarning):
        assert other.add(discs) is None
    assert other.plottableCount() == 0

    graph = rect.line([0.0, 1.0], [0.0, 0.0])
    with pytest.warns(NeoQCP.MisuseWarning):
        assert plot.add(graph) is None
    assert plot.plottableCount() == 2
    assert isinstance(graph.pen(), QPen)

    plot.replot()
    assert _is_red(_image(plot), _pixel(rect, 5.0, 0.0))


@pytest.mark.parametrize("base", [NeoQCP.QCPLine, NeoQCP.QCPColorMapped])
def test_a_line_or_colour_mapped_subclass_reports_a_missing_or_raising_draw(qapp, base):
    class NoDraw(base):
        pass

    class Raising(base):
        def draw(self, context):
            raise ValueError("draw boom")

    for plottable, error_type in ((NoDraw(), NotImplementedError), (Raising(), ValueError)):
        plot = NeoQCP.QCustomPlot()
        assert plot.add(plottable) is plottable
        with _unraisable_reports() as reports:
            plot.replot()
        assert len(reports) == 1
        assert isinstance(reports[0], error_type)
        assert plot.plottableCount() == 1


def test_a_raising_get_key_range_reports_once_and_does_not_leak_to_draw(qapp):
    draws = []

    class RaisingRange(NeoQCP.QCPPlottable):
        def draw(self, context):
            draws.append(1)

        def getKeyRange(self, foundRange, inSignDomain):
            raise ValueError("getKeyRange boom")

    plot = NeoQCP.QCustomPlot()
    plottable = RaisingRange()
    assert plot.add(plottable) is plottable
    with _unraisable_reports() as reports:
        plot.rescaleAxes()
    assert len(reports) == 1
    assert isinstance(reports[0], ValueError)
    assert "getKeyRange" in str(reports[0])
    with _unraisable_reports() as draw_reports:
        plot.replot()
    assert draw_reports == []
    assert draws
