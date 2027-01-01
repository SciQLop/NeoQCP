#include "snippets.h"

#include <QApplication>
#include <QStatusBar>

#include <cmath>
#include <memory>
#include <vector>

DOC_SNIPPET(interactions_drag_zoom, 600, 360)
{
    // [interactions_drag_zoom]
    QVector<double> t(400), v(400);
    for (int i = 0; i < 400; ++i)
    {
        t[i] = i * 0.05;
        v[i] = std::sin(t[i]) + 0.3 * std::sin(5.3 * t[i]);
    }
    auto ax = customPlot->axisRect();
    ax->line(t, v);
    ax->setRangeDrag(Qt::Horizontal); // pan along x only
    ax->setRangeZoom(Qt::Horizontal); // zoom along x only
    ax->setRangeZoomFactor(0.7); // stronger zoom per wheel step than the default 0.85
    // [/interactions_drag_zoom]
}

DOC_SNIPPET(interactions_drag_axes, 600, 360)
{
    // [interactions_drag_axes]
    QVector<double> t(200), temperature(200), pressure(200);
    for (int i = 0; i < 200; ++i)
    {
        t[i] = i * 0.1;
        temperature[i] = 20 + 5 * std::sin(t[i] / 3);
        pressure[i] = 1013 + 8 * std::cos(t[i] / 2);
    }
    auto ax = customPlot->axisRect();
    auto right = ax->twinY();
    auto temp = ax->add<QCPGraph>(t, temperature);
    auto pres = ax->add<QCPGraph>(ax->xAxis(), right, t, pressure);
    temp.setPen(QPen(QColor(214, 39, 40), 2));
    pres.setPen(QPen(QColor(31, 119, 180), 2));
    ax->yAxis().setLabel("temperature (°C)");
    right.setLabel("pressure (hPa)");

    const QList<QCPHandle<QCPAxis>> horizontal { ax->xAxis() };
    const QList<QCPHandle<QCPAxis>> vertical { ax->yAxis(), right };
    ax->setRangeDragAxes(horizontal, vertical);
    ax->setRangeZoomAxes(horizontal, vertical);
    // [/interactions_drag_axes]
}

DOC_SNIPPET(interactions_select, 600, 360)
{
    // [interactions_select]
    QVector<double> x(100), a(100), b(100);
    for (int i = 0; i < 100; ++i)
    {
        x[i] = i / 10.0;
        a[i] = std::sin(x[i]);
        b[i] = 0.5 * std::cos(x[i]);
    }
    auto ax = customPlot->axisRect();
    auto first = ax->line(x, a, { .name = "sin" });
    ax->line(x, b, { .pen = QPen(QColor(255, 127, 14)), .name = "cos / 2" });
    customPlot->legend->setVisible(true);

    // A select flag is added to the defaults (pan and zoom), never set in their place.
    customPlot->setInteraction(QCP::iSelectPlottables);
    customPlot->setInteraction(QCP::iSelectAxes);
    customPlot->setInteraction(QCP::iSelectLegend);
    customPlot->setInteraction(QCP::iMultiSelect);
    customPlot->setMultiSelectModifier(Qt::ShiftModifier);
    // What a click on the first graph, then a shift-click on the x axis, leaves selected:
    first->setSelection(QCPDataSelection(QCPDataRange(0, first->dataCount())));
    ax->xAxis()->setSelectedParts(QCPAxis::spAxis | QCPAxis::spTickLabels);
    // [/interactions_select]
}

DOC_SNIPPET(interactions_selection_types, 600, 360)
{
    // [interactions_selection_types]
    using namespace QCP::Literals;
    QVector<double> x(60), y(60);
    for (int i = 0; i < 60; ++i)
    {
        x[i] = i;
        y[i] = 10 * std::sin(i / 6.0);
    }
    auto graph = customPlot->axisRect()
                     ->line(x, y, { .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssCircle, 5_px) })
                     .setSelectable(QCP::stDataRange);

    auto decorator = std::make_unique<QCPSelectionDecorator>();
    decorator->setPen(QPen(QColor(214, 39, 40), 2.5));
    decorator->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(214, 39, 40), 7_px),
                               QCPScatterStyle::spPen | QCPScatterStyle::spShape
                                   | QCPScatterStyle::spSize);
    graph->setSelectionDecorator(std::move(decorator)); // the graph owns it now

    graph->setSelection(QCPDataSelection(QCPDataRange(20, 36)));
    customPlot->setInteraction(QCP::iSelectPlottables);
    // [/interactions_selection_types]
}

