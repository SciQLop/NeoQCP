#include "test-retire.h"

#include "../misuse-recorder.h"
#include "../retire-helper.h"
#include "datasource/graph-resampler.h"
#include "retire.h"
#include "signal-delivery.h"

#include <datasource/soa-datasource.h>
#include <plottables/plottable-histogram.h>

#include <QEventLoop>
#include <QPointer>
#include <QSignalSpy>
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
    return plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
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

using Src = QCPSoADataSource<std::vector<double>, std::vector<double>>;

std::shared_ptr<Src> values(std::vector<double> v)
{
    std::vector<double> keys(v.size());
    for (std::size_t i = 0; i < keys.size(); ++i)
        keys[i] = double(i);
    return std::make_shared<Src>(std::move(keys),
                                 std::vector<std::vector<double>> { std::move(v) });
}

//! Removes another graph from its own draw: a removal inside a draw pass, reported and safe.
class RemovingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCPHandle<QCPGraph> victim;
    QCustomPlot* plot = nullptr;

protected:
    void draw(QCPDrawContext& context) const override
    {
        if (victim)
        {
            const QCPHandle<QCPGraph> doomed = victim;
            victim = QCPHandle<QCPGraph>();
            plot->removeGraph(doomed);
        }
        QCPGraph::draw(context);
    }
};

//! Removes the plot's top layer from its own draw: the layer list is walked by the replot loop.
class LayerRemovingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    QCustomPlot* plot = nullptr;

protected:
    void draw(QCPDrawContext& context) const override
    {
        if (plot)
            if (const QCPHandle<QCPLayer> top = plot->layer(plot->layerCount() - 1))
                plot->removeLayer(top);
        QCPGraph::draw(context);
    }
};

//! Removes the graph that follows it in its layer from its own draw: the layer's children list is
//! walked by the same pass.
class SiblingRemovingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCPHandle<QCPGraph> victim;
    QCustomPlot* plot = nullptr;

protected:
    void draw(QCPDrawContext& context) const override
    {
        if (victim)
        {
            const QCPHandle<QCPGraph> doomed = victim;
            victim = QCPHandle<QCPGraph>();
            plot->removeGraph(doomed);
        }
        QCPGraph::draw(context);
    }
};

//! Counts the draws it takes part in, to see whether a pass reached it at all.
class SiblingRecordingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable int draws = 0;

protected:
    void draw(QCPDrawContext& context) const override
    {
        ++draws;
        QCPGraph::draw(context);
    }
};

//! A layout element that removes a graph from its own layout pass.
class LayoutRemovingElement : public QCPLayoutElement
{
public:
    using QCPLayoutElement::QCPLayoutElement;
    mutable QCPHandle<QCPGraph> victim;
    QCustomPlot* plot = nullptr;

    void updateLayout(UpdatePhase phase) override
    {
        if (victim && phase == upLayout)
        {
            const QCPHandle<QCPGraph> doomed = victim;
            victim = QCPHandle<QCPGraph>();
            plot->removeGraph(doomed);
        }
        QCPLayoutElement::updateLayout(phase);
    }
};
//! Removes a sibling element from its own layout pass: a layout-element removal inside a pass.
class LayoutElementRemovingElement : public QCPLayoutElement
{
public:
    using QCPLayoutElement::QCPLayoutElement;
    mutable QCPHandle<QCPLayoutElement> victim;
    QCPLayout* layout = nullptr;

    void updateLayout(UpdatePhase phase) override
    {
        if (victim && layout && phase == upLayout)
        {
            const QCPHandle<QCPLayoutElement> doomed = victim;
            victim = QCPHandle<QCPLayoutElement>();
            layout->remove(doomed);
        }
        QCPLayoutElement::updateLayout(phase);
    }
};

//! Deletes another axis rect from its own draw: a plain delete of a part inside a draw pass.
class RectDeletingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCPAxisRect* rect = nullptr;

protected:
    void draw(QCPDrawContext& context) const override
    {
        if (rect)
        {
            QCPAxisRect* const doomed = rect;
            rect = nullptr;
            delete doomed;
        }
        QCPGraph::draw(context);
    }
};

//! Asks for the plot to be deleted from its own draw, after removing a graph: the plot frees
//! everything the pass left pending, once.
class PlotDeletingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCPHandle<QCPGraph> victim;
    mutable QCustomPlot* plot = nullptr;
    mutable bool done = false;

protected:
    void draw(QCPDrawContext& context) const override
    {
        if (plot && !done)
        {
            done = true;
            if (victim)
                plot->removeGraph(victim);
            plot->deleteLater();
        }
        QCPGraph::draw(context);
    }
};

//! Removes the layer it is drawn on from its own draw: the layer's own replot reads its plot after.
class OwnLayerRemovingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    QCustomPlot* plot = nullptr;
    bool armed = false;
    mutable int draws = 0;

protected:
    void draw(QCPDrawContext& context) const override
    {
        ++draws;
        if (plot && armed)
            if (const QCPHandle<QCPLayer> own = layer())
                plot->removeLayer(own);
        QCPGraph::draw(context);
    }
};

//! Deletes a later cell from its own layout pass: a plain delete of a grid cell inside a pass.
class CellDeletingElement : public QCPLayoutElement
{
public:
    using QCPLayoutElement::QCPLayoutElement;
    mutable QCPLayoutElement* victim = nullptr;

    void updateLayout(UpdatePhase phase) override
    {
        if (victim && phase == upLayout)
        {
            QCPLayoutElement* const doomed = victim;
            victim = nullptr;
            delete doomed;
        }
        QCPLayoutElement::updateLayout(phase);
    }
};

//! Deletes the plot from its own selectTest: a plain delete of the plot inside a hit-test pass.
class HitDeletingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCustomPlot* plot = nullptr;
    mutable bool done = false;

    double selectTest(const QPointF& pos, bool onlySelectable, QVariant* details) const override
    {
        if (plot && !done)
        {
            done = true;
            QCustomPlot* const doomed = plot;
            plot = nullptr;
            delete doomed;
            return -1; // it is gone: the base answer would read it
        }
        return QCPGraph::selectTest(pos, onlySelectable, details);
    }
};

//! Removes another axis rect from the layout in its own draw: a rect leaves, with what it draws.
class RectRemovingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCPHandle<QCPLayoutElement> victim;
    mutable QCPLayout* layout = nullptr;

protected:
    void draw(QCPDrawContext& context) const override
    {
        if (victim && layout)
        {
            const QCPHandle<QCPLayoutElement> doomed = victim;
            victim = QCPHandle<QCPLayoutElement>();
            layout->remove(doomed);
        }
        QCPGraph::draw(context);
    }
};

//! Removes another graph from its own key range query: a removal from a range query, not a pass.
class RangeRemovingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCPHandle<QCPGraph> victim;
    mutable QCustomPlot* plot = nullptr;

    QCPRange getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const override
    {
        if (victim)
        {
            const QCPHandle<QCPGraph> doomed = victim;
            victim = QCPHandle<QCPGraph>();
            plot->removeGraph(doomed);
        }
        return QCPGraph::getKeyRange(foundRange, inSignDomain);
    }
};

//! Deletes the layer it was handed from its own selectTest: a plain delete of a layer inside a
//! hit-test pass, after a layer above already gave a hit.
class LayerDeletingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCPLayer* layerToDelete = nullptr;

    double selectTest(const QPointF& pos, bool onlySelectable, QVariant* details) const override
    {
        if (layerToDelete)
        {
            QCPLayer* const doomed = layerToDelete;
            layerToDelete = nullptr;
            delete doomed;
        }
        return QCPGraph::selectTest(pos, onlySelectable, details);
    }
};

//! Counts the layout passes it takes part in, to see whether a walk reached it at all.
class CountingElement : public QCPLayoutElement
{
public:
    using QCPLayoutElement::QCPLayoutElement;
    mutable int layouts = 0;

    void updateLayout(UpdatePhase phase) override
    {
        if (phase == upLayout)
            ++layouts;
        QCPLayoutElement::updateLayout(phase);
    }
};

//! Removes a graph from its own key range query, then asks the legend for a row that still stands
//! for it: the legend refuses it, quietly, because its subject is on its way out.
class RowReAddingGraph : public QCPGraph
{
public:
    using QCPGraph::QCPGraph;
    mutable QCPHandle<QCPGraph> victim;
    mutable QCustomPlot* plot = nullptr;
    mutable QCPHandle<QCPLegendItem> added;

    QCPRange getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const override
    {
        if (victim && plot)
        {
            // The identity, kept before the removal: the handle answers nothing once it is retired.
            QCPPlottable* const raw = victim.get();
            const QCPHandle<QCPGraph> doomed = victim;
            victim = QCPHandle<QCPGraph>();
            plot->removeGraph(doomed);
            added = plot->legend->addItem(
                std::make_unique<QCPPlottableLegendItem>(plot->legend.get(), raw));
        }
        return QCPGraph::getKeyRange(foundRange, inSignDomain);
    }
};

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

void TestRetire::aRetiredObjectsQueuedSignalIsNotDelivered()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    const QPointer<QCPGraph> alive(graph.get());
    bool delivered = false;

    {
        const QCPEmissionScope scope;
        qcp::detail::threadEmissions().push(nullptr, graph.object(),
                                            [&delivered] { delivered = true; });
        plot.removeGraph(graph); // retired before the scope closes
    }

    QVERIFY2(!delivered, "the queued emission of a retired sender was delivered");
    QVERIFY2(graph.state() == qcp::HandleState::GoingAway, "the graph did not leave the plot");
    QVERIFY(!alive.isNull()); // still waiting for its deferred free
    runDeferredDeletes();
    QVERIFY(alive.isNull());
}

// A graph retired while its resample job is in flight: the job lands before the deferred delete,
// and must change nothing. Its result is not installed, the pipeline emits nothing (finished,
// busyChanged) and the retired graph asks for no repaint.
void TestRetire::aJobLandingOnARetiredGraphDoesNothing()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    auto graph = plot.add<QCPGraph>();
    graph->pipeline().setScheduler(nullptr); // the job runs now, its result waits for the loop

    const int count = qcp::algo::kResampleThreshold / 2; // three columns: above the threshold
    QVector<double> keys(count), values(count);
    for (int i = 0; i < count; ++i)
    {
        keys[i] = i * 0.0005;
        values[i] = i % 7;
    }
    graph->setData(keys, std::vector<QVector<double>> { values, values, values });
    QVERIFY2(graph->pipeline().isBusy(), "the resample job did not start");
    QVERIFY2(graph->pipeline().result() == nullptr, "the job was installed before it landed");

    const QPointer<QCPGraph> alive(graph.get());
    QSignalSpy finished(&graph->pipeline(), &QCPGraphPipeline::finished);
    QSignalSpy busy(&graph->pipeline(), &QCPGraphPipeline::busyChanged);

    bool removed = false;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (removed)
                    return;
                removed = true;
                plot.removeGraph(graph); // the removal a slot asks for
            });
    plot.xAxis->setRange(0, 10);

    QVERIFY(removed);
    QVERIFY(graph.state() == qcp::HandleState::GoingAway);
    QVERIFY2(!graph->pipeline().isBusy(), "the retired pipeline still reports busy");
    QVERIFY(!alive.isNull()); // the free waits for the event loop
    plot.replot(); // clear whatever the data write queued, so a later request is the job's
    QSignalSpy replotted(&plot, &QCustomPlot::afterReplot);

    QCoreApplication::processEvents(); // the posted result lands on the retired graph

    QCOMPARE(finished.count(), 0);
    QCOMPARE(busy.count(), 0);
    QVERIFY2(graph->pipeline().result() == nullptr, "the retired graph installed a late result");
    QCOMPARE(replotted.count(), 0);

    runDeferredDeletes();
    QVERIFY(alive.isNull());
}

