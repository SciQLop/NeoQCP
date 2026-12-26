"""callout: a note on a data point, dragged and resized with the mouse (Python twin of main.cpp)."""
import math
import sys

from PySide6.QtCore import QMarginsF, QPointF, QRectF, QSize, QSizeF, Qt
from PySide6.QtGui import QBrush, QColor, QPen
from PySide6.QtWidgets import QApplication
from NeoQCP import QCP, QCPExportOptions, QCPItem, QCPTextStyle, QCustomPlot

POINTER, BOX, CORNER = range(3)


def offset(p):
    return QCP.PixelOffset(p.x(), p.y())


class Callout(QCPItem):
    def __init__(self, tip, text):
        super().__init__()
        self._tip = tip
        self._text = text
        self._box = QRectF(30, -110, 170, 60)  # pixels from the tip; y grows downwards
        self.tip = self.createAnchor("tip", lambda: self._tip)
        self.box = self.createAnchor("box", lambda: self._tip + offset(self._box.center()))

    def draw(self, context):
        top_left = self._tip + offset(self._box.topLeft())
        bottom_right = self._tip + offset(self._box.bottomRight())
        outline = QPen(QColor(60, 60, 60), 1.2)
        paper = QBrush(QColor(255, 250, 225))
        centre = self._box.center()

        context.setPart(POINTER)
        context.polygon([self._tip, self._tip + offset(centre + QPointF(-12, 0)),
                         self._tip + offset(centre + QPointF(12, 0))], outline, paper)
        context.setPart(BOX)
        context.roundedRect(top_left, bottom_right, QCP.PixelLength(6), outline, paper)
        context.text(top_left, bottom_right, self._text, QCPTextStyle(padding=QMarginsF(8, 6, 8, 6)))
        context.setPart(CORNER)
        context.rect(bottom_right + QCP.PixelOffset(-8, -8), bottom_right, QPen(Qt.NoPen), QBrush(QColor(60, 60, 60)))

    def mousePressEvent(self, event):
        if event.part() == POINTER:
            event.ignore()  # a press on the pointer pans the plot

    def mouseMoveEvent(self, event):
        moved = event.pixels() - event.lastPixels()
        delta = QPointF(moved.dx, moved.dy)
        if event.part() == BOX:
            self._box.translate(delta)
        else:
            self._box.setBottomRight(self._box.bottomRight() + delta)
        self._box.setSize(self._box.size().expandedTo(QSizeF(80, 36)))
        self.update()


def make() -> QCustomPlot:
    plot = QCustomPlot()
    plot.resize(720, 460)

    t = [i / 40 for i in range(401)]
    signal = [math.sin(v) * math.exp(-v / 8) for v in t]
    ax = plot.axisRect()
    ax.line(t, signal, pen=QPen(QColor(31, 119, 180), 2), name="damped sine")

    first_max = math.pi / 2
    peak = plot.add(Callout(QCP.Data(first_max, math.exp(-first_max / 8)),
                            "First maximum.\nDrag the box; resize it from its corner."))

    ax.ellipse(peak.tip + QCP.PixelOffset(-7, -7), peak.tip + QCP.PixelOffset(7, 7),
               pen=QPen(QColor(214, 39, 40), 2))
    ax.text(peak.box + QCP.PixelOffset(0, 50), "hangs below the box",
            QCPTextStyle(alignment=Qt.AlignHCenter | Qt.AlignTop))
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
