#include "test-ownership.h"
#include "internals.h"

#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed

#include <memory>
#include "misuse.h"
#include "retire-helper.h"

using qcp::detail::Internals;

namespace
{
int gMisuses = 0;

void countMisuse(const char*, const char*)
{
    ++gMisuses;
}

//! Connects \a item's \a signal to a slot that takes it out of \a plot, then runs \a set. A setter
//! that reads the item after its emission would touch it once the slot returned.
template <typename Item, typename Signal, typename Setter>
bool aSlotTakesTheItemOut(QCustomPlot* plot, Item* item, Signal signal, Setter&& set)
{
    const QPointer<Item> itemGuard(item);
    QObject::connect(item, signal, plot,
                     [plot, item] { plot->removeItem(QCPHandle<QCPItem>(item)); });
    set();
    runDeferredDeletes(); // the removal leaves the item at once and frees it after the setter
    return itemGuard.isNull() && plot->itemCount() == 0;
}

template <typename Item, typename Setter>
bool aChangedSlotTakesTheItemOut(QCustomPlot* plot, Item* item, Setter&& set)
{
    return aSlotTakesTheItemOut(plot, item, &QCPItem::changed, std::forward<Setter>(set));
}
} // namespace

void TestOwnership::init()
{
    gMisuses = 0;
    qcp::setMisuseHandler(countMisuse);
    mPlot = new QCustomPlot(nullptr);
    mPlot->resize(400, 300);
    mPlot->legend->setVisible(true);
}

void TestOwnership::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    qcp::setMisuseHandler(nullptr);
}

void TestOwnership::draw()
{
    mPlot->replot();
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
}

QCPLegend* TestOwnership::addSecondLegend()
{
    auto* second = new QCPLegend;
    QCP_CHECK(mPlot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(second),
                                                          Qt::AlignLeft | Qt::AlignBottom),
              "the plot cannot take a second legend");
    return second;
}

QCPGraph* TestOwnership::addRedGraph()
{
    mPlot->legend->setVisible(false); // its icon would be red too
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setPen(QPen(Qt::red, 6));
    graph->setData(QVector<double> { 1, 9 }, QVector<double> { 5, 5 });
    return graph;
}

bool TestOwnership::drawsRed()
{
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor c = image.pixelColor(x, y);
            if (c.red() > 200 && c.green() < 60 && c.blue() < 60)
                return true;
        }
    return false;
}

// Offscreen gives no QRhi, so the GPU layers stay empty there; under a real display they exist.
void TestOwnership::showAndExpose()
{
    mPlot->show();
    QVERIFY(QTest::qWaitForWindowExposed(mPlot));
    QCoreApplication::processEvents();
}

void TestOwnership::deletePlottableLeavesLists()
{
    QCPGraph* graph = mPlot->addGraph();
    QVERIFY(mPlot->add<QCPCurve>().get());
    QCOMPARE(mPlot->plottableCount(), 2);
    QCOMPARE(mPlot->legend->itemCount(), 2);

    delete graph;

    QCOMPARE(mPlot->plottableCount(), 1);
    QCOMPARE(mPlot->graphCount(), 0);
    QCOMPARE(mPlot->legend->itemCount(), 1);
    draw();
}

void TestOwnership::deleteLaterPlottable()
{
    QCPGraph* graph = mPlot->addGraph();
    QVERIFY(mPlot->add<QCPCurve>().get());

    graph->deleteLater();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    QCOMPARE(mPlot->plottableCount(), 1);
    QCOMPARE(mPlot->graphCount(), 0);
    QCOMPARE(mPlot->legend->itemCount(), 1);
    draw();
}

namespace
{
// A drawn plottable that deletes another one while it records itself: an export defers barA's GPU
// callback to the end of the layer's pass, so this delete lands before that callback runs.
class DeletingBars : public QCPBars
{
public:
    using QCPBars::QCPBars;
    mutable QCPBars* victim = nullptr;

protected:
    void draw(QCPDrawContext& context) const override
    {
        if (QCPBars* doomed = victim)
        {
            victim = nullptr;
            delete doomed;
        }
        QCPBars::draw(context);
    }
};
} // namespace

void TestOwnership::deletingAPlottableFromAnotherDrawKeepsTheDeferredPainterSafe()
{
    mPlot->legend->setVisible(false);
    auto* doomed = mPlot->add<QCPBars>().get();
    doomed->setData({ 1.0, 2.0, 3.0 }, { 1.0, 2.0, 1.5 });
    auto* deleter = mPlot->add<DeletingBars>().get();
    deleter->victim = doomed;
    deleter->setData({ 4.0, 5.0 }, { 1.0, 2.0 });
    mPlot->rescaleAxes();

    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(mPlot->plottableCount(), 1);
}

void TestOwnership::deleteMultiGraphLeavesItsRow()
{
    auto* multiGraph = mPlot->add<QCPGraph>().get();
    QVERIFY(qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0)));

    delete multiGraph;

    QCOMPARE(mPlot->plottableCount(), 0);
    QCOMPARE(mPlot->legend->itemCount(), 0);
    draw();
}

namespace
{
template <typename Row>
Row* findRow(QCPLegend* legend)
{
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* row = qobject_cast<Row*>(legend->item(i)))
            return row;
    return nullptr;
}

QCPIntervals* intervalsInLegend(QCustomPlot* plot, QCPLaneLayout* layout)
{
    layout->laneIndices({ "A" });
    auto* intervals = plot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    intervals->addToLegend(QCPHandle<QCPLegend>(plot->legend));
    QCP_CHECK(findRow<QCPIntervalsLegendItem>(plot->legend),
              "the intervals plottable cannot join the legend");
    return intervals;
}
} // namespace

void TestOwnership::deleteMultiGraphLeavesSecondLegend()
{
    auto* multiGraph = mPlot->add<QCPGraph>().get();
    auto* second = addSecondLegend();
    QVERIFY(second->addItem(std::unique_ptr<QCPLegendItem>(findRow<QCPGroupLegendItem>(mPlot->legend))));
    second->setVisible(true);

    delete multiGraph;

    QCOMPARE(second->itemCount(), 0);
    draw();
}

void TestOwnership::deleteIntervalsLeavesItsRows()
{
    QCPLaneLayout layout;
    auto* intervals = intervalsInLegend(mPlot, &layout);
    QVERIFY(findRow<QCPIntervalsLegendItem>(mPlot->legend));
    auto* second = addSecondLegend();
    intervals->addToLegend(QCPHandle<QCPLegend>(second));
    QVERIFY(findRow<QCPIntervalsLegendItem>(second));
    draw();

    delete intervals;

    QVERIFY(!findRow<QCPIntervalsLegendItem>(mPlot->legend));
    QCOMPARE(second->itemCount(), 0);
    draw();
}

// A row taken out of every legend is in none when its plottable dies: nothing removes it, and it
// must not keep a dangling pointer for when it is added back.
void TestOwnership::detachedRowsOutliveTheirPlottables()
{
    QCPLaneLayout layout;
    auto* multiGraph = mPlot->add<QCPGraph>().get();
    auto* intervals = intervalsInLegend(mPlot, &layout);
    auto* groupRow = findRow<QCPGroupLegendItem>(mPlot->legend);
    auto* intervalsRow = findRow<QCPIntervalsLegendItem>(mPlot->legend);
    QVERIFY(groupRow && intervalsRow);
    std::unique_ptr<QCPLayoutElement> takenGroupRow
        = mPlot->legend->take(QCPHandle<QCPLayoutElement>(groupRow));
    std::unique_ptr<QCPLayoutElement> takenIntervalsRow
        = mPlot->legend->take(QCPHandle<QCPLayoutElement>(intervalsRow));
    QVERIFY(takenGroupRow && takenIntervalsRow);

    delete multiGraph;
    delete intervals;

    QVERIFY(groupRow->graph() == nullptr);
    QVERIFY(intervalsRow->intervals() == nullptr);
    QVERIFY(mPlot->legend->addItem(std::unique_ptr<QCPLegendItem>(groupRow)));
    takenGroupRow.release();
    QVERIFY(mPlot->legend->addItem(std::unique_ptr<QCPLegendItem>(intervalsRow)));
    takenIntervalsRow.release();
    draw();
}

