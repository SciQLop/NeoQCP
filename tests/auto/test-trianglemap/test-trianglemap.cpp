#include "test-trianglemap.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "painting/contour-extractor.h"
#include "painting/draw-commands.h"
#include "plottables/plottable-trianglemap.h"
#include "qcustomplot.h"
#include "triangle-reference.h"
#include "triangulation.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <thread>

using qcp::detail::Internals;

namespace
{
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

std::vector<QPointF> pointsOf(const TriangleReference& reference)
{
    std::vector<QPointF> points;
    for (std::size_t i = 0; i < reference.x.size(); ++i)
        points.emplace_back(reference.x[i], reference.y[i]);
    return points;
}

//! The same whatever corner comes first, which way they turn, and the order of the triangles.
QCPTriangleList sorted(QCPTriangleList triangles)
{
    for (auto& triangle : triangles)
        std::ranges::sort(triangle);
    std::ranges::sort(triangles);
    return triangles;
}

double areaOf(const QPointF& a, const QPointF& b, const QPointF& c)
{
    return std::abs((b - a).x() * (c - a).y() - (b - a).y() * (c - a).x()) / 2;
}

double areaOf(const std::vector<QPointF>& points, const QCPTriangleList& triangles)
{
    double area = 0;
    for (const auto& [a, b, c] : triangles)
        area += areaOf(points[std::size_t(a)], points[std::size_t(b)], points[std::size_t(c)]);
    return area;
}

void settle(QCustomPlot& plot, const QCPHandle<QCPTriangleMap>& map)
{
    QTRY_VERIFY(!map->busy());
    plot.replot();
    QCoreApplication::processEvents();
}

const std::vector<double> kX { 0, 2, 2, 0 }, kY { 0, 0, 2, 2 }, kZ { 0, 3, 6, 9 };
const QCPTriangleList kTwo { { 0, 1, 2 }, { 0, 2, 3 } };
} // namespace

template <typename Command, typename Plottable>
std::vector<Command> TestTriangleMap::recorded(const Plottable& plottable)
{
    std::vector<Command> found;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(plottable->mCore).commands)
        if (const auto* cmd = std::get_if<Command>(&command))
            found.push_back(*cmd);
    return found;
}

void TestTriangleMap::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->show();
}

void TestTriangleMap::cleanup()
{
    delete mPlot;
}

void TestTriangleMap::trianglesAreThoseOfMatplotlib()
{
    for (const TriangleReference& reference : kTriangleReferences)
        if (!reference.given)
            QVERIFY2(sorted(qcpDelaunay(pointsOf(reference))) == sorted(reference.triangles), reference.name);
}

void TestTriangleMap::linesAndAreasAreThoseOfMatplotlib()
{
    for (const TriangleReference& reference : kTriangleReferences)
    {
        QCPContourExtractor::Mesh mesh { pointsOf(reference), reference.z, reference.triangles };
        mesh.connect();
        const QVector<double> levels(reference.levels.begin(), reference.levels.end());
        const auto traced = QCPContourExtractor::trace(mesh, levels, levels, QCPContourExtractor::viewOfMesh({ }));
        // A crossing is rounded to what a double holds at its place, which counts where the points lie close together.
        const auto [low, high] = std::ranges::minmax(reference.y);
        const double tolerance = 1e-9 + 4 * std::numeric_limits<double>::epsilon() * std::abs(high) / (high - low);
        const auto check = [&](const std::array<double, 3>& found, const std::vector<double>& expected, qsizetype k)
        {
            for (std::size_t m = 0; m < 3; ++m)
                QVERIFY2(std::abs(found[m] - expected[m]) < tolerance * (1 + std::abs(expected[m])),
                         qPrintable(QStringLiteral("%1, level %2, moment %3: %4 and not %5")
                                        .arg(reference.name).arg(k).arg(m).arg(found[m], 0, 'g', 12)
                                        .arg(expected[m], 0, 'g', 12)));
        };
        for (qsizetype k = 0; k < levels.size(); ++k)
        {
            std::array<double, 3> line { }, area { };
            for (const auto& found : traced.lines)
                if (found.level == levels[k])
                    for (std::size_t i = 1; i < found.points->size(); ++i)
                    {
                        const QPointF a = (*found.points)[i - 1], b = (*found.points)[i];
                        const double length = std::hypot((b - a).x(), (b - a).y());
                        if (std::isnan(length))
                            continue;
                        line[0] += length;
                        line[1] += length * (a.x() + b.x()) / 2;
                        line[2] += length * (a.y() + b.y()) / 2;
                    }
            check(line, reference.lines[std::size_t(k)], k);
            if (k + 1 == levels.size())
                break;
            for (const auto& found : traced.areas)
                if (found.lower == levels[k])
                    for (std::size_t i = 0; i < found.corners->size(); i += 3)
                    {
                        const QPointF a = (*found.corners)[i], b = (*found.corners)[i + 1], c = (*found.corners)[i + 2];
                        const double size = areaOf(a, b, c);
                        area[0] += size;
                        area[1] += size * (a.x() + b.x() + c.x()) / 3;
                        area[2] += size * (a.y() + b.y() + c.y()) / 3;
                    }
            check(area, reference.areas[std::size_t(k)], k);
        }
    }
}

