"""setRangeDragAxes, setRangeZoomAxes and zoom take Python sequences of axes, as the C++ lists do.
A wrong element or a non-sequence is a TypeError. A deleted axis is refused with a MisuseWarning (the library's
way for a dead part) and the rect keeps its axes. Never a crash."""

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
def test_two_axes_still_work(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    a = axes_of(rect)
    setter(a[NeoQCP.QCPAxis.atTop], a[NeoQCP.QCPAxis.atRight])
    assert (getter(H), getter(V)) == ([a[NeoQCP.QCPAxis.atTop]], [a[NeoQCP.QCPAxis.atRight]])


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
def test_a_deleted_axis_is_refused_with_a_warning(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    doomed = deleted_axis(rect)
    before = (getter(H), getter(V))
    with pytest.warns(NeoQCP.MisuseWarning):
        setter([doomed])
    with pytest.warns(NeoQCP.MisuseWarning):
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


def test_zoom_with_a_deleted_axis_is_refused_with_a_warning(rect):
    doomed = deleted_axis(rect)
    x = rect.axis(NeoQCP.QCPAxis.atBottom)
    x.setRange(NeoQCP.QCPRange(0, 100))
    with pytest.warns(NeoQCP.MisuseWarning):
        rect.zoom(QRectF(10, 10, 50, 50), [x, doomed])
    assert (x.range().lower, x.range().upper) == (0, 100)


def test_zoom_by_rect_alone_still_works(rect):
    rect.zoom(QRectF(10, 10, 50, 50))


@pytest.mark.parametrize("kind", SETTERS)
def test_mixed_forms_with_none_name_one_orientation(rect, kind):
    setter, getter = (getattr(rect, name) for name in SETTERS[kind])
    x, y = rect.axis(NeoQCP.QCPAxis.atBottom), rect.axis(NeoQCP.QCPAxis.atLeft)
    setter(None, y)
    assert (getter(H), getter(V)) == ([], [y])
    setter(x, None)
    assert (getter(H), getter(V)) == ([x], [])
    setter(None, None)
    assert (getter(H), getter(V)) == ([], [])
