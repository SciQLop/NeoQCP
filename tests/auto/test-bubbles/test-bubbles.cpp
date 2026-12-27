#include "test-bubbles.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "polar/polar-area.h"
#include "qcustomplot.h"

#include <painting/draw-commands.h>

#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <limits>
#include <variant>
#include <vector>

using qcp::detail::Internals;

namespace
{
QCPHandle<QCPBubbles> bubbleSample(QCPAxisRect* rect)
{
    return rect->bubbles(std::vector<double> { 0, 1, 2 }, std::vector<double> { 1, 2, 1 },
                         std::vector<double> { 1, 4, 9 },
                         { .values = std::vector<double> { 0, 1, 2 },
                           .diameters = { QCP::PixelLength { 4.0 }, QCP::PixelLength { 40.0 } },
                           .name = QStringLiteral("bubbles") });
}
} // namespace

void TestBubbles::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(-1, 3);
    mPlot->yAxis->setRange(0, 3);
}

void TestBubbles::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mBubbles = nullptr;
}

void TestBubbles::recordedDiscsGoBigToSmall()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    mPlot->replot();
    std::vector<double> radii;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mBubbles->mCore).commands)
        if (const auto* circle = std::get_if<qcp::CircleCmd>(&command))
        {
            radii.push_back(circle->radius);
            const auto& centre = std::get<QCP::Data>(circle->centre);
            QVERIFY(centre.x >= 0.0 && centre.x <= 2.0);
        }
    QCOMPARE(radii.size(), std::size_t(3));
    QVERIFY(std::is_sorted(radii.begin(), radii.end(), std::greater<>()));
    QCOMPARE(radii.front(), 20.0);
    QCOMPARE(radii.back(), 2.0);
}

void TestBubbles::recordedColoursFollowTheValues()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    bool found = false;
    QCOMPARE(mBubbles->colorDataBounds(found), QCPRange(0, 2));
    QVERIFY(found);
    mPlot->replot();
    QCPColorGradient gradient = mBubbles->gradient();
    const QColor low = QColor::fromRgba(
        qUnpremultiply(gradient.color(0.0, mBubbles->dataRange(), mBubbles->dataScale())));
    const QColor high = QColor::fromRgba(
        qUnpremultiply(gradient.color(2.0, mBubbles->dataRange(), mBubbles->dataScale())));
    QVERIFY(low != high);
    bool sawLow = false, sawHigh = false;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mBubbles->mCore).commands)
        if (const auto* circle = std::get_if<qcp::CircleCmd>(&command))
        {
            sawLow = sawLow || circle->brush.color() == low;
            sawHigh = sawHigh || circle->brush.color() == high;
        }
    QVERIFY(sawLow);
    QVERIFY(sawHigh);
}

void TestBubbles::areaGrowsWithSize()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    QCOMPARE(mBubbles->sizeRange(), QCPRange(1, 9));
    QCOMPARE(mBubbles->diameterForSize(1), 4.0);
    QCOMPARE(mBubbles->diameterForSize(9), 40.0);
    const double areaMid = 0.5 * (4.0 * 4.0 + 40.0 * 40.0);
    QVERIFY(std::abs(mBubbles->diameterForSize(5) * mBubbles->diameterForSize(5) - areaMid) < 1e-9);
}

void TestBubbles::sizeRangeCanBeFixed()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    mBubbles->setSizeRange(0, 100);
    QCOMPARE(mBubbles->sizeRange(), QCPRange(0, 100));
    QCOMPARE(mBubbles->diameterForSize(0), 4.0);
    QCOMPARE(mBubbles->diameterForSize(100), 40.0);
    const double areaMid = 0.5 * (4.0 * 4.0 + 40.0 * 40.0);
    QVERIFY(std::abs(mBubbles->diameterForSize(50) * mBubbles->diameterForSize(50) - areaMid) < 1e-9);
}

void TestBubbles::clickSelectsTheSmallBubbleOnTop()
{
    mBubbles = mPlot->axisRect()
                   ->bubbles(std::vector<double> { 0.5, 0.5 }, std::vector<double> { 1.0, 1.0 },
                             std::vector<double> { 9.0, 1.0 },
                             { .diameters = { QCP::PixelLength { 4.0 }, QCP::PixelLength { 40.0 } } })
                   .get();
    QVERIFY(mBubbles);
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot();
    const QPointF pixel = mBubbles->coordsToPixels(0.5, 1.0);
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, pixel.toPoint());
    QVERIFY(mBubbles->selected());
    QVERIFY(mBubbles->selection().contains(1));
}

