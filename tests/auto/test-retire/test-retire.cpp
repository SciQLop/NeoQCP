#include "test-retire.h"

#include "../misuse-recorder.h"
#include "../retire-helper.h"
#include "retire.h"

#include <datasource/soa-multi-datasource.h>
#include <plottables/plottable-histogram.h>

#include <QEventLoop>
#include <QPointer>
#include <QTimer>

#include <cmath>

namespace
{
//! Records that its destructor ran, whichever moment Qt chooses for it.
class RetirementRecorder : public QObject
{
public:
    ~RetirementRecorder() override { ++destructions; }

    static int destructions;
};

int RetirementRecorder::destructions = 0;

//! Retires another object into the same plot while its own destructor runs.
class RetireOnDestruction : public QObject
{
public:
    RetireOnDestruction(QCustomPlot* plot, std::unique_ptr<QObject> next)
        : mPlot(plot), mNext(std::move(next))
    {
    }

    ~RetireOnDestruction() override
    {
        if (mNext)
            qcp::detail::retire(std::move(mNext), mPlot);
    }

private:
    QCustomPlot* mPlot;
    std::unique_ptr<QObject> mNext;
};

QImage rendered(QCustomPlot& plot)
{
    return plot.toPixmap(400, 300).toImage().convertToFormat(QImage::Format_ARGB32);
}

QColor pixelAt(const QImage& image, const QCPAxis& keyAxis, const QCPAxis& valueAxis, double key,
               double value)
{
    return image.pixelColor(qRound(keyAxis.coordToPixel(key)),
                            qRound(valueAxis.coordToPixel(value)));
}

bool isGreen(const QColor& colour)
{
    return colour.green() > 150 && colour.red() < 100;
}

using Src = QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>;

std::shared_ptr<Src> values(std::vector<double> v)
{
    std::vector<double> keys(v.size());
    for (std::size_t i = 0; i < keys.size(); ++i)
        keys[i] = double(i);
    return std::make_shared<Src>(std::move(keys),
                                 std::vector<std::vector<double>> { std::move(v) });
}
} // namespace

void TestRetire::cleanup()
{
    runDeferredDeletes();
    RetirementRecorder::destructions = 0;
}

void TestRetire::aRetiredObjectLivesUntilTheDeferredDelete()
{
    auto object = std::make_unique<RetirementRecorder>();
    const QPointer<RetirementRecorder> alive(object.get());

    qcp::detail::retire(std::move(object), nullptr);

    QVERIFY(!alive.isNull());
    QCOMPARE(RetirementRecorder::destructions, 0);
    runDeferredDeletes();
    QVERIFY(alive.isNull());
    QCOMPARE(RetirementRecorder::destructions, 1);
}

void TestRetire::aRetiredHandleReadsGoingAway()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    std::unique_ptr<QCPGraph> taken = plot.take(graph);
    QVERIFY(taken != nullptr);

    test_misuse::Scoped misuse;
    qcp::detail::retire(std::move(taken), &plot);

    QVERIFY(graph.state() == qcp::HandleState::GoingAway);
    QVERIFY(graph.read(nullptr, nullptr).live() == nullptr);
    QVERIFY(test_misuse::calls.empty());
}

void TestRetire::aRetiredObjectEmitsNothing()
{
    auto* object = new QObject;
    const QPointer<QObject> alive(object);
    QSignalSpy nameChanges(object, &QObject::objectNameChanged);
    QSignalSpy destroyed(object, &QObject::destroyed);

    qcp::detail::retire(std::unique_ptr<QObject>(object), nullptr);
    object->setObjectName(QStringLiteral("x"));

    QCOMPARE(nameChanges.count(), 0);
    QCOMPARE(destroyed.count(), 0);
    runDeferredDeletes();
    QVERIFY(alive.isNull());
    QCOMPARE(destroyed.count(), 1);
}

