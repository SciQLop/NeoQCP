#include <QApplication>
#include <qcustomplot.h>

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");   // or set it in the environment
    QApplication app(argc, argv);
    QCustomPlot customPlot;
    customPlot.add<QCPGraph>(QVector<double>{ 0, 1, 2, 3 }, QVector<double>{ 1, 0, 2, 1 });
    customPlot.rescaleAxes();
    return customPlot.savePng("plot.png", QCPExportOptions { .size = QSize(600, 360), .scale = 2.0 }) ? 0 : 1;
}