void TestRetire::aFluentSetterOnARetiredGraphIsQuiet()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    graph->setData({ 0.0, 1.0 }, { 1.0, 2.0 });
    const QPen pen = graph->pen();
    const QPointer<QCPGraph> alive(graph.get());
    plot.removeGraph(graph);
    QVERIFY(graph.state() == qcp::HandleState::GoingAway);

    graph.setData({ 0.0, 1.0 }, { 5.0, 6.0 });
    graph.setPen(QPen(Qt::red, 3));

    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
    QVERIFY(!alive.isNull());
    QCOMPARE(alive->dataCount(), 2);
    QCOMPARE(alive->pen(), pen);

    runDeferredDeletes();
    QVERIFY(alive.isNull());
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

void TestRetire::aRemoveOfARetiredLayerIsQuiet()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPLayer> layer = plot.addLayer(QStringLiteral("extra"));
    QVERIFY(layer);
    const int layersBefore = plot.layerCount();
    plot.removeLayer(layer);
    QCOMPARE(plot.layerCount(), layersBefore - 1);
    QVERIFY(layer.state() == qcp::HandleState::GoingAway);

    plot.removeLayer(layer); // quiet: it has left the plot
    layer.remove(); // and so is this one

    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
    runDeferredDeletes();
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

void TestRetire::processEventsInsideAnOperationDoesNotFreeWhatItUses()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    const QPointer<QObject> alive(graph.object());
    bool aliveInsideTheOperation = false;

    QEventLoop loop;
    QTimer::singleShot(0, &loop, [&] {
        const QCPEmissionScope scope;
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

// A press finds a click target; a slot of that press takes the target out of the plot. The click is
// not emitted for something that no longer belongs to the plot.
void TestRetire::aClickOnATargetRemovedOnPressIsNotEmitted()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    graph->setData(QVector<double> { 0.0, 10.0 }, QVector<double> { 0.0, 10.0 });
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.replot();

    int clicks = 0;
    connect(&plot, &QCustomPlot::plottableClick, &plot, [&clicks] { ++clicks; });
    connect(&plot, &QCustomPlot::mousePress, &plot, [&plot, graph] { plot.removeGraph(graph); });

    const QPoint onTheGraph(qRound(plot.xAxis->coordToPixel(5.0)),
                            qRound(plot.yAxis->coordToPixel(5.0)));
    QTest::mousePress(&plot, Qt::LeftButton, Qt::NoModifier, onTheGraph);
    QTest::mouseRelease(&plot, Qt::LeftButton, Qt::NoModifier, onTheGraph);

    QVERIFY2(graph.state() == qcp::HandleState::GoingAway,
             "the press slot did not take the graph out of the plot");
    QCOMPARE(clicks, 0);

    // The positive control: the very same press and release, with nothing in between, does emit one
    // click, so the zero above is the cancellation and not a press that missed the graph.
    QCustomPlot other;
    other.resize(400, 300);
    const QCPHandle<QCPGraph> kept = other.addGraph();
    kept->setData(QVector<double> { 0.0, 10.0 }, QVector<double> { 0.0, 10.0 });
    other.xAxis->setRange(0, 10);
    other.yAxis->setRange(0, 10);
    other.replot();
    int keptClicks = 0;
    connect(&other, &QCustomPlot::plottableClick, &other, [&keptClicks] { ++keptClicks; });
    const QPoint onTheKeptGraph(qRound(other.xAxis->coordToPixel(5.0)),
                                qRound(other.yAxis->coordToPixel(5.0)));
    QTest::mousePress(&other, Qt::LeftButton, Qt::NoModifier, onTheKeptGraph);
    QTest::mouseRelease(&other, Qt::LeftButton, Qt::NoModifier, onTheKeptGraph);
    QCOMPARE(keptClicks, 1);
}

// A retired owner freed by the event loop opens its own operation while its destructor runs: the
// parts it frees are its cascade, not a delete the caller wrote, so nothing is reported even with
// no outer scope.
void TestRetire::aCascadeOfARetiredOwnerIsNotReportedWithoutAnOuterScope()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPAxisRect> area = plot.axisRect();
    QVERIFY(area);
    const QCPHandle<QCPAxisRect> inset = area->addInset(QCP::AxisRatio{0.02, 0.02}, QCP::AxisRatio{0.42000000000000004, 0.42000000000000004});
    QVERIFY(inset);
    QVERIFY(inset->add<QCPGraph>(std::vector<double> { 0.0, 1.0 },
                                 std::vector<double> { 0.0, 1.0 }));
    inset.remove();
    QVERIFY(inset.state() == qcp::HandleState::GoingAway);

    runDeferredDeletes();

    QVERIFY(test_misuse::calls.empty());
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

// A direct-emit slot runs inside the operation that emitted: a plain delete there is reported.
void TestRetire::aPlainDeleteInsideAnOperationIsReported()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    QCPGraph* const graph = plot.addGraph().get();
    const QPointer<QCPGraph> alive(graph);
    connect(plot.theme().get(), &QCPTheme::changed, &plot, [graph] { delete graph; });

    {
        const QCPEmissionScope scope; // an operation holds the plot
        plot.theme()->setBackground(QColor(17, 34, 51));
    }

    QVERIFY(alive.isNull());
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("a part was deleted inside an operation: use remove() or deleteLater()"));
}

// A deferred slot runs when the operation has closed, at queue depth zero: a plain delete is fine.
void TestRetire::aPlainDeleteInADeferredSlotIsFine()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    QCPGraph* const graph = plot.addGraph().get();
    const QPointer<QCPGraph> alive(graph);
    bool ran = false;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&ran, graph](const QCPRange&, const QCPRange&)
            {
                ran = true;
                delete graph;
            });

    {
        const QCPEmissionScope scope;
        plot.xAxis->setRange(0, 10);
        QVERIFY(!ran); // the emission waits for the scope to close
    }

    QVERIFY(ran);
    QVERIFY(alive.isNull());
    QVERIFY(test_misuse::calls.empty());
}

void TestRetire::aPlainDeleteInPlainCodeIsFine()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    QCPGraph* const graph = plot.addGraph().get();
    const QPointer<QCPGraph> alive(graph);

    delete graph;

    QVERIFY(alive.isNull());
    QVERIFY(test_misuse::calls.empty());
}

// A retired owner frees its children with it: their teardown is a cascade, not a delete the caller
// of an operation made, even when the free runs inside another plot's operation.
void TestRetire::aCascadeOfARetiredOwnerIsNotReported()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    QCustomPlot other;
    QCPAxisRect* const area = plot.axisRect().get();
    const QCPHandle<QCPAxisRect> inset = area->addInset(QCP::AxisRatio{0.02, 0.02}, QCP::AxisRatio{0.42000000000000004, 0.42000000000000004});
    QVERIFY(inset);
    inset->add<QCPGraph>(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 });

    inset.remove(); // the rect leaves the layout now, its children are freed with it later
    QVERIFY(inset.state() == qcp::HandleState::GoingAway);

    {
        const QCPEmissionScope scope;
        runDeferredDeletes(); // the rect's destructor runs inside another plot's operation
    }

    QVERIFY(test_misuse::calls.empty());
}

// Removing from a draw override leaves the drawing object's pass: reported for the graph and for
// the legend row that leaves with it, and the deferred free keeps the pass from running into freed
// memory.
void TestRetire::aRemoveInsideADrawOverrideIsReportedAndSafe()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPGraph> victim = plot.addGraph();
    victim->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    const QCPHandle<RemovingGraph> remover = plot.add<RemovingGraph>();
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 0.0 });
    remover->plot = &plot;
    remover->victim = victim;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);

    plot.replot();

    QVERIFY(victim.state() == qcp::HandleState::GoingAway);
    // One report for the removal the caller asked for: the legend row leaves with the graph, and
    // that is the same removal.
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("removed inside a draw, hit test or layout pass"));
    runDeferredDeletes();
}

// A draw override removes the plot's top layer: the replot loop walks mLayers, so the layer must
// still be there for the rest of the frame, and gone when the pass closes.
void TestRetire::aDrawOverrideRemovingTheTopLayerIsSafe()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<LayerRemovingGraph> remover = plot.add<LayerRemovingGraph>();
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    remover->plot = &plot;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);
    const int layersBefore = plot.layerCount();

    plot.replot();

    QCOMPARE(plot.layerCount(), layersBefore - 1);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    runDeferredDeletes();
}

// The same for a layer's children list: the drawing graph removes the graph after it, which the
// pass must still reach this frame.
void TestRetire::aDrawOverrideRemovingALaterSiblingStillDrawsIt()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<SiblingRemovingGraph> remover = plot.add<SiblingRemovingGraph>();
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.9, 0.9 });
    const QCPHandle<QCPGraph> removed = plot.addGraph();
    removed->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.5, 0.5 });
    // After the removed graph in its layer: removing the one before it shifts the list, and the
    // walk would skip this one for the rest of the frame.
    const QCPHandle<SiblingRecordingGraph> witness = plot.add<SiblingRecordingGraph>();
    witness->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.2, 0.2 });
    remover->plot = &plot;
    remover->victim = removed;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);

    plot.replot();

    QVERIFY2(witness->draws > 0, "the pass skipped the sibling behind the removed one");
    QVERIFY(removed.state() == qcp::HandleState::GoingAway);
    QCOMPARE(plot.plottableCount(), 2); // the remover and the witness: the removed one left at the end
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    runDeferredDeletes();
}

