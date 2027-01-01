#include "test-hexbin.h"
#include "internals.h"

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

using qcp::detail::Internals;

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
        x.push_back(5.0);
        y.push_back(5.0);
        values.push_back(1.0 + 2.0 * i);
    }
    for (int i = 0; i < 2; ++i)
    {
        x.push_back(1.0);
        y.push_back(1.0);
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
    mHexbin->setColorScale(nullptr); // its bar would take some of the rect after the binning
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
        QVERIFY2(longest - shortest < 0.01 * longest, // wider tick labels take a pixel of the rect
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
    mHexbin->setColorScale(nullptr); // its bar would take some of the rect after the binning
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
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mHexbin->mCore).commands)
        if (std::get_if<qcp::PolygonCmd>(&command))
            ++polygons;
    QCOMPARE(polygons, 1);
    mHexbin->setMinimumCount(1);
    mPlot->replot();
    polygons = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mHexbin->mCore).commands)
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
    x.push_back(0.5); // two in one bin
    y.push_back(0.5);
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
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mHexbin->mCore).commands)
    {
        const auto* polygon = std::get_if<qcp::PolygonCmd>(&command);
        if (!polygon)
            continue;
        QCOMPARE(polygon->points.size(), std::size_t(6));
        QCOMPARE(polygon->pen.style(), Qt::SolidLine);
        QCOMPARE(polygon->pen.color(), polygon->brush.color());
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

void TestHexbin::columnsSpanTheDataWhateverTheRangesAtTheCall()
{
    std::vector<double> x, y;
    for (int i = 0; i < 9; ++i)
        for (int j = 0; j < 9; ++j)
        {
            x.push_back(1000.0 * i / 8.0);
            y.push_back(1000.0 * j / 8.0);
        }
    struct Cells
    {
        QVector<QCPHexbinCell> cells;
        double expectedWidth = 0;
        double hexWidth = 0;
    };
    const auto cellsFor = [&](bool hexbinBeforeRescale) -> Cells
    {
        Cells made;
        QCustomPlot plot;
        plot.resize(400, 300);
        plot.xAxis->setRange(0, 5);
        plot.yAxis->setRange(0, 5);
        if (!hexbinBeforeRescale)
        {
            auto* graph = plot.add<QCPGraph>().get();
            graph->setData(x, y);
            plot.rescaleAxes();
            plot.clearPlottables();
        }
        const auto hexbin = plot.axisRect()->hexbin(x, y, { .columns = 8 });
        if (hexbinBeforeRescale)
            plot.rescaleAxes();
        settle(plot, hexbin.get());
        if (!hexbin || !hexbin->pipeline().result())
            return made;
        const auto* result = hexbin->pipeline().result();
        for (const QCPHexbinCell& cell : result->cells)
            made.cells.push_back(cell);
        if (hexbinBeforeRescale && !made.cells.isEmpty())
        {
            const double keySpan = plot.xAxis->coordToPixel(1000.0)
                - plot.xAxis->coordToPixel(0.0);
            made.expectedWidth = keySpan / 8.0;
            made.hexWidth = inPixels(*plot.xAxis, *plot.yAxis, made.cells.front().polygon)
                                .boundingRect()
                                .width();
        }
        return made;
    };
    const Cells before = cellsFor(true);
    const Cells after = cellsFor(false);
    QVERIFY(!before.cells.isEmpty());
    QVERIFY2(std::abs(before.hexWidth - before.expectedWidth)
                 < 1e-6 * before.expectedWidth + 1e-6,
             qPrintable(QStringLiteral("hexagon width %1, expected %2")
                            .arg(before.hexWidth)
                            .arg(before.expectedWidth)));
    QCOMPARE(before.cells.size(), after.cells.size());
    const QVector<QCPHexbinCell>& first = before.cells;
    const QVector<QCPHexbinCell>& second = after.cells;
    for (qsizetype i = 0; i < first.size(); ++i)
    {
        QCOMPARE(first[i].count, second[i].count);
        QCOMPARE(first[i].value, second[i].value);
        QVERIFY(first[i].centre == second[i].centre);
        QVERIFY(first[i].polygon == second[i].polygon);
    }
}

void TestHexbin::latticeIndexRefusesHugePixelOffsets()
{
    long long index = 0;
    QVERIFY(QCPHexbin::latticeIndex(42.4, index));
    QCOMPARE(index, 42LL);
    QVERIFY(!QCPHexbin::latticeIndex(1e30, index));
    QVERIFY(!QCPHexbin::latticeIndex(-1e30, index));
    QVERIFY(!QCPHexbin::latticeIndex(std::numeric_limits<double>::infinity(), index));
}

void TestHexbin::sameColourBinsHaveNoPaleSeam()
{
    std::vector<double> x, y;
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
        {
            x.push_back(12.0 * i);
            y.push_back(12.0 * j);
        }
    QCPColorGradient gradient;
    gradient.setColorStopAt(0.0, QColor(20, 180, 90));
    gradient.setColorStopAt(1.0, QColor(20, 180, 90));
    const auto hexbin = mPlot->axisRect()->hexbin(
        x, y, { .columns = 8, .gradient = gradient });
    QVERIFY(hexbin);
    mHexbin = hexbin.get();
    settle(*mPlot, mHexbin);
    mPlot->rescaleAxes();
    mHexbin->setGradient(gradient);
    mHexbin->setDataRange(QCPRange(0.0, 2.0));
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    const auto* result = mHexbin->pipeline().result();
    QVERIFY(result);
    QVERIFY(result->cells.size() > 1);
    const QCPHexbinCell* first = nullptr;
    const QCPHexbinCell* second = nullptr;
    double nearest = std::numeric_limits<double>::infinity();
    const QRectF inside = QRectF(mPlot->axisRect()->rect()).adjusted(20, 20, -20, -20);
    for (std::size_t i = 0; i < result->cells.size(); ++i)
        for (std::size_t j = i + 1; j < result->cells.size(); ++j)
        {
            const QPointF a(mPlot->xAxis->coordToPixel(result->cells[i].centre.x()),
                            mPlot->yAxis->coordToPixel(result->cells[i].centre.y()));
            const QPointF b(mPlot->xAxis->coordToPixel(result->cells[j].centre.x()),
                            mPlot->yAxis->coordToPixel(result->cells[j].centre.y()));
            const double distance = QLineF(a, b).length();
            if (distance < nearest && inside.contains(a) && inside.contains(b))
            {
                nearest = distance;
                first = &result->cells[i];
                second = &result->cells[j];
            }
        }
    QVERIFY(first && second);
    const QPointF mid((mPlot->xAxis->coordToPixel(first->centre.x())
                           + mPlot->xAxis->coordToPixel(second->centre.x()))
                          * 0.5,
                      (mPlot->yAxis->coordToPixel(first->centre.y())
                           + mPlot->yAxis->coordToPixel(second->centre.y()))
                          * 0.5);
    const QColor expected(20, 180, 90);
    const QPoint centre = mid.toPoint();
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
        {
            const QColor pixel = image.pixelColor(centre.x() + dx, centre.y() + dy);
            const auto near = [](int a, int b) { return std::abs(a - b) <= 2; };
            QVERIFY2(near(pixel.red(), expected.red()) && near(pixel.green(), expected.green())
                         && near(pixel.blue(), expected.blue()),
                     qPrintable(QStringLiteral("seam pixel (%1,%2) is %3, expected %4")
                                    .arg(centre.x() + dx)
                                    .arg(centre.y() + dy)
                                    .arg(pixel.name(), expected.name())));
        }
}

void TestHexbin::seeThroughCellsHaveNoOutline()
{
    for (const int alpha : { 255, 128 })
    {
        QCustomPlot plot;
        plot.resize(300, 300);
        plot.xAxis->setRange(0, 1);
        plot.yAxis->setRange(0, 1);
        const auto bins = plot.axisRect()->hexbin(std::vector<double> { 0.2, 0.5, 0.8 },
                                                  std::vector<double> { 0.2, 0.5, 0.8 });
        QVERIFY(bins);
        QCPColorGradient gradient;
        gradient.setColorStops({ { 0.0, QColor(10, 20, 200, alpha) }, { 1.0, QColor(200, 20, 10, alpha) } });
        bins->setGradient(gradient);
        QVERIFY(!plot.toPixmap().isNull());
        int cells = 0;
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(bins->mCore).commands)
            if (const auto* cell = std::get_if<qcp::PolygonCmd>(&command))
            {
                QCOMPARE(cell->pen.style() == Qt::NoPen, alpha < 255);
                ++cells;
            }
        QVERIFY(cells > 0);
    }
}

