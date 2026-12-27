#include "test-stacked-areas.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "qcustomplot.h"

#include <painting/draw-commands.h>

#include <QCoreApplication>
#include <cmath>
#include <map>
#include <limits>
#include <set>
#include <variant>
#include <vector>

using qcp::detail::Internals;

namespace
{
std::vector<std::vector<double>> sampleColumns()
{
    return { { 1, 2, 1 }, { 2, 1, 3 } };
}

QCPHandle<QCPStackedAreas> stackSample(QCPAxisRect* rect)
{
    return rect->stack(std::vector<double> { 0, 1, 2 }, sampleColumns(),
                       { .names = { QStringLiteral("H"), QStringLiteral("He") } });
}
} // namespace

void TestStackedAreas::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(-1, 6);
}

void TestStackedAreas::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mStacked = nullptr;
}

void TestStackedAreas::recordedAreasCarryColumnColours()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    mPlot->replot();

    std::set<QRgb> brushes;
    bool sawData = false;
    int polygons = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mStacked->mCore).commands)
    {
        polygons += std::holds_alternative<qcp::PolygonCmd>(command);
        if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
        {
            brushes.insert(fill->brush.color().rgba());
            QVERIFY(fill->upper && fill->lower);
            QCOMPARE(fill->upper->size(), fill->lower->size());
            for (const QPointF& point : *fill->upper)
            {
                sawData = true;
                QVERIFY(point.x() >= 0.0 && point.x() <= 2.0);
            }
        }
    }
    QCOMPARE(polygons, 0);
    QVERIFY(sawData);
    QVERIFY(brushes.count(mStacked->columnColor(0).rgba()) == 1);
    QVERIFY(brushes.count(mStacked->columnColor(1).rgba()) == 1);
}

void TestStackedAreas::oneFillPerRunOfEqualLook()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    mPlot->replot();
    auto fillCount = [this]
    {
        mPlot->replot();
        int fills = 0;
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(mStacked->mCore).commands)
            fills += std::holds_alternative<qcp::FillBetweenCmd>(command);
        return fills;
    };
    QCOMPARE(fillCount(), 2);
    mStacked->selectionDecorator()->setBrush(QBrush(Qt::yellow));
    mStacked->setSelection(QCPDataSelection(QCPDataRange(0, 1)));
    QCOMPARE(fillCount(), 4);
    bool sawSelectedBrush = false;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mStacked->mCore).commands)
        if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
            sawSelectedBrush = sawSelectedBrush || fill->brush.color() == QColor(Qt::yellow);
    QVERIFY(sawSelectedBrush);
}

void TestStackedAreas::upperEdgePenIsDrawnOnlyWhenSet()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    mPlot->replot();
    auto lineCount = [this]
    {
        mPlot->replot();
        int lines = 0;
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(mStacked->mCore).commands)
            lines += std::holds_alternative<qcp::PolylineDataCmd>(command);
        return lines;
    };
    QCOMPARE(lineCount(), 0);
    mStacked->setPen(QPen(Qt::red, 2.0));
    QCOMPARE(lineCount(), 2);
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mStacked->mCore).commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
        {
            QCOMPARE(line->pen.color(), QColor(Qt::red));
            QVERIFY(line->points && line->points->size() >= 2);
        }
}

void TestStackedAreas::denseRowsAreReducedPerPixelColumn()
{
    const int n = 2000;
    std::vector<double> keys(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
        keys[static_cast<std::size_t>(i)] = 2.0 * i / (n - 1);
    std::vector<std::vector<double>> columns(1, std::vector<double>(keys.size()));
    for (int i = 0; i < n; ++i)
        columns[0][static_cast<std::size_t>(i)] = 1.0 + std::sin(0.1 * i);
    const auto stacked = mPlot->axisRect()->stack(keys, columns);
    QVERIFY(stacked);
    mStacked = stacked.get();
    mPlot->replot();
    const int width = mPlot->axisRect()->width();
    int fills = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mStacked->mCore).commands)
        if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
        {
            ++fills;
            QVERIFY(fill->upper && fill->lower);
            QCOMPARE(fill->upper->size(), fill->lower->size());
            QVERIFY(fill->upper->size() <= std::size_t(width) + 1); // a pixel column cut at each end
            for (std::size_t i = 0; i < fill->upper->size(); ++i)
                QVERIFY((*fill->upper)[i].y() >= (*fill->lower)[i].y());
        }
    QCOMPARE(fills, 1);
}

