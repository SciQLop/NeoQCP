#include "snippets.h"

#include <cmath>

DOC_SNIPPET(concepts_anatomy, 720, 480)
{
    // [concepts_anatomy]
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i / 20.0;
        y[i] = std::sin(x[i]) * std::exp(-x[i] / 6);
    }
    auto graph = customPlot->add<QCPGraph>()
        .setData(x, y)
        .setName("plottable: QCPGraph")
        .setPen(QPen(QColor(31, 119, 180), 2));
    customPlot->legend->setVisible(true);

    // Show all four axes; the top and right ones follow the bottom and left ones.
    customPlot->axisRect()->setupFullAxesBox(true);
    customPlot->axisRect()->xAxis()->setLabel("xAxis (bottom)");
    customPlot->axisRect()->yAxis()->setLabel("yAxis (left)");
    customPlot->axisRect()->axis(QCPAxis::atTop)->setLabel("xAxis2 (top, hidden by default)");
    customPlot->axisRect()->axis(QCPAxis::atRight)->setLabel("yAxis2 (right, hidden by default)");
    customPlot->axisRect()->xAxis()->setRange(0, 10);
    customPlot->axisRect()->yAxis()->setRange(-1, 1.2);

    customPlot->plotLayout()->insertRow(0);
    customPlot->plotLayout()->addElement(0, 0, new QCPTextElement(customPlot,
        "layout element: QCPTextElement", QFont("sans", 12, QFont::Bold)));

    auto note = customPlot->add<QCPItemText>();
    note->position->setCoords(3.9, 1.0);
    note->setText("items: QCPItemText, QCPItemLine");
    auto arrow = customPlot->add<QCPItemLine>();
    arrow->start->setParentAnchor(note->bottom);
    arrow->end->setCoords(1.45, 0.79);
    arrow->setHead(QCPLineEnding::esSpikeArrow);

    auto rectLabel = customPlot->add<QCPItemText>();
    rectLabel->position->setType(QCPItemPosition::ptAxisRectRatio);
    rectLabel->position->setCoords(0.98, 0.96);
    rectLabel->setPositionAlignment(Qt::AlignRight | Qt::AlignBottom);
    rectLabel->setText("axis rect: QCPAxisRect");
    // [/concepts_anatomy]
}

DOC_CODE(concepts_handles)
{
    // [concepts_handles]
    auto rect = customPlot->axisRect();
    rect->setupFullAxesBox(true);
    QCPAxis* rawAxis = customPlot->axisRect()->xAxis();
    QList<QCPAxis*> rawAxes = qcp::pointers(rect->axes());
    QObject::connect(customPlot->axisRect()->xAxis(), &QCPAxis::rangeChanged, customPlot, [] {});
    if (customPlot->axisRect()->xAxis() && rawAxes.contains(rawAxis))
        customPlot->axisRect()->xAxis()->setLabel("x");
    // [/concepts_handles]
}

DOC_SNIPPET(concepts_layers, 600, 360)
{
    // [concepts_layers]
    QVector<double> x(400), y(400);
    for (int i = 0; i < 400; ++i)
    {
        x[i] = i / 40.0;
        y[i] = std::sin(x[i]) + 0.3 * std::sin(5 * x[i]);
    }
    auto graph = customPlot->add<QCPGraph>()
        .setData(x, y)
        .setPen(QPen(QColor(31, 119, 180), 2))
        .setBrush(QColor(174, 199, 232));
    customPlot->axisRect()->xAxis()->setRange(0, 10);
    customPlot->axisRect()->yAxis()->setRange(-1.5, 1.5);

    // Grid lines now draw over the filled graph instead of under it.
    (void)customPlot->moveLayer(customPlot->layer("grid"), customPlot->layer("main"));

    // A new layer below "main": what goes on it stays behind the data.
    (void)customPlot->addLayer("bands", customPlot->layer("main"), QCustomPlot::limBelow);
    auto band = customPlot->add<QCPItemRect>();
    band->setLayer("bands");
    band->topLeft->setCoords(6, 10);
    band->bottomRight->setCoords(8, -10);
    band->setPen(Qt::NoPen);
    band->setBrush(QColor(255, 187, 120));
    // [/concepts_layers]
}

DOC_SNIPPET(concepts_coordinates, 600, 360)
{
    // [concepts_coordinates]
    customPlot->axisRect()->xAxis()->setRange(0, 10);
    customPlot->axisRect()->yAxis()->setRange(0, 5);
    customPlot->replot(); // lays out the axis rect, so pixel positions are known

    const double px = customPlot->axisRect()->xAxis()->coordToPixel(6);
    const double py = customPlot->axisRect()->yAxis()->coordToPixel(2.5);
    const double key = customPlot->axisRect()->xAxis()->pixelToCoord(px); // back to 6

    auto marker = customPlot->add<QCPItemTracer>();
    marker->position->setCoords(6, 2.5);
    marker->setStyle(QCPItemTracer::tsCircle);
    marker->setSize(10);
    marker->setPen(QPen(QColor(214, 39, 40), 2));
    auto label = customPlot->add<QCPItemText>();
    label->position->setParentAnchor(marker->position);
    label->position->setCoords(0, -12);
    label->setPositionAlignment(Qt::AlignBottom | Qt::AlignHCenter);
    label->setText(QString("data (%1, 2.5) is pixel (%2, %3)").arg(key).arg(px).arg(py));

    QObject::connect(customPlot, &QCustomPlot::mouseMove, customPlot,
                     [customPlot](QMouseEvent* event)
                     {
                         const double x = customPlot->axisRect()->xAxis()->pixelToCoord(event->position().x());
                         const double y = customPlot->axisRect()->yAxis()->pixelToCoord(event->position().y());
                         customPlot->setToolTip(QString("x = %1, y = %2").arg(x).arg(y));
                     });
    // [/concepts_coordinates]
}

DOC_CODE(concepts_replot_batch)
{
    auto graph = customPlot->add<QCPGraph>();
    const QVector<double> x { 0, 5, 10 }, y { 1, 3, 2 };
    // [concepts_replot_batch]
    graph->setData(x, y);
    customPlot->axisRect()->xAxis()->setRange(0, 10);
    customPlot->axisRect()->yAxis()->setLabel("signal");
    customPlot->replot();   // one redraw for all three changes
    // [/concepts_replot_batch]
}

DOC_CODE(concepts_queued_replot)
{
    // [concepts_queued_replot]
    QObject::connect(customPlot->axisRect()->xAxis(), &QCPAxis::rangeChanged,
                     customPlot, [customPlot](const QCPRange&) {
                         customPlot->replot(QCustomPlot::rpQueuedReplot);
                     });
    // [/concepts_queued_replot]
    customPlot->axisRect()->xAxis()->setRange(0, 10);
}
