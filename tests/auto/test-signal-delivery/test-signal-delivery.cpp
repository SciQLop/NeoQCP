#include "test-signal-delivery.h"
#include "../misuse-recorder.h"
#include "../retire-helper.h"
#include <QBindable>
#include <QTemporaryDir>
#include <QtTest/qtestspontaneevent.h>
#include <QThread>
#include <atomic>
#include <memory>
#include <utility>

namespace
{
QCustomPlot* plotWithGraph()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    plot->addGraph()->setData(QVector<double>{0, 10}, QVector<double>{0, 10});
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 10);
    return plot;
}

using PlotSignal = void (QCustomPlot::*)();

PlotSignal replotSignal(const QString& name)
{
    if (name == QLatin1String("beforeReplot"))
        return &QCustomPlot::beforeReplot;
    return name == QLatin1String("afterLayout") ? &QCustomPlot::afterLayout
                                                : &QCustomPlot::afterReplot;
}

QList<QCPLayerable*> layerablesOnLayers(const QCustomPlot& plot)
{
    QList<QCPLayerable*> result;
    for (int i = 0; i < plot.layerCount(); ++i)
        result += qcp::pointers(plot.layer(i)->children());
    return result;
}

QPoint pixelOf(const QCustomPlot& plot, double key, double value)
{
    return {qRound(plot.xAxis->coordToPixel(key)), qRound(plot.yAxis->coordToPixel(value))};
}

void sendMouse(QCustomPlot* plot, QEvent::Type type, QPoint pos, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, pos, plot->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(plot, &event);
}

void dragFromTo(QCustomPlot* plot, QPoint from, QPoint to)
{
    sendMouse(plot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(plot, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(plot, QEvent::MouseButtonRelease, to, Qt::NoButton);
}

class WheelRecorder : public QWidget
{
public:
    int wheels = 0;

protected:
    void wheelEvent(QWheelEvent* event) override
    {
        ++wheels;
        event->accept();
    }
};

int gMisuses = 0;
void countMisuse(const char*, const char*) { ++gMisuses; }

} // namespace

void TestSignalDelivery::nestedScopeDeliversAtOutermost()
{
    QCustomPlot plot;
    bool closing = false;
    int runs = 0;
    bool ranWhileClosing = false;
    {
        QCPEmissionScope outer;
        {
            QCPEmissionScope inner;
            plot.deliver(&plot, [&] {
                ++runs;
                ranWhileClosing = closing;
            });
        }
        QCOMPARE(runs, 0);
        closing = true;
    }
    QCOMPARE(runs, 1);
    QVERIFY(ranWhileClosing);
}

void TestSignalDelivery::deadSenderSkipped()
{
    QCustomPlot plot;
    auto* sender = new QObject;
    bool ran = false;
    {
        QCPEmissionScope scope;
        plot.deliver(sender, [&] { ran = true; });
        delete sender;
    }
    QVERIFY(!ran);
}

void TestSignalDelivery::slotDeletesPlotDuringReplot_data()
{
    QTest::addColumn<QString>("signal");
    for (const char* name : {"beforeReplot", "afterLayout", "afterReplot"})
        QTest::newRow(name) << QString::fromLatin1(name);
}

void TestSignalDelivery::slotDeletesPlotDuringReplot()
{
    QFETCH(QString, signal);
    auto* plot = plotWithGraph();
    const QPointer<QCustomPlot> alive(plot);
    connect(plot, replotSignal(signal), plot, [plot] { delete plot; });
    plot->replot();
    QVERIFY(!alive);
}

void TestSignalDelivery::replotSignalsSeeConsistentPlot()
{
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    QList<bool> replotting;
    const auto record = [&] { replotting << plot->isReplotting(); };
    connect(plot.get(), &QCustomPlot::beforeReplot, plot.get(), record);
    connect(plot.get(), &QCustomPlot::afterReplot, plot.get(), record);
    plot->replot();
    QCOMPARE(replotting, QList<bool>({false, false}));
}

void TestSignalDelivery::slotDeletesAxisDuringRescale()
{
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    QCPAxisRect* rect = plot->axisRect();
    const QCPHandle<QCPAxis> x = plot->xAxis;
    const QCPHandle<QCPAxis> y = plot->yAxis;
    bool removed = false;
    const auto removeOther = [&](const QCPHandle<QCPAxis>& other) {
        if (!std::exchange(removed, true))
            rect->removeAxis(other);
    };
    connect(x, &QCPAxis::rangeChanged, plot.get(),
            [&, y] { removeOther(y); });
    connect(y, &QCPAxis::rangeChanged, plot.get(),
            [&, x] { removeOther(x); });
    plot->graph(0)->setData(QVector<double>{-5, 20}, QVector<double>{-5, 20});
    plot->rescaleAxes();
    QVERIFY(removed);
    QCOMPARE(rect->axes().size(), 3);
}

void TestSignalDelivery::removeLayerWhileIntervalsAddsLayer()
{
    QCustomPlot plot;
    QCPLaneLayout lanes;
    QVERIFY(plot.addLayer(QStringLiteral("custom")));
    plot.setCurrentLayer(QStringLiteral("custom"));
    auto* intervals = plot.add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&lanes)).get();
    plot.setCurrentLayer(QStringLiteral("main"));
    const int layerables = layerablesOnLayers(plot).size();
    plot.removeLayer(QCPHandle<QCPLayer>(plot.layer(QStringLiteral("custom"))));
    QVERIFY(intervals->layer());
    const QCPLayer* labels = plot.layer(intervals->layer()->name() + ".intervals-labels");
    QVERIFY(labels);
    QCOMPARE(labels->index(), intervals->layer()->index() + 1);
    QCOMPARE(labels->children().size(), 1);
    QCOMPARE(layerablesOnLayers(plot).size(), layerables);
    for (QCPLayerable* layerable : layerablesOnLayers(plot))
        QCOMPARE(layerable->layer()->parentPlot(), &plot);
    plot.replot();
}

void TestSignalDelivery::deletePlotFromBeforeReplotWithHandle_data()
{
    slotDeletesPlotDuringReplot_data();
}

