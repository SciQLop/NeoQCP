#include "test-datasource2d.h"
#include "../retire-helper.h"
#include "../misuse-recorder.h"
#include <qcustomplot.h>
#include <datasource/algorithms-2d.h>
#include <datasource/grid-source-2d.h>
#include <datasource/soa-datasource-2d.h>
#include <datasource/resample.h>
#include <QtTest/QtTest>
#include <QTemporaryFile>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <ranges>
#include <span>

void TestDataSource2D::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
}

void TestDataSource2D::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestDataSource2D::algo2dFindXBegin()
{
    std::vector<double> x = {1.0, 2.0, 3.0, 4.0, 5.0};
    QCOMPARE(qcp::algo2d::findXBegin(x, 2.5), 1);
    QCOMPARE(qcp::algo2d::findXBegin(x, 1.0), 0);
    QCOMPARE(qcp::algo2d::findXBegin(x, 0.5), 0);
    QCOMPARE(qcp::algo2d::findXBegin(x, 5.5), 4);
}

void TestDataSource2D::algo2dFindXEnd()
{
    std::vector<double> x = {1.0, 2.0, 3.0, 4.0, 5.0};
    QCOMPARE(qcp::algo2d::findXEnd(x, 3.5), 4);
    QCOMPARE(qcp::algo2d::findXEnd(x, 5.0), 5);
    QCOMPARE(qcp::algo2d::findXEnd(x, 0.5), 1);
}

void TestDataSource2D::algo2dXRange()
{
    std::vector<double> x = {1.0, 3.0, 5.0};
    bool found = false;
    auto range = qcp::algo2d::xRange(x, found);
    QVERIFY(found);
    QCOMPARE(range.lower, 1.0);
    QCOMPARE(range.upper, 5.0);
}

void TestDataSource2D::algo2dYRange()
{
    std::vector<double> y = {10.0, 20.0, 30.0};
    bool found = false;
    auto range = qcp::algo2d::yRange(y, found);
    QVERIFY(found);
    QCOMPARE(range.lower, 10.0);
    QCOMPARE(range.upper, 30.0);
}

void TestDataSource2D::algo2dZRange()
{
    // 3x2 grid: x=[0,1,2], ySize=2, z=[1,2, 3,4, 5,6]
    std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    bool found = false;

    // Full range
    auto range = qcp::algo2d::zRange(z, 2, found);
    QVERIFY(found);
    QCOMPARE(range.lower, 1.0);
    QCOMPARE(range.upper, 6.0);

    // Visible x window [1, 3) → rows 1 and 2 → z values {3,4,5,6}
    found = false;
    range = qcp::algo2d::zRange(z, 2, found, 1, 3);
    QVERIFY(found);
    QCOMPARE(range.lower, 3.0);
    QCOMPARE(range.upper, 6.0);
}

void TestDataSource2D::soa2dUniformY()
{
    std::vector<double> x = {1.0, 2.0, 3.0};
    std::vector<double> y = {10.0, 20.0};
    std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    QCOMPARE(src.xSize(), 3);
    QCOMPARE(src.ySize(), 2);
    QVERIFY(!src.yIs2D());
    QCOMPARE(src.xAt(0), 1.0);
    QCOMPARE(src.xAt(2), 3.0);
    QCOMPARE(src.yAt(0, 0), 10.0);
    QCOMPARE(src.yAt(2, 1), 20.0);
    QCOMPARE(src.zAt(0, 0), 1.0);
    QCOMPARE(src.zAt(2, 1), 6.0);
}

void TestDataSource2D::soa2dVariableY()
{
    std::vector<double> x = {1.0, 2.0};
    std::vector<double> y = {10.0, 20.0, 30.0, 11.0, 21.0, 31.0};
    std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    QCOMPARE(src.xSize(), 2);
    QCOMPARE(src.ySize(), 3);
    QVERIFY(src.yIs2D());
    QCOMPARE(src.yAt(0, 0), 10.0);
    QCOMPARE(src.yAt(0, 2), 30.0);
    QCOMPARE(src.yAt(1, 0), 11.0);
    QCOMPARE(src.yAt(1, 2), 31.0);
}

void TestDataSource2D::soa2dSpanView()
{
    double x[] = {1.0, 2.0, 3.0};
    float y[] = {10.0f, 20.0f};
    double z[] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};

    QCPSoADataSource2D<std::span<const double>, std::span<const float>, std::span<const double>>
        src(std::span{x}, std::span{y}, std::span{z}, qcp::unowned);

    QCOMPARE(src.xSize(), 3);
    QCOMPARE(src.ySize(), 2);
    QVERIFY(!src.yIs2D());
    QCOMPARE(src.yAt(0, 0), 10.0);
    QCOMPARE(src.zAt(1, 0), 3.0);
}

void TestDataSource2D::soa2dMixedTypes()
{
    std::vector<double> x = {1.0, 2.0};
    std::vector<float> y = {10.0f, 20.0f, 30.0f};
    std::vector<int> z = {1, 2, 3, 4, 5, 6};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    QCOMPARE(src.xSize(), 2);
    QCOMPARE(src.ySize(), 3);
    QVERIFY(!src.yIs2D());
    QCOMPARE(src.zAt(0, 0), 1.0);
    QCOMPARE(src.zAt(1, 2), 6.0);
}

void TestDataSource2D::soa2dRangeQueries()
{
    std::vector<double> x = {1.0, 3.0, 5.0};
    std::vector<double> y = {10.0, 20.0};
    std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    bool found = false;
    auto xr = src.xRange(found);
    QVERIFY(found);
    QCOMPARE(xr.lower, 1.0);
    QCOMPARE(xr.upper, 5.0);

    found = false;
    auto yr = src.yRange(found);
    QVERIFY(found);
    QCOMPARE(yr.lower, 10.0);
    QCOMPARE(yr.upper, 20.0);

    found = false;
    auto zr = src.zRange(found);
    QVERIFY(found);
    QCOMPARE(zr.lower, 1.0);
    QCOMPARE(zr.upper, 6.0);

    QCOMPARE(src.findXBegin(2.0), 0);
    QCOMPARE(src.findXEnd(4.0), 3);
}

void TestDataSource2D::soa2dInvalidShapesDegradeToEmpty()
{
    // Shape lies must not become OOB reads (release) or aborts (debug):
    // the source degrades to empty with a warning.
    {
        // nz not a multiple of nx
        std::vector<double> x = {1.0, 2.0, 3.0};
        std::vector<double> y = {10.0, 20.0};
        std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0};
        QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));
        QCOMPARE(src.xSize(), 0);
        QCOMPARE(src.ySize(), 0);
        bool found = true;
        QVERIFY(src.xRange(found).size() == 0);
        QVERIFY(!found);
    }
    {
        // y matches neither nz (2D) nor nz/nx (1D)
        std::vector<double> x = {1.0, 2.0, 3.0};
        std::vector<double> y = {10.0, 20.0, 30.0};
        std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
        QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));
        QCOMPARE(src.xSize(), 0);
        QCOMPARE(src.ySize(), 0);
    }
    {
        // genuinely empty input stays empty without warning or crash
        QCPSoADataSource2D src(std::vector<double>{}, std::vector<double>{},
                               std::vector<double>{});
        QCOMPARE(src.xSize(), 0);
        QCOMPARE(src.ySize(), 0);
    }
}

void TestDataSource2D::resampleUniformGrid()
{
    std::vector<double> x = {0.0, 1.0, 2.0, 3.0, 4.0};
    std::vector<double> y = {0.0, 1.0, 2.0};
    std::vector<double> z(15);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 3; ++j)
            z[i * 3 + j] = i * 3.0 + j;

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    auto* result = qcp::algo2d::resample(src, 0, 5, QCPRange(0, 4), QCPRange(0, 2), 5, 3);
    QVERIFY(result != nullptr);
    QCOMPARE(result->keySize(), 5);
    QCOMPARE(result->valueSize(), 3);

    QVERIFY(std::abs(result->cell(QCP::CellIndex { 0, 0 }) - 0.0) < 1.0);
    QVERIFY(std::abs(result->cell(QCP::CellIndex { 4, 2 }) - 14.0) < 2.0);

    delete result;
}

void TestDataSource2D::resampleVariableY()
{
    std::vector<double> x = {0.0, 1.0};
    std::vector<double> y = {10.0, 20.0, 15.0, 25.0};
    std::vector<double> z = {1.0, 2.0, 3.0, 4.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));
    QVERIFY(src.yIs2D());

    auto* result = qcp::algo2d::resample(src, 0, 2, QCPRange(0, 1), QCPRange(10, 25), 2, 2);
    QVERIFY(result != nullptr);
    QVERIFY(result->keySize() > 0);
    QVERIFY(result->valueSize() > 0);
    delete result;
}

void TestDataSource2D::resampleGapDetection()
{
    std::vector<double> x = {0.0, 1.0, 2.0, 10.0, 11.0, 12.0};
    std::vector<double> y = {0.0, 1.0};
    std::vector<double> z = {1.0, 1.0, 2.0, 2.0, 3.0, 3.0, 4.0, 4.0, 5.0, 5.0, 6.0, 6.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    auto* result = qcp::algo2d::resample(src, 0, 6, QCPRange(0, 12), QCPRange(0, 1), 12, 2);
    QVERIFY(result != nullptr);

    int midKey = result->keySize() / 2;
    QVERIFY(std::isnan(result->cell(QCP::CellIndex { midKey, 0 })));

    delete result;
}

void TestDataSource2D::resampleGapDetectionViewportIndependent()
{
    // Three segments: [0..5 step 1], gap, [20..25 step 1], gap, [40..45 step 1]
    // Gap detection must produce the same result regardless of which xBegin we start from.
    std::vector<double> x, y = {0.0, 1.0}, z;
    auto addSeg = [&](double x0, double x1) {
        for (double v = x0; v <= x1; v += 1.0) {
            x.push_back(v);
            z.push_back(v);    // key-row 0
            z.push_back(v);    // key-row 1
        }
    };
    addSeg(0, 5);
    addSeg(20, 25);
    addSeg(40, 45);

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));
    int total = src.xSize(); // 18

    // Wide viewport covering all data — start from index 0
    auto* r1 = qcp::algo2d::resample(src, 0, total, QCPRange(-5, 50), QCPRange(0, 1), 55, 2,
        { .gapThreshold = 2.0 });
    QVERIFY(r1);

    // Same viewport but start from index 1 (simulating panned xBegin)
    auto* r2 = qcp::algo2d::resample(src, 1, total, QCPRange(-5, 50), QCPRange(0, 1), 55, 2,
        { .gapThreshold = 2.0 });
    QVERIFY(r2);

    // Count NaN columns in each — should be similar (both detect the same gaps)
    auto countNanCols = [](QCPColorMapData* d) {
        int n = 0;
        for (int i = 0; i < d->keySize(); ++i)
            if (std::isnan(d->cell(QCP::CellIndex { i, 0 })))
                ++n;
        return n;
    };
    int nan1 = countNanCols(r1);
    int nan2 = countNanCols(r2);
    // Both should have gap bins; the counts should be close (within 1 bin tolerance)
    QVERIFY2(std::abs(nan1 - nan2) <= 1,
        qPrintable(QString("NaN columns differ: xBegin=0 has %1, xBegin=1 has %2").arg(nan1).arg(nan2)));

    // The gap region (x=6..19) must be NaN in both
    auto binForX = [](QCPColorMapData* d, double xVal) {
        double frac = (xVal - d->keyRange().lower) / d->keyRange().size();
        return std::clamp(static_cast<int>(frac * d->keySize()), 0, d->keySize() - 1);
    };
    int gapBin1 = binForX(r1, 12.0);  // middle of first gap
    int gapBin2 = binForX(r2, 12.0);
    QVERIFY2(std::isnan(r1->cell(QCP::CellIndex { gapBin1, 0 })),
        qPrintable(QString("Gap at x=12 not NaN with xBegin=0 (bin %1)").arg(gapBin1)));
    QVERIFY2(std::isnan(r2->cell(QCP::CellIndex { gapBin2, 0 })),
        qPrintable(QString("Gap at x=12 not NaN with xBegin=1 (bin %1)").arg(gapBin2)));

    delete r1;
    delete r2;
}

