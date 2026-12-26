#include "test-item-index.h"

#include <items/item-bracket.h>
#include <items/item-curve.h>
#include <items/item-ellipse.h>
#include <items/item-line.h>
#include <items/item-rect.h>
#include <polar/angularaxis.h>
#include <polar/polar-area.h>
#include <polar/radialaxis.h>

#include <algorithm>
#include <random>
#include <vector>

namespace
{
QCPItem* makeItem(QCustomPlot* plot, int kind)
{
    switch (kind % 5)
    {
        case 0:
            return plot->add<QCPItemLine>();
        case 1:
            return plot->add<QCPItemRect>();
        case 2:
            return plot->add<QCPItemEllipse>();
        case 3:
            return plot->add<QCPItemCurve>();
        default:
            return plot->add<QCPItemBracket>();
    }
}

void setPen(QCPItem* item, const QPen& pen)
{
    if (auto* line = qobject_cast<QCPItemLine*>(item))
        line->setPen(pen);
    else if (auto* rect = qobject_cast<QCPItemRect*>(item))
        rect->setPen(pen);
    else if (auto* ellipse = qobject_cast<QCPItemEllipse*>(item))
        ellipse->setPen(pen);
    else if (auto* curve = qobject_cast<QCPItemCurve*>(item))
        curve->setPen(pen);
    else if (auto* bracket = qobject_cast<QCPItemBracket*>(item))
        bracket->setPen(pen);
}

void placeRandomly(QCPItem* item, std::mt19937& rng, QCPAxis* keyAxis, QCPAxis* valueAxis)
{
    const auto key = [&] { return std::uniform_real_distribution<double>(-200.0, 200.0)(rng); };
    const auto value = [&] { return std::uniform_real_distribution<double>(-200.0, 200.0)(rng); };
    const auto ratio = [&] { return std::uniform_real_distribution<double>(-0.2, 1.2)(rng); };
    const auto pixels = [&] { return std::uniform_real_distribution<double>(-50.0, 450.0)(rng); };
    for (QCPItemPosition* position : qcp::pointers(item->positions()))
    {
        switch (std::uniform_int_distribution<int>(0, 3)(rng))
        {
            case 0: // data coordinates, possibly on the secondary axes
                position->setType(QCPItemPosition::ptPlotCoords);
                position->setAxes(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis));
                position->set(QCP::Data { key(), value() });
                break;
            case 1: // a ratio of the axis rect: indexable on no axis
                position->setType(QCPItemPosition::ptAxisRectRatio);
                position->set(QCP::AxisRatio { ratio(), ratio() });
                break;
            case 2: // absolute pixels: indexable on no axis
                position->setType(QCPItemPosition::ptAbsolute);
                position->set(QCP::Pixels { pixels(), pixels() });
                break;
            default: // data coordinates on the plot's default axes
                position->setType(QCPItemPosition::ptPlotCoords);
                position->setAxes(item->parentPlot()->xAxis, item->parentPlot()->yAxis);
                position->set(QCP::Data { key(), value() });
                break;
        }
    }
}

// Counts how often the index lets a hit test through to the item.
class CountingLine : public QCPItemLine
{
public:
    using QCPItemLine::QCPItemLine;
    double selectTest(const QPointF& pos, bool onlySelectable, QVariant* details = nullptr)
        const override
    {
        ++mSelectCalls;
        return QCPItemLine::selectTest(pos, onlySelectable, details);
    }
    mutable int mSelectCalls = 0;
};

class DeselectCountingLine : public QCPItemLine
{
public:
    using QCPItemLine::QCPItemLine;
    int mDeselectCalls = 0;

protected:
    void deselectEvent(bool* selectionStateChanged) override
    {
        ++mDeselectCalls;
        QCPItemLine::deselectEvent(selectionStateChanged);
    }
};

bool sameList(const QList<QCPLayerable*>& a, const QList<QCPLayerable*>& b)
{
    return a == b;
}
} // namespace

