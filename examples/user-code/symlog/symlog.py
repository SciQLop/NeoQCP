"""symlog: three axis rects with symmetric log axes (Python twin of main.cpp)."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
from NeoQCP import QCP
import sys

import numpy as np
from PySide6.QtGui import QColor, QPen
from PySide6.QtWidgets import QApplication

from NeoQCP import QCPScale, QCustomPlot


def make() -> QCustomPlot:
    plot = QCustomPlot()
    plot.resize(640, 720)

    i = np.arange(10000)
    x = -50.0 + 0.01 * i
    y = 0.01 * i
    wave = np.sin(x / 3.0)

    plot.setAxisRectGrid(3, 1)
    ax0 = plot.axisRect(0, 0)
    ax1 = plot.axisRect(1, 0)
    ax2 = plot.axisRect(2, 0)
    blue = QPen(QColor(31, 119, 180), 1.5)

    ax0.line(x, y, pen=blue)
    ax0.xAxis().setScale(QCPScale.symlog())
    ax0.xAxis().grid().setSubGridVisible(True)
    ax0.yAxis().setLabel("symlogx")

    ax1.line(y, x, pen=blue)
    ax1.yAxis().setScale(QCPScale.symlog())
    ax1.yAxis().setLabel("symlogy")
    ax1.xAxis().grid().setVisible(False)
    ax1.yAxis().grid().setVisible(False)

    ax2.line(x, wave, pen=blue)
    ax2.xAxis().setScale(QCPScale.symlog())
    ax2.yAxis().setScale(QCPScale.symlog(0.015))
    ax2.yAxis().setLabel("symlog both")

    plot.rescaleAxes()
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
