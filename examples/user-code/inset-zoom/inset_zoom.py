"""inset-zoom: an inset zoomed on a sub-range, with its indicator (Python twin of main.cpp)."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
import sys

import numpy as np
from PySide6.QtCore import Qt
from PySide6.QtGui import QPen
from PySide6.QtWidgets import QApplication

from NeoQCP import QCP, QCPColorGradient, QCustomPlot


def bivariate_normal(x, y, sx, sy, mx, my):
    u, v = (x - mx) / sx, (y - my) / sy
    return np.exp(-0.5 * (u * u + v * v)) / (2 * np.pi * sx * sy)


def make() -> QCustomPlot:
    plot = QCustomPlot()
    plot.resize(560, 540)

    # matplotlib's sample axes_grid/bivariate_normal.npy, pasted at row 30, column 30 of a 150 x 150 zero image.
    grid_x, grid_y = np.meshgrid(np.arange(-3.0, 4.001, 0.5), np.arange(-4.0, 3.001, 0.5))
    image = np.zeros((150, 150))
    image[30:45, 30:45] = 10 * (bivariate_normal(grid_x, grid_y, 1.0, 1.0, 0, 0)
                                - bivariate_normal(grid_x, grid_y, 1.5, 0.5, 1, 1))
    x = -3 + (np.arange(150) + 0.5) * 7 / 150
    y = -4 + (np.arange(150) + 0.5) * 7 / 150
    z = image.T  # x-major: z[i, j] belongs to x[i], y[j]

    look = dict(gradient=QCPColorGradient.gpViridis, colorBar=False)
    ax = plot.axisRect()
    ax.colorMap(x, y, z, **look)
    ax.xAxis().setRange(-3, 4)
    ax.yAxis().setRange(-4, 3)

    inset = ax.addInset(QCP.AxisRatio(0.5, 0.03), QCP.AxisRatio(0.97, 0.5))
    inset.colorMap(x, y, z, **look)
    inset.xAxis().setRange(-1.5, -0.9)
    inset.yAxis().setRange(-2.5, -1.9)
    inset.xAxis().setTickLabels(False)
    inset.yAxis().setTickLabels(False)

    ax.zoomIndicator(inset, pen=QPen(Qt.black))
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