void TestRetire::processEventsInsideAnOperationDoesNotFreeWhatItUses()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    const QPointer<QObject> alive(graph.object());
    bool aliveInsideTheOperation = false;

    QEventLoop loop;
    QTimer::singleShot(0, &loop, [&] {
        const QCPEmissionScope scope(&plot);
        std::unique_ptr<QCPGraph> taken = plot.take(graph);
        qcp::detail::retire(std::move(taken), &plot);
        QCoreApplication::processEvents();
        aliveInsideTheOperation = !alive.isNull();
        loop.quit();
    });
    loop.exec();

    QVERIFY(aliveInsideTheOperation);
    runDeferredDeletes();
    QVERIFY(alive.isNull());
}

void TestRetire::plotDestructionDeletesPendingRetiredObjects()
{
    auto* plot = new QCustomPlot;
    const QCPHandle<QCPGraph> graph = plot->addGraph();
    const QPointer<QObject> alive(graph.object());
    QSignalSpy destroyed(alive.data(), &QObject::destroyed);

    qcp::detail::retire(plot->take(graph), plot);
    QVERIFY(!alive.isNull());

    delete plot;

    QVERIFY(alive.isNull());
    QCOMPARE(destroyed.count(), 1);
}

void TestRetire::theRetiredListHoldsOnlyWhatIsStillPending()
{
    QCustomPlot plot;
    for (int i = 0; i < 100; ++i)
    {
        const QCPHandle<QCPGraph> graph = plot.addGraph();
        qcp::detail::retire(plot.take(graph), &plot);
        runDeferredDeletes();
    }

    const QCPHandle<QCPGraph> pending = plot.addGraph();
    qcp::detail::retire(plot.take(pending), &plot);
    // The graph and the legend row it leaves are both pending.
    QCOMPARE(plot.retiredObjectCount(), 2);
}

void TestRetire::aRetiredDestructorMayRetireAnotherObject()
{
    auto* plot = new QCustomPlot;
    auto second = std::make_unique<QObject>();
    const QPointer<QObject> secondAlive(second.get());
    QSignalSpy secondDestroyed(second.get(), &QObject::destroyed);
    auto first = std::make_unique<RetireOnDestruction>(plot, std::move(second));
    const QPointer<QObject> firstAlive(first.get());
    QSignalSpy firstDestroyed(first.get(), &QObject::destroyed);

    qcp::detail::retire(std::move(first), plot);
    delete plot;

    QVERIFY(firstAlive.isNull());
    QVERIFY(secondAlive.isNull());
    QCOMPARE(firstDestroyed.count(), 1);
    QCOMPARE(secondDestroyed.count(), 1);
}

void TestRetire::aGraphRemovedFromASlotIsGoneAtOnce()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    const QCPHandle<QCPGraph> kept = plot.addGraph();
    QVERIFY(plot.legend->hasItemWithPlottable(graph));

    int destroyed = 0;
    connect(graph.object(), &QObject::destroyed, &plot, [&destroyed] { ++destroyed; });
    bool ran = false;
    int graphsInSlot = -1;
    int itemsInSlot = -1;
    bool rowInSlot = true;
    qcp::HandleState stateInSlot = qcp::HandleState::Live;
    int destroyedInSlot = -1;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                plot.removeGraph(graph);
                graphsInSlot = plot.graphCount();
                itemsInSlot = plot.legend->itemCount();
                rowInSlot = plot.legend->hasItemWithPlottable(graph);
                stateInSlot = graph.state();
                destroyedInSlot = destroyed;
            });

    plot.xAxis->setRange(1, 5);

    QVERIFY(ran);
    QCOMPARE(graphsInSlot, 1); // the other one stays
    QCOMPARE(itemsInSlot, 1); // its legend row only
    QVERIFY(!rowInSlot);
    QVERIFY(stateInSlot == qcp::HandleState::GoingAway);
    QCOMPARE(destroyedInSlot, 0);
    QCOMPARE(destroyed, 0);

    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
}

void TestRetire::aSecondRemoveIsQuiet()
{
    test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    int destroyed = 0;
    connect(graph.object(), &QObject::destroyed, &plot, [&destroyed] { ++destroyed; });
    bool ran = false;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                plot.removeGraph(graph);
                plot.removeGraph(graph); // quiet: it is on its way out
                graph.remove(); // and so is this one
            });

    plot.xAxis->setRange(1, 5);

    QVERIFY(ran);
    QVERIFY(test_misuse::calls.empty());
    QCOMPARE(destroyed, 0);
    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
    QVERIFY(test_misuse::calls.empty());
}