void TestStackedAreas::clickSelectsTheRowUnderThePointer()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot();
    const QPointF pixel = mStacked->coordsToPixels(0.5, 1.8);
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, pixel.toPoint());
    QVERIFY(mStacked->selected());
    QVERIFY(mStacked->selection().contains(0));
}

void TestStackedAreas::rectangleSelectsRowsByKey()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    mPlot->replot();
    const QPointF topLeft = mStacked->coordsToPixels(0.8, 2.5);
    const QPointF bottomRight = mStacked->coordsToPixels(1.2, 0.5);
    const QCPDataSelection selection
        = mStacked->interface1D()->selectTestRect(QRectF(topLeft, bottomRight), false);
    QVERIFY(selection.contains(1));
    QVERIFY(!selection.contains(0));
    QVERIFY(!selection.contains(2));
}

void TestStackedAreas::rangesCoverTheStack()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    bool found = false;
    QCOMPARE(mStacked->getKeyRange(found), QCPRange(0, 2));
    QVERIFY(found);
    const QCPRange values = mStacked->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(values.lower, 0.0);
    QCOMPARE(values.upper, 4.0);
}

void TestStackedAreas::nanCountsAsNothing()
{
    mStacked = mPlot->axisRect()
                   ->stack(std::vector<double> { 0, 1 },
                           std::vector<std::vector<double>> { { 1.0, std::nan("") },
                                                              { 2.0, 3.0 } })
                   .get();
    QVERIFY(mStacked);
    bool found = false;
    QCOMPARE(mStacked->getValueRange(found), QCPRange(0, 3));
    QVERIFY(found);
    QVERIFY(std::isnan(mStacked->valueAt(1, 0)));
}

void TestStackedAreas::emptyDataHasNoRange()
{
    mStacked = mPlot->axisRect()
                   ->stack(std::vector<double> { }, std::vector<std::vector<double>> { })
                   .get();
    QVERIFY(mStacked);
    bool found = true;
    (void)mStacked->getKeyRange(found);
    QVERIFY(!found);
    found = true;
    (void)mStacked->getValueRange(found);
    QVERIFY(!found);
}

void TestStackedAreas::oneRowHasItsStackRange()
{
    mStacked = mPlot->axisRect()
                   ->stack(std::vector<double> { 1.0 },
                           std::vector<std::vector<double>> { { 2.0 }, { 3.0 } })
                   .get();
    QVERIFY(mStacked);
    bool found = false;
    QCOMPARE(mStacked->getKeyRange(found), QCPRange(1, 1));
    QVERIFY(found);
    QCOMPARE(mStacked->getValueRange(found), QCPRange(0, 5));
    QVERIFY(found);
    mPlot->replot();
}

void TestStackedAreas::logAxisRangeStaysPositive()
{
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(0.1, 100);
    mStacked = stackSample(mPlot->axisRect()).get();
    QVERIFY(mStacked);
    bool found = false;
    const QCPRange positive = mStacked->getValueRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(positive.lower >= 0.0);
    QVERIFY(positive.upper > 0.0);
    mPlot->replot();
}

void TestStackedAreas::legendHasOneRowPerColumn()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    QCPLegend* legend = mPlot->legend.get();
    int rows = 0;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (const auto* item = qobject_cast<QCPStackedAreasLegendItem*>(legend->item(i));
            item && item->stackedAreas().get() == mStacked)
            ++rows;
    QCOMPARE(rows, 2);
    mStacked->removeFromLegend();
    rows = 0;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (qobject_cast<QCPStackedAreasLegendItem*>(legend->item(i)))
            ++rows;
    QCOMPARE(rows, 0);
    mStacked->addToLegend();
    rows = 0;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (const auto* item = qobject_cast<QCPStackedAreasLegendItem*>(legend->item(i));
            item && item->stackedAreas().get() == mStacked)
            ++rows;
    QCOMPARE(rows, 2);
}