void TestItemIndex::randomItemsMatchUnindexed()
{
    std::mt19937 rng(1234);
    for (int round = 0; round < 10; ++round)
    {
        QCustomPlot plot;
        plot.resize(400, 300);
        const bool logarithmic = round % 3 == 1;
        const bool reversed = round % 2 == 0;
        if (logarithmic)
        {
            plot.xAxis->setScale(QCPScale::log());
            plot.yAxis->setScale(QCPScale::log());
            plot.xAxis->setRange(0.5, 500);
            plot.yAxis->setRange(0.5, 500);
        }
        else
        {
            plot.xAxis->setRange(-180, 180);
            plot.yAxis->setRange(-180, 180);
        }
        plot.xAxis->setRangeReversed(reversed);
        plot.yAxis2->setRange(-5, 5);
        plot.xAxis2->setRange(0, 1);
        plot.xAxis2->setVisible(true);
        plot.yAxis2->setVisible(true);

        QVERIFY(plot.addLayer(QStringLiteral("items2")));
        if (round % 4 == 2)
            plot.setCurrentLayer(QStringLiteral("items2"));

        const int count = 120 + round * 20;
        std::vector<QCPItem*> items;
        items.reserve(std::size_t(count));
        for (int i = 0; i < count; ++i)
        {
            QCPItem* item = makeItem(&plot, i + round);
            QCPAxis* keyAxis = (i % 7 == 0) ? plot.xAxis2 : plot.xAxis;
            QCPAxis* valueAxis = (i % 7 == 0) ? plot.yAxis2 : plot.yAxis;
            placeRandomly(item, rng, keyAxis, valueAxis);
            if (i % 11 == 0)
                setPen(item, QPen(Qt::darkGreen, 1 + (i % 5)));
            if (i % 13 == 0)
                item->setSelected(true);
            items.push_back(item);
        }
        plot.setCurrentLayer(QStringLiteral("main"));

        plot.replot();
        QCoreApplication::processEvents();

        // Random mutations through the public API, each followed by a frame: moves, pen changes
        // (they grow the pad), a bracket length, a line ending, a layer move, a delete, a take and
        // re-add, and a scale type flip every few steps.
        for (int step = 0; step < 60; ++step)
        {
            if (step % 10 == 5)
            {
                if (plot.xAxis->scale().isLinear())
                {
                    plot.xAxis->setRange(1, 100);
                    plot.xAxis->setScale(QCPScale::log());
                }
                else
                {
                    plot.xAxis->setScale(QCPScale::linear());
                }
            }
            if (items.empty())
                break;
            std::uniform_int_distribution<int> pick(0, int(items.size()) - 1);
            const auto index = std::size_t(pick(rng));
            QCPItem* item = items[index];
            const int kind = std::uniform_int_distribution<int>(0, 5)(rng);
            switch (kind)
            {
                case 0:
                    placeRandomly(item, rng, plot.xAxis, plot.yAxis);
                    break;
                case 1:
                    setPen(item, QPen(QColor(20 * (step % 12), 90, 160),
                                     1 + std::uniform_int_distribution<int>(0, 12)(rng)));
                    break;
                case 2:
                    if (auto* bracket = qobject_cast<QCPItemBracket*>(item))
                        bracket->setLength(QCP::PixelLength {
                            std::uniform_real_distribution<double>(10.0, 400.0)(rng) });
                    if (auto* line = qobject_cast<QCPItemLine*>(item))
                    {
                        line->setHead(
                            QCPLineEnding(QCPLineEnding::esSpikeArrow,QCP::PixelLength { 20.0 },QCP::PixelLength { 10.0 }));
                        line->setTail(QCPLineEnding(QCPLineEnding::esDisc,QCP::PixelLength { 30.0 },QCP::PixelLength { 10.0 }));
                    }
                    break;
                case 3:
                    item->setLayer(plot.layer(step % 2 ? QStringLiteral("items2")
                                                        : QStringLiteral("main")));
                    break;
                case 4: // plain delete: the item unregisters itself (removeItem would delete it)
                    delete item;
                    items.erase(items.begin() + std::ptrdiff_t(index));
                    break;
                default: { // take through the owner and hand it back
                    auto handle = qcp::makeHandle<QCPHandle<QCPItem>>(item);
                    std::unique_ptr<QCPItem> taken = plot.take(handle);
                    QVERIFY(taken);
                    auto back = plot.add(std::move(taken));
                    QVERIFY(back);
                    QCOMPARE(back.get(), item);
                    break;
                }
            }
            if (step % 5 == 0)
            {
                plot.replot();
                QCoreApplication::processEvents();
            }
        }
        plot.replot();
        QCoreApplication::processEvents();

        const QImage indexed = plot.toPixmap().toImage();
        plot.setItemIndexing(false);
        const QImage unindexed = plot.toPixmap().toImage();
        QCOMPARE(indexed, unindexed);
        plot.setItemIndexing(true);

        // Hit testing must answer exactly what the unindexed path answers.
        for (int probe = 0; probe < 40; ++probe)
        {
            const QPointF pos(std::uniform_real_distribution<double>(-10.0, 410.0)(rng),
                              std::uniform_real_distribution<double>(-10.0, 310.0)(rng));
            const QList<QCPLayerable*> withIndex = plot.layerableListAt(pos, true);
            plot.setItemIndexing(false);
            const QList<QCPLayerable*> withoutIndex = plot.layerableListAt(pos, true);
            plot.setItemIndexing(true);
            QVERIFY2(sameList(withIndex, withoutIndex),
                     qPrintable(QStringLiteral("round %1 probe %2: %3 hits with the index, %4 "
                                               "without")
                                    .arg(round)
                                    .arg(probe)
                                    .arg(withIndex.size())
                                    .arg(withoutIndex.size())));
        }
    }
}

