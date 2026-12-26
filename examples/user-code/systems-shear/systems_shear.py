"""systems-shear: a custom coordinate system that shears a graph (Python twin of systems_shear)."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
import math
import sys

from PySide6.QtCore import QPointF
from PySide6.QtGui import QColor, QPen
from PySide6.QtWidgets import QApplication

from NeoQCP import (
    QCP,
    QCPAxisRect,
    QCPCoordinateSystem,
    QCPCustomMapping,
    QCPGraph,
    QCPScatterStyle,
    QCPTransform,
    QCustomPlot,
)


class ShearMapping(QCPCustomMapping):
    def __init__(self, key_axis, value_axis, shear, bottom):
        super().__init__()
        self._cartesian = QCPTransform(key_axis, value_axis)
        self._shear = shear
        self._bottom = bottom

    def map(self, keys, values, out):
        count = min(len(keys), len(values), len(out))
        pixels = self._cartesian.map(keys[:count], values[:count])
        out[:count, 0] = pixels[:, 0] + self._shear * (self._bottom - pixels[:, 1])
        out[:count, 1] = pixels[:, 1]

    def inverse(self, pixel):
        shifted = QPointF(pixel.x() - self._shear * (self._bottom - pixel.y()), pixel.y())
        return self._cartesian.inverse(shifted)


class ShearSystem(QCPCoordinateSystem):
    def __init__(self, area, key_axis, value_axis):
        super().__init__(area, key_axis, value_axis)
        self._mapping = None
        self._built_revision = 0
        self._shear = 0.2

    def transform(self):
        if self._mapping is None or self._built_revision != self.revision():
            self._mapping = ShearMapping(self.keyAxis(), self.valueAxis(), self._shear, self._rect().bottom())
            self._built_revision = self.revision()
        return QCPTransform.custom(self._mapping, self._built_revision)

    def clipRect(self):
        return self._rect()

    def contains(self, pixel):
        return self._rect().contains(pixel.toPoint())

    def capabilities(self):
        return QCP.Capability.capStraightSegments

    def setShear(self, shear):
        if shear == self._shear:
            return
        self._shear = shear
        self.parametersChanged()

    def _rect(self):
        return self.area().rect()


class ShearRect(QCPAxisRect):
    def createSystem(self, key, value):
        if key.orientation() == value.orientation():
            return super().createSystem(key, value)
        return ShearSystem(self, key, value)


def make() -> QCustomPlot:
    plot = QCustomPlot()
    plot.resize(600, 420)

    plot.plotLayout().clear()
    rect = ShearRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0, 10)
    rect.yAxis().setRange(-1.2, 1.2)

    key = [i * 0.1 for i in range(101)]
    value = [math.sin(k * math.pi / 2.5) for k in key]
    rect.line(key, value, pen=QPen(QColor(31, 119, 180), 2),
              scatterStyle=QCPScatterStyle(QCPScatterStyle.ssCircle, 5))

    stepped = rect.line([1, 3, 5, 7, 9], [-0.8, -0.2, -0.6, 0.1, -0.4],
                        pen=QPen(QColor(214, 39, 40), 2))
    stepped.setLineStyle(QCPGraph.LineStyle.lsStepLeft)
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