void TestSignalDelivery::deletePlotFromBeforeReplotWithHandle()
{
    QFETCH(QString, signal);
    auto* plot = plotWithGraph();
    const QCPHandle<QCPGraph> graph(plot->graph(0));
    connect(plot, replotSignal(signal), plot, [plot] { delete plot; });
    plot->replot();
    QVERIFY(!graph);
    QVERIFY(graph.get() == nullptr);
}

void TestSignalDelivery::deletedChildSkipsQueuedEmission()
{
    // Deleting a part inside an operation is reported, twice here: the graph the test deletes, and
    // the child its destroyed() slot deletes. Both are still safe, which is what this test proves.
    test_misuse::Scoped misuse;
    QCustomPlot plot;
    QCPGraph* queued = plot.addGraph();
    QCPGraph* other = plot.addGraph();
    connect(other, &QObject::destroyed, &plot, [queued] { delete queued; });
    bool ran = false;
    {
        QCPEmissionScope scope;
        plot.deliver(queued, [&ran] { ran = true; });
        delete other;
    }
    QVERIFY(!ran);
    QCOMPARE(plot.graphCount(), 0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
}

void TestSignalDelivery::beforeReplotChangesShowInSameReplot()
{
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    plot->replot();
    connect(plot.get(), &QCustomPlot::beforeReplot, plot.get(),
            [&plot] { plot->xAxis->setRange(100, 200); }, Qt::SingleShotConnection);
    plot->replot();
    const QVector<double> ticks = plot->xAxis->tickVector();
    QVERIFY(!ticks.isEmpty());
    QVERIFY2(ticks.first() >= 100, "the replot drew the range from before its beforeReplot slot");
}

void TestSignalDelivery::anEditBeforeAReplotAsksForNoSecondOne()
{
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    plot->replot();
    QTest::qWait(20);
    int frames = 0;
    connect(plot.get(), &QCustomPlot::beforeReplot, plot.get(), [&] {
        ++frames;
        plot->graph(0)->addData(double(10 + frames), 1.0);
    });
    plot->replot();
    QTest::qWait(50);
    QCOMPARE(frames, 1);
    plot->replot(QCustomPlot::rpQueuedReplot); // a later request counts again
    QTRY_COMPARE(frames, 2);
}

void TestSignalDelivery::afterLayoutSeesExportViewport()
{
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    // The export lays out at its size, then once more for the screen when it returns.
    const QSize screen = plot->size();
    QList<QSize> seen;
    connect(plot.get(), &QCustomPlot::afterLayout, plot.get(),
            [&] { seen.append(plot->viewport().size()); });
    const QPixmap pixmap = plot->toPixmap(QCPExportOptions { .size = QSize(800, 600) });
    QVERIFY(!pixmap.isNull());
    QVERIFY(seen.contains(QSize(800, 600)));
    QCOMPARE(seen.last(), screen);
}

void TestSignalDelivery::deleteLayerWhoseChildSlotDeletesPlot()
{
    auto* plot = plotWithGraph();
    const QPointer<QCustomPlot> alive(plot);
    QVERIFY(plot->addLayer(QStringLiteral("custom")));
    QCPGraph* graph = plot->graph(0);
    graph->setLayer(QStringLiteral("custom"));
    connect(graph, &QCPLayerable::layerChanged, plot, [plot] { delete plot; });
    delete plot->layer(QStringLiteral("custom"));
    QVERIFY(!alive);
}

void TestSignalDelivery::deleteAxisRectWhoseSlotDeletesPlot()
{
    auto* plot = plotWithGraph();
    const QPointer<QCustomPlot> alive(plot);
    auto* rect = new QCPAxisRect(plot);
    QVERIFY(plot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
    QCPGraph* graph = plot->graph(0);
    connect(rect->axis(QCPAxis::atBottom), &QObject::destroyed, plot,
            [plot, graph] { graph->setLayer(plot->layer(QStringLiteral("axes"))); });
    connect(graph, &QCPLayerable::layerChanged, plot, [plot] { delete plot; });
    delete rect;
    QVERIFY(!alive);
}

void TestSignalDelivery::slotDeletesPlotDuringExport_data()
{
    QTest::addColumn<QString>("format");
    for (const char* name : {"toPixmap", "toPainter", "savePdf"})
        QTest::newRow(name) << QString::fromLatin1(name);
}

void TestSignalDelivery::slotDeletesPlotDuringExport()
{
    QFETCH(QString, format);
    auto* plot = plotWithGraph();
    const QPointer<QCustomPlot> alive(plot);
    connect(plot, &QCustomPlot::afterLayout, plot, [plot] { delete plot; });
    if (format == QLatin1String("toPixmap"))
        QVERIFY(!plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    else if (format == QLatin1String("toPainter"))
    {
        QPixmap target(400, 300);
        QCPPainter painter(&target);
        plot->toPainter(&painter, 400, 300);
    }
    else
    {
        QTemporaryDir dir;
        QVERIFY(!plot->savePdf(dir.filePath(QStringLiteral("plot.pdf")), QCPExportOptions { .size = QSize(400, 300) }));
    }
    QVERIFY(!alive);
}

void TestSignalDelivery::deleteInsideOwnEventReportsMisuse()
{
    using Kind = QCPEmissionScope::Kind;
    gMisuses = 0;
    const auto previous = qcp::setMisuseHandler(countMisuse);
    {
        auto* plot = new QCustomPlot;
        const QCPEmissionScope scope(QCPEmissionScope::Kind::WidgetEvent, plot);
        delete plot;
    }
    const int insideEvent = gMisuses;
    {
        // A widget event nested under a method scope: processEvents() from a rangeChanged slot.
        auto* plot = new QCustomPlot;
        const QCPEmissionScope methodScope;
        const QCPEmissionScope nested(QCPEmissionScope::Kind::WidgetEvent, plot);
        delete plot;
    }
    const int nestedEvent = gMisuses - insideEvent;
    {
        // Once the widget event closed, the open method scope alone does not report.
        auto* plot = new QCustomPlot;
        const QCPEmissionScope methodScope;
        {
            const QCPEmissionScope closed(QCPEmissionScope::Kind::WidgetEvent, plot);
        }
        delete plot;
    }
    {
        auto* plot = new QCustomPlot;
        const QCPEmissionScope event(QCPEmissionScope::Kind::WidgetEvent, plot);
        const QCPEmissionScope nestedInput(QCPEmissionScope::Kind::Event);
        delete plot;
    }
    {
        // Closing a panel from a click slot stays allowed: Qt does not touch the widget after a
        // mouse handler returns.
        auto* plot = new QCustomPlot;
        const QCPEmissionScope mouseScope(QCPEmissionScope::Kind::Event);
        delete plot;
    }
    delete new QCustomPlot;
    qcp::setMisuseHandler(previous);
    QCOMPARE(insideEvent, 1);
    QCOMPARE(nestedEvent, 1);
    QCOMPARE(gMisuses, 3);
}

void TestSignalDelivery::replotFromReplotSignalIsIgnored_data()
{
    slotDeletesPlotDuringReplot_data();
}

void TestSignalDelivery::replotFromReplotSignalIsIgnored()
{
    QFETCH(QString, signal);
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    int depth = 0;
    int deepest = 0;
    int replots = 0;
    connect(plot.get(), &QCustomPlot::beforeReplot, plot.get(), [&] {
        ++replots;
        deepest = std::max(deepest, ++depth);
    });
    connect(plot.get(), &QCustomPlot::afterReplot, plot.get(), [&] { --depth; });
    connect(plot.get(), replotSignal(signal), plot.get(), [&] { plot->replot(); });
    plot->replot();
    QCOMPARE(replots, 1);
    QCOMPARE(deepest, 1);
    QCOMPARE(depth, 0);
}

void TestSignalDelivery::pendingSignalsDieWithThePlot()
{
    auto* plot = plotWithGraph();
    QObject outlivesThePlot;
    bool ran = false;
    {
        QCPEmissionScope scope;
        plot->deliver(&outlivesThePlot, [&ran] { ran = true; });
        delete plot;
    }
    QVERIFY(!ran);
}

void TestSignalDelivery::slotDeletesPlotOnClick()
{
    auto* plot = plotWithGraph();
    const QPointer<QCustomPlot> alive(plot);
    plot->replot();
    bool clicked = false;
    connect(plot, &QCustomPlot::plottableClick, plot, [&clicked, plot] {
        clicked = true;
        delete plot;
    });
    QTest::mouseClick(plot, Qt::LeftButton, Qt::NoModifier, pixelOf(*plot, 5, 5));
    QVERIFY(clicked);
    QVERIFY(!alive);
}

void TestSignalDelivery::aQueuedClickHandsAnEmptyHandleForADeletedGraph()
{
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    plot->replot();
    const QCPHandle<QCPGraph> graph = plot->graph(0);
    QObject receiver;
    bool ran = false;
    QCPHandle<QCPPlottable> clicked;
    QCPDataPoint point;
    connect(plot.get(), &QCustomPlot::plottableClick, &receiver,
            [&](const QCPHandle<QCPPlottable>& plottable, QCPDataPoint at, QMouseEvent*) {
                ran = true;
                clicked = plottable;
                point = at;
            },
            Qt::QueuedConnection);
    QTest::mouseClick(plot.get(), Qt::LeftButton, Qt::NoModifier, pixelOf(*plot, 5, 5));
    QVERIFY(!ran);
    plot->removeGraph(graph);
    QCoreApplication::processEvents();
    QVERIFY(ran);
    QVERIFY2(!clicked, "the queued click still reached the deleted graph");
    QCOMPARE(point, (QCPDataPoint { 1, 0 }));
}

void TestSignalDelivery::slotsRunBeforeEventReturns()
{
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    plot->setInteraction(QCP::iRangeDrag);
    plot->replot();
    bool ran = false;
    QCPLayerable* handledBy = nullptr;
    connect(plot.get(), &QCustomPlot::mousePress, plot.get(), [&] {
        ran = true;
        handledBy = plot->mMouseEventLayerable;
    });
    const QPoint offTheGraph = pixelOf(*plot, 8, 2);
    QTest::mousePress(plot.get(), Qt::LeftButton, Qt::NoModifier, offTheGraph);
    QVERIFY(ran);
    QCOMPARE(handledBy, plot->axisRect());
    QTest::mouseRelease(plot.get(), Qt::LeftButton, Qt::NoModifier, offTheGraph);
}

void TestSignalDelivery::wheelIgnoredInSlotReachesParent()
{
    WheelRecorder parent;
    parent.resize(400, 300);
    auto* plot = plotWithGraph();
    plot->setParent(&parent);
    // QCustomPlot sets it, as 2.x did; a plot in a scroll area clears it to pass wheels on.
    plot->setAttribute(Qt::WA_NoMousePropagation, false);
    plot->show();
    parent.show();
    QVERIFY(QTest::qWaitForWindowExposed(&parent));
    connect(plot, &QCustomPlot::mouseWheel, plot, [](QWheelEvent* event) { event->ignore(); });
    const QPointF pos = plot->rect().center();
    QWheelEvent wheel(pos, plot->mapToGlobal(pos), QPoint(), QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QSpontaneKeyEvent::setSpontaneous(&wheel); // QApplication propagates spontaneous wheels only
    QCoreApplication::instance()->notify(plot, &wheel);
    QCOMPARE(parent.wheels, 1);
}

void TestSignalDelivery::nestedEventDeliversWhenItReturns()
{
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    plot->replot();
    int clicks = 0;
    QPoint clickedAt;
    connect(plot.get(), &QCustomPlot::plottableClick, plot.get(),
            [&](const QCPHandle<QCPPlottable>&, QCPDataPoint, QMouseEvent* event) {
                ++clicks;
                clickedAt = event->pos();
            });
    plot->graph(0)->setData(QVector<double>{-5, 20}, QVector<double>{-5, 20});
    int clicksWhenTheEventReturned = -1;
    QPoint onGraph;
    connect(plot->xAxis, &QCPAxis::rangeChanged, plot.get(),
            [&] {
                onGraph = pixelOf(*plot, 5, 5);
                QTest::mouseClick(plot.get(), Qt::LeftButton, Qt::NoModifier, onGraph);
                clicksWhenTheEventReturned = clicks;
            },
            Qt::SingleShotConnection);
    plot->rescaleAxes();
    QCOMPARE(clicksWhenTheEventReturned, 1);
    QCOMPARE(clickedAt, onGraph);
}

void TestSignalDelivery::replotSignalOfAWidgetEventRunsInsideIt_data()
{
    QTest::addColumn<bool>("byShow");
    QTest::newRow("resize") << false;
    QTest::newRow("show") << true;
}

void TestSignalDelivery::replotSignalOfAWidgetEventRunsInsideIt()
{
    QFETCH(bool, byShow);
    std::unique_ptr<QCustomPlot> plot(plotWithGraph());
    int runs = 0;
    int runsOutsideWidgetEvent = 0;
    connect(plot.get(), &QCustomPlot::afterReplot, plot.get(), [&] {
        ++runs;
        runsOutsideWidgetEvent += !plot->insideWidgetEvent();
    });
    if (byShow)
        plot->show();
    else
    {
        QResizeEvent resize(QSize(500, 400), plot->size());
        QCoreApplication::sendEvent(plot.get(), &resize);
    }
    QVERIFY(runs > 0);
    QVERIFY2(runsOutsideWidgetEvent == 0, "deleting the plot from this slot would not be reported");
}

void TestSignalDelivery::wheelSlotIgnoringAndDeletingThePlotIsSafe()
{
    WheelRecorder parent;
    parent.resize(400, 300);
    QPointer<QCustomPlot> plot = plotWithGraph();
    plot->setParent(&parent);
    plot->show();
    parent.show();
    QVERIFY(QTest::qWaitForWindowExposed(&parent));
    connect(plot, &QCustomPlot::mouseWheel, plot, [&plot](QWheelEvent* event) {
        event->ignore();
        delete plot;
    });
    const QPointF pos = plot->rect().center();
    QWheelEvent wheel(pos, plot->mapToGlobal(pos), QPoint(), QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QSpontaneKeyEvent::setSpontaneous(&wheel);
    QCoreApplication::instance()->notify(plot, &wheel);
    QVERIFY(!plot);
}

void TestSignalDelivery::releaseSlotIgnoringAndDeletingThePlotIsSafe()
{
    QPointer<QCustomPlot> plot = plotWithGraph();
    plot->show();
    QVERIFY(QTest::qWaitForWindowExposed(plot));
    connect(plot, &QCustomPlot::mouseRelease, plot, [&plot](QMouseEvent* event) {
        event->ignore();
        delete plot;
    });
    QTest::mouseClick(plot, Qt::LeftButton, Qt::NoModifier, plot->rect().center());
    QVERIFY(!plot);
}

void TestSignalDelivery::nestedEventKeepsOuterEntriesQueued()
{
    QCustomPlot plot;
    bool ranA = false;
    bool ranB = false;
    {
        const QCPEmissionScope outer;
        plot.deliver(&plot, [&ranA] { ranA = true; });
        {
            const QCPEmissionScope nested(QCPEmissionScope::Kind::Event);
            plot.deliver(&plot, [&ranB] { ranB = true; });
        }
        QVERIFY(ranB);
        QVERIFY(!ranA);
    }
    QVERIFY(ranA);
}

void TestSignalDelivery::plottableDestroyedSlotDeletingThePlotIsSafe()
{
    auto* plot = new QCustomPlot;
    QCPGraph* graph = plot->addGraph().get();
    graph->setData(QVector<double>{ 0, 1 }, QVector<double>{ 0, 1 });
    const QPointer<QCustomPlot> alive(plot);
    // ~QObject sends destroyed() while the plottable is still a child of the plot: the plot's own
    // deletion then reaches it again unless deletePlottable un-parents it first.
    connect(graph, &QObject::destroyed, plot, [plot] { delete plot; });

    plot->removePlottable(QCPHandle<QCPPlottable>(graph));
    runDeferredDeletes(); // the graph leaves at once; its free runs the slot that deletes the plot

    QVERIFY(!alive);
}

void TestSignalDelivery::itemDestroyedSlotDeletingThePlotIsSafe()
{
    auto* plot = new QCustomPlot;
    auto* item = plot->add<QCPItemText>().get();
    const QPointer<QCustomPlot> alive(plot);
    connect(item, &QObject::destroyed, plot, [plot] { delete plot; });

    plot->removeItem(QCPHandle<QCPItem>(item));
    runDeferredDeletes(); // the item leaves at once; its free runs the slot that deletes the plot

    QVERIFY(!alive);
}

void TestSignalDelivery::clearItemsWithDestroyedSlotDeletingThePlotIsSafe()
{
    auto* plot = new QCustomPlot;
    auto* first = plot->add<QCPItemText>().get();
    QVERIFY(plot->add<QCPItemText>());
    const QPointer<QCustomPlot> alive(plot);
    connect(first, &QObject::destroyed, plot, [plot] { delete plot; });

    const int removed = plot->clearItems();
    runDeferredDeletes(); // the items leave at once; their free runs the slot that deletes the plot

    QCOMPARE(removed, 2);
    QVERIFY(!alive);
}

void TestSignalDelivery::clearItemsDeliversNoLayerChanged()
{
    QFETCH(QString, action);
    const test_misuse::Scoped misuse;
    auto* plot = new QCustomPlot;
    auto* item = plot->add<QCPItemText>().get();
    const QPointer<QCustomPlot> alive(plot);
    const int layersBefore = plot->layerCount();
    int heard = 0;
    // The item hears nothing while the plot walks its layers: a slot that changed that walk
    // would free what the loop still reads.
    connect(item, &QCPLayerable::layerChanged, plot, [&](QCPLayer*) {
        ++heard;
        if (action == QLatin1String("deletePlot"))
            delete plot;
        else if (action == QLatin1String("removeLayer"))
            plot->removeLayer(plot->layer("legend"));
        else
            plot->addLayer(QStringLiteral("added"), plot->layer("main"));
    });

    QCOMPARE(plot->clearItems(), 1);

    QVERIFY(alive);
    QCOMPARE(heard, 0);
    QCOMPARE(plot->layerCount(), layersBefore);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().what.c_str());
    delete plot;
}

void TestSignalDelivery::clearItemsDeliversNoLayerChanged_data()
{
    QTest::addColumn<QString>("action");
    QTest::newRow("slot deletes the plot") << QStringLiteral("deletePlot");
    QTest::newRow("slot removes a layer") << QStringLiteral("removeLayer");
    QTest::newRow("slot adds a layer") << QStringLiteral("addLayer");
}

void TestSignalDelivery::clearedAndRemovedItemsBothHearNoLayerChanged()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    auto removed = plot.add<QCPItemText>();
    int heard = 0;
    connect(removed.get(), &QCPLayerable::layerChanged, &plot, [&heard](QCPLayer*) { ++heard; });
    plot.removeItem(removed);
    QCOMPARE(heard, 0);

    auto cleared = plot.add<QCPItemText>();
    connect(cleared.get(), &QCPLayerable::layerChanged, &plot, [&heard](QCPLayer*) { ++heard; });
    QCOMPARE(plot.clearItems(), 1);
    QCOMPARE(heard, 0);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().what.c_str());
}

void TestSignalDelivery::deleteLaterAndDeleteDeliverNoTeardownSignals()
{
    const auto teardownOf = [](bool later)
    {
        auto* plot = new QCustomPlot;
        QObject collector;
        int layerChanges = 0;
        int destroyed = 0;
        connect(plot, &QObject::destroyed, &collector, [&destroyed] { ++destroyed; });
        connect(plot->selectionRect(), &QCPLayerable::layerChanged, &collector,
                [&layerChanges] { ++layerChanges; });
        if (later)
        {
            plot->deleteLater();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        else
            delete plot;
        return std::pair{ layerChanges, destroyed };
    };
    // Teardown delivers nothing through qcpEmit, whichever way the plot goes: a slot would see a
    // plot and a layer that are partly gone. Qt's destroyed() arrives once in both cases.
    const auto byDelete = teardownOf(false);
    const auto byDeleteLater = teardownOf(true);
    QCOMPARE(byDelete.first, 0);
    QCOMPARE(byDeleteLater.first, 0);
    QCOMPARE(byDelete.second, 1);
    QCOMPARE(byDeleteLater.second, 1);
}

void TestSignalDelivery::qcpEmitHoldsUntilTheScopeCloses()
{
    QCustomPlot plot;
    QCPAxis* axis = plot.xAxis;
    int received = 0;
    QCPRange receivedRange;
    connect(axis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange& range) {
                ++received;
                receivedRange = range;
            });
    const int before = received;
    {
        const QCPEmissionScope scope;
        QCPRange range(3, 7);
        qcpEmit(static_cast<QCPAxisBase*>(axis), &plot, &QCPAxisBase::rangeChanged, range,
                QCPRange(2, 6));
        range = QCPRange(1, 2); // the emission took a copy at the call
        QCOMPARE(received, before);
    }
    QCOMPARE(received, before + 1);
    QCOMPARE(receivedRange, QCPRange(3, 7));
}

void TestSignalDelivery::noPlotEmitsAtOnce()
{
    QCPTheme theme;
    int received = 0;
    connect(&theme, &QCPTheme::changed, &theme, [&received] { ++received; });
    qcpEmit(&theme, nullptr, &QCPTheme::changed);
    QCOMPARE(received, 1);
}

void TestSignalDelivery::deadSenderIsNotDelivered()
{
    QCustomPlot plot;
    auto* sender = new QCPTheme;
    int received = 0;
    connect(sender, &QCPTheme::changed, &plot, [&received] { ++received; });
    {
        const QCPEmissionScope scope;
        qcpEmit(sender, &plot, &QCPTheme::changed);
        delete sender;
    }
    QCOMPARE(received, 0);
}

// The entry is decided by its sender, not by the plot it was queued under: a sender that leaves its
// plot inside the same scope still delivers, even when an earlier slot deletes the plot.
void TestSignalDelivery::aSenderThatLeftItsPlotStillDelivers()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCustomPlot* const plot = ownedPlot.get();
    QCPAxis* const axis = plot->xAxis;
    int received = 0;
    connect(axis, &QCPAxis::labelChanged, axis, [&received] { ++received; });
    connect(plot, &QCustomPlot::afterReplot, plot, [&ownedPlot] { ownedPlot.reset(); },
            Qt::SingleShotConnection);

    std::unique_ptr<QCPLayoutElement> taken;
    {
        const QCPEmissionScope scope;
        qcpEmitHeard(plot, plot, &QCustomPlot::afterReplot); // delivers first and deletes the plot
        qcpEmitHeard(axis, plot, &QCPAxis::labelChanged, QStringLiteral("after the plot"));
        taken = plot->plotLayout()->take(plot->axisRect()); // the axis leaves, and lives
        QVERIFY(taken);
        QCOMPARE(received, 0);
    }
    QVERIFY2(!ownedPlot, "the slot did not delete the plot");
    QCOMPARE(received, 1);
    QVERIFY2(!axis->parentPlot(), "the axis still names the plot it left");
    taken.reset();
}

// E-4c: layout passes set properties inside replot's scope, so an emission nobody receives must not
// be queued. A slot, a spy and a QBindable adaptor are receivers.
void TestSignalDelivery::noReceiverEmitQueuesNothing()
{
    QCustomPlot plot;
    QCPAxis* axis = plot.xAxis;
    const QCPEmissionScope scope;

    std::size_t before = qcp::detail::threadEmissions().size();
    axis->setLabel(QStringLiteral("nobody listens"));
    qcpEmit(axis, &plot, &QCPAxis::labelChanged, QStringLiteral("nobody"));
    QCOMPARE(qcp::detail::threadEmissions().size(), before);

    QSignalSpy spy(axis, &QCPAxis::labelChanged);
    axis->setLabel(QStringLiteral("a spy listens"));
    QCOMPARE(qcp::detail::threadEmissions().size(), before + 1);
    QCOMPARE(spy.count(), 0);

    QCPAxis* other = plot.yAxis;
    QBindable<QString> label(other, "label");
    int notified = 0;
    const QPropertyNotifier notifier = label.addNotifier([&notified] { ++notified; });
    before = qcp::detail::threadEmissions().size();
    other->setLabel(QStringLiteral("a binding listens"));
    QCOMPARE(qcp::detail::threadEmissions().size(), before + 1);
    QCOMPARE(notified, 0);

    // A sender counting its own receivers skips the probe: the emission is queued as it asks.
    before = qcp::detail::threadEmissions().size();
    auto* nobodyHears = new QCPTheme(&plot);
    qcpEmitHeard(nobodyHears, &plot, &QCPTheme::changed);
    QCOMPARE(qcp::detail::threadEmissions().size(), before + 1);
}

void TestSignalDelivery::aWorkerThreadFreesItsQueueWhenItEnds()
{
    const std::size_t before = qcp::detail::liveEmissionQueues();
    QThread worker;
    QObject::connect(&worker, &QThread::started, [&worker]
                     {
                         const QCPEmissionScope scope;
                         worker.quit();
                     });
    worker.start();
    worker.wait(); // joins the thread: its thread-locals are destroyed by the time it returns
    QCOMPARE(qcp::detail::liveEmissionQueues(), before);
}

namespace
{
// Emits as the thread ends, after the queue's guard has run: its scope must open a fresh queue
// and deliver.
struct ThreadEndEmitter
{
    QCPTheme theme;
    ~ThreadEndEmitter()
    {
        const QCPEmissionScope scope;
        qcpEmit(&theme, nullptr, &QCPTheme::changed);
    }
};
}

void TestSignalDelivery::anEmitAfterTheGuardRanDelivers()
{
    std::atomic<int> delivered{0};
    QThread worker;
    QObject::connect(&worker,
                     &QThread::started,
                     [&delivered, &worker]
                     {
                         static thread_local ThreadEndEmitter emitter;
                         QObject::connect(&emitter.theme,
                                          &QCPTheme::changed,
                                          &emitter.theme,
                                          [&delivered] { ++delivered; });
                         const QCPEmissionScope scope;
                         qcpEmit(&emitter.theme, nullptr, &QCPTheme::changed);
                         worker.quit();
                     });
    worker.start();
    worker.wait(); // joins the thread: the emitter's destructor has run by the time it returns
    QCOMPARE(delivered.load(), 2);
}

void TestSignalDelivery::rangeSlotSeesTheNewScaleType()
{
    QCustomPlot plot;
    QCPAxis* axis = plot.xAxis;
    axis->setRange(-5, 10);
    QStringList order;
    QCPScale seenType = QCPScale::linear();
    QCPRange seenRange;
    connect(axis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                order << QStringLiteral("rangeChanged");
                seenType = axis->scale();
                seenRange = axis->range();
            });
    connect(axis, &QCPAxis::scaleChanged, &plot,
            [&order](QCPScale) { order << QStringLiteral("scaleChanged"); });
    axis->setScale(QCPScale::log());
    QCOMPARE(order,
             QStringList({ QStringLiteral("rangeChanged"), QStringLiteral("scaleChanged") }));
    QCOMPARE(seenType, QCPScale::log());
    QCOMPARE(seenRange, axis->range());
    QVERIFY2(seenRange.lower > 0, "the slot saw the range from before the log sanitisation");
}

