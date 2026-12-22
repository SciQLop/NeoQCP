#include "test-multi-datasource.h"
#include "qcustomplot.h"
#include "../misuse-recorder.h"
#include "datasource/soa-multi-datasource.h"
#include "datasource/growable-multi-datasource.h"
#include "datasource/row-major-multi-datasource.h"
#include "datasource/resampled-multi-datasource.h"
#include "plottables/plottable-waterfall.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>
#include <limits>
#include <ranges>
#include <span>
#include <type_traits>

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

// Helper: build an L1 cache with uniform keys and per-column values
static qcp::algo::GraphResamplerCache makeL1Cache(
    const std::vector<double>& keys,
    const std::vector<std::vector<double>>& columns)
{
    int N = static_cast<int>(columns.size());
    int sz = static_cast<int>(keys.size());
    qcp::algo::GraphResamplerCache cache;
    cache.level1.numColumns = N;
    cache.level1.keys = keys;
    // L1 is column-major: each column has `sz` entries (stride = sz)
    cache.level1.values.resize(N * sz);
    for (int c = 0; c < N; ++c)
        for (int i = 0; i < sz; ++i)
            cache.level1.values[c * sz + i] = columns[c][i];
    cache.sourceSize = sz;
    cache.columnCount = N;
    cache.cachedKeyRange = QCPRange(keys.front(), keys.back());
    return cache;
}

// The raw source behind a hand-built L1 cache: same rows, so L1 and raw agree.
static QCPSoAMultiDataSource<std::vector<double>, std::vector<double>> sourceOf(
    const std::vector<double>& keys, const std::vector<std::vector<double>>& columns)
{
    return {keys, columns};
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
    auto cache = makeL1Cache(keys, {vals});

    ViewportParams vp;
    vp.keyRange = QCPRange(0, 100);
    vp.plotWidthPx = 10; // l2Bins = 40
    auto result = qcp::algo::resampleL2Multi(cache, vp, sourceOf(keys, {vals}));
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
    auto cache = makeL1Cache(keys, {vals});

    ViewportParams vp;
    vp.keyRange = QCPRange(0, 100);
    vp.plotWidthPx = 10;
    auto result = qcp::algo::resampleL2Multi(cache, vp, sourceOf(keys, {vals}));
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
    auto cache = makeL1Cache(keys, {col0, col1});

    ViewportParams vp;
    vp.keyRange = QCPRange(0, 100);
    vp.plotWidthPx = 10;
    auto result = qcp::algo::resampleL2Multi(cache, vp, sourceOf(keys, {col0, col1}));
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
    auto cache = makeL1Cache(keys, {vals});

    ViewportParams vp;
    vp.keyRange = QCPRange(0, 4);
    vp.plotWidthPx = 100; // l2Bins = 400 >> 3 points
    auto result = qcp::algo::resampleL2Multi(cache, vp, sourceOf(keys, {vals}));
    QVERIFY(result == nullptr);
}

void TestMultiDataSource::l2MultiEmptyInput()
{
    qcp::algo::GraphResamplerCache cache;
    cache.level1.numColumns = 0;
    ViewportParams vp;
    vp.keyRange = QCPRange(0, 100);
    vp.plotWidthPx = 100;
    auto result = qcp::algo::resampleL2Multi(cache, vp, sourceOf({}, {}));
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

void TestMultiDataSource::rowMajorFloatBinsLikeSoaDouble()
{
    // Above the 1M-row threshold so binMinMaxMultiParallel really splits the work.
    const int n = 1'200'000, cols = 3;
    std::vector<double> keys(n);
    std::vector<float> rowMajor(static_cast<std::size_t>(n) * cols);
    std::vector<std::vector<double>> soa(cols, std::vector<double>(n));
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i * 0.5;
        for (int c = 0; c < cols; ++c)
        {
            float v = (i % 997 == c) ? std::numeric_limits<float>::quiet_NaN()
                                     : static_cast<float>(std::sin(i * 0.001 + c) * 100.0);
            rowMajor[static_cast<std::size_t>(i) * cols + c] = v;
            soa[c][i] = v;
        }
    }
    QCPRowMajorMultiDataSource<double, float> fast(
        std::span<const double>(keys), rowMajor.data(), n, cols, cols, qcp::unowned);
    std::vector<std::span<const double>> columns(soa.begin(), soa.end());
    QCPSoAMultiDataSource<std::span<const double>, std::span<const double>> reference(
        std::span<const double>(keys), std::move(columns), qcp::unowned);

    const QCPRange range(0, keys.back());
    for (bool parallel : {false, true})
    {
        auto bin = [&](const QCPMultiDataSource& src) {
            return parallel ? qcp::algo::binMinMaxMultiParallel(src, 0, n, range, 5000, true)
                            : qcp::algo::binMinMaxMulti(src, 0, n, range, 5000, true);
        };
        const auto got = bin(fast);
        const auto want = bin(reference);
        QCOMPARE(got.keys, want.keys);
        QCOMPARE(got.origin, want.origin);
        QCOMPARE(got.values.size(), want.values.size());
        for (std::size_t i = 0; i < want.values.size(); ++i)
        {
            if (std::isnan(want.values[i]))
                QVERIFY(std::isnan(got.values[i]));
            else
                QCOMPARE(got.values[i], want.values[i]);
        }
    }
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

void TestMultiDataSource::growableCloneKeepsTheGapThreshold()
{
    // I2/M2: the clone a busy append grows is handed to the pipeline before the next draw sets the
    // graph's threshold, so it must carry the source's own.
    QCPGrowableMultiDataSource source(std::vector<double>{0, 1, 2},
                                      std::vector<std::vector<double>>{{1, 2, 3}});
    source.setGapThreshold(0.0);
    auto copy = source.clone();
    QVERIFY(copy);
    QCOMPARE(copy->gapThreshold(), 0.0);
    QCOMPARE(copy->columnCount(), 1);
    QCOMPARE(copy->size(), 3);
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
// timestamp: the L1 bins (48 h / ~52k bins = 3.3 s each) hide ~80k raw points apiece there.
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

qcp::algo::GraphResamplerCache l1Of(const QCPMultiDataSource& src)
{
    std::any cache;
    qcp::algo::buildL1Cache(src, ViewportParams{}, cache);
    return std::any_cast<qcp::algo::GraphResamplerCache>(cache);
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
    // 500k raw points in view but only ~6 L1 bins: judging sparsity from L1 made the
    // graph draw every raw point on the GUI thread, each frame.
    const auto src = burstySource();
    const auto l1 = l1Of(*src);
    const auto vp = viewport(kBurstStart, kBurstStart + kBurstSeconds);

    const auto l2 = qcp::algo::resampleL2Multi(l1, vp, *src);
    QVERIFY(l2 != nullptr);
    QVERIFY2(l2->size() > 1000, "L2 resolution must come from the raw points, not ~6 L1 bins");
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
    // 2 h of baseline: ~2200 L1 bins in view (more than l2Bins entries), yet only ~2200 raw
    // points in the line-cache range, so the raw data is cheaper and exact.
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
