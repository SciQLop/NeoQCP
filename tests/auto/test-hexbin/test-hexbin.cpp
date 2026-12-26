#include "test-hexbin.h"

#include "../misuse-recorder.h"
#include "painting/draw-commands.h"
#include "plottables/plottable-hexbin.h"
#include "qcustomplot.h"

#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <vector>

namespace
{
void settle(QCustomPlot& plot, QCPHexbin* hexbin)
{
    for (int i = 0; i < 300; ++i)
    {
        plot.replot();
        QCoreApplication::processEvents();
        if (!hexbin || !hexbin->pipeline().isBusy())
            break;
        QTest::qWait(1);
    }
    plot.replot();
    QCoreApplication::processEvents();
}

QPolygonF inPixels(const QCPAxis& xAxis, const QCPAxis& yAxis, const QPolygonF& data)
{
    QPolygonF pixels;
    for (const QPointF& point : data)
        pixels << QPointF(xAxis.coordToPixel(point.x()), yAxis.coordToPixel(point.y()));
    return pixels;
}

std::vector<double> sideLengths(const QPolygonF& polygon)
{
    std::vector<double> lengths;
    for (int i = 0; i < polygon.size(); ++i)
    {
        const QPointF a = polygon.at(i);
        const QPointF b = polygon.at((i + 1) % polygon.size());
        lengths.push_back(QLineF(a, b).length());
    }
    return lengths;
}

bool insideOrOn(const QPolygonF& polygon, const QPointF& point)
{
    if (polygon.containsPoint(point, Qt::OddEvenFill))
        return true;
    for (int i = 0; i < polygon.size(); ++i)
    {
        const QLineF edge(polygon.at(i), polygon.at((i + 1) % polygon.size()));
        const QPointF a = edge.p1();
        const QPointF b = edge.p2();
        const double dx = b.x() - a.x();
        const double dy = b.y() - a.y();
        const double length2 = dx * dx + dy * dy;
        double t = 0.0;
        if (length2 > 0.0)
            t = qBound(0.0, ((point.x() - a.x()) * dx + (point.y() - a.y()) * dy) / length2, 1.0);
        const double distance = std::hypot(a.x() + t * dx - point.x(), a.y() + t * dy - point.y());
        if (distance < 1e-6)
            return true;
    }
    return false;
}
} // namespace

void TestHexbin::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
}

void TestHexbin::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mHexbin = nullptr;
}

void TestHexbin::binsFollowTheNearestCentre()
{
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> coordinate(0.2, 9.8);
    std::vector<double> x, y;
    for (int i = 0; i < 60; ++i)
    {
        x.push_back(coordinate(rng));
        y.push_back(coordinate(rng));
    }
    x.push_back(std::numeric_limits<double>::quiet_NaN());
    y.push_back(5.0);
    const auto hexbin = mPlot->axisRect()->hexbin(x, y, { .columns = 8 });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    settle(*mPlot, mHexbin);
    const auto* result = mHexbin->pipeline().result();
    QVERIFY(result);
    QVERIFY(!result->cells.empty());
    for (std::size_t i = 0; i + 1 < x.size(); ++i)
    {
        const QPointF point(mPlot->xAxis->coordToPixel(x[i]), mPlot->yAxis->coordToPixel(y[i]));
        const QCPHexbinCell* nearest = nullptr;
        double nearestDistance = std::numeric_limits<double>::infinity();
        for (const QCPHexbinCell& cell : result->cells)
        {
            const QPointF centre(mPlot->xAxis->coordToPixel(cell.centre.x()),
                                 mPlot->yAxis->coordToPixel(cell.centre.y()));
            const double distance = QLineF(centre, point).length();
            if (distance < nearestDistance)
            {
                nearestDistance = distance;
                nearest = &cell;
            }
        }
        QVERIFY(nearest);
        QVERIFY2(insideOrOn(inPixels(*mPlot->xAxis, *mPlot->yAxis, nearest->polygon), point),
                 qPrintable(QStringLiteral("point %1 does not fall in its nearest hexagon")
                                .arg(i)));
    }
}