void TestSignalDelivery::slotReenteringTheSetterDeliversInOrder()
{
    QCustomPlot plot;
    QCPAxis* axis = plot.xAxis;
    axis->setRange(0, 10);
    QList<QCPRange> received;
    connect(axis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange& range, const QCPRange&)
            {
                received << range;
                if (received.size() == 1)
                    axis->setRange(2, 3);
            });
    axis->setRange(1, 2);
    QCOMPARE(received.size(), 2);
    QCOMPARE(received.at(0), QCPRange(1, 2));
    QCOMPARE(received.at(1), QCPRange(2, 3));
}

void TestSignalDelivery::slotDeletingThePlotDropsTheRestOfTheChain()
{
    auto* plot = new QCustomPlot;
    const QPointer<QCustomPlot> alive(plot);
    plot->xAxis->setRange(0, 10);
    bool sawRangeChanged = false;
    int scaleTypes = 0;
    connect(plot->xAxis, &QCPAxis::rangeChanged, plot,
            [&, plot](const QCPRange&, const QCPRange&)
            {
                sawRangeChanged = true;
                delete plot;
            });
    connect(plot->xAxis, &QCPAxis::scaleChanged, plot, [&scaleTypes] { ++scaleTypes; });
    plot->xAxis->setScale(QCPScale::log());
    QVERIFY(sawRangeChanged);
    QVERIFY(!alive);
    QCOMPARE(scaleTypes, 0);
}

