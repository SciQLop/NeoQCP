#include "test-streamlines.h"

#include "../misuse-recorder.h"
#include "qcustomplot.h"

#include <painting/draw-commands.h>

#include <cmath>
#include <variant>
#include <vector>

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
    mPlot->replot();
    int polylines = 0, heads = 0;
    for (const qcp::QCPDrawCommand& command : mLines->mCore.recordedList().commands)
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
            QVERIFY(std::holds_alternative<QCP::Data>(arrow->a));
            QVERIFY(std::holds_alternative<QCP::Data>(arrow->b));
        }
    }
    QVERIFY(polylines > 0);
    QCOMPARE(heads, 2 * polylines);
}

void TestStreamlines::densityAddsLines()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 8);
    const auto sparse = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.5 });
    QVERIFY(sparse);
    mPlot->replot();
    const int sparseLines = int(sparse->lines().size());
    const auto dense = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 2.0 });
    QVERIFY(dense);
    mPlot->replot();
    QVERIFY(int(dense->lines().size()) > sparseLines);
}

void TestStreamlines::costDoesNotFollowTheGrid()
{
    std::vector<double> x1, y1, u1, v1, x2, y2, u2, v2;
    makeUniform(x1, y1, u1, v1, 4);
    makeUniform(x2, y2, u2, v2, 40);
    const auto coarse = mPlot->axisRect()->streamlines(x1, y1, u1, v1, { .density = 1.0 });
    QVERIFY(coarse);
    mPlot->replot();
    const int coarseCommands = coarse->mCore.recordedCommandCount();
    const auto fine = mPlot->axisRect()->streamlines(x2, y2, u2, v2, { .density = 1.0 });
    QVERIFY(fine);
    mPlot->replot();
    QCOMPARE(fine->lines().size(), coarse->lines().size());
    QCOMPARE(fine->mCore.recordedCommandCount(), coarseCommands);
}

void TestStreamlines::panAndZoomReuseTheRecording()
{
    std::vector<double> x, y, u, v;
    makeVortex(x, y, u, v, 10);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 1.0 });
    QVERIFY(lines);
    mLines = lines.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mLines->mCore.recordingCount();
    mPlot->xAxis->setRange(-1.9, 2.1);
    mPlot->replot();
    QCOMPARE(mLines->mCore.recordingCount(), recorded);
    mPlot->xAxis->setRange(-1.0, 1.0);
    mPlot->replot();
    QCOMPARE(mLines->mCore.recordingCount(), recorded);
}

void TestStreamlines::clickSelectsTheField()
{
    std::vector<double> x, y, u, v;
    makeUniform(x, y, u, v, 6);
    const auto lines = mPlot->axisRect()->streamlines(x, y, u, v, { .density = 0.5 });
    QVERIFY(lines);
    mLines = lines.get();
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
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
    mLines = mPlot->axisRect()
                 ->streamlines(std::vector<double> { 1.0 }, std::vector<double> { 2.0 },
                               std::vector<double> { 0.0 }, std::vector<double> { 1.0 })
                 .get();
    QVERIFY(mLines);
    bool found = false;
    QCOMPARE(mLines->getKeyRange(found), QCPRange(1, 1));
    QVERIFY(found);
    QCOMPARE(mLines->getValueRange(found), QCPRange(2, 2));
    QVERIFY(found);
    mPlot->replot();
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
    mPlot->replot();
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
    mPlot->replot();
    const int commands = mLines->mCore.recordedCommandCount();
    makeUniform(x, y, u, v, 8);
    mLines->setData(x, y, u, v);
    mPlot->replot();
    QVERIFY(mLines->mCore.recordedCommandCount() != commands);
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