// Four corners of each square lie on one circle, and a rounded test would contradict itself.
void TestTriangleMap::aGridHasTwoTrianglesPerSquare()
{
    for (const double step : { 1.0, 0.1, 1e-7, 1e150, 1e-150 })
    {
        std::vector<QPointF> points;
        for (int i = 0; i < 40; ++i)
            for (int j = 0; j < 25; ++j)
                points.emplace_back(i * step, 7 * step + j * step);
        const QCPTriangleList triangles = qcpDelaunay(points);
        QCOMPARE(triangles.size(), std::size_t(2 * 39 * 24));
        if (step > 1e-9 && step < 1e9)
            QVERIFY(std::abs(areaOf(points, triangles) / (39 * 24 * step * step) - 1) < 1e-9);
    }
}

void TestTriangleMap::degeneratePointsGiveNoTriangle()
{
    QVERIFY(qcpDelaunay({ }).empty());
    QVERIFY(qcpDelaunay(std::vector<QPointF> { { 0, 0 }, { 1, 0 } }).empty());
    QVERIFY(qcpDelaunay(std::vector<QPointF> { { 0, 0 }, { 0.1, 0.1 }, { 0.3, 0.3 }, { 0.7, 0.7 } }).empty());
    QVERIFY(qcpDelaunay(std::vector<QPointF>(10, QPointF(3, 4))).empty());
    const double inf = std::numeric_limits<double>::infinity();
    const std::vector<QPointF> mixed { { kNaN, 0 }, { 0, 0 }, { 1, 0 }, { 0, 0 }, { 0, inf }, { 0, 1 }, { 1, 0 } };
    QCOMPARE(sorted(qcpDelaunay(mixed)), (QCPTriangleList { { 1, 2, 5 } }));
    // On one line but for the last.
    std::vector<QPointF> line;
    for (int i = 0; i < 50; ++i)
        line.emplace_back(i, 0);
    line.emplace_back(20, 5);
    QCOMPARE(qcpDelaunay(line).size(), std::size_t(49));
}

void TestTriangleMap::eachTriangleHasTheColourOfItsMean()
{
    const auto map = mPlot->axisRect()->tripcolor(kX, kY, kZ, { }, kTwo);
    QVERIFY(map);
    QCOMPARE(map->dataRange(), QCPRange(0, 9));
    settle(*mPlot, map);
    const auto drawn = recorded<qcp::TrianglesCmd>(map);
    QCOMPARE(drawn.size(), std::size_t(1));
    QCPColorGradient gradient(QCPColorGradient::gpViridis);
    QCOMPARE(*drawn[0].colours, (std::vector<QRgb> { gradient.color(3, QCPRange(0, 9)), gradient.color(5, QCPRange(0, 9)) }));
    QCOMPARE(*drawn[0].points, (std::vector<QPointF> { { 0, 0 }, { 2, 0 }, { 2, 2 }, { 0, 0 }, { 2, 2 }, { 0, 2 } }));
    QCOMPARE(map->layer()->name(), QStringLiteral("maps"));
}

void TestTriangleMap::badPointsAreLeftOut()
{
    const auto map = mPlot->axisRect()->tripcolor(kX, kY, std::vector<double> { 0, kNaN, 6, 9 }, { .contours = { .levels = { 1, 8 } } }, kTwo);
    settle(*mPlot, map);
    const auto drawn = recorded<qcp::TrianglesCmd>(map);
    QCOMPARE(drawn.size(), std::size_t(1));
    QCOMPARE(drawn[0].colours->size(), std::size_t(1));
    QCOMPARE(map->lastContourLevels(), (QVector<double> { 1, 8 }));
    for (const auto& line : recorded<qcp::PolylineDataCmd>(map))
        for (const QPointF& point : *line.points)
            QVERIFY(!(point.x() > point.y() + 1e-12)); // nothing in the triangle of the bad value
}

