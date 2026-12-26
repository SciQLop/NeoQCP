"""lollipop: rainfall as lollipops, a plottable subclass that draws its data points (Python twin of main.cpp)."""
from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
import sys

from PySide6.QtGui import QBrush, QColor, QPen
from PySide6.QtWidgets import QApplication
from NeoQCP import QCP, QCPGraphPlottable1D, QCustomPlot

px = QCP.PixelLength  # the C++ 5_px literal


# The binding exposes QCPPlottable1D<QCPGraphData> under one plain name.
class QCPLollipop(QCPGraphPlottable1D):
    def draw(self, context):
        for i in range(self.dataCount()):
            point = self.at(i)
            tip = QCP.Data(point.key, point.value)
            picked = self.selection().contains(i)
            stem = QPen(self.pen().color(), 3.5 if picked else 1.5)
            context.setDataIndex(i)
            context.line(QCP.Data(point.key, 0), tip, stem)
            context.circle(tip, px(8 if picked else 5), stem, self.brush())

    def drawLegendIcon(self, icon):
        icon.line(QCP.AxisRatio(0.5, 1.0), QCP.AxisRatio(0.5, 0.4), self.pen())
        icon.circle(QCP.AxisRatio(0.5, 0.35), px(3), self.pen(), self.brush())


def make() -> QCustomPlot:
    plot = QCustomPlot()
    plot.resize(640, 400)

    month = list(range(1, 13))
    rainfall = [78, 61, 55, 52, 63, 49, 62, 53, 47, 64, 79, 76]
    blue = QColor(31, 119, 180)

    ax = plot.axisRect()
    lollipops = plot.add(QCPLollipop(month, rainfall))
    lollipops.setName("rainfall (mm)")
    lollipops.setPen(QPen(blue))
    lollipops.setBrush(QBrush(blue))
    lollipops.setSelectable(QCP.SelectionType.stSingleData)

    plot.setInteraction(QCP.Interaction.iSelectPlottables, True)  # keeps pan and zoom
    plot.legend().setVisible(True)
    ax.xAxis().setLabel("month")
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