void TestRetire::clearGraphsFromASlotFreesLater()
{
    auto* plot = new QCustomPlot;
    const QPointer<QCustomPlot> alive(plot);
    for (int i = 0; i < 3; ++i)
    {
        const QCPHandle<QCPGraph> graph = plot->addGraph();
        // The plot goes with the first graph Qt frees, while the other two are still pending: its
        // destructor frees them, so their slot must not delete a plot that is already going.
        connect(graph.object(), &QObject::destroyed, plot,
                [alive]
                {
                    if (alive && !alive->isBeingDestroyed())
                        delete alive.data();
                });
    }
    bool ran = false;
    connect(plot->xAxis, &QCPAxis::rangeChanged, plot,
            [plot, &ran](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                plot->clearGraphs();
            });

    plot->xAxis->setRange(1, 5);

    QVERIFY(ran);
    QVERIFY(!alive.isNull()); // the graphs are gone from the plot, not freed yet
    QCOMPARE(plot->graphCount(), 0);
    runDeferredDeletes();
    QVERIFY(alive.isNull());
}

void TestRetire::aRemoveFromAnUnscopedBusySlotWaitsForTheEventLoop()
{
    QCustomPlot plot;
    const QCPHandle<QCPHistogram> histogram = plot.add<QCPHistogram>();
    histogram->setBins(4);
    histogram->setDataSource(values({ 0, 1, 2, 3, 4 }));
    {
        QSignalSpy ready(histogram.get(), &QCPHistogram::histogramReady);
        QVERIFY(ready.count() > 0 || ready.wait(5000));
    }
    const QPointer<QCPHistogram> alive(histogram.get());
    connect(&histogram->pipeline(), &QCPHistogram1DPipeline::busyChanged, &plot,
            [histogram](bool) { histogram.remove(); });

    histogram->setBins(8);

    QCOMPARE(plot.plottableCount(), 0); // out of the plot at once
    QVERIFY(!alive.isNull()); // but still alive for the setter
    QVERIFY(histogram.state() == qcp::HandleState::GoingAway);
    runDeferredDeletes();
    QVERIFY(alive.isNull());
}

void TestRetire::aRemoveFromATimerSlotIsSafe()
{
    QCustomPlot plot;
    const QCPHandle<QCPItemText> item = plot.add<QCPItemText>();
    const QPointer<QCPItemText> alive(item.get());
    QSignalSpy destroyed(item.get(), &QObject::destroyed);

    // The timer is posted, and run, from inside the replot it will be removed during: the removal
    // happens mid-cycle, with the paint still to come.
    bool posted = false;
    connect(&plot, &QCustomPlot::beforeReplot, &plot,
            [&posted, item]
            {
                if (posted)
                    return;
                posted = true;
                QTimer::singleShot(0, [item] { item.remove(); });
                QCoreApplication::processEvents();
            });
    plot.replot();
    QVERIFY2(posted, "the replot never reached the slot that posts the timer");

    QCOMPARE(plot.itemCount(), 0);
    QVERIFY(!alive.isNull());
    QCOMPARE(destroyed.count(), 0); // the free waits for the event loop, after the paint

    runDeferredDeletes();
    QVERIFY(alive.isNull());
    QCOMPARE(destroyed.count(), 1);
}

// A row of a second legend is deleted at once while the subject is removed: its destroyed() runs a
// slot, and that slot may delete the plot. The removal must not touch the plot afterwards, and must
// still free its subject.
void TestRetire::aRemoveThatDeletesThePlotAtALegendRowIsSafe()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    auto* const second = new QCPLegend;
    QVERIFY2(ownedPlot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(second),
                                                              Qt::AlignLeft | Qt::AlignBottom),
             "the plot cannot take a second legend");
    QCPGraph* const graph = ownedPlot->addGraph();
    QVERIFY2(graph, "the plot did not take a graph");
    const QCPHandle<QCPLegendItem> added = second->addItem(
        std::unique_ptr<QCPLegendItem>(new QCPPlottableLegendItem(second, graph)));
    QVERIFY2(added, "the second legend took no row");
    QCPPlottableLegendItem* const row = qobject_cast<QCPPlottableLegendItem*>(added.get());
    QVERIFY2(row, "the second legend's row is not a plottable row");
    const QPointer<QCPGraph> alive(graph);

    bool deleted = false;
    QObject::connect(
        row, &QObject::destroyed, ownedPlot.get(),
        [&deleted, &ownedPlot]
        {
            deleted = true;
            ownedPlot.reset(); // the slot deletes the plot
        },
        Qt::DirectConnection);

    ownedPlot->removeGraph(QCPHandle<QCPGraph>(graph));

    QVERIFY2(deleted, "the row was not deleted during the removal");
    QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
    runDeferredDeletes();
    QVERIFY2(alive.isNull(), "the graph outlived its deferred free");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// The same, with legends the walk reaches after the deleting one: it must stop at the plot's death