void TestTriangleMap::aLogAxisLeavesOutWhatItCannotShow()
{
    mPlot->xAxis->setScale(QCPScale::log());
    const auto map = mPlot->axisRect()->tripcolor(std::vector<double> { -1, 1, 1, 100 }, std::vector<double> { 0, 0, 2, 1 }, kZ, { .gradient = QCPColorGradient::gpGrayscale, .dataRange = QCPRange(-1000, -999) },
                                                  { { 0, 1, 2 }, { 1, 3, 2 } });
    mPlot->xAxis->setRange(0.01, 1000);
    mPlot->yAxis->setRange(-1, 3);
    settle(*mPlot, map);
    const QImage image = mPlot->toPixmap().toImage();
    const auto colourAt = [&](double x, double y)
    { return image.pixelColor(qRound(mPlot->xAxis->coordToPixel(x)), qRound(mPlot->yAxis->coordToPixel(y))); };
    QCOMPARE(colourAt(5, 1.03), QColor(Qt::white));
    QCOMPARE(colourAt(0.1, 1.03), colourAt(0.1, 2.53)); // the left triangle has a corner that is nowhere
}

void TestTriangleMap::givenTrianglesMayHaveAHole()
{
    const TriangleReference& ring = kTriangleReferences.back();
    const auto map = mPlot->axisRect()->tripcolor(ring.x, ring.y, ring.z, { }, ring.triangles);
    settle(*mPlot, map);
    QCOMPARE(map->triangles(), ring.triangles);
    map->rescaleAxes();
    const auto at = [&](double x, double y)
    { return QPointF(mPlot->xAxis->coordToPixel(x), mPlot->yAxis->coordToPixel(y)); };
    QCOMPARE(map->selectTest(at(0, 0), false), -1.0);
    QCOMPARE(map->selectTest(at(1.5, 0), false), 0.0);
    QCOMPARE(map->selectTest(at(1.9, 1.9), false), -1.0);
}