// A layout element removes a graph from its own updateLayout: the layout pass is reported, and the
// element's cell list stays intact for the rest of the pass.
void TestRetire::aLayoutHookRemovingAGraphIsReportedAndSafe()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPGraph> victim = plot.addGraph();
    victim->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto element = std::unique_ptr<LayoutRemovingElement>(new LayoutRemovingElement);
    LayoutRemovingElement* const remover = element.get();
    QVERIFY(layout->addElement(std::move(element)));
    remover->plot = &plot;
    remover->victim = victim;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);

    plot.replot();

    QVERIFY(victim.state() == qcp::HandleState::GoingAway);
    QCOMPARE(plot.plottableCount(), 0); // it left when the pass closed, not when it was asked
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("removed inside a draw, hit test or layout pass"));
    runDeferredDeletes();
}

// afterLayout is a documented hook: a removal from its slot is not a removal inside the pass.
void TestRetire::aRemoveFromAnAfterLayoutSlotIsNotReported()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPGraph* const graph = plot.addGraph().get();
    bool removed = false;
    QObject::connect(&plot, &QCustomPlot::afterLayout, &plot,
                     [&]
                     {
                         if (!removed)
                         {
                             removed = true;
                             plot.removeGraph(QCPHandle<QCPGraph>(graph));
                         }
                     });
    plot.replot();
    QVERIFY(removed);
    QVERIFY(test_misuse::calls.empty());
    runDeferredDeletes();
}

// A slot the flush runs sits at depth 0, so an operation it opens itself (a replot it calls) is the
// caller's: a delete from that replot's beforeReplot is reported.
void TestRetire::aDeleteInABeforeReplotSlotOfAReplotInsideAFlushedSlotIsReported()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPGraph* const graph = plot.addGraph().get();
    QObject::connect(&plot, &QCustomPlot::beforeReplot, &plot, [graph] { delete graph; },
                     Qt::SingleShotConnection);
    bool replotted = false;
    QObject::connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
                     [&]
                     {
                         if (replotted)
                             return;
                         replotted = true;
                         plot.replot();
                     });
    {
        const QCPEmissionScope scope;
        plot.xAxis->setRange(0.5, 5.5);
    }
    QVERIFY(replotted);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

// Two plots, two nested scopes: the operation the caller opened around the inner plot counts, even
// though the outer scope names another plot.
void TestRetire::nestedScopesOfTwoPlotsReportTheInnerPlotsGraph()
{
    const test_misuse::Scoped misuse;
    QCustomPlot outer;
    QCustomPlot inner;
    QCPGraph* const graph = inner.addGraph().get();
    QObject::connect(inner.theme().get(), &QCPTheme::changed, &inner, [graph] { delete graph; });
    {
        const QCPEmissionScope outerScope;
        const QCPEmissionScope innerScope;
        inner.theme()->setBackground(QColor(11, 22, 33));
    }
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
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

// A row of a second legend leaves at once while the subject is removed and is freed by the event
// loop: its destroyed() runs a slot, and that slot may delete the plot. The removal must not touch
// the plot afterwards, and must still free its subject.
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

    QVERIFY2(!deleted, "the row is freed with the event loop, not during the removal");
    runDeferredDeletes();
    QVERIFY2(deleted, "the slot did not run for the row the event loop freed");
    QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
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

    QVERIFY2(!deleted, "no row is freed during the removal");
    runDeferredDeletes();
    QVERIFY2(deleted, "no row's slot ran while the plot was still there");
    QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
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

    // Its label layerable is deleted in the plottable's own destructor, a plain delete: the slot
    // runs during the removal, before the plot that may go with it.
    QVERIFY2(deleted, "the label layerable was not deleted during the removal");
    QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
    runDeferredDeletes(); // the plottable left a plot that was already gone: Qt's queue frees it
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
    const QCPHandle<QCPAxisRect> inset = area->addInset(QCP::AxisRatio{0.5, 0.03}, QCP::AxisRatio{0.97, 0.5});
    inset->xAxis()->setRange(-1.5, -0.9);
    inset->yAxis()->setRange(-2.5, -1.9);
    const QCPHandle<QCPItemZoomIndicator> indicator
        = area->zoomIndicator(QCPHandle<QCPAxisRect>(inset.get()));
    QVERIFY(indicator);
    QVERIFY(indicator->inset() == inset);

    bool ran = false;
    bool forgottenInSlot = false;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                inset.remove();
                forgottenInSlot = !indicator->inset();
            });
    plot.xAxis->setRange(-2.9, 3.9);

    QVERIFY(ran);
    QVERIFY2(forgottenInSlot, "the indicator still names an inset that left the plot");
    QVERIFY(!indicator->inset());
}

// A slot that removes an axis: the axis leaves the rect at once, its handle reads GoingAway, and
// the plottable that drew against it follows the axis-removal rule in that same slot. The free
// waits for the event loop.
void TestRetire::anAxisRemovedFromASlotIsGoneAtOnce()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.axisRect().get();
    const QCPHandle<QCPAxis> axis = rect->axis(QCPAxis::atLeft);
    QVERIFY(axis);
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    graph->setValueAxis(axis);
    QVERIFY(graph->valueAxis() == axis);

    int destroyed = 0;
    connect(axis.object(), &QObject::destroyed, &plot, [&destroyed] { ++destroyed; });
    bool ran = false;
    int axesInSlot = -1;
    qcp::HandleState stateInSlot = qcp::HandleState::Live;
    int destroyedInSlot = -1;
    bool plottableLostAxisInSlot = false;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                rect->removeAxis(axis);
                axesInSlot = rect->axisCount(QCPAxis::atLeft);
                stateInSlot = axis.state();
                destroyedInSlot = destroyed;
                plottableLostAxisInSlot = !graph->valueAxis();
            });

    plot.xAxis->setRange(1, 5);

    QVERIFY(ran);
    QCOMPARE(axesInSlot, 0);
    QVERIFY(stateInSlot == qcp::HandleState::GoingAway);
    QCOMPARE(destroyedInSlot, 0);
    QVERIFY(plottableLostAxisInSlot);
    QCOMPARE(destroyed, 0);

    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
}

void TestRetire::aLayerRemovedFromASlotIsGoneAtOnce()
{
    QCustomPlot plot;
    const QCPHandle<QCPLayer> layer = plot.addLayer(QStringLiteral("extra"));
    QVERIFY(layer);
    const int layersBefore = plot.layerCount();

    int destroyed = 0;
    connect(layer.object(), &QObject::destroyed, &plot, [&destroyed] { ++destroyed; });
    bool ran = false;
    int layersInSlot = -1;
    qcp::HandleState stateInSlot = qcp::HandleState::Live;
    int destroyedInSlot = -1;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                plot.removeLayer(layer);
                layersInSlot = plot.layerCount();
                stateInSlot = layer.state();
                destroyedInSlot = destroyed;
            });

    plot.xAxis->setRange(1, 5);

    QVERIFY(ran);
    QCOMPARE(layersInSlot, layersBefore - 1);
    QVERIFY(stateInSlot == qcp::HandleState::GoingAway);
    QCOMPARE(destroyedInSlot, 0);
    QCOMPARE(destroyed, 0);

    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
}

void TestRetire::aLegendRowRemovedFromASlotIsGoneAtOnce()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    const QCPHandle<QCPPlottableLegendItem> row = plot.legend->itemWithPlottable(graph);
    QVERIFY(row);
    QCOMPARE(plot.legend->itemCount(), 1);

    int destroyed = 0;
    connect(row.object(), &QObject::destroyed, &plot, [&destroyed] { ++destroyed; });
    bool ran = false;
    int itemsInSlot = -1;
    qcp::HandleState stateInSlot = qcp::HandleState::Live;
    int destroyedInSlot = -1;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                plot.legend->removeItem(row);
                itemsInSlot = plot.legend->itemCount();
                stateInSlot = row.state();
                destroyedInSlot = destroyed;
            });

    plot.xAxis->setRange(1, 5);

    QVERIFY(ran);
    QCOMPARE(itemsInSlot, 0);
    QVERIFY(stateInSlot == qcp::HandleState::GoingAway);
    QCOMPARE(destroyedInSlot, 0);
    QCOMPARE(destroyed, 0);

    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
}

// Clearing a layout from a slot takes every element out at once and frees them after the call: a
// slot on the first element's destroyed() deletes the plot, and nothing in clear() reads it after.
void TestRetire::aLayoutClearFromASlotFreesAfterTheOperation()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCPAxisRect* const area = ownedPlot->axisRect().get();
    const QCPHandle<QCPAxisRect> first = area->addInset(QCP::AxisRatio{0.02, 0.02}, QCP::AxisRatio{0.42000000000000004, 0.42000000000000004});
    const QCPHandle<QCPAxisRect> second = area->addInset(QCP::AxisRatio{0.55, 0.02}, QCP::AxisRatio{0.9500000000000001, 0.42000000000000004});
    QVERIFY(first && second);
    const int insetsBefore = area->insetLayout()->elementCount();

    bool clearReturned = false;
    bool freedDuringTheClear = false;
    int freed = 0;
    QObject::connect(
        first.object(), &QObject::destroyed, ownedPlot.get(),
        [&clearReturned, &freedDuringTheClear, &freed, &ownedPlot]
        {
            ++freed;
            if (!clearReturned)
            {
                freedDuringTheClear = true;
                return;
            }
            ownedPlot.reset(); // the slot deletes the plot
        },
        Qt::DirectConnection);

    area->insetLayout()->clear();
    clearReturned = true;

    QVERIFY2(!freedDuringTheClear, "an inset was freed inside clear()");
    QCOMPARE(freed, 0);
    QVERIFY(insetsBefore >= 2);
    QCOMPARE(area->insetLayout()->elementCount(), 0);
    QCOMPARE(first.state(), qcp::HandleState::GoingAway);
    QCOMPARE(second.state(), qcp::HandleState::GoingAway);

    runDeferredDeletes();
    QVERIFY2(!first, "the inset handle outlived its free");
    QVERIFY2(!second, "the inset handle outlived its free");
    QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
    QCOMPARE(freed, 1);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A colour scale of one plot, used by a colour map of another: removing it from a slot of the map's
// plot detaches the map in that slot, and nothing reads the scale's owner rect after it is gone.
void TestRetire::aColourScaleOfAnotherPlotRemovedFromASlotIsSafe()
{
    QCustomPlot other;
    auto colorScale = std::unique_ptr<QCPColorScale>(new QCPColorScale(&other));
    QCPColorScale* const scaleRaw = colorScale.get();
    QVERIFY(other.plotLayout()->addElement(0, 1, std::move(colorScale)));
    const QCPHandle<QCPColorScale> scale(scaleRaw);

    QCustomPlot plot;
    const QCPHandle<QCPColorMap> map = plot.add<QCPColorMap>();
    map->setColorScale(scale);
    QVERIFY(map->colorScale() == scale);

    int destroyed = 0;
    connect(scale.object(), &QObject::destroyed, &other, [&destroyed] { ++destroyed; });
    bool ran = false;
    bool detachedInSlot = false;
    qcp::HandleState stateInSlot = qcp::HandleState::Live;
    int destroyedInSlot = -1;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                scale.remove();
                detachedInSlot = !map->colorScale();
                stateInSlot = scale.state();
                destroyedInSlot = destroyed;
            });

    plot.xAxis->setRange(1, 5);

    QVERIFY(ran);
    QVERIFY(detachedInSlot);
    QVERIFY(stateInSlot == qcp::HandleState::GoingAway);
    QCOMPARE(destroyedInSlot, 0);
    QCOMPARE(destroyed, 0);

    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// An alignment group member taken out of its layout from a slot leaves the group in that slot, so