void TestDataSource2D::resampleGapBoundaryDataPreserved()
{
    // Two segments: [0, 1, 2] gap [10, 11, 12] with z = x-value
    // The first point of each segment (x=0, x=10) must contribute data, not be dropped.
    std::vector<double> x = {0.0, 1.0, 2.0, 10.0, 11.0, 12.0};
    std::vector<double> y = {0.0};
    std::vector<double> z = {100.0, 101.0, 102.0, 200.0, 201.0, 202.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    // Use enough bins to resolve each source column
    auto* r = qcp::algo2d::resample(src, 0, 6, QCPRange(0, 12), QCPRange(0, 0.5), 12, 1,
        { .gapThreshold = 2.0 });
    QVERIFY(r);

    // Bin for x=0 (first point of first segment) must have data
    QVERIFY2(!std::isnan(r->cell(QCP::CellIndex { 0, 0 })),
        "First point of segment 1 (x=0) was dropped");

    // Bin for x=10 (first point of second segment) must have data
    int bin10 = static_cast<int>(10.0 / 12.0 * r->keySize());
    bin10 = std::clamp(bin10, 0, r->keySize() - 1);
    QVERIFY2(!std::isnan(r->cell(QCP::CellIndex { bin10, 0 })),
        qPrintable(QString("First point of segment 2 (x=10) was dropped (bin %1)").arg(bin10)));

    // Gap region (x=3..9) must be NaN
    int gapBin = static_cast<int>(6.0 / 12.0 * r->keySize());
    gapBin = std::clamp(gapBin, 0, r->keySize() - 1);
    QVERIFY2(std::isnan(r->cell(QCP::CellIndex { gapBin, 0 })),
        qPrintable(QString("Gap region at x=6 not NaN (bin %1, value %2)")
            .arg(gapBin).arg(r->cell(QCP::CellIndex { gapBin, 0 }))));

    delete r;
}

void TestDataSource2D::resampleParallelMatchesSerial()
{
    // Above the 1M-cell threshold in resample()'s internal parallel dispatch
    // (qcp::algo2d::resampleImpl): the target-bin-range partitioning across
    // worker threads must produce bit-identical output to the single-threaded
    // path, including NaN placement at the same cells.
    const int nx = 2000, ys = 600; // 1.2M cells, well above the parallel threshold
    std::vector<double> x(nx), y(ys), z(static_cast<std::size_t>(nx) * ys);
    for (int i = 0; i < nx; ++i)
        x[i] = static_cast<double>(i);
    for (int j = 0; j < ys; ++j)
        y[j] = static_cast<double>(j);
    for (std::size_t i = 0; i < z.size(); ++i)
        z[i] = std::sin(static_cast<double>(i) * 0.0037) * 100.0;
    // Sprinkle some NaNs so the skip-on-NaN path is exercised across chunks too
    for (std::size_t i = 0; i < z.size(); i += 977)
        z[i] = std::numeric_limits<double>::quiet_NaN();

    QCPSoADataSource2D src(x, y, z);
    QVERIFY(!src.yIs2D());

    auto* serial = qcp::algo2d::resample(src, 0, nx, QCPRange(0, nx - 1), QCPRange(0, ys - 1), 500, 300,
        { .forceSerial = true });
    auto* parallel = qcp::algo2d::resample(src, 0, nx, QCPRange(0, nx - 1), QCPRange(0, ys - 1), 500, 300);
    QVERIFY(serial != nullptr);
    QVERIFY(parallel != nullptr);
    QCOMPARE(parallel->keySize(), serial->keySize());
    QCOMPARE(parallel->valueSize(), serial->valueSize());

    for (int i = 0; i < serial->keySize(); ++i)
    {
        for (int j = 0; j < serial->valueSize(); ++j)
        {
            double s = serial->cell(QCP::CellIndex { i, j });
            double p = parallel->cell(QCP::CellIndex { i, j });
            if (std::isnan(s))
                QVERIFY2(std::isnan(p), qPrintable(QString("NaN mismatch at (%1,%2)").arg(i).arg(j)));
            else
                QCOMPARE(p, s);
        }
    }

    delete serial;
    delete parallel;
}

void TestDataSource2D::resampleParallelMatchesSerialVariableY()
{
    // Same as resampleParallelMatchesSerial but with per-column (2D) Y, which
    // takes the computeYBinRanges-per-column branch inside the parallel worker.
    const int nx = 2000, nyBudget = 700; // 1.4M cells, above the parallel threshold
    std::vector<double> x(nx);
    for (int i = 0; i < nx; ++i)
        x[i] = static_cast<double>(i);

    std::vector<double> y(static_cast<std::size_t>(nx) * nyBudget);
    std::vector<double> z(static_cast<std::size_t>(nx) * nyBudget);
    for (int i = 0; i < nx; ++i)
    {
        for (int j = 0; j < nyBudget; ++j)
        {
            std::size_t idx = static_cast<std::size_t>(i) * nyBudget + j;
            y[idx] = j + (i % 3) * 0.01; // slight per-column jitter -> genuinely variable Y
            z[idx] = std::cos(static_cast<double>(idx) * 0.0029) * 50.0;
        }
    }
    for (std::size_t i = 0; i < z.size(); i += 977)
        z[i] = std::numeric_limits<double>::quiet_NaN();

    QCPSoADataSource2D src(x, y, z);
    QVERIFY(src.yIs2D());

    auto* serial = qcp::algo2d::resample(src, 0, nx, QCPRange(0, nx - 1), QCPRange(0, nyBudget - 1), 400,
        250, { .forceSerial = true });
    auto* parallel = qcp::algo2d::resample(src, 0, nx, QCPRange(0, nx - 1), QCPRange(0, nyBudget - 1), 400,
        250);
    QVERIFY(serial != nullptr);
    QVERIFY(parallel != nullptr);
    QCOMPARE(parallel->keySize(), serial->keySize());
    QCOMPARE(parallel->valueSize(), serial->valueSize());

    for (int i = 0; i < serial->keySize(); ++i)
    {
        for (int j = 0; j < serial->valueSize(); ++j)
        {
            double s = serial->cell(QCP::CellIndex { i, j });
            double p = parallel->cell(QCP::CellIndex { i, j });
            if (std::isnan(s))
                QVERIFY2(std::isnan(p), qPrintable(QString("NaN mismatch at (%1,%2)").arg(i).arg(j)));
            else
                QCOMPARE(p, s);
        }
    }

    delete serial;
    delete parallel;
}

void TestDataSource2D::parallelResampleMatchesSerial()
{
    // A parallel pass must wait for exactly the tasks it started. The caller used to read a counter
    // after the last task decremented it but before it released the semaphore, skip the wait, and let
    // the next pass reuse the same stack address: a late release then belonged to the wrong pass and
    // the caller returned while its workers were still writing the output. 200 jobs on one cache is
    // the slow, steady version of that window.
    const int nx = 2000, ys = 600; // 1.2M visible cells: well above the parallel threshold
    std::vector<double> x(nx), y(ys), z(static_cast<std::size_t>(nx) * ys);
    for (int i = 0; i < nx; ++i)
        x[i] = static_cast<double>(i);
    for (int j = 0; j < ys; ++j)
        y[j] = static_cast<double>(j);
    for (std::size_t i = 0; i < z.size(); ++i)
        z[i] = std::sin(static_cast<double>(i) * 0.0037) * 100.0;

    QCPSoADataSource2D src(x, y, z);
    qcp::algo2d::ResampleCache cache;

    auto* serial = qcp::algo2d::resample(src, 0, nx, QCPRange(0, nx - 1), QCPRange(0, ys - 1), 200, 150,
        { .forceSerial = true });
    QVERIFY(serial != nullptr);

    for (int job = 0; job < 200; ++job)
    {
        auto* parallel
            = qcp::algo2d::resample(src, 0, nx, QCPRange(0, nx - 1), QCPRange(0, ys - 1), 200, 150, {},
                &cache);
        QVERIFY2(parallel, qPrintable(QString("job %1 returned no output").arg(job)));
        QCOMPARE(parallel->keySize(), serial->keySize());
        QCOMPARE(parallel->valueSize(), serial->valueSize());
        int mismatches = 0;
        for (int i = 0; i < serial->keySize(); ++i)
            for (int j = 0; j < serial->valueSize(); ++j)
            {
                const double expected = serial->cell(QCP::CellIndex { i, j });
                const double actual = parallel->cell(QCP::CellIndex { i, j });
                const bool same = (std::isnan(expected) && std::isnan(actual))
                    || actual == expected;
                mismatches += same ? 0 : 1;
            }
        delete parallel;
        QVERIFY2(mismatches == 0, qPrintable(QString("job %1: %2 cells differ").arg(job).arg(mismatches)));
    }
    delete serial;
}

void TestDataSource2D::resampleReusedCacheScratchBuffersDontLeakBetweenJobs()
{
    // ResampleCache's scratch buffers (accum/counts/gapBetween) are reused
    // across jobs to avoid reallocating on every pan/zoom step. A job must
    // fully overwrite them, not just accumulate into whatever they held
    // from the previous, unrelated job.
    qcp::algo2d::ResampleCache cache;

    std::vector<double> x1 = {0, 1, 2, 3, 4};
    std::vector<double> y1 = {0, 1};
    std::vector<double> z1(10, 100.0);
    QCPSoADataSource2D src1(x1, y1, z1);
    auto* r1 = qcp::algo2d::resample(src1, 0, 5, QCPRange(0, 4), QCPRange(0, 1), 5, 2,
        { .gapThreshold = 0.0 }, &cache);
    QVERIFY(r1);
    delete r1;

    std::vector<double> x2 = {0, 1, 2, 3, 4};
    std::vector<double> y2 = {0, 1};
    std::vector<double> z2(10, 7.0);
    QCPSoADataSource2D src2(x2, y2, z2);
    auto* r2 = qcp::algo2d::resample(src2, 0, 5, QCPRange(0, 4), QCPRange(0, 1), 5, 2,
        { .gapThreshold = 0.0 }, &cache);
    QVERIFY(r2);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 2; ++j)
            QCOMPARE(r2->cell(QCP::CellIndex { i, j }), 7.0);
    delete r2;
}

void TestDataSource2D::resampleLogY()
{
    std::vector<double> x = {0.0, 1.0};
    std::vector<double> y = {1.0, 10.0, 100.0};
    std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    auto* result = qcp::algo2d::resample(src, 0, 2, QCPRange(0, 1), QCPRange(1, 100), 2, 3,
        { .yScale = QCPScale::log() });
    QVERIFY(result != nullptr);
    QVERIFY(result->keySize() > 0);
    QVERIFY(result->valueSize() > 0);
    delete result;
}

void TestDataSource2D::resampleEmptyBins()
{
    // With findBin nearest-neighbor mapping and nx = min(targetWidth, srcCount),
    // all source points map to valid bins. Verify no NaNs in a fully-covered grid.
    std::vector<double> x = {0.0, 1.0, 2.0, 3.0, 4.0};
    std::vector<double> y = {0.0, 1.0};
    std::vector<double> z = {1.0, 1.0, 2.0, 2.0, 3.0, 3.0, 4.0, 4.0, 5.0, 5.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    auto* result = qcp::algo2d::resample(src, 0, 5, QCPRange(0, 4), QCPRange(0, 1), 5, 2);
    QVERIFY(result != nullptr);
    QCOMPARE(result->keySize(), 5);
    QCOMPARE(result->valueSize(), 2);

    // All bins should be filled (no NaNs)
    int nanCount = 0;
    for (int i = 0; i < result->keySize(); ++i)
        for (int j = 0; j < result->valueSize(); ++j)
            if (std::isnan(result->cell(QCP::CellIndex { i, j })))
                ++nanCount;
    QCOMPARE(nanCount, 0);

    delete result;
}

void TestDataSource2D::resampleGapDetectedWhenZoomedIn()
{
    // Two segments: [0,1,2,3,4] gap [10,11,12,13,14], uniform y, z = x-value.
    // When the viewport is zoomed in at the gap boundary (e.g. [3.5, 10.5]),
    // findXBegin/findXEnd with expandedRange produce only 2 visible source
    // columns (x=3, x=10). Without context columns, gap detection fails and
    // both columns fill the entire viewport — the gap disappears.
    std::vector<double> x = {0,1,2,3,4, 10,11,12,13,14};
    std::vector<double> y = {0.0};
    std::vector<double> z = {0,1,2,3,4, 10,11,12,13,14};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    // Simulate zoomed-in viewport at the gap boundary.
    // findXBegin(3.5) → index 3 (x=3, expanded), findXEnd(10.5) → index 6 (x=11, expanded)
    // That gives xBegin=3, xEnd=6, srcCount=3: columns x=3, x=10, x=11.
    // But in the worst case we might get only xBegin=3, xEnd=5, srcCount=2.
    // Force 2 columns straddling the gap to test the hardest case.
    int xBegin = 4; // x=4
    int xEnd = 6;   // x=11 (exclusive), so columns: x=4, x=10

    auto* r = qcp::algo2d::resample(src, xBegin, xEnd, QCPRange(3.5, 10.5), QCPRange(-0.5, 0.5), 100, 1);
    QVERIFY(r);

    // The gap region (roughly bins 5-95, the middle ~90% of the viewport) must be NaN.
    int midBin = r->keySize() / 2;
    QVERIFY2(std::isnan(r->cell(QCP::CellIndex { midBin, 0 })),
        qPrintable(QString("Gap not detected when zoomed in: bin %1 has value %2 instead of NaN")
            .arg(midBin).arg(r->cell(QCP::CellIndex { midBin, 0 }))));

    // Data bins near the edges should have values (from x=4 and x=10)
    QVERIFY2(!std::isnan(r->cell(QCP::CellIndex { 0, 0 })),
        "Left edge (x=4 region) should have data");
    QVERIFY2(!std::isnan(r->cell(QCP::CellIndex { r->keySize() - 1, 0 })),
        "Right edge (x=10 region) should have data");

    delete r;
}

void TestDataSource2D::resampleGapDetectedWithTwoVisibleColumns()
{
    // Edge case: viewport is entirely inside the gap.
    // With context extension, the resample function should still detect the gap
    // and produce mostly NaN output.
    std::vector<double> x = {0,1,2,3, 20,21,22,23};
    std::vector<double> y = {0.0};
    std::vector<double> z = {0,1,2,3, 20,21,22,23};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    // Viewport [5, 15] is entirely in the gap.
    // findXBegin(5) with expanded range → index 3 (x=3)
    // findXEnd(15) with expanded range → index 5 (x=21)
    // srcCount=2, columns: x=3 and x=20
    int xBegin = 3; // x=3
    int xEnd = 5;   // x=21 (exclusive), columns: x=3, x=20

    auto* r = qcp::algo2d::resample(src, xBegin, xEnd, QCPRange(5, 15), QCPRange(-0.5, 0.5), 100, 1);
    QVERIFY(r);

    // Most bins should be NaN since the viewport is inside the gap.
    int nanCount = 0;
    for (int i = 0; i < r->keySize(); ++i)
        if (std::isnan(r->cell(QCP::CellIndex { i, 0 })))
            ++nanCount;

    // At least 90% of bins should be NaN (gap region)
    QVERIFY2(nanCount > r->keySize() * 9 / 10,
        qPrintable(QString("Viewport inside gap: only %1/%2 bins are NaN, expected >90%%")
            .arg(nanCount).arg(r->keySize())));

    delete r;
}

void TestDataSource2D::resampleLogYNoBinGaps()
{
    // Bug #1: With log-scaled Y and widely-spaced channels (e.g. energy spectrogram),
    // arithmetic half-spacing left gaps between channels that showed as white lines.
    // With the fix, geometric midpoints are used, so all output bins get data.
    std::vector<double> x = {0.0, 1.0, 2.0};
    std::vector<double> y = {1.0, 10.0, 100.0, 1000.0, 10000.0};
    std::vector<double> z(15);
    for (int i = 0; i < 15; ++i)
        z[i] = static_cast<double>(i + 1);

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));

    auto* r = qcp::algo2d::resample(src, 0, 3, QCPRange(0, 2), QCPRange(1, 10000), 3, 50,
        { .yScale = QCPScale::log() });
    QVERIFY(r);

    // Every output bin should have data — no NaN gaps between channels
    int nanCount = 0;
    for (int i = 0; i < r->keySize(); ++i)
        for (int j = 0; j < r->valueSize(); ++j)
            if (std::isnan(r->cell(QCP::CellIndex { i, j })))
                ++nanCount;

    QVERIFY2(nanCount == 0,
        qPrintable(QString("Log-Y resample has %1 NaN bins out of %2 — channels have gaps")
            .arg(nanCount).arg(r->keySize() * r->valueSize())));

    delete r;
}