void TestOwnership::deletePlottableInGroup()
{
    QCPGraph* first = mPlot->addGraph();
    QCPGraph* second = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("pair");
    group->addMember(QCPHandle<QCPPlottable>(first));
    group->addMember(QCPHandle<QCPPlottable>(second));
    QSignalSpy changed(group, &QCPPlottableGroup::membersChanged);

    delete first;

    QCOMPARE(qcp::pointers(group->members()), QList<QCPPlottable*> { second });
    QCOMPARE(changed.count(), 1);
    QCOMPARE(mPlot->legend->itemCount(), 1); // the group row
    draw();

    delete second;

    QVERIFY(group->members().isEmpty());
    QCOMPARE(mPlot->legend->itemCount(), 0); // an empty group has no row
    QCOMPARE(mPlot->plottableCount(), 0);
    draw();
}

void TestOwnership::removePlottableStillDeletes()
{
    QPointer<QCPGraph> graph = mPlot->addGraph().get();

    mPlot->removePlottable(QCPHandle<QCPPlottable>(graph));
    runDeferredDeletes(); // the graph leaves at once and is freed after the removal

    QVERIFY(graph.isNull());
    QCOMPARE(mPlot->plottableCount(), 0);
    QCOMPARE(mPlot->graphCount(), 0);
    QCOMPARE(mPlot->legend->itemCount(), 0);
    const int misusesBefore = gMisuses;
    mPlot->removePlottable(QCPHandle<QCPPlottable>(graph.data()));
    QCOMPARE(gMisuses, misusesBefore + 1);
    QCOMPARE(mPlot->plottableCount(), 0);
}

void TestOwnership::aPlottableBuiltWithoutAxesIsDetached()
{
    // A plottable is built without axes and belongs to nobody until a plot adopts it: the half-axed
    // constructor this slot used to pin is gone with the axes arguments.
    auto* orphan = new QCPCurve();
    auto* graph = new QCPGraph();
    auto* histogram = new QCPHistogram2D();
    QCPLaneLayout lanes;
    auto* intervals = new QCPIntervals(QCPHandle<QCPLaneLayout>(&lanes));
    QCOMPARE(gMisuses, 0);
    for (QCPPlottable* plottable :
         std::initializer_list<QCPPlottable*> { orphan, graph, histogram, intervals })
    {
        QVERIFY(plottable->parentPlot() == nullptr);
        QVERIFY(!plottable->isRegistered());
    }
    QVERIFY(intervals->labelLayer() == nullptr);

    QCOMPARE(mPlot->plottableCount(), 0);
    QCOMPARE(mPlot->graphCount(), 0);
    QCOMPARE(mPlot->legend->itemCount(), 0);
    draw();
    delete orphan;
    delete graph;
    delete histogram;
    delete intervals;
}

void TestOwnership::legendItemMovedToSecondLegend()
{
    QCPGraph* graph = mPlot->addGraph();
    auto* second = addSecondLegend();
    QCPPlottableLegendItem* row
        = mPlot->legend->itemWithPlottable(QCPHandle<QCPPlottable>(graph));

    QVERIFY(second->addItem(std::unique_ptr<QCPLegendItem>(row)));

    QCOMPARE(row->parentLegend(), second);
    delete mPlot->legend.get();
    QVERIFY(mPlot->legend == nullptr);
    draw();
}

void TestOwnership::plottableDeathLeavesSecondLegend()
{
    QCPGraph* graph = mPlot->addGraph();
    auto* second = addSecondLegend();
    QVERIFY(second->addItem(std::unique_ptr<QCPLegendItem>(
        mPlot->legend->itemWithPlottable(QCPHandle<QCPPlottable>(graph)))));
    QCOMPARE(second->itemCount(), 1);

    delete graph;

    QCOMPARE(second->itemCount(), 0);
    draw();
}

void TestOwnership::deleteItemLeavesList()
{
    auto line = mPlot->add<QCPItemLine>();
    mPlot->add<QCPItemText>();
    QCOMPARE(mPlot->itemCount(), 2);

    delete line.get();

    QCOMPARE(mPlot->itemCount(), 1);
    QVERIFY(!mPlot->hasItem(QCPHandle<QCPItem>(line)));
    draw();
}

void TestOwnership::deleteLaterItem()
{
    auto line = mPlot->add<QCPItemLine>();
    mPlot->add<QCPItemText>();

    line->deleteLater();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    QCOMPARE(mPlot->itemCount(), 1);
    draw();
}

void TestOwnership::removeItemFromDestroyedSlot()
{
    auto line = mPlot->add<QCPItemLine>();
    mPlot->add<QCPItemText>();
    connect(line, &QObject::destroyed, mPlot, [this] { QVERIFY(mPlot->clearItems() > 0); });

    mPlot->removeItem(QCPHandle<QCPItem>(line));
    runDeferredDeletes(); // the item leaves at once; its free runs the slot that clears the rest

    QCOMPARE(mPlot->itemCount(), 0);
    draw();
}

void TestOwnership::clearItemsWhileASlotDeletesAnother()
{
    auto second = mPlot->add<QCPItemLine>();
    QPointer<QCPItemLine> first = mPlot->add<QCPItemLine>().get();
    mPlot->add<QCPItemText>(); // cleared last: its slot deletes an item of the snapshot
    // clearItems deletes oldest first, so `first` may already be gone by the time this runs: the
    // guarantee is that neither the slot nor the clear crashes, not that a sibling outlives it.
    connect(mPlot->item(), &QObject::destroyed, mPlot, [first] { delete first.data(); });
    Q_UNUSED(second);

    QCOMPARE(mPlot->clearItems(), 3);

    QCOMPARE(mPlot->itemCount(), 0);
    draw();
}

void TestOwnership::clearItemsKeepsOtherLayersOrder()
{
    auto graph = mPlot->add<QCPGraph>();
    QVERIFY(mPlot->addLayer(QStringLiteral("upper")));
    QCPLayer* upper = mPlot->layer(QStringLiteral("upper"));
    auto a = mPlot->add<QCPItemLine>();
    auto b = mPlot->add<QCPItemLine>();
    auto c = mPlot->add<QCPItemLine>();
    auto d = mPlot->add<QCPItemLine>();
    c->setLayer(QCPHandle<QCPLayer>(upper));
    d->setLayer(QCPHandle<QCPLayer>(upper));
    Q_UNUSED(a);
    Q_UNUSED(b);
    mPlot->replot();

    QCOMPARE(mPlot->clearItems(), 4);

    QCOMPARE(mPlot->itemCount(), 0);
    {
        const auto kids = mPlot->layer("main")->children();
        QVERIFY(kids.contains(graph.get())); // the layer keeps its non-item content
        for (QCPLayerable* kid : kids)
            QVERIFY2(!qobject_cast<QCPItem*>(kid), "an item is still in the layer");
    }
    QVERIFY(upper->children().isEmpty());
    QVERIFY(mPlot->isReplotQueued());
    draw();
}