// nothing the group lays out still names it while its free waits for the event loop.
void TestRetire::anAlignmentGroupMemberRemovedFromASlotIsSafe()
{
    QCustomPlot plot;
    plot.resize(500, 500);
    QCPAxisRect* const area = plot.axisRect().get();
    const QCPHandle<QCPAxisRect> first = area->addInset(QCP::AxisRatio{0.02, 0.02}, QCP::AxisRatio{0.42000000000000004, 0.42000000000000004});
    const QCPHandle<QCPAxisRect> second = area->addInset(QCP::AxisRatio{0.55, 0.02}, QCP::AxisRatio{0.9500000000000001, 0.42000000000000004});
    QVERIFY(first && second);
    const QPointer<QCPAlignmentGroup> group
        = QCPAlignmentGroup::create({ first.as<QCPLayoutElement>(), second.as<QCPLayoutElement>() },
                                    QCP::msTop | QCP::msBottom);
    QVERIFY(group);
    QCOMPARE(group->elements().size(), 2);

    int destroyed = 0;
    connect(first.object(), &QObject::destroyed, &plot, [&destroyed] { ++destroyed; });
    bool ran = false;
    int membersInSlot = -1;
    qcp::HandleState stateInSlot = qcp::HandleState::Live;
    int destroyedInSlot = -1;
    connect(plot.xAxis, &QCPAxis::rangeChanged, &plot,
            [&](const QCPRange&, const QCPRange&)
            {
                if (ran)
                    return;
                ran = true;
                first.remove();
                membersInSlot = group ? group->elements().size() : -1;
                stateInSlot = first.state();
                destroyedInSlot = destroyed;
            });

    plot.xAxis->setRange(1, 5);

    QVERIFY(ran);
    QCOMPARE(membersInSlot, 1);
    QVERIFY(stateInSlot == qcp::HandleState::GoingAway);
    QCOMPARE(destroyedInSlot, 0);

    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
}

// A plottable's removal takes its row from every legend, at once; the rows are freed by the event
// loop, and a row's destroyed() slot may remove another legend - one the walk has long finished
// with. The removal must survive it: the walk holds the legends weakly, and none of them is read
// once a slot has taken it. Whatever order the walk takes, no legend it still names is dangling.
void TestRetire::aRemoveThatDeletesAnotherLegendFromARowIsSafe()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCPGraph* const graph = ownedPlot->addGraph();
    QVERIFY2(graph, "the plot did not take a graph");
    const QPointer<QCPLegend> mainLegend(ownedPlot->legend.get());
    QList<QPointer<QCPLegend>> legends;
    for (int i = 0; i < 3; ++i)
    {
        auto legend = std::make_unique<QCPLegend>();
        QCPLegend* const raw = legend.get();
        QVERIFY2(ownedPlot->axisRect()->insetLayout()->addElement(
                     std::move(legend), Qt::AlignLeft | Qt::AlignBottom),
                 "the plot cannot take another legend");
        QVERIFY2(raw->addItem(
                     std::unique_ptr<QCPLegendItem>(new QCPPlottableLegendItem(raw, graph))),
                 "the extra legend took no row");
        legends.append(raw);
    }

    for (const QPointer<QCPLegend>& legend : std::as_const(legends))
    {
        QObject::connect(
            legend->item(0).get(), &QObject::destroyed, ownedPlot.get(),
            [&legends]
            {
                // The walk is over when a row is freed: the slot takes the next legend still in the
                // layout, and its own rows leave for the event loop to free.
                for (const QPointer<QCPLegend>& candidate : legends)
                {
                    if (!candidate || !candidate->layout())
                        continue;
                    QCPHandle<QCPLegend>(candidate.data()).remove();
                    return;
                }
            },
            Qt::DirectConnection);
    }
    const QPointer<QCPGraph> alive(graph);

    ownedPlot->removeGraph(QCPHandle<QCPGraph>(graph));

    // The rows leave the legends during the removal; their free, and the slots it runs, come later.
    for (const QPointer<QCPLegend>& legend : std::as_const(legends))
        QVERIFY2(legend && !legend->hasItemWithPlottable(QCPHandle<QCPGraph>(graph)),
                 "a legend kept the row of the removed graph");
    QVERIFY2(mainLegend && !mainLegend->hasItemWithPlottable(QCPHandle<QCPGraph>(graph)),
             "the main legend kept the row of the removed graph");
    QVERIFY2(ownedPlot, "the plot went with a legend it did not own");

    // Each freed row's slot removes one legend, whose own rows are freed in turn: the cascade takes
    // a few event loop turns, and it never reaches the plot.
    for (int round = 0; round < 6; ++round)
        runDeferredDeletes();
    for (const QPointer<QCPLegend>& legend : std::as_const(legends))
        QVERIFY2(legend.isNull(), "a legend the slot removed outlived its free");
    QVERIFY2(ownedPlot, "the plot went with its deferred deletes");
    QVERIFY2(mainLegend, "the main legend went with the others");
    QVERIFY2(alive.isNull(), "the removed graph outlived its deferred free");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A member's barsGroupChanged slot deletes the plot. The group has left the plot before that slot
// runs, so it is not freed as the plot's child, and its own free waits for the event loop.
void TestRetire::aBarsGroupRemovalWhoseSlotDeletesThePlotIsSafe()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    const QCPHandle<QCPBars> bars = ownedPlot->add<QCPBars>();
    const QCPHandle<QCPBarsGroup> group(new QCPBarsGroup(ownedPlot.get()));
    bars->setBarsGroup(group);
    QVERIFY(bars->barsGroup() == group);

    bool deleted = false;
    int destroyed = 0;
    QObject receiver;
    connect(group.object(), &QObject::destroyed, &receiver, [&destroyed] { ++destroyed; });
    connect(bars.get(), &QCPBars::barsGroupChanged, ownedPlot.get(),
            [&]
            {
                deleted = true;
                ownedPlot.reset();
            },
            Qt::DirectConnection);

    group.remove();

    QVERIFY2(deleted, "the member's slot did not run during the removal");
    QVERIFY2(!ownedPlot, "the slot did not delete the plot");
    QVERIFY2(!bars, "the member outlived the plot that owned it");
    // The slot runs when the removal is over, and the plot it deleted drains what it was asked to
    // free: the group is freed once, by that drain or by the event loop.
    QVERIFY2(destroyed <= 1, "the group was freed twice in one removal");
    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
    QVERIFY(!group);
}

// The group row is selected, so removing it emits the legend's selectionChanged; that slot deletes
// the plot. The group has left the plot before the row goes, so the plot's teardown misses it.
void TestRetire::aPlottableGroupRemovalWhoseSlotDeletesThePlotIsSafe()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    const QCPHandle<QCPGraph> member = ownedPlot->addGraph();
    const QCPHandle<QCPPlottableGroup> group = ownedPlot->addPlottableGroup(QStringLiteral("g"));
    group->addMember(member);
    QCPLegend* const legend = ownedPlot->legend.get();
    legend->setSelectableParts(QCPLegend::spItems);
    QCPPlottableGroupLegendItem* row = nullptr;
    for (int i = 0; i < legend->itemCount() && !row; ++i)
        row = qobject_cast<QCPPlottableGroupLegendItem*>(legend->item(i));
    QVERIFY(row);
    row->setSelected(true);
    QVERIFY(legend->selected());

    bool deleted = false;
    int destroyed = 0;
    QObject receiver;
    connect(group.object(), &QObject::destroyed, &receiver, [&destroyed] { ++destroyed; });
    connect(legend, &QCPLegend::selectionChanged, ownedPlot.get(),
            [&]
            {
                deleted = true;
                ownedPlot.reset();
            },
            Qt::DirectConnection);

    group.remove();

    QVERIFY2(deleted, "the row's slot did not run during the removal");
    QVERIFY2(!ownedPlot, "the slot did not delete the plot");
    QVERIFY2(destroyed <= 1, "the group was freed twice in one removal");
    runDeferredDeletes();
    QCOMPARE(destroyed, 1);
    QVERIFY(!group);
}