void TestItemIndex::dragOneItemKeepsTheTree()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 100);
    plot.yAxis->setRange(0, 100);
    for (int i = 0; i < 1000; ++i)
    {
        auto line = plot.add<QCPItemLine>();
        const double x = 0.1 * i;
        line->start->set(QCP::Data { x, x });
        line->end->set(QCP::Data { x + 0.5, x + 0.5 });
    }
    plot.replot();
    QCoreApplication::processEvents();

    QCPItem* dragged = plot.item(0);
    QVERIFY(dragged);
    QCPLayer* layer = dragged->layer();
    QVERIFY(layer);
    const int builds = layer->mItemIndexBuilds;
    QVERIFY(builds >= 1);

    for (int step = 0; step < 50; ++step)
    {
        // Every move goes through the side list: a rebuild here would defeat the point.
        auto* line = qobject_cast<QCPItemLine*>(dragged);
        QVERIFY(line);
        line->start->set(QCP::Data { step * 2.0, 10 });
        line->end->set(QCP::Data { step * 2.0 + 1, 20 });
        plot.replot(QCustomPlot::rpImmediateRefresh);
    }
    QCOMPARE(layer->mItemIndexBuilds, builds);
}

void TestItemIndex::clickTestsOnlyItemsNearTheClick()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    auto nearItem = plot.add<CountingLine>();
    nearItem->setPen(QPen(Qt::black, 4));
    nearItem->start->set(QCP::Data { 2.0, 5.0 });
    nearItem->end->set(QCP::Data { 2.4, 5.0 });
    auto farItem = plot.add<CountingLine>();
    farItem->setPen(QPen(Qt::black, 4));
    farItem->start->set(QCP::Data { 8.0, 5.0 });
    farItem->end->set(QCP::Data { 8.4, 5.0 });
    plot.replot();
    QCoreApplication::processEvents();

    const QPointF click(plot.xAxis->coordToPixel(2.2), plot.yAxis->coordToPixel(5.0));
    const QList<QCPLayerable*> hits = plot.layerableListAt(click, true);
    QVERIFY(hits.contains(nearItem));
    QVERIFY2(farItem->mSelectCalls == 0,
             qPrintable(QStringLiteral("an item 6 units away was hit-tested %1 times")
                            .arg(farItem->mSelectCalls)));
}