void TestDataSource2D::dataBoundsSkipsNaN()
{
    // Bug #4: recalculateDataBounds didn't skip NaN, leading to wrong Z range.
    QCPColorMapData data(QCP::GridSize { 3, 2 }, QCP::Extent { QCPRange(0, 2), QCPRange(0, 1) });
    data.setCell(QCP::CellIndex { 0, 0 }, 5.0);
    data.setCell(QCP::CellIndex { 1, 0 }, std::nan(""));
    data.setCell(QCP::CellIndex { 2, 0 }, 10.0);
    data.setCell(QCP::CellIndex { 0, 1 }, std::nan(""));
    data.setCell(QCP::CellIndex { 1, 1 }, 2.0);
    data.setCell(QCP::CellIndex { 2, 1 }, std::nan(""));

    data.recalculateDataBounds();

    QCOMPARE(data.dataBounds().lower, 2.0);
    QCOMPARE(data.dataBounds().upper, 10.0);
}

void TestDataSource2D::resampleZoomedOutNotBlack()
{
    // Bug: the pipeline transform passed the full viewport range to resample()
    // even when zoomed out far beyond the data extent. This produced a texture
    // spanning the entire viewport with most bins NaN. Two consequences:
    // (1) texture could exceed GPU max size (>16384 px), silently failing
    // (2) within the data region, bins were wider than source fill radius
    //
    // Fix: pipeline clamps grid to intersection of viewport and data extent,
    // so the resampled result covers only the data and has bounded dimensions.
    mPlot->resize(400, 300);
    auto* cm = mPlot->add<QCPColorMap>().get();

    std::vector<double> x = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    std::vector<double> y = {0.0, 1.0};
    std::vector<double> z(20);
    for (int i = 0; i < 20; ++i)
        z[i] = static_cast<double>(i + 1);
    cm->setData(std::move(x), std::move(y), std::move(z));
    cm->setDataRange(QCPRange(1, 20));

    QSignalSpy spy(&cm->pipeline(), &QCPColormapPipeline::finished);

    // Zoom out 10x: viewport [-45, 54], data spans [0, 9]
    mPlot->xAxis->setRange(-45, 54);
    mPlot->yAxis->setRange(-5, 6);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);

    auto* result = cm->pipeline().result();
    QVERIFY(result != nullptr);

    // The resampled grid should cover approximately the data extent, not the
    // full viewport. With the bug, keyRange would be [-45, 54] and most bins NaN.
    QCPRange rk = result->keyRange();
    QVERIFY2(rk.lower >= -1 && rk.upper <= 10,
        qPrintable(QString("Resampled key range [%1, %2] should be near data [0, 9], not viewport [-45, 54]")
            .arg(rk.lower).arg(rk.upper)));

    // Grid dimensions should be bounded by screen pixels, not inflated
    QVERIFY2(result->keySize() <= 400 * 4,
        qPrintable(QString("Resampled width %1 should not exceed 4x plot width (1600)")
            .arg(result->keySize())));

    // Most bins within the result should have data (not NaN)
    int filled = 0;
    for (int i = 0; i < result->keySize(); ++i)
        for (int j = 0; j < result->valueSize(); ++j)
            if (!std::isnan(result->cell(QCP::CellIndex { i, j })))
                ++filled;
    int total = result->keySize() * result->valueSize();
    QVERIFY2(filled > total * 50 / 100,
        qPrintable(QString("Only %1/%2 bins filled (>50%% expected) — data appears black")
            .arg(filled).arg(total)));
}

void TestDataSource2D::resampleLogYResolutionNotCoarse()
{
    // Bug: the pipeline computed the Y fraction of screen covered by data
    // using linear range sizes. For log-Y, data spanning 5 decades (1 to 1e5)
    // out of a 10-decade viewport (0.01 to 1e8) covers ~50% of screen pixels,
    // but linearly 99999/1e8 ≈ 0.001, giving pixH ≈ 1. The output grid then
    // has only a handful of Y bins, producing giant colored blocks.
    //
    // Fix: use log-space fraction for log-scaled axes.
    mPlot->resize(800, 600);
    mPlot->replot(); // force layout so axisRect has correct size
    auto* cm = mPlot->add<QCPColorMap>().get();

    const int nChannels = 32;
    std::vector<double> x, y(nChannels), z;
    for (int j = 0; j < nChannels; ++j)
        y[j] = std::pow(10.0, 0.0 + j * 5.0 / (nChannels - 1)); // 1 to 1e5

    for (int i = 0; i < 100; ++i)
    {
        double t = i * 0.5;
        x.push_back(t);
        for (int j = 0; j < nChannels; ++j)
            z.push_back(std::sin(t * 0.1) * std::cos(j * 0.3));
    }
    cm->setData(std::move(x), std::move(y), std::move(z));

    QSignalSpy spy(&cm->pipeline(), &QCPColormapPipeline::finished);

    // Log-Y axis, zoomed out: data covers 5 decades, viewport covers 10
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setTicker(QSharedPointer<QCPAxisTickerLog>::create());
    mPlot->xAxis->setRange(0, 50);
    mPlot->yAxis->setRange(0.01, 1e8);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);

    auto* result = cm->pipeline().result();
    QVERIFY(result != nullptr);

    // Data covers ~50% of screen (5/10 decades). With 600px height,
    // pixH should be ~300. The output grid should have at least pixH bins.
    // With the bug, pixH was ~1, giving valueSize around 32 (clamped to src.ySize()).
    QVERIFY2(result->valueSize() >= 100,
        qPrintable(QString("Output grid has only %1 Y bins — log-Y fraction bug gives coarse blocks")
            .arg(result->valueSize())));
}

void TestDataSource2D::resampleVariableYPerColumn()
{
    // Bug: Y bin ranges were precomputed from the first visible column only.
    // When Y values vary per column (yIs2D), subsequent columns used wrong
    // bin mapping, placing data in incorrect Y bins.
    //
    // Column 0 has Y={1, 10}. Column 2 has Y={1000, 10000} — dramatically
    // different. Without per-column Y bin computation, column 2's data gets
    // mapped using column 0's bin ranges (y=1..10), landing in the bottom
    // of the grid instead of the top.
    std::vector<double> x = {0, 1, 2};
    // Y is 2D: 3 columns × 2 rows = 6 values
    std::vector<double> y = {1, 10,   100, 1000,   1000, 10000};
    std::vector<double> z = {1.0, 2.0,  3.0, 4.0,  5.0, 6.0};

    QCPSoADataSource2D src(std::move(x), std::move(y), std::move(z));
    QVERIFY(src.yIs2D());

    // Resample with log Y. Output grid: 3 x-bins, 40 y-bins spanning [1, 10000].
    auto* r = qcp::algo2d::resample(src, 0, 3, QCPRange(0, 2), QCPRange(1, 10000), 3, 40,
        { .yScale = QCPScale::log(), .gapThreshold = 0 });
    QVERIFY(r);

    // Column 2 (x=2) has Y={1000, 10000}. Its high channel (z=6.0) should
    // land in the top quarter of the grid (y=10000 is the grid max).
    // Without the fix, it uses column 0's bin ranges (y=1..10), so data
    // lands near the bottom instead.
    int topBin = -1;
    for (int j = r->valueSize() - 1; j >= 0; --j)
    {
        if (!std::isnan(r->cell(QCP::CellIndex { 2, j })))
        {
            topBin = j;
            break;
        }
    }

    QVERIFY2(topBin >= 0, "Column 2 should have data in the output grid");

    // y=10000 is at the top of a [1, 10000] log grid. It should be in the
    // top quarter (bin >= 30 out of 40). Without the fix, it lands near
    // bin 2-5 (column 0's y=10 region).
    QVERIFY2(topBin >= r->valueSize() * 3 / 4,
        qPrintable(QString("Column 2's top channel (y=10000) at bin %1 should be in top quarter (>=%2)")
            .arg(topBin).arg(r->valueSize() * 3 / 4)));

    delete r;
}

namespace {
// 4 columns, 2 rows. Resampled onto 2 x-bins: columns {0,1} land in bin 0,
// columns {2,3} in bin 1.
QCPColorMapData* resampleFourColumnsIntoTwo(std::vector<double> columnValues, bool zLog)
{
    std::vector<double> z;
    for (double v : columnValues)
        z.insert(z.end(), {v, v});
    QCPSoADataSource2D src(std::vector<double>{0, 1, 2, 3}, std::vector<double>{0, 1},
                           std::move(z));
    return qcp::algo2d::resample(src, 0, 4, QCPRange(0, 3), QCPRange(0, 1), 2, 2,
        { .zScale = zLog ? QCPScale::log() : QCPScale(), .gapThreshold = 0 });
}
}

void TestDataSource2D::resampleLogZAveragesInLogSpace()
{
    // A log colour scale must see the geometric mean: 1 and 1e4 average to
    // 1e2 (the middle of the colour scale), not 5000 (near its top). The
    // linear mean made zoomed-out spectrograms look a decade too bright.
    std::unique_ptr<QCPColorMapData> lin(resampleFourColumnsIntoTwo({1, 1e4, 1, 1e4}, false));
    std::unique_ptr<QCPColorMapData> log(resampleFourColumnsIntoTwo({1, 1e4, 1, 1e4}, true));
    QVERIFY(lin && log);
    QCOMPARE(lin->cell(QCP::CellIndex { 0, 0 }), 5000.5);
    QVERIFY2(std::abs(log->cell(QCP::CellIndex { 0, 0 }) - 100.0) < 1e-9, qPrintable(QString::number(log->cell(QCP::CellIndex { 0, 0 }))));
    QVERIFY(std::abs(log->cell(QCP::CellIndex { 1, 1 }) - 100.0) < 1e-9);
}

void TestDataSource2D::resampleLogZIgnoresNonPositive()
{
    // log(z <= 0) is undefined: such samples are left out of the mean, but a
    // bin holding only them keeps its value so it still draws (lowest colour).
    std::unique_ptr<QCPColorMapData> r(resampleFourColumnsIntoTwo({0, 0, 0, 100}, true));
    QVERIFY(r);
    QCOMPARE(r->cell(QCP::CellIndex { 0, 0 }), 0.0);
    QVERIFY2(std::abs(r->cell(QCP::CellIndex { 1, 0 }) - 100.0) < 1e-9, qPrintable(QString::number(r->cell(QCP::CellIndex { 1, 0 }))));
}

void TestDataSource2D::colormapLogZResamplesInLogSpace()
{
    // Many more columns than pixels, alternating 1 and 1e4: every bin mixes
    // both. A log colour scale must re-resample with log averaging, so no bin
    // gets near the linear mean (>= 3333).
    mPlot->resize(400, 300);
    auto* cm = mPlot->add<QCPColorMap>().get();
    const int nx = 20000;
    std::vector<double> x(nx), z(nx * 2);
    for (int i = 0; i < nx; ++i)
    {
        x[i] = i;
        z[2 * i] = z[2 * i + 1] = (i % 2) ? 1e4 : 1.0;
    }
    cm->setData(std::move(x), std::vector<double>{0, 1}, std::move(z));
    mPlot->xAxis->setRange(0, nx - 1);
    mPlot->yAxis->setRange(0, 1);
    cm->setDataScale(QCPScale::log());

    auto maxCell = [cm] {
        auto* r = cm->pipeline().result();
        double m = std::numeric_limits<double>::quiet_NaN();
        for (int i = 0; r && i < r->keySize(); ++i)
            for (int j = 0; j < r->valueSize(); ++j)
                if (!std::isnan(r->cell(QCP::CellIndex { i, j })) && !(r->cell(QCP::CellIndex { i, j }) <= m))
                    m = r->cell(QCP::CellIndex { i, j });
        return m;
    };
    QTRY_VERIFY2_WITH_TIMEOUT(maxCell() < 1000.0, qPrintable(QString::number(maxCell())), 3000);
}