// A legend that leaves is no longer the plot's legend: the member names nothing again, at once and
// after its free.
void TestRetire::aRemovedLegendStopsBeingThePlotsLegendAtOnce()
{
    const test_misuse::Scoped recorder;
    QCustomPlot plot;
    const QCPHandle<QCPLegend> legend = plot.legend;
    QVERIFY(legend);

    legend.remove();

    QCOMPARE(plot.legend.state(), qcp::HandleState::Unset);
    QVERIFY(!plot.legend);
    runDeferredDeletes();
    QCOMPARE(plot.legend.state(), qcp::HandleState::Unset);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A layout no plot owns frees what it gives up by the event loop: nothing there to drain it, which
// Qt's own rule covers.
void TestRetire::aPlotlessLayoutRemovalWaitsForTheEventLoop()
{
    QCPLayoutGrid layout;
    auto rect = std::unique_ptr<QCPAxisRect>(new QCPAxisRect(nullptr));
    QCPAxisRect* const raw = rect.get();
    QVERIFY(layout.addElement(std::move(rect)));
    QSignalSpy destroyed(raw, &QObject::destroyed);

    layout.removeAt(0);
    QVERIFY(!layout.elementAt(0));

    QCOMPARE(destroyed.count(), 0);
    runDeferredDeletes();
    QCOMPARE(destroyed.count(), 1);
}

// The same for a group built outside a plot.
void TestRetire::aPlotlessBarsGroupRemovalWaitsForTheEventLoop()
{
    const QCPHandle<QCPBarsGroup> group(new QCPBarsGroup(nullptr));
    QSignalSpy destroyed(group.object(), &QObject::destroyed);

    group.remove();

    QCOMPARE(destroyed.count(), 0);
    runDeferredDeletes();
    QCOMPARE(destroyed.count(), 1);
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

// The takes used to retire after their scope had closed; they now retire inside it, as the rule says.
// A slot the take delivers may therefore delete the plot, whose own drain frees what was retired
// during it: the axis dies once, and never after the plot's last drain.
void TestRetire::anAxisRemovalWhoseSlotDeletesThePlotFreesTheAxisOnce()
{
  auto ownedPlot = std::make_unique<QCustomPlot>();
  QCPAxisRect *const rect = ownedPlot->axisRect();
  QVERIFY(rect->addAxis(QCPAxis::atBottom));
  QVERIFY(rect->addAxis(QCPAxis::atBottom));
  // The rect's first axis on a side hands its offset to the one after it: that write is the signal
  // the slot below hears, and it runs while the axis is already out of the rect.
  const QCPHandle<QCPAxis> removed = rect->axis(QCPAxis::atBottom, 0);
  QVERIFY(removed);
  QCPAxis *const next = rect->axis(QCPAxis::atBottom, 1).get();
  QVERIFY(next);
  removed->setOffset(QCP::PixelLength { 7 }); // the axis after it takes the offset over, which is the signal the slot hears

  int destroyed = 0;
  QObject::connect(removed.object(), &QObject::destroyed, [&destroyed] { ++destroyed; });
  QObject::connect(next, &QCPAxis::offsetChanged, ownedPlot.get(), [&ownedPlot] { ownedPlot.reset(); });

  rect->removeAxis(removed);
  QVERIFY2(!ownedPlot, "the slot never deleted the plot");
  // Freed once: the plot's own teardown takes the axis with the rect, and the retire that follows
  // finds nothing left to queue.
  QCOMPARE(destroyed, 1);
  runDeferredDeletes();
  QCOMPARE(destroyed, 1);
  QVERIFY(!removed);
}

// A layout element removes another from its own updateLayout: the cell walk is a snapshot, so it
// skips what left, and the removal is reported once.
void TestRetire::aLayoutElementRemovedFromALayoutPassIsReportedAndSafe()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto victim = std::unique_ptr<LayoutElementRemovingElement>(new LayoutElementRemovingElement);
    const QCPHandle<QCPLayoutElement> doomed(victim.get());
    QVERIFY(layout->addElement(std::move(victim)));
    auto removing = std::unique_ptr<LayoutElementRemovingElement>(new LayoutElementRemovingElement);
    LayoutElementRemovingElement* const remover = removing.get();
    QVERIFY(layout->addElement(std::move(removing)));
    remover->layout = layout.get();
    remover->victim = doomed;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);

    plot.replot();

    QVERIFY2(doomed.state() == qcp::HandleState::GoingAway,
             "the pass did not remove the element it was asked to");
    // The grid leaves the cell empty until its next simplify(): only the axis rect and the remover
    // are still listed.
    int listed = 0;
    for (const QCPHandle<QCPLayoutElement>& element : layout->elements(false))
        if (element)
            ++listed;
    QCOMPARE(listed, 2);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("removed inside a draw, hit test or layout pass"));
    runDeferredDeletes();
}

// A graph removed from a draw override leaves its legend row at once too: the row goes with the
// graph, not with the deferred free.
void TestRetire::aLegendRowLeavesWithAGraphRemovedInADrawAtOnce()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPGraph> victim = plot.addGraph();
    victim->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    const QCPHandle<RemovingGraph> remover = plot.add<RemovingGraph>();
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 0.0 });
    remover->plot = &plot;
    remover->victim = victim;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);
    const int rowsBefore = plot.legend->itemCount();

    plot.replot();

    QCOMPARE(plot.legend->itemCount(), rowsBefore - 1);
    QVERIFY(victim.state() == qcp::HandleState::GoingAway);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    runDeferredDeletes();
}

// An axis rect plainly deleted from a draw override is reported once and leaves every list at once:
// the pass walks snapshots, so it does not read the freed rect afterwards.
void TestRetire::aRectDeletedInsideADrawPassIsSafe()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    auto extra = std::unique_ptr<QCPAxisRect>(new QCPAxisRect(&plot));
    QCPAxisRect* const rect = extra.get();
    QVERIFY(plot.plotLayout()->addElement(std::move(extra)));
    const QCPHandle<RemovingGraph> remover = plot.add<RemovingGraph>();
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 0.0 });
    remover->plot = &plot;
    auto deleting = std::unique_ptr<RectDeletingGraph>(new RectDeletingGraph);
    RectDeletingGraph* const deleter = deleting.get();
    QVERIFY(plot.add(std::move(deleting)));
    deleter->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.5, 0.5 });
    deleter->rect = rect;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);
    const QPointer<QCPAxisRect> alive(rect);

    plot.replot();

    QVERIFY2(alive.isNull(), "the rect outlived the draw that deleted it");
    QCOMPARE(plot.axisRectCount(), 1);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("a part was deleted inside an operation: use remove() or deleteLater()"));
    runDeferredDeletes();
}

// The plot asked to go from its own draw: the removal it made in the pass left at once, and the
// plot's teardown frees everything still pending, once.
void TestRetire::aPlotDeletedAfterAPassRemovalFreesEverythingOnce()
{
    const test_misuse::Scoped misuse;
    auto* const plot = new QCustomPlot;
    const QPointer<QCustomPlot> alive(plot);
    plot->resize(400, 300);
    const QCPHandle<QCPGraph> victim = plot->addGraph();
    victim->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    const QCPHandle<PlotDeletingGraph> remover = plot->add<PlotDeletingGraph>();
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 0.0 });
    remover->plot = plot;
    remover->victim = victim;
    int victimFreed = 0;
    QObject::connect(victim.object(), &QObject::destroyed, [&victimFreed] { ++victimFreed; });
    plot->xAxis->setRange(0, 1);
    plot->yAxis->setRange(0, 1);

    plot->replot();

    QVERIFY(alive); // the pass did not free the plot: the delete is deferred
    QCOMPARE(plot->plottableCount(), 1); // the victim left at once
    QCOMPARE(test_misuse::calls.size(), std::size_t(1)); // the removal, not the deferred delete
    runDeferredDeletes();
    QVERIFY2(alive.isNull(), "the plot outlived its deferred delete");
    QCOMPARE(victimFreed, 1);
}

// A buffered layer whose own draw removes it: the layer's replot reads its plot afterwards through
// a guarded pointer, instead of dereferencing the null takeLayer() left behind.
void TestRetire::aLayerReplottedAfterItsOwnDrawRemovedItIsSafe()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<OwnLayerRemovingGraph> remover = plot.add<OwnLayerRemovingGraph>();
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    remover->plot = &plot;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);
    const QCPHandle<QCPLayer> drawn = remover->layer();
    QVERIFY(drawn);
    drawn->setMode(QCPLayer::lmBuffered);
    plot.replot(); // a full frame first: the layer's buffer is valid, and nothing is armed
    QVERIFY(drawn);

    remover->armed = true;
    // A recording that still holds replays its draw list: new data makes the layer record again,
    // which runs the override that removes it.
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 0.0 });
    drawn->replot(); // the buffered branch: it draws the layer, whose draw removes it

    QVERIFY2(remover->draws > 1, "the layer did not draw the graph a second time");
    QVERIFY2(drawn.state() == qcp::HandleState::GoingAway, "the layer did not leave the plot");
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    runDeferredDeletes();
}

// A plain delete of a later cell from a layout pass: the walk must not read the freed cell, and the
// delete is reported once. Runs under ASan too: nothing freed is read.
void TestRetire::aPlainlyDeletedCellInALayoutPassIsSkippedAndReported()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto deleterCell = std::unique_ptr<CellDeletingElement>(new CellDeletingElement);
    CellDeletingElement* const deleter = deleterCell.get();
    QVERIFY(layout->addElement(std::move(deleterCell)));
    auto victimCell = std::unique_ptr<QCPLayoutElement>(new QCPLayoutElement);
    QCPLayoutElement* const victim = victimCell.get();
    QVERIFY(layout->addElement(std::move(victimCell)));
    // A third cell behind the deleted one: the walk must still reach it.
    auto lastCell = std::unique_ptr<CountingElement>(new CountingElement);
    CountingElement* const last = lastCell.get();
    QVERIFY(layout->addElement(std::move(lastCell)));
    const QPointer<QCPLayoutElement> alive(victim);
    deleter->victim = victim;

    plot.replot();

    QVERIFY2(alive.isNull(), "a plain delete frees at once");
    QVERIFY2(last->layouts > 0, "the walk did not reach the cell behind the deleted one");
    int live = 0;
    for (const QCPHandle<QCPLayoutElement>& element : layout->elements(false))
        if (element)
            ++live;
    QCOMPARE(live, 3); // the plot's own axis rect, the deleter and the cell behind the deleted one
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("a part was deleted inside an operation: use remove() or deleteLater()"));
}

// A plot deleted from inside a hit-test pass: out of contract (the pass frames return into what the
// plot freed), and said once by ~QCustomPlot. This shape is ASan clean: hitsAt asks its guarded
// pointer after every selectTest and returns before it reads anything else, and the snapshot of the
// layer list keeps its own buffer alive.
void TestRetire::aPlotDeletedInsideAHitTestPassIsReported()
{
    const test_misuse::Scoped misuse;
    // The plot is the graph's to delete, so nothing here owns it as well.
    QCustomPlot* const plot = new QCustomPlot;
    plot->resize(400, 300);
    const QCPHandle<HitDeletingGraph> graph = plot->add<HitDeletingGraph>();
    QVERIFY(graph);
    graph->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    graph->plot = plot;
    plot->xAxis->setRange(0, 1);
    plot->yAxis->setRange(0, 1);
    const QPointer<QCustomPlot> alive(plot);

    const QList<QCPHit> hits = plot->hitsAt(QPointF(200, 150), QCPHitAction::Press);

    QVERIFY2(alive.isNull(), "the selectTest did not delete the plot");
    QVERIFY2(hits.isEmpty(), "the walk answered after the plot went");
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("QCustomPlot deleted inside a draw, hit test or layout pass: use "
                         "deleteLater()"));
}

// One removal inside a pass reports once, whatever its leave path removes on the way: the rect's
// two graphs and its item go with it, and that is the same removal.
void TestRetire::aRectRemovalInsideAPassReportsOnce()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto rectCell = std::unique_ptr<QCPAxisRect>(new QCPAxisRect(&plot));
    QCPAxisRect* const rect = rectCell.get();
    QVERIFY(layout->addElement(std::move(rectCell)));
    const QCPHandle<QCPGraph> first
        = plot.addGraph(rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft));
    const QCPHandle<QCPGraph> second
        = plot.addGraph(rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft));
    QVERIFY(first);
    QVERIFY(second);
    first->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    second->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 0.0 });
    const qcp::HandleFor<QCPItem> item = plot.add<QCPItemText>();
    QVERIFY(item);
    // Both ways an item names a rect: what it clips to, and where it is placed.
    item->setClipAxisRect(QCPHandle<QCPAxisRect>(rect));
    static_cast<QCPItemText*>(item.get())
        ->position->setAxisRect(QCPHandle<QCPAxisRect>(rect));
    QCOMPARE(rect->plottables().size(), 2);
    QVERIFY2(item->clipAxisRect().object() == rect, "the item is not bound to the rect");

    const QCPHandle<RectRemovingGraph> remover = plot.add<RectRemovingGraph>();
    QVERIFY(remover);
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.5, 0.5 });
    remover->layout = layout.get();
    remover->victim = QCPHandle<QCPLayoutElement>(rect);
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);

    plot.replot();

    QVERIFY2(QCPHandle<QCPAxisRect>(rect).state() == qcp::HandleState::GoingAway,
             "the rect did not leave");
    QCOMPARE(plot.plottableCount(), 1); // the remover only
    QCOMPARE(plot.itemCount(), 0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("removed inside a draw, hit test or layout pass"));
    runDeferredDeletes();
}