void TestOwnership::clearItemsSlotDeletesAnother()
{
    auto victim = mPlot->add<QCPItemLine>();
    QVERIFY(mPlot->addLayer(QStringLiteral("upper")));
    QCPLayer* upper = mPlot->layer(QStringLiteral("upper"));
    auto other = mPlot->add<QCPItemLine>();
    other->setLayer(QCPHandle<QCPLayer>(upper));
    connect(victim, &QObject::destroyed, mPlot, [other] { delete other.get(); });

    QCOMPARE(mPlot->clearItems(), 2);

    QCOMPARE(mPlot->itemCount(), 0);
    QVERIFY(upper->children().isEmpty());
    draw();
}

void TestOwnership::itemOrderAfterRemove()
{
    auto a = mPlot->add<QCPItemLine>();
    auto b = mPlot->add<QCPItemLine>();
    auto c = mPlot->add<QCPItemLine>();
    QCOMPARE(mPlot->item(0), a);
    QCOMPARE(mPlot->item(1), b);
    QCOMPARE(mPlot->item(2), c);

    mPlot->removeItem(QCPHandle<QCPItem>(b));

    QCOMPARE(mPlot->itemCount(), 2);
    QCOMPARE(mPlot->item(0), a);
    QCOMPARE(mPlot->item(1), c);
    QVERIFY(mPlot->item(2) == nullptr);
    draw();
}

void TestOwnership::layerOrderAfterMoves()
{
    QVERIFY(mPlot->addLayer(QStringLiteral("upper")));
    QCPLayer* upper = mPlot->layer(QStringLiteral("upper"));
    QVERIFY(mPlot->addLayer(QStringLiteral("third")));
    QCPLayer* third = mPlot->layer(QStringLiteral("third"));
    auto first = mPlot->add<QCPGraph>();
    auto second = mPlot->add<QCPGraph>();
    first->setLayer(QCPHandle<QCPLayer>(upper));
    second->setLayer(QCPHandle<QCPLayer>(upper));
    QVERIFY(qcp::pointers(upper->children())
            == (QList<QCPLayerable*> { first.get(), second.get() }));

    first->setLayer(QCPHandle<QCPLayer>(third));
    QVERIFY(qcp::pointers(third->children()) == QList<QCPLayerable*> { first.get() });
    QVERIFY(qcp::pointers(upper->children()) == QList<QCPLayerable*> { second.get() });

    first->setLayer(QCPHandle<QCPLayer>(upper)); // coming back appends: drawing order is the layer list order
    QVERIFY(qcp::pointers(upper->children())
            == (QList<QCPLayerable*> { second.get(), first.get() }));
    QVERIFY(third->children().isEmpty());
    draw();
}

void TestOwnership::deleteParentAnchorItem()
{
    auto tracer = mPlot->add<QCPItemTracer>();
    tracer->position->set(QCP::Data { 1, 2 });
    auto text = mPlot->add<QCPItemText>();
    text->position->set(tracer->position + QCP::PixelOffset { 10, 20 }); // pixels away from the tracer
    mPlot->replot();
    const QPointF before = text->position->pixelPosition();

    delete tracer.get();

    QVERIFY(text->position->parentAnchor() == nullptr);
    QCOMPARE(text->position->pixelPosition(), before);
    draw();
}

void TestOwnership::deleteAxisLeavesRectAndShortcuts()
{
    auto* graph = addRedGraph();
    QVERIFY(drawsRed());
    QCPAxis* y = mPlot->yAxis;

    delete y;

    QVERIFY(!qcp::pointers(mPlot->axisRect()->axes()).contains(y));
    QCOMPARE(mPlot->axisRect()->axisCount(QCPAxis::atLeft), 0);
    QVERIFY(mPlot->yAxis == nullptr);
    QVERIFY(graph->valueAxis() == nullptr);
    QCOMPARE(gMisuses, 0);
    QVERIFY(!drawsRed());
    QCOMPARE(gMisuses, 1);
    draw();
    QCOMPARE(gMisuses, 1);
}

void TestOwnership::plottablesOfAnotherRectAfterAxisRemoval()
{
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->setInteractions(QCP::iSelectPlottables | QCP::iSelectItems);
    mPlot->setSelectionRectMode(QCP::srmSelect);
    auto* second = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(second)));
    auto* graph
        = second->axis(QCPAxis::atBottom)
              ->axisRect()
              ->add<QCPGraph>(second->axis(QCPAxis::atBottom), second->axis(QCPAxis::atLeft))
              .get();
    graph->setData(QVector<double> { 1, 9 }, QVector<double> { 5, 5 });
    auto line = mPlot->add<QCPItemLine>();
    line->start->setAxes(second->axis(QCPAxis::atBottom), second->axis(QCPAxis::atLeft));
    mPlot->replot();

    for (const QCPHandle<QCPAxis>& axis : second->axes())
        second->removeAxis(axis);

    QVERIFY(graph->keyAxis() == nullptr);
    QVERIFY(mPlot->axisRect(0)->plottables().isEmpty());
    QVERIFY(mPlot->axisRect(0)->graphs().isEmpty());
    QVERIFY(qcp::pointers(mPlot->axisRect(0)->items())
                .contains(line)); // its end and clip rect are still there
    QVERIFY(second->plottables().isEmpty());
    mPlot->replot();
    const QRect rect = mPlot->axisRect(0)->rect();
    const auto mouse = [this](QEvent::Type type, QPoint pos, Qt::MouseButtons buttons)
    {
        QMouseEvent e(type, pos, mPlot->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(mPlot, &e);
    };
    mouse(QEvent::MouseButtonPress, rect.topLeft() + QPoint(2, 2), Qt::LeftButton);
    mouse(QEvent::MouseMove, rect.bottomRight() - QPoint(2, 2), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, rect.bottomRight() - QPoint(2, 2), Qt::NoButton);
    QVERIFY(!graph->selected());
    draw();
}

void TestOwnership::deleteGridTwiceSafe()
{
    QPointer<QCPGrid> old(mPlot->xAxis->grid());

    delete old.data();

    QVERIFY(old.isNull());
    QCPGrid* fresh = mPlot->xAxis->grid();
    QVERIFY(fresh != nullptr);
    QCOMPARE(fresh->parent(), static_cast<QObject*>(mPlot->xAxis));
    QCOMPARE(mPlot->xAxis->grid(), fresh);
    draw();
    delete mPlot; // the ASan run checks the axis does not delete the first grid again
    mPlot = nullptr;
}

void TestOwnership::deletedGridStaysDeleted()
{
    delete mPlot->xAxis->grid().get();

    mPlot->xAxis->setRange(1, 7); // dirty-marks the axis rect's layers
    draw();
    mPlot->requestReplot();
    QCoreApplication::processEvents();

    QVERIFY(mPlot->xAxis->gridIfExists() == nullptr);
    QVERIFY(mPlot->xAxis->grid() != nullptr); // an explicit call still makes one
}

// Run under xvfb: offscreen gives no QRhi, so no GPU grid layer.
void TestOwnership::deletedGridStaysDeletedOnGpu()
{
    showAndExpose();
    if (!mPlot->rhi())
        QSKIP("no QRhi on this platform");
    mPlot->xAxis->grid()->setVisible(true);
    mPlot->yAxis->grid()->setVisible(true);
    mPlot->replot();
    QCoreApplication::processEvents();
    QVERIFY(Internals::gridRhiLayerIfExists(*mPlot) != nullptr);

    delete mPlot->xAxis->grid().get();
    mPlot->xAxis->setRange(1, 7);
    mPlot->replot();
    mPlot->repaint();
    QCoreApplication::processEvents();

    QVERIFY(mPlot->xAxis->gridIfExists() == nullptr);
}