void TestHexbin::countsAddUpToTheFinitePoints()
{
    std::mt19937 rng(11);
    std::uniform_real_distribution<double> coordinate(0.0, 10.0);
    std::vector<double> x, y;
    for (int i = 0; i < 120; ++i)
    {
        x.push_back(coordinate(rng));
        y.push_back(coordinate(rng));
    }
    x.insert(x.end(), { std::numeric_limits<double>::quiet_NaN(),
                        std::numeric_limits<double>::infinity() });
    y.insert(y.end(), { 1.0, 2.0 });
    const auto hexbin = mPlot->axisRect()->hexbin(x, y, { .columns = 12 });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    settle(*mPlot, mHexbin);
    const auto* result = mHexbin->pipeline().result();
    QVERIFY(result);
    double total = 0.0;
    for (const QCPHexbinCell& cell : result->cells)
        total += cell.count;
    QCOMPARE(total, 120.0);
}

void TestHexbin::thirdColumnGivesTheMean()
{
    std::vector<double> x, y, values;
    for (int i = 0; i < 4; ++i)
    {
        x.push_back(5.0 + 0.01 * i);
        y.push_back(5.0 - 0.01 * i);
        values.push_back(1.0 + 2.0 * i);
    }
    for (int i = 0; i < 2; ++i)
    {
        x.push_back(1.0 + 0.01 * i);
        y.push_back(1.0 - 0.01 * i);
        values.push_back(10.0 + 10.0 * i);
    }
    const auto hexbin = mPlot->axisRect()->hexbin(x, y,
                                                  { .columns = 8, .values = values });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    settle(*mPlot, mHexbin);
    const auto* result = mHexbin->pipeline().result();
    QVERIFY(result);
    QCOMPARE(result->cells.size(), std::size_t(2));
    double lowMean = 0.0, highMean = 0.0;
    for (const QCPHexbinCell& cell : result->cells)
    {
        if (cell.count == 4.0)
            lowMean = cell.value;
        if (cell.count == 2.0)
            highMean = cell.value;
    }
    QCOMPARE(lowMean, 4.0);
    QCOMPARE(highMean, 15.0);
    bool found = false;
    QCOMPARE(mHexbin->colorDataBounds(found), QCPRange(4, 15));
    QVERIFY(found);
}

void TestHexbin::hexagonsAreRegularOnScreenAndFixedAfterPan()
{
    std::mt19937 rng(13);
    std::uniform_real_distribution<double> coordinate(0.0, 10.0);
    std::vector<double> x, y;
    for (int i = 0; i < 80; ++i)
    {
        x.push_back(coordinate(rng));
        y.push_back(coordinate(rng));
    }
    const auto hexbin = mPlot->axisRect()->hexbin(x, y, { .columns = 8 });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    settle(*mPlot, mHexbin);
    const auto* result = mHexbin->pipeline().result();
    QVERIFY(result);
    QVERIFY(!result->cells.empty());
    for (const QCPHexbinCell& cell : result->cells)
    {
        const std::vector<double> lengths
            = sideLengths(inPixels(*mPlot->xAxis, *mPlot->yAxis, cell.polygon));
        QCOMPARE(lengths.size(), std::size_t(6));
        const double shortest = *std::min_element(lengths.begin(), lengths.end());
        const double longest = *std::max_element(lengths.begin(), lengths.end());
        QVERIFY2(longest - shortest < 0.02,
                 qPrintable(QStringLiteral("hexagon sides %1..%2").arg(shortest).arg(longest)));
    }
    const QPolygonF before = result->cells.front().polygon;
    const int recordingBefore = mHexbin->mCore.recordingCount();
    mPlot->xAxis->setRange(2, 8);
    mPlot->yAxis->setRange(1, 7);
    mPlot->replot();
    QCoreApplication::processEvents();
    QCOMPARE(mHexbin->pipeline().result(), result);
    QVERIFY(mHexbin->pipeline().result()->cells.front().polygon == before);
    QCOMPARE(mHexbin->mCore.recordingCount(), recordingBefore);
}

