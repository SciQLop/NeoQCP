#include "test-stacked-areas.h"

#include "../misuse-recorder.h"
#include "qcustomplot.h"

#include <painting/draw-commands.h>

#include <QCoreApplication>
#include <cmath>
#include <limits>
#include <set>
#include <variant>
#include <vector>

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
    for (const qcp::QCPDrawCommand& command : mStacked->mCore.recordedList().commands)
        if (const auto* polygon = std::get_if<qcp::PolygonCmd>(&command))
        {
            brushes.insert(polygon->brush.color().rgba());
            for (const QCP::Position& position : polygon->points)
                if (const auto* data = std::get_if<QCP::Data>(&position))
                {
                    sawData = true;
                    QVERIFY(data->x >= 0.0 && data->x <= 2.0);
                }
        }
    QVERIFY(sawData);
    QVERIFY(brushes.count(mStacked->columnColor(0).rgba()) == 1);
    QVERIFY(brushes.count(mStacked->columnColor(1).rgba()) == 1);
}

void TestStackedAreas::clickSelectsTheRowUnderThePointer()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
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

void TestStackedAreas::feedReplacesTheRows()
{
    const auto stacked = stackSample(mPlot->axisRect());
    QVERIFY(stacked);
    mStacked = stacked.get();
    const QCPStackedAreasFeed feed = mStacked->feed();
    feed.setData(std::vector<double> { 0, 1 },
                 std::vector<std::vector<double>> { { 4, 5 }, { 6, 7 } });
    QCOMPARE(mStacked->rowCount(), 0);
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
    bool found = false;
    QCOMPARE(mStacked->columnValueRange(0, found), QCPRange(1, 2));
    QVERIFY(found);
    QCOMPARE(mStacked->columnValueRange(1, found), QCPRange(1, 3));
}