void TestHexbin::aSlotMayDeleteTheHexbin()
{
    const QPointer<QCPHexbin> hexbin = mPlot->axisRect()->hexbin(std::vector<double> { 1, 1, 1, 9 },
                                                                 std::vector<double> { 1, 1, 1, 9 }).get();
    QVERIFY(hexbin);
    connect(hexbin, &QCPColorMapped::dataRangeChanged, this, [&] { delete hexbin.data(); });
    QTRY_VERIFY(!hexbin);
}

void TestHexbin::hexagonsAreRegularInTheRectTheyAreFirstDrawnIn()
{
    QCustomPlot plot;
    plot.resize(20, 20); // no room for the axis rect
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    std::vector<double> x, y;
    for (int i = 0; i <= 100; ++i)
    {
        x.push_back(i % 11);
        y.push_back(i / 10.0);
    }
    const auto hexbin = plot.axisRect()->hexbin(x, y, { .columns = 8 });
    QVERIFY(hexbin);
    settle(plot, hexbin.get());
    plot.resize(500, 300);
    settle(plot, hexbin.get());
    settle(plot, hexbin.get());
    const auto* result = hexbin->pipeline().result();
    QVERIFY(result && !result->cells.empty());
    QVERIFY(!Internals::recordedList(hexbin->mCore).commands.empty());
    plot.rescaleAxes();
    plot.replot();
    const std::vector<double> lengths
        = sideLengths(inPixels(*plot.xAxis, *plot.yAxis, result->cells.front().polygon));
    const auto [shortest, longest] = std::ranges::minmax(lengths);
    // The colour bar's labels may still take a few pixels of the rect.
    QVERIFY2(longest - shortest < 0.05 * longest,
             qPrintable(QStringLiteral("sides %1 to %2").arg(shortest).arg(longest)));
}

