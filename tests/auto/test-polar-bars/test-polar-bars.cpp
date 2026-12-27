#include "test-polar-bars.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "painting/draw-commands.h"
#include "polar/angularaxis.h"
#include "polar/polar-area.h"
#include "polar/radialaxis.h"
#include "plottables/plottable-polarbars.h"
#include "qcustomplot.h"

#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <vector>

using qcp::detail::Internals;

namespace
{
QCPPolarArea* makeArea(QCustomPlot& plot)
{
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QCP_CHECK(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)),
              "the plot cannot take the polar area");
    plot.resize(400, 300);
    plot.replot();
    for (int i = 0; i < 10 && plot.isReplotQueued(); ++i)
        QCoreApplication::processEvents();
    return area;
}

std::vector<std::vector<QPointF>> recordedPolygons(const QCPDrawnCore& core)
{
    std::vector<std::vector<QPointF>> polygons;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(core).commands)
        if (const auto* polygon = std::get_if<qcp::PolygonCmd>(&command))
        {
            std::vector<QPointF> points;
            for (const QCP::Position& position : polygon->points)
                if (const auto* data = std::get_if<QCP::Data>(&position))
                    points.emplace_back(data->x, data->y);
            polygons.push_back(std::move(points));
        }
    return polygons;
}

QColor pixelAt(QCustomPlot& plot, QPointF pos)
{
    return QColor(plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().pixel(pos.toPoint()));
}
} // namespace

void TestPolarBars::init()
{
    mPlot = new QCustomPlot;
    mArea = makeArea(*mPlot);
    mArea->angularAxis()->setRange(0, 360);
    mArea->radialAxis()->setRange(0, 2);
}

void TestPolarBars::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mArea = nullptr;
    mBars = nullptr;
}

void TestPolarBars::recordedWedgesAreDataPolygons()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0, 90.0 },
                                 std::vector<double> { 1.0, 0.5 }, { .width = 30.0 });
    QVERIFY(bars);
    mBars = bars.get();
    mPlot->replot();
    const auto polygons = recordedPolygons(mBars->mCore);
    QCOMPARE(polygons.size(), std::size_t(2));
    QCOMPARE(polygons[0].size(), std::size_t(32));
    std::vector<double> angles;
    for (const QPointF& point : polygons[0])
    {
        QVERIFY(point.y() >= 0.0 && point.y() <= 1.0);
        angles.push_back(point.x());
    }
    std::sort(angles.begin(), angles.end());
    angles.erase(std::unique(angles.begin(), angles.end(), [](double a, double b)
                             { return std::abs(a - b) < 1e-9; }),
                 angles.end());
    for (std::size_t i = 1; i < angles.size(); ++i)
        QVERIFY(angles[i] - angles[i - 1] <= 2.0 + 1e-6);
}

void TestPolarBars::fullTurnBarIsARing()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                                 { .width = 360.0, .base = 0.4 });
    QVERIFY(bars);
    mBars = bars.get();
    mPlot->replot();
    const auto polygons = recordedPolygons(mBars->mCore);
    QCOMPARE(polygons.size(), std::size_t(1));
    std::vector<double> angles;
    double minimumRadius = 2.0, maximumRadius = 0.0;
    for (const QPointF& point : polygons[0])
    {
        minimumRadius = std::min(minimumRadius, point.y());
        maximumRadius = std::max(maximumRadius, point.y());
        angles.push_back(point.x());
    }
    QCOMPARE(minimumRadius, 0.4);
    QCOMPARE(maximumRadius, 1.0);
    std::sort(angles.begin(), angles.end());
    angles.erase(std::unique(angles.begin(), angles.end(), [](double a, double b)
                             { return std::abs(a - b) < 1e-9; }),
                 angles.end());
    QVERIFY(angles.size() >= std::size_t(181));
    QVERIFY(std::abs((angles.back() - angles.front()) - 360.0) < 1e-6);
    for (std::size_t i = 1; i < angles.size(); ++i)
        QVERIFY(angles[i] - angles[i - 1] <= 2.0 + 1e-6);
}