DOC_SNIPPET(interactions_selection_mean, 600, 360)
{
    // [interactions_selection_mean]
    QVector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i)
    {
        x[i] = i * 0.05;
        y[i] = std::sin(x[i]) + 0.2 * std::sin(7 * x[i]);
    }
    auto graph = customPlot->axisRect()->line(x, y).setSelectable(QCP::stMultipleDataRanges);
    graph->setSelection(QCPDataSelection(QCPDataRange(10, 50))
                        + QCPDataSelection(QCPDataRange(120, 150)));

    double sum = 0;
    for (const QCPDataRange& range : graph->selection().dataRanges())
        for (int i = range.begin(); i < range.end(); ++i)
            sum += graph->dataMainValue(i);
    const double mean = sum / graph->selection().dataPointCount();

    auto meanLine = customPlot->add<QCPItemStraightLine>();
    meanLine->point1->set(QCP::Data { 0, mean });
    meanLine->point2->set(QCP::Data { 1, mean });
    meanLine->setPen(QPen(QColor(44, 160, 44), 1.5, Qt::DashLine));
    // [/interactions_selection_mean]
}

DOC_SNIPPET(interactions_selection_rect, 600, 360)
{
    // [interactions_selection_rect]
    using namespace QCP::Literals;
    const int n = 300;
    QVector<double> x(n), y(n);
    for (int i = 0; i < n; ++i)
    {
        x[i] = i * 0.033;
        y[i] = std::sin(i * 1.7) * std::cos(i * 0.37);
    }
    auto cloud = customPlot->axisRect()
                     ->line(x, y,
                            { .scatterStyle
                              = QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(31, 119, 180), 5_px) })
                     .setLineStyle(QCPGraph::lsNone);
    cloud.setSelectable(QCP::stMultipleDataRanges);
    cloud->selectionDecorator()->setScatterStyle(
        QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(214, 39, 40), 5_px), QCPScatterStyle::spPen);

    customPlot->setInteraction(QCP::iSelectPlottables);
    customPlot->setInteraction(QCP::iMultiSelect);
    customPlot->setSelectionRectMode(QCP::srmSelect);
    customPlot->selectionRect()->setBrush(QColor(31, 119, 180, 30));

    // What dragging from (3, 0.7) to (6, -0.2) selects:
    QCPDataSelection inside;
    for (int i = 0; i < n; ++i)
        if (x[i] >= 3 && x[i] <= 6 && y[i] >= -0.2 && y[i] <= 0.7)
            inside.addDataRange(QCPDataRange(i, i + 1));
    cloud->setSelection(inside);
    auto dragged = customPlot->add<QCPItemRect>();
    dragged->topLeft->set(QCP::Data { 3, 0.7 });
    dragged->bottomRight->set(QCP::Data { 6, -0.2 });
    dragged->setPen(customPlot->selectionRect()->pen());
    dragged->setBrush(customPlot->selectionRect()->brush());
    QObject::connect(customPlot->selectionRect(), &QCPSelectionRect::started, dragged,
                     [dragged] { dragged->setVisible(false); });   // a real drag takes over
    // [/interactions_selection_rect]
}

DOC_CODE(interactions_crosshair)
{
    // [interactions_crosshair]
    std::vector<double> t(200), signal(200);
    for (std::size_t i = 0; i < t.size(); ++i)
    {
        t[i] = double(i) / 10;
        signal[i] = std::sin(t[i]) * std::exp(-t[i] / 10);
    }
    auto ax = customPlot->axisRect();
    auto line = ax->line(t, signal);
    ax->crosshair({ .plottable = line });
    // [/interactions_crosshair]
}

DOC_SNIPPET(interactions_data_locator, 600, 360)
{
    // [interactions_data_locator]
    using namespace QCP::Literals;
    QVector<double> t(300), v(300);
    for (int i = 0; i < 300; ++i)
    {
        t[i] = i * 0.03;
        v[i] = std::sin(t[i]) * std::exp(-t[i] / 6);
    }
    auto graph = customPlot->axisRect()->line(t, v);

    QCPDataLocator locator;
    if (locator.locateAtKey(graph, 3.7))
    {
        auto tracer = customPlot->add<QCPItemTracer>();
        tracer->position->set(QCP::Data { locator.key(), locator.value() });
        tracer->setStyle(QCPItemTracer::tsCircle);
        tracer->setSize(9_px);
        tracer->setPen(QPen(QColor(214, 39, 40), 2));
        auto label = customPlot->add<QCPItemText>();
        label->position->set(QCP::Data { locator.key(), locator.value() });
        label->setPositionAlignment(Qt::AlignLeft | Qt::AlignBottom);
        label->setPadding(QMargins(8, 0, 0, 8));
        label->setText(QString("index %1: t = %2, v = %3")
                           .arg(locator.dataIndex())
                           .arg(locator.key(), 0, 'f', 2)
                           .arg(locator.value(), 0, 'f', 3));
    }
    // [/interactions_data_locator]
}