// A range query is not a draw, hit test or layout virtual: a removal from one is treated the same
// on screen and in an export, which used to open a pass around its fit.
void TestRetire::aRangeQueryRemovingAGraphIsTreatedTheSameOnScreenAndInAnExport()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPGraph> victim = plot.addGraph();
    victim->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    const QCPHandle<RangeRemovingGraph> remover = plot.add<RangeRemovingGraph>();
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 0.0 });
    remover->plot = &plot;
    // No explicit range: the replot fits the axes, and the fit asks every graph for its key range.

    remover->victim = victim;
    plot.replot();
    QVERIFY2(victim.state() == qcp::HandleState::GoingAway, "the range query removed no graph");
    QVERIFY2(test_misuse::calls.empty(), "the screen fit reported a removal from a range query");

    const QCPHandle<QCPGraph> other = plot.addGraph();
    other->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.2, 0.8 });
    remover->victim = other;
    const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QVERIFY(!image.isNull());
    QVERIFY2(other.state() == qcp::HandleState::GoingAway, "the export fit removed no graph");
    QVERIFY2(test_misuse::calls.empty(), "the export fit reported a removal from a range query");
    runDeferredDeletes();
}

// A hit whose layer was plainly deleted by a later selectTest: the filter asks the live layer list
// before it reads the layer that hit came from, so what is left of the layer is never touched.
void TestRetire::aHitFromAPlainlyDeletedLayerIsDropped()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPLayer> doomed = plot.addLayer(QStringLiteral("doomed"));
    QVERIFY(doomed);
    const QCPHandle<QCPGraph> top = plot.addGraph();
    top->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.5, 0.5 });
    top->setLayer(doomed);
    const QCPHandle<LayerDeletingGraph> lower = plot.add<LayerDeletingGraph>();
    lower->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.5, 0.5 });
    QVERIFY(lower->layer() != doomed);
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);
    lower->layerToDelete = doomed.get();
    const QPointer<QCPLayer> alive(doomed.get());
    plot.replot(); // the axis rect has its frame only after a layout

    const QList<QCPHit> hits = plot.hitsAt(QPointF(200, 150), QCPHitAction::Press);

    QVERIFY2(alive.isNull(), "the selectTest did not delete the layer");
    bool lowerHit = false;
    for (const QCPHit& hit : hits)
    {
        QVERIFY2(hit.layerable != top.get(), "a hit from the deleted layer survived");
        if (hit.layerable == lower.get())
            lowerHit = true;
    }
    QVERIFY2(lowerHit, "the walk dropped the layer below the deleted one as well");
    runDeferredDeletes();
}

// A plain delete of an axis rect that draws a graph and holds an item, from a draw override: the
// rect's delete is reported once, and what it frees on the way is that one delete.
void TestRetire::aRectWithDrawablesDeletedInsideADrawPassIsReportedOnce()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto rectCell = std::unique_ptr<QCPAxisRect>(new QCPAxisRect(&plot));
    QCPAxisRect* const rect = rectCell.get();
    QVERIFY(layout->addElement(std::move(rectCell)));
    const QCPHandle<QCPGraph> drawn
        = plot.addGraph(rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft));
    QVERIFY(drawn);
    drawn->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    const qcp::HandleFor<QCPItem> item = plot.add<QCPItemText>();
    QVERIFY(item);
    item->setClipAxisRect(QCPHandle<QCPAxisRect>(rect));
    static_cast<QCPItemText*>(item.get())
        ->position->setAxisRect(QCPHandle<QCPAxisRect>(rect));
    QCOMPARE(rect->plottables().size(), 1);

    auto deleting = std::unique_ptr<RectDeletingGraph>(new RectDeletingGraph);
    RectDeletingGraph* const deleter = deleting.get();
    QVERIFY(plot.add(std::move(deleting)));
    deleter->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.5, 0.5 });
    deleter->rect = rect;
    plot.xAxis->setRange(0, 1);
    plot.yAxis->setRange(0, 1);
    const QPointer<QCPAxisRect> alive(rect);

    plot.replot();

    QVERIFY2(alive.isNull(), "the rect outlived the draw that deleted it");
    QCOMPARE(plot.plottableCount(), 1); // the deleter only
    QCOMPARE(plot.itemCount(), 0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(test_misuse::calls.front().what,
             std::string("a part was deleted inside an operation: use remove() or deleteLater()"));
    runDeferredDeletes();
}

// A legend asked for a row that still stands for a graph removed a moment earlier refuses it, and
// quietly: the row would outlive its subject.
void TestRetire::aRowForARemovedGraphIsRefusedQuietly()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPGraph> victim = plot.addGraph();
    victim->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0, 1.0 });
    const QCPHandle<RowReAddingGraph> remover = plot.add<RowReAddingGraph>();
    QVERIFY(remover);
    remover->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 0.0 });
    remover->plot = &plot;
    remover->victim = victim;
    const int rowsBefore = plot.legend->itemCount();
    QCOMPARE(rowsBefore, 2);

    plot.replot();

    QVERIFY2(victim.state() == qcp::HandleState::GoingAway, "the range query removed no graph");
    QVERIFY2(!remover->added, "the legend took a row for a graph on its way out");
    QCOMPARE(plot.legend->itemCount(), rowsBefore - 1); // the victim's row left, none came back
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
    runDeferredDeletes();
}

// The plot announces a removal the way a Qt model does: the object has left every list when the
// signal runs, and it is still there to read until the event loop frees it.
void TestRetire::removingAGraphSignalsPlottableRemovedOnce()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    QVERIFY(graph);
    QCPGraph* const raw = graph.get();
    const QPointer<QCPGraph> alive(raw);
    int calls = 0;
    int graphsWhenSignalled = -1;
    QCPPlottable* announced = nullptr;
    connect(&plot, &QCustomPlot::plottableRemoved, &plot,
            [&](QCPPlottable* plottable)
            {
                ++calls;
                announced = plottable;
                graphsWhenSignalled = plot.graphCount();
            });

    plot.removeGraph(graph);

    QCOMPARE(calls, 1);
    QVERIFY2(announced == raw, "the signal named another object");
    QCOMPARE(graphsWhenSignalled, 0);
    QVERIFY2(graph.state() == qcp::HandleState::GoingAway, "the graph is not reported as gone");
    QVERIFY2(!alive.isNull(), "the graph was freed inside its own removal");
    QVERIFY2(test_misuse::calls.empty(), "the removal was reported as misuse");
    runDeferredDeletes();
    QVERIFY2(alive.isNull(), "the graph outlived the event loop");
}

// A take is a removal too: the object leaves the plot, so the plot says so, and the caller keeps it.
void TestRetire::takingAnItemSignalsItemRemoved()
{
    QCustomPlot plot;
    const qcp::HandleFor<QCPItem> item = plot.add<QCPItemText>();
    QVERIFY(item);
    QCPItem* const raw = item.get();
    QSignalSpy removed(&plot, &QCustomPlot::itemRemoved);

    const std::unique_ptr<QCPItem> taken = plot.take(item);

    QVERIFY2(taken.get() == raw, "the caller was handed nothing");
    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPItem*>(), raw);
    QCOMPARE(plot.itemCount(), 0);
}

// The rect owns an axis, so the rect is the container that announces it: as with a plottable, the
// slot runs once the axis has left the rect's lists, and while it can still be read.
void TestRetire::removingAnAxisSignalsAxisRemoved()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.axisRect().get();
    QVERIFY(rect);
    const QCPHandle<QCPAxis> axis = rect->addAxis(QCPAxis::atTop);
    QVERIFY(axis);
    QCPAxis* const raw = axis.get();
    const QPointer<QCPAxis> alive(raw);
    QSignalSpy removed(rect, &QCPAxisRect::axisRemoved);
    int calls = 0;
    bool listedWhenSignalled = true;
    QCPAxis* announced = nullptr;
    connect(rect, &QCPAxisRect::axisRemoved, rect,
            [&](QCPAxis* gone)
            {
                ++calls;
                announced = gone;
                listedWhenSignalled = rect->axes().contains(gone);
            });

    rect->removeAxis(axis);

    QCOMPARE(calls, 1);
    QVERIFY2(announced == raw, "the signal named another axis");
    QVERIFY2(!listedWhenSignalled, "the axis was still in the rect's list when the slot ran");
    QVERIFY2(axis.state() == qcp::HandleState::GoingAway, "the axis is not reported as gone");
    QVERIFY2(!alive.isNull(), "the axis was freed inside its own removal");
    runDeferredDeletes();
    QVERIFY2(alive.isNull(), "the axis outlived the event loop");
}

// A layout announces what leaves it, once, from itself.
void TestRetire::aLayoutRemoveSignalsElementRemoved()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto cell = std::unique_ptr<QCPLayoutElement>(new QCPLayoutElement);
    QCPLayoutElement* const raw = cell.get();
    QVERIFY(layout->addElement(std::move(cell)));
    QSignalSpy removed(layout.get(), &QCPLayout::elementRemoved);

    layout->remove(QCPHandle<QCPLayoutElement>(raw));
    QVERIFY(!raw->layout());

    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPLayoutElement*>(), raw);
    // The axis rect and the cell the removal emptied, which the next simplify() drops.
    QCOMPARE(layout->elementCount(), 2);
    QVERIFY2(test_misuse::calls.empty(), "the removal was reported as misuse");
    runDeferredDeletes();
}

// One announcement per removed object, however many a single call takes.
void TestRetire::clearGraphsSignalsEachGraph()
{
    QCustomPlot plot;
    for (int i = 0; i < 3; ++i)
        QVERIFY(plot.addGraph());
    QSignalSpy removed(&plot, &QCustomPlot::plottableRemoved);

    plot.clearGraphs();

    QCOMPARE(removed.count(), 3);
    QCOMPARE(plot.graphCount(), 0);
    runDeferredDeletes();
}

