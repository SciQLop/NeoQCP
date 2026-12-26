#include "test-multi-datasource.h"
#include "qcustomplot.h"
#include "../misuse-recorder.h"
#include "datasource/soa-multi-datasource.h"
#include "datasource/growable-multi-datasource.h"
#include "datasource/inner-pool.h"
#include "datasource/row-major-multi-datasource.h"
#include "datasource/resampled-multi-datasource.h"
#include "plottables/plottable-waterfall.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <iterator>
#include <numeric>
#include <random>
#include <vector>
#include <thread>
#include <QSemaphore>
#include <limits>
#include <ranges>
#include <span>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

void TestMultiDataSource::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
}

void TestMultiDataSource::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestMultiDataSource::soaOwningVector()
{
    std::vector<double> keys = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<std::vector<double>> cols = {
        {10.0, 20.0, 30.0, 40.0, 50.0},
        {-1.0, -2.0, -3.0, -4.0, -5.0},
        {0.5, 1.5, 2.5, 3.5, 4.5}
    };
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    QCOMPARE(src.columnCount(), 3);
    QCOMPARE(src.size(), 5);
    QVERIFY(!src.empty());
}

void TestMultiDataSource::soaViewSpan()
{
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<double> v0 = {10.0, 20.0, 30.0};
    std::vector<double> v1 = {-1.0, -2.0, -3.0};

    QCPSoAMultiDataSource<std::span<const double>, std::span<const double>> src(
        std::span<const double>(keys),
        {std::span<const double>(v0), std::span<const double>(v1)}, qcp::unowned);
    QCOMPARE(src.columnCount(), 2);
    QCOMPARE(src.size(), 3);
}

void TestMultiDataSource::soaColumnCount()
{
    std::vector<double> keys = {1.0};
    std::vector<std::vector<double>> cols;
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    QCOMPARE(src.columnCount(), 0);
}

void TestMultiDataSource::soaKeyAccess()
{
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<std::vector<double>> cols = {{10.0, 20.0, 30.0}};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    QCOMPARE(src.keyAt(0), 1.0);
    QCOMPARE(src.keyAt(1), 2.0);
    QCOMPARE(src.keyAt(2), 3.0);
}

void TestMultiDataSource::soaValueAccess()
{
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<std::vector<double>> cols = {
        {10.0, 20.0, 30.0},
        {-1.0, -2.0, -3.0}
    };
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    QCOMPARE(src.valueAt(0, 0), 10.0);
    QCOMPARE(src.valueAt(0, 2), 30.0);
    QCOMPARE(src.valueAt(1, 0), -1.0);
    QCOMPARE(src.valueAt(1, 2), -3.0);
}

void TestMultiDataSource::soaFindBeginEnd()
{
    std::vector<double> keys = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<std::vector<double>> cols = {{0.0, 0.0, 0.0, 0.0, 0.0}};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    QCOMPARE(src.findBegin(3.0, false), 2);
    QCOMPARE(src.findBegin(3.0, true), 1);
    QCOMPARE(src.findEnd(3.0, false), 3);
    QCOMPARE(src.findEnd(3.0, true), 4);
}

void TestMultiDataSource::soaKeyRange()
{
    std::vector<double> keys = {-2.0, 1.0, 3.0, 5.0};
    std::vector<std::vector<double>> cols = {{0.0, 0.0, 0.0, 0.0}};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    bool found = false;
    auto range = src.keyRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, -2.0);
    QCOMPARE(range.upper, 5.0);
}

void TestMultiDataSource::soaValueRangePerColumn()
{
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<std::vector<double>> cols = {
        {10.0, 20.0, 30.0},
        {-5.0, -15.0, -25.0}
    };
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    bool found = false;
    auto r0 = src.valueRange(0, found);
    QVERIFY(found);
    QCOMPARE(r0.lower, 10.0);
    QCOMPARE(r0.upper, 30.0);
    auto r1 = src.valueRange(1, found);
    QVERIFY(found);
    QCOMPARE(r1.lower, -25.0);
    QCOMPARE(r1.upper, -5.0);
}

void TestMultiDataSource::soaValueRangeWithKeyRestriction()
{
    std::vector<double> keys = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<std::vector<double>> cols = {{10.0, 50.0, 30.0, 20.0, 40.0}};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    bool found = false;
    auto range = src.valueRange(0, found, QCP::sdBoth, QCPRange(2.0, 4.0));
    QVERIFY(found);
    QCOMPARE(range.lower, 20.0);
    QCOMPARE(range.upper, 50.0);
}

void TestMultiDataSource::soaLinesInData()
{
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<std::vector<double>> cols = {
        {10.0, 20.0, 30.0},
        {-1.0, -2.0, -3.0}
    };
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    auto lines0 = src.linesInData(0, 0, 3, 0);
    auto lines1 = src.linesInData(1, 0, 3, 0);
    QCOMPARE(lines0.size(), std::size_t(3));
    QCOMPARE(lines1.size(), std::size_t(3));
    QCOMPARE(lines0[2], QPointF(3, 30));
    QCOMPARE(lines1[2], QPointF(3, -3));
}

void TestMultiDataSource::soaThinnedLinesKeepAFewPoints()
{
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<std::vector<double>> cols = {{10.0, 20.0, 30.0}};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    // 100 pixels per key: three points never thin.
    auto lines = src.linesInData(0, 0, 3, 0);
    auto thinned = src.linesInData(0, 0, 3, 100);
    QCOMPARE(thinned, lines);
}

void TestMultiDataSource::soaEmpty()
{
    std::vector<double> keys;
    std::vector<std::vector<double>> cols;
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    QCOMPARE(src.size(), 0);
    QVERIFY(src.empty());
    QCOMPARE(src.columnCount(), 0);
    bool found = false;
    QVERIFY(src.keyRange(found).size() == 0);
    QVERIFY(!found);
}

void TestMultiDataSource::soaMixedTypes()
{
    std::vector<float> keys = {1.0f, 2.0f, 3.0f};
    std::vector<std::vector<int>> cols = {{10, 20, 30}, {-1, -2, -3}};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));
    QCOMPARE(src.size(), 3);
    QCOMPARE(src.columnCount(), 2);
    QCOMPARE(src.keyAt(0), 1.0);
    QCOMPARE(src.valueAt(1, 2), -3.0);
}

void TestMultiDataSource::linesInDataNanProducesNanNotZero()
{
    // Reproducer: NaN values in data were mapped to pixel (0,0) instead of NaN,
    // causing the line extruder to draw diagonal fan lines to the top-left corner.
    constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> keys = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<std::vector<double>> cols = {{10.0, NaN, 30.0, NaN, 50.0}};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));

    auto lines = src.linesInData(0, 0, 5, 0);
    QCOMPARE(lines.size(), std::size_t(5));

    // Valid points must not be at (0,0)
    QVERIFY(lines[0].x() != 0 || lines[0].y() != 0);
    QVERIFY(lines[2].x() != 0 || lines[2].y() != 0);
    QVERIFY(lines[4].x() != 0 || lines[4].y() != 0);

    // NaN points must be NaN (so the extruder breaks the polyline), not (0,0)
    QVERIFY(qIsNaN(lines[1].x()) || qIsNaN(lines[1].y()));
    QVERIFY(qIsNaN(lines[3].x()) || qIsNaN(lines[3].y()));
}

void TestMultiDataSource::adaptiveSamplingInteriorNaNNoSpuriousBreaks()
{
    // The interval's closing point used to be derived as
    // intervalFirst + intervalCount - 1, but NaN samples are skipped WITHOUT
    // counting — with interior NaNs that index can land on a NaN, injecting a
    // spurious (NaN, NaN) line break (phantom gap) into gap-free data.
    constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

    const int N = 10000; // ~25 points/pixel on 400 px -> adaptive path
    std::vector<double> keys(N);
    std::vector<double> vals(N);
    for (int i = 0; i < N; ++i)
    {
        keys[i] = static_cast<double>(i); // uniform: no key gaps at all
        // every other sample NaN: the naive closing index hits NaN constantly
        vals[i] = (i % 2 == 1) ? NaN : std::sin(i * 0.01);
    }
    std::vector<std::vector<double>> cols = {std::move(vals)};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));

    auto result = src.linesInData(0, 0, N, 400.0 / N);
    QVERIFY(result.size() > 0);
    QVERIFY(result.size() < std::size_t(N / 2)); // the envelope ran

    // Keys have no gaps and adaptive sampling skips NaN values silently:
    // the output must not contain any NaN break point.
    int nanCount = 0;
    for (const auto& pt : result)
        if (qIsNaN(pt.x()) || qIsNaN(pt.y()))
            ++nanCount;
    QCOMPARE(nanCount, 0);
}

void TestMultiDataSource::adaptiveSamplingNanDoesNotPoisonMinMax()
{
    // Reproducer: if the first value in a pixel interval was NaN, minValue/maxValue
    // started as NaN and all subsequent valid values were lost (NaN comparisons
    // always return false), producing empty or NaN-filled output.
    constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

    // Dense data so adaptive sampling kicks in (needs dataCount >= maxCount).
    // 10000 points across a 400px widget → ~25 points per pixel → adaptive.
    const int N = 10000;
    std::vector<double> keys(N);
    std::vector<double> vals(N);
    for (int i = 0; i < N; ++i)
    {
        keys[i] = static_cast<double>(i);
        // Sprinkle NaN at interval boundaries (every 25th point)
        vals[i] = (i % 25 == 0) ? NaN : static_cast<double>(i * 0.1);
    }
    std::vector<std::vector<double>> cols = {std::move(vals)};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));

    auto result = src.linesInData(0, 0, N, 400.0 / N);
    QVERIFY(result.size() > 0);
    QVERIFY(result.size() < std::size_t(N)); // the envelope ran

    // Count valid (non-NaN) output points — must be the majority
    int validCount = 0;
    for (const auto& pt : result)
        if (!qIsNaN(pt.x()) && !qIsNaN(pt.y()))
            ++validCount;

    // Before the fix, NaN-poisoned intervals produced zero valid points.
    // With the fix, nearly all output points should be valid.
    QVERIFY2(validCount > int(result.size() / 2),
             qPrintable(QString("Only %1/%2 valid points").arg(validCount).arg(result.size())));

    // No point should be at pixel (0,0) — that was the old broken mapping
    for (const auto& pt : result)
    {
        if (qIsNaN(pt.x()) || qIsNaN(pt.y())) continue;
        QVERIFY2(pt.x() != 0.0 || pt.y() != 0.0,
                 "NaN data produced the point (0,0) instead of NaN gap");
    }
}