void TestOwnership::deleteLayerLeavesLists()
{
    showAndExpose();
    QCPLayer* main = mPlot->layer("main");
    QVERIFY(mPlot->addLayer("extra", QCPHandle<QCPLayer>(main), QCustomPlot::limAbove));
    QCPLayer* extra = mPlot->layer("extra");
    auto* graph = addRedGraph();
    graph->setLayer(QCPHandle<QCPLayer>(extra));
    mPlot->replot();
    QCoreApplication::processEvents();
    const int count = mPlot->layerCount();

    delete extra;

    QCOMPARE(mPlot->layerCount(), count - 1);
    QVERIFY(mPlot->layer("extra") == nullptr);
    QCOMPARE(graph->layer(), main);
    QVERIFY(qcp::pointers(main->children()).contains(graph));
    QCOMPARE(mPlot->currentLayer(), main);
    mPlot->replot();
    QCoreApplication::processEvents();
    QVERIFY(drawsRed());
}

void TestOwnership::deleteCurrentLayer()
{
    QCPLayer* current = mPlot->currentLayer();
    QCPLayer* below = mPlot->layer(current->index() - 1);

    delete current;

    QCOMPARE(mPlot->currentLayer(), below);
    QCOMPARE(mPlot->addGraph()->layer(), below);
    draw();
}

// A plain delete bypasses removeLayer's "keep one layer" rule.
void TestOwnership::deleteLastLayer()
{
    while (mPlot->layerCount() > 0)
        delete mPlot->layer(0).get();

    QVERIFY(mPlot->currentLayer() == nullptr);
    QCPGraph* graph = mPlot->addGraph();
    QVERIFY(graph);
    graph->setData(QVector<double> { 1, 2 }, QVector<double> { 1, 2 });
    QVERIFY(graph->layer() == nullptr); // drawn nowhere until given a layer
    new QCPAxisRect(mPlot);
    draw();
    QVERIFY(mPlot->overlay() != nullptr);
    QVERIFY(mPlot->addLayer("again"));
    graph->setLayer("again");
    draw();
    QCOMPARE(gMisuses, 0);
}

void TestOwnership::deleteRootLayoutAndOverlay()
{
    delete mPlot->plotLayout().get();

    QVERIFY(mPlot->plotLayout() != nullptr);
    QCOMPARE(mPlot->plotLayout()->elementCount(), 0);
    QVERIFY(mPlot->xAxis == nullptr);
    QVERIFY(mPlot->legend == nullptr);
    draw();

    QPointer<QCPOverlay> overlay(mPlot->overlay());
    delete overlay.data();

    QVERIFY(overlay.isNull());
    QVERIFY(mPlot->overlay() != nullptr);
    mPlot->overlay()->showMessage("back");
    draw();
}

void TestOwnership::deleteOwnedTheme()
{
    delete mPlot->theme().get();
    QVERIFY(mPlot->theme() == nullptr);

    mPlot->setTheme(nullptr);

    QVERIFY(mPlot->theme() != nullptr);
    mPlot->theme()->setBackground(Qt::darkGray);
    QCoreApplication::processEvents();
    draw();
}

void TestOwnership::removeAxisHidesItsPlottables()
{
    auto* graph = addRedGraph();
    QVERIFY(drawsRed());

    mPlot->axisRect()->removeAxis(mPlot->axisRect()->axis(QCPAxis::atLeft));

    QVERIFY(graph->valueAxis() == nullptr);
    QVERIFY(mPlot->yAxis == nullptr);
    QVERIFY(!drawsRed());
    draw();
    QCOMPARE(gMisuses, 1);
}

void TestOwnership::deleteTracedGraph()
{
    auto* graph = addRedGraph();
    graph->setPen(QPen(Qt::blue, 2));
    auto tracer = mPlot->add<QCPItemTracer>();
    tracer->setStyle(QCPItemTracer::tsCircle);
    tracer->setPen(QPen(Qt::red, 6));
    tracer->setSize(QCP::PixelLength { 20 });
    tracer->follow(QCPHandle<QCPGraph>(graph));
    tracer->setKey(5);
    QVERIFY(drawsRed());

    delete graph;

    QVERIFY(tracer->target() == nullptr);
    QVERIFY(!drawsRed());
    draw();
    QCOMPARE(gMisuses, 0);
}

void TestOwnership::deleteColorScaleOfMap()
{
    auto* map = mPlot->add<QCPColorMap>().get();
    map->data()->setSize(QCP::GridSize { 4, 4 });
    map->data()->setRange(QCP::Extent { QCPRange(0, 10), QCPRange(0, 10) });
    for (int x = 0; x < 4; ++x)
        for (int y = 0; y < 4; ++y)
            map->data()->setCell(QCP::CellIndex { x, y }, x + y);
    auto* scale = new QCPColorScale(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(scale)));
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    map->rescaleDataRange();
    draw();

    delete scale;

    QVERIFY(map->colorScale() == nullptr);
    map->setDataRange(QCPRange(0, 3));
    map->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
    map->setDataScale(QCPScale::log());
    draw();
}

void TestOwnership::deleteBarsInGroup()
{
    const auto barsIn = [this](QCPBarsGroup* group)
    {
        auto* bars = mPlot->add<QCPBars>().get();
        bars->setData(QVector<double> { 1, 2 }, QVector<double> { 3, 4 });
        bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group));
        return bars;
    };
    auto* group = new QCPBarsGroup(mPlot);
    auto* first = barsIn(group);
    auto* second = barsIn(group);
    draw();

    delete first;

    QCOMPARE(qcp::pointers(group->bars()), QList<QCPBars*> { second });
    draw();
    delete group;
    QVERIFY(second->barsGroup() == nullptr);
    draw();

    auto* other = new QCPBarsGroup(mPlot);
    auto* third = barsIn(other);
    auto* fourth = barsIn(other);
    delete other;
    QVERIFY(third->barsGroup() == nullptr);
    QVERIFY(fourth->barsGroup() == nullptr);
    draw();
    delete third;
    draw();
}

