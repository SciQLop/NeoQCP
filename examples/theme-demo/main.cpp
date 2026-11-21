#include <QApplication>
#include <QHBoxLayout>
#include <QWidget>
#include "qcustomplot.h"

static void populatePlot(QCustomPlot* plot)
{
    plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables
                          | QCP::iSelectAxes | QCP::iSelectLegend | QCP::iSelectItems
                          | QCP::iMultiSelect);

    QVector<double> x(200), y1(200), y2(200);
    for (int i = 0; i < 200; ++i) {
        x[i] = i / 25.0 - 4;
        y1[i] = qExp(-x[i] * x[i] / 2.0) * qSin(5 * x[i]);
        y2[i] = qExp(-x[i] * x[i] / 4.0) * qCos(3 * x[i]);
    }

    auto ax = plot->axisRect();
    auto graph1 = ax->line(x, y1, { .pen = QPen(QColor("#e74c3c"), 2), .name = QStringLiteral("exp\u00B7sin") });
    auto graph2 = ax->line(x, y2, { .pen = QPen(QColor("#3498db"), 2), .name = QStringLiteral("exp\u00B7cos") });
    graph1->setSelectable(QCP::stWhole);
    graph2->setSelectable(QCP::stWhole);

    ax->xAxis()->setLabel("x");
    ax->yAxis()->setLabel("y");
    ax->xAxis()->setSelectableParts(QCPAxis::spAxis | QCPAxis::spTickLabels | QCPAxis::spAxisLabel);
    ax->yAxis()->setSelectableParts(QCPAxis::spAxis | QCPAxis::spTickLabels | QCPAxis::spAxisLabel);

    plot->legend->setVisible(true);
    plot->legend->setSelectableParts(QCPLegend::spItems | QCPLegend::spLegendBox);

    auto* title = new QCPTextElement(plot, "Click to select elements");
    title->setSelectable(QCP::stWhole);
    plot->plotLayout()->insertRow(0);
    plot->plotLayout()->addElement(0, 0, title);

    // One text keeps the colour it is given, the other follows the theme it is drawn in.
    auto chosen = ax->text(QCP::AxisRatio { 0.05, 0.35 }, "Colour I chose",
                           QCPTextStyle { .color = QColor("#e67e22") });
    chosen->setSelectable(QCP::stWhole);
    chosen->setPadding(QMargins(4, 4, 4, 4));

    auto themed = ax->text(QCP::AxisRatio { 0.05, 0.6 }, "Colour from the theme");
    themed->setSelectable(QCP::stWhole);
    themed->setPadding(QMargins(4, 4, 4, 4));

    plot->rescaleAxes();
}

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

    auto* window = new QWidget;
    window->setWindowTitle("QCPTheme Demo \u2014 Light vs Dark (click elements to see selection colors)");
    window->resize(1200, 500);

    auto* layout = new QHBoxLayout(window);

    auto* lightPlot = new QCustomPlot;
    auto* darkPlot = new QCustomPlot;

    populatePlot(lightPlot);
    populatePlot(darkPlot);

    lightPlot->setTheme(QCPTheme::light(lightPlot));
    darkPlot->setTheme(QCPTheme::dark(darkPlot));

    layout->addWidget(lightPlot);
    layout->addWidget(darkPlot);

    window->show();
    return app.exec();
}