void TestDataSource2D::colormapNanHandling()
{
    // Bug #2: Default NaN handling was nhNone, causing UB when colorizing
    // resampled data (which naturally contains NaN for empty bins).
    // After fix, QCPColorMap sets nhTransparent by default.
    auto* cm = mPlot->add<QCPColorMap>().get();
    QCOMPARE(cm->gradient().nanHandling(), QCPColorGradient::nhTransparent);
}

void TestDataSource2D::colormapDataScaleTypeSync()
{
    // Bug #3: colorize() was always called with logarithmic=false.
    // Verify that dataScaleType propagates from QCPColorScale.
    auto* cm = mPlot->add<QCPColorMap>().get();
    auto* cs = new QCPColorScale(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(cs)));

    QCOMPARE(cm->dataScale(), QCPScale::linear());

    cs->setDataScale(QCPScale::log());
    cm->setColorScale(QCPHandle<QCPColorScale>(cs));
    QCOMPARE(cm->dataScale(), QCPScale::log());

    // Changing scale type on color scale propagates to colormap
    cs->setDataScale(QCPScale::linear());
    QCOMPARE(cm->dataScale(), QCPScale::linear());

    cs->setDataScale(QCPScale::log());
    QCOMPARE(cm->dataScale(), QCPScale::log());

    // Reverse direction: colormap -> color scale
    cm->setDataScale(QCPScale::linear());
    QCOMPARE(cs->dataScale(), QCPScale::linear());

    cm->setDataScale(QCPScale::log());
    QCOMPARE(cs->dataScale(), QCPScale::log());
}

void TestDataSource2D::colormapCreation()
{
    auto* cm = mPlot->add<QCPColorMap>().get();
    QVERIFY(cm->dataSource() == nullptr);
    QCOMPARE(cm->gapThreshold(), 1.5);
    mPlot->replot();
}

void TestDataSource2D::colormapSetDataOwning()
{
    auto* cm = mPlot->add<QCPColorMap>().get();

    std::vector<double> x = {0.0, 1.0, 2.0};
    std::vector<double> y = {0.0, 1.0};
    std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    cm->setData(std::move(x), std::move(y), std::move(z));

    QVERIFY(cm->dataSource() != nullptr);
    QCOMPARE(cm->dataSource()->xSize(), 3);
    QCOMPARE(cm->dataSource()->ySize(), 2);
    QVERIFY(!cm->dataSource()->yIs2D());
}

void TestDataSource2D::colormapViewData()
{
    auto* cm = mPlot->add<QCPColorMap>().get();

    double x[] = {0.0, 1.0};
    float y[] = {0.0f, 1.0f, 2.0f};
    double z[] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    cm->viewData(x, 2, y, 3, z, 6, qcp::unowned);

    QVERIFY(cm->dataSource() != nullptr);
    QCOMPARE(cm->dataSource()->xSize(), 2);
    QCOMPARE(cm->dataSource()->ySize(), 3);

    // Non-owning views over stack arrays: viewData kicked an async resample
    // that reads them on the pool — drain the pipeline before this frame dies
    // (caught by ASan as stack-use-after-return).
    QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 5000);
}

void TestDataSource2D::viewDataRefusesNegativeSizes()
{
    double x[] = { 0.0, 1.0 };
    double y[] = { 0.0, 1.0 };
    double z[] = { 1.0, 2.0, 3.0, 4.0 };
    auto* cm = mPlot->add<QCPColorMap>().get();
    {
        test_misuse::Scoped scoped;
        cm->viewData(x, -1, y, 2, z, 4, qcp::unowned);
        QCOMPARE(test_misuse::calls.size(), size_t(1));
        QVERIFY(cm->dataSource() == nullptr);
        cm->viewData(x, 2, y, -1, z, 4, qcp::unowned);
        QCOMPARE(test_misuse::calls.size(), size_t(2));
        QVERIFY(cm->dataSource() == nullptr);
        cm->viewData(x, 2, y, 2, z, -1, qcp::unowned);
        QCOMPARE(test_misuse::calls.size(), size_t(3));
        QVERIFY(cm->dataSource() == nullptr);
    }

    double keys[] = { 1.0, 2.0, 3.0 };
    double values[] = { 10.0, 20.0, 30.0 };
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    {
        test_misuse::Scoped scoped;
        hist->viewData(keys, values, -1, qcp::unowned);
        QCOMPARE(test_misuse::calls.size(), size_t(1));
        QVERIFY(hist->dataSource() == nullptr);
    }
}

void TestDataSource2D::resampleExtentClampsSourcesWiderThanIntMax()
{
    using qcp::algo2d::resampleExtent;
    const qsizetype beyondInt = qsizetype{ INT_MAX } + 1;
    QCOMPARE(resampleExtent(beyondInt, 400), 1600);
    QCOMPARE(resampleExtent(qsizetype{ 1 } << 40, 32768), 4 * 32768);
    QCOMPARE(resampleExtent(10, 400), 400);
    QCOMPARE(resampleExtent(900, 400), 900);
}

void TestDataSource2D::viewedBufferLivesWhileTheColorMapReadsIt()
{
    auto x = std::make_shared<std::vector<double>>(std::vector<double> { 0.0, 1.0 });
    auto y = std::make_shared<std::vector<double>>(std::vector<double> { 0.0, 1.0, 2.0 });
    auto z = std::make_shared<std::vector<double>>(
        std::vector<double> { 1.0, 2.0, 3.0, 4.0, 5.0, 6.0 });
    const std::weak_ptr<std::vector<double>> xWeak = x;
    const std::weak_ptr<std::vector<double>> yWeak = y;
    const std::weak_ptr<std::vector<double>> zWeak = z;
    auto* cm = mPlot->add<QCPColorMap>().get();

    cm->viewData(x->data(), 2, y->data(), 3, z->data(), 6, qcp::keep(x, y, z));
    x.reset();
    y.reset();
    z.reset();
    QVERIFY(!xWeak.expired());
    QVERIFY(!yWeak.expired());
    QVERIFY(!zWeak.expired());
    QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 5000);

    mPlot->removePlottable(QCPHandle<QCPPlottable>(cm));
    QVERIFY(!xWeak.expired()); // still waiting for its deferred free
    runDeferredDeletes();
    QVERIFY(xWeak.expired());
    QVERIFY(yWeak.expired());
    QVERIFY(zWeak.expired());
}

void TestDataSource2D::viewedBufferLivesWhileTheHistogramReadsIt()
{
    auto keys = std::make_shared<std::vector<double>>(std::vector<double> { 1.0, 2.0, 3.0 });
    auto values = std::make_shared<std::vector<double>>(std::vector<double> { 10.0, 20.0, 30.0 });
    const std::weak_ptr<std::vector<double>> keysWeak = keys;
    const std::weak_ptr<std::vector<double>> valuesWeak = values;
    auto* hist = mPlot->add<QCPHistogram2D>().get();

    hist->viewData(keys->data(), values->data(), 3, qcp::keep(keys, values));
    keys.reset();
    values.reset();
    QVERIFY(!keysWeak.expired());
    QVERIFY(!valuesWeak.expired());
    QTRY_VERIFY_WITH_TIMEOUT(!hist->pipeline().isBusy(), 5000);

    mPlot->removePlottable(QCPHandle<QCPPlottable>(hist));
    QVERIFY(!keysWeak.expired()); // still waiting for its deferred free
    runDeferredDeletes();
    QVERIFY(keysWeak.expired());
    QVERIFY(valuesWeak.expired());
}

void TestDataSource2D::colormapRender()
{
    mPlot->resize(400, 300);
    auto* cm = mPlot->add<QCPColorMap>().get();

    std::vector<double> x = {0.0, 1.0, 2.0, 3.0, 4.0};
    std::vector<double> y = {0.0, 1.0, 2.0};
    std::vector<double> z(15);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 3; ++j)
            z[i * 3 + j] = i * 3.0 + j;
    cm->setData(std::move(x), std::move(y), std::move(z));
    cm->setGradient(QCPColorGradient(QCPColorGradient::gpJet));
    cm->setDataRange(QCPRange(0, 14));
    cm->rescaleAxes();

    // Render without waiting for async resample — draw() handles null mResampledData
    mPlot->replot();

    // Now wait for async resample and render again
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.start(2000);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(mPlot, &QCustomPlot::afterReplot, &loop, &QEventLoop::quit);
    loop.exec();

    mPlot->replot();
}

void TestDataSource2D::colormapAxisRescale()
{
    auto* cm = mPlot->add<QCPColorMap>().get();

    std::vector<double> x = {1.0, 2.0, 3.0};
    std::vector<double> y = {10.0, 20.0};
    std::vector<double> z = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    cm->setData(std::move(x), std::move(y), std::move(z));

    bool found = false;
    auto kr = cm->getKeyRange(found, QCP::sdBoth);
    QVERIFY(found);
    QCOMPARE(kr.lower, 1.0);
    QCOMPARE(kr.upper, 3.0);

    found = false;
    auto vr = cm->getValueRange(found, QCP::sdBoth, QCPRange());
    QVERIFY(found);
    QCOMPARE(vr.lower, 10.0);
    QCOMPARE(vr.upper, 20.0);
}

void TestDataSource2D::colormapColorScaleSync()
{
    auto* cm = mPlot->add<QCPColorMap>().get();
    auto* cs = new QCPColorScale(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(cs)));

    cm->setGradient(QCPColorGradient(QCPColorGradient::gpJet));
    cm->setDataRange(QCPRange(-1, 1));

    // Connect color scale
    cm->setColorScale(QCPHandle<QCPColorScale>(cs));

    // Colormap should adopt color scale's settings
    // (setColorScale calls setGradient/setDataRange from the scale)
    QCOMPARE(cm->dataRange().lower, cs->dataRange().lower);
    QCOMPARE(cm->dataRange().upper, cs->dataRange().upper);

    // Change range on color scale → should propagate to colormap
    cs->setDataRange(QCPRange(-5, 5));
    QCOMPARE(cm->dataRange().lower, -5.0);
    QCOMPARE(cm->dataRange().upper, 5.0);

    // Change range on colormap → should propagate to color scale
    cm->setDataRange(QCPRange(0, 10));
    QCOMPARE(cs->dataRange().lower, 0.0);
    QCOMPARE(cs->dataRange().upper, 10.0);
}

void TestDataSource2D::colormapExportToPixmap()
{
    // Regression test: toPixmap() must render QCPColorMap even when the async
    // pipeline hasn't delivered yet (synchronous fallback path).
    mPlot->resize(400, 300);
    auto* cm = mPlot->add<QCPColorMap>().get();

    std::vector<double> x = {0.0, 1.0, 2.0, 3.0, 4.0};
    std::vector<double> y = {0.0, 1.0, 2.0};
    std::vector<double> z(15);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 3; ++j)
            z[i * 3 + j] = i * 3.0 + j;
    cm->setData(std::move(x), std::move(y), std::move(z));
    cm->setGradient(QCPColorGradient(QCPColorGradient::gpJet));
    cm->setDataRange(QCPRange(0, 14));
    cm->rescaleAxes();

    // Export immediately — no event loop pumping, so async pipeline has no result
    QPixmap pix = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });
    QVERIFY(!pix.isNull());

    // Verify the colormap actually rendered: the center of the plot area should
    // not be the default white background
    QImage img = pix.toImage();
    QColor center = img.pixelColor(img.width() / 2, img.height() / 2);
    QVERIFY(center != Qt::white);
}

void TestDataSource2D::colormapExportToPdf()
{
    // Regression test: savePdf() must render QCPColorMap via synchronous fallback.
    mPlot->resize(400, 300);
    auto* cm = mPlot->add<QCPColorMap>().get();

    std::vector<double> x = {0.0, 1.0, 2.0, 3.0, 4.0};
    std::vector<double> y = {0.0, 1.0, 2.0};
    std::vector<double> z(15);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 3; ++j)
            z[i * 3 + j] = i * 3.0 + j;
    cm->setData(std::move(x), std::move(y), std::move(z));
    cm->setGradient(QCPColorGradient(QCPColorGradient::gpJet));
    cm->setDataRange(QCPRange(0, 14));
    cm->rescaleAxes();

    // Export to PDF immediately — no event loop pumping
    QTemporaryFile tmpFile;
    tmpFile.setFileTemplate(QDir::tempPath() + QStringLiteral("/neoqcp_test_XXXXXX.pdf"));
    QVERIFY(tmpFile.open());
    QString path = tmpFile.fileName();
    tmpFile.close();

    bool ok = mPlot->savePdf(path);
    QVERIFY(ok);

    QFileInfo fi(path);
    // A PDF with rendered content should be substantially larger than an empty one
    QVERIFY(fi.size() > 1000);
}

void TestDataSource2D::soa2dFloatExposesTypedRawYZ()
{
    // Speasy spectrograms come as float32 energy tables and values: resample()
    // needs their raw arrays, not a virtual yAt()/zAt() per cell.
    std::vector<double> x = {0, 1, 2};
    std::vector<float> y = {10, 20};
    std::vector<float> z = {1, 2, 3, 4, 5, 6};
    QCPSoADataSource2D src(x, y, z);

    QCOMPARE(src.rawX(), static_cast<const double*>(src.x().data()));
    QVERIFY(src.rawY().type == QCPRawColumn::Type::Float);
    QVERIFY(src.rawZ().type == QCPRawColumn::Type::Float);
    QCOMPARE(src.rawZ().data, static_cast<const void*>(src.z().data()));

    std::vector<int> zi = {1, 2, 3, 4, 5, 6};
    QCPSoADataSource2D ints(x, y, zi);
    QVERIFY(!ints.rawZ());
}