void TestSignalDelivery::teardownOpensNoDelivery()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    int received = 0;
    const QList<QCPAxis*> axes = { plot->xAxis, plot->yAxis, plot->xAxis2, plot->yAxis2 };
    for (QCPAxis* axis : axes)
    {
        connect(axis, &QCPAxis::rangeChanged, plot,
                [&received](const QCPRange&, const QCPRange&) { ++received; });
        connect(axis, &QCPAxis::selectionChanged, plot, [&received] { ++received; });
        connect(axis, &QCPAxis::selectableChanged, plot, [&received] { ++received; });
    }
    delete plot;
    QCOMPARE(received, 0);
}

void TestSignalDelivery::aDestroyedPlotDeliversNothing()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    plot->setAxisRectGrid(2, 1, { .rowStretch = { 1.0, 2.0 } });
    QObject collector;
    int destroyed = 0;
    int rowStretchChanges = 0;
    int columnStretchChanges = 0;
    int layerChanges = 0;
    connect(plot, &QObject::destroyed, &collector, [&destroyed] { ++destroyed; });
    connect(plot->plotLayout(), &QCPLayoutGrid::rowStretchFactorsChanged, &collector,
            [&rowStretchChanges](const QList<double>&) { ++rowStretchChanges; });
    connect(plot->plotLayout(), &QCPLayoutGrid::columnStretchFactorsChanged, &collector,
            [&columnStretchChanges](const QList<double>&) { ++columnStretchChanges; });
    connect(plot->selectionRect(), &QCPLayerable::layerChanged, &collector,
            [&layerChanges](QCPLayer*) { ++layerChanges; });

    delete plot;

    // A slot of a plot being destroyed would see half of a plot: qcpEmit* drops those deliveries,
    // the layout's teardown signals among them. A layer's teardown takes its children out without
    // a layerChanged, so none arrives from there either. Qt's own destroyed() is not one of ours
    // and still arrives.
    QCOMPARE(destroyed, 1);
    QCOMPARE(rowStretchChanges, 0);
    QCOMPARE(columnStretchChanges, 0);
    QCOMPARE(layerChanges, 0);
}