void TestMultiDataSource::linesInDataBreaksAtKeyGaps()
{
    // Reproducer: data with a large time gap (e.g. missing measurement period)
    // drew a straight line across the gap instead of breaking the polyline.
    // Keys: 1,2,3, [gap], 100,101,102
    std::vector<double> keys = {1.0, 2.0, 3.0, 100.0, 101.0, 102.0};
    std::vector<std::vector<double>> cols = {{10.0, 20.0, 30.0, 40.0, 50.0, 60.0}};
    QCPSoAMultiDataSource src(std::move(keys), std::move(cols));

    auto lines = src.linesInData(0, 0, 6, 0);

    // Must contain at least one NaN gap marker between the two data segments
    bool foundNanGap = false;
    for (const auto& pt : lines)
    {
        if (qIsNaN(pt.x()) || qIsNaN(pt.y()))
        {
            foundNanGap = true;
            break;
        }
    }
    QVERIFY2(foundNanGap, "No gap break found between key=3 and key=100");
}

void TestMultiDataSource::resampledLinesInDataBreaksAtKeyGaps()
{
    // Bin keys jump at both 3 -> 100 and 102 -> 200, but only the raw rows of the bin at 100
    // came after a gap in the data (ratio 66): the other jump is bins left empty by binning.
    qcp::algo::MultiColumnBinResult bins;
    bins.numColumns = 1;
    bins.keys = {1.0, 2.0, 3.0, 100.0, 101.0, 102.0, 200.0, 201.0};
    bins.values = {10.0, 20.0, 30.0, 40.0, 50.0, 60.0, 10.0, 20.0};
    bins.gapRatio = {0, 0, 0, 66, 0, 0, 1, 0};

    QCPResampledMultiDataSource src(std::move(bins));

    const auto lines = src.linesInData(0, 0, 8, 0);
    QCOMPARE(lines.size(), std::size_t(9));
    QVERIFY2(qIsNaN(lines[3].x()), "no break where the raw data had a gap");
    QCOMPARE(std::count_if(lines.begin(), lines.end(), [](const QPointF& p) { return qIsNaN(p.x()); }), 1);
}

void TestMultiDataSource::adaptiveSamplingBreaksAtKeyGaps()
{
    // Reproducer: the adaptive sampling path (the envelope) drew lines across key gaps because
    // it had no gap detection — only the unthinned path detected gaps.
    // Build data dense enough to trigger adaptive sampling: many points per
    // pixel, with a large gap in the middle.
    // Segment 1: keys [0, 500) step 0.1 => 5000 points
    // Segment 2: keys [10000, 10500) step 0.1 => 5000 points
    const int segSize = 5000;
    std::vector<double> keys(segSize * 2);
    std::vector<double> vals(segSize * 2);
    for (int i = 0; i < segSize; ++i)
    {
        keys[i] = i * 0.1;
        vals[i] = 1.0;
        keys[segSize + i] = 10000.0 + i * 0.1;
        vals[segSize + i] = 2.0;
    }

    // 500 pixels over 11100 keys: far fewer pixels than samples (forces the envelope)
    auto lines = qcp::algo::linesInData(keys, vals, 0, segSize * 2, 500.0 / 11100);
    QVERIFY(lines.size() < std::size_t(segSize));

    // Must contain at least one NaN gap marker between the two segments
    bool foundNanGap = false;
    for (const auto& pt : lines)
    {
        if (qIsNaN(pt.x()) || qIsNaN(pt.y()))
        {
            foundNanGap = true;
            break;
        }
    }
    QVERIFY2(foundNanGap,
             "Adaptive sampling: no gap break found between key=500 and key=10000");
}

// Each pixel's min and max used to be emitted min first. On a falling line the polyline then went
// up and down inside every pixel and looked thicker than a rising one.
void TestMultiDataSource::adaptiveSamplingFollowsFallingData()
{
    const int n = 20000;
    std::vector<double> keys(n), vals(n);
    for (int i = 0; i < n; ++i)
        keys[i] = i, vals[i] = -i;
    // A falling line never goes back up.
    const auto upTurns = [](const std::vector<QPointF>& pts) {
        int count = 0;
        for (std::size_t i = 1; i < pts.size(); ++i)
            if (pts[i].y() > pts[i - 1].y())
                ++count;
        return count;
    };
    const double pixelsPerKey = 500.0 / n;

    const auto single = qcp::algo::linesInData(keys, vals, 0, n, pixelsPerKey);
    QVERIFY(single.size() < std::size_t(n));
    QCOMPARE(upTurns(single), 0);

    QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> src(keys, {vals});
    const auto fromSource = src.linesInData(0, 0, n, pixelsPerKey);
    QVERIFY(fromSource.size() < std::size_t(n));
    QCOMPARE(upTurns(fromSource), 0);
}

// NaN means "no sample". The sparse path broke the line there, but the dense (zoomed-out)
// path skipped NaN, so a run of NaN wider than many pixels was bridged by a straight line.
void TestMultiDataSource::adaptiveSamplingBreaksAtNaNRuns()
{
    const int n = 20000;
    std::vector<double> keys(n), vals(n);
    for (int i = 0; i < n; ++i)
        keys[i] = i, vals[i] = (i >= 9000 && i < 11000) ? qQNaN() : 1.0;
    const auto hasBreak = [](const std::vector<QPointF>& pts) {
        return std::any_of(pts.begin(), pts.end(),
                           [](const QPointF& p) { return qIsNaN(p.x()) || qIsNaN(p.y()); });
    };
    const double pixelsPerKey = 500.0 / n;

    const auto single = qcp::algo::linesInData(keys, vals, 0, n, pixelsPerKey);
    QVERIFY(single.size() < std::size_t(n)); // the dense path ran
    QVERIFY2(hasBreak(single), "a NaN run is bridged when zoomed out");

    QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> src(keys, {vals});
    const auto fromSource = src.linesInData(0, 0, n, pixelsPerKey);
    QVERIFY(fromSource.size() < std::size_t(n));
    QVERIFY2(hasBreak(fromSource), "the source: a NaN run is bridged when zoomed out");

    // A hole narrower than a pixel stays invisible: every other sample NaN still draws a line.
    for (int i = 0; i < n; ++i)
        vals[i] = (i % 2) ? qQNaN() : 1.0;
    QVERIFY(!hasBreak(qcp::algo::linesInData(keys, vals, 0, n, pixelsPerKey)));
}

void TestMultiDataSource::rowMajorValueAt()
{
    // 3 rows, 2 columns, packed (stride == columns)
    //   row0: [10, 20]
    //   row1: [30, 40]
    //   row2: [50, 60]
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<double> values = {10, 20, 30, 40, 50, 60};
    QCPRowMajorMultiDataSource<double, double> src(
        std::span<const double>(keys), values.data(), 3, 2, 2, qcp::unowned);

    QCOMPARE(src.size(), 3);
    QCOMPARE(src.columnCount(), 2);
    QCOMPARE(src.keyAt(0), 1.0);
    QCOMPARE(src.keyAt(2), 3.0);
    QCOMPARE(src.valueAt(0, 0), 10.0); // col 0, row 0
    QCOMPARE(src.valueAt(1, 0), 20.0); // col 1, row 0
    QCOMPARE(src.valueAt(0, 1), 30.0); // col 0, row 1
    QCOMPARE(src.valueAt(1, 1), 40.0); // col 1, row 1
    QCOMPARE(src.valueAt(0, 2), 50.0); // col 0, row 2
    QCOMPARE(src.valueAt(1, 2), 60.0); // col 1, row 2
}

void TestMultiDataSource::rowMajorWithPadding()
{
    // 3 rows, 2 columns, stride=4 (2 padding elements per row)
    //   row0: [10, 20, __, __]
    //   row1: [30, 40, __, __]
    //   row2: [50, 60, __, __]
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<double> values = {10, 20, 99, 99,
                                   30, 40, 99, 99,
                                   50, 60, 99, 99};
    QCPRowMajorMultiDataSource<double, double> src(
        std::span<const double>(keys), values.data(), 3, 2, 4, qcp::unowned);

    QCOMPARE(src.size(), 3);
    QCOMPARE(src.columnCount(), 2);
    QCOMPARE(src.valueAt(0, 0), 10.0);
    QCOMPARE(src.valueAt(1, 0), 20.0);
    QCOMPARE(src.valueAt(0, 1), 30.0);
    QCOMPARE(src.valueAt(1, 1), 40.0);
    QCOMPARE(src.valueAt(0, 2), 50.0);
    QCOMPARE(src.valueAt(1, 2), 60.0);

    // Verify StridedColumnView sees the right values
    qcp::detail::StridedColumnView<double> col0(values.data() + 0, 3, 4);
    QCOMPARE(col0[0], 10.0);
    QCOMPARE(col0[1], 30.0);
    QCOMPARE(col0[2], 50.0);
    QCOMPARE(col0.size(), 3);
}