void TestPolarBars::negativeValuesUseTheBase()
{
    mArea->radialAxis()->setRange(-2, 2);
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { -1.0 },
                                 { .width = 60.0, .base = 0.0 });
    QVERIFY(bars);
    mBars = bars.get();
    mPlot->replot();
    const auto polygons = recordedPolygons(mBars->mCore);
    QCOMPARE(polygons.size(), std::size_t(1));
    double lowest = 1.0, highest = -1.0;
    for (const QPointF& point : polygons[0])
    {
        lowest = std::min(lowest, point.y());
        highest = std::max(highest, point.y());
    }
    QVERIFY(lowest <= -1.0 + 1e-9);
    QVERIFY(highest >= 0.0 - 1e-9);
}

void TestPolarBars::outOfRangeBarIsCutAtTheDisc()
{
    mArea->radialAxis()->setRange(0, 1);
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 3.0 },
                                 { .width = 90.0, .base = 0.2, .brush = QColor(Qt::red) });
    QVERIFY(bars);
    mBars = bars.get();
    mPlot->replot();
    QCOMPARE(pixelAt(*mPlot, mBars->coordsToPixels(5.0, 0.9)), QColor(Qt::red));
    QVERIFY(pixelAt(*mPlot, mBars->coordsToPixels(5.0, 0.05)) != QColor(Qt::red));
    QVERIFY(pixelAt(*mPlot, mBars->coordsToPixels(5.0, 1.2)) != QColor(Qt::red));
}

void TestPolarBars::clickSelectsTheWedgeNotItsBox()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                                 { .width = 60.0, .base = 0.5, .brush = QColor(Qt::red) });
    QVERIFY(bars);
    mBars = bars.get();
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot();
    const QPoint outsideBoxPoint = mBars->coordsToPixels(48.0, 0.65).toPoint();
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, outsideBoxPoint);
    QVERIFY(!mBars->selected());
    const QPointF wedgePoint = mBars->coordsToPixels(0.0, 0.75);
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, wedgePoint.toPoint());
    QVERIFY(mBars->selected());
    QVERIFY(mBars->selection().contains(0));
}

void TestPolarBars::rectangleSelectsRowsInTheRect()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0, 180.0 },
                                 std::vector<double> { 1.0, 1.0 }, { .width = 40.0 });
    QVERIFY(bars);
    mBars = bars.get();
    mPlot->replot();
    mPlot->replot();
    const QPointF inTheFirst = mBars->coordsToPixels(0.0, 0.5);
    const QRectF rect(inTheFirst - QPointF(5, 5), QSizeF(10, 10));
    const QCPDataSelection selection = mBars->interface1D()->selectTestRect(rect, false);
    QVERIFY(selection.contains(0));
    QVERIFY(!selection.contains(1));
}

void TestPolarBars::rangesSkipBadRows()
{
    const auto bars = mArea->bar(
        std::vector<double> { 0.0, 10.0, 20.0 }, std::vector<double> { 1.0,
                                                                       std::numeric_limits<double>::quiet_NaN(),
                                                                       0.5 },
        { .width = 4.0 });
    QVERIFY(bars);
    mBars = bars.get();
    bool found = false;
    QCOMPARE(mBars->getKeyRange(found), QCPRange(-2, 22));
    QVERIFY(found);
    QCOMPARE(mBars->getValueRange(found), QCPRange(0, 1)); // from the base
    QVERIFY(found);
}

void TestPolarBars::oneBarHasItsGeometryRange()
{
    const auto bars = mArea->bar(std::vector<double> { 5.0 }, std::vector<double> { 2.0 },
                                 { .width = 10.0, .base = 1.0 });
    QVERIFY(bars);
    mBars = bars.get();
    bool found = false;
    QCOMPARE(mBars->getKeyRange(found), QCPRange(0, 10));
    QVERIFY(found);
    QCOMPARE(mBars->getValueRange(found), QCPRange(1, 2));
    QVERIFY(found);
    mBars->setData(QVector<double> {}, QVector<double> {}, QVector<double> {},
                   QVector<double> {});
    (void)mBars->getKeyRange(found);
    QVERIFY(!found);
    (void)mBars->getValueRange(found);
    QVERIFY(!found);
}