void TestSignalDelivery::oneArgumentRangeSlotConnects()
{
    QCustomPlot plot;
    QCPRange received;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&received](const QCPRange& range) { received = range; });
    plot.xAxis->setRange(1, 2);
    QCOMPARE(received, QCPRange(1, 2));
}

void TestSignalDelivery::slotReenteringAScopedSetterLeavesTheLastSignalCurrent()
{
    QCustomPlot plot;
    QCPAxis* axis = plot.xAxis;
    axis->setRange(-5, 10);
    QList<QCPScale> received;
    connect(axis, &QCPAxis::rangeChanged, &plot,
            [axis](const QCPRange&, const QCPRange&) { axis->setScale(QCPScale::linear()); });
    connect(axis, &QCPAxis::scaleChanged, &plot,
            [&received](QCPScale type) { received << type; });
    axis->setScale(QCPScale::log());
    QCOMPARE(axis->scale(), QCPScale::linear());
    QVERIFY(!received.isEmpty());
    QCOMPARE(received.last(), axis->scale());
}

void TestSignalDelivery::colorMapGradientSlotDeletingThePlot()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 10);
    auto* map = plot->add<QCPColorMap>().get();
    auto* scale = new QCPColorScale(plot);
    QVERIFY(plot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(scale)));

    const QPointer<QCustomPlot> alive(plot);
    int scaleGradients = 0;
    int mapGradients = 0;
    map->setGradient(scale->gradient()); // so that joining the scale changes none
    // The deleting slot is the map's first one, and the colour scale is wired after it: the echo
    // on the scale, and every later slot of the map, must be dropped with the plot.
    connect(map, &QCPColorMap::gradientChanged, plot,
            [plot](const QCPColorGradient&) { delete plot; });
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    connect(scale, &QCPColorScale::gradientChanged, plot,
            [&scaleGradients](const QCPColorGradient&) { ++scaleGradients; });
    connect(map, &QCPColorMap::gradientChanged, plot,
            [&mapGradients](const QCPColorGradient&) { ++mapGradients; });

    map->setGradient(QCPColorGradient(QCPColorGradient::gpJet));

    QVERIFY(!alive);
    QCOMPARE(scaleGradients, 0);
    QCOMPARE(mapGradients, 0);
}