void TestHexbin::logAxisHexagonsAreRegularInTheAxisSpace()
{
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(1, 100);
    std::vector<double> x, y;
    for (int i = 0; i < 40; ++i)
    {
        x.push_back(0.25 * i);
        y.push_back(std::pow(10.0, 2.0 * i / 40.0));
    }
    const auto hexbin = mPlot->axisRect()->hexbin(x, y, { .columns = 8 });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    settle(*mPlot, mHexbin);
    const auto* result = mHexbin->pipeline().result();
    QVERIFY(result);
    QVERIFY(!result->cells.empty());
    double total = 0.0;
    for (const QCPHexbinCell& cell : result->cells)
    {
        total += cell.count;
        const std::vector<double> lengths
            = sideLengths(inPixels(*mPlot->xAxis, *mPlot->yAxis, cell.polygon));
        const double shortest = *std::min_element(lengths.begin(), lengths.end());
        const double longest = *std::max_element(lengths.begin(), lengths.end());
        QVERIFY(longest - shortest < 0.02);
    }
    QCOMPARE(total, 40.0);
}

void TestHexbin::minimumCountHidesSmallBins()
{
    std::vector<double> x { 1.0, 1.01, 9.0 };
    std::vector<double> y { 1.0, 1.01, 9.0 };
    const auto hexbin = mPlot->axisRect()->hexbin(
        x, y, { .columns = 8, .minimumCount = 2 });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    mPlot->legend->setVisible(false);
    settle(*mPlot, mHexbin);
    const auto* result = mHexbin->pipeline().result();
    QVERIFY(result);
    QCOMPARE(result->cells.size(), std::size_t(2));
    QCOMPARE(mHexbin->minimumCount(), 2);
    int polygons = 0;
    for (const qcp::QCPDrawCommand& command : mHexbin->mCore.recordedList().commands)
        if (std::get_if<qcp::PolygonCmd>(&command))
            ++polygons;
    QCOMPARE(polygons, 1);
    mHexbin->setMinimumCount(1);
    mPlot->replot();
    polygons = 0;
    for (const qcp::QCPDrawCommand& command : mHexbin->mCore.recordedList().commands)
        if (std::get_if<qcp::PolygonCmd>(&command))
            ++polygons;
    QCOMPARE(polygons, 2);
    bool found = false;
    QCOMPARE(mHexbin->colorDataBounds(found), QCPRange(1, 2));
    QVERIFY(found);
}

void TestHexbin::coloursFollowTheRectScale()
{
    std::vector<double> x, y;
    for (int i = 0; i < 30; ++i)
    {
        x.push_back(double(i % 6) + 0.5);
        y.push_back(double(i / 6) + 0.5);
    }
    const auto hexbin = mPlot->axisRect()->hexbin(
        x, y, { .gradient = QCPColorGradient::gpGrayscale, .name = QStringLiteral("bins") });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    QCOMPARE(mHexbin->colorScale().get(), mPlot->axisRect()->colorScale().get());
    settle(*mPlot, mHexbin);
    QCPColorScale* scale = mPlot->axisRect()->colorScale().get();
    QVERIFY(scale->visible());
    QCOMPARE(mHexbin->dataRange(), scale->dataRange());
    bool found = false;
    const QCPRange bounds = mHexbin->colorDataBounds(found);
    QVERIFY(found);
    QCOMPARE(mHexbin->dataRange(), bounds);
    const auto* result = mHexbin->pipeline().result();
    QVERIFY(result);
    for (const qcp::QCPDrawCommand& command : mHexbin->mCore.recordedList().commands)
    {
        const auto* polygon = std::get_if<qcp::PolygonCmd>(&command);
        if (!polygon)
            continue;
        QCOMPARE(polygon->points.size(), std::size_t(6));
        QCOMPARE(polygon->pen.style(), Qt::NoPen);
        QVERIFY(polygon->brush.color().isValid());
    }
    mHexbin->setColorScale(nullptr);
    mPlot->replot();
    QVERIFY(!scale->visible());
}

