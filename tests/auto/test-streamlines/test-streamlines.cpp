#include "test-streamlines.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "qcustomplot.h"

#include <painting/draw-commands.h>

#include <cmath>
#include <variant>
#include <vector>

using qcp::detail::Internals;

namespace
{
void makeVortex(std::vector<double>& x, std::vector<double>& y, std::vector<double>& u,
                std::vector<double>& v, int n)
{
    x.clear();
    y.clear();
    u.clear();
    v.clear();
    for (int i = 0; i < n; ++i)
    {
        x.push_back(-2.0 + 4.0 * i / (n - 1));
        y.push_back(-2.0 + 4.0 * i / (n - 1));
    }
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
        {
            const double px = x[std::size_t(i)], py = y[std::size_t(j)];
            u.push_back(-py);
            v.push_back(px);
        }
}

void makeUniform(std::vector<double>& x, std::vector<double>& y, std::vector<double>& u,
                 std::vector<double>& v, int n)
{
    x.clear();
    y.clear();
    u.clear();
    v.clear();
    for (int i = 0; i < n; ++i)
    {
        x.push_back(double(i) / (n - 1));
        y.push_back(double(i) / (n - 1));
    }
    u.assign(std::size_t(n * n), 1.0);
    v.assign(std::size_t(n * n), 0.0);
}

//! Draws once the worker has traced the lines.
void drawLines(QCustomPlot& plot)
{
    for (int i = 0; i < plot.plottableCount(); ++i)
        QTRY_VERIFY(!plot.plottable(i)->busy());
    plot.replot();
}
} // namespace

void TestStreamlines::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(-2, 2);
    mPlot->yAxis->setRange(-2, 2);
}

void TestStreamlines::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mLines = nullptr;
}

void TestStreamlines::recordedLinesHaveArrowHeads()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 12);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0 });
    QVERIFY(lines);
    mLines = lines.get();
    drawLines(*mPlot);
    int polylines = 0, heads = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mLines->mCore).commands)
    {
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
        {
            ++polylines;
            QVERIFY(line->points->size() >= 2);
            for (const QPointF& point : *line->points)
            {
                QVERIFY(point.x() >= -2.001 && point.x() <= 2.001);
                QVERIFY(point.y() >= -2.001 && point.y() <= 2.001);
            }
        }
        else if (const auto* arrow = std::get_if<qcp::LineCmd>(&command))
        {
            ++heads;
            QVERIFY(std::holds_alternative<QCP::DataOffset>(arrow->a));
            QVERIFY(std::holds_alternative<QCP::DataOffset>(arrow->b));
        }
    }
    QVERIFY(polylines > 0);
    QCOMPARE(heads, 2 * polylines);
}

void TestStreamlines::arrowHeadsUsePixelOffsets()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 6);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.5 });
    QVERIFY(lines);
    mLines = lines.get();
    mPlot->yAxis->setRange(-2, 2);
    drawLines(*mPlot);
    double firstLength = 0.0;
    int arrows = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mLines->mCore).commands)
        if (const auto* arrow = std::get_if<qcp::LineCmd>(&command))
        {
            const auto* a = std::get_if<QCP::DataOffset>(&arrow->a);
            const auto* b = std::get_if<QCP::DataOffset>(&arrow->b);
            QVERIFY(a && b);
            QCOMPARE(a->at.x, b->at.x);
            QCOMPARE(a->at.y, b->at.y);
            const double length = std::hypot(b->offset.dx - a->offset.dx,
                                             b->offset.dy - a->offset.dy);
            QVERIFY(length > 0.0);
            if (arrows == 0)
                firstLength = length;
            QVERIFY(std::abs(length - firstLength) < 1e-9);
            ++arrows;
        }
    QVERIFY(arrows > 0);
    QVERIFY(firstLength < 10.0);
}

void TestStreamlines::densityAddsLines()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 8);
    const auto sparse = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.5 });
    QVERIFY(sparse);
    drawLines(*mPlot);
    const int sparseLines = int(sparse->lines().size());
    const auto dense = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 2.0 });
    QVERIFY(dense);
    drawLines(*mPlot);
    QVERIFY(int(dense->lines().size()) > sparseLines);
}