void TestOwnership::polarRemoveGraphUnlistsFirst()
{
    mPlot->plotLayout()->clear();
    auto* area = new QCPPolarArea(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    auto* first = area->add<QCPPolarGraph>().get();
    auto* second = area->add<QCPPolarGraph>().get();
    first->setData(QVector<double> { 0, 90 }, QVector<double> { 1, 2 });
    second->setData(QVector<double> { 0, 90 }, QVector<double> { 2, 1 });
    const QPointer<QCPPolarGraph> firstAlive(first), secondAlive(second);
    const QCPHandle<QCPPolarGraph> firstHandle(first), secondHandle(second);
    connect(first, &QObject::destroyed, mPlot,
            [plot = mPlot, secondHandle] { plot->removePlottable(secondHandle); });
    connect(second, &QObject::destroyed, mPlot,
            [plot = mPlot, firstHandle]
            { plot->removePlottable(firstHandle);; });

    // The plot owns the graphs: removing one unlists it before the delete, so a slot connected to
    // its destruction may remove another. The slot of the second then holds a dead handle, which
    // reports once and changes nothing.
    mPlot->removePlottable(firstHandle);
    runDeferredDeletes(); // the first graph leaves at once; its free removes the second
    runDeferredDeletes(); // and the second's free runs its own slot

    QVERIFY(firstAlive.isNull());
    QVERIFY(secondAlive.isNull());
    // The second graph's free runs its slot with a handle whose subject is already gone: that
    // read reports once, and the explicit removal below reports the dead handle again.
    QCOMPARE(gMisuses, 1);
    mPlot->removePlottable(secondHandle);
    QCOMPARE(gMisuses, 2);
    draw();
}

namespace
{
class OpenIntervals : public QCPIntervals
{
public:
    using QCPIntervals::QCPIntervals;
    using QCPIntervals::markLayersDirty;
};

qcp::intervals::Columns twoIntervals()
{
    qcp::intervals::Columns c;
    c.start = { 10, 60 };
    c.stop = { 40, 90 };
    c.lane = { 0, 1 };
    c.category = { 0, 1 };
    c.ids = { 100, 101 };
    return c;
}

void sendMouse(QWidget* w, QEvent::Type type, QPoint pos, Qt::MouseButtons buttons)
{
    QMouseEvent e(type, pos, w->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &e);
}

//! Every public entry point, and the key and mouse paths that edit.
void exerciseIntervals(QCPIntervals* iv, QCustomPlot* plot)
{
    plot->replot(); // the rect has its place
    const QPointF pos = plot->axisRect()->rect().center();
    iv->setData(twoIntervals());
    iv->setStackMode(QCPIntervals::StackMode::Time);
    iv->setCategoryOrder({ 1, 0 });
    iv->setStackMode(QCPIntervals::StackMode::Category);
    iv->setStyle(QCPIntervals::Style::Wave);
    iv->setForbidOverlap(true);
    iv->setEditable(true);
    iv->setEditModes(QCPIntervals::EditMode::Move | QCPIntervals::EditMode::Resize | QCPIntervals::EditMode::ChangeLane
                     | QCPIntervals::EditMode::Create | QCPIntervals::EditMode::Delete);
    iv->setSnap(QCPIntervals::SnapMode::Edges);
    iv->setCategoryNames({ "a", "b" });
    iv->setCategoryColors({ Qt::red, Qt::blue });
    iv->setSelectedRows({ 0, 1 });
    const QPointF inside = iv->pixelOf(20, 0).value_or(pos); // no lane has no pixel
    QVERIFY(!iv->legendEntries().empty());
    QVERIFY(!inside.isNull());
    QVERIFY(!iv->pixelOf(20, 0) || !iv->dataPixelPosition(0).isNull());
    // A row under the point is what the selection paths work from: without one they are free to
    // answer nothing.
    if (iv->hitTest(inside).row >= 0)
    {
        QVERIFY(iv->selectTest(inside, false) >= 0);
        QVERIFY(!iv->selectTestRect(plot->axisRect()->rect(), false).isEmpty());
        QVERIFY(iv->hoverCursor(inside, Qt::NoModifier) != Qt::ForbiddenCursor);
    }
    bool found = false;
    const QCPRange keys = iv->getKeyRange(found);
    QVERIFY(found || keys.size() == 0);
    for (int key : { Qt::Key_Left, Qt::Key_Up, Qt::Key_Delete, Qt::Key_Escape })
    {
        QKeyEvent e(QEvent::KeyPress, key, Qt::NoModifier);
        QCoreApplication::sendEvent(plot, &e); // the plot's signal reaches the intervals
    }
    sendMouse(plot, QEvent::MouseButtonPress, pos.toPoint(), Qt::LeftButton);
    sendMouse(plot, QEvent::MouseMove, pos.toPoint() + QPoint(30, 20), Qt::LeftButton);
    sendMouse(plot, QEvent::MouseButtonRelease, pos.toPoint() + QPoint(30, 20), Qt::NoButton);
    plot->replot();
    QVERIFY(!plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
}
} // namespace

void TestOwnership::intervalsWithoutLaneLayout()
{
    mPlot->xAxis->setRange(0, 100);
    mPlot->setInteractions(QCP::iSelectPlottables | QCP::iMultiSelect);

    // An add without a layout gives the plottable one, so it draws with every row in no lane. The
    // paths that still have no layout are below: an orphaned one, and one that never joined a plot.
    auto* unlaid = mPlot->add<QCPIntervals>(nullptr).get();
    QVERIFY(unlaid->laneLayout());
    QCOMPARE(gMisuses, 0);
    exerciseIntervals(unlaid, mPlot);
    QCOMPARE(gMisuses, 0);
    mPlot->removePlottable(QCPHandle<QCPPlottable>(unlaid));

    gMisuses = 0;
    auto* layout = new QCPLaneLayout;
    layout->laneIndices({ "A", "B" });
    auto* orphaned = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    orphaned->setData(twoIntervals());
    orphaned->setEditable(true);
    mPlot->replot();
    const QPoint onBar = orphaned->pixelOf(25, 0)->toPoint();
    sendMouse(mPlot, QEvent::MouseButtonPress, onBar, Qt::LeftButton);
    QVERIFY(orphaned->gestureActive());
    QCOMPARE(gMisuses, 0);

    delete layout;

    sendMouse(mPlot, QEvent::MouseMove, onBar + QPoint(30, 20), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, onBar + QPoint(30, 20), Qt::NoButton);
    QVERIFY(!orphaned->gestureActive());
    exerciseIntervals(orphaned, mPlot);
    QCOMPARE(gMisuses, 1);

    // Built outside a plot, an intervals has no layout and needs none: nothing draws or edits it
    // there. The add builds one, so no path ever reports the missing layout for a placed plottable.
    gMisuses = 0;
    auto inert = std::make_unique<OpenIntervals>();
    QVERIFY(!inert->laneLayout());
    inert->markLayersDirty();
    const auto placed = mPlot->add(std::move(inert));
    QVERIFY(placed);
    QVERIFY(placed->laneLayout());
    exerciseIntervals(placed.get(), mPlot);
    QCOMPARE(gMisuses, 0);
}

void TestOwnership::deletePolarGraphInLegend()
{
    auto* area = new QCPPolarArea(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPPolarArea>(area)));
    const int rows = mPlot->legend->itemCount();
    auto* graph = area->add<QCPPolarGraph>().get();
    graph->setName("polar");
    graph->setData(QVector<double> { 0, 90 }, QVector<double> { 1, 2 });
    QCOMPARE(mPlot->legend->itemCount(), rows + 1);
    draw();

    delete graph;

    QCOMPARE(mPlot->legend->itemCount(), rows);
    draw();
}

void TestOwnership::intervalsWithoutAxes()
{
    QCPLaneLayout layout;
    layout.laneIndices({ "A", "B" });
    auto* inert = new QCPIntervals(QCPHandle<QCPLaneLayout>(&layout));
    QCOMPARE(gMisuses, 0);
    exerciseIntervals(inert, mPlot);
    QCOMPARE(gMisuses, 0);
    delete inert;

    gMisuses = 0;
    mPlot->xAxis->setRange(0, 100);
    mPlot->setInteractions(QCP::iSelectPlottables | QCP::iMultiSelect);
    auto* bereft = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    bereft->setData(twoIntervals());
    bereft->setEditable(true);
    mPlot->replot();
    const QPoint onBar = bereft->pixelOf(25, 0)->toPoint();
    sendMouse(mPlot, QEvent::MouseButtonPress, onBar, Qt::LeftButton);
    QVERIFY(bereft->gestureActive());
    QCOMPARE(gMisuses, 0);

    QCPAxis* keyAxis = mPlot->xAxis;
    delete keyAxis;

    sendMouse(mPlot, QEvent::MouseMove, onBar + QPoint(30, 20), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, onBar + QPoint(30, 20), Qt::NoButton);
    QVERIFY(!bereft->gestureActive());
    exerciseIntervals(bereft, mPlot);
    QCOMPARE(gMisuses, 1);
    mPlot->removePlottable(QCPHandle<QCPPlottable>(bereft)); // before the stack layout goes
}

void TestOwnership::deletePolarAreaWithGraphs()
{
    auto* area = new QCPPolarArea(mPlot);
    auto* other = new QCPPolarArea(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPPolarArea>(area)));
    QVERIFY(mPlot->plotLayout()->addElement(0, 2, std::unique_ptr<QCPPolarArea>(other)));
    auto* survivor = area->add<QCPPolarGraph>().get();
    survivor->setData(QVector<double> { 0, 90 }, QVector<double> { 1, 2 });
    auto* moved = area->add<QCPPolarGraph>().get();
    moved->setSystem(QCPHandle<QCPCoordinateSystem>(other->system(other->angularAxis(), other->radialAxis())));
    delete moved;
    area->rescale(); // walks its graph list: the moved graph left it
    draw();

    delete area;

    QVERIFY(survivor->system() == nullptr);
    draw();
    delete survivor;
    draw();

    auto* plot = new QCustomPlot;
    auto* held = new QCPPolarArea(plot);
    QVERIFY(plot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPPolarArea>(held)));
    QVERIFY(held->add<QCPPolarGraph>().get());
    delete plot;
}