void TestHexbin::legendHasARow()
{
    const auto hexbin = mPlot->axisRect()->hexbin(
        std::vector<double> { 1.0, 2.0 }, std::vector<double> { 1.0, 2.0 },
        { .columns = 4, .name = QStringLiteral("bins") });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    QCPLegend* legend = mPlot->legend.get();
    bool found = false;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPPlottableLegendItem*>(legend->item(i));
            item && item->plottable().get() == mHexbin)
            found = true;
    QVERIFY(found);
}

void TestHexbin::rangesSkipBadRows()
{
    const auto hexbin = mPlot->axisRect()->hexbin(
        std::vector<double> { 1.0, 3.0, std::numeric_limits<double>::quiet_NaN() },
        std::vector<double> { 2.0, std::numeric_limits<double>::quiet_NaN(), 5.0 });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    bool found = false;
    QCOMPARE(mHexbin->getKeyRange(found), QCPRange(1, 1));
    QVERIFY(found);
    QCOMPARE(mHexbin->getValueRange(found), QCPRange(2, 2));
    QVERIFY(found);
    mHexbin->setData(QVector<double> {}, QVector<double> {});
    (void)mHexbin->getKeyRange(found);
    QVERIFY(!found);
    (void)mHexbin->getValueRange(found);
    QVERIFY(!found);
}

void TestHexbin::feedAndSetDataReplaceTheSamples()
{
    const auto hexbin = mPlot->axisRect()->hexbin(
        std::vector<double> { 1.0, 2.0, 3.0 }, std::vector<double> { 1.0, 2.0, 3.0 });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    settle(*mPlot, mHexbin);
    const auto feed = mHexbin->feed();
    feed.setData(std::vector<double> { 5.0, 5.1 }, std::vector<double> { 5.0, 5.1 });
    for (int i = 0; i < 20; ++i)
    {
        QCoreApplication::processEvents();
        QTest::qWait(1);
    }
    settle(*mPlot, mHexbin);
    double total = 0.0;
    for (const QCPHexbinCell& cell : mHexbin->pipeline().result()->cells)
        total += cell.count;
    QCOMPARE(total, 2.0);
    mHexbin->setData(QVector<double> { 8.0 }, QVector<double> { 8.0 });
    settle(*mPlot, mHexbin);
    total = 0.0;
    for (const QCPHexbinCell& cell : mHexbin->pipeline().result()->cells)
        total += cell.count;
    QCOMPARE(total, 1.0);
}

void TestHexbin::mismatchedInputIsRefused()
{
    const auto hexbin = mPlot->axisRect()->hexbin(
        std::vector<double> { 1.0, 2.0 }, std::vector<double> { 1.0, 2.0 });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    const test_misuse::Scoped misuse;
    mHexbin->setData(QVector<double> { 1.0, 2.0 }, QVector<double> { 1.0 });
    QVERIFY(!test_misuse::calls.empty());
    const int before = mPlot->plottableCount();
    const auto bad = mPlot->axisRect()->hexbin(std::vector<double> { 1.0, 2.0 },
                                               std::vector<double> { 1.0 });
    QVERIFY(!bad);
    QCOMPARE(mPlot->plottableCount(), before);
}

void TestHexbin::invalidOptionsAreRefused()
{
    const test_misuse::Scoped misuse;
    const int before = mPlot->plottableCount();
    const auto badColumns = mPlot->axisRect()->hexbin(
        std::vector<double> { 1.0 }, std::vector<double> { 1.0 }, { .columns = 0 });
    QVERIFY(!badColumns);
    const auto badCount = mPlot->axisRect()->hexbin(
        std::vector<double> { 1.0 }, std::vector<double> { 1.0 }, { .minimumCount = -1 });
    QVERIFY(!badCount);
    QCOMPARE(mPlot->plottableCount(), before);
}