void TestStackedAreas::replacingColumnsUpdatesTheLegend()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    mStacked->setData(std::vector<double> { 0, 1 },
                      std::vector<std::vector<double>> { { 1, 2 }, { 1, 1 }, { 2, 2 } });
    QCPLegend* legend = mPlot->legend.get();
    int rows = 0;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (const auto* item = qobject_cast<QCPStackedAreasLegendItem*>(legend->item(i));
            item && item->stackedAreas().get() == mStacked)
            ++rows;
    QCOMPARE(rows, 3);
}

void TestStackedAreas::anotherLegendFollowsTheColumns()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    auto second = std::make_unique<QCPLegend>();
    QCPLegend* extra = second.get();
    mPlot->plotLayout()->addElement(0, 1, std::move(second));
    mStacked->addToLegend(QCPHandle<QCPLegend>(extra));
    auto rowCount = [extra, this]
    {
        int rows = 0;
        for (int i = 0; i < extra->itemCount(); ++i)
            if (const auto* item = qobject_cast<QCPStackedAreasLegendItem*>(extra->item(i));
                item && item->stackedAreas().get() == mStacked)
                ++rows;
        return rows;
    };
    QCOMPARE(rowCount(), 2);
    mStacked->setData(std::vector<double> { 0, 1 },
                      std::vector<std::vector<double>> { { 1, 2 }, { 1, 1 }, { 2, 2 } });
    QCOMPARE(rowCount(), 3);
}

void TestStackedAreas::feedReplacesTheRows()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    const QCPStackedAreasFeed feed = mStacked->feed();
    feed.setData(std::vector<double> { 0, 1 },
                 std::vector<std::vector<double>> { { 4, 5 }, { 6, 7 } });
    QCOMPARE(mStacked->rowCount(), 3);
    QCoreApplication::processEvents();
    QCOMPARE(mStacked->rowCount(), 2);
    QCOMPARE(mStacked->valueAt(1, 1), 7.0);
}

void TestStackedAreas::aPanKeepsTheRecording()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mStacked->mCore.recordingCount();
    mPlot->xAxis->setRange(0.2, 2.2);
    mPlot->replot();
    QCOMPARE(mStacked->mCore.recordingCount(), recorded);
}

void TestStackedAreas::mismatchedColumnsAreRefusedAndChangeNothing()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    const test_misuse::Scoped misuse;
    mStacked->setData(std::vector<double> { 0, 1 },
                      std::vector<std::vector<double>> { { 1, 2 }, { 3 } });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mStacked->rowCount(), 3);
    QCOMPARE(mStacked->valueAt(0, 0), 1.0);
    mStacked->setData(std::vector<double> { std::nan("") },
                      std::vector<std::vector<double>> { { 1 } });
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
    QCOMPARE(mStacked->rowCount(), 3);
}

void TestStackedAreas::valueAtReturnsTheColumnsOwnValue()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    QCOMPARE(mStacked->valueAt(0, 0), 1.0);
    QCOMPARE(mStacked->valueAt(0, 1), 2.0);
    QCOMPARE(mStacked->interface1D()->dataValueRange(0), QCPRange(0, 3)); // the whole stack
    bool found = false;
    QCOMPARE(mStacked->columnValueRange(0, found), QCPRange(1, 2));
    QVERIFY(found);
    QCOMPARE(mStacked->columnValueRange(1, found), QCPRange(1, 3));
}

namespace
{
QCPHandle<QCPStackedAreas> denseStack(QCPAxisRect* rect)
{
    const int n = 60000; // 20 in each unit of the key
    std::vector<double> keys(std::size_t(n), 0.0);
    std::vector<std::vector<double>> columns(2, std::vector<double>(std::size_t(n), 0.0));
    for (int i = 0; i < n; ++i)
    {
        keys[std::size_t(i)] = i / 20.0;
        columns[0][std::size_t(i)] = 1.0 + std::sin(0.1 * i);
        columns[1][std::size_t(i)] = 1.0 + std::cos(0.37 * i);
    }
    return rect->stack(keys, columns);
}

std::map<double, std::pair<double, double>> firstEdges(const QCPDrawList& recording)
{
    std::map<double, std::pair<double, double>> edges;
    for (const qcp::QCPDrawCommand& command : recording.commands)
        if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
        {
            for (std::size_t i = 0; i < fill->upper->size(); ++i)
                edges[(*fill->upper)[i].x()] = { (*fill->upper)[i].y(), (*fill->lower)[i].y() };
            break;
        }
    return edges;
}
}