void TestBubbles::rectangleSelectsRowsInTheRect()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    mPlot->replot();
    const QPointF topLeft = mBubbles->coordsToPixels(0.9, 2.4);
    const QPointF bottomRight = mBubbles->coordsToPixels(1.1, 1.6);
    const QCPDataSelection selection
        = mBubbles->interface1D()->selectTestRect(QRectF(topLeft, bottomRight), false);
    QVERIFY(selection.contains(1));
    QVERIFY(!selection.contains(0));
}

void TestBubbles::rangesCoverTheDrawableBubbles()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    bool found = false;
    QCOMPARE(mBubbles->getKeyRange(found), QCPRange(0, 2));
    QVERIFY(found);
    QCOMPARE(mBubbles->getValueRange(found), QCPRange(1, 2));
    QVERIFY(found);
}

void TestBubbles::nanSizeIsIgnored()
{
    mBubbles = mPlot->axisRect()
                   ->bubbles(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 1.0, 2.0 },
                             std::vector<double> { 1.0, std::nan("") })
                   .get();
    QVERIFY(mBubbles);
    bool found = false;
    QCOMPARE(mBubbles->getKeyRange(found), QCPRange(0, 0));
    QVERIFY(found);
    QCOMPARE(mBubbles->getValueRange(found), QCPRange(1, 1));
    QVERIFY(found);
    mPlot->replot();
}

void TestBubbles::emptyDataHasNoRange()
{
    mBubbles = mPlot->axisRect()
                   ->bubbles(std::vector<double> { }, std::vector<double> { },
                             std::vector<double> { })
                   .get();
    QVERIFY(mBubbles);
    bool found = true;
    (void)mBubbles->getKeyRange(found);
    QVERIFY(!found);
    found = true;
    (void)mBubbles->getValueRange(found);
    QVERIFY(!found);
}

void TestBubbles::oneBubbleHasItsPointRange()
{
    mBubbles = mPlot->axisRect()
                   ->bubbles(std::vector<double> { 1.0 }, std::vector<double> { 2.0 },
                             std::vector<double> { 5.0 })
                   .get();
    QVERIFY(mBubbles);
    bool found = false;
    QCOMPARE(mBubbles->getKeyRange(found), QCPRange(1, 1));
    QVERIFY(found);
    QCOMPARE(mBubbles->getValueRange(found), QCPRange(2, 2));
    QVERIFY(found);
    mPlot->replot();
}

void TestBubbles::logAxisRangeStaysPositive()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(0.1, 100);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(0.1, 100);
    mBubbles = mPlot->axisRect()
                   ->bubbles(std::vector<double> { 1.0, 10.0 }, std::vector<double> { 2.0, 20.0 },
                             std::vector<double> { 1.0, 2.0 })
                   .get();
    QVERIFY(mBubbles);
    bool found = false;
    const QCPRange keys = mBubbles->getKeyRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(keys.lower > 0.0);
    const QCPRange values = mBubbles->getValueRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(values.lower > 0.0);
    mPlot->replot();
}

void TestBubbles::legendSizeRowsFollowTheMapping()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    QCPLegend* legend = mPlot->legend.get();
    legend->addSizes(bubbles, { 1.0, 9.0 });
    std::vector<QCPBubbleSizeLegendItem*> rows;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPBubbleSizeLegendItem*>(legend->item(i));
            item && item->bubbles().get() == mBubbles)
            rows.push_back(item);
    QCOMPARE(rows.size(), std::size_t(2));
    QCOMPARE(rows[0]->diameter().px, 4.0);
    QCOMPARE(rows[1]->diameter().px, 40.0);
    mBubbles->setSizeRange(0, 100);
    QCOMPARE(rows[0]->diameter().px, mBubbles->diameterForSize(1.0));
    QVERIFY(rows[0]->diameter().px < 40.0);
    mBubbles->setDiameters(QCP::PixelLength { 8.0 }, QCP::PixelLength { 40.0 });
    QVERIFY(rows[0]->diameter().px >= 8.0);
}

void TestBubbles::legendSizeRowsAreReplaced()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    QCPLegend* legend = mPlot->legend.get();
    legend->addSizes(bubbles, { 1.0, 9.0 });
    legend->addSizes(bubbles, { 4.0 });
    int count = 0;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPBubbleSizeLegendItem*>(legend->item(i));
            item && item->bubbles().get() == mBubbles)
            ++count;
    QCOMPARE(count, 1);
}