void TestMultiDataSource::rowMajorLinesInData()
{
    std::vector<double> keys = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<double> values = {10, 20,
                                   30, 40,
                                   50, 60,
                                   70, 80,
                                   90, 100};
    QCPRowMajorMultiDataSource<double, double> src(
        std::span<const double>(keys), values.data(), 5, 2, 2, qcp::unowned);

    auto lines0 = src.linesInData(0, 0, 5, 0);
    auto lines1 = src.linesInData(1, 0, 5, 0);
    QCOMPARE(lines0.size(), std::size_t(5));
    QCOMPARE(lines1.size(), std::size_t(5));
    QCOMPARE(lines0[4], QPointF(5, 90));
    QCOMPARE(lines1[4], QPointF(5, 100));

    auto thinned = src.linesInData(0, 0, 5, 80);
    QVERIFY(thinned.size() > 0);
    QVERIFY(thinned.size() <= 5);
}

void TestMultiDataSource::soaMismatchedColumnDegradesToEmpty()
{
    // A value column shorter than the keys must not become an OOB read
    // (release) or abort (debug): the source degrades to empty with a warning.
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<std::vector<double>> columns;
    columns.push_back({10.0, 20.0, 30.0});
    columns.push_back({40.0, 50.0}); // short column, wrong on purpose
    QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> src(
        std::move(keys), std::move(columns));

    QCOMPARE(src.size(), 0);
    QCOMPARE(src.columnCount(), 0);
    bool found = true;
    QVERIFY(src.keyRange(found).size() == 0);
    QVERIFY(!found);
}

void TestMultiDataSource::rowMajorInvalidShapeDegradesToEmpty()
{
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<double> values = {10, 20, 30, 40, 50, 60};

    {
        // keys shorter than rows
        QCPRowMajorMultiDataSource<double, double> src(
            std::span<const double>(keys.data(), 2), values.data(), 3, 2, 2, qcp::unowned);
        QCOMPARE(src.size(), 0);
        QCOMPARE(src.columnCount(), 0);
    }
    {
        // stride narrower than the column count
        QCPRowMajorMultiDataSource<double, double> src(
            std::span<const double>(keys), values.data(), 3, 2, 1, qcp::unowned);
        QCOMPARE(src.size(), 0);
    }
    {
        // null values with rows > 0
        QCPRowMajorMultiDataSource<double, double> src(
            std::span<const double>(keys), nullptr, 3, 2, 2, qcp::unowned);
        QCOMPARE(src.size(), 0);
    }
    {
        // rows == 0 with non-empty keys is a shape lie, not a genuinely
        // empty source: it must warn like the other mismatch paths
        QTest::ignoreMessage(QtWarningMsg,
            QRegularExpression("QCPRowMajorMultiDataSource: invalid shape"));
        QCPRowMajorMultiDataSource<double, double> src(
            std::span<const double>(keys), values.data(), 0, 2, 2, qcp::unowned);
        QCOMPARE(src.size(), 0);
    }
}

void TestMultiDataSource::rowMajorRefusesNegativeShape()
{
    const std::vector<double> keys = { 1.0, 2.0, 3.0 };
    const std::vector<double> values = { 10, 20, 30, 40, 50, 60 };
    {
        test_misuse::Scoped scoped;
        QCPRowMajorMultiDataSource<double, double> src(
            std::span<const double>(keys), values.data(), -1, 2, 2, qcp::unowned);
        QCOMPARE(src.size(), 0);
        QCOMPARE(src.columnCount(), 0);
        QCOMPARE(test_misuse::calls.size(), size_t(1));
    }
    {
        test_misuse::Scoped scoped;
        QCPRowMajorMultiDataSource<double, double> src(
            std::span<const double>(keys), values.data(), 3, -1, 2, qcp::unowned);
        QCOMPARE(src.size(), 0);
        QCOMPARE(src.columnCount(), 0);
        QCOMPARE(test_misuse::calls.size(), size_t(1));
    }
    {
        test_misuse::Scoped scoped;
        QCPRowMajorMultiDataSource<double, double> src(
            std::span<const double>(keys), values.data(), 3, 2, -1, qcp::unowned);
        QCOMPARE(src.size(), 0);
        QCOMPARE(src.columnCount(), 0);
        QCOMPARE(test_misuse::calls.size(), size_t(1));
    }
}

void TestMultiDataSource::graphViewRowMajorDataRefusesNegativeShape()
{
    QCPGraph* graph = mPlot->addGraph();
    graph->setData(std::vector<double> { 1.0, 2.0 }, std::vector<double> { 10.0, 20.0 });
    const std::vector<double> keys = { 1.0, 2.0 };
    const std::vector<double> values = { 10.0, 20.0 };
    {
        test_misuse::Scoped scoped;
        graph->viewRowMajorData(std::span<const double>(keys), values.data(), -1, 2,
                                qcp::unowned);
        QCOMPARE(test_misuse::calls.size(), size_t(1));
        QCOMPARE(graph->dataCount(), qsizetype{ 2 });
        graph->viewRowMajorData(std::span<const double>(keys), values.data(), 2, -1,
                                qcp::unowned);
        QCOMPARE(test_misuse::calls.size(), size_t(2));
        QCOMPARE(graph->dataCount(), qsizetype{ 2 });
    }
}

void TestMultiDataSource::sizesAreQsizetype()
{
    static_assert(std::is_same_v<decltype(std::declval<const QCPMultiDataSource&>().size()),
                                 qsizetype>);
    static_assert(std::is_same_v<decltype(std::declval<const QCPDataSource&>().size()),
                                 qsizetype>);
    static_assert(std::is_same_v<decltype(std::declval<const QCPDataSource2D&>().xSize()),
                                 qsizetype>);
    static_assert(std::is_same_v<decltype(std::declval<const QCPGraph&>().dataCount()),
                                 qsizetype>);
    QVERIFY(true);
}

void TestMultiDataSource::aSourceLargerThanIntMax()
{
    using Iota = decltype(std::views::iota(qsizetype{ 0 }, qsizetype{ INT_MAX } + 10));
    std::vector<Iota> columns;
    columns.emplace_back(std::views::iota(qsizetype{ 0 }, qsizetype{ INT_MAX } + 10));
    QCPSoAMultiDataSource<Iota, Iota> src(
        std::views::iota(qsizetype{ 0 }, qsizetype{ INT_MAX } + 10), std::move(columns),
        qcp::unowned);
    QCOMPARE(src.size(), qsizetype{ INT_MAX } + 10);
    QCOMPARE(src.keyAt(qsizetype{ INT_MAX } + 5), double(qsizetype{ INT_MAX } + 5));
    QCOMPARE(src.valueAt(0, qsizetype{ INT_MAX } + 5), double(qsizetype{ INT_MAX } + 5));
}

static QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> sourceOf(
    const std::vector<double>& keys, const std::vector<std::vector<double>>& columns)
{
    return {keys, columns};
}

static qcp::algo::RowSummary l1Of(const QCPMultiDataSource& src)
{
    std::any cache;
    qcp::algo::buildL1Cache(src, ViewportParams{}, cache);
    return std::any_cast<qcp::algo::RowSummary>(cache);
}

void TestMultiDataSource::l2MultiBasicMinMax()
{
    // 10000 uniform points in [0, 100), 1 column with values = key * 2.
    // With plotWidth=10 and kLevel2PixelMultiplier=4, l2Bins=40.
    // 10000 points >> 40 bins, so L2 kicks in.
    // Each bin covers 100/40 = 2.5 key-units = 250 L1 points.
    // For bin 0 (keys [0, 2.5)): min = 0*2 = 0, max = 249*0.01*2 ≈ 4.98
    const int N = 10000;
    std::vector<double> keys(N);
    std::vector<double> vals(N);
    for (int i = 0; i < N; ++i)
    {
        keys[i] = i * 0.01; // 0.00 .. 99.99
        vals[i] = keys[i] * 2.0;
    }
    const auto source = sourceOf(keys, {vals});

    ViewportParams vp;
    vp.keyRange = QCPRange(0, 100);
    vp.plotWidthPx = 10; // l2Bins = 40
    auto result = qcp::algo::resampleL2Multi(l1Of(source), vp, source);
    QVERIFY(result != nullptr);
    QCOMPARE(result->columnCount(), 1);
    QVERIFY(result->size() > 0);

    // Every output point should have a valid (non-NaN) value
    for (int i = 0; i < result->size(); ++i)
        QVERIFY2(!std::isnan(result->valueAt(0, i)),
                 qPrintable(QString("NaN at index %1").arg(i)));

    // The overall min/max across the L2 output should match the input range
    bool found = false;
    auto vr = result->valueRange(0, found);
    QVERIFY(found);
    QVERIFY(vr.lower < 1.0);   // close to 0
    QVERIFY(vr.upper > 198.0); // close to 200
}

void TestMultiDataSource::l2MultiNanSkipped()
{
    // Verify NaN values in L1 don't poison L2 bins.
    const int N = 10000;
    constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> keys(N);
    std::vector<double> vals(N);
    for (int i = 0; i < N; ++i)
    {
        keys[i] = i * 0.01;
        vals[i] = (i % 10 == 0) ? NaN : 5.0; // every 10th is NaN, rest = 5
    }
    const auto source = sourceOf(keys, {vals});

    ViewportParams vp;
    vp.keyRange = QCPRange(0, 100);
    vp.plotWidthPx = 10;
    auto result = qcp::algo::resampleL2Multi(l1Of(source), vp, source);
    QVERIFY(result != nullptr);

    // All output values should be exactly 5.0 (min and max of non-NaN data)
    for (int i = 0; i < result->size(); ++i)
    {
        double v = result->valueAt(0, i);
        if (std::isnan(v)) continue; // empty-bin sentinels converted to NaN
        QCOMPARE(v, 5.0);
    }
}