void TestItemIndex::scaleTypeChangeRebuildsTheIndex()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(1, 100);
    plot.yAxis->setRange(0, 100);

    // A bracket left of a linear view whose 300 px arms reach into it. On a log axis the same
    // coordinate is drawn 200 px left of the axis rect, so its extent changes meaning: a tree
    // built for the linear axis must not answer after the switch.
    auto bracket = plot.add<QCPItemBracket>();
    bracket->setPen(QPen(Qt::darkGreen, 3));
    bracket->setLength(QCP::PixelLength { 300 });
    bracket->left->set(QCP::Data { -1, 20 });
    bracket->right->set(QCP::Data { -1, 80 });
    auto inside = plot.add<QCPItemLine>();
    inside->setPen(QPen(Qt::black, 3));
    inside->start->set(QCP::Data { 10, 10 });
    inside->end->set(QCP::Data { 90, 90 });

    plot.replot();
    QCoreApplication::processEvents();
    QCPLayer* layer = bracket->layer();
    QVERIFY(layer);
    const int builds = layer->mItemIndexBuilds;
    QVERIFY(builds >= 1);

    plot.xAxis->setScale(QCPScale::log());
    plot.xAxis->setRange(1, 100);
    plot.replot();
    QCoreApplication::processEvents();

    // The extent of an item depends on the scale type (a non-positive coordinate is unbounded on a
    // log axis), so the tree has to be rebuilt, not reused.
    QVERIFY2(layer->mItemIndexBuilds > builds,
             "the index built for the linear axis survived the switch to log");

    // And the frame must be the one a plot built on a log axis from the start draws.
    QCustomPlot fresh;
    fresh.resize(400, 300);
    fresh.xAxis->setScale(QCPScale::log());
    fresh.xAxis->setRange(1, 100);
    fresh.yAxis->setRange(0, 100);
    auto freshBracket = fresh.add<QCPItemBracket>();
    freshBracket->setPen(QPen(Qt::darkGreen, 3));
    freshBracket->setLength(QCP::PixelLength { 300 });
    freshBracket->left->set(QCP::Data { -1, 20 });
    freshBracket->right->set(QCP::Data { -1, 80 });
    auto freshInside = fresh.add<QCPItemLine>();
    freshInside->setPen(QPen(Qt::black, 3));
    freshInside->start->set(QCP::Data { 10, 10 });
    freshInside->end->set(QCP::Data { 90, 90 });
    fresh.replot();
    QCoreApplication::processEvents();

    QCOMPARE(plot.toPixmap().toImage(), fresh.toPixmap().toImage());
}