void TestBubbles::anotherLegendRowsFollowTheMapping()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    auto second = std::make_unique<QCPLegend>();
    QCPLegend* extra = second.get();
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::move(second)));
    extra->addSizes(QCPHandle<QCPBubbles>(mBubbles), { 1.0, 9.0 });
    std::vector<QCPBubbleSizeLegendItem*> rows;
    for (int i = 0; i < extra->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPBubbleSizeLegendItem*>(extra->item(i));
            item && item->bubbles().get() == mBubbles)
            rows.push_back(item);
    QCOMPARE(rows.size(), std::size_t(2));
    mBubbles->setSizeRange(0, 100);
    QCOMPARE(rows[0]->diameter().px, mBubbles->diameterForSize(1.0));
    mBubbles->setDiameters(QCP::PixelLength { 8.0 }, QCP::PixelLength { 40.0 });
    QVERIFY(rows[0]->diameter().px >= 8.0);
}

void TestBubbles::legendRowsFollowAddedRows()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    QCPLegend* legend = mPlot->legend.get();
    legend->addSizes(QCPHandle<QCPBubbles>(mBubbles), { 1.0, 9.0 });
    QCPBubbleSizeLegendItem* row = nullptr;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPBubbleSizeLegendItem*>(legend->item(i));
            item && item->bubbles().get() == mBubbles && item->size() == 9.0)
            row = item;
    QVERIFY(row);
    QCOMPARE(row->diameter().px, 40.0);
    mBubbles->addData(90.0, 1.0, 99.0, 0.0);
    QCOMPARE(row->diameter().px, mBubbles->diameterForSize(9.0));
    QVERIFY(row->diameter().px < 40.0);
}

void TestBubbles::bubbleReachingIntoTheViewFromOutside()
{
    mBubbles = mPlot->axisRect()
                   ->bubbles(std::vector<double> { 3.1 }, std::vector<double> { 1.0 },
                             std::vector<double> { 1.0 },
                             { .diameters = { QCP::PixelLength { 4.0 },
                                              QCP::PixelLength { 40.0 } } })
                   .get();
    QVERIFY(mBubbles);
    mPlot->replot();
    int circles = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mBubbles->mCore).commands)
        circles += std::holds_alternative<qcp::CircleCmd>(command);
    QCOMPARE(circles, 1);
}

void TestBubbles::feedReplacesRows()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    const QCPBubblesFeed feed = mBubbles->feed();
    feed.setData(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 1.0, 2.0 },
                 std::vector<double> { 2.0, 3.0 }, std::vector<double> { 0.5, 0.5 });
    QCOMPARE(mBubbles->dataCount(), 3);
    QCoreApplication::processEvents();
    QCOMPARE(mBubbles->dataCount(), 2);
    QCOMPARE(mBubbles->at(1).size, 3.0);
}

void TestBubbles::setDataReplacesRows()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    mBubbles->setData(std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                      std::vector<double> { 2.0 }, std::vector<double> { 3.0 });
    QCOMPARE(mBubbles->dataCount(), 1);
    QCOMPARE(mBubbles->at(0).color, 3.0);
    mBubbles->setData(std::vector<double> { }, std::vector<double> { }, std::vector<double> { });
    QCOMPARE(mBubbles->dataCount(), 0);
}

void TestBubbles::aPanKeepsTheRecording()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mBubbles->mCore.recordingCount();
    mPlot->xAxis->setRange(-0.9, 3.1);
    mPlot->replot();
    QCOMPARE(mBubbles->mCore.recordingCount(), recorded);
}

void TestBubbles::mismatchedDataIsRefusedAndChangesNothing()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    const test_misuse::Scoped misuse;
    mBubbles->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0, 2.0 },
                      QVector<double> { 3.0 }, QVector<double> { 0.0, 0.0 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mBubbles->dataCount(), 3);
    QCOMPARE(mBubbles->at(0).size, 1.0);
}

void TestBubbles::mismatchedShortcutColumnsAreRefused()
{
    const test_misuse::Scoped misuse;
    const int before = mPlot->plottableCount();
    const auto bubbles = mPlot->axisRect()->bubbles(
        std::vector<double> { 0.0, 1.0 }, std::vector<double> { 1.0 },
        std::vector<double> { 1.0, 2.0 });
    QVERIFY(!bubbles);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mPlot->plottableCount(), before);
}

void TestBubbles::invalidSizeRangeIsRefused()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    const test_misuse::Scoped misuse;
    mBubbles->setSizeRange(10, 1);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mBubbles->sizeRange(), QCPRange(1, 9));
}

void TestBubbles::bubblesOnAPolarArea()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    const auto bubbles = area->bubbles(std::vector<double> { 0.0, 1.0 },
                                       std::vector<double> { 0.5, 1.0 },
                                       std::vector<double> { 1.0, 4.0 },
                                       { .values = std::vector<double> { 1.0, 2.0 } });
    QVERIFY(bubbles);
    QCOMPARE(bubbles->dataCount(), 2);
    plot.replot();
    int discs = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(bubbles->mCore).commands)
        discs += std::holds_alternative<qcp::CircleCmd>(command);
    QCOMPARE(discs, 2);
}