void TestMultiDataSource::l2MultiMultiColumnConsistency()
{
    // Two columns with different value ranges — verify they don't cross-contaminate.
    const int N = 10000;
    std::vector<double> keys(N);
    std::vector<double> col0(N), col1(N);
    for (int i = 0; i < N; ++i)
    {
        keys[i] = i * 0.01;
        col0[i] = 1.0;    // constant 1
        col1[i] = 1000.0; // constant 1000
    }
    const auto source = sourceOf(keys, {col0, col1});

    ViewportParams vp;
    vp.keyRange = QCPRange(0, 100);
    vp.plotWidthPx = 10;
    auto result = qcp::algo::resampleL2Multi(l1Of(source), vp, source);
    QVERIFY(result != nullptr);
    QCOMPARE(result->columnCount(), 2);

    for (int i = 0; i < result->size(); ++i)
    {
        double v0 = result->valueAt(0, i);
        double v1 = result->valueAt(1, i);
        if (!std::isnan(v0)) QCOMPARE(v0, 1.0);
        if (!std::isnan(v1)) QCOMPARE(v1, 1000.0);
    }
}

void TestMultiDataSource::l2MultiSparseReturnNull()
{
    // When visible points <= l2Bins, resampleL2Multi should return nullptr
    // (the caller uses raw data instead).
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<double> vals = {10.0, 20.0, 30.0};
    const auto source = sourceOf(keys, {vals});

    ViewportParams vp;
    vp.keyRange = QCPRange(0, 4);
    vp.plotWidthPx = 100; // l2Bins = 400 >> 3 points
    auto result = qcp::algo::resampleL2Multi(l1Of(source), vp, source);
    QVERIFY(result == nullptr);
}

void TestMultiDataSource::l2MultiEmptyInput()
{
    ViewportParams vp;
    vp.keyRange = QCPRange(0, 100);
    vp.plotWidthPx = 100;
    auto result = qcp::algo::resampleL2Multi(qcp::algo::RowSummary(), vp, sourceOf({}, {}));
    QVERIFY(result == nullptr);
}

void TestMultiDataSource::rowMajorExposesTypedRawColumns()
{
    // Speasy hands over (N, k) row-major float32 arrays: the binning kernels need
    // their raw layout, not a virtual valueAt() per element.
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<float> values = {10, 20, 30, 40, 50, 60};
    QCPRowMajorMultiDataSource<double, float> src(
        std::span<const double>(keys), values.data(), 3, 2, 2, qcp::unowned);

    QCOMPARE(src.rawKeyData(), keys.data());
    const QCPRawColumn col = src.rawColumn(1);
    QVERIFY(col.type == QCPRawColumn::Type::Float);
    QCOMPARE(col.data, static_cast<const void*>(values.data() + 1));
    QCOMPARE(col.stride, std::ptrdiff_t(2));
}

void TestMultiDataSource::soaFloatExposesTypedRawColumn()
{
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<float> col0 = {1, 2, 3};
    QCPSoAMultiDataSource<std::span<const double>, std::span<const float>> src(
        std::span<const double>(keys), {std::span<const float>(col0)}, qcp::unowned);

    const QCPRawColumn col = src.rawColumn(0);
    QVERIFY(col.type == QCPRawColumn::Type::Float);
    QCOMPARE(col.data, static_cast<const void*>(col0.data()));
    QCOMPARE(col.stride, std::ptrdiff_t(1));
    QVERIFY(!src.rawColumn(src.columnCount()));
}

void TestMultiDataSource::integerColumnHasNoRawColumn()
{
    std::vector<double> keys = {1.0, 2.0};
    std::vector<int> values = {1, 2, 3, 4};
    QCPRowMajorMultiDataSource<double, int> src(
        std::span<const double>(keys), values.data(), 2, 2, 2, qcp::unowned);
    QVERIFY(!src.rawColumn(0));
    QCOMPARE(src.valueAt(1, 1), 4.0);
}

void TestMultiDataSource::genericLinesInDataHonoursGapThreshold()
{
    // The waterfall adapter computes its lines from a transformed window: it must honour the
    // threshold too (SciQLopPlots#118), with and without thinning.
    auto irregular = std::make_shared<QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{0, 1, 5, 6, 12}, std::vector<std::vector<double>>{{1, 0, 1, 0, 0}});
    QCPWaterfallDataAdapter adapter(irregular, {0.0}, {1.0}, 1.0);
    std::vector<qsizetype> indices;
    const auto hasBreak = [](const std::vector<QPointF>& pts) {
        return std::any_of(pts.begin(), pts.end(),
                           [](const QPointF& p) { return std::isnan(p.x()) || std::isnan(p.y()); });
    };
    const auto lines = [&] { return adapter.linesInData(0, 0, 5, 0, &indices); };
    const auto optimized = [&] { return adapter.linesInData(0, 0, 5, 30, &indices); };
    QVERIFY(hasBreak(lines()) && hasBreak(optimized()));

    adapter.setGapThreshold(0);
    QVERIFY(!hasBreak(lines()));
    QVERIFY(!hasBreak(optimized()));
}

void TestMultiDataSource::aSnapshotKeepsTheGapThreshold()
{
    // A job reads the snapshot before the next draw sets the graph's threshold on anything.
    QCPGrowableMultiDataSource source(std::vector<double>{0, 1, 2},
                                      std::vector<std::vector<double>>{{1, 2, 3}});
    source.setGapThreshold(0.0);
    const auto snapshot = source.snapshot();
    QVERIFY(snapshot);
    QCOMPARE(snapshot->gapThreshold(), 0.0);
    QCOMPARE(snapshot->columnCount(), 1);
    QCOMPARE(snapshot->size(), 3);
}

namespace {
using Growable = QCPGrowableMultiDataSource;

//! Rows a test keeps for itself: keys and two columns.
struct PlainRows
{
    std::vector<double> keys;
    std::vector<double> first;
    std::vector<double> second;

    void insert(std::size_t at, double key, double a, double b)
    {
        const auto offset = static_cast<std::ptrdiff_t>(at);
        keys.insert(keys.begin() + offset, key);
        first.insert(first.begin() + offset, a);
        second.insert(second.begin() + offset, b);
    }
    void erase(std::ptrdiff_t from, std::ptrdiff_t to)
    {
        for (auto* column : { &keys, &first, &second })
            column->erase(column->begin() + from, column->begin() + to);
    }
};

//! Keys 0, 10, 20...
PlainRows plainRows(int count)
{
    PlainRows rows;
    for (int i = 0; i < count; ++i)
        rows.insert(rows.keys.size(), 10.0 * i, i + 0.25, -i);
    return rows;
}

Growable sourceWith(const PlainRows& rows) { return Growable(rows.keys, std::vector { rows.first, rows.second }); }

bool holds(const QCPMultiDataSource& source, const PlainRows& rows)
{
    if (source.size() != static_cast<qsizetype>(rows.keys.size()) || source.columnCount() != 2)
        return false;
    for (std::size_t i = 0; i < rows.keys.size(); ++i)
    {
        const auto row = static_cast<qsizetype>(i);
        if (source.keyAt(row) != rows.keys[i] || source.valueAt(0, row) != rows.first[i]
            || source.valueAt(1, row) != rows.second[i])
            return false;
    }
    return true;
}

using SourceEdit = std::function<bool(Growable&)>;
using PlainEdit = std::function<void(PlainRows&)>;
} // namespace

Q_DECLARE_METATYPE(SourceEdit)
Q_DECLARE_METATYPE(PlainEdit)

void TestMultiDataSource::aSnapshotIsFree()
{
    constexpr int rows = 1'000'000;
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    const Growable source(std::move(keys), std::vector<std::vector<double>> { std::vector<double>(rows, 1.0) });
    const auto snapshot = source.snapshot();
    QCOMPARE(snapshot->rawKeyData(), source.rawKeyData());
    QCOMPARE(snapshot->rawColumn(0).data, source.rawColumn(0).data);
    QCOMPARE(snapshot->size(), rows);
}

void TestMultiDataSource::aSnapshotNeverChanges_data()
{
    QTest::addColumn<bool>("withRoom");
    QTest::addColumn<SourceEdit>("edit");
    QTest::addColumn<PlainEdit>("plainEdit");

    const auto block = [](double firstKey)
    {
        return SourceEdit([firstKey](Growable& source)
                          { return source.append({ firstKey, firstKey + 1 }, { { 1, 2 }, { 3, 4 } }); });
    };
    const auto plainBlock = [](std::size_t at, double firstKey)
    {
        return PlainEdit(
            [at, firstKey](PlainRows& rows)
            {
                rows.insert(at, firstKey, 1, 3);
                rows.insert(at + 1, firstKey + 1, 2, 4);
            });
    };
    const SourceEdit oneRow = [](Growable& source)
    {
        const double values[] = { 7, 8 };
        return source.append(1e6, values);
    };
    const SourceEdit oneRowInTheMiddle = [](Growable& source)
    {
        const double values[] = { 7, 8 };
        return source.append(5005, values);
    };
    for (const bool withRoom : { false, true })
    {
        const auto row = [withRoom](const char* name, const SourceEdit& edit, const PlainEdit& plainEdit)
        { QTest::addRow("%s, %s", name, withRoom ? "room" : "no room") << withRoom << edit << plainEdit; };
        row("append", block(1e6), plainBlock(1000, 1e6));
        row("one row", oneRow, [](PlainRows& rows) { rows.insert(1000, 1e6, 7, 8); });
        row("middle insert", block(5001), plainBlock(501, 5001));
        row("one row in the middle", oneRowInTheMiddle, [](PlainRows& rows) { rows.insert(501, 5005, 7, 8); });
        row("before the first row", block(-10), plainBlock(0, -10));
        row("removeBefore", [](Growable& source) { return source.removeBefore(100); },
            [](PlainRows& rows) { rows.erase(0, 10); });
        row("removeAfter", [](Growable& source) { return source.removeAfter(100); },
            [](PlainRows& rows) { rows.erase(11, 1000); });
        row("removeBetween", [](Growable& source) { return source.removeBetween(100, 200); },
            [](PlainRows& rows) { rows.erase(10, 21); });
    }
}