void TestSignalDelivery::spanDragSlotDeletingThePlot()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 10);
    auto span = plot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(3, 7));
    span->setValueRange(QCPRange(3, 7));
    plot->replot();

    const QPointer<QCustomPlot> alive(plot);
    int keyMoves = 0;
    int valueMoves = 0;
    // A fill drag emits the two ranges one after the other.
    connect(span, &QCPItemRSpan::keyRangeChanged, plot,
            [&keyMoves, plot](const QCPRange&)
            {
                ++keyMoves;
                delete plot;
            });
    connect(span, &QCPItemRSpan::valueRangeChanged, plot,
            [&valueMoves](const QCPRange&) { ++valueMoves; });

    const QPoint from = pixelOf(*plot, 5, 5);
    sendMouse(plot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(plot, QEvent::MouseMove, from + QPoint(20, 20), Qt::LeftButton);

    QVERIFY(!alive);
    QCOMPARE(keyMoves, 1);
    QCOMPARE(valueMoves, 0);
}

void TestSignalDelivery::selectionRectSlotDeletingThePlot()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    QCPGraph* graph = plot->addGraph();
    graph->setData(QVector<double>{0, 5, 10}, QVector<double>{8, 8, 8});
    graph->setSelectable(QCP::stWhole);
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 10);
    plot->setInteractions(QCP::iSelectPlottables);
    plot->setSelectionRectMode(QCP::srmSelect);
    plot->replot();

    const QPointer<QCustomPlot> alive(plot);
    int plottableSelections = 0;
    connect(graph, &QCPPlottable::selectionChanged, plot,
            [&plottableSelections] { ++plottableSelections; });
    connect(plot->selectionRect(), &QCPSelectionRect::accepted, plot,
            [plot](const QRect&, QMouseEvent*) { delete plot; });

    dragFromTo(plot, pixelOf(*plot, 1, 9), pixelOf(*plot, 9, 7));

    // Guard: the rect's action ran before accepted, and deleting the plot from it is harmless. The
    // accepted delivery moves out of the release handler, so nothing may touch the plot after it.
    QVERIFY(!alive);
    QVERIFY2(plottableSelections > 0, "the rect must reach the plottable before accepted returns");
}