void TestStackedAreas::aPanKeepsTheDenseRecording()
{
    mPlot->xAxis->setRange(1000, 1500);
    mPlot->yAxis->setRange(0, 4);
    mStacked = denseStack(mPlot->axisRect()).get();
    QVERIFY(mStacked);
    mPlot->replot();
    mPlot->replot();
    const int recorded = mStacked->mCore.recordingCount();
    for (int step = 1; step <= 5; ++step)
    {
        mPlot->xAxis->setRange(1000 + step, 1500 + step);
        mPlot->replot();
    }
    QCOMPARE(mStacked->mCore.recordingCount(), recorded);
}

void TestStackedAreas::aNewWindowPutsTheSameRowsTogether()
{
    mPlot->xAxis->setRange(1000, 1500);
    mPlot->yAxis->setRange(0, 4);
    mStacked = denseStack(mPlot->axisRect()).get();
    QVERIFY(mStacked);
    mPlot->replot();
    const auto before = firstEdges(Internals::recordedList(mStacked->mCore));
    const int recorded = mStacked->mCore.recordingCount();
    mPlot->xAxis->setRange(1600, 2100);
    mPlot->replot();
    QVERIFY(mStacked->mCore.recordingCount() > recorded);
    const auto after = firstEdges(Internals::recordedList(mStacked->mCore));
    int shared = 0;
    for (const auto& [key, edges] : after)
    {
        // The first and the last column of a window can be cut.
        if (key < after.begin()->first + 5.0 || key > before.rbegin()->first - 5.0)
            continue;
        const auto found = before.find(key);
        QVERIFY(found != before.end());
        QCOMPARE(edges, found->second);
        ++shared;
    }
    QVERIFY(shared > 10);
}

void TestStackedAreas::areasWithoutDataKeepTheirLegendRow()
{
    mStacked = mPlot->axisRect()->add<QCPStackedAreas>().get();
    QVERIFY(mStacked);
    QCOMPARE(mStacked->legendRowsIn(mPlot->legend.get()).size(), 1);
    mStacked->setData(std::vector<double> { 0, 1, 2 }, sampleColumns());
    QCOMPARE(mStacked->legendRowsIn(mPlot->legend.get()).size(), 2);
    mStacked->setDataSource(std::shared_ptr<QCPDataSource> { });
    mStacked->setData(std::vector<double> { 0, 1, 2 }, sampleColumns());
    QCOMPARE(mStacked->legendRowsIn(mPlot->legend.get()).size(), 2);
}

void TestStackedAreas::aClickFollowsTheEdgeOnALogAxis()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1, 100);
    mPlot->yAxis->setRange(0, 10);
    const auto stacked = mPlot->axisRect()->stack(std::vector<double> { 1, 100 },
                                                  std::vector<std::vector<double>> { { 1, 9 } });
    QVERIFY(stacked);
    mPlot->replot();
    const double x = mPlot->xAxis->coordToPixel(10); // halfway on screen, where the edge is at 5
    QCOMPARE(stacked->hitTest(QCP::Pixels { x, mPlot->yAxis->coordToPixel(4) }, nullptr), 0.0);
    QVERIFY(!stacked->hitTest(QCP::Pixels { x, mPlot->yAxis->coordToPixel(7) }, nullptr));
}

void TestStackedAreas::pixelColumnsAreOnePixelOnEveryLogBase()
{
    mPlot->xAxis->setScale(QCPScale::log(2));
    mPlot->xAxis->setRange(1, 1024);
    std::vector<double> keys, values;
    for (int i = 0; i < 5000; ++i)
    {
        keys.push_back(std::exp2(10.0 * i / 4999.0));
        values.push_back(1.0 + i % 3);
    }
    const auto stacked = mPlot->axisRect()->stack(keys, std::vector<std::vector<double>> { values });
    QVERIFY(stacked);
    mPlot->replot();
    qsizetype points = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(stacked->mCore).commands)
        if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
            points += qsizetype(fill->upper->size());
    QVERIFY2(std::abs(double(points) - mPlot->axisRect()->width()) < 5.0,
             qPrintable(QString::number(points)));
}