// A dying plot is quiet: nothing can act on it any more, and its parts go with it.
void TestRetire::noRemovedSignalWhileThePlotDies()
{
    auto plot = std::unique_ptr<QCustomPlot>(new QCustomPlot);
    QVERIFY(plot->addGraph());
    QVERIFY(plot->add<QCPItemText>());
    QVERIFY(plot->axisRect()->addAxis(QCPAxis::atTop));
    QSignalSpy plottables(plot.get(), &QCustomPlot::plottableRemoved);
    QSignalSpy items(plot.get(), &QCustomPlot::itemRemoved);
    QSignalSpy axes(plot->axisRect().get(), &QCPAxisRect::axisRemoved);
    QSignalSpy elements(plot->plotLayout().get(), &QCPLayout::elementRemoved);

    plot.reset();

    QCOMPARE(plottables.count(), 0);
    QCOMPARE(items.count(), 0);
    QCOMPARE(axes.count(), 0);
    QCOMPARE(elements.count(), 0);
}

// A container removed in the same operation drops the announcements for its own children: the
// parent announces the sub-layout once, and the cells inside it go quietly.
void TestRetire::removingASubLayoutSignalsOnceFromItsParent()
{
    QCustomPlot plot;
    const QCPHandle<QCPLayoutGrid> parent = plot.plotLayout();
    QVERIFY(parent);
    auto inner = std::unique_ptr<QCPLayoutGrid>(new QCPLayoutGrid);
    QCPLayoutGrid* const sub = inner.get();
    QVERIFY(parent->addElement(std::move(inner)));
    QVERIFY(sub->addElement(std::unique_ptr<QCPLayoutElement>(new QCPLayoutElement)));
    QVERIFY(sub->addElement(std::unique_ptr<QCPLayoutElement>(new QCPLayoutElement)));
    QSignalSpy removed(parent.get(), &QCPLayout::elementRemoved);
    QSignalSpy fromTheSub(sub, &QCPLayout::elementRemoved);

    parent->remove(QCPHandle<QCPLayoutElement>(sub));
    QVERIFY(!sub->layout());

    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPLayoutElement*>(),
             static_cast<QCPLayoutElement*>(sub));
    QCOMPARE(fromTheSub.count(), 0);
    runDeferredDeletes(); // the sub-layout frees its cells on the way out, and stays quiet
    QCOMPARE(removed.count(), 1);
    QCOMPARE(fromTheSub.count(), 0);
}

// A rect removed with its content is not the plot dying: every graph and item it held is announced,
// one each, as the rect takes them with it.
void TestRetire::removingAnAxisRectSignalsItsPlottables()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto rectCell = std::unique_ptr<QCPAxisRect>(new QCPAxisRect(&plot));
    QCPAxisRect* const rect = rectCell.get();
    QVERIFY(layout->addElement(std::move(rectCell)));
    const QCPHandle<QCPGraph> first
        = plot.addGraph(rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft));
    const QCPHandle<QCPGraph> second
        = plot.addGraph(rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft));
    QVERIFY(first);
    QVERIFY(second);
    const qcp::HandleFor<QCPItem> item = plot.add<QCPItemText>();
    QVERIFY(item);
    item->setClipAxisRect(QCPHandle<QCPAxisRect>(rect));
    static_cast<QCPItemText*>(item.get())
        ->position->setAxisRect(QCPHandle<QCPAxisRect>(rect));
    QCOMPARE(rect->plottables().size(), 2);
    QSignalSpy plottables(&plot, &QCustomPlot::plottableRemoved);
    QSignalSpy items(&plot, &QCustomPlot::itemRemoved);

    layout->remove(QCPHandle<QCPLayoutElement>(rect));
    QVERIFY(!rect->layout());

    QCOMPARE(plottables.count(), 2); // the rect took them with it as it left
    QCOMPARE(items.count(), 1);
    QCOMPARE(plot.plottableCount(), 0);
    QCOMPARE(plot.itemCount(), 0);
    runDeferredDeletes();
    QCOMPARE(plottables.count(), 2);
    QCOMPARE(items.count(), 1);
    QVERIFY2(test_misuse::calls.empty(), "the cascade was reported as misuse");
}

// A nested rect is content of the rect it sits in, and it is announced as that rect takes it with
// it, like its graphs: the inset layout belongs to the rect, it is not a layout element removed from
// a layout, so a rect going away announces what it takes (ruling 3 of 5b) and ruling 2, which is
// about a container removed from a layout, does not apply to it.
void TestRetire::removingAnAxisRectSignalsItsInsets()
{
    QCustomPlot plot;
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto rectCell = std::unique_ptr<QCPAxisRect>(new QCPAxisRect(&plot));
    QCPAxisRect* const rect = rectCell.get();
    QVERIFY(layout->addElement(std::move(rectCell)));
    QCPLayoutInset* const insetsLayout = rect->insetLayout();
    auto insetCell = std::unique_ptr<QCPAxisRect>(new QCPAxisRect(&plot));
    QCPAxisRect* const inset = insetCell.get();
    QVERIFY(insetsLayout->addElement(std::move(insetCell), QRectF(0.1, 0.1, 0.4, 0.4)));
    QSignalSpy insets(insetsLayout, &QCPLayout::elementRemoved);

    layout->remove(QCPHandle<QCPLayoutElement>(rect));
    QVERIFY(!rect->layout());

    QCOMPARE(insets.count(), 1);
    QCOMPARE(insets.front().at(0).value<QCPLayoutElement*>(),
             static_cast<QCPLayoutElement*>(inset));
    runDeferredDeletes();
    QCOMPARE(insets.count(), 1);
}

// A take is a removal of a plottable too, exactly as for an item: the plot announces it once and
// hands it over.
void TestRetire::takingAPlottableSignalsPlottableRemoved()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    QVERIFY(graph);
    QCPGraph* const raw = graph.get();
    QSignalSpy removed(&plot, &QCustomPlot::plottableRemoved);

    const std::unique_ptr<QCPGraph> taken = plot.take(graph);

    QVERIFY2(taken.get() == raw, "the caller was handed nothing");
    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPPlottable*>(),
             static_cast<QCPPlottable*>(raw));
    QCOMPARE(plot.graphCount(), 0);
}

// takeAt() and take() are removals from a layout: each announces the element once, from the layout,
// and the caller keeps what it was handed.
void TestRetire::aLayoutTakeAnnouncesTheElement()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    auto first = std::unique_ptr<QCPLayoutElement>(new QCPLayoutElement);
    auto second = std::unique_ptr<QCPLayoutElement>(new QCPLayoutElement);
    QCPLayoutElement* const firstRaw = first.get();
    QCPLayoutElement* const secondRaw = second.get();
    QVERIFY(layout->addElement(std::move(first)));
    QVERIFY(layout->addElement(std::move(second)));
    QSignalSpy removed(layout.get(), &QCPLayout::elementRemoved);

    const std::unique_ptr<QCPLayoutElement> takenAt = layout->takeAt(1);
    QVERIFY2(takenAt.get() == firstRaw, "takeAt handed the wrong cell back");
    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPLayoutElement*>(), firstRaw);

    const std::unique_ptr<QCPLayoutElement> taken
        = layout->take(QCPHandle<QCPLayoutElement>(secondRaw));
    QVERIFY2(taken.get() == secondRaw, "take handed the wrong element back");
    QCOMPARE(removed.count(), 2);
    QCOMPARE(removed.at(1).at(0).value<QCPLayoutElement*>(), secondRaw);
    QVERIFY2(test_misuse::calls.empty(), "a take was reported as misuse");
    runDeferredDeletes();
}

// A legend is a layout, so it announces the rows it frees itself: one per row, the legend as sender.
void TestRetire::aLegendAnnouncesEachRowItRemoves()
{
    QCustomPlot plot;
    QVERIFY(plot.addGraph());
    QVERIFY(plot.addGraph());
    QCPLegend* const legend = plot.legend.get();
    QVERIFY(legend);
    QCOMPARE(legend->itemCount(), 2);
    QCPLegendItem* const first = legend->item(0).get();
    QVERIFY(first);
    QSignalSpy removed(legend, &QCPLayout::elementRemoved);

    legend->removeItem(0);

    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPLayoutElement*>(),
             static_cast<QCPLayoutElement*>(first));

    legend->clearItems();

    QCOMPARE(removed.count(), 2);
    QCOMPARE(legend->itemCount(), 0);
    runDeferredDeletes();
    QCOMPARE(removed.count(), 2);
}

// A rewrap and a move between layouts are not removals: setFillOrder(rearrange) takes its own cells
// out and puts them back, and a cell the grid takes over changes owner where it stands, so only a
// take announces.
void TestRetire::aRewrapAndAMoveBetweenLayoutsStayQuiet()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    QVERIFY(layout);
    for (int i = 0; i < 3; ++i)
        QVERIFY(layout->addElement(std::unique_ptr<QCPLayoutElement>(new QCPLayoutElement)));
    auto otherCell = std::unique_ptr<QCPLayoutGrid>(new QCPLayoutGrid);
    QCPLayoutGrid* const other = otherCell.get();
    QVERIFY(layout->addElement(std::move(otherCell)));
    QSignalSpy fromThePlot(layout.get(), &QCPLayout::elementRemoved);
    QSignalSpy fromTheOther(other, &QCPLayout::elementRemoved);

    layout->setFillOrder(QCPLayoutGrid::foColumnsFirst, true);

    QCOMPARE(fromThePlot.count(), 0);

    const QCPHandle<QCPLayoutElement> moving = layout->elementAt(1);
    QVERIFY(moving);
    QVERIFY(other->addElement(0, 0, moving));
    QVERIFY2(moving->layout().object() == static_cast<QCPLayout*>(other),
             "the move left the cell in its old layout");
    QCOMPARE(fromThePlot.count(), 0); // the move is not a removal
    QCOMPARE(fromTheOther.count(), 0);

    std::unique_ptr<QCPLayoutElement> taken = other->take(moving);
    QVERIFY2(taken.get() == moving.object(), "the take took the wrong element");
    QCOMPARE(fromTheOther.count(), 1); // only a take announces
    QVERIFY(layout->addElement(std::move(taken)));
    QCOMPARE(fromThePlot.count(), 0); // and the add that follows is not a removal either
    QCOMPARE(fromTheOther.count(), 1);
    QVERIFY2(test_misuse::calls.empty(), "a move was reported as misuse");
    runDeferredDeletes();
}