void TestDataSource2D::resampleFloatMatchesDouble()
{
    const int nx = 2000, ys = 32;
    std::vector<double> x(nx);
    std::vector<float> yf(static_cast<std::size_t>(nx) * ys), zf(yf.size());
    for (int i = 0; i < nx; ++i)
    {
        x[i] = static_cast<double>(i);
        for (int j = 0; j < ys; ++j)
        {
            const auto k = static_cast<std::size_t>(i) * ys + j;
            yf[k] = static_cast<float>(1.0 + j * 1.5 + (i % 7) * 0.01);
            zf[k] = (k % 211 == 0) ? std::numeric_limits<float>::quiet_NaN()
                                   : static_cast<float>(1.0 + std::abs(std::sin(k * 0.01)) * 1e4);
        }
    }
    std::vector<double> yd(yf.begin(), yf.end()), zd(zf.begin(), zf.end());
    QCPSoADataSource2D fast(x, yf, zf);
    QCPSoADataSource2D reference(x, yd, zd);
    QVERIFY(fast.yIs2D());

    for (bool log : {false, true})
    {
        auto run = [&](const QCPDataSource2D& src) {
            return qcp::algo2d::resample(src, 0, nx, QCPRange(0, nx - 1), QCPRange(1, 50), 400, 100,
                { .yScale = log ? QCPScale::log() : QCPScale(), .zScale = log ? QCPScale::log() : QCPScale() });
        };
        std::unique_ptr<QCPColorMapData> got(run(fast)), want(run(reference));
        QVERIFY(got && want);
        for (int i = 0; i < want->keySize(); ++i)
            for (int j = 0; j < want->valueSize(); ++j)
            {
                const double w = want->cell(QCP::CellIndex { i, j }), g = got->cell(QCP::CellIndex { i, j });
                if (std::isnan(w))
                    QVERIFY(std::isnan(g));
                else
                    QCOMPARE(g, w);
            }
    }
}

void TestDataSource2D::colorMapRowsOnASymlogAxis()
{
    // Four source rows far apart on a symlog value axis: the resampled rows must be evenly
    // spaced in scale space, so each plateau boundary lands where the axis draws it.
    const QCPScale symlog = QCPScale::symlog(2);
    mPlot->resize(400, 300);
    const std::vector<double> y { -1000.0, -1.0, 100.0, 1000.0 };
    std::vector<double> z; // row-major: z[i * 4 + j]
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 4; ++j)
            z.push_back(y[j]);
    auto* cm = mPlot->add<QCPColorMap>().get();
    cm->setData(std::vector<double> { 0.0, 1.0 }, y, std::move(z));
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setScale(symlog);
    mPlot->yAxis->setRange(-1000, 1000);

    // The first result races the plot's layout: on macOS the pipeline had run before the axisRect
    // settled and the grid was a few rows tall. Lay out with the axes in place, then wait for the
    // settled grid.
    mPlot->replot();
    const QCPColorMapData* r = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((r = cm->pipeline().result()) && r->valueSize() > 8, 3000);

    const QCPRange axisRange = r->valueRange(); // the grid reaches beyond the view
    const double axisSpan = symlog.toScale(axisRange.upper) - symlog.toScale(axisRange.lower);
    for (int boundary = 0; boundary < 3; ++boundary)
    {
        const double mid = 0.5 * (symlog.toScale(y[boundary]) + symlog.toScale(y[boundary + 1]));
        const double boundaryValue = symlog.fromScale(mid);
        const double expectedRow = (mid - symlog.toScale(axisRange.lower)) / axisSpan
                                   * r->valueSize();
        int firstAbove = -1;
        for (int row = 0; row < r->valueSize(); ++row)
        {
            const double cell = r->cell(QCP::CellIndex { 0, row });
            if (!std::isnan(cell) && cell >= boundaryValue)
            {
                firstAbove = row;
                break;
            }
        }
        QVERIFY2(firstAbove >= 0, "a resampled row above the boundary exists");
        QVERIFY2(std::abs(firstAbove - expectedRow) <= 2.0,
                 qPrintable(QString("boundary %1 lands at row %2, not %3 (boundary value %4)")
                                .arg(boundary).arg(firstAbove).arg(expectedRow).arg(boundaryValue)));
    }

    // On a log axis: four rows over 1000 log-spaced ones. Each is the mean of those that lie between
    // its borders, halfway to its neighbours as the axis draws them.
    const int ny = 1000;
    std::vector<double> logX { 0.0, 1.0 }, logY(ny), logZ(2 * ny);
    for (int j = 0; j < ny; ++j)
    {
        logY[j] = std::pow(10.0, 4.0 * j / (ny - 1));
        logZ[j] = logY[j];
        logZ[ny + j] = logY[j];
    }
    QCPSoADataSource2D logSrc(logX, logY, logZ);
    std::unique_ptr<QCPColorMapData> cells(qcp::algo2d::resample(logSrc, 0, 2, QCPRange(0, 1),
        QCPRange(1, 10000), 2, 4, { .yScale = QCPScale::log(), .forceSerial = true }));
    QVERIFY(cells);
    for (int j = 0; j < 4; ++j)
    {
        const double centre = 4.0 * j / 3, half = 2.0 / 3;
        double sum = 0;
        int count = 0;
        for (const double y : logY)
            if (std::abs(std::log10(y) - centre) < half)
            {
                sum += y;
                ++count;
            }
        const double want = sum / count;
        // A source row on the border itself is in both rows.
        QVERIFY2(std::abs(cells->cell(QCP::CellIndex { 0, j }) - want) <= 0.01 * want,
                 qPrintable(QString("row %1 is %2, not %3").arg(j).arg(cells->cell(QCP::CellIndex { 0, j })).arg(want)));
    }
}

// A colour map's columns follow the key axis' scale space too: the source columns are placed
// evenly in it, so each plateau boundary is where coordToPixel of the scale-space midpoint says.
void TestDataSource2D::colormapKeyAxisFollowsTheScale()
{
    const auto plateausAreEvenIn = [](QCustomPlot& plot, const QCPScale& scale,
                                      const std::vector<double>& x)
    {
        plot.resize(400, 300);
        std::vector<double> z; // row-major: z[i * 2 + j]
        for (double xi : x)
            for (int j = 0; j < 2; ++j)
                z.push_back(xi);
        auto* cm = plot.add<QCPColorMap>().get();
        // Four columns far apart are not a gap in the data: the spacing test would break the
        // span between them.
        cm->setGapThreshold(0);
        cm->setData(x, std::vector<double> { 0.0, 1.0 }, std::move(z));
        plot.yAxis->setRange(0, 1);
        plot.xAxis->setScale(scale);
        plot.xAxis->setRange(x.front(), x.back());

        // Same race as colorMapRowsOnASymlogAxis: the first result may predate the layout.
        plot.replot();
        const QCPColorMapData* r = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((r = cm->pipeline().result()) && r->keySize() > 8, 3000);
        const QCPRange axisRange = r->keyRange(); // the grid reaches beyond the view
        const double axisSpan = scale.toScale(axisRange.upper) - scale.toScale(axisRange.lower);
        for (int boundary = 0; boundary + 1 < int(x.size()); ++boundary)
        {
            const double mid
                = 0.5 * (scale.toScale(x[boundary]) + scale.toScale(x[boundary + 1]));
            const double boundaryValue = scale.fromScale(mid);
            const double expected
                = (mid - scale.toScale(axisRange.lower)) / axisSpan * r->keySize();
            int firstAbove = -1;
            for (int col = 0; col < r->keySize(); ++col)
                if (!std::isnan(r->cell(QCP::CellIndex { col, 0 })) && r->cell(QCP::CellIndex { col, 0 }) >= boundaryValue)
                {
                    firstAbove = col;
                    break;
                }
            QVERIFY2(firstAbove >= 0, "a column above the boundary exists");
            QVERIFY2(std::abs(firstAbove - expected) <= 2.0,
                     qPrintable(QString("boundary %1 lands at column %2, not %3 (value %4)")
                                    .arg(boundary)
                                    .arg(firstAbove)
                                    .arg(expected)
                                    .arg(boundaryValue)));
        }
    };

    QCustomPlot symlogPlot;
    plateausAreEvenIn(symlogPlot, QCPScale::symlog(2), { -1000.0, -1.0, 100.0, 1000.0 });
    QCustomPlot logPlot;
    plateausAreEvenIn(logPlot, QCPScale::log(), { 1.0, 10.0, 100.0, 1000.0 });
}

// A log axis' first and last column (and row) cover a full one: the missing half is mirrored in
// log space, so the data spreads half a cell past its own key. The colour map clamps its grid to
// the data, so this is measured on the resampler itself, which takes the wider range.
void TestDataSource2D::resampleLogAxisEndsAreFullWidth()
{
    const QCPScale logScale = QCPScale::log();
    const std::vector<double> x { 0.0, 1.0 };
    const std::vector<double> y { 10.0, 100.0 };
    std::vector<double> z; // row-major: z[i * 2 + j]
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j)
            z.push_back(y[j]);
    QCPSoADataSource2D src(x, y, z);

    std::unique_ptr<QCPColorMapData> rows(qcp::algo2d::resample(src, 0, 2, QCPRange(0, 1),
        QCPRange(1, 1000), 2, 200, { .yScale = logScale, .gapThreshold = 0.0, .forceSerial = true }));
    QVERIFY(rows);
    int firstRow = -1;
    for (int row = 0; row < rows->valueSize(); ++row)
        if (!std::isnan(rows->cell(QCP::CellIndex { 0, row })))
        {
            firstRow = row;
            break;
        }
    QVERIFY(firstRow > 0);
    // log10(1) .. log10(1000) over valueSize rows: the first data row is at 10, its span starts
    // at 10/sqrt(10) = 3.16 (without the mirror it would start at 10).
    const double rowsSpan = std::log10(1000.0) - std::log10(1.0);
    const double firstRowStart = std::pow(10.0,
        std::log10(1.0) + (firstRow - 0.5) * rowsSpan / rows->valueSize());
    QVERIFY2(firstRowStart < 5.0,
             qPrintable(QString("the first row starts at %1, not ~3.2").arg(firstRowStart)));

    std::vector<double> y2 { 0.0, 1.0 };
    std::vector<double> z2; // z[i * 2 + j], every column's value = its key
    for (double xi : { 10.0, 100.0 })
        for (int j = 0; j < 2; ++j)
            z2.push_back(xi);
    // The columns' keys, not their index.
    QCPSoADataSource2D srcX(std::vector<double> { 10.0, 100.0 }, y2, z2);
    std::unique_ptr<QCPColorMapData> columns(qcp::algo2d::resample(srcX, 0, 2, QCPRange(1, 1000),
        QCPRange(0, 1), 200, 2, { .xScale = logScale, .gapThreshold = 0.0, .forceSerial = true }));
    QVERIFY(columns);
    int firstColumn = -1, lastColumn = -1;
    for (int col = 0; col < columns->keySize(); ++col)
        if (!std::isnan(columns->cell(QCP::CellIndex { col, 0 })))
        {
            if (firstColumn < 0)
                firstColumn = col;
            lastColumn = col;
        }
    QVERIFY(firstColumn > 0 && lastColumn > firstColumn);
    const double columnsSpan = std::log10(1000.0) - std::log10(1.0);
    const auto keyAtColumnEdge = [&](double edge)
    { return std::pow(10.0, std::log10(1.0) + edge * columnsSpan / columns->keySize()); };
    QVERIFY2(keyAtColumnEdge(firstColumn - 0.5) < 5.0,
             qPrintable(QString("the first column starts at %1, not ~3.2")
                            .arg(keyAtColumnEdge(firstColumn - 0.5))));
    QVERIFY2(keyAtColumnEdge(lastColumn + 0.5) > 200.0,
             qPrintable(QString("the last column ends at %1, not ~316")
                            .arg(keyAtColumnEdge(lastColumn + 0.5))));

    // The column before a gap mirrors the known half too: keys {1, 10, 1000} with the default gap
    // threshold flag the 10 -> 1000 step, so 10's span runs to 10*sqrt(10) = 31.6, not to 10.
    std::vector<double> gx { 1.0, 10.0, 1000.0 };
    std::vector<double> gz; // value = key
    for (double xi : gx)
        for (int j = 0; j < 2; ++j)
            gz.push_back(xi);
    QCPSoADataSource2D gapSrc(gx, y2, gz);
    std::unique_ptr<QCPColorMapData> gapGrid(qcp::algo2d::resample(gapSrc, 0, 3, QCPRange(1, 1000),
        QCPRange(0, 1), 200, 2, { .xScale = logScale, .forceSerial = true }));
    QVERIFY(gapGrid);
    const double gapSpan = std::log10(1000.0) - std::log10(1.0);
    const auto keyAtGapColumn = [&](double column)
    { return std::pow(10.0, std::log10(1.0) + (column + 0.5) * gapSpan / gapGrid->keySize()); };
    int lastBeforeGap = -1;
    for (int col = 0; col < gapGrid->keySize(); ++col)
        if (!std::isnan(gapGrid->cell(QCP::CellIndex { col, 0 })) && keyAtGapColumn(col) < 500.0)
            lastBeforeGap = col;
    QVERIFY(lastBeforeGap >= 0);
    QVERIFY2(keyAtGapColumn(lastBeforeGap) > 15.0,
             qPrintable(QString("the column before the gap stops at %1, not past 15")
                            .arg(keyAtGapColumn(lastBeforeGap))));

    // A descending log axis (a spectrogram stored top band first) mirrors the same way, and the
    // rows keep their order rather than inverting.
    std::vector<double> dy { 100.0, 10.0 };
    std::vector<double> dz; // value = row key
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j)
            dz.push_back(dy[j]);
    QCPSoADataSource2D descSrc(x, dy, dz);
    std::unique_ptr<QCPColorMapData> descGrid(qcp::algo2d::resample(descSrc, 0, 2, QCPRange(0, 1),
        QCPRange(1, 1000), 2, 200, { .yScale = logScale, .gapThreshold = 0.0, .forceSerial = true }));
    QVERIFY(descGrid);
    int firstData = -1, lastData = -1;
    for (int row = 0; row < descGrid->valueSize(); ++row)
        if (!std::isnan(descGrid->cell(QCP::CellIndex { 0, row })))
        {
            if (firstData < 0)
                firstData = row;
            lastData = row;
        }
    QVERIFY(firstData > 0 && lastData > firstData);
    const double descSpan = std::log10(1000.0) - std::log10(1.0);
    const auto keyAtDescRow = [&](double row)
    { return std::pow(10.0, std::log10(1.0) + (row + 0.5) * descSpan / descGrid->valueSize()); };
    // The grid is always ascending in value: the descending rows' mirrored ends put 10's span at
    // 3.16 and 100's at 316, so the data covers both, in that order.
    QVERIFY2(keyAtDescRow(firstData) < 5.0,
             qPrintable(QString("the lowest descending row is at %1, not ~3.2")
                            .arg(keyAtDescRow(firstData))));
    QVERIFY2(keyAtDescRow(lastData) > 200.0,
             qPrintable(QString("the highest descending row is at %1, not ~316")
                            .arg(keyAtDescRow(lastData))));
}

