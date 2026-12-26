"""streaming: a worker thread feeds a graph, the last 10 seconds kept (Python twin of main.cpp)."""

import sys
import threading
import time

import numpy as np
import shiboken6
from PySide6.QtWidgets import QApplication

from NeoQCP import QCustomPlot

ROWS_PER_BATCH = 100
KEY_STEP = 0.0002  # in seconds: a batch every 20 ms runs at about real time
KEPT_SECONDS = 10.0


def stream(feed):
    """The worker's loop. It ends once the plot is deleted: the feed is then no longer connected."""
    rng = np.random.default_rng(1)
    row = 0
    while feed.connected():
        keys = np.arange(row, row + ROWS_PER_BATCH) * KEY_STEP  # new arrays for every batch
        values = np.sin(np.pi * keys) + rng.normal(0.0, 0.1, keys.size)
        feed.addData(keys, values, alreadySorted=True)  # queued: the plot's thread runs it later
        feed.removeDataBefore(keys[-1] - KEPT_SECONDS)
        row += ROWS_PER_BATCH
        time.sleep(0.02)  # without a pause the queue grows without end


def make():
    plot = QCustomPlot()
    plot.resize(640, 480)
    ax = plot.axisRect()
    graph = ax.line([], [])  # empty for now: the worker fills it
    ax.xAxis().setLabel("Time (s)")
    ax.yAxis().setRange(-1.5, 1.5)  # the time axis has no range set: it follows the data
    return plot, graph


if __name__ == "__main__":
    app = QApplication(sys.argv)
    plot, graph = make()
    worker = threading.Thread(target=stream, args=(graph.feed(),))  # feed() on the GUI thread
    worker.start()
    plot.show()
    app.exec()
    shiboken6.delete(plot)  # first delete the plot, which ends the worker's loop
    worker.join()