void TestMultiDataSource::aSnapshotNeverChanges()
{
    QFETCH(bool, withRoom);
    QFETCH(SourceEdit, edit);
    QFETCH(PlainEdit, plainEdit);
    const PlainRows original = plainRows(1000);
    PlainRows expected = original;
    Growable source = sourceWith(plainRows(withRoom ? 999 : 1000));
    if (withRoom)
        QVERIFY(source.append({ 9990 }, { { 999.25 }, { -999 } }));
    QCOMPARE(source.room() > 2, withRoom);

    auto snapshot = source.snapshot();
    QVERIFY(edit(source));
    plainEdit(expected);
    QVERIFY(holds(*snapshot, original));
    QVERIFY(holds(source, expected));

    snapshot.reset(); // nobody shares the rows any more: the same edit in place
    Growable alone = sourceWith(original);
    QVERIFY(edit(alone));
    QVERIFY(holds(alone, expected));
}

static std::vector<double> keysOf(const Growable& rows)
{
    return { rows.rawKeyData(), rows.rawKeyData() + rows.size() };
}

void TestMultiDataSource::aTailCutThenAnAppendLeavesTheSnapshotAlone()
{
    Growable source(std::vector<double> { 0.0, 1.0 }, std::vector<std::vector<double>> { { 5.0, 6.0 } });
    const double values[] = { 7, 8 };
    QVERIFY(source.append(2.0, std::span(values, 1))); // leaves room behind the last row
    QVERIFY(source.room() > 0);
    const auto snapshot = source.snapshot();
    QVERIFY(source.removeAfter(1.0));
    QVERIFY(source.append(3.0, std::span(values + 1, 1)));

    QCOMPARE(keysOf(*snapshot), (std::vector<double> { 0, 1, 2 }));
    QCOMPARE(snapshot->valueAt(0, 2), 7.0);
    QCOMPARE(keysOf(source), (std::vector<double> { 0, 1, 3 }));
}

void TestMultiDataSource::twoSnapshotsOfOneSource()
{
    Growable source = sourceWith(plainRows(100));
    PlainRows expected = plainRows(100);
    const auto append = [&](double key)
    {
        expected.insert(expected.keys.size(), key, 1, 2);
        const double values[] = { 1, 2 };
        return source.append(key, values);
    };
    const auto before = source.snapshot();
    QVERIFY(append(2000));
    const PlainRows after = expected;
    const auto between = source.snapshot();
    QVERIFY(append(2001));
    QVERIFY(holds(*before, plainRows(100)));
    QVERIFY(holds(*between, after));
    QVERIFY(holds(source, expected));
    QCOMPARE(source.size(), 102);
}

void TestMultiDataSource::anAppendAfterARemovalOfAllRowsLeavesTheSnapshotAlone()
{
    const double value[] = { 9 };
    Growable source;
    QVERIFY(source.append({ 0, 1, 2 }, { { 0, 1, 2 } }));
    const auto snapshot = source.snapshot();
    QVERIFY(source.removeBefore(10));
    QVERIFY(source.append(5, value));
    QCOMPARE(keysOf(*snapshot), (std::vector<double> { 0, 1, 2 }));
    QCOMPARE(keysOf(source), (std::vector<double> { 5 }));
}

// The new row is read before the present ones move over it.
void TestMultiDataSource::aRowOfTheSourceItselfIsInserted()
{
    Growable source;
    QVERIFY(source.append({ 0, 1, 2, 3, 4 }, { { 10, 11, 12, 13, 14 } }));
    QVERIFY(source.room() > 0);
    const double* rows = source.rawKeyData();
    const auto* values = static_cast<const double*>(source.rawColumn(0).data);
    QVERIFY(source.append(0.5, { values + 3, 1 }));
    QCOMPARE(source.rawKeyData(), rows);
    std::vector<double> held;
    for (qsizetype i = 0; i < source.size(); ++i)
        held.push_back(source.valueAt(0, i));
    QCOMPARE(held, (std::vector<double> { 10, 13, 11, 12, 13, 14 }));
}

// Both columns of the new row are read from the first column of the source.
void TestMultiDataSource::rowsOfTheSourceItselfAreAppended()
{
    Growable source(std::vector<double> { 0, 1, 2 }, std::vector<std::vector<double>> { { 10, 11, 12 }, { 20, 21, 22 } });
    std::vector<double> firstColumn { 10, 11, 12 }, secondColumn { 20, 21, 22 };
    std::vector<bool> hadRoom;
    for (int i = 0; i < 6; ++i)
    {
        hadRoom.push_back(source.room() > 0);
        const auto* values = static_cast<const double*>(source.rawColumn(0).data);
        QVERIFY(source.append(3 + i, { values + i, 2 }));
        firstColumn.push_back(firstColumn[std::size_t(i)]);
        secondColumn.push_back(firstColumn[std::size_t(i + 1)]);
    }
    QCOMPARE(hadRoom, (std::vector<bool> { false, true, true, true, true, false }));
    for (qsizetype i = 0; i < source.size(); ++i)
    {
        QCOMPARE(source.valueAt(0, i), firstColumn[std::size_t(i)]);
        QCOMPARE(source.valueAt(1, i), secondColumn[std::size_t(i)]);
    }
}

void TestMultiDataSource::aFrontRemovalMovesNoRow()
{
    Growable source = sourceWith(plainRows(100));
    const double* rows = source.rawKeyData();
    QCOMPARE(source.firstRowNumber(), 0);
    QVERIFY(source.removeBefore(100));
    QCOMPARE(source.rawKeyData(), rows + 10);
    QCOMPARE(source.firstRowNumber(), 10);
    QCOMPARE(source.snapshot()->firstRowNumber(), 10);
}

void TestMultiDataSource::editsReportWhatTheyDid()
{
    using Edit = std::tuple<qsizetype, qsizetype, bool>;
    const auto lastEdit = [](const Growable& source)
    {
        const auto& edit = source.lastEdit();
        return Edit { edit.removedFront, edit.added, edit.other };
    };
    const QVector<double> five { 1000, 1001, 1002, 1003, 1004 };
    Growable source = sourceWith(plainRows(100));
    QCOMPARE(lastEdit(source), Edit(0, 0, false));
    QVERIFY(source.append(five, { five, five }));
    QCOMPARE(lastEdit(source), Edit(0, 5, false));
    QVERIFY(source.removeBefore(30));
    QCOMPARE(lastEdit(source), Edit(3, 0, false));
    QVERIFY(!source.removeBefore(30)); // nothing left to remove: no edit
    QCOMPARE(lastEdit(source), Edit(3, 0, false));
    QVERIFY(source.append({ 55 }, { { 1 }, { 1 } }));
    QVERIFY(std::get<2>(lastEdit(source)));
    const double row[] = { 1, 1 };
    QVERIFY(source.append(2000, row));
    QCOMPARE(lastEdit(source), Edit(0, 1, false));
    QVERIFY(source.append(56, row));
    QVERIFY(std::get<2>(lastEdit(source)));
    QVERIFY(source.append({}, { {}, {} }));
    QCOMPARE(lastEdit(source), Edit(0, 0, false));
    QVERIFY(source.removeAfter(900));
    QVERIFY(std::get<2>(lastEdit(source)));
    QVERIFY(source.append({ 1000 }, { { 1 }, { 1 } }));
    QVERIFY(source.removeBetween(100, 200));
    QVERIFY(std::get<2>(lastEdit(source)));

    Growable crossed(std::vector<double> { 0.0, 2.0 }, std::vector<std::vector<double>> { { 0.0, 0.0 } });
    QVERIFY(crossed.append({ 3, 1 }, { { 3, 1 } })); // sorted first: 1 lands in the middle
    QVERIFY(std::get<2>(lastEdit(crossed)));
    Growable touching(std::vector<double> { 0.0, 2.0 }, std::vector<std::vector<double>> { { 0.0, 0.0 } });
    QVERIFY(touching.append({ 2, 3 }, { { 2, 3 } }));
    QCOMPARE(lastEdit(touching), Edit(0, 2, false));
}

void TestMultiDataSource::setDataKeepsTheCallersVector()
{
    std::vector<double> keys { 0, 1, 2 };
    std::vector<double> values { 5, 6, 7 };
    const double* keyRows = keys.data();
    const double* valueRows = values.data();
    std::vector<std::vector<double>> columns;
    columns.push_back(std::move(values));
    const Growable source(std::move(keys), std::move(columns));
    QCOMPARE(source.rawKeyData(), keyRows);
    QCOMPARE(source.rawColumn(0).data, static_cast<const void*>(valueRows));
    QCOMPARE(source.room(), 0);
}

void TestMultiDataSource::gapsFollowEveryEdit()
{
    Growable source = sourceWith(plainRows(100));
    QVERIFY(!source.gapsBefore(0, 100).hasAnyGap);
    QVERIFY(source.removeBefore(100));
    QVector<double> keys;
    for (int i = 0; i < 10; ++i)
        keys.push_back(1000 + 10 * i + (i >= 5 ? 500 : 0)); // a hole before the sixth
    QVERIFY(source.append(keys, { keys, keys }));
    const auto gaps = source.gapsBefore(0, 100);
    for (qsizetype i = 0; i < 100; ++i)
        QCOMPARE(bool(gaps[i]), i == 95);
}