void TestItemIndex::emptyClickVisitsOnlySelectedItems()
{
    // A click deselects everything else; with thousands of items, visiting the ones that are not
    // selected was most of the click.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 100);
    plot.yAxis->setRange(0, 100);
    plot.setInteractions(QCP::iSelectItems);
    std::vector<DeselectCountingLine*> lines;
    for (int i = 0; i < 50; ++i)
    {
        auto line = plot.add<DeselectCountingLine>();
        line->start->set(QCP::Data { double(i), 10 });
        line->end->set(QCP::Data { double(i) + 0.5, 20 });
        line->setSelected(i % 10 == 0);
        lines.push_back(line);
    }
    plot.replot();
    const QPointF empty(plot.xAxis->coordToPixel(50), plot.yAxis->coordToPixel(80));
    const QPointF global = plot.mapToGlobal(empty);
    QMouseEvent press(QEvent::MouseButtonPress, empty, global, Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(&plot, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, empty, global, Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QCoreApplication::sendEvent(&plot, &release);

    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        QVERIFY(!lines[i]->selected());
        QCOMPARE(lines[i]->mDeselectCalls, i % 10 == 0 ? 1 : 0);
    }

    plot.deselectAll(); // nothing is selected any more: nobody is visited
    for (std::size_t i = 0; i < lines.size(); ++i)
        QCOMPARE(lines[i]->mDeselectCalls, i % 10 == 0 ? 1 : 0);
}

void TestItemIndex::itemsOfTwoSystemsOfOneRectAreIndexedApart()
{
    // A4: a rect may map several systems (x/y and x/y2). Each group is indexed in its own frame,
    // so a zoom of y2 must not cull an item of x/y and vice versa.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.yAxis2->setVisible(true);
    plot.yAxis2->setRange(0, 1);

    QCPAxisRect* rect = plot.axisRect();
    QCPCoordinateSystem* first = rect->system(plot.xAxis, plot.yAxis);
    QCPCoordinateSystem* second = rect->system(plot.xAxis, plot.yAxis2);
    QVERIFY(first && second && first != second);

    auto onFirst = plot.add<CountingLine>();
    onFirst->setPen(QPen(Qt::black, 4));
    onFirst->start->set(QCP::Data { 2.0, 5.0 });
    onFirst->end->set(QCP::Data { 2.4, 5.0 });

    auto onSecond = plot.add<CountingLine>();
    onSecond->setPen(QPen(Qt::black, 4));
    onSecond->start->setSystem(QCPHandle<QCPCoordinateSystem>(second));
    onSecond->end->setSystem(QCPHandle<QCPCoordinateSystem>(second));
    onSecond->start->set(QCP::Data { 2.0, 5.0 });
    onSecond->end->set(QCP::Data { 2.4, 5.0 });

    plot.replot();
    QCoreApplication::processEvents();
    QCPLayer* layer = onFirst->layer();
    QVERIFY(layer);

    bool sawFirst = false;
    bool sawSecond = false;
    for (const QCPLayer::ItemIndexGroup& group : layer->mItemGroups)
    {
        if (!group.systemKeyed)
            continue;
        sawFirst = sawFirst || group.system == first;
        sawSecond = sawSecond || group.system == second;
    }
    QVERIFY2(sawFirst, "the x/y system has no group of its own");
    QVERIFY2(sawSecond, "the x/y2 system has no group of its own");

    // y2 covers 0..1, so the x/y2 item is far above the viewport at value 5: culled by its group,
    // while the x/y item at value 5 is hit.
    onSecond->mSelectCalls = 0;
    const QPointF nearFirst(plot.xAxis->coordToPixel(2.2), plot.yAxis->coordToPixel(5.0));
    const QList<QCPLayerable*> hits = plot.layerableListAt(nearFirst, true);
    QVERIFY(hits.contains(onFirst));
    QCOMPARE(onSecond->mSelectCalls, 0);

    // Widen y2 so the same numbers land on the same pixels: now both are candidates.
    plot.yAxis2->setRange(0, 10);
    plot.replot();
    QCoreApplication::processEvents();
    onSecond->mSelectCalls = 0;
    QVERIFY(!plot.layerableListAt(nearFirst, true).isEmpty());
    QVERIFY2(onSecond->mSelectCalls > 0,
             "an item of the second system was never hit-tested after its zoom");
}

void TestItemIndex::anItemOnAPolarSystemIsAlwaysACandidate()
{
    // A4: only cartesian systems are indexed; a polar item has no data box on two axes and must be
    // visited by every query.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1);
    plot.replot();
    QCoreApplication::processEvents();

    QCPCoordinateSystem* system = area->system(area->angularAxis(), area->radialAxis());
    QVERIFY(system);
    auto line = plot.add<CountingLine>();
    line->setPen(QPen(Qt::black, 4));
    line->start->setSystem(QCPHandle<QCPCoordinateSystem>(system));
    line->end->setSystem(QCPHandle<QCPCoordinateSystem>(system));
    line->start->set(QCP::Data { 60.0, 0.5 });
    line->end->set(QCP::Data { 120.0, 0.5 });
    plot.replot();
    QCoreApplication::processEvents();

    QCPLayer* layer = line->layer();
    QVERIFY(layer);
    for (const QCPLayer::ItemIndexGroup& group : layer->mItemGroups)
        QVERIFY2(!(group.systemKeyed && group.system == system),
                 "a polar system was indexed");

    line->mSelectCalls = 0;
    QVERIFY(!plot.layerableListAt(area->center(), true).isEmpty());
    QVERIFY2(line->mSelectCalls > 0, "a polar item was culled by the index");
}

void TestItemIndex::aDeletedAxisDropsItsGroup()
{
    // A9: the axis going away deletes its system; the group must not answer from a stale tree.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.yAxis2->setVisible(true);
    plot.yAxis2->setRange(0, 10);

    QCPAxisRect* rect = plot.axisRect();
    QCPCoordinateSystem* system = rect->system(plot.xAxis, plot.yAxis2);
    QVERIFY(system);
    auto line = plot.add<CountingLine>();
    line->setPen(QPen(Qt::black, 4));
    line->start->setSystem(QCPHandle<QCPCoordinateSystem>(system));
    line->end->setSystem(QCPHandle<QCPCoordinateSystem>(system));
    line->start->set(QCP::Data { 2.0, 5.0 });
    line->end->set(QCP::Data { 2.4, 5.0 });
    plot.replot();
    QCoreApplication::processEvents();
    QCPLayer* layer = line->layer();
    QVERIFY(layer);
    const int builds = layer->mItemIndexBuilds;

    rect->removeAxis(plot.yAxis2);
    plot.replot();
    QCoreApplication::processEvents();

    QVERIFY2(layer->mItemIndexBuilds > builds,
             "the index built for the deleted system survived");
    for (const QCPLayer::ItemIndexGroup& group : layer->mItemGroups)
        QVERIFY2(!(group.systemKeyed && group.system.isNull()),
                 "a group survived with a dead system");

    // With no system and no axes left the item is unindexed: every click visits it.
    line->mSelectCalls = 0;
    // The click misses the line, but the unindexed item is still visited.
    QVERIFY(plot.layerableListAt(QPointF(1, 1), true).isEmpty());
    QVERIFY2(line->mSelectCalls > 0, "an item of the deleted system was culled");
}

namespace
{
class CountingSystem : public QCPCoordinateSystem
{
public:
    CountingSystem(QCPAxisRect* rect, QCPAxis* key, QCPAxis* value)
        : QCPCoordinateSystem(rect, key, value)
    {
    }

    QCPTransform transform() const override
    {
        ++mCalls;
        return QCPTransform(qobject_cast<const QCPAxis*>(keyAxis()),
                            qobject_cast<const QCPAxis*>(valueAxis()));
    }

    QRect clipRect() const override { return static_cast<QCPArea*>(area())->rect(); }

    QCP::Capabilities capabilities() const override { return QCP::capRectangular; }

    mutable int mCalls = 0;
};
} // namespace

void TestItemIndex::aRetargetedItemFollowsItsNewArea()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 100);
    plot.yAxis->setRange(0, 100);
    auto line = plot.add<CountingLine>();
    line->start->set(QCP::Data { 10, 10 });
    line->end->set(QCP::Data { 20, 20 });
    plot.replot(); // the layer learns the cartesian frames

    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)));
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1);
    plot.replot();
    QCPLayer* layer = line->layer();
    QVERIFY(!layer->itemsUseArea(area));

    line->start->setSystem(area->system(area->angularAxis(), area->radialAxis()));
    QVERIFY2(layer->itemsUseArea(area),
             "the layer did not learn the area a retargeted position measures in");
}