// instead of reading the next legend, which went with it. Every row's destroyed() tries to delete
// the plot, once, so the test does not depend on the order findChildren lists the legends in.
void TestRetire::aRemoveThatDeletesThePlotAtAFirstLegendRowIsSafe()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCPGraph* const graph = ownedPlot->addGraph();
    QVERIFY2(graph, "the plot did not take a graph");
    const QPointer<QCPGraph> alive(graph);
    QCPPlottableLegendItem* const mainRow
        = ownedPlot->legend->itemWithPlottable(QCPHandle<QCPPlottable>(graph));
    QVERIFY2(mainRow, "the main legend shows no row for the graph");
    QList<QPointer<QCPLegendItem>> rows;
    rows.append(mainRow);
    for (int i = 0; i < 2; ++i)
    {
        auto extra = std::make_unique<QCPLegend>();
        QCPLegend* const legend = extra.get();
        QVERIFY2(ownedPlot->axisRect()->insetLayout()->addElement(
                     std::move(extra), Qt::AlignLeft | Qt::AlignBottom),
                 "the plot cannot take another legend");
        const QCPHandle<QCPLegendItem> added = legend->addItem(
            std::unique_ptr<QCPLegendItem>(new QCPPlottableLegendItem(legend, graph)));
        QVERIFY2(added, "the extra legend took no row");
        rows.append(added.get());
    }

    bool deleted = false;
    for (const QPointer<QCPLegendItem>& row : std::as_const(rows))
        QObject::connect(
            row.data(), &QObject::destroyed, ownedPlot.get(),
            [&deleted, &ownedPlot]
            {
                if (!ownedPlot)
                    return; // a row freed with the plot: the plot is already gone
                deleted = true;
                ownedPlot.reset(); // the slot deletes the plot
            },
            Qt::DirectConnection);

    ownedPlot->removeGraph(QCPHandle<QCPGraph>(graph));

    QVERIFY2(deleted, "no row was deleted during the removal");
    QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
    runDeferredDeletes();
    QVERIFY2(alive.isNull(), "the graph outlived its deferred free");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// The same with an intervals: its label layer is deleted from its own leave path, and the slot on
// the layerable's destroyed() deletes the plot.
void TestRetire::aRemoveThatDeletesThePlotAtAnIntervalsLabelLayerIsSafe()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCPIntervals* const intervals = ownedPlot->add<QCPIntervals>();
    QVERIFY2(intervals, "the plot did not take an intervals");
    QCPLayer* const labelLayer = intervals->labelLayer().get();
    QVERIFY2(labelLayer, "the intervals made no label layer");
    QCPLayerable* label = nullptr;
    for (QCPLayerable* layerable : ownedPlot->findChildren<QCPLayerable*>())
        if (layerable->layer() == labelLayer)
        {
            label = layerable;
            break;
        }
    QVERIFY2(label, "no layerable draws the intervals labels");
    const QPointer<QCPIntervals> alive(intervals);

    bool deleted = false;
    QObject::connect(
        label, &QObject::destroyed, ownedPlot.get(),
        [&deleted, &ownedPlot]
        {
            deleted = true;
            ownedPlot.reset(); // the slot deletes the plot
        },
        Qt::DirectConnection);

    ownedPlot->removePlottable(QCPHandle<QCPPlottable>(intervals));

    QVERIFY2(deleted, "the label layerable was not deleted during the removal");
    QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
    runDeferredDeletes();
    QVERIFY2(alive.isNull(), "the intervals outlived its deferred free");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