void TestStreamlines::costDoesNotFollowTheGrid()
{
    std::vector<double> x1, y1, u1, v1, x2, y2, u2, v2;
    makeUniform(x1, y1, u1, v1, 4);
    makeUniform(x2, y2, u2, v2, 40);
    const auto coarse = mPlot->axisRect()->streamlines(x1, y1, u1, v1, { .density = 1.0 });
    QVERIFY(coarse);
    drawLines(*mPlot);
    const int coarseCommands = Internals::recordedCommandCount(coarse->mCore);
    const auto fine = mPlot->axisRect()->streamlines(x2, y2, u2, v2, { .density = 1.0 });
    QVERIFY(fine);
    drawLines(*mPlot);
    QCOMPARE(fine->lines().size(), coarse->lines().size());
    QCOMPARE(Internals::recordedCommandCount(fine->mCore), coarseCommands);
}

void TestStreamlines::aPanReusesTheRecordingAndAZoomTurnsTheHeads()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 10);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0 });
    QVERIFY(lines);
    mLines = lines.get();
    drawLines(*mPlot);
    drawLines(*mPlot);
    const int recorded = mLines->mCore.recordingCount();
    mPlot->xAxis->setRange(-1.9, 2.1);
    drawLines(*mPlot);
    QCOMPARE(mLines->mCore.recordingCount(), recorded);
    mPlot->xAxis->setRange(-1.0, 1.0);
    drawLines(*mPlot);
    QVERIFY(mLines->mCore.recordingCount() > recorded);
}

void TestStreamlines::clickSelectsTheField()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 6);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.5 });
    QVERIFY(lines);
    mLines = lines.get();
    mPlot->setInteractions(QCP::iSelectPlottables);
    drawLines(*mPlot);
    QVERIFY(!mLines->lines().empty());
    const auto& line = mLines->lines().front();
    const QPointF pixel = mLines->coordsToPixels(line[line.size() / 2].x(), line[line.size() / 2].y());
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, pixel.toPoint());
    QVERIFY(mLines->selected());
}

void TestStreamlines::rangesCoverTheGrid()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 4);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v);
    QVERIFY(lines);
    mLines = lines.get();
    bool found = false;
    QCOMPARE(mLines->getKeyRange(found), QCPRange(0, 1));
    QVERIFY(found);
    QCOMPARE(mLines->getValueRange(found), QCPRange(0, 1));
    QVERIFY(found);
}

void TestStreamlines::emptyDataHasNoRange()
{
    mLines = mPlot->axisRect()
                 ->streamlines(std::vector<double> { }, std::vector<double> { },
                               std::vector<double> { }, std::vector<double> { })
                 .get();
    QVERIFY(mLines);
    bool found = true;
    (void)mLines->getKeyRange(found);
    QVERIFY(!found);
    found = true;
    (void)mLines->getValueRange(found);
    QVERIFY(!found);
}

void TestStreamlines::onePointGridHasItsPointRange()
{
    const test_misuse::Scoped misuse;
    const auto lines = mPlot->axisRect()->streamlines(
        std::vector<double> { 1.0 }, std::vector<double> { 2.0 },
        std::vector<double> { 0.0 }, std::vector<double> { 1.0 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    if (lines)
    {
        bool found = false;
        (void)lines->getKeyRange(found);
        QVERIFY(!found);
        found = false;
        (void)lines->getValueRange(found);
        QVERIFY(!found);
    }
}

void TestStreamlines::scaledXKeepsTheLinesScaled()
{
    constexpr double scale = 1e5;
    std::vector<double> x, y, u, v, xs, us;
    makeVortex(x, y, u, v, 9);
    xs = x;
    us = u;
    for (double& value : xs)
        value *= scale;
    for (double& value : us)
        value *= scale;
    const auto original = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.8 });
    QVERIFY(original);
    drawLines(*mPlot);
    const auto scaled = mPlot->axisRect()->streamlines(xs, y, us, v, { .density = 0.8 });
    QVERIFY(scaled);
    drawLines(*mPlot);
    QCOMPARE(scaled->lines().size(), original->lines().size());
    QVERIFY(!original->lines().empty());
    for (std::size_t l = 0; l < original->lines().size(); ++l)
    {
        const auto& a = original->lines()[l];
        const auto& b = scaled->lines()[l];
        QCOMPARE(b.size(), a.size());
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            QVERIFY(std::abs(b[i].x() - a[i].x() * scale) < 1e-4 * scale);
            QVERIFY(std::abs(b[i].y() - a[i].y()) < 1e-6);
        }
    }
}

void TestStreamlines::linesIntegrateBothWaysFromTheSeed()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 6);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.4 });
    QVERIFY(lines);
    bool spansBothEnds = false;
    for (const auto& line : lines->lines())
        if (line.size() >= 2 && line.front().x() < 0.01 && line.back().x() > 0.99)
            spansBothEnds = true;
    QVERIFY(spansBothEnds);
}