void TestTriangleMap::badInputIsRefused()
{
    const auto map = mPlot->axisRect()->tripcolor(kX, kY, kZ);
    const QCPTriangleList before = map->triangles();
    const int count = mPlot->plottableCount();
    const test_misuse::Scoped misuse;
    map->setData(kX, kY, std::vector<double> { 1 });
    map->setData(kX, kY, kZ, { { 0, 1, 4 } });
    map->setData(kX, kY, kZ, { { 0, -1, 2 } });
    QCOMPARE(test_misuse::calls.size(), std::size_t(3));
    QCOMPARE(map->triangles(), before);
    QVERIFY(!mPlot->axisRect()->tripcolor(kX, std::vector<double> { 1 }, kZ));
    QVERIFY(!mPlot->axisRect()->tripcolor(kX, kY, kZ, { }, { { 0, 1, 4 } }));
    QVERIFY(!mPlot->axisRect()->tricontour(kX, kY, kZ, { .levels = false }));
    QVERIFY(!mPlot->axisRect()->tricontourf(kX, kY, kZ, { .levels = false }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(7));
    QCOMPARE(mPlot->plottableCount(), count);
}

void TestTriangleMap::tricontourShowsLinesOnly()
{
    const TriangleReference& points = kTriangleReferences.front();
    const auto map = mPlot->axisRect()->tricontour(points.x, points.y, points.z, { .levels = { -0.1, 0.3 }, .labels = true });
    map->rescaleAxes();
    settle(*mPlot, map);
    QVERIFY(recorded<qcp::TrianglesCmd>(map).empty());
    QCOMPARE(recorded<qcp::PolylineDataCmd>(map).size(), std::size_t(2));
    QVERIFY(!map->lastContourLabels().isEmpty());
    QVERIFY(!map->colorScale());
}

void TestTriangleMap::tricontourfFillsAndFitsItsColours()
{
    const TriangleReference& points = kTriangleReferences.front();
    const auto map = mPlot->axisRect()->tricontourf(points.x, points.y, points.z, { .levels = { -0.5, 0.3, 0.7 } });
    QCOMPARE(map->dataRange(), QCPRange(-0.5, 0.7));
    settle(*mPlot, map);
    const auto areas = recorded<qcp::TrianglesCmd>(map);
    QCOMPARE(areas.size(), std::size_t(2));
    QCPColorGradient gradient(QCPColorGradient::gpViridis);
    QCOMPARE(areas[0].colours->front(), gradient.color(-0.1, QCPRange(-0.5, 0.7)));
    QCOMPARE(areas[1].colours->front(), gradient.color(0.5, QCPRange(-0.5, 0.7)));
    const auto automatic = mPlot->axisRect()->tricontourf(points.x, points.y, points.z);
    QVERIFY(automatic->contourFillLevels().size() > 3);
}

void TestTriangleMap::anExportDrawsEverythingAtOnce()
{
    const test_misuse::Scoped misuse;
    const TriangleReference& points = kTriangleReferences.front();
    const auto map = mPlot->axisRect()->tripcolor(points.x, points.y, points.z, { .contours = { .levels = { 0.1, 0.5 } } });
    map->rescaleAxes();
    QVERIFY(map->busy());
    const QImage first = mPlot->toPixmap().toImage();
    settle(*mPlot, map);
    QCOMPARE(first, mPlot->toPixmap().toImage());
    QCOMPARE(map->lastContourLevels().size(), 2);
    QVERIFY(test_misuse::calls.empty());
}

void TestTriangleMap::aThreadFeedsNewData()
{
    const auto map = mPlot->axisRect()->tripcolor(kX, kY, kZ);
    settle(*mPlot, map);
    std::thread([feed = map->feed()] { feed.setData(std::vector<double> { 0, 1, 0 }, std::vector<double> { 0, 0, 1 }, std::vector<double> { 1, 2, 3 }); }).join();
    QTRY_COMPARE(map->triangles().size(), std::size_t(1));
    settle(*mPlot, map);
    QCOMPARE(recorded<qcp::TrianglesCmd>(map).at(0).colours->size(), std::size_t(1));
}

void TestTriangleMap::aSlotMayDeleteTheMap()
{
    for (const bool onStart : { true, false })
    {
        const QPointer<QCPTriangleMap> map = mPlot->axisRect()->add<QCPTriangleMap>().get();
        connect(map, &QCPPlottable::busyChanged, this, [&](bool busy)
                { if (busy == onStart) delete map.data(); });
        map->setData(kX, kY, kZ);
        QTRY_VERIFY(!map);
    }
}

void TestTriangleMap::rangesSkipBadPoints()
{
    QCPTriangleMap map;
    bool found = true;
    QCOMPARE(map.getKeyRange(found), QCPRange());
    QVERIFY(!found);
    map.setData(std::vector<double> { -3, 1, 5, kNaN }, std::vector<double> { 2, -4, 8, 99 }, std::vector<double> { 1, kNaN, 7, 3 });
    QCOMPARE(map.getKeyRange(found), QCPRange(-3, 5));
    QVERIFY(found);
    QCOMPARE(map.getKeyRange(found, QCP::sdPositive), QCPRange(1, 5));
    QCOMPARE(map.getValueRange(found), QCPRange(-4, 8));
    QCOMPARE(map.getValueRange(found, QCP::sdBoth, QCPRange(0, 2)), QCPRange(-4, -4));
    QCOMPARE(map.colorDataBounds(found), QCPRange(1, 7));
    QCOMPARE(map.getValueRange(found, QCP::sdNegative, QCPRange(2, 6)), QCPRange());
    QVERIFY(!found);
}

void TestTriangleMap::settingsTellTheirChange()
{
    const auto map = mPlot->axisRect()->tripcolor(kX, kY, kZ, { .contours = { .levels = { 4 } } });
    QSignalSpy image(map.get(), &QCPTriangleMap::imageVisibleChanged), levels(map.get(), &QCPContoured::contourLevelsChanged);
    map->setImageVisible(false);
    map->setImageVisible(false);
    map->setContourLevels({ 2, 5 });
    QTRY_COMPARE(levels.count(), 1);
    QCOMPARE(image.count(), 1);
    settle(*mPlot, map);
    QVERIFY(recorded<qcp::TrianglesCmd>(map).empty());
    QCOMPARE(map->lastContourLevels(), (QVector<double> { 2, 5 }));
}