DOC_CODE(interactions_gestures)
{
    // [interactions_gestures]
    customPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iGestures);
    // [/interactions_gestures]
    if (!customPlot->testAttribute(Qt::WA_AcceptTouchEvents))
        throw std::runtime_error("iGestures did not turn touch input on");
}

// [interactions_rect_mode_filter]
class ShiftDragZooms : public QObject
{
public:
    using QObject::QObject;

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            const bool shift = static_cast<QMouseEvent*>(event)->modifiers() & Qt::ShiftModifier;
            static_cast<QCustomPlot*>(watched)->setSelectionRectMode(shift ? QCP::srmZoom
                                                                           : QCP::srmNone);
        }
        return false; // the plot still handles the press
    }
};

// [/interactions_rect_mode_filter]

DOC_CODE(interactions_rect_mode_switch)
{
    // [interactions_rect_mode_switch]
    customPlot->installEventFilter(new ShiftDragZooms(customPlot));
    // [/interactions_rect_mode_switch]
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(300, 180), QPointF(300, 180),
                      Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
    QApplication::sendEvent(customPlot, &press);
    if (customPlot->selectionRectMode() != QCP::srmZoom)
        qFatal("interactions_rect_mode_switch: Shift did not switch to zoom");
}

DOC_CODE(interactions_signals)
{
    auto ax = customPlot->axisRect();
    ax->line(QVector<double> { 0, 1, 2 }, QVector<double> { 1, 0, 1 });
    // [interactions_signals]
    QObject::connect(ax->xAxis(), &QCPAxis::rangeChanged, [](const QCPRange& range)
                     { qDebug() << "x now spans" << range.lower << range.upper; });

    QObject::connect(customPlot, &QCustomPlot::plottableClick,
                     [](const QCPHandle<QCPPlottable>& plottable, QCPDataPoint point, QMouseEvent*)
                     {
                         qDebug() << plottable->name() << "clicked at row" << point.row
                                  << "component" << point.component;
                     });
    QCPDataPoint hit;
    if (customPlot->plottableAt(QPointF(120, 80), false, &hit))
        qDebug() << "hit row" << hit.row << "component" << hit.component;

    QObject::connect(customPlot, &QCustomPlot::selectionChangedByUser,
                     [customPlot]
                     {
                         for (auto graph : customPlot->selectedGraphs())
                             qDebug() << graph->name() << "has"
                                      << graph->selection().dataPointCount() << "selected points";
                     });
    // [/interactions_signals]
    ax->xAxis().setRange(0, 2);
}

DOC_CODE(interactions_locate_on_move)
{
    auto ax = customPlot->axisRect();
    auto graph = ax->line(QVector<double> { 0, 1, 2 }, QVector<double> { 0, 1, 0 });
    ax->xAxis().setRange(-1, 3);
    ax->yAxis().setRange(-1, 2);
    auto* statusBar = new QStatusBar(customPlot);
    // [interactions_locate_on_move]
    auto locator = std::make_shared<QCPDataLocator>();
    locator->setPlottable(graph);
    QObject::connect(
        customPlot, &QCustomPlot::mouseMove,
        [=](QMouseEvent* event)
        {
            if (locator->locate(event->position()))
                statusBar->showMessage(
                    QString("t = %1, v = %2").arg(locator->key()).arg(locator->value()));
        });
    // [/interactions_locate_on_move]
    customPlot->replot(); // lays out the axes, so coordToPixel below is exact
    const QPointF pos(ax->xAxis()->coordToPixel(1), ax->yAxis()->coordToPixel(1));
    QMouseEvent move(QEvent::MouseMove, pos, pos, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(customPlot, &move);
    if (statusBar->currentMessage() != "t = 1, v = 1")
        qFatal("interactions_locate_on_move: got \"%s\"", qPrintable(statusBar->currentMessage()));
}

DOC_CODE(interactions_busy)
{
    auto graph = customPlot->add<QCPGraph>();
    // [interactions_busy]
    graph->setBusy(true);
    // ... when the new data is in:
    graph->setBusy(false);
    // [/interactions_busy]
}