// An area's inset layout is a piece of the area, like a label layer, not a part the plot hands out:
// removing it on its own is refused with one report, and the area keeps using it afterwards. What
// the refusal must leave intact is the area's own free of it when the area goes.
void TestRetire::anAreaInsetLayoutCannotBeRemovedOnItsOwn()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPAxisRect> rect = plot.axisRect();
    QVERIFY(rect);
    QCPLayoutInset* const insets = rect->insetLayout();
    QVERIFY(insets);
    QVERIFY2(insets->elementCount() > 0, "the default inset layout no longer holds the legend");

    rect->insetLayout().remove();

    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY2(rect->insetLayout().object() == insets,
             "the refused removal took the area's inset layout away");
    plot.resize(400, 300);
    plot.replot();
    runDeferredDeletes();
    QVERIFY2(rect->insetLayout().object() == insets, "the inset layout went with the next replot");
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));

    // The area still frees its own inset layout, once.
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    layout->remove(QCPHandle<QCPLayoutElement>(rect.get()));
    QVERIFY(!rect || !rect->layout());
    runDeferredDeletes();
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

// The refusal asks who owns the element by identity, not whether the owner can still be reached: a
// slot that runs once the area is retired must not take the area's inset layout out from under it.
// The area's own free frees the inset, so the removal is answered quietly, like every removal of a
// dying object.
void TestRetire::anAreaInsetLayoutIsLeftAloneOnceItsAreaIsRetired()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPAxisRect> rect = plot.axisRect();
    QVERIFY(rect);
    const QCPHandle<QCPLayoutInset> inset = rect->insetLayout();
    QVERIFY(inset);
    const int rows = inset->elementCount();
    QVERIFY2(rows > 0, "the default inset layout no longer holds the legend");

    bool reached = false;
    int rowsInSlot = -1;
    bool ownerStayed = false;
    QObject::connect(plot.plotLayout().get(), &QCPLayout::elementRemoved, &plot,
                     [&](QCPLayoutElement* element)
                     {
                         if (element != rect.object())
                             return;
                         reached = true;
                         inset.remove();
                         rowsInSlot = inset->elementCount();
                         ownerStayed = inset->parentLayerable().object() == rect.object();
                     });

    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    layout->remove(QCPHandle<QCPLayoutElement>(rect.get()));
    QVERIFY2(!rect || !rect->layout(), "the plot's layout refused to remove its rect");
    runDeferredDeletes();

    QVERIFY2(reached, "the rect removal was not announced");
    QVERIFY2(rowsInSlot == rows, "the inset lost its rows before its area freed it");
    QVERIFY2(ownerStayed, "the inset left its area before the area freed it");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// moc names a signal's pointer parameters by name and Qt resolves that name when the connection or
// the spy needs the type, so the library registers the pointer types its signals carry, once, at
// load: no user code registers them.
void TestRetire::everySignalPointerTypeResolvesByName()
{
    QVERIFY2(QMetaType::fromName("QCPItem*") == QMetaType::fromType<QCPItem*>(),
             "QCPItem* is not registered under the name its signals use");
    QVERIFY2(QMetaType::fromName("QCPPolarAxisRadial*") == QMetaType::fromType<QCPPolarAxisRadial*>(),
             "QCPPolarAxisRadial* is not registered under the name its signals use");
    QVERIFY2(QMetaType::fromName("QCPBarsGroup*") == QMetaType::fromType<QCPBarsGroup*>(),
             "QCPBarsGroup* is not registered under the name its signals use");
}

// A queued connection copies its argument through the metatype, so the library registers the pointer
// types its signals carry: a user connects without registering anything.
void TestRetire::aQueuedSlotHearsAnItemRemovalWithoutRegistration()
{
    QCustomPlot plot;
    const qcp::HandleFor<QCPItem> item = plot.add<QCPItemText>();
    QVERIFY(item);
    QCPItem* const raw = item.get();
    bool heard = false;
    QCPItem* argument = nullptr;
    QEventLoop loop;
    QObject::connect(
        &plot, &QCustomPlot::itemRemoved, &loop,
        [&](QCPItem* removed)
        {
            heard = true;
            argument = removed;
            loop.quit();
        },
        Qt::QueuedConnection);
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);

    plot.removeItem(item);
    loop.exec();

    QVERIFY2(heard, "the queued slot never ran: the pointer type was not registered");
    QVERIFY2(argument == raw, "the queued slot was handed another object");

    QSignalSpy spy(&plot, &QCustomPlot::itemRemoved);
    QVERIFY(spy.isValid());
    const qcp::HandleFor<QCPItem> other = plot.add<QCPItemText>();
    QVERIFY(other);
    const QObject* const otherRaw = other.object();
    plot.removeItem(other);
    QCOMPARE(spy.count(), 1);
    QVERIFY2(spy.at(0).at(0).value<QCPItem*>() == otherRaw,
             "the spy did not keep the removed item: the pointer type was not registered");
    runDeferredDeletes();
}

// A decoration a rect owns is in no layout: it leaves the plot through the shared take, and the
// rect stops naming it before it is freed.
void TestRetire::aLooseDecorationLeavesThroughTheSharedStep()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const QCPHandle<QCPAxisRect> rect = plot.axisRect();
    QVERIFY(rect);
    rect->setTitle(QStringLiteral("gone soon"));
    const QCPHandle<QCPTextElement> title = rect->titleElement();
    QVERIFY(title);
    QVERIFY2(title->parentLayerable().object() == static_cast<QCPLayerable*>(rect.get()),
             "the title is not the rect's decoration");
    const QPointer<QCPTextElement> alive(title.get());

    title.remove();

    QVERIFY2(!title, "the decoration was not removed");
    QVERIFY2(rect->titleElement().get() == nullptr, "the rect still names a removed title");
    runDeferredDeletes();
    QVERIFY2(!alive, "the decoration was never freed");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());

    // And the rect still goes with nothing of the title left behind.
    const QCPHandle<QCPLayoutGrid> layout = plot.plotLayout();
    layout->remove(QCPHandle<QCPLayoutElement>(rect.get()));
    QVERIFY(!rect || !rect->layout());
    runDeferredDeletes();
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A layout nothing holds still holds elements, and taking it out clears them. A slot listening for
// those rows is not reached: the layout that would announce them is the one being removed, so it is
// already retired when the queue flushes. Nothing reads the layout after the take, which is what
// makes the removal safe even for a slot that would delete the plot.
void TestRetire::aLooseSubLayoutIsRemovedWithoutReachingItsOwnSlots()
{
    const test_misuse::Scoped misuse;
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCustomPlot* const plot = ownedPlot.get();
    auto* const sub = new QCPLayoutGrid();
    QVERIFY(plot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPLayoutGrid>(sub)));
    QVERIFY(sub->addElement(0, 0, std::unique_ptr<QCPTextElement>(new QCPTextElement(plot))));
    std::unique_ptr<QCPLayoutElement> taken
        = plot->plotLayout()->take(QCPHandle<QCPLayoutElement>(sub));
    QVERIFY2(taken, "the plot's layout refused to hand its sub-grid over");
    taken.release(); // the handle below is the one removal door this test asks

    bool reached = false;
    QObject::connect(
        sub, &QCPLayout::elementRemoved, sub,
        [&]
        {
            reached = true;
            ownedPlot.reset();
        },
        Qt::DirectConnection);

    QCPHandle<QCPLayoutElement>(sub).remove();

    QVERIFY2(ownedPlot, "a slot of the removed layout ran against the plot");
    QVERIFY2(!reached, "the removed layout still announced the rows it took with it");
    QCOMPARE(sub->elementCount(), 0);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
    runDeferredDeletes();
}

// A radial axis is removed like an axis of an axis rect: it leaves its layer and drops the mouse
// grab before anything freed it.
void TestRetire::removingARadialAxisLeavesItsLayerAndGrab()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    plot.plotLayout()->clear();
    const auto area = plot.add<QCPPolarArea>(0, 0);
    QVERIFY(area);
    const auto axis = area->radialAxis();
    QVERIFY(axis);
    QCPLayer* const layer = axis->layer();
    QVERIFY(layer);
    QVERIFY2(layer->children().contains(axis.get()), "the radial axis is not on a layer");
    // A press that landed on the axis leaves it the plot's grabber; the removal's job is to drop
    // that, so the state a press leaves is set directly.
    plot.mMouseEventLayerable = axis.get();

    area->removeRadialAxis(axis);

    QVERIFY2(!layer->children().contains(axis.get()), "the removed radial axis stayed on its layer");
    QVERIFY2(plot.mMouseEventLayerable == nullptr, "the removed radial axis kept the mouse grab");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
    runDeferredDeletes();
}

// The one axis removal that had no signal now has one, sent by the area.
void TestRetire::removingARadialAxisIsAnnounced()
{
    QCustomPlot plot;
    plot.plotLayout()->clear();
    const auto area = plot.add<QCPPolarArea>(0, 0);
    QVERIFY(area);
    const auto axis = area->radialAxis();
    QVERIFY(axis);
    QCPPolarAxisRadial* const raw = axis.get();
    QSignalSpy removed(area.get(), &QCPPolarArea::radialAxisRemoved);

    area->removeRadialAxis(axis);

    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPPolarAxisRadial*>(), raw);
    QCOMPARE(area->radialAxisCount(), 0);
    runDeferredDeletes();
}

// Every removal the plot performs is announced, layers included: the signal names the plot as its
// sender, and the layer is out of the plot when it runs.
void TestRetire::removingALayerIsAnnounced()
{
    QCustomPlot plot;
    const QCPHandle<QCPLayer> layer = plot.addLayer(QStringLiteral("doomed"));
    QVERIFY(layer);
    QCPLayer* const raw = layer.get();
    QSignalSpy removed(&plot, &QCustomPlot::layerRemoved);

    plot.removeLayer(layer);

    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPLayer*>(), raw);
    QVERIFY2(!plot.layer(QStringLiteral("doomed")), "the announced layer is still in the plot");
    runDeferredDeletes();
    QCOMPARE(removed.count(), 1);
}

// A plottable group is a part the plot hands out, so its removal is announced the same way.
void TestRetire::removingAPlottableGroupIsAnnounced()
{
    QCustomPlot plot;
    const QCPHandle<QCPPlottableGroup> group = plot.addPlottableGroup(QStringLiteral("g"));
    QVERIFY(group);
    QCPPlottableGroup* const raw = group.get();
    QSignalSpy removed(&plot, &QCustomPlot::plottableGroupRemoved);

    plot.removePlottableGroup(group);

    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPPlottableGroup*>(), raw);
    runDeferredDeletes();
    QCOMPARE(removed.count(), 1);
}

// The bars group the caller makes is announced too, from the plot that held it.
void TestRetire::removingABarsGroupIsAnnounced()
{
    QCustomPlot plot;
    auto* const raw = new QCPBarsGroup(&plot);
    const QCPHandle<QCPBarsGroup> group(raw);
    QVERIFY(group);
    QSignalSpy removed(&plot, &QCustomPlot::barsGroupRemoved);

    group.remove();

    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.front().at(0).value<QCPBarsGroup*>(), raw);
    runDeferredDeletes();
    QCOMPARE(removed.count(), 1);
}
