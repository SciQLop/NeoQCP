#include "snippets.h"

#include <cmath>

DOC_SNIPPET(first_plot, 600, 360)
{
    // [first_plot]
    QVector<double> x(101), y(101);
    for (int i = 0; i < 101; ++i)
    {
        x[i] = i / 50.0 - 1;   // -1 to 1
        y[i] = x[i] * x[i];
    }
    customPlot->add<QCPGraph>(x, y);
    customPlot->axisRect()->xAxis()->setLabel("x");
    customPlot->axisRect()->yAxis()->setLabel("y");
    customPlot->axisRect()->xAxis()->setRange(-1, 1);
    customPlot->axisRect()->yAxis()->setRange(0, 1);
    // [/first_plot]
}

DOC_SNIPPET(first_plot_interactive, 600, 360)
{
    // [first_plot_interactive]
    QVector<double> t(500), signal(500);
    for (int i = 0; i < 500; ++i)
    {
        t[i] = i / 50.0;
        signal[i] = std::sin(t[i]) * std::exp(-t[i] / 5);
    }
    auto graph = customPlot->add<QCPGraph>()
        .setData(t, signal)
        .setName("damped sine")
        .setPen(QPen(QColor(31, 119, 180), 2));
    customPlot->rescaleAxes();
    customPlot->legend->setVisible(true);
    // Drag to pan, wheel to zoom, click to select.
    customPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables);
    // [/first_plot_interactive]
}