// A symlog key axis routinely has a sample at 0. The column beside it must span to the midpoint in
// scale space like any other, not collapse to half a column because 0 doubles as the "no neighbour"
// sentinel.
void TestDataSource2D::resampleSymlogColumnBesideZeroIsFullWidth()
{
    const QCPScale symlog = QCPScale::symlog(2);
    const std::vector<double> x { -2.0, -1.0, 0.0, 1.0, 2.0 };
    const std::vector<double> y { 0.0, 1.0 };
    std::vector<double> z; // row-major: z[i * 2 + j], every column's value = its key
    for (double xi : x)
        for (int j = 0; j < 2; ++j)
            z.push_back(xi);
    QCPSoADataSource2D src(x, y, z);

    std::unique_ptr<QCPColorMapData> grid(qcp::algo2d::resample(src, 0, 5, QCPRange(-2, 2), QCPRange(0, 1),
        200, 2, { .xScale = symlog, .gapThreshold = 0.0, .forceSerial = true }));
    QVERIFY(grid);
    // The five spans tile [-2, 2] in scale space, so every cell has a value: a half-width column
    // leaves a ring of empty cells beside the zero key.
    int empty = 0;
    for (int col = 0; col < grid->keySize(); ++col)
        if (std::isnan(grid->cell(QCP::CellIndex { col, 0 })))
            ++empty;
    QVERIFY2(empty == 0, qPrintable(QString("%1 of %2 columns hold nothing").arg(empty)
                                        .arg(grid->keySize())));
}

void TestDataSource2D::unevenCellsMeetHalfway_data()
{
    QTest::addColumn<double>("gapThreshold");
    QTest::newRow("no step is a gap") << 1.5;
    QTest::newRow("no gap detection") << 0.0;
}

// Neither the columns nor the rows are evenly spaced: channels often are not. The cells share their
// borders, with no blank stripe between two of them.
void TestDataSource2D::unevenCellsMeetHalfway()
{
    QFETCH(double, gapThreshold);
    const std::vector<double> x { 0, 1, 2, 3.4 }, y { 0, 1, 3, 9 };
    std::vector<double> z;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            z.push_back(10 * i + j);
    QCPSoADataSource2D src(x, y, z);

    std::unique_ptr<QCPColorMapData> grid(qcp::algo2d::resample(src, 0, 4, QCPRange(0, 3.4),
        QCPRange(0, 9), 35, 91, { .gapThreshold = gapThreshold, .forceSerial = true }));
    QVERIFY(grid);
    const auto nearest = [](const std::vector<double>& centres, double at)
    {
        return std::ranges::min_element(centres, {}, [at](double c) { return std::abs(c - at); })
            - centres.begin();
    };
    for (int col = 0; col < 35; ++col)
        for (int row = 0; row < 91; ++row)
        {
            const double key = col * 0.1, value = row * 0.1;
            const bool isOnABorder = std::ranges::any_of(std::vector { 0.5, 1.5, 2.7 }, [&](double b) { return std::abs(key - b) < 0.06; })
                || std::ranges::any_of(std::vector { 0.5, 2.0, 6.0 }, [&](double b) { return std::abs(value - b) < 0.06; });
            QVERIFY2(!std::isnan(grid->cell(QCP::CellIndex { col, row })), qPrintable(QString("nothing at %1, %2").arg(key).arg(value)));
            if (!isOnABorder)
                QCOMPARE(grid->cell(QCP::CellIndex { col, row }), double(10 * nearest(x, key) + nearest(y, value)));
        }
}

// A log axis with a negative range spaces its grid and its cells geometrically on the negative
// side of zero, using the sign of the range.
void TestDataSource2D::resampleLogKeyAxisSpacesANegativeRangeGeometrically()
{
    const QCPScale logScale = QCPScale::log();
    const std::vector<double> x { -1000.0, -100.0, -10.0, -1.0 };
    const std::vector<double> y { 0.0, 1.0 };
    std::vector<double> z; // row-major: z[i * 2 + j], every column's value = its key
    for (double xi : x)
        for (int j = 0; j < 2; ++j)
            z.push_back(xi);
    QCPSoADataSource2D src(x, y, z);

    std::unique_ptr<QCPColorMapData> grid(qcp::algo2d::resample(src, 0, 4, QCPRange(-1000, -1),
        QCPRange(0, 1), 4, 2, { .xScale = logScale, .gapThreshold = 0.0, .forceSerial = true }));
    QVERIFY(grid);
    // Four log-spaced bins land on the four source columns, whose edges are geometric midpoints.
    QCOMPARE(grid->cell(QCP::CellIndex { 0, 0 }), -1000.0);
    QCOMPARE(grid->cell(QCP::CellIndex { 1, 0 }), -100.0);
    QCOMPARE(grid->cell(QCP::CellIndex { 2, 0 }), -10.0);
    QCOMPARE(grid->cell(QCP::CellIndex { 3, 0 }), -1.0);
}

// A sample at or below zero on a positive log key axis has no bin: it must be dropped, not folded
// into the first bin (which is where the NaN span used to send it).
void TestDataSource2D::resampleSkipsANonPositiveColumnOnALogKeyAxis()
{
    const QCPScale logScale = QCPScale::log();
    const std::vector<double> x { -5.0, 1.0, 10.0, 100.0 };
    const std::vector<double> y { 0.0, 1.0 };
    std::vector<double> z; // every column's value = its key
    for (double xi : x)
        for (int j = 0; j < 2; ++j)
            z.push_back(xi);
    QCPSoADataSource2D src(x, y, z);

    std::unique_ptr<QCPColorMapData> grid(qcp::algo2d::resample(src, 0, 4, QCPRange(1, 100), QCPRange(0, 1),
        4, 2, { .xScale = logScale, .gapThreshold = 0.0, .forceSerial = true }));
    QVERIFY(grid);
    QCOMPARE(grid->cell(QCP::CellIndex { 0, 0 }), 1.0);
    for (int col = 0; col < grid->keySize(); ++col)
        QVERIFY2(std::isnan(grid->cell(QCP::CellIndex { col, 0 })) || grid->cell(QCP::CellIndex { col, 0 }) > 0.0,
                 qPrintable(QString("column %1 holds %2, the dropped key -5 leaked into it")
                                .arg(col)
                                .arg(grid->cell(QCP::CellIndex { col, 0 }))));
}

// The row side follows the same rule: a log value axis over a non-positive range bins linearly.
void TestDataSource2D::resampleLogValueAxisFallsBackOnANonPositiveRange()
{
    const QCPScale logScale = QCPScale::log();
    const std::vector<double> x { 0.0, 1.0 };
    const std::vector<double> y { -1000.0, 1.0 };
    std::vector<double> z; // every row's value = its key
    for (int i = 0; i < 2; ++i)
        for (double yi : y)
            z.push_back(yi);
    QCPSoADataSource2D src(x, y, z);

    std::unique_ptr<QCPColorMapData> grid(qcp::algo2d::resample(src, 0, 2, QCPRange(0, 1),
        QCPRange(-1000, 1000), 2, 5, { .yScale = logScale, .gapThreshold = 0.0, .forceSerial = true }));
    QVERIFY(grid);
    // Linear half-spacings reach the row below from the key 1 row; a geometric span of a single
    // positive value collapses onto itself and stops two rows higher.
    QCOMPARE(grid->cell(QCP::CellIndex { 0, 0 }), -1000.0);
    QVERIFY2(
        qAbs(grid->cell(QCP::CellIndex { 0, 1 }) - (-499.5)) < 1e-9,
        qPrintable(
            QString("the second row holds %1, not the mean of -1000 and 1").arg(grid->cell(QCP::CellIndex { 0, 1 }))));
}

namespace
{
//! Cells with a hole and an infinity, where the ranges put them.
QCPColorMapData waves(int columns, int rows, const QCPRange& keys, const QCPRange& values)
{
    QCPColorMapData cells(QCP::GridSize { columns, rows }, QCP::Extent { keys, values });
    for (int i = 0; i < columns; ++i)
        for (int j = 0; j < rows; ++j)
            cells.setCell(QCP::CellIndex { i, j }, 2 + std::sin(0.7 * i) + std::cos(0.9 * j));
    cells.setCell(QCP::CellIndex { columns / 2, rows / 2 }, std::nan(""));
    cells.setCell(QCP::CellIndex { columns / 3, rows / 3 }, std::numeric_limits<double>::infinity());
    cells.recalculateDataBounds();
    return cells;
}

//! The same numbers as three arrays.
auto arraysOf(const QCPColorMapData& cells)
{
    std::vector<double> x, y, z;
    double coordinate = 0;
    for (int j = 0; j < cells.valueSize(); ++j)
    {
        {
    const QCP::Data qcpCoord = cells.cellToCoord(QCP::CellIndex { 0, j });
    coordinate = qcpCoord.y;
}
        y.push_back(coordinate);
    }
    for (int i = 0; i < cells.keySize(); ++i)
    {
        {
    const QCP::Data qcpCoord = cells.cellToCoord(QCP::CellIndex { i, 0 });
    coordinate = qcpCoord.x;
}
        x.push_back(coordinate);
        for (int j = 0; j < cells.valueSize(); ++j)
            z.push_back(cells.cell(QCP::CellIndex { i, j }));
    }
    return QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>>(
        std::move(x), std::move(y), std::move(z));
}

bool sameNumber(double a, double b)
{
    return a == b || (std::isnan(a) && std::isnan(b));
}
}

void TestDataSource2D::aGridSourceAnswersLikeArrays()
{
    const QCPColorMapData cells = waves(7, 5, QCPRange(-3, 3), QCPRange(1, 9));
    const QCPGridSource2D grid(cells);
    const auto arrays = arraysOf(cells);
    QCOMPARE(grid.cells().rawData(), cells.rawData()); // shared, not copied
    QCOMPARE(grid.xSize(), arrays.xSize());
    QCOMPARE(grid.ySize(), arrays.ySize());
    QVERIFY(!grid.yIs2D());
    for (qsizetype i = 0; i < grid.xSize(); ++i)
    {
        QCOMPARE(grid.xAt(i), arrays.xAt(i));
        for (qsizetype j = 0; j < grid.ySize(); ++j)
        {
            QCOMPARE(grid.yAt(i, j), arrays.yAt(i, j));
            QVERIFY(sameNumber(grid.zAt(i, j), arrays.zAt(i, j)));
        }
    }
    for (const auto domain : { QCP::sdBoth, QCP::sdNegative, QCP::sdPositive })
    {
        bool found = false, expected = false;
        QCOMPARE(grid.xRange(found, domain), arrays.xRange(expected, domain));
        QCOMPARE(found, expected);
        QCOMPARE(grid.yRange(found, domain), arrays.yRange(expected, domain));
        QCOMPARE(found, expected);
    }
    for (const auto& [begin, end] : { std::pair { 0, -1 }, { 2, 4 }, { 5, 99 }, { 4, 4 } })
    {
        bool found = false, expected = false;
        QCOMPARE(grid.zRange(found, begin, end), arrays.zRange(expected, begin, end));
        QCOMPARE(found, expected);
    }
    for (const double key : { -9.0, -3.0, -0.4, 1.0, 3.0, 9.0 })
    {
        QCOMPARE(grid.findXBegin(key), arrays.findXBegin(key));
        QCOMPARE(grid.findXEnd(key), arrays.findXEnd(key));
    }
}