void TestHexbin::anExportFitsTheColoursBeforeItPaints()
{
    const test_misuse::Scoped misuse;
    std::vector<double> x(50, 5.0), y(50, 5.0);
    x.push_back(1.0);
    y.push_back(1.0);
    const auto hexbin = mPlot->axisRect()->hexbin(x, y, { .columns = 8 });
    QVERIFY(hexbin);
    const QImage image = mPlot->toPixmap().toImage();
    QVERIFY(test_misuse::calls.empty());
    QCOMPARE(hexbin->dataRange(), QCPRange(1, 50));
    QCOMPARE(hexbin->colorScale()->dataRange(), QCPRange(1, 50));
    QCOMPARE(image, mPlot->toPixmap().toImage()); // the first picture is the final one
}

void TestHexbin::aRangeSetBeforeTheBinsStays()
{
    const auto hexbin = mPlot->axisRect()->hexbin(std::vector<double> { 1, 1, 1, 9 },
                                                  std::vector<double> { 1, 1, 1, 9 });
    QVERIFY(hexbin);
    hexbin->setDataRange(QCPRange(0, 10));
    settle(*mPlot, hexbin.get());
    QCOMPARE(hexbin->dataRange(), QCPRange(0, 10));
}

void TestHexbin::aHexbinMovedToARectWithoutASizeIsBinnedThere()
{
    auto hexbin = mPlot->axisRect()->hexbin(std::vector<double> { 1, 1, 9 }, std::vector<double> { 1, 1, 9 });
    QVERIFY(hexbin);
    settle(*mPlot, hexbin.get());
    auto* rect = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
    hexbin.setAxes(rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft));
    settle(*mPlot, hexbin.get());
    settle(*mPlot, hexbin.get());
    const auto* result = hexbin->pipeline().result();
    QVERIFY(result && !result->cells.empty());
    QVERIFY(!Internals::recordedList(hexbin->mCore).commands.empty());
}

void TestHexbin::aLogScaleKeepsTheRequestedFit()
{
    std::vector<double> x(50, 5.0);
    x.push_back(1.0);
    for (const bool throughTheBar : { false, true })
    {
        QCustomPlot plot;
        plot.resize(400, 300);
        const auto hexbin = plot.axisRect()->hexbin(x, x);
        QVERIFY(hexbin);
        if (throughTheBar)
            hexbin->colorScale()->setDataScale(QCPScale::log());
        else
            hexbin->setDataScale(QCPScale::log());
        settle(plot, hexbin.get());
        settle(plot, hexbin.get());
        bool found = false;
        const QCPRange bounds = hexbin->colorDataBounds(found);
        QVERIFY(found);
        QCOMPARE(hexbin->dataRange(), bounds);
    }
}

void TestHexbin::aFitAskedOutsideAPlotIsMade()
{
    auto made = std::make_unique<QCPHexbin>(std::vector<double> { 1, 1, 1, 9 }, std::vector<double> { 1, 1, 1, 9 });
    made->rescaleDataRange();
    const auto hexbin = mPlot->add(std::move(made));
    QVERIFY(hexbin);
    settle(*mPlot, hexbin.get());
    settle(*mPlot, hexbin.get());
    QCOMPARE(hexbin->dataRange(), QCPRange(1, 3));
}