void TestStreamlines::anOrbitCloses()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 12);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.3 });
    QVERIFY(lines);
    bool closedFound = false;
    for (const auto& line : lines->lines())
        if (line.front() == line.back())
        {
            closedFound = true;
            QVERIFY(line.size() < 200);
        }
        else // cut by the edge of the grid
            QVERIFY(std::hypot(line.front().x(), line.front().y()) > 1.8);
    QVERIFY(closedFound);
}

void TestStreamlines::descendingGridsAreAccepted()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 7);
    std::vector<double> xd { 2.0, 1.0, 0.5, 0.0, -0.4, -1.0, -2.0 };
    std::vector<double> yd { 2.0, 1.2, 0.4, 0.0, -0.5, -1.3, -2.0 };
    std::vector<double> ud, vd;
    for (int i = 0; i < 7; ++i)
        for (int j = 0; j < 7; ++j)
        {
            ud.push_back(-yd[std::size_t(j)]);
            vd.push_back(xd[std::size_t(i)]);
        }
    std::vector<double> xa { -2.0, -1.0, -0.4, 0.0, 0.5, 1.0, 2.0 };
    std::vector<double> ya { -2.0, -1.3, -0.5, 0.0, 0.4, 1.2, 2.0 };
    std::vector<double> ua, va;
    for (int i = 0; i < 7; ++i)
        for (int j = 0; j < 7; ++j)
        {
            ua.push_back(-ya[std::size_t(j)]);
            va.push_back(xa[std::size_t(i)]);
        }
    const test_misuse::Scoped misuse;
    const auto descending = mPlot->axisRect()->streamlines(xd, yd, ud, vd, { .density = 0.5 });
    QVERIFY(descending);
    QCOMPARE(test_misuse::calls.size(), std::size_t(0));
    const auto ascending = mPlot->axisRect()->streamlines(xa, ya, ua, va, { .density = 0.5 });
    QVERIFY(ascending);
    QCOMPARE(descending->lines().size(), ascending->lines().size());
    QVERIFY(!descending->lines().empty());
    QCOMPARE(descending->lines().front().size(), ascending->lines().front().size());
    for (std::size_t i = 0; i < descending->lines().front().size(); ++i)
    {
        QVERIFY(QLineF(descending->lines().front()[i], ascending->lines().front()[i]).length() < 1e-6);
    }
}

void TestStreamlines::linesStopAtNaN()
{
    std::vector<double> x { 0.0, 0.25, 0.5, 0.75, 1.0 };
    std::vector<double> y { 0.0, 0.5, 1.0 };
    std::vector<double> u, v;
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 3; ++j)
        {
            u.push_back(i == 2 ? std::nan("") : 1.0);
            v.push_back(0.0);
        }
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.6 });
    QVERIFY(lines);
    QVERIFY(!lines->lines().empty());
    for (const auto& line : lines->lines())
        for (const QPointF& point : line)
            QVERIFY(point.x() <= 0.25 + 1e-9 || point.x() >= 0.75 - 1e-9);
}

void TestStreamlines::logAxisRangeStaysPositive()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(0.1, 100);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(0.1, 100);
    mLines = mPlot->axisRect()
                 ->streamlines(std::vector<double> { 1.0, 10.0 }, std::vector<double> { 2.0, 20.0 },
                               std::vector<double> { 0.0, 1.0, 1.0, 1.0 },
                               std::vector<double> { 1.0, 1.0, 0.0, 1.0 })
                 .get();
    QVERIFY(mLines);
    bool found = false;
    const QCPRange keys = mLines->getKeyRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(keys.lower > 0.0);
    const QCPRange values = mLines->getValueRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(values.lower > 0.0);
    drawLines(*mPlot);
}

void TestStreamlines::legendHasARow()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 8);
    const auto lines
        = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0, .name = QStringLiteral("flow") });
    QVERIFY(lines);
    mLines = lines.get();
    QCPLegend* legend = mPlot->legend.get();
    bool found = false;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPPlottableLegendItem*>(legend->item(i));
            item && item->plottable().get() == mLines)
            found = true;
    QVERIFY(found);
}

void TestStreamlines::setDataReplacesTheField()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 8);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0 });
    QVERIFY(lines);
    mLines = lines.get();
    drawLines(*mPlot);
    const int commands = Internals::recordedCommandCount(mLines->mCore);
    makeUniform(x, y, u, v, 8);
    mLines->setData(x, y, u, v);
    drawLines(*mPlot);
    QVERIFY(Internals::recordedCommandCount(mLines->mCore) != commands);
    QVERIFY(!mLines->lines().empty());
}