void TestOwnership::movePolarGraphKeepsOneLegendRow()
{
    auto* area = new QCPPolarArea(mPlot);
    auto* other = new QCPPolarArea(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPPolarArea>(area)));
    QVERIFY(mPlot->plotLayout()->addElement(0, 2, std::unique_ptr<QCPPolarArea>(other)));
    auto* graph = area->add<QCPPolarGraph>().get();
    const int rows = mPlot->legend->itemCount();

    graph->setSystem(QCPHandle<QCPCoordinateSystem>(other->system(other->angularAxis(), other->radialAxis())));
    QCOMPARE(mPlot->legend->itemCount(), rows);

    graph->addToLegend();
    QCOMPARE(mPlot->legend->itemCount(), rows);
    graph->removeFromLegend();
    QCOMPARE(mPlot->legend->itemCount(), rows - 1);
    graph->addToLegend();
    QCOMPARE(mPlot->legend->itemCount(), rows);
    graph->addToLegend();
    QCOMPARE(mPlot->legend->itemCount(), rows);
    draw();
}

void TestOwnership::colourMapFollowsLayoutOfItsNewPlot()
{
    QCustomPlot other;
    auto map = mPlot->add<QCPColorMap>();
    auto* raw = map.get();
    auto taken = mPlot->take(map);
    QVERIFY(other.add(std::move(taken)));

    QVERIFY(!QObject::disconnect(mPlot, &QCustomPlot::afterLayout, raw, nullptr));
    QVERIFY(QObject::disconnect(&other, &QCustomPlot::afterLayout, raw, nullptr));
}

void TestOwnership::takenColourMapStopsListeningToTheOldPlot()
{
    auto map = mPlot->add<QCPColorMap>();
    auto* raw = map.get();
    auto taken = mPlot->take(map);

    mPlot->replot();

    QVERIFY(!QObject::disconnect(mPlot, &QCustomPlot::afterLayout, raw, nullptr));
}

void TestOwnership::takenIntervalsReleaseTheLabelLayerOfTheOldPlot()
{
    QCPLaneLayout layout;
    layout.laneIndices({ "A" });
    auto intervals = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout));
    QVERIFY(intervals->labelLayer());

    auto taken = mPlot->take(intervals);

    QVERIFY(!taken->labelLayer());

    QCustomPlot other;
    auto readded = other.add(std::move(taken));
    QVERIFY(readded->labelLayer());
}

void TestOwnership::takenIntervalsStopListeningToTheOldPlotKeys()
{
    QCPLaneLayout layout;
    layout.laneIndices({ "A" });
    auto intervals = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout));
    auto* raw = intervals.get();
    auto taken = mPlot->take(intervals);

    QVERIFY(!QObject::disconnect(mPlot, &QCustomPlot::keyPress, raw, nullptr));

    QCustomPlot other;
    QVERIFY(other.add(std::move(taken)));
    QVERIFY(QObject::disconnect(&other, &QCustomPlot::keyPress, raw, nullptr));
}

namespace
{
// Whether \a sender still sends anything to \a receiver. Destructive: it cuts what it finds.
bool linked(QObject* sender, QObject* receiver)
{
    return QObject::disconnect(sender, nullptr, receiver, nullptr);
}

template <class T>
void checkTakenStopsListeningToTheOldAxes(QCustomPlot& plot, const char* what)
{
    // A control: one that stays listens, so the check below can see a link.
    auto staying = plot.add<T>();
    QVERIFY2(linked(plot.xAxis.get(), staying.get()) || linked(plot.yAxis.get(), staying.get()),
             qPrintable(QString("a %1 never listened to its axes").arg(what)));
    auto leaving = plot.add<T>();
    auto* raw = leaving.get();
    auto taken = plot.take(leaving);
    QVERIFY2(!linked(plot.xAxis.get(), raw),
             qPrintable(QString("a taken %1 still listens to the old key axis").arg(what)));
    QVERIFY2(!linked(plot.yAxis.get(), raw),
             qPrintable(QString("a taken %1 still listens to the old value axis").arg(what)));
}
} // namespace

void TestOwnership::takenPlottablesStopListeningToTheOldAxes()
{
    checkTakenStopsListeningToTheOldAxes<QCPGraph>(*mPlot, "graph");
    checkTakenStopsListeningToTheOldAxes<QCPColorMap>(*mPlot, "colour map");
    checkTakenStopsListeningToTheOldAxes<QCPHistogram>(*mPlot, "histogram");
    checkTakenStopsListeningToTheOldAxes<QCPHistogram2D>(*mPlot, "2D histogram");
}

void TestOwnership::takenErrorBarsDropTheOldDataPlottable()
{
    auto graph = mPlot->add<QCPGraph>(QVector<double> { 1, 2, 3 }, QVector<double> { 1, 2, 3 });
    auto bars = mPlot->add<QCPErrorBars>();
    bars->setDataPlottable(QCPHandle<QCPPlottable>(graph.get()));
    bars->setData(QVector<double> { 0.1, 0.2, 0.3 });
    QCOMPARE(bars->dataPlottable().get(), graph.get());

    QCustomPlot other;
    auto moved = other.add(mPlot->take(bars));
    QVERIFY(moved);
    QVERIFY2(!moved->dataPlottable(), "taken error bars still read the old plot's graph");
    other.replot();
    QCOMPARE(gMisuses, 0);
}

void TestOwnership::errorBarsDropATakenDataPlottable()
{
    auto graph = mPlot->add<QCPGraph>(QVector<double> { 1, 2, 3 }, QVector<double> { 1, 2, 3 });
    auto bars = mPlot->add<QCPErrorBars>();
    bars->setDataPlottable(QCPHandle<QCPPlottable>(graph.get()));
    bars->setData(QVector<double> { 0.1, 0.2, 0.3 });

    auto taken = mPlot->take(graph);
    QVERIFY(taken);
    QVERIFY2(!bars->dataPlottable(), "error bars still read a graph that left their plot");
    mPlot->replot();
    QCOMPARE(gMisuses, 0);
}

void TestOwnership::takenFillBetweenDropsTheOldLines()
{
    auto first = mPlot->add<QCPGraph>(QVector<double> { 1, 2, 3 }, QVector<double> { 1, 2, 3 });
    auto second = mPlot->add<QCPGraph>(QVector<double> { 1, 2, 3 }, QVector<double> { 0, 1, 0 });
    auto fill = mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(first.get()),
                                               QCPHandle<QCPGraph>(second.get()));
    auto* raw = fill.get();
    QVERIFY(raw->firstLine());

    QCustomPlot other;
    auto moved = other.add(mPlot->take(QCPHandle<QCPFillBetween>(raw)));
    QVERIFY(moved);
    QVERIFY2(!moved->firstLine() && !moved->secondLine(),
             "a taken fill still fills between the old plot's graphs");
    other.replot();
    QCOMPARE(gMisuses, 0);
}