void TestHexbin::theColoursFitTheFinalBins()
{
    std::vector<double> x, y;
    for (int i = 0; i < 20000; ++i)
    {
        x.push_back(i % 101);
        y.push_back(i % 37);
    }
    QCustomPlot plot;
    plot.resize(300, 300);
    const auto hexbin = plot.axisRect()->hexbin(x, y, { .columns = 8 });
    QVERIFY(hexbin);
    plot.resize(600, 200);
    plot.replot(); // before the first bins land
    settle(plot, hexbin.get());
    settle(plot, hexbin.get());
    bool found = false;
    const QCPRange bounds = hexbin->colorDataBounds(found);
    QVERIFY(found);
    QCOMPARE(hexbin->dataRange(), bounds);
    hexbin->setDataRange(QCPRange(0, 1)); // the fit is over: a range set now stays
    hexbin->refreshBinning();
    settle(plot, hexbin.get());
    QCOMPARE(hexbin->dataRange(), QCPRange(0, 1));
}

void TestHexbin::newDataKeepTheHexagonsUntilTheNewOnesCome()
{
    const auto hexbin = mPlot->axisRect()->hexbin(std::vector<double> { 1, 1, 9 }, std::vector<double> { 1, 1, 9 });
    QVERIFY(hexbin);
    settle(*mPlot, hexbin.get());
    settle(*mPlot, hexbin.get());
    QVERIFY(!Internals::recordedList(hexbin->mCore).commands.empty());
    hexbin->setData(std::vector<double> { 2, 2, 8 }, std::vector<double> { 2, 2, 8 });
    mPlot->resize(300, 280); // as wider tick labels would
    mPlot->replot();
    QVERIFY(!Internals::recordedList(hexbin->mCore).commands.empty());
}

void TestHexbin::theColoursFollowTheMinimumCount()
{
    std::vector<double> x(50, 5.0), y(50, 5.0);
    x.insert(x.end(), { 1.0, 1.0, 1.0, 9.0 });
    y.insert(y.end(), { 1.0, 1.0, 1.0, 9.0 });
    const auto hexbin = mPlot->axisRect()->hexbin(x, y, { .columns = 8 });
    QVERIFY(hexbin);
    settle(*mPlot, hexbin.get());
    QCOMPARE(hexbin->dataRange(), QCPRange(1, 50));
    hexbin->setMinimumCount(2);
    QCOMPARE(hexbin->dataRange(), QCPRange(3, 50));
    QCOMPARE(hexbin->colorScale()->dataRange(), QCPRange(3, 50));
    hexbin->setDataRange(QCPRange(0, 100)); // chosen: it stays
    hexbin->setMinimumCount(1);
    QCOMPARE(hexbin->dataRange(), QCPRange(0, 100));
}

void TestHexbin::theThirdColumnReducesAsAsked_data()
{
    QTest::addColumn<QCP::Reduce>("reduce");
    QTest::addColumn<double>("expected");
    QTest::newRow("mean") << QCP::Reduce::Mean << 4.0;
    QTest::newRow("sum") << QCP::Reduce::Sum << 16.0;
    QTest::newRow("minimum") << QCP::Reduce::Minimum << 1.0;
    QTest::newRow("maximum") << QCP::Reduce::Maximum << 9.0;
    QTest::newRow("median") << QCP::Reduce::Median << 3.0;
    QTest::newRow("count") << QCP::Reduce::Count << 5.0;
}

void TestHexbin::theThirdColumnReducesAsAsked()
{
    QFETCH(QCP::Reduce, reduce);
    QFETCH(double, expected);
    // Five points in one bin, one of them without a value; another bin far away spreads the data.
    const std::vector<double> x { 5, 5, 5, 5, 5, 1 }, y { 5, 5, 5, 5, 5, 1 };
    const std::vector<double> values { 9, 1, 2, 4, std::numeric_limits<double>::quiet_NaN(), 100 };
    mHexbin = mPlot->axisRect()->hexbin(x, y, { .columns = 8, .values = values, .reduce = reduce }).get();
    QVERIFY(mHexbin);
    settle(*mPlot, mHexbin);
    const auto valueOfFive = [this]
    {
        for (const auto& cell : mHexbin->pipeline().result()->cells)
            if (cell.count == 5)
                return cell.value;
        return -1.0;
    };
    QCOMPARE(valueOfFive(), expected);
    mHexbin->setReduce(QCP::Reduce::Sum); // binned again
    settle(*mPlot, mHexbin);
    QCOMPARE(valueOfFive(), 16.0);
}