void TestStreamlines::mismatchedGridsAreRefusedAndChangeNothing()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 8);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0 });
    QVERIFY(lines);
    mLines = lines.get();
    const test_misuse::Scoped misuse;
    const int before = mPlot->plottableCount();
    const auto bad = mPlot->axisRect()->streamlines(
        std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 },
        std::vector<double> { 1.0, 2.0, 3.0 }, std::vector<double> { 1.0, 2.0, 3.0, 4.0 });
    QVERIFY(!bad);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mPlot->plottableCount(), before);
    mLines->setData(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 },
                    std::vector<double> { 1.0 }, std::vector<double> { 1.0 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
    QVERIFY(!mLines->lines().empty());
}

void TestStreamlines::invalidDensityIsRefused()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 8);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0 });
    QVERIFY(lines);
    mLines = lines.get();
    const test_misuse::Scoped misuse;
    mLines->setDensity(0.0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mLines->density(), 1.0);
}

namespace
{
//! The direction of a head: from the middle of its two feet to its tip.
QPointF headDirection(const QCPDrawList& recording)
{
    std::vector<const qcp::LineCmd*> strokes;
    for (const qcp::QCPDrawCommand& command : recording.commands)
        if (const auto* stroke = std::get_if<qcp::LineCmd>(&command))
            strokes.push_back(stroke);
    if (strokes.size() < 2)
        return { };
    const auto offset = [](const QCP::Position& at) { return std::get<QCP::DataOffset>(at).offset; };
    const QCP::PixelOffset tip = offset(strokes[0]->a);
    const QCP::PixelOffset left = offset(strokes[0]->b), right = offset(strokes[1]->b);
    const QPointF along(tip.dx - (left.dx + right.dx) / 2.0, tip.dy - (left.dy + right.dy) / 2.0);
    return along / std::hypot(along.x(), along.y());
}
}

void TestStreamlines::headsPointAlongTheLineOnScreen()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 6);
    std::ranges::fill(u, 1.0);
    std::ranges::fill(v, 1.0);
    mLines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.5 }).get();
    QVERIFY(mLines);
    const auto onScreen = [this]
    {
        const QPointF from = mLines->coordsToPixels(0.0, 0.0), to = mLines->coordsToPixels(1.0, 1.0);
        return (to - from) / std::hypot(to.x() - from.x(), to.y() - from.y());
    };
    const auto pointsAlong = [&]
    {
        drawLines(*mPlot);
        const QPointF head = headDirection(Internals::recordedList(mLines->mCore)), line = onScreen();
        return std::hypot(head.x() - line.x(), head.y() - line.y()) < 1e-6;
    };
    mPlot->xAxis->setRange(0.0, 1.0);
    mPlot->yAxis->setRange(0.0, 1.0);
    QVERIFY(pointsAlong());
    mPlot->yAxis->setRange(0.0, 5.0);
    QVERIFY(pointsAlong());
    mPlot->yAxis->setRangeReversed(true);
    QVERIFY(pointsAlong());
    mPlot->resize(600, 200);
    QVERIFY(pointsAlong());
}

void TestStreamlines::theHeadSitsHalfwayOnScreenOnALogAxis()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1.0, 100.0);
    mPlot->yAxis->setRange(0.0, 1.0);
    const std::vector<double> x { 1.0, 100.0 }, y { 0.0, 1.0 };
    const std::vector<double> u { 1.0, 1.0, 1.0, 1.0 }, v { 0.0, 0.0, 0.0, 0.0 };
    mLines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.05 }).get();
    QVERIFY(mLines);
    drawLines(*mPlot);
    QVERIFY(!mLines->lines().empty());
    const std::vector<QPointF>& line = mLines->lines().front();
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mLines->mCore).commands)
        if (const auto* stroke = std::get_if<qcp::LineCmd>(&command))
        {
            const double at = std::get<QCP::DataOffset>(stroke->a).at.x;
            const double middle = (mPlot->xAxis->coordToPixel(line.front().x())
                                   + mPlot->xAxis->coordToPixel(line.back().x()))
                / 2.0;
            // The middle lies on a segment that is straight in data: a pixel of its bend is allowed.
            QVERIFY(std::abs(mPlot->xAxis->coordToPixel(at) - middle) < 3.0);
            return;
        }
    QFAIL("no head was drawn");
}

void TestStreamlines::recordingsShareTheLines()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 6);
    mLines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.5 }).get();
    QVERIFY(mLines);
    drawLines(*mPlot);
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mLines->mCore).commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
        {
            QCOMPARE(line->points.get(), &mLines->lines().front());
            return;
        }
    QFAIL("no line was drawn");
}