void TestItemIndex::aDataExtentDoesNotBuildATransform()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    auto item = plot.add<CountingLine>();
    CountingSystem system(plot.axisRect(), plot.xAxis, plot.yAxis);
    item->start->setSystem(QCPHandle<QCPCoordinateSystem>(&system));
    item->end->setSystem(QCPHandle<QCPCoordinateSystem>(&system));
    item->start->set(QCP::Data { 1, 2 });
    item->end->set(QCP::Data { 3, 4 });

    system.mCalls = 0;
    const auto extent = static_cast<const QCPItem*>(item)->indexExtent();
    QVERIFY2(!extent, "a user item's extent comes from its own positions, not the index");
    QCOMPARE(system.mCalls, 0);
}

void TestItemIndex::anItemWithAPixelOffsetEndIsNotCulled()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);

    // A callout whose data point is panned past the right edge: only the offset end of the line is
    // still in the viewport, and the index must not cull what the frame draws.
    auto line = plot.add<QCPItemLine>();
    line->setPen(QPen(Qt::black, 4));
    const double offScreenKey = 12.0;
    line->start->set(QCP::Data { offScreenKey, 5.0 });
    line->end->set(QCP::Data { offScreenKey, 5.0 });
    // The axes map a coordinate to a pixel only once the layout has placed their rect.
    plot.replot(QCustomPlot::rpImmediateRefresh);
    const double offset = plot.xAxis->coordToPixel(2.0) - plot.xAxis->coordToPixel(offScreenKey);
    line->end->set(QCP::Data { offScreenKey, 5.0 } + QCP::PixelOffset { offset, 0.0 });
    plot.replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    const QPointF drawnAt(plot.xAxis->coordToPixel(5.0), plot.yAxis->coordToPixel(5.0));
    const QColor pixel = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().pixelColor(drawnAt.toPoint());
    QVERIFY2(pixel.lightness() < 120,
             qPrintable(QStringLiteral("the line is not drawn where its offset end is: %1,%2,%3")
                            .arg(pixel.red())
                            .arg(pixel.green())
                            .arg(pixel.blue())));

    // The same box filters clicks: the visible part of the line answers a click on it.
    const QList<QCPLayerable*> hits = plot.layerableListAt(drawnAt, true);
    QVERIFY2(hits.contains(line), "a click on the visible part of the line missed it");
}