void TestBubbles::bubbleBesideALogViewIsDrawn()
{
    for (const double sign : { 1.0, -1.0 })
    {
        QCustomPlot plot;
        plot.resize(400, 300);
        plot.xAxis->setScale(QCPScale::log());
        plot.yAxis->setRange(0, 2);
        plot.xAxis->setRange(QCPRange(sign * 1.0, sign * 10.0));
        plot.replot();
        // Just outside the window a recording is made for, by less than the radius of the disc.
        const double pixels = qcpKeyPixelsPerScaleUnit(plot.xAxis);
        const double edge = 2.0; // the window: one view, here a decade, on each side
        const double key = sign * std::pow(10.0, edge + 20.0 / pixels);
        const auto bubbles = plot.axisRect()->bubbles(std::vector<double> { key }, std::vector<double> { 1.0 },
                                                      std::vector<double> { 1.0 });
        QVERIFY(bubbles);
        bubbles->setDiameters(QCP::PixelLength { 60 }, QCP::PixelLength { 60 });
        plot.replot();
        int discs = 0;
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(bubbles->mCore).commands)
            discs += std::holds_alternative<qcp::CircleCmd>(command);
        QCOMPARE(discs, 1);
    }
}

void TestBubbles::onlyColouredBubblesShowAColourBar()
{
    const auto bubbles = mPlot->axisRect()->bubbles(std::vector<double> { 0, 1 }, std::vector<double> { 1, 2 },
                                                    std::vector<double> { 1, 4 });
    QVERIFY(bubbles);
    mPlot->replot();
    QVERIFY(!bubbles->colorScale());
    const auto bar = mPlot->axisRect()->colorScale(); // asking makes it
    mPlot->replot();
    QVERIFY(!bar->visible());
    bubbles->setData(QVector<double> { 0, 1 }, QVector<double> { 1, 2 }, QVector<double> { 1, 4 },
                     QVector<double> { 5, 6 });
    mPlot->replot();
    QVERIFY(bubbles->colorScale());
    QVERIFY(bubbles->colorScale()->visible());
    bubbles->setData(QVector<double> { 0, 1 }, QVector<double> { 1, 2 }, QVector<double> { 1, 4 });
    mPlot->replot();
    QVERIFY(!mPlot->axisRect()->colorScale()->visible());
}

void TestBubbles::bubblesWithoutColoursFollowTheSharedScale()
{
    const QVector<double> x { 0, 1 }, y { 1, 2 }, sizes { 1, 4 };
    const auto bubbles = mPlot->axisRect()->bubbles(x, y, sizes, { .values = std::vector<double> { 5, 6 } });
    QVERIFY(bubbles);
    bubbles->rescaleDataRange();
    bubbles->setData(x, y, sizes);
    mPlot->axisRect()->colorScale()->setDataRange(QCPRange(0, 100));
    bubbles->setData(x, y, sizes, QVector<double> { 5, 6 });
    QCOMPARE(bubbles->dataRange(), QCPRange(0, 100));
}

// The rows counted their margins twice: the clip cut the bottom of each disc.
void TestBubbles::legendDiscsAreWhole()
{
    const auto bubbles = bubbleSample(mPlot->axisRect());
    QVERIFY(bubbles);
    mBubbles = bubbles.get();
    mBubbles->setPen(QPen(Qt::red));
    QCPLegend* legend = mPlot->legend.get();
    legend->addSizes(bubbles, { 3.0, 5.0, 6.0, 7.0, 8.0, 9.0 });
    legend->setVisible(true);
    mPlot->replot();
    const QImage image = mPlot->toPixmap(QCPExportOptions { .scale = 2.0 }).toImage();
    for (int i = 0; i < legend->itemCount(); ++i)
    {
        const QRect at = legend->item(i)->rect();
        const QRect row(at.topLeft() * 2, at.size() * 2);
        int widest = 0, first = 0, last = 0;
        for (int y = row.top(); y <= row.bottom(); ++y)
        {
            int red = 0;
            for (int x = row.left(); x <= row.right(); ++x)
                red += image.pixelColor(x, y) == QColor(Qt::red);
            widest = std::max(widest, red);
            if (red > 0)
                last = red;
            if (first == 0)
                first = red;
        }
        QVERIFY(widest > 8);
        QVERIFY2(last == first,
                 qPrintable(QString("row %1: %2 wide at its top, %3 at its bottom").arg(i).arg(first).arg(last)));
    }
}