void TestOwnership::itemWithoutRectDropsAForeignArea()
{
    QCustomPlot other;
    auto item = std::make_unique<QCPItemLine>();
    item->start->setAxes(other.xAxis, other.yAxis);
    item->start->setAxisRect(other.axisRect());

    QCustomPlot bare;
    bare.plotLayout()->clear();
    auto handle = bare.add(std::move(item));
    QVERIFY(handle);
    QVERIFY(!handle->start->area());
    QVERIFY(!handle->start->keyAxis());
}

void TestOwnership::itemBoundToAnotherPlotRebindsOnAdd()
{
    QCustomPlot other;
    auto item = std::make_unique<QCPItemLine>();
    item->start->setAxes(other.xAxis, other.yAxis);

    auto handle = mPlot->add(std::move(item));
    QVERIFY(handle);
    QCOMPARE(handle->start->keyAxis(), mPlot->xAxis);
    QCOMPARE(handle->start->valueAxis(), mPlot->yAxis);
}

void TestOwnership::destroyedSlotAddsDuringTeardown()
{
    auto* plot = new QCustomPlot;
    QCPGraph* graph = plot->addGraph();
    QCPGraph* added = graph;
    connect(graph, &QObject::destroyed, [plot, &added] { added = plot->addGraph(); });

    delete plot;

    QVERIFY(added == nullptr);
    QCOMPARE(gMisuses, 0); // quiet: the plot being destroyed takes nothing
}

void TestOwnership::destroyedSlotConstructsDuringTeardown()
{
    auto* plot = new QCustomPlot;
    QCPGraph* graph = plot->addGraph();
    connect(graph, &QObject::destroyed,
            [plot]
            {
                QVERIFY(!plot->add<QCPCurve>().get());
                plot->add<QCPItemText>();
            });

    delete plot;

    QCOMPARE(gMisuses, 0); // quiet: neither registration reports
}

void TestOwnership::destroyedSlotDeletesSiblingDuringTeardown()
{
    auto* plot = new QCustomPlot;
    plot->legend->setVisible(true);
    QCPPlottableGroup* group = plot->addPlottableGroup("pair");
    QPointer<QCPGraph> first = plot->addGraph().get();
    QCPGraph* second = plot->addGraph();
    group->addMember(QCPHandle<QCPPlottable>(first));
    group->addMember(QCPHandle<QCPPlottable>(second));
    QPointer<QCPItem> item = plot->add<QCPItemText>().get();
    QCPGraph* last = plot->addGraph();
    connect(last, &QObject::destroyed, [first] { delete first.data(); });
    connect(second, &QObject::destroyed, [item] { delete item.data(); });

    delete plot;

    QCOMPARE(gMisuses, 0);
}

void TestOwnership::childrenDeletedWhilePlotWhole()
{
    auto* plot = new QCustomPlot;
    plot->resize(400, 300);
    plot->replot();
    QCPAxisRect* const rectBefore = plot->axisRect();
    const QRect before = rectBefore->rect();
    QVERIFY(before.isValid());
    QCPGraph* graph = plot->addGraph();
    auto item = plot->add<QCPItemText>();
    QRect seenByGraph, seenByItem;
    QCPAxisRect* rectSeenByGraph = nullptr;
    QCPAxisRect* rectSeenByItem = nullptr;
    auto rectOf = [plot] { return plot->axisRect() ? plot->axisRect()->rect() : QRect(); };
    connect(graph, &QObject::destroyed,
            [&]
            {
                seenByGraph = rectOf();
                rectSeenByGraph = plot->axisRect();
            });
    connect(item, &QObject::destroyed,
            [&]
            {
                seenByItem = rectOf();
                rectSeenByItem = plot->axisRect();
            });

    delete plot;

    QCOMPARE(seenByGraph, before);
    QCOMPARE(seenByItem, before);
    QCOMPARE(rectSeenByGraph, rectBefore);
    QCOMPARE(rectSeenByItem, rectBefore);
}

void TestOwnership::mutatorsRefuseDuringTeardown()
{
    auto* plot = new QCustomPlot;
    QPointer<QCPGraph> sibling = plot->addGraph().get();
    QPointer<QCPPlottableGroup> group(plot->addPlottableGroup("g"));
    QPointer<QCPItem> item = plot->add<QCPItemText>().get();
    QVERIFY(plot->addLayer("extra"));
    QCPGraph* watched = plot->addGraph();
    const int plottables = plot->plottableCount();
    const int items = plot->itemCount();
    const int layers = plot->layerCount();

    QPointer<QCPLayer> main(plot->layer("main"));
    QPointer<QCPLayer> extra(plot->layer("extra"));
    // A mutator that would add or change something answers quietly and changes nothing: the plot
    // is the owner and it is going away (see QCPTeardown).
    const QList<std::pair<const char*, std::function<void()>>> mutators {
        { "addGraph", [&] { QVERIFY(!plot->addGraph()); } },
        { "addLayer", [&] { QVERIFY(!plot->addLayer("late")); } },
        { "moveLayer",
          [&]
          {
              plot->moveLayer(QCPHandle<QCPLayer>(extra.data()), QCPHandle<QCPLayer>(main.data()));
          } },
        { "setCurrentLayer(name)", [&] { plot->setCurrentLayer("extra");; } },
        { "setCurrentLayer(layer)",
          [&] { plot->setCurrentLayer(QCPHandle<QCPLayer>(extra.data()));; } },
        { "addPlottableGroup", [&] { QVERIFY(!plot->addPlottableGroup("late")); } },
        { "setTheme", [&] { plot->setTheme(nullptr); } },
    };
    // A removal asked for while the plot's own teardown runs is not a mistake: the plot deletes
    // everything anyway, so it answers quietly and changes nothing (see QCPTeardown).
    const QList<std::pair<const char*, std::function<void()>>> removals {
        { "removeLayer", [&] { plot->removeLayer(QCPHandle<QCPLayer>(extra.data()));; } },
        { "removePlottable",
          [&] { plot->removePlottable(QCPHandle<QCPPlottable>(sibling));; } },
        { "removePlottable(index)", [&] { plot->removePlottable(0);; } },
        { "removeGraph", [&] { plot->removeGraph(QCPHandle<QCPGraph>(sibling));; } },
        { "removeGraph(index)", [&] { plot->removeGraph(0);; } },
        { "clearPlottables", [&] { QCOMPARE(plot->clearPlottables(), 0); } },
        { "clearGraphs", [&] { QCOMPARE(plot->clearGraphs(), 0); } },
        { "removePlottableGroup", [&]
          { plot->removePlottableGroup(QCPHandle<QCPPlottableGroup>(group.data()));; } },
        { "removeItem", [&] { plot->removeItem(QCPHandle<QCPItem>(item));; } },
        { "removeItem(index)", [&] { plot->removeItem(0);; } },
        { "clearItems", [&] { QCOMPARE(plot->clearItems(), 0); } },
    };
    QStringList unrefused;
    QStringList reported;
    int seenPlottables = -1, seenItems = -1, seenLayers = -1;
    connect(watched, &QObject::destroyed,
            [&]
            {
                for (const auto& [name, call] : mutators)
                {
                    const int before = gMisuses;
                    call();
                    if (gMisuses != before)
                        unrefused << name;
                }
                for (const auto& [name, call] : removals)
                {
                    const int before = gMisuses;
                    call();
                    if (gMisuses != before)
                        reported << name;
                }
                seenPlottables = plot->plottableCount();
                seenItems = plot->itemCount();
                seenLayers = plot->layerCount();
            });

    // Removed first, so its free runs inside the plot's own teardown while the sibling and the
    // item are still listed: the removals below then test the plot's own guards, not an empty plot.
    plot->removeGraph(QCPHandle<QCPGraph>(watched));
    delete plot;

    QVERIFY2(unrefused.isEmpty(), qPrintable(unrefused.join(QStringLiteral(", "))));
    QVERIFY2(reported.isEmpty(), qPrintable(reported.join(QStringLiteral(", "))));
    // The watched graph left the list, and the rest is still there at its free; the layers too.
    QCOMPARE(seenPlottables, plottables - 1);
    QCOMPARE(seenItems, items);
    QCOMPARE(seenLayers, layers);
}

