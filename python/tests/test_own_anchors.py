"""createAnchor(): the anchors a Python item offers to other items."""

import gc
import sys
import weakref

import pytest
from PySide6.QtCore import QCoreApplication, QEvent, QPointF

from NeoQCP import QCP, QCPItem, QCustomPlot


class Mark(QCPItem):
    def __init__(self, place):
        super().__init__()
        self.place = place
        self.spot = self.createAnchor("spot", lambda: self.place)

    def draw(self, context):
        pass


@pytest.fixture
def plot(qapp):
    plot = QCustomPlot()
    plot.resize(400, 300)
    plot.axisRect().xAxis().setRange(0, 10)
    plot.axisRect().yAxis().setRange(0, 10)
    plot.replot()
    return plot


def pixel(plot, x, y):
    return QPointF(plot.axisRect().xAxis().coordToPixel(x), plot.axisRect().yAxis().coordToPixel(y))


def test_an_item_hangs_on_an_own_anchor_and_follows_it(plot):
    mark = plot.add(Mark(QCP.Data(2, 3)))
    text = plot.axisRect().text(mark.spot + QCP.PixelOffset(5, 0), "here")
    assert text.position.pixelPosition() == pixel(plot, 2, 3) + QPointF(5, 0)
    mark.place = QCP.Data(4, 5)
    assert text.position.pixelPosition() == pixel(plot, 4, 5) + QPointF(5, 0)
    assert mark.anchor("spot").pixelPosition() == pixel(plot, 4, 5)


def test_a_function_that_fails_is_reported(plot, monkeypatch):
    reports = []
    monkeypatch.setattr(sys, "unraisablehook", lambda report: reports.append(report.exc_type))
    mark = plot.add(Mark(QCP.Data(2, 3)))
    mark.place = 7
    mark.spot.pixelPosition()
    assert reports and set(reports) == {TypeError}


def test_misuse_is_refused(plot):
    mark = plot.add(Mark(QCP.Data(2, 3)))
    with pytest.raises(ValueError):
        mark.createAnchor("spot", lambda: mark.place)
    with pytest.raises(TypeError):
        mark.createAnchor("other", QCP.Data(1, 1))
    with pytest.raises(TypeError):
        plot.axisRect().text(QCP.Data(1, 1), "x").createAnchor("own", lambda: QCP.Data(1, 1))


def test_the_function_keeps_no_item_alive(plot):
    never_added = weakref.ref(Mark(QCP.Data(1, 1)))
    removed = weakref.ref(plot.add(Mark(QCP.Data(1, 1))))
    gc.collect()
    assert never_added() is None and removed() is not None
    plot.removeItem(removed())
    plot.replot()
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    gc.collect()
    assert removed() is None