void TestMultiDataSource::equalKeysKeepTheirOrder()
{
    // Rows of one key stay in the order they came, one by one or as a block.
    Growable source(std::vector<double> { 0.0, 1.0, 1.0, 2.0 }, std::vector<std::vector<double>> { { 0.0, 1.0, 2.0, 3.0 } });
    QVERIFY(source.append({ 1, 1.5 }, { { 10, 11 } }));
    const double value[] = { 20 };
    QVERIFY(source.append(1.0, value));
    QVERIFY(source.append({ -1, 0 }, { { 30, 31 } })); // wholly before the first row
    const auto* values = static_cast<const double*>(source.rawColumn(0).data);
    QCOMPARE(std::vector<double>(values, values + source.size()),
             (std::vector<double> { 30, 0, 31, 1, 2, 10, 20, 11, 3 }));
}

void TestMultiDataSource::blocksMergeLikeAPlainMerge_data()
{
    QTest::addColumn<bool>("shared");
    QTest::newRow("in place") << false;
    QTest::newRow("beside a snapshot") << true;
}

// Blocks of every density, with many equal keys. The values are unique, so they tell the order.
void TestMultiDataSource::blocksMergeLikeAPlainMerge()
{
    QFETCH(bool, shared);
    using Row = std::pair<double, double>;
    const auto keysFirst = [](const Row& a, const Row& b) { return a.first < b.first; };
    std::mt19937 random(7);
    double nextValue = 0;
    const auto block = [&](int count, int keyCount)
    {
        std::vector<Row> rows;
        for (int i = 0; i < count; ++i)
            rows.emplace_back(double(random() % unsigned(keyCount)), nextValue++);
        std::ranges::stable_sort(rows, keysFirst);
        return rows;
    };
    for (const int added : { 2, 10, 300, 3000 })
    {
        const std::vector<Row> old = block(1000, 400);
        std::vector<Row> fresh = block(added, 400);
        fresh.front().first = 100.5; // among the old rows, never wholly before or behind them
        std::ranges::stable_sort(fresh, keysFirst);
        std::vector<Row> expected;
        std::ranges::merge(old, fresh, std::back_inserter(expected), keysFirst); // old first when equal

        QVector<double> keys, values;
        for (const auto& [key, value] : old)
        {
            keys.push_back(key);
            values.push_back(value);
        }
        Growable source;
        QVERIFY(source.append(keys, { values }));
        QVERIFY(source.append(1e9, std::span<const double>(&nextValue, 1)));
        QVERIFY(source.removeAfter(1e8)); // some room is left now
        keys.clear();
        values.clear();
        for (const auto& [key, value] : fresh)
        {
            keys.push_back(key);
            values.push_back(value);
        }
        const auto snapshot = shared ? source.snapshot() : nullptr;
        const bool inPlace = !shared && source.room() >= added;
        const double* rowsBefore = source.rawKeyData();
        QVERIFY(source.append(keys, { values }));
        QCOMPARE(source.rawKeyData() == rowsBefore, inPlace);
        QCOMPARE(source.size(), static_cast<qsizetype>(expected.size()));
        for (std::size_t i = 0; i < expected.size(); ++i)
            QCOMPARE(Row(source.keyAt(qsizetype(i)), source.valueAt(0, qsizetype(i))), expected[i]);
    }
}

void TestMultiDataSource::aBlockWronglySaidToBeSortedLosesNoRow()
{
    for (const bool shared : { false, true })
    {
        Growable source;
        QVERIFY(source.append({ 0, 10, 20, 30 }, { QVector<double> { 0, 1, 2, 3 } }));
        QVERIFY(source.append({ 40, 50 }, { QVector<double> { 4, 5 } }));
        const auto snapshot = shared ? source.snapshot() : nullptr;
        QVERIFY(source.append({ 25, 5, 35 }, { QVector<double> { 6, 7, 8 } }, true));
        const auto* values = static_cast<const double*>(source.rawColumn(0).data);
        std::vector<double> held(values, values + source.size());
        std::ranges::sort(held);
        QCOMPARE(held, (std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7, 8 }));
    }
}

namespace {
//! Enough values for the copy to be a worker's work: 150 000 rows of two columns.
constexpr int kBigRows = 150'000;
} // namespace

void TestMultiDataSource::aRoomCopyTakesTheRowsAddedMeanwhile()
{
    Growable source = sourceWith(plainRows(kBigRows));
    PlainRows expected = plainRows(kBigRows);
    const double values[] = { 1, 2 };
    const auto append = [&]
    {
        const double key = expected.keys.back() + 1;
        expected.insert(expected.keys.size(), key, 1, 2);
        return source.append(key, values);
    };
    QVERIFY(append()); // no room at all: copied at once
    QVERIFY(!source.needsRoomAhead());
    QVERIFY(source.removeBefore(50));
    expected.erase(0, 5);

    auto copy = source.roomCopy();
    const qsizetype roomBefore = source.room();
    for (int i = 0; i < 10; ++i)
        QVERIFY(append());
    QVERIFY(source.removeBefore(100));
    expected.erase(0, 5);
    copy.make();
    const double* oldRows = source.rawKeyData();
    QVERIFY(source.adopt(copy));
    QVERIFY(source.rawKeyData() != oldRows);
    QVERIFY(source.room() > roomBefore);
    QCOMPARE(source.firstRowNumber(), 10);
    QVERIFY(holds(source, expected));
    QVERIFY(append());
    QVERIFY(holds(source, expected));
    QVERIFY(!source.adopt(copy)); // already used
    oldRows = source.rawKeyData();
    QVERIFY(source.removeAfter(expected.keys.back() - 0.5));
    QCOMPARE(source.rawKeyData(), oldRows); // the copy does not see the rows any more
}

void TestMultiDataSource::aRoomCopyOfOtherRowsIsRefused_data()
{
    QTest::addColumn<SourceEdit>("edit");
    QTest::newRow("tail cut") << SourceEdit([](Growable& source) { return source.removeAfter(1000); });
    QTest::newRow("middle insert")
        << SourceEdit([](Growable& source) { return source.append({ 5 }, { { 1 }, { 1 } }); });
    QTest::newRow("removal in the middle")
        << SourceEdit([](Growable& source) { return source.removeBetween(100, 200); });
}

void TestMultiDataSource::aRoomCopyOfOtherRowsIsRefused()
{
    QFETCH(SourceEdit, edit);
    Growable source = sourceWith(plainRows(kBigRows));
    auto copy = source.roomCopy();
    copy.make();
    QVERIFY(edit(source));
    const double* rows = source.rawKeyData();
    QVERIFY(!source.adopt(copy));
    QCOMPARE(source.rawKeyData(), rows);
}

void TestMultiDataSource::aRoomCopyOfAnotherSourceIsRefused()
{
    const Growable source = sourceWith(plainRows(10));
    Growable other = sourceWith(plainRows(10));
    auto copy = source.roomCopy();
    copy.make();
    QVERIFY(!other.adopt(copy));
}

namespace {
using AnySource = std::shared_ptr<const QCPMultiDataSource>;

//! Keys 0, 0, 1, 1, 2... of type \a K, and two columns of type \a V, a view of each as they are.
template <typename K, typename V>
AnySource columnsOf(qsizetype rows)
{
    std::vector<K> keys(static_cast<std::size_t>(rows));
    std::vector<std::vector<V>> columns(2, std::vector<V>(keys.size()));
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        keys[i] = static_cast<K>(i / 2);
        columns[0][i] = static_cast<V>(i % 100);
        columns[1][i] = static_cast<V>(3 * i);
    }
    return std::make_shared<QCPSoAMultiDataSource<std::vector<K>, std::vector<V>>>(std::move(keys), std::move(columns));
}

template <typename V>
AnySource rowMajorOf(qsizetype rows)
{
    constexpr qsizetype stride = 3;
    struct Grid
    {
        std::vector<double> keys;
        std::vector<V> values;
    };
    const auto grid = std::make_shared<Grid>();
    for (qsizetype i = 0; i < rows; ++i)
        grid->keys.push_back(static_cast<double>(i));
    for (qsizetype i = 0; i < rows * stride; ++i)
        grid->values.push_back(static_cast<V>(i % 1000));
    return std::make_shared<QCPRowMajorMultiDataSource<double, V>>(std::span<const double>(grid->keys),
                                                                   grid->values.data(), rows, 2, stride, grid);
}

//! Gives its rows through the virtual functions only. Its second column can throw.
class SlowSource final : public QCPMultiDataSource
{
public:
    explicit SlowSource(AnySource rows, bool throws = false) : mRows(std::move(rows)), mThrows(throws) { }
    int columnCount() const override { return mRows->columnCount(); }
    qsizetype size() const override { return mRows->size(); }
    double keyAt(qsizetype i) const override { return mRows->keyAt(i); }
    double valueAt(int column, qsizetype i) const override
    {
        if (mThrows && column == 1)
            throw std::runtime_error("no such value");
        return mRows->valueAt(column, i);
    }
    QCPRange keyRange(bool& found, QCP::SignDomain sd) const override { return mRows->keyRange(found, sd); }
    QCPRange valueRange(int column, bool& found, QCP::SignDomain sd, const QCPRange& keys) const override
    { return mRows->valueRange(column, found, sd, keys); }
    qsizetype findBegin(double key, bool expanded) const override { return mRows->findBegin(key, expanded); }
    qsizetype findEnd(double key, bool expanded) const override { return mRows->findEnd(key, expanded); }

private:
    AnySource mRows;
    bool mThrows;
};