void TestOwnership::recreatingGettersReturnNullDuringTeardown()
{
    auto* plot = new QCustomPlot;
    QCPAxis* axis = plot->xAxis;
    bool layoutMade = true, overlayMade = true, gridMade = true;
    connect(plot->plotLayout(), &QObject::destroyed,
            [&]
            {
                layoutMade = plot->plotLayout() != nullptr;
                overlayMade = plot->overlay() != nullptr;
            });
    connect(axis->grid(), &QObject::destroyed, [&] { gridMade = axis->grid() != nullptr; });

    delete plot;

    QVERIFY(!layoutMade);
    QVERIFY(!overlayMade);
    QVERIFY(!gridMade);
    QCOMPARE(gMisuses, 0); // a getter answers, it does not complain
}

// Run under xvfb with ASan to see the GPU side: offscreen gives no QRhi.
void TestOwnership::shownPlotTeardownFreesGpuResources()
{
    showAndExpose();
    if (!mPlot->rhi())
        QSKIP("no QRhi on this platform");
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(2, 4));
    mPlot->xAxis->grid()->setVisible(true);
    mPlot->replot();
    QCoreApplication::processEvents();
    QVERIFY(Internals::gridRhiLayerIfExists(*mPlot) != nullptr);
    delete mPlot;
    mPlot = nullptr;
}

void TestOwnership::newAxisRectDuringTeardown()
{
    auto* plot = new QCustomPlot;
    QCPGraph* graph = plot->addGraph();
    int axes = -1;
    QCPAxis* added = nullptr;
    connect(graph, &QObject::destroyed,
            [&]
            {
                auto* rect = new QCPAxisRect(plot);
                added = rect->addAxis(QCPAxis::atLeft);
                axes = rect->axes().size();
                rect->setFrame();
            });

    delete plot;

    QVERIFY(added == nullptr);
    QCOMPARE(axes, 0);
    QCOMPARE(gMisuses, 0); // quiet: the default axes, the added one and the box are all refused
}

void TestOwnership::newColorScaleDuringTeardown()
{
    auto* plot = new QCustomPlot;
    QCPGraph* graph = plot->addGraph();
    connect(graph, &QObject::destroyed,
            [plot]
            {
                auto* scale = new QCPColorScale(plot);
                scale->setDataRange(QCPRange(1, 2));
                scale->setDataScale(QCPScale::log());
                scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
                scale->setLabel("late");
                scale->setType(QCPAxis::atBottom);
                scale->setRangeDrag(true);
                scale->setRangeZoom(true);
                scale->rescaleDataRange({ .onlyVisible = false });
                QVERIFY(scale->axis().isUnset() || scale->axis().get());
            });

    delete plot;

    QCOMPARE(gMisuses, 0); // its axis rect is refused its axes, quietly
}

// A colour scale made on the plot but never put in its layout is still the plot's child. It must
// die while the plot is a QCustomPlot: its axes unregister from the plot's GPU layer as they go.
void TestOwnership::aLooseColourScaleDiesWhileThePlotIsWhole()
{
    auto* plot = new QCustomPlot;
    auto* scale = new QCPColorScale(plot);
    bool plotWhole = false;
    bool died = false;
    connect(scale->axis().get(), &QObject::destroyed,
            [&]
            {
                died = true;
                plotWhole = qobject_cast<QCustomPlot*>(static_cast<QObject*>(plot)) != nullptr;
            });

    delete plot;

    QVERIFY(died);
    QVERIFY2(plotWhole, "the scale's axis died after ~QCustomPlot, during ~QWidget");
}

// A setter that emits changed() and then goes on reading its item is reading a deleted object when
// the changed() slot takes the item out. Each item class gets the same slot: the setter must return
// with nothing left to read, and the plot keeps drawing.
void TestOwnership::aSetterSurvivesASlotThatTakesTheItemOut()
{
    {
        auto line = mPlot->add<QCPItemLine>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, line.get(), [&] { line->setSelected(true); }));
    }
    {
        auto line = mPlot->add<QCPItemLine>();
        QVERIFY(aChangedSlotTakesTheItemOut(
            mPlot, line.get(), [&] { line->start->setType(QCPItemPosition::ptAbsolute); }));
    }
    {
        auto line = mPlot->add<QCPItemLine>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, line.get(),
                                            [&] { line->setHead(QCPLineEnding(QCPLineEnding::esSpikeArrow)); }));
    }
    {
        auto straight = mPlot->add<QCPItemStraightLine>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, straight.get(),
                                            [&] { straight->setPen(QPen(Qt::red)); }));
    }
    {
        auto text = mPlot->add<QCPItemText>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, text.get(),
                                            [&] { text->setText(QStringLiteral("x")); }));
    }
    {
        auto rect = mPlot->add<QCPItemRect>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, rect.get(),
                                            [&] { rect->setBrush(QBrush(Qt::blue)); }));
    }
    {
        auto ellipse = mPlot->add<QCPItemEllipse>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, ellipse.get(),
                                            [&] { ellipse->setBrush(QBrush(Qt::blue)); }));
    }
    {
        auto curve = mPlot->add<QCPItemCurve>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, curve.get(),
                                            [&] { curve->setTail(QCPLineEnding(QCPLineEnding::esDisc)); }));
    }
    {
        auto annotation = mPlot->add<QCPItemAnnotation>();
        QVERIFY(aChangedSlotTakesTheItemOut(
            mPlot, annotation.get(), [&] { annotation->setText(QStringLiteral("x")); }));
    }
    {
        auto bracket = mPlot->add<QCPItemBracket>();
        QVERIFY(aChangedSlotTakesTheItemOut(
            mPlot, bracket.get(), [&] { bracket->setStyle(QCPItemBracket::bsCurly); }));
    }
    {
        auto tracer = mPlot->add<QCPItemTracer>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, tracer.get(), [&] { tracer->setSize(QCP::PixelLength { 12 }); }));
    }
    {
        auto pixmap = mPlot->add<QCPItemPixmap>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, pixmap.get(), [&] { pixmap->setScaled(true); }));
    }
    {
        auto zoom = mPlot->add<QCPItemZoomIndicator>();
        QVERIFY(aChangedSlotTakesTheItemOut(mPlot, zoom.get(),
                                            [&] { zoom->setBrush(QBrush(Qt::blue)); }));
    }
    {
        auto rich = mPlot->add<QCPItemRichText>();
        QVERIFY(aChangedSlotTakesTheItemOut(
            mPlot, rich.get(), [&] { rich->setHtml(QStringLiteral("<b>x</b>")); }));
    }
    {
        auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
        QVERIFY(aSlotTakesTheItemOut(mPlot, span.get(), &QCPItemSpan::rangeChanged,
                                     [&] { span->setRange(QCPRange(2, 3)); }));
    }
    {
        auto rspan = mPlot->add<QCPItemRSpan>();
        QVERIFY(aSlotTakesTheItemOut(mPlot, rspan.get(), &QCPItemRSpan::keyRangeChanged,
                                     [&] { rspan->setKeyRange(QCPRange(2, 3)); }));
    }
    QCOMPARE(gMisuses, 0);
    draw();
}