// Deleting the rect while the user drags it must not run a beforeReplot slot from inside the
// destructor: the plot only marks the layer stale and redraws it on the next turn.
// An axis deleted straight, outside the rect's removeAxis, still passes its offset to the next one
// on its side. That signal must wait until the axis is gone: its slot deletes the plot, which
// deletes the rect, which would delete the axis again while its destructor runs.
void TestSignalDelivery::aDirectlyDeletedAxisReportsTheOffsetAfterItIsGone()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    plot->addGraph()->setData(QVector<double>{0, 10}, QVector<double>{0, 10});
    plot->xAxis->setOffset(QCP::PixelLength { 9 });
    // A second axis on the same side is the one that inherits the offset of the first.
    auto* second = plot->axisRect()->addAxis(QCPAxis::atBottom).get();
    second->setOffset(QCP::PixelLength { 2 });

    const QPointer<QCustomPlot> alive(plot);
    int offsets = 0;
    QCP::PixelLength inherited;
    connect(second, &QCPAxis::offsetChanged, plot,
            [&offsets, &inherited, plot](QCP::PixelLength offset)
            {
                ++offsets;
                inherited = offset;
                delete plot;
            });
    delete plot->xAxis.get();

    QVERIFY(!alive);
    QCOMPARE(offsets, 1);
    QCOMPARE(inherited.px, 9.0);
}

namespace
{
//! Counts its own draws, in a counter that outlives it: a destructor that redraws the layer shows
//! up as a draw inside the delete.
class CountingSelectionRect : public QCPSelectionRect
{
public:
    CountingSelectionRect(QCustomPlot* plot, int* draws)
        : QCPSelectionRect(plot)
        , mDraws(draws)
    {
    }