void TestDataSource2D::aGridResamplesLikeArrays_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<QSize>("size");
    QTest::addColumn<bool>("serial");
    for (const bool serial : { true, false })
        for (const QSize size : { QSize(7, 5), QSize(1500, 900) }) // the second one runs on several threads
        {
            const QString about = QStringLiteral(" %1x%2 %3").arg(size.width()).arg(size.height())
                                      .arg(serial ? "serial" : "parallel");
            QTest::newRow(qPrintable("linear" + about)) << QCPScale::linear() << size << serial;
            QTest::newRow(qPrintable("log" + about)) << QCPScale::log() << size << serial;
            QTest::newRow(qPrintable("symlog" + about)) << QCPScale::symlog(2) << size << serial;
        }
}

void TestDataSource2D::aGridResamplesLikeArrays()
{
    QFETCH(QCPScale, scale);
    QFETCH(QSize, size);
    QFETCH(bool, serial);
    const QCPRange keys(1, 50), values(2, 90);
    const QCPColorMapData cells = waves(size.width(), size.height(), keys, values);
    const auto resampled = [&](const QCPDataSource2D& source)
    {
        return std::unique_ptr<QCPColorMapData>(
            qcp::algo2d::resample(source, 0, source.xSize(), keys, values, 160, 120,
                { .xScale = scale, .yScale = scale, .forceSerial = serial }));
    };
    const auto fromGrid = resampled(QCPGridSource2D(cells));
    const auto fromArrays = resampled(arraysOf(cells));
    QVERIFY(fromGrid && fromArrays);
    QCOMPARE(fromGrid->dataBounds(), fromArrays->dataBounds());
    for (int i = 0; i < 160; ++i)
        for (int j = 0; j < 120; ++j)
            QVERIFY(sameNumber(fromGrid->cell(QCP::CellIndex { i, j }), fromArrays->cell(QCP::CellIndex { i, j })));
}

void TestDataSource2D::anEditLeavesAGridSourceAlone()
{
    QCPColorMapData cells(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) }, { 1, 2, 3, 4 });
    const QCPGridSource2D grid(cells);
    cells.setCell(QCP::CellIndex { 0, 0 }, 50);
    cells.setRange(QCP::Extent { QCPRange(7, 8), QCPRange(7, 8) });
    cells.setSize(QCP::GridSize { 9, 9 });
    QCOMPARE(grid.xSize(), 2);
    QCOMPARE(grid.xAt(0), 0.0);
    QCOMPARE(grid.zAt(0, 0), 1.0);
    QCOMPARE(grid.zAt(1, 0), 2.0);
    QCOMPARE(grid.zAt(0, 1), 3.0);
}

namespace
{
void addScales()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::newRow("linear") << QCPScale::linear();
    QTest::newRow("log") << QCPScale::log();
    QTest::newRow("symlog") << QCPScale::symlog(2);
}
}

void TestDataSource2D::oneColumnFillsItsRange_data() { addScales(); }

void TestDataSource2D::oneColumnFillsItsRange()
{
    QFETCH(QCPScale, scale);
    const QCPGridSource2D grid(QCPColorMapData(QCP::GridSize { 1, 2 }, QCP::Extent { QCPRange(10, 20), QCPRange(1, 2) }, { 5, 7 }));
    // An output wider than the column: what lies beyond its range stays empty.
    const std::unique_ptr<QCPColorMapData> out(
        qcp::algo2d::resample(grid, 0, 1, QCPRange(5, 25), QCPRange(1, 2), 201, 2, { .xScale = scale }));
    QVERIFY(out);
    int inside = 0;
    for (int i = 0; i < 201; ++i)
    {
        const double at = scale.fromScale(
            std::lerp(scale.toScale(5.0), scale.toScale(25.0), i / 200.0));
        if (at < 9.8 || at > 20.2)
            QVERIFY2(std::isnan(out->cell(QCP::CellIndex { i, 0 })), qPrintable(QString::number(at)));
        else if (at > 10.2 && at < 19.8)
        {
            QCOMPARE(out->cell(QCP::CellIndex { i, 0 }), 5.0);
            QCOMPARE(out->cell(QCP::CellIndex { i, 1 }), 7.0);
            ++inside;
        }
    }
    QVERIFY(inside > 60);
}

void TestDataSource2D::oneRowFillsItsRange_data() { addScales(); }

void TestDataSource2D::oneRowFillsItsRange()
{
    QFETCH(QCPScale, scale);
    const QCPGridSource2D grid(QCPColorMapData(QCP::GridSize { 2, 1 }, QCP::Extent { QCPRange(1, 2), QCPRange(10, 20) }, { 5, 7 }));
    const std::unique_ptr<QCPColorMapData> out(
        qcp::algo2d::resample(grid, 0, 2, QCPRange(1, 2), QCPRange(10, 20), 2, 50, { .yScale = scale }));
    QVERIFY(out);
    for (int j = 0; j < 50; ++j)
    {
        QCOMPARE(out->cell(QCP::CellIndex { 0, j }), 5.0);
        QCOMPARE(out->cell(QCP::CellIndex { 1, j }), 7.0);
    }
}

void TestDataSource2D::arrayGridsTakeCellEdges()
{
    auto* cm = mPlot->add<QCPColorMap>().get();
    cm->setData(std::vector<double> { 0, 1, 10 }, std::vector<double> { 0, 20 },
                std::vector<double> { 1, 2, 3, 4 });
    const QCPDataSource2D* source = cm->dataSource().get();
    QVERIFY(source);
    QCOMPARE(source->xSize(), 2);
    QCOMPARE(source->ySize(), 2);
    QVERIFY(source->hasXEdges());
    QVERIFY(!source->hasYEdges());
    QCOMPARE(source->xEdge(0), 0.0);
    QCOMPARE(source->xEdge(1), 1.0);
    QCOMPARE(source->xEdge(2), 10.0);
    QCOMPARE(source->xAt(0), 0.5);
    QCOMPARE(source->xAt(1), 5.5);
    bool found = false;
    QCOMPARE(source->xRange(found), QCPRange(0, 10));
    QVERIFY(found);
    found = false;
    QCOMPARE(source->yRange(found), QCPRange(0, 20));

    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(
        *source, 0, source->xSize(), QCPRange(0, 10), QCPRange(0, 20), 11, 2));
    QVERIFY(out);
    QVERIFY(out->cell(QCP::CellIndex { 0, 0 }) == 1.0 || out->cell(QCP::CellIndex { 0, 0 }) == 2.0);
    QVERIFY(out->cell(QCP::CellIndex { 10, 0 }) == 3.0 || out->cell(QCP::CellIndex { 10, 0 }) == 4.0);

    // Rows from the top down, by their edges.
    const QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>> falling(
        { 0, 1, 10 }, { 20, 18, 0 }, { 1, 2, 3, 4 }, true, true);
    QCOMPARE(falling.yAt(0, 1), 9.0);
    const std::unique_ptr<QCPColorMapData> cells(
        qcp::algo2d::resample(falling, 0, 2, QCPRange(0, 10), QCPRange(0, 20), 11, 21));
    QVERIFY(cells);
    QCOMPARE(cells->cell(QCP::CellIndex { 5, 20 }), 3.0);
    QCOMPARE(cells->cell(QCP::CellIndex { 5, 17 }), 4.0);
    QCOMPARE(cells->cell(QCP::CellIndex { 2, 0 }), 4.0);

    double vx[] = { 0, 10 };
    double vy[] = { 0, 1, 2 };
    double vz[] = { 1, 2, 3 };
    auto* viewed = mPlot->add<QCPColorMap>().get();
    viewed->viewData(vx, 2, vy, 3, vz, 3, qcp::unowned);
    const QCPDataSource2D* viewSource = viewed->dataSource().get();
    QVERIFY(viewSource);
    QCOMPARE(viewSource->xSize(), 1);
    QCOMPARE(viewSource->ySize(), 3);
    QVERIFY(viewSource->hasXEdges());
    QTRY_VERIFY_WITH_TIMEOUT(!viewed->pipeline().isBusy(), 5000);
}

void TestDataSource2D::aSingleCentreAlongAnAxisIsAcceptedWithAWarning()
{
    auto* cm = mPlot->add<QCPColorMap>().get();
    const test_misuse::Scoped misuses;
    cm->setData(std::vector<double> { 5 }, std::vector<double> { 0, 1 },
                std::vector<double> { 1, 2 });
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(test_misuse::calls[0].what.find("edge") != std::string::npos,
             test_misuse::calls[0].what.c_str());
    QVERIFY(cm->dataSource() != nullptr);
    QCOMPARE(cm->dataSource()->xSize(), qsizetype(1));
    QCOMPARE(cm->dataSource()->ySize(), qsizetype(2));
    QCOMPARE(cm->dataSource()->xAt(0), 5.0);

    cm->setData(std::vector<double> { 5 }, std::vector<double> { 7 },
                std::vector<double> { 1 });
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QVERIFY2(test_misuse::calls[1].what.find("edge") != std::string::npos,
             test_misuse::calls[1].what.c_str());
    QVERIFY(cm->dataSource() != nullptr);
    QCOMPARE(cm->dataSource()->xSize(), qsizetype(1));
    QCOMPARE(cm->dataSource()->ySize(), qsizetype(1));
}

void TestDataSource2D::anAmbiguousArrayShapeIsMisuse()
{
    auto* cm = mPlot->add<QCPColorMap>().get();
    const test_misuse::Scoped misuses;
    cm->setData(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                std::vector<double> { 1, 2 });
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    const QString message = QString::fromStdString(test_misuse::calls[0].what);
    QVERIFY2(message.contains("2-D"), qPrintable(message));
    QVERIFY2(message.contains("columns"), qPrintable(message));
    QVERIFY(cm->dataSource() == nullptr);
    const double x[] = { 0, 1 };
    const double y[] = { 0, 1 };
    const double z[] = { 1, 2 };
    cm->viewData(x, 2, y, 2, z, 2, qcp::unowned);
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QVERIFY2(QString::fromStdString(test_misuse::calls[1].what).contains("2-D"),
             test_misuse::calls[1].what.c_str());
    QVERIFY(cm->dataSource() == nullptr);
}

void TestDataSource2D::oneColumnOfArraysHasNoWidth()
{
    const QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>> source(
        { 15 }, { 1, 2 }, { 5, 7 });
    QCOMPARE(qcp::algo2d::resample(source, 0, 1, QCPRange(10, 20), QCPRange(1, 2), 10, 2),
             nullptr);
}

void TestDataSource2D::rowsOutsideTheViewStayOut()
{
    const QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>> source(
        { 0, 1 }, { 0, 1, 2, 3, 4 }, { 100, 100, 5, 100, 100, 100, 100, 5, 100, 100 });
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(source, 0, 2, QCPRange(0, 1),
        QCPRange(1.6, 2.4), 2, 9));
    QVERIFY(out);
    for (int j = 0; j < 9; ++j)
        QCOMPARE(out->cell(QCP::CellIndex { 0, j }), 5.0);
}

void TestDataSource2D::aMissingChannelLeavesItsNeighbourInPlace()
{
    const double nan = std::nan("");
    const QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>> source(
        { 0, 1 }, { 0, 10, 20, 30, nan, 10, 20, 30 }, { 1, 2, 3, 4, 1, 2, 3, 4 });
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(source, 0, 2, QCPRange(0, 1),
        QCPRange(0, 30), 2, 31));
    QVERIFY(out);
    QCOMPARE(out->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QVERIFY(std::isnan(out->cell(QCP::CellIndex { 1, 0 })));
    QCOMPARE(out->cell(QCP::CellIndex { 1, 7 }), 2.0); // half a row below its centre at 10
    QCOMPARE(out->cell(QCP::CellIndex { 1, 13 }), 2.0);
}

void TestDataSource2D::aGapBesideTheViewIsStillAGap()
{
    // The view lies between the columns at 2 and 8, where nothing was recorded.
    const QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>> source(
        { 0, 1, 2, 8, 9, 10 }, { 0, 1 }, std::vector<double>(12, 1.0));
    const std::unique_ptr<QCPColorMapData> out(
        qcp::algo2d::resample(source, source.findXBegin(3), source.findXEnd(7), QCPRange(3, 7),
            QCPRange(0, 1), 9, 2));
    QVERIFY(out);
    for (int i = 0; i < 9; ++i)
        QVERIFY2(std::isnan(out->cell(QCP::CellIndex { i, 0 })), qPrintable(QString::number(i)));
}

void TestDataSource2D::columnsEvenOnTheAxisOrInTheDataHaveNoGap_data()
{
    QTest::addColumn<std::vector<double>>("x");
    QTest::addColumn<bool>("hasGap");
    QTest::newRow("even on the axis") << std::vector<double> { 1, 10, 100, 1000 } << false;
    QTest::newRow("even in the data") << std::vector<double> { 1, 2, 3, 4 } << false;
    QTest::newRow("a hole") << std::vector<double> { 1, 2, 3, 100, 101, 102 } << true;
    QTest::newRow("a hole in decades") << std::vector<double> { 1, 10, 100, 1e6, 1e7, 1e8 } << true;
}

void TestDataSource2D::columnsEvenOnTheAxisOrInTheDataHaveNoGap()
{
    QFETCH(std::vector<double>, x);
    QFETCH(bool, hasGap);
    const qsizetype columns = qsizetype(x.size());
    const QCPRange keys(x.front(), x.back());
    const QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>> source(
        x, { 0, 1 }, std::vector<double>(2 * x.size(), 1.0));
    const std::unique_ptr<QCPColorMapData> out(
        qcp::algo2d::resample(source, 0, columns, keys, QCPRange(0, 1), 200, 2,
            { .xScale = QCPScale::log() }));
    QVERIFY(out);
    bool foundHole = false;
    for (int i = 0; i < 200; ++i)
        foundHole = foundHole || std::isnan(out->cell(QCP::CellIndex { i, 0 }));
    QCOMPARE(foundHole, hasGap);
}

