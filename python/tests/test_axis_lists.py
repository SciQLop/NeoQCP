"""setRangeDragAxes, setRangeZoomAxes and zoom take Python sequences of axes, as the C++ lists do.
A wrong element or a non-sequence is a TypeError. A deleted axis is refused with a RuntimeError, as every
use of a dead part is, and the rect keeps its axes. Never a crash."""

import warnings

import pytest
import shiboken6
from PySide6.QtCore import QRectF, Qt

import NeoQCP

H, V = Qt.Horizontal, Qt.Vertical
SETTERS = {"drag": ("setRangeDragAxes", "rangeDragAxes"), "zoom": ("setRangeZoomAxes", "rangeZoomAxes")}


@pytest.fixture
def rect(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    rect.addAxis(NeoQCP.QCPAxis.atTop)
    rect.addAxis(NeoQCP.QCPAxis.atRight)
    yield rect
    del plot


def axes_of(rect):
    return {side: rect.axis(side) for side in (NeoQCP.QCPAxis.atBottom, NeoQCP.QCPAxis.atLeft,
                                               NeoQCP.QCPAxis.atTop, NeoQCP.QCPAxis.atRight)}


@pytest.mark.parametrize("kind", SETTERS)
def test_one_list_splits_by_axis_orientation(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    a = axes_of(rect)
    setter([a[NeoQCP.QCPAxis.atBottom], a[NeoQCP.QCPAxis.atTop], a[NeoQCP.QCPAxis.atLeft]])
    assert getter(H) == [a[NeoQCP.QCPAxis.atBottom], a[NeoQCP.QCPAxis.atTop]]
    assert getter(V) == [a[NeoQCP.QCPAxis.atLeft]]


@pytest.mark.parametrize("kind", SETTERS)
def test_two_lists_name_each_orientation(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    a = axes_of(rect)
    setter([a[NeoQCP.QCPAxis.atBottom]], (a[NeoQCP.QCPAxis.atLeft], a[NeoQCP.QCPAxis.atRight]))
    assert getter(H) == [a[NeoQCP.QCPAxis.atBottom]]
    assert getter(V) == [a[NeoQCP.QCPAxis.atLeft], a[NeoQCP.QCPAxis.atRight]]


@pytest.mark.parametrize("kind", SETTERS)
def test_two_single_axes_are_a_type_error(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    a = axes_of(rect)
    before = (getter(H), getter(V))
    with pytest.raises(TypeError):
        setter(a[NeoQCP.QCPAxis.atTop], a[NeoQCP.QCPAxis.atRight])
    with pytest.raises(TypeError):
        setter(None, [a[NeoQCP.QCPAxis.atLeft]])
    assert (getter(H), getter(V)) == before


@pytest.mark.parametrize("kind", SETTERS)
@pytest.mark.parametrize("bad", [[1, 2], ["x"], [NeoQCP.QCPRange(0, 1)], 5, None])
def test_a_wrong_element_is_a_type_error(rect, kind, bad):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    before = (getter(H), getter(V))
    with pytest.raises(TypeError):
        setter(bad)
    assert (getter(H), getter(V)) == before


def deleted_axis(rect):
    doomed = rect.axis(NeoQCP.QCPAxis.atTop)
    rect.removeAxis(doomed)
    shiboken6.delete(doomed)
    assert not shiboken6.isValid(doomed)
    return doomed


@pytest.mark.parametrize("kind", SETTERS)
def test_a_deleted_axis_is_refused_with_a_runtime_error(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    doomed = deleted_axis(rect)
    before = (getter(H), getter(V))
    with pytest.raises(RuntimeError):
        setter([doomed])
    with pytest.raises(RuntimeError):
        setter([rect.axis(NeoQCP.QCPAxis.atBottom)], [doomed])
    assert (getter(H), getter(V)) == before


def test_zoom_takes_a_list_of_axes(rect):
    a = axes_of(rect)
    x, y = a[NeoQCP.QCPAxis.atBottom], a[NeoQCP.QCPAxis.atLeft]
    x.setRange(NeoQCP.QCPRange(0, 100))
    y.setRange(NeoQCP.QCPRange(0, 100))
    before = (x.range().lower, x.range().upper)
    rect.zoom(QRectF(10, 10, 50, 50), [y])
    assert (x.range().lower, x.range().upper) == before
    assert (y.range().lower, y.range().upper) != (0, 100)


def test_zoom_wrong_element_is_a_type_error(rect):
    with pytest.raises(TypeError):
        rect.zoom(QRectF(10, 10, 50, 50), [1])


def test_zoom_with_a_deleted_axis_is_refused_with_a_runtime_error(rect):
    doomed = deleted_axis(rect)
    x = rect.axis(NeoQCP.QCPAxis.atBottom)
    x.setRange(NeoQCP.QCPRange(0, 100))
    with pytest.raises(RuntimeError):
        rect.zoom(QRectF(10, 10, 50, 50), [x, doomed])
    assert (x.range().lower, x.range().upper) == (0, 100)


def test_zoom_by_rect_alone_still_works(rect):
    rect.zoom(QRectF(10, 10, 50, 50))


@pytest.mark.parametrize("kind", SETTERS)
def test_an_empty_list_leaves_one_orientation_without_axes(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    x, y = rect.axis(NeoQCP.QCPAxis.atBottom), rect.axis(NeoQCP.QCPAxis.atLeft)
    setter([], [y])
    assert (getter(H), getter(V)) == ([], [y])
    setter([x], [])
    assert (getter(H), getter(V)) == ([x], [])
    setter([], [])
    assert (getter(H), getter(V)) == ([], [])


# A removed part whose wrapper the event loop has invalidated (not shiboken6.delete, which also clears the stored
# pointer): the C++ pointer left in the wrapper dangles, so the helpers check validity before reading it.

def stale_axis(rect):
    from PySide6.QtCore import QCoreApplication, QEvent

    top = rect.axis(NeoQCP.QCPAxis.atTop)
    rect.removeAxis(top)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    assert not shiboken6.isValid(top)
    return top


@pytest.mark.parametrize("kind", SETTERS)
def test_a_removed_axis_in_a_list_raises_runtime_error(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    top = stale_axis(rect)
    before = (getter(H), getter(V))
    with pytest.raises(RuntimeError):
        setter([top])
    with pytest.raises(RuntimeError):
        setter([rect.axis(NeoQCP.QCPAxis.atBottom)], [top])
    assert (getter(H), getter(V)) == before


def test_zoom_with_a_removed_axis_raises_runtime_error(rect):
    top = stale_axis(rect)
    with pytest.raises(RuntimeError):
        rect.zoom(QRectF(10, 10, 50, 50), [rect.axis(NeoQCP.QCPAxis.atBottom), top])


def test_an_alignment_group_with_a_removed_element_raises_runtime_error(qapp):

    plot = NeoQCP.QCustomPlot()
    a, b = plot.axisRect(), plot.createAxisRect()
    shiboken6.delete(b)
    with pytest.raises(RuntimeError):
        NeoQCP.QCPAlignmentGroup.create([a, b])


def test_a_removed_axis_as_a_single_argument_raises_runtime_error(rect):
    plot_line = rect.line([1.0, 2.0], [3.0, 4.0])
    top = stale_axis(rect)
    with pytest.raises(RuntimeError):
        plot_line.setKeyAxis(top)


def test_an_axis_of_another_rect_in_a_list_is_accepted_as_in_cpp(qapp):
    # C++ does no rect check (QCustomPlot lets one rect drag another rect's axes), so neither does Python.
    plot = NeoQCP.QCustomPlot()
    foreign = plot.createAxisRect().axis(NeoQCP.QCPAxis.atBottom)
    mine = plot.axisRect()
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        mine.setRangeDragAxes([foreign])
    assert mine.rangeDragAxes(H) == [foreign]


def test_a_twin_axis_has_its_own_range(rect):
    rect.line([0.0, 1.0], [0.0, 1.0])
    twin = rect.twinY()
    rect.line([0.0, 1.0], [1000.0, 1020.0], valueAxis=twin)
    rect.parentPlot().replot()
    assert twin.visible() and not twin.grid().visible()
    assert twin.range().lower > 990 and rect.yAxis().range().upper < 2