    void draw(QCPPainter* painter) override
    {
        ++*mDraws;
        QCPSelectionRect::draw(painter);
    }

private:
    int* mDraws;
};
} // namespace

void TestSignalDelivery::anActiveSelectionRectDeletedDirectlyRunsNoUserCode()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    plot->addGraph()->setData(QVector<double>{0, 10}, QVector<double>{0, 10});
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 10);
    plot->setSelectionRectMode(QCP::srmSelect);
    int draws = 0;
    auto* const rect = new CountingSelectionRect(plot, &draws);
    plot->setSelectionRect(QCPHandle<QCPSelectionRect>(rect));
    plot->replot();
    draws = 0;

    QVERIFY(rect->isActive() == false);
    sendMouse(plot, QEvent::MouseButtonPress, pixelOf(*plot, 2, 8), Qt::LeftButton);
    sendMouse(plot, QEvent::MouseMove, pixelOf(*plot, 7, 3), Qt::LeftButton);
    QVERIFY(rect->isActive());

    int replots = 0;
    QCPSelectionRect* installed = nullptr;
    connect(plot, &QCustomPlot::beforeReplot, plot,
            [plot, &replots, &installed]
            {
                ++replots;
                if (!installed)
                {
                    installed = new QCPSelectionRect(plot);
                    plot->setSelectionRect(QCPHandle<QCPSelectionRect>(installed));
                }
            });
    const QPointer<QCustomPlot> alive(plot);
    draws = 0; // the press and the move replotted the band already
    // One dirty buffer and a buffered layer must redraw itself through the whole plot, slots and
    // all: exactly what a destructor may not start.
    plot->layer(QStringLiteral("main"))->invalidatePaintBuffer();
    delete rect; // the band of the ongoing drag, straight from the user
    QCOMPARE(draws, 0); // the layer only marked itself dirty: no draw, and nothing of the user's
    QCOMPARE(replots, 0);
    QVERIFY(alive);

    QVERIFY(QTest::qWaitFor([&replots] { return replots > 0; }, 2000));
    QCOMPARE(plot->selectionRect().get(), installed);
    QVERIFY(!installed->isActive());
    delete plot;
}

void TestSignalDelivery::overlayCollapseSlotDeletingThePlot()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    QCPOverlay* overlay = plot->overlay();
    const QPointer<QCustomPlot> alive(plot);
    int laterCollapses = 0;
    connect(overlay, &QCPOverlay::collapsedChanged, plot, [plot](bool) { delete plot; });
    connect(overlay, &QCPOverlay::collapsedChanged, plot,
            [&laterCollapses](bool) { ++laterCollapses; });

    overlay->setCollapsed(true);

    QVERIFY(!alive);
    QCOMPARE(laterCollapses, 0);
}

void TestSignalDelivery::groupMembersSlotDeletingThePlot()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    QCPGraph* member = plot->addGraph();
    member->setData(QVector<double>{0, 10}, QVector<double>{0, 10});
    QCPPlottableGroup* first = plot->addPlottableGroup(QStringLiteral("first"));
    first->addMember(QCPHandle<QCPPlottable>(member));
    QCPPlottableGroup* second = plot->addPlottableGroup(QStringLiteral("second"));

    const QPointer<QCustomPlot> alive(plot);
    int secondChanges = 0;
    // Taking the member away from the first group tells it first, then the new group.
    connect(first, &QCPPlottableGroup::membersChanged, plot, [plot] { delete plot; });
    connect(second, &QCPPlottableGroup::membersChanged, plot,
            [&secondChanges] { ++secondChanges; });

    second->addMember(QCPHandle<QCPPlottable>(member));

    QVERIFY(!alive);
    QCOMPARE(secondChanges, 0);
}

void TestSignalDelivery::overlayMessageSlotDeletingThePlot()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    QCPOverlay* overlay = plot->overlay();
    const QPointer<QCustomPlot> alive(plot);
    int laterMessages = 0;
    connect(overlay, &QCPOverlay::messageChanged, plot,
            [plot](const QString&, QCPOverlay::Level) { delete plot; });
    connect(overlay, &QCPOverlay::messageChanged, plot,
            [&laterMessages](const QString&, QCPOverlay::Level) { ++laterMessages; });

    overlay->showMessage(QStringLiteral("boom"), QCPOverlay::Level::Error);

    QVERIFY(!alive);
    QCOMPARE(laterMessages, 0);
}

void TestSignalDelivery::plottableSelectionSlotDeletingThePlot()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    QCPGraph* graph = plot->addGraph();
    graph->setData(QVector<double>{0, 5, 10}, QVector<double>{0, 5, 10});
    graph->setSelectable(QCP::stWhole);
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 10);

    const QPointer<QCustomPlot> alive(plot);
    int selectionChanges = 0;
    // The first slot deletes the plot: the second slot of the same signal must not run.
    connect(graph, &QCPPlottable::selectionChanged, plot, [plot] { delete plot; });
    connect(graph, &QCPPlottable::selectionChanged, plot,
            [&selectionChanges] { ++selectionChanges; });

    graph->setSelection(QCPDataSelection(QCPDataRange(0, 1)));

    QVERIFY(!alive);
    QCOMPARE(selectionChanges, 0);
}

// setFrame() links the second axis to the first in both directions. When both axes changed
// inside one call, the second axis's own queued signal must not land last with a range the axis no
// longer holds.
void TestSignalDelivery::linkedAxisLastRangeSignalIsItsRange()
{
    QCustomPlot plot;
    plot.axisRect()->setFrame();
    QCPRange lastHeard;
    connect(plot.xAxis2, &QCPAxis::rangeChanged, &plot,
            [&lastHeard](const QCPRange& range, const QCPRange&) { lastHeard = range; });
    {
        const QCPEmissionScope scope;
        plot.xAxis->setRange(1, 2);
        plot.xAxis2->setRange(5, 6);
    }
    QCOMPARE(plot.xAxis->range(), QCPRange(5, 6));
    QCOMPARE(plot.xAxis2->range(), QCPRange(5, 6));
    QCOMPARE(lastHeard, plot.xAxis2->range());
}