void TestRetire::aFillStopsUsingARemovedGraphAtOnce()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 3);
    plot.yAxis->setRange(-0.2, 1.2);
    const QCPHandle<QCPGraph> first = plot.add<QCPGraph>();
    first->setData({ 0.0, 1.0, 2.0, 3.0 }, { 0.8, 0.8, 0.2, 0.2 });
    const QCPHandle<QCPGraph> second = plot.add<QCPGraph>();
    second->setData({ 0.0, 1.0, 2.0, 3.0 }, { 0.0, 0.0, 1.0, 1.0 });
    QCPFillOptions options;
    options.brush = QColor(0, 170, 0);
    QVERIFY(plot.axisRect()->fillBetween(first, second, options));
    plot.replot();
    QVERIFY(isGreen(pixelAt(rendered(plot), *plot.xAxis, *plot.yAxis, 0.5, 0.4)));

    bool ran = false;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                plot.removeGraph(first);
            });
    plot.xAxis->setRange(0.1, 2.9);

    QVERIFY(ran);
    QVERIFY(!isGreen(pixelAt(rendered(plot), *plot.xAxis, *plot.yAxis, 0.5, 0.4)));
}

void TestRetire::aLegendRowLeavesWithItsRemovedSubjectAtOnce()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    QVERIFY(plot.legend->hasItemWithPlottable(graph));
    bool ran = false;
    bool rowGone = false;
    int itemsAfter = -1;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                plot.removeGraph(graph);
                rowGone = !plot.legend->hasItemWithPlottable(graph);
                itemsAfter = plot.legend->itemCount();
            });

    plot.xAxis->setRange(1, 5);

    QVERIFY(ran);
    QVERIFY(rowGone);
    QCOMPARE(itemsAfter, 0);
}

void TestRetire::aZoomIndicatorForgetsARemovedInsetAtOnce()
{
    QCustomPlot plot;
    plot.resize(560, 540);
    QCPAxisRect* const area = plot.axisRect().get();
    area->xAxis()->setRange(-3, 4);
    area->yAxis()->setRange(-4, 3);
    const QCPHandle<QCPAxisRect> inset = area->addInset(QRectF(0.5, 0.03, 0.47, 0.47));
    inset->xAxis()->setRange(-1.5, -0.9);
    inset->yAxis()->setRange(-2.5, -1.9);
    const QCPHandle<QCPItemZoomIndicator> indicator
        = area->zoomIndicator(QCPHandle<QCPAxisRect>(inset.get()));
    QVERIFY(indicator);

    // What the layout code will do in the next task: out of the layout now, freed later.
    std::unique_ptr<QCPLayoutElement> taken
        = area->insetLayout()->take(QCPHandle<QCPLayoutElement>(inset.get()));
    QVERIFY(taken);
    qcp::detail::retire(std::move(taken), &plot);

    indicator->setVisible(false);
    plot.replot();
    const QImage control = rendered(plot);
    indicator->setVisible(true);
    plot.replot();
    const QImage after = rendered(plot);

    QVERIFY2(after == control, "the indicator still draws an inset that left the plot");
}

void TestRetire::aPlotDestroyedWithoutAnEventLoopFreesEverything()
{
    auto* plot = new QCustomPlot;
    const QCPHandle<QCPGraph> removed = plot->addGraph();
    const QCPHandle<QCPGraph> kept = plot->addGraph();
    const QCPHandle<QCPItemText> item = plot->add<QCPItemText>();
    QVERIFY(plot->legend->hasItemWithPlottable(removed));
    QSignalSpy removedDestroyed(removed.object(), &QObject::destroyed);
    QSignalSpy keptDestroyed(kept.object(), &QObject::destroyed);
    QSignalSpy itemDestroyed(item.object(), &QObject::destroyed);

    plot->removeGraph(removed);
    QCOMPARE(removedDestroyed.count(), 0);

    delete plot;

    QCOMPARE(removedDestroyed.count(), 1);
    QCOMPARE(keptDestroyed.count(), 1);
    QCOMPARE(itemDestroyed.count(), 1);
}