void TestStreamlines::noLineIsNearAnother()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 20);
    const auto field = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0 });
    QVERIFY(field);
    const auto& lines = field->lines();
    QVERIFY(lines.size() > 10);
    const double nearest = 4.0 / 30 / 2; // half a spacing of the grid's span
    for (std::size_t a = 0; a < lines.size(); ++a)
        for (std::size_t b = a + 1; b < lines.size(); ++b)
            for (const QPointF& p : lines[a])
                for (const QPointF& q : lines[b])
                    QVERIFY(std::hypot(p.x() - q.x(), p.y() - q.y()) >= nearest * 0.999);
}

// A diagonal flow: a line used to end where it met a corner of a square another line had used.
void TestStreamlines::aLineIsLongWhereTheFieldIsSmooth()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 8);
    v.assign(v.size(), 0.7);
    const auto field = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0 });
    QVERIFY(field);
    for (const auto& line : field->lines())
    {
        const bool starts = line.front().x() < 0.02 || line.front().y() < 0.02;
        const bool ends = line.back().x() > 0.98 || line.back().y() > 0.98;
        QVERIFY(starts && ends);
    }
}

void TestStreamlines::aWeakFieldHasTheSameLines()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 12);
    const auto strong = mPlot->axisRect()->streamlines(x, y, u, v);
    for (std::vector<double>* part : { &u, &v })
        for (double& value : *part)
            value *= 1e-20;
    const auto weak = mPlot->axisRect()->streamlines(x, y, u, v);
    QVERIFY(strong && weak);
    QVERIFY(strong->lineCount() > 0);
    QCOMPARE(weak->lineCount(), strong->lineCount());
}

void TestStreamlines::aWorkerTracesTheLines()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 12);
    mLines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 2.0 }).get();
    QVERIFY(mLines);
    QVERIFY(mLines->busy());
    mPlot->replot(); // does not wait
    QCOMPARE(Internals::recordedCommandCount(mLines->mCore), 0);
    drawLines(*mPlot);
    const int dense = Internals::recordedCommandCount(mLines->mCore);
    QVERIFY(dense > 0);
    mLines->setDensity(1.0);
    mPlot->replot(); // the old lines stay until the new ones land
    QCOMPARE(Internals::recordedCommandCount(mLines->mCore), dense);
    drawLines(*mPlot);
    QVERIFY(Internals::recordedCommandCount(mLines->mCore) < dense);
    mLines->setDataSource(nullptr, nullptr);
    mPlot->replot();
    QCOMPARE(Internals::recordedCommandCount(mLines->mCore), 0);
}

void TestStreamlines::anExportHasTheLinesAtOnce()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 12);
    const QImage empty = mPlot->toPixmap().toImage();
    mLines = mPlot->axisRect()->streamlines(x, y, u, v).get();
    QVERIFY(mLines);
    mLines->setWantsLegend(false);
    const QImage first = mPlot->toPixmap().toImage();
    QVERIFY(first != empty);
    drawLines(*mPlot);
    QVERIFY(Internals::recordedCommandCount(mLines->mCore) > 0); // the screen has them too
    QCOMPARE(mPlot->toPixmap().toImage(), first);
}

void TestStreamlines::readingTheLinesGivesThoseOfTheLastChange()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 12);
    QCPStreamlines alone(x, y, u, v); // outside a plot
    const qsizetype sparse = alone.lineCount();
    QVERIFY(sparse > 0);
    alone.setDensity(2.0);
    QVERIFY(alone.lineCount() > sparse);
    alone.setDataSource(nullptr, nullptr);
    QCOMPARE(alone.lineCount(), qsizetype(0));
}

void TestStreamlines::aFieldTakenAwayWhileItIsTracedLeavesNoLines()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 12);
    mLines = mPlot->axisRect()->streamlines(x, y, u, v).get();
    QVERIFY(mLines && mLines->busy());
    const auto fieldU = mLines->mU, fieldV = mLines->mV;
    mLines->setDataSource(nullptr, nullptr);
    drawLines(*mPlot);
    QVERIFY(!mLines->busy());
    QCOMPARE(Internals::recordedCommandCount(mLines->mCore), 0);

    mLines->setDataSource(fieldU, fieldV);
    mLines->setDataSource(nullptr, nullptr);
    mLines->setDataSource(fieldU, fieldV); // the first job has not landed
    drawLines(*mPlot);
    QVERIFY(!mLines->busy());
    QVERIFY(Internals::recordedCommandCount(mLines->mCore) > 0);
}