void TestPolarBars::logRadialRangeStaysPositive()
{
    mArea->radialAxis()->setRange(1, 100);
    mArea->radialAxis()->setScale(QCPScale::log());
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 10.0 },
                                 { .width = 10.0, .base = 1.0 });
    QVERIFY(bars);
    mBars = bars.get();
    bool found = false;
    const QCPRange values = mBars->getValueRange(found, QCP::sdPositive);
    QVERIFY(found);
    QCOMPARE(values, QCPRange(1, 10));
    mPlot->replot();
}

void TestPolarBars::legendHasARow()
{
    mPlot->legend = new QCPLegend; // the first one went with the axis rect
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, mPlot->legend));
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                                 { .width = 20.0, .name = QStringLiteral("bars") });
    QVERIFY(bars);
    mBars = bars.get();
    QCPLegend* legend = mPlot->legend.get();
    bool found = false;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPPlottableLegendItem*>(legend->item(i));
            item && item->plottable().get() == mBars)
            found = true;
    QVERIFY(found);
}

void TestPolarBars::feedReplacesRows()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0, 90.0 },
                                 std::vector<double> { 1.0, 0.5 }, { .width = 20.0 });
    QVERIFY(bars);
    mBars = bars.get();
    const QCPPolarBarsFeed feed = mBars->feed();
    feed.setData(std::vector<double> { 10.0, 20.0, 30.0 },
                 std::vector<double> { 0.5, 0.6, 0.7 }, std::vector<double> { 5.0, 5.0, 5.0 },
                 std::vector<double> { 0.1, 0.1, 0.1 });
    QCOMPARE(mBars->dataCount(), 2);
    QCoreApplication::processEvents();
    QCOMPARE(mBars->dataCount(), 3);
    QCOMPARE(mBars->at(1).radius, 0.6);
    QCOMPARE(mBars->at(2).width, 5.0);
}

void TestPolarBars::setDataReplacesRows()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                                 { .width = 20.0 });
    QVERIFY(bars);
    mBars = bars.get();
    mBars->setData(QVector<double> { 0.0, 45.0 }, QVector<double> { 1.0, 0.5 },
                   QVector<double> { 10.0, 10.0 }, QVector<double> { 0.0, 0.2 });
    QCOMPARE(mBars->dataCount(), 2);
    QCOMPARE(mBars->at(1).base, 0.2);
    mBars->setData(QVector<double> {}, QVector<double> {}, QVector<double> {},
                   QVector<double> {});
    QCOMPARE(mBars->dataCount(), 0);
}

void TestPolarBars::aRotationKeepsTheRecording()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0, 90.0 },
                                 std::vector<double> { 1.0, 0.5 }, { .width = 20.0 });
    QVERIFY(bars);
    mBars = bars.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mBars->mCore.recordingCount();
    mArea->angularAxis()->setAngle(QCP::Degrees { 30 });
    mPlot->replot();
    QCOMPARE(mBars->mCore.recordingCount(), recorded);
}

void TestPolarBars::mismatchedDataIsRefusedAndChangesNothing()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0, 90.0 },
                                 std::vector<double> { 1.0, 0.5 }, { .width = 20.0 });
    QVERIFY(bars);
    mBars = bars.get();
    const test_misuse::Scoped misuse;
    mBars->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 1.0 },
                   QVector<double> { 10.0, 10.0 }, QVector<double> { 0.0, 0.0 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mBars->dataCount(), 2);
    QCOMPARE(mBars->at(0).radius, 1.0);
}

void TestPolarBars::mismatchedShortcutIsRefused()
{
    const test_misuse::Scoped misuse;
    const int before = mPlot->plottableCount();
    const auto bars = mArea->bar(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 1.0 });
    QVERIFY(!bars);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mPlot->plottableCount(), before);
}

