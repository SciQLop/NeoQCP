#include <QApplication>
#include <qcustomplot.h>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCustomPlot customPlot;
    customPlot.resize(600, 360);

    QVector<double> x(101), y(101);
    for (int i = 0; i < 101; ++i)
    {
        x[i] = i / 50.0 - 1;   // -1 to 1
        y[i] = x[i] * x[i];
    }
    customPlot.add<QCPGraph>(x, y);
    auto ax = customPlot.axisRect();
    ax->xAxis().setLabel("x").setRange(-1, 1);
    ax->yAxis().setLabel("y").setRange(0, 1);

    customPlot.show();
    return app.exec();
}
