"""Values at points that lie anywhere: tripcolor, tricontour and tricontourf."""

import numpy as np
import pytest

from NeoQCP import QCP, QCPContoured, QCPTriangleMap, QCustomPlot
from test_data_feed import in_a_thread, run_queued_calls, wait_until

X, Y, Z = np.array([0.0, 2.0, 2.0, 0.0]), np.array([0.0, 0.0, 2.0, 2.0]), np.array([0.0, 3.0, 6.0, 9.0])


@pytest.fixture
def rect(qapp):
    return QCustomPlot().axisRect()


def test_tripcolor_makes_the_triangles_or_takes_them(rect):
    map = rect.tripcolor(X, Y, Z, name="field")
    assert isinstance(map, QCPTriangleMap) and isinstance(map, QCPContoured)
    assert map.name() == "field"
    assert len(map.triangles()) == 2
    assert map.dataRange().upper == 9.0
    given = np.array([[0, 1, 2]])
    assert rect.tripcolor(X, Y, Z, triangles=given).triangles() == [(0, 1, 2)]


def test_tricontour_draws_lines_and_tricontourf_areas(rect, qapp):
    lines = rect.tricontour(X, Y, Z, [2.0, 4.0], labels=True)
    assert not lines.imageVisible()
    assert lines.contourLevels() == [2.0, 4.0]
    areas = rect.tricontourf(X, Y, Z, [2.0, 4.0, 8.0], fill=QCP.ContourFill.Everywhere)
    assert areas.contourFillLevels() == [2.0, 4.0, 8.0]
    assert areas.dataRange().lower == 2.0
    areas.setContourStyles([{"level": 4.0, "label": "four"}])
    assert areas.contourStyles()[0]["label"] == "four"


@pytest.mark.parametrize("triangles", [[[0, 1]], [[0, 1, 4]], [[0, -1, 2]], [[0, 1, 2**40]]])
def test_wrong_triangles_raise(rect, triangles):
    with pytest.raises(ValueError):
        rect.tripcolor(X, Y, Z, triangles=triangles)


def test_other_wrong_input_raises(rect):
    with pytest.raises(TypeError):
        rect.tripcolor(X, Y, Z, triangles=[[0.5, 1, 2]])
    with pytest.raises(ValueError):
        rect.tripcolor(X, Y, Z[:2])
    with pytest.raises(ValueError):
        rect.tricontour(X, Y, Z, False)
    map = rect.tripcolor(X, Y, Z)
    with pytest.raises(ValueError):
        map.setData(X, Y, Z[:2])


def test_a_thread_feeds_new_data(rect, qapp):
    map = rect.tripcolor(X, Y, Z)
    feed = map.feed()
    assert in_a_thread(lambda: feed.setData(X[:3], Y[:3], Z[:3])) is None
    run_queued_calls(qapp)
    wait_until(qapp, lambda: not map.busy())
    assert len(map.triangles()) == 1