namespace
{
using ArraySource = QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>>;

//! f at every pair of centres.
template <typename F>
std::vector<double> sampled(const std::vector<double>& x, const std::vector<double>& y, const F& f)
{
    std::vector<double> z;
    for (const double key : x)
        for (const double value : y)
            z.push_back(f(key, value));
    return z;
}

//! The coordinate of an output cell on an axis that runs from \a from to \a to.
double centreOf(int i, int count, double from, double to, const QCPScale& scale)
{
    return scale.fromScale(std::lerp(scale.toScale(from), scale.toScale(to), double(i) / (count - 1)));
}
}

void TestDataSource2D::aPlaneIsSmoothedToItself_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<bool>("descending");
    for (const bool descending : { false, true })
    {
        const char* about = descending ? ", rows from the top down" : "";
        QTest::addRow("linear%s", about) << QCPScale::linear() << descending;
        QTest::addRow("log%s", about) << QCPScale::log() << descending;
        QTest::addRow("symlog%s", about) << QCPScale::symlog(3) << descending;
    }
}

void TestDataSource2D::aPlaneIsSmoothedToItself()
{
    QFETCH(QCPScale, scale);
    QFETCH(bool, descending);
    // Flat in the spaces of the axes and of the values, on centres that are not evenly spaced.
    const std::vector<double> x { 1, 2, 4, 7, 10 };
    std::vector<double> y { 1, 3, 6, 9 };
    if (descending)
        std::ranges::reverse(y);
    const auto plane = [&](double key, double value)
    { return scale.fromScale(1 + 0.2 * scale.toScale(key) + 0.3 * scale.toScale(value)); };
    const ArraySource source(x, y, sampled(x, y, plane));
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(
        source, 0, 5, QCPRange(1, 10), QCPRange(1, 9), 37, 23,
        { .xScale = scale, .yScale = scale, .zScale = scale, .gapThreshold = 0, .interpolation = QCP::Interpolation::Linear }));
    QVERIFY(out);
    for (int i = 0; i < 37; ++i)
        for (int j = 0; j < 23; ++j)
        {
            const double expected
                = plane(centreOf(i, 37, 1, 10, scale), centreOf(j, 23, 1, 9, scale));
            QVERIFY2(std::abs(out->cell(QCP::CellIndex { i, j }) - expected) < 1e-9 * std::abs(expected),
                     qPrintable(QStringLiteral("%1,%2: %3 for %4").arg(i).arg(j).arg(out->cell(QCP::CellIndex { i, j })).arg(expected)));
        }
}

void TestDataSource2D::smoothingStopsAtGapsAndHoles()
{
    const std::vector<double> x { 0, 1, 2, 8, 9, 10 }, y { 0, 1, 2, 3 };
    std::vector<double> z = sampled(x, y, [](double key, double value) { return key + 10 * value; });
    z[1 * 4 + 1] = std::nan(""); // the cell at (1, 1)
    const ArraySource source(x, y, z);
    const auto resampled = [&](bool interpolate)
    {
        return std::unique_ptr<QCPColorMapData>(
            qcp::algo2d::resample(source, 0, 6, QCPRange(-0.5, 10.5), QCPRange(-0.5, 3.5), 111, 41,
                                  { .interpolation = interpolate ? QCP::Interpolation::Linear : QCP::Interpolation::Nearest }));
    };
    const auto sharp = resampled(false), smooth = resampled(true);
    QVERIFY(sharp && smooth);
    int holes = 0, changed = 0;
    for (int i = 0; i < 111; ++i)
        for (int j = 0; j < 41; ++j)
        {
            QCOMPARE(std::isnan(smooth->cell(QCP::CellIndex { i, j })), std::isnan(sharp->cell(QCP::CellIndex { i, j })));
            holes += std::isnan(sharp->cell(QCP::CellIndex { i, j }));
            changed += smooth->cell(QCP::CellIndex { i, j }) != sharp->cell(QCP::CellIndex { i, j }) && !std::isnan(sharp->cell(QCP::CellIndex { i, j }));
        }
    QVERIFY(holes > 50 * 41);
    QVERIFY(changed > 1000);
}

void TestDataSource2D::smoothingHoldsTheOuterValues()
{
    const ArraySource source({ 0, 10 }, { 0, 10 }, { 1, 2, 3, 4 });
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(
        source, 0, 2, QCPRange(-5, 15), QCPRange(-5, 15), 41, 41, { .interpolation = QCP::Interpolation::Linear }));
    QVERIFY(out);
    QCOMPARE(out->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QCOMPARE(out->cell(QCP::CellIndex { 0, 40 }), 2.0);
    QCOMPARE(out->cell(QCP::CellIndex { 40, 0 }), 3.0);
    QCOMPARE(out->cell(QCP::CellIndex { 40, 40 }), 4.0);
    QCOMPARE(out->cell(QCP::CellIndex { 20, 0 }), 2.0); // halfway along the lower edge
    QCOMPARE(out->cell(QCP::CellIndex { 20, 20 }), 2.5);
}

void TestDataSource2D::smoothingAveragesDenseCells()
{
    std::vector<double> x(1000), z;
    for (int i = 0; i < 1000; ++i)
    {
        x[std::size_t(i)] = i;
        z.insert(z.end(), { i % 2 ? 10.0 : 0.0, i % 2 ? 30.0 : 0.0 }); // noise that must not alias
    }
    const ArraySource source(x, { 0, 1 }, z);
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(
        source, 0, 1000, QCPRange(0, 999), QCPRange(0, 1), 25, 3, { .interpolation = QCP::Interpolation::Linear }));
    QVERIFY(out);
    for (int i = 1; i < 24; ++i)
    {
        QVERIFY(std::abs(out->cell(QCP::CellIndex { i, 0 }) - 5) < 0.3);
        QVERIFY(std::abs(out->cell(QCP::CellIndex { i, 1 }) - 10) < 0.6); // between the two rows
        QVERIFY(std::abs(out->cell(QCP::CellIndex { i, 2 }) - 15) < 0.9);
    }
}

void TestDataSource2D::aMeanCellHidesNoGapTheSharpPictureShows_data()
{
    QTest::addColumn<double>("gap");
    for (const double gap : { 3.0, 8.0, 12.0, 17.0, 25.0, 60.0 })
        QTest::addRow("%g between the columns, 10 in a cell", gap) << gap;
}

void TestDataSource2D::aMeanCellHidesNoGapTheSharpPictureShows()
{
    QFETCH(double, gap);
    for (int before = 40; before < 50; ++before) // the gap at every place in a cell
    {
        std::vector<double> x;
        for (int i = 0; i < 100; ++i)
            x.push_back(i < before ? i : i - 1 + gap);
        const std::vector<double> y { 0, 1 };
        const ArraySource source(x, y, sampled(x, y, [](double key, double) { return key; }));
        const QCPRange shown(-0.5, x.back() + 0.5); // a map asks for no cell beyond its own
        const int cells = int(shown.size() / 10) + 1;
        const auto resampled = [&](bool interpolate)
        {
            return std::unique_ptr<QCPColorMapData>(
                qcp::algo2d::resample(source, 0, 100, shown, QCPRange(0, 1), cells, 2,
                                      { .interpolation = interpolate ? QCP::Interpolation::Linear : QCP::Interpolation::Nearest }));
        };
        const auto sharp = resampled(false), smooth = resampled(true);
        QVERIFY(sharp && smooth);
        for (int i = 0; i < cells; ++i)
            QVERIFY2(!std::isnan(sharp->cell(QCP::CellIndex { i, 0 })) || std::isnan(smooth->cell(QCP::CellIndex { i, 0 })),
                     qPrintable(QStringLiteral("cell %1, gap after %2 columns").arg(i).arg(before)));
    }
}

void TestDataSource2D::aCellWithoutAPlaceIsInNoMean()
{
    // Two columns in each output cell; the bright cell has no place on the value axis.
    const ArraySource source({ 0, 1, 10, 11 }, { 0, 1, qQNaN(), 1, 0, 1, 0, 1 }, { 1, 1, 1000, 1, 1, 1, 1, 1 });
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(
        source, 0, 4, QCPRange(0.5, 10.5), QCPRange(0, 1), 2, 2, { .gapThreshold = 0, .interpolation = QCP::Interpolation::Linear }));
    QVERIFY(out);
    QCOMPARE(out->cell(QCP::CellIndex { 0, 0 }), 1.0);
}

void TestDataSource2D::smoothingFollowsDriftingRows()
{
    // The bright channel climbs from 1 to 3: halfway between the columns it is at 2.
    const ArraySource source({ 0, 10 }, { 0, 1, 2, 2, 3, 4 }, { 0, 100, 0, 0, 100, 0 });
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(
        source, 0, 2, QCPRange(0, 10), QCPRange(0, 4), 3, 41, { .interpolation = QCP::Interpolation::Linear }));
    QVERIFY(out);
    QVERIFY(std::abs(out->cell(QCP::CellIndex { 0, 10 }) - 100) < 1e-9);
    QVERIFY(std::abs(out->cell(QCP::CellIndex { 1, 20 }) - 100) < 1e-9);
    QVERIFY(std::abs(out->cell(QCP::CellIndex { 2, 30 }) - 100) < 1e-9);
}

void TestDataSource2D::smoothingIsTheSameOnManyThreads()
{
    const QCPGridSource2D source(waves(1500, 900, QCPRange(1, 50), QCPRange(2, 90)));
    const auto resampled = [&](bool serial)
    {
        return std::unique_ptr<QCPColorMapData>(qcp::algo2d::resample(
            source, 0, 1500, QCPRange(1, 50), QCPRange(2, 90), 160, 120,
            { .xScale = QCPScale::log(), .interpolation = QCP::Interpolation::Linear, .forceSerial = serial }));
    };
    const auto one = resampled(true), many = resampled(false);
    for (int i = 0; i < 160; ++i)
        for (int j = 0; j < 120; ++j)
            QVERIFY(sameNumber(one->cell(QCP::CellIndex { i, j }), many->cell(QCP::CellIndex { i, j })));
}

void TestDataSource2D::alphaIsAveragedAndWeighsTheCells()
{
    // Four columns for two output cells: visible beside invisible, then two half visible ones.
    const QCPColorMapData cells(QCP::GridSize { 4, 2 }, QCP::Extent { QCPRange(0, 3), QCPRange(0, 1) }, { 1, 3, 2, 6, 1, 3, 2, 6 }, { 255, 0, 100, 50, 255, 0, 100, 50 });
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(
        QCPGridSource2D(cells), 0, 4, QCPRange(0.5, 2.5), QCPRange(0, 1), 2, 2));
    QVERIFY(out);
    QCOMPARE(out->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QVERIFY(out->alpha(QCP::CellIndex { 0, 0 }) == 127 || out->alpha(QCP::CellIndex { 0, 0 }) == 128);
    QCOMPARE(out->cell(QCP::CellIndex { 1, 0 }), (2.0 * 100 + 6.0 * 50) / 150);
    QCOMPARE(int(out->alpha(QCP::CellIndex { 1, 0 })), 75);
}

void TestDataSource2D::smoothingBlendsAlpha()
{
    const QCPColorMapData cells(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 10), QCPRange(0, 1) }, { 4, 8, 4, 8 }, { 200, 0, 200, 0 });
    const std::unique_ptr<QCPColorMapData> out(
        qcp::algo2d::resample(QCPGridSource2D(cells), 0, 2, QCPRange(0, 10), QCPRange(0, 1), 11, 2,
                              { .interpolation = QCP::Interpolation::Linear }));
    QVERIFY(out);
    QCOMPARE(int(out->alpha(QCP::CellIndex { 0, 0 })), 200);
    QCOMPARE(int(out->alpha(QCP::CellIndex { 5, 0 })), 100);
    QCOMPARE(int(out->alpha(QCP::CellIndex { 10, 0 })), 0);
    QCOMPARE(out->cell(QCP::CellIndex { 5, 0 }), 4.0); // the invisible cell lends no colour
}

void TestDataSource2D::noAlphaNoAlphaPlane()
{
    const QCPColorMapData cells = waves(7, 5, QCPRange(0, 1), QCPRange(0, 1));
    const std::unique_ptr<QCPColorMapData> out(qcp::algo2d::resample(
        QCPGridSource2D(cells), 0, 7, QCPRange(0, 1), QCPRange(0, 1), 20, 20, { .interpolation = QCP::Interpolation::Linear }));
    QVERIFY(out);
    QCOMPARE(out->rawAlpha(), nullptr);
}

// The borders of the cells and those of the output are the same up to rounding: no cell may leak
// into its neighbour for it.
void TestDataSource2D::aGridOnItsOwnCentresIsCopied()
{
    for (const int size : { 7, 100, 399, 1000 })
    {
        const QCPColorMapData cells = waves(size, size, QCPRange(0.1, 10.3), QCPRange(-3.7, 11.9));
        const std::unique_ptr<QCPColorMapData> out(
            qcp::algo2d::resample(QCPGridSource2D(cells), 0, size, cells.keyRange(), cells.valueRange(), size, size));
        int changed = 0;
        for (int i = 0; i < size; ++i)
            for (int j = 0; j < size; ++j)
                changed += !sameNumber(out->cell(QCP::CellIndex { i, j }), cells.cell(QCP::CellIndex { i, j }));
        QCOMPARE(changed, 0);
    }
}
