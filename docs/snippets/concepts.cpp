#include "snippets.h"

#include <cmath>

DOC_SNIPPET(concepts_anatomy, 720, 480)
{
    // [concepts_anatomy]
    using namespace QCP::Literals;
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i / 20.0;
        y[i] = std::sin(x[i]) * std::exp(-x[i] / 6);
    }
    auto graph = customPlot->add<QCPGraph>()
        .setData(x, y)
        .setName("plottable: QCPGraph")
        .setPenWidth(2_px);
    customPlot->legend->setVisible(true);

    // Show all four axes; the top and right ones follow the bottom and left ones.
    auto ax = customPlot->axisRect();
    ax->setFrame();
    ax->xAxis().setLabel("xAxis (bottom)").setRange(0, 10);
    ax->yAxis().setLabel("yAxis (left)").setRange(-1, 1.2);
    ax->axis(QCPAxis::atTop)->setLabel("xAxis2 (top, hidden by default)");
    ax->axis(QCPAxis::atRight)->setLabel("yAxis2 (right, hidden by default)");

    customPlot->plotLayout()->insertRow(0);
    QCP_CHECK(customPlot->plotLayout()->addElement(0, 0,
                                         std::make_unique<QCPTextElement>(
                                             customPlot, "layout element: QCPTextElement",
                                             QFont("sans", 12, QFont::Bold))),
    "the guide snippet's call was refused");

    auto note = customPlot->add<QCPItemText>();
    note->position->setCoords(3.9, 1.0);
    note->setText("items: QCPItemText, QCPItemLine");
    auto arrow = customPlot->add<QCPItemLine>();
    QCP_CHECK(arrow->start->setParentAnchor(note->bottom),
              "the guide snippet's call was refused");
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
    rect->setFrame();
    auto xAxis = rect->xAxis();
    QCPAxis* rawAxis = xAxis;
    QList<QCPAxis*> rawAxes = qcp::pointers(rect->axes());
    QObject::connect(xAxis, &QCPAxis::rangeChanged, customPlot, [] {});
    if (xAxis && rawAxes.contains(rawAxis))
        xAxis.setLabel("x");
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
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setRange(-1.5, 1.5);

    // Grid lines now draw over the filled graph instead of under it.
    QCP_CHECK(customPlot->moveLayer(customPlot->layer("grid"), customPlot->layer("main")),
              "the guide snippet's call was refused");

    // A new layer below "main": what goes on it stays behind the data.
    QCP_CHECK(customPlot->addLayer("bands", customPlot->layer("main"), QCustomPlot::limBelow),
              "the guide snippet's call was refused");
    auto band = customPlot->add<QCPItemRect>();
    QCP_CHECK(band->setLayer("bands"),
              "the guide snippet's call was refused");
    band->topLeft->setCoords(6, 10);
    band->bottomRight->setCoords(8, -10);
    band->setPen(Qt::NoPen);
    band->setBrush(QColor(255, 187, 120));
    // [/concepts_layers]
}

DOC_SNIPPET(concepts_coordinates, 600, 360)
{
    // [concepts_coordinates]
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setRange(0, 5);
    customPlot->replot(); // lays out the axis rect, so pixel positions are known

    const double px = ax->xAxis()->coordToPixel(6);
    const double py = ax->yAxis()->coordToPixel(2.5);
    const double key = ax->xAxis()->pixelToCoord(px); // back to 6

    auto marker = customPlot->add<QCPItemTracer>();
    marker->position->setCoords(6, 2.5);
    marker->setStyle(QCPItemTracer::tsCircle);
    marker->setSize(10);
    marker->setPen(QPen(QColor(214, 39, 40), 2));
    auto label = customPlot->add<QCPItemText>();
    QCP_CHECK(label->position->setParentAnchor(marker->position),
              "the guide snippet's call was refused");
    label->position->setCoords(0, -12);
    label->setPositionAlignment(Qt::AlignBottom | Qt::AlignHCenter);
    label->setText(QString("data (%1, 2.5) is pixel (%2, %3)").arg(key).arg(px).arg(py));

    QObject::connect(customPlot, &QCustomPlot::mouseMove, customPlot,
                     [customPlot, ax](QMouseEvent* event)
                     {
                         const double x = ax->xAxis()->pixelToCoord(event->position().x());
                         const double y = ax->yAxis()->pixelToCoord(event->position().y());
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
    auto ax = customPlot->axisRect();
    ax->xAxis().setRange(0, 10);
    ax->yAxis().setLabel("signal");
    customPlot->replot();   // one redraw for all three changes
    // [/concepts_replot_batch]
}

DOC_CODE(concepts_queued_replot)
{
    // [concepts_queued_replot]
    auto ax = customPlot->axisRect();
    QObject::connect(ax->xAxis(), &QCPAxis::rangeChanged, customPlot,
                     [customPlot](const QCPRange&) {
                         customPlot->replot(QCustomPlot::rpQueuedReplot);
                     });
    // [/concepts_queued_replot]
    ax->xAxis().setRange(0, 10);
}