//! The first row that differs, -1 without one.
qsizetype firstDifference(const QCPMultiDataSource& a, const QCPMultiDataSource& b)
{
    for (qsizetype i = 0; i < a.size(); ++i)
    {
        if (a.keyAt(i) != b.keyAt(i))
            return i;
        for (int c = 0; c < a.columnCount(); ++c)
            if (a.valueAt(c, i) != b.valueAt(c, i))
                return i;
    }
    return -1;
}
} // namespace

Q_DECLARE_METATYPE(AnySource)

void TestMultiDataSource::aRoomCopyOfAnySourceHasItsRows_data()
{
    QTest::addColumn<AnySource>("rows");
    QTest::addColumn<qsizetype>("waiting");
    for (const qsizetype rows : { 0, 1, 2, 4095, 4096, 4097, 200'000 })
    {
        const auto row = [&](const char* kind, AnySource source)
        {
            for (const qsizetype waiting : { qsizetype(0), 2 * rows + 1 })
                QTest::addRow("%s, %lld rows, %lld wait", kind, qlonglong(rows), qlonglong(waiting)) << source << waiting;
        };
        row("double", columnsOf<double, double>(rows));
        row("float", columnsOf<float, float>(rows));
        row("int64", columnsOf<std::int64_t, std::int64_t>(rows));
        row("double keys, int64 values", columnsOf<double, std::int64_t>(rows));
        row("strided double", rowMajorOf<double>(rows));
        row("strided float", rowMajorOf<float>(rows));
        row("strided int16", rowMajorOf<std::int16_t>(rows));
        row("no raw columns", std::make_shared<SlowSource>(columnsOf<double, double>(rows)));
    }
    QTest::newRow("no columns") << AnySource(std::make_shared<Growable>()) << qsizetype(10);
}

void TestMultiDataSource::aRoomCopyOfAnySourceHasItsRows()
{
    QFETCH(AnySource, rows);
    QFETCH(qsizetype, waiting);
    auto copy = Growable::roomCopyOf(rows, waiting);
    QVERIFY(!copy.takeSource()); // not made yet
    copy.make();
    const auto own = copy.takeSource();
    QVERIFY(own);
    QCOMPARE(own->size(), rows->size());
    QCOMPARE(own->columnCount(), rows->columnCount());
    QCOMPARE(firstDifference(*own, *rows), -1);
    QVERIFY(own->room() >= waiting);
    QCOMPARE(own->firstRowNumber(), 0);
}

namespace {
//! Keeps threads of the inner pool busy, as the copy of another graph does.
class BusyInnerPool
{
public:
    explicit BusyInnerPool(int threads) : mThreads(threads)
    {
        for (int i = 0; i < threads; ++i)
            qcp::algo::innerPool().start([this] { mGate.acquire(); });
    }
    ~BusyInnerPool()
    {
        letGo();
        qcp::algo::innerPool().waitForDone();
    }
    Q_DISABLE_COPY_MOVE(BusyInnerPool)

    void letGo() { mGate.release(std::exchange(mThreads, 0)); }

private:
    QSemaphore mGate;
    int mThreads;
};
} // namespace

void TestMultiDataSource::aRoomCopyDoesNotWaitForAPoolThatIsBusy_data()
{
    QTest::addColumn<int>("freeThreads");
    QTest::newRow("no thread is free") << 0;
    QTest::newRow("one is") << 1;
}

void TestMultiDataSource::aRoomCopyDoesNotWaitForAPoolThatIsBusy()
{
    QFETCH(int, freeThreads);
    const AnySource rows = rowMajorOf<double>(300'000);
    qcp::algo::innerPool().waitForDone();
    BusyInnerPool busy(qcp::algo::innerPool().maxThreadCount() - freeThreads);
    auto copy = Growable::roomCopyOf(rows, 0);
    QSemaphore made;
    std::thread worker([&] { copy.make(); made.release(); });
    const bool isMade = made.tryAcquire(1, 10'000);
    busy.letGo(); // else a copy that waits for the pool never ends
    worker.join();
    QVERIFY(isMade);
    const auto own = copy.takeSource();
    QVERIFY(own);
    QCOMPARE(firstDifference(*own, *rows), -1);
}

void TestMultiDataSource::aRoomCopyKeepsTheRowNumbersAndTheGapThreshold()
{
    Growable source = sourceWith(plainRows(100));
    source.setGapThreshold(7);
    QVERIFY(source.removeBefore(50));
    auto copy = Growable::roomCopyOf(source.snapshot(), 0);
    copy.make();
    const auto own = copy.takeSource();
    QVERIFY(own);
    PlainRows expected = plainRows(100);
    expected.erase(0, 5);
    QVERIFY(holds(*own, expected));
    QCOMPARE(own->firstRowNumber(), 5);
    QCOMPARE(own->gapThreshold(), 7.0);
}

void TestMultiDataSource::aRoomCopyOfUnsortedKeysFails_data()
{
    QTest::addColumn<std::vector<double>>("keys");
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf = std::numeric_limits<double>::infinity();
    using Keys = std::vector<double>;
    QTest::newRow("two rows swapped") << Keys { 0, 2, 1, 3 };
    QTest::newRow("the last one") << Keys { 0, 1, 2, 1 };
    QTest::newRow("NaN in front") << Keys { nan, 1, 2 };
    QTest::newRow("NaN in the middle") << Keys { 0, nan, 2 };
    QTest::newRow("NaN at the end") << Keys { 0, 1, nan };
    QTest::newRow("only NaN") << Keys { nan };
    QTest::newRow("infinite at the end") << Keys { 0, 1, inf };
    QTest::newRow("infinite in front") << Keys { -inf, 1, 2 };
}

// setData() sorts such keys, or refuses them: the copy leaves it to that.
void TestMultiDataSource::aRoomCopyOfUnsortedKeysFails()
{
    QFETCH(std::vector<double>, keys);
    const std::vector<double> values(keys.size(), 1.0);
    auto copy = Growable::roomCopyOf(
        std::make_shared<QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>>(
            std::move(keys), std::vector<std::vector<double>> { values }), 0);
    copy.make();
    QVERIFY(!copy.takeSource());
}

void TestMultiDataSource::aRoomCopyFailsWithItsColumn_data()
{
    QTest::addColumn<int>("rows");
    QTest::newRow("on the calling thread") << 10;
    QTest::newRow("on several threads") << 200'000;
}

void TestMultiDataSource::aRoomCopyFailsWithItsColumn()
{
    QFETCH(int, rows);
    auto copy = Growable::roomCopyOf(std::make_shared<SlowSource>(columnsOf<double, double>(rows), true), 0);
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, copy.make());
    QVERIFY(!copy.takeSource());
}

void TestMultiDataSource::growableBlockAppendsDoNotMoveTheRowsEachTime()
{
    constexpr int rows = 10'000;
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    QCPGrowableMultiDataSource source(std::move(keys),
                                      std::vector<std::vector<double>>{std::vector<double>(rows)});
    int keyMoves = 0;
    int valueMoves = 0;
    for (int i = 0; i < 1'000; ++i)
    {
        const auto* keysBefore = source.rawKeyData();
        const auto* valuesBefore = source.rawColumn(0).data;
        const double next = rows + 2.0 * i;
        QVERIFY(source.append(QVector<double>{next, next + 1}, {QVector<double>{1.0, 2.0}}));
        keyMoves += source.rawKeyData() != keysBefore;
        valueMoves += source.rawColumn(0).data != valuesBefore;
    }
    QCOMPARE(source.size(), rows + 2'000);
    QVERIFY2(keyMoves <= 2, qPrintable(QString::number(keyMoves)));
    QVERIFY2(valueMoves <= 2, qPrintable(QString::number(valueMoves)));
}

namespace {

using BurstySource = QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>;

constexpr double kBaselineSpan = 48 * 3600.0;
constexpr double kBurstStart = 10 * 3600.0;
constexpr double kBurstSeconds = 20.0;

// A sample every 10 s over 48 h, plus a 20 s burst of 25 samples per ms sharing each
// timestamp: most of the rows are in 20 s of the 48 h.
std::shared_ptr<BurstySource> burstySource()
{
    std::vector<double> keys;
    for (double t = 0; t < kBaselineSpan; t += 10.0)
        keys.push_back(t);
    for (int ms = 0; ms < kBurstSeconds * 1000; ++ms)
        keys.insert(keys.end(), 25, kBurstStart + ms * 1e-3);
    std::sort(keys.begin(), keys.end());
    std::vector<double> values(keys.size());
    for (std::size_t i = 0; i < keys.size(); ++i)
        values[i] = static_cast<double>(i % 1000);
    return std::make_shared<BurstySource>(std::move(keys), std::vector<std::vector<double>>{std::move(values)});
}

ViewportParams viewport(double lo, double hi)
{
    ViewportParams vp;
    vp.keyRange = QCPRange(lo, hi);
    vp.plotWidthPx = 1000; // l2Bins = 4000
    return vp;
}

} // namespace

void TestMultiDataSource::l2MultiBinsRawPointsInsideBurst()
{
    // 500k raw points in a 1/8640th of the key range: a summary too coarse there made the graph
    // draw every raw point on the GUI thread, each frame.
    const auto src = burstySource();
    const auto l1 = l1Of(*src);
    const auto vp = viewport(kBurstStart, kBurstStart + kBurstSeconds);

    const auto l2 = qcp::algo::resampleL2Multi(l1, vp, *src);
    QVERIFY(l2 != nullptr);
    QVERIFY2(l2->size() > 1000, "L2 must be as fine as the view");
    QVERIFY(l2->size() <= 2 * 4000);
    bool found = false;
    const auto range = l2->valueRange(0, found);
    QVERIFY(found);
    QCOMPARE(range.lower, 0.0);
    QCOMPARE(range.upper, 999.0);
}

void TestMultiDataSource::l2MultiCountsBurstInLineCacheMargin()
{
    // The view holds one raw point, but the line cache also covers one view width on each
    // side, and the burst sits there: drawing raw would still scan the whole burst.
    const auto src = burstySource();
    const auto l1 = l1Of(*src);
    const auto vp = viewport(kBurstStart - 10.0, kBurstStart);

    QVERIFY(qcp::algo::resampleL2Multi(l1, vp, *src) != nullptr);
}

void TestMultiDataSource::l2MultiFewRawPointsReturnNull()
{
    // 2 h of baseline: only ~2200 raw points in the line-cache range, fewer than the bins, so the
    // raw data is cheaper and exact.
    const auto src = burstySource();
    const auto l1 = l1Of(*src);
    const auto vp = viewport(30 * 3600.0, 32 * 3600.0);

    QVERIFY(qcp::algo::resampleL2Multi(l1, vp, *src) == nullptr);
}

void TestMultiDataSource::gapsBeforeMatchesTheLineBreaks()
{
    QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> src(
        std::vector<double>{0, 1, 2, 3, 10, 11, 12},
        std::vector<std::vector<double>>{{0, 1, 2, 3, 4, 5, 6}});
    src.setGapThreshold(1.5);
    const auto gaps = src.gapsBefore(0, 7);
    QCOMPARE(gaps.size(), 7);
    QVERIFY(gaps.hasAnyGap);
    for (int i = 0; i < 7; ++i)
        QCOMPARE(int(gaps[i]), i == 4 ? 1 : 0);
}

namespace {
// 1 for each row of [0, rows) that linesInData starts with a NaN break (values must be NaN-free).
std::vector<int> lineBreaks(const std::vector<QPointF>& lines, int rows)
{
    std::vector<int> breaks(rows, 0);
    int row = 0;
    for (const QPointF& p : lines)
    {
        if (!qIsNaN(p.x()))
            ++row;
        else if (row < rows)
            breaks[row] = 1;
    }
    return breaks;
}

std::vector<int> gapFlags(const qcp::algo::GapVector& gaps, int rows)
{
    std::vector<int> flags(rows, 0);
    for (int i = 0; i < rows; ++i)
        flags[i] = gaps.hasAnyGap && gaps[i] ? 1 : 0;
    return flags;
}

// Bin keys evenly spaced: only the ratios say where the raw data broke. Row 2 holds NaN rows
// (+inf), row 4 a step 5x its neighbours.
QCPResampledMultiDataSource resampledWithGaps()
{
    qcp::algo::MultiColumnBinResult bins;
    bins.numColumns = 1;
    bins.keys = {0, 1, 2, 3, 4, 5, 6, 7};
    bins.values = {1, 2, 3, 4, 5, 6, 7, 8};
    bins.gapRatio = {0, 0, std::numeric_limits<float>::infinity(), 0, 5, 0, 1, 0};
    return QCPResampledMultiDataSource(std::move(bins));
}
} // namespace

void TestMultiDataSource::resampledGapsBeforeBreaksAtNaNBinsAndThresholdGaps()
{
    auto src = resampledWithGaps();
    src.setGapThreshold(2);
    QCOMPARE(gapFlags(src.gapsBefore(0, 8), 8), (std::vector<int>{0, 0, 1, 0, 1, 0, 0, 0}));
    src.setGapThreshold(0); // gap detection off: NaN rows still break
    QCOMPARE(gapFlags(src.gapsBefore(0, 8), 8), (std::vector<int>{0, 0, 1, 0, 0, 0, 0, 0}));
    src.setGapThreshold(2);
    QCOMPARE(gapFlags(src.gapsBefore(3, 8), 5), (std::vector<int>{0, 1, 0, 0, 0}));
}

void TestMultiDataSource::gapsBeforeEqualsTheLineBreaksOfEverySource()
{
    std::vector<double> keys = {0, 1, 2, 3, 10, 11, 12, 30, 31};
    std::vector<double> values = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> soa(
        std::vector<double>(keys), std::vector<std::vector<double>>{values});
    QCPRowMajorMultiDataSource<double, double> rowMajor(
        std::span<const double>(keys), values.data(), 9, 1, 1, qcp::unowned);
    auto resampled = resampledWithGaps();
    const auto check = [&](QCPMultiDataSource& src, int begin, int end, const char* name) {
        src.setGapThreshold(2);
        const auto lines = src.linesInData(0, begin, end, 0);
        const auto expected = lineBreaks(lines, end - begin);
        QVERIFY2(std::count(expected.begin(), expected.end(), 1) > 0, name);
        QVERIFY2(gapFlags(src.gapsBefore(begin, end), end - begin) == expected, name);
    };
    check(soa, 0, 9, "SoA");
    check(soa, 2, 9, "SoA, from row 2");
    check(rowMajor, 0, 9, "row-major");
    check(rowMajor, 2, 9, "row-major, from row 2");
    check(resampled, 0, 8, "resampled");
    check(resampled, 3, 8, "resampled, from row 3");
}

namespace
{
// Only what a source of the user must have: its lines and gaps are those of the base class.
class PlainSource final : public QCPMultiDataSource
{
public:
    PlainSource(std::vector<double> keys, std::vector<double> values)
            : mRows(std::move(keys), std::vector<std::vector<double>> { std::move(values) }) { }
    int columnCount() const override { return 1; }
    qsizetype size() const override { return mRows.size(); }
    double keyAt(qsizetype i) const override { return mRows.keyAt(i); }
    double valueAt(int column, qsizetype i) const override { return mRows.valueAt(column, i); }
    QCPRange keyRange(bool& found, QCP::SignDomain sd) const override { return mRows.keyRange(found, sd); }
    QCPRange valueRange(int column, bool& found, QCP::SignDomain sd, const QCPRange& keys) const override
    { return mRows.valueRange(column, found, sd, keys); }
    qsizetype findBegin(double key, bool expanded) const override { return mRows.findBegin(key, expanded); }
    qsizetype findEnd(double key, bool expanded) const override { return mRows.findEnd(key, expanded); }

private:
    QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> mRows;
};
}

void TestMultiDataSource::aGapDoesNotDependOnTheRowsAskedFor_data()
{
    QTest::addColumn<std::shared_ptr<QCPMultiDataSource>>("source");
    QTest::addColumn<QCPScale>("scale");
    // Steps of 10, one of 600, one of 700, then steps of 1, a repeated key and a lone far row.
    static const std::vector<double> keys { -20, -10, 0, 600, 1300, 1301, 1302, 1302, 1303, 1e7 };
    static const std::vector<double> values(keys.size(), 1.0);
    const int rows = int(keys.size());
    for (const auto& [name, scale] : { std::pair("linear", QCPScale()), std::pair("symlog", QCPScale::symlog(10)) })
    {
        const auto add = [&](const char* kind, std::shared_ptr<QCPMultiDataSource> source)
        { QTest::addRow("%s, %s", kind, name) << std::move(source) << scale; };
        const auto columns = std::make_shared<QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>>(
            std::vector(keys), std::vector<std::vector<double>> { values });
        add("columns", columns);
        add("row major", std::make_shared<QCPRowMajorMultiDataSource<double, double>>(
                             std::span<const double>(keys), values.data(), rows, 1, 1, qcp::unowned));
        add("growable", std::make_shared<QCPGrowableMultiDataSource>(
                            std::vector(keys), std::vector<std::vector<double>> { values }));
        add("waterfall", std::make_shared<QCPWaterfallDataAdapter>(columns, QVector<double> { 0.0 },
                                                                   QVector<double> { 1.0 }, 1.0));
        add("the user's", std::make_shared<PlainSource>(std::vector(keys), std::vector(values)));
    }
}

void TestMultiDataSource::aGapDoesNotDependOnTheRowsAskedFor()
{
    QFETCH(std::shared_ptr<QCPMultiDataSource>, source);
    QFETCH(QCPScale, scale);
    const int rows = int(source->size());
    const std::vector<int> all = gapFlags(source->gapsBefore(0, rows, false, scale), rows);
    QVERIFY(std::ranges::count(all, 1) >= 2);
    for (int begin = 0; begin < rows; ++begin)
        for (int end = begin + 1; end <= rows; ++end)
            for (const bool cache : { false, true })
            {
                std::vector<int> want(all.begin() + begin, all.begin() + end);
                want.front() = 0; // that step starts outside
                const int count = end - begin;
                const QByteArray asked = QByteArray("rows ") + QByteArray::number(begin) + " to " + QByteArray::number(end);
                QVERIFY2(gapFlags(source->gapsBefore(begin, end, cache, scale), count) == want, asked);
                QVERIFY2(lineBreaks(source->linesInData(0, begin, end, 0, nullptr, scale, cache), count) == want, asked);
            }
}

void TestMultiDataSource::gapsBeforeOffByZeroThreshold()
{
    QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> src(
        std::vector<double>{0, 1, 2, 3, 10, 11, 12},
        std::vector<std::vector<double>>{{0, 1, 2, 3, 4, 5, 6}});
    src.setGapThreshold(0);
    QVERIFY(!src.gapsBefore(0, 7).hasAnyGap);
}

void TestMultiDataSource::gapsBeforeRowMajor()
{
    std::vector<double> keys = {0, 1, 2, 3, 10, 11, 12};
    std::vector<double> values = {0, 1, 2, 3, 4, 5, 6};
    QCPRowMajorMultiDataSource<double, double> src(
        std::span<const double>(keys), values.data(), 7, 1, 1, qcp::unowned);
    src.setGapThreshold(1.5);
    const auto gaps = src.gapsBefore(0, 7);
    QVERIFY(gaps.hasAnyGap);
    for (int i = 0; i < 7; ++i)
        QCOMPARE(int(gaps[i]), i == 4 ? 1 : 0);
}
