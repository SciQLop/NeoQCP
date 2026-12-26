"""shared-x: two stacked panels sharing the x range (Python twin of main.cpp)."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
from NeoQCP import QCP
import sys

import numpy as np
from PySide6.QtGui import QColor, QPen
from PySide6.QtWidgets import QApplication

from NeoQCP import QCustomPlot


def make() -> QCustomPlot:
    plot = QCustomPlot()
    plot.resize(640, 480)

    t1 = np.linspace(0, 8, 201)
    y1 = np.sin(2 * np.pi * t1)
    t2 = np.linspace(2, 10, 201)
    y2 = 20 * np.cos(2 * np.pi * t2) ** 2 * np.exp(-0.3 * t2)

    plot.setAxisRectGrid(2, 1, shareX=True)
    ax1 = plot.axisRect(0, 0)
    ax2 = plot.axisRect(1, 0)
    blue = QPen(QColor(31, 119, 180), 1.5)

    ax1.line(t1, y1, pen=blue)
    ax1.yAxis().setLabel("Signal 1")

    ax2.line(t2, y2, pen=blue)
    ax2.yAxis().setLabel("Signal 2")
    ax2.xAxis().setLabel("Time (s)")

    return plot


if __name__ == "__main__":
    app = QApplication(sys.argv)
    plot = make()
    if "--png" in sys.argv:
        index = sys.argv.index("--png")
        if index + 1 >= len(sys.argv):
            print("--png needs a file", file=sys.stderr)
            sys.exit(2)
        plot.replot()
        png = sys.argv[index + 1]
        sys.exit(0 if plot.savePng(png, QCPExportOptions(size=QSize(plot.width(), plot.height()))) else 1)
    plot.show()
    app.exec()
