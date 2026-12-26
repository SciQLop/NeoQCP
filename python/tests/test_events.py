"""Event ticks: one tick per event, rows of (key, line)."""

import numpy as np
import pytest

import NeoQCP


@pytest.fixture
def rect(qapp):
    plot = NeoQCP.QCustomPlot()
    return plot.axisRect()


def test_events_shortcut_makes_ticks_on_offsets(rect):
    rows = [np.array([0.2, 0.5]), np.array([0.3])]
    events = rect.events(rows, offsets=[0.0, 2.0], length=0.8, name="bursts")
    assert isinstance(events, NeoQCP.QCPEvents)
    assert events.dataCount() == 3
    assert events.length() == 0.8
    assert events.at(0).line == 0.0
    assert events.at(1).line == 2.0


def test_events_shortcut_takes_one_row(rect):
    events = rect.events(np.array([0.1, 0.4, 0.9]), length=0.5)
    assert events.dataCount() == 3
    assert events.length() == 0.5
    assert events.at(0).line == 0.0


def test_events_data_calls_and_feed(rect, qapp):
    events = NeoQCP.QCPEvents()
    events.setData([0.2, 0.5], [0.0, 1.0])
    assert events.dataCount() == 2
    events.addData([0.7], [2.0])
    assert events.dataCount() == 3
    events.removeDataBefore(0.5)
    assert events.dataCount() == 2
    feed = events.feed()
    feed.setData([0.1], [3.0])
    for _ in range(20):
        qapp.processEvents()
    assert events.dataCount() == 1
    assert events.at(0).line == 3.0


def test_events_bad_lengths_raise(rect):
    with pytest.raises(ValueError, match="equal length"):
        NeoQCP.QCPEvents().setData([0.1, 0.2], [0.0])


def test_events_legend_row(rect):
    plot = NeoQCP.QCustomPlot()
    events = plot.axisRect().events([[0.2], [0.3]], offsets=[0.0, 1.0], name="bursts")
    legend = plot.legend()
    rows = [legend.item(i) for i in range(legend.itemCount())
            if isinstance(legend.item(i), NeoQCP.QCPPlottableLegendItem)]
    assert any(row.plottable() == events for row in rows)


def test_each_row_of_an_array_is_one_line_of_events(rect):
    events = rect.events(np.array([[0.2, 0.5, 0.6], [0.3, 0.7, 0.8]]), offsets=[0.0, 2.0])
    lines = {0.0: [], 2.0: []}
    for i in range(events.dataCount()):
        lines[events.at(i).line].append(events.at(i).key)
    assert lines == {0.0: [0.2, 0.5, 0.6], 2.0: [0.3, 0.7, 0.8]}