void TestPolarBars::invalidOptionsAreRefused()
{
    const test_misuse::Scoped misuse;
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                                 { .width = -1.0 });
    QVERIFY(!bars);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

void TestPolarBars::ringOutlineDrawsNoSeam()
{
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                                 { .width = 360.0, .base = 0.4, .pen = QPen(Qt::red, 4),
                                   .brush = QColor(Qt::white) });
    QVERIFY(bars);
    mBars = bars.get();
    mPlot->replot();
    const auto isRed = [](const QColor& colour)
    { return colour.red() > 170 && colour.green() < 100 && colour.blue() < 100; };
    for (double angle : { 0.0, 45.0, 90.0, 135.0, 180.0, 225.0, 270.0, 315.0 })
        for (double radius : { 0.55, 0.7, 0.85 })
        {
            const QPointF point = mArea->angularAxis()->coordToPixel(angle, radius);
            const QColor pixel = pixelAt(*mPlot, point);
            QVERIFY2(!isRed(pixel),
                     qPrintable(QStringLiteral("pen seam pixel at angle %1 radius %2: %3")
                                    .arg(angle)
                                    .arg(radius)
                                    .arg(pixel.name())));
        }
    bool sawOutline = false;
    const QPointF outer = mArea->angularAxis()->coordToPixel(90.0, 1.0);
    for (int dx = -2; dx <= 2 && !sawOutline; ++dx)
        for (int dy = -2; dy <= 2 && !sawOutline; ++dy)
            if (isRed(pixelAt(*mPlot, outer + QPointF(dx, dy))))
                sawOutline = true;
    QVERIFY(sawOutline);
}

void TestPolarBars::theAngularRangeSaysWhatAFullRingIs()
{
    mArea->angularAxis()->setRange(0, 2.0 * M_PI);
    const auto bars = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                                 { .width = 30.0, .base = 0.4 });
    QVERIFY(bars);
    mPlot->replot();
    QVERIFY(recordedPolygons(bars->mCore).at(0).size() > 200); // a ring
    mArea->angularAxis()->setRange(0, 360);
    mPlot->replot();
    const auto polygons = recordedPolygons(bars->mCore);
    QCOMPARE(polygons.size(), std::size_t(1));
    const auto [low, high] = std::ranges::minmax(polygons[0] | std::views::transform(&QPointF::x));
    QCOMPARE(high - low, 30.0);
}

void TestPolarBars::aBarPartlyInTheKeyRangeCounts()
{
    const auto bars = mArea->bar(std::vector<double> { 95.0, 200.0 }, std::vector<double> { 10.0, 20.0 },
                                 { .width = 30.0 }); // the first spans 80 to 110
    QVERIFY(bars);
    mBars = bars.get();
    bool found = false;
    QCOMPARE(mBars->getValueRange(found, QCP::sdBoth, QCPRange(100, 120)), QCPRange(0, 10));
    QVERIFY(found);
    (void)mBars->getValueRange(found, QCP::sdBoth, QCPRange(111, 120));
    QVERIFY(!found);
}

void TestPolarBars::aBarAcrossTheStartOfTheTurnCounts()
{
    mArea->angularAxis()->setRange(0, 360);
    const auto bars = mArea->bar(std::vector<double> { 350.0 }, std::vector<double> { 10.0 }, { .width = 30.0 });
    QVERIFY(bars);
    mBars = bars.get();
    bool found = false;
    QCOMPARE(mBars->getValueRange(found, QCP::sdBoth, QCPRange(0, 20)), QCPRange(0, 10)); // drawn from 335 to 5
    QVERIFY(found);
    (void)mBars->getValueRange(found, QCP::sdBoth, QCPRange(6, 20));
    QVERIFY(!found);
    const auto ring = mArea->bar(std::vector<double> { 0.0 }, std::vector<double> { 7.0 }, { .width = 360.0 });
    QCOMPARE(ring->getValueRange(found, QCP::sdBoth, QCPRange(200, 210)), QCPRange(0, 7));
    QVERIFY(found);
}
