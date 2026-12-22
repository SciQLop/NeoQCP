#include "test-data-swap.h"
#include "qcustomplot.h"
#include "plottables/plottable-multigraph.h"
#include "plottables/plottable-graph2.h"
#include "layoutelements/layoutelement-axisrect.h"
#include <cmath>
#include <span>
#include <vector>

namespace {
std::vector<double> ramp(int n, double x0 = 0.0)
{
    std::vector<double> v(n);
    for (int i = 0; i < n; ++i)
        v[i] = x0 + i;
    return v;
}
std::vector<std::vector<double>> sines(int n, int cols)
{
    std::vector<std::vector<double>> out(cols, std::vector<double>(n));
    for (int c = 0; c < cols; ++c)
        for (int i = 0; i < n; ++i)
            out[c][i] = std::sin(i * 0.01 * (c + 1));
    return out;
}

// Minimal plottable that always has pending data and counts commits.
class PendingStub : public QCPAbstractPlottable
{
public:
    PendingStub(QCPAxis* k, QCPAxis* v) : QCPAbstractPlottable(k, v) {}
    int commits = 0;
    const QElapsedTimer* clock = nullptr;
    qint64 committedAt = -1; // clock time of the first commit, if a clock is set
    bool pending = true;
    bool committer = true; // commitPendingData()'s return value
    QPointF stall; // non-null once set: makes the layer translate on replot

    bool hasPendingData() const override { return pending; }
    bool commitPendingData() override
    {
        if (clock && committedAt < 0)
            committedAt = clock->elapsed();
        ++commits;
        return committer;
    }
    void notifyBusy() { updateEffectiveBusy(); }
    QPointF stallPixelOffset() const override { return stall; }

    double selectTest(const QPointF&, bool, QVariant* = nullptr) const override { return -1; }
    QCPRange getKeyRange(bool& found, QCP::SignDomain = QCP::sdBoth) const override
    { found = false; return {}; }
    QCPRange getValueRange(bool& found, QCP::SignDomain = QCP::sdBoth,
                           const QCPRange& = QCPRange()) const override
    { found = false; return {}; }
    void draw(QCPPainter*) override {}
    void drawLegendIcon(QCPPainter*, const QRectF&) const override {}
};
} // namespace

void TestDataSwap::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
}

void TestDataSwap::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestDataSwap::pendingCountsAsBusy()
{
    auto* p = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    p->notifyBusy();
    QVERIFY(p->busy());
    p->pending = false;
    p->notifyBusy();
    QVERIFY(!p->busy());
}

void TestDataSwap::requestsWithinWindowCommitOnce()
{
    auto* a = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    auto* b = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    mPlot->setDataSwapDebounceMs(400);
    QSignalSpy replots(mPlot, &QCustomPlot::afterReplot);

    QElapsedTimer clock;
    clock.start();
    a->clock = &clock;
    mPlot->requestDataSwap();
    QTest::qWait(240);
    mPlot->requestDataSwap();          // rides along, must NOT restart the window
    QCOMPARE(a->commits, 0);
    QCOMPARE(b->commits, 0);

    // Leading edge: the commit lands ~400 ms after the FIRST request. A restarting timer
    // would land at 640 ms or later. The commit time is taken inside the commit itself,
    // not when QTRY polls it, so only timer jitter sits between the two.
    QTRY_COMPARE_WITH_TIMEOUT(a->commits, 1, 2000);
    QVERIFY2(a->committedAt < 560, qPrintable(QString::number(a->committedAt)));
    QCOMPARE(b->commits, 1);
    QVERIFY(replots.count() >= 1);

    QTest::qWait(500);                  // no second firing from the second request
    QCOMPARE(a->commits, 1);
    QCOMPARE(b->commits, 1);
}

void TestDataSwap::requestAfterWindowCommitsAgain()
{
    auto* a = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    mPlot->setDataSwapDebounceMs(20);
    mPlot->requestDataSwap();
    QTRY_COMPARE_WITH_TIMEOUT(a->commits, 1, 2000);
    mPlot->requestDataSwap();
    QTRY_COMPARE_WITH_TIMEOUT(a->commits, 2, 2000);
}

void TestDataSwap::swapWaitsForPanToSettle()
{
    auto* a = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    a->stall = QPointF(3, 0);              // from now on replots translate
    mPlot->setDataSwapDebounceMs(100);
    mPlot->setDataSwapMaxWaitMs(5000);
    mPlot->requestDataSwap();

    // Keep "panning": a translating replot every 40 ms for 400 ms.
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < 400)
    {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QTest::qWait(40);
    }
    QCOMPARE(a->commits, 0);

    // Stop panning: the swap lands within about one window.
    a->stall = QPointF();
    QTRY_COMPARE_WITH_TIMEOUT(a->commits, 1, 2000);
}

void TestDataSwap::swapCapForcesCommitWhilePanning()
{
    auto* a = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    a->stall = QPointF(3, 0);
    mPlot->setDataSwapDebounceMs(100);
    mPlot->setDataSwapMaxWaitMs(300);
    mPlot->requestDataSwap();

    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < 700 && a->commits == 0)
    {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QTest::qWait(40);
    }
    QCOMPARE(a->commits, 1);
    QVERIFY2(clock.elapsed() >= 250, qPrintable(QString::number(clock.elapsed())));
}

void TestDataSwap::multiGraphKeepsTranslationWhileDataPending()
{
    // Large data so the L1 cache is built asynchronously.
    constexpr int n = 120'000;
    auto* mg = new QCPMultiGraph(mPlot->xAxis, mPlot->yAxis);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounceMs(200);
    mg->setData(ramp(n, 1000.0), sines(n, 2));
    QVERIFY(mg->hasPendingData());
    QVERIFY(mg->busy());
    QCOMPARE(mg->componentCount(), 2);

    // Displayed geometry untouched: a small pan still translates.
    mPlot->xAxis->setRange(50, n + 50);
    QVERIFY(!mg->stallPixelOffset().isNull());
    QVERIFY(mPlot->layer("main")->canSkipRepaintForTranslation());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasPendingData());
    QCOMPARE(mg->dataSource()->keyAt(0), 0.0);
}

void TestDataSwap::multiGraphCommitsAfterWindow()
{
    constexpr int n = 120'000;
    auto* mg = new QCPMultiGraph(mPlot->xAxis, mPlot->yAxis);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    mPlot->setDataSwapDebounceMs(30);
    QSignalSpy replots(mPlot, &QCustomPlot::afterReplot);
    mg->setData(ramp(n, 1000.0), sines(n, 2));
    QVERIFY(mg->hasPendingData());

    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QCOMPARE(mg->dataSource()->keyAt(0), 1000.0);
    QVERIFY(replots.count() >= 1);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->busy(), 5000);
    // The committed source draws from its own resampled cache: the next replot
    // must not fall back to the "pipeline active, no L1" early return.
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
}

void TestDataSwap::multiGraphFirstDataCommitsImmediately()
{
    auto* mg = new QCPMultiGraph(mPlot->xAxis, mPlot->yAxis);
    mg->setData(ramp(10), sines(10, 1));
    QVERIFY(!mg->hasPendingData());
    QVERIFY(mg->dataSource());
    QCOMPARE(mg->componentCount(), 1);
}

void TestDataSwap::multiGraphLatestPendingWins()
{
    constexpr int n = 120'000;
    auto* mg = new QCPMultiGraph(mPlot->xAxis, mPlot->yAxis);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    mPlot->setDataSwapDebounceMs(30);
    mg->setData(ramp(n, 1000.0), sines(n, 2));
    mg->setData(ramp(n, 2000.0), sines(n, 3));
    QCOMPARE(mg->componentCount(), 3);

    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QCOMPARE(mg->dataSource()->keyAt(0), 2000.0);
    QCOMPARE(mg->dataSource()->columnCount(), 3);
}

void TestDataSwap::multiGraphDataChangedWhilePendingKeepsDisplayedGeometry()
{
    // A dataChanged() while a replacement is staged refreshes the replacement: it must not
    // bring the displayed source back, nor touch the displayed caches — the on-screen
    // geometry (and GPU translation) must stay put throughout.
    constexpr int n = 120'000;
    auto* mg = new QCPMultiGraph(mPlot->xAxis, mPlot->yAxis);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());

    auto* displayedSource = mg->dataSource();

    mPlot->setDataSwapDebounceMs(200);
    mg->setData(ramp(n, 1000.0), sines(n, 2));
    QVERIFY(mg->hasPendingData());

    const auto stagedGeneration = mg->pipeline().currentGeneration();
    mg->dataChanged();
    QVERIFY(mg->hasPendingData());
    QVERIFY(mg->pipeline().currentGeneration() > stagedGeneration); // summary rebuilt from the edited rows

    // Displayed geometry untouched: a small pan still translates.
    mPlot->xAxis->setRange(50, n + 50);
    QVERIFY(!mg->stallPixelOffset().isNull());
    QVERIFY(mPlot->layer("main")->canSkipRepaintForTranslation());

    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QVERIFY(mg->dataSource() != displayedSource);
    QCOMPARE(mg->dataSource()->keyAt(0), 1000.0);

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
}

void TestDataSwap::multiGraphPendingWiderSourceDrawsSafely()
{
    // The displayed source (QCPRowMajorMultiDataSource, 2 columns) has no
    // clamping of its own — draw()/getValueRange()/selectTest() must clamp
    // to its columnCount() themselves once mComponents was resized for a
    // wider pending source, or this reads past the row-major buffer.
    auto* mg = new QCPMultiGraph(mPlot->xAxis, mPlot->yAxis);
    mg->setAdaptiveSampling(false); // force the getLinesAll() path in draw()

    constexpr int n = 500;
    std::vector<double> keys(n);
    std::vector<double> rowMajor(n * 2); // 2 tightly-packed columns
    for (int i = 0; i < n; ++i) {
        keys[i] = i;
        rowMajor[i * 2 + 0] = std::sin(i * 0.05);
        rowMajor[i * 2 + 1] = std::cos(i * 0.05);
    }
    mg->viewRowMajorData<double, double>(std::span<const double>(keys), rowMajor.data(), 2, 2);
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
    QCOMPARE(mg->dataSource()->columnCount(), 2);

    mPlot->setDataSwapDebounceMs(200);
    mg->setData(ramp(n, 50.0), sines(n, 3)); // stage a wider, 3-column replacement
    QVERIFY(mg->hasPendingData());
    QCOMPARE(mg->componentCount(), 3);
    QCOMPARE(mg->dataSource()->columnCount(), 2);

    // Pan and redraw, and exercise the other component-indexed accessors,
    // before the commit lands: none of these may read past the displayed
    // (narrower) source's columns.
    mPlot->xAxis->setRange(5, n + 5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    bool found = false;
    mg->getValueRange(found);

    QVariant details;
    mg->selectTest(mPlot->xAxis->axisRect()->rect().center(), false, &details);

    QVERIFY(mg->hasPendingData());
    QCOMPARE(mg->componentCount(), 3);
    QCOMPARE(mg->dataSource()->columnCount(), 2);

    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QCOMPARE(mg->dataSource()->columnCount(), 3);
}

void TestDataSwap::multiGraphSmallPendingIgnoresLateLargeJob()
{
    // A small (no-transform) pending source staged right after a large one
    // must not be clobbered when the large source's resample job finally
    // finishes: setSource() only bumps the pipeline generation when a
    // transform is set, so without the generation guard fix the late L1
    // result for the large source would pass onL1Ready's staleness check
    // and land in mPendingL1 for the small (already-committed) source.
    constexpr int n = 120'000;
    auto* mg = new QCPMultiGraph(mPlot->xAxis, mPlot->yAxis);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounceMs(300);
    mg->setData(ramp(n, 1000.0), sines(n, 2)); // large source A: kicks a resample job
    constexpr int nSmall = 500;
    mg->setData(ramp(nSmall, 2000.0), sines(nSmall, 2)); // small source B: no transform, ready at once

    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QCOMPARE(mg->dataSource()->size(), nSmall);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());

    QTest::qWait(500); // let A's job finish, in case it still races in
    QCOMPARE(mg->dataSource()->size(), nSmall);
}

void TestDataSwap::multiGraphLateLargeJobDoesNotContaminateCommittedSmallSource()
{
    // Deterministic version of the A-large/B-small race (relying on real
    // background-job timing vs. the debounce window is flaky: a small A can
    // easily finish resampling before the window elapses). Instead, force B's
    // commit synchronously — with zero event-loop turns since A was staged,
    // A's real async job cannot have delivered yet — then let A's job finish
    // for real and check what it does to the *already-committed* B: a late
    // finished() for A's superseded resample job must not repopulate the
    // small (non-resampled) B source's L1/L2 cache — otherwise the graph
    // would render A's stale data even though dataSource() correctly reports B.
    constexpr int n = 120'000;
    auto* mg = new QCPMultiGraph(mPlot->xAxis, mPlot->yAxis);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());

    mg->setData(ramp(n, 1000.0), sines(n, 2)); // large source A: stages + dispatches a resample job
    QVERIFY(mg->pipeline().isBusy());

    constexpr int nSmall = 500;
    mg->setData(ramp(nSmall, 2000.0), sines(nSmall, 2)); // small source B: no transform, ready at once
    QVERIFY(mg->hasPendingData());
    QVERIFY(mg->commitPendingData()); // force B's commit now, before A's job can have delivered
    QVERIFY(!mg->hasPendingData());
    QCOMPARE(mg->dataSource()->size(), nSmall);
    QVERIFY(!mg->mNeedsResampling);
    QVERIFY(!mg->mL1Cache);

    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000); // let A's job actually finish
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY2(!mg->mL1Cache,
             "A's late resample result leaked into B's cache after B had already committed");
    QCOMPARE(mg->dataSource()->size(), nSmall);
}

void TestDataSwap::noCommitNoReplot()
{
    auto* p = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    p->committer = false; // commitPendingData() returns false: nothing was committed
    mPlot->setDataSwapDebounceMs(20);
    QSignalSpy replots(mPlot, &QCustomPlot::afterReplot);

    mPlot->requestDataSwap();
    QTest::qWait(120);

    QCOMPARE(p->commits, 1); // commitPendingData() still runs...
    QCOMPARE(replots.count(), 0); // ...but reported nothing to commit, so no replot
}

void TestDataSwap::graph2KeepsTranslationWhileDataPending()
{
    constexpr int n = 120'000;
    auto* g = new QCPGraph2(mPlot->xAxis, mPlot->yAxis);
    g->setData(ramp(n), sines(n, 1)[0]);
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!g->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->hasRenderedRange());

    mPlot->setDataSwapDebounceMs(200);
    g->setData(ramp(n, 1000.0), sines(n, 1)[0]);
    QVERIFY(g->hasPendingData());
    QVERIFY(g->busy());

    mPlot->xAxis->setRange(50, n + 50);
    QVERIFY(!g->stallPixelOffset().isNull());
    QVERIFY(mPlot->layer("main")->canSkipRepaintForTranslation());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->hasPendingData());
}

void TestDataSwap::graph2CommitsAfterWindow()
{
    constexpr int n = 120'000;
    auto* g = new QCPGraph2(mPlot->xAxis, mPlot->yAxis);
    g->setData(ramp(n), sines(n, 1)[0]);
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!g->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    mPlot->setDataSwapDebounceMs(30);
    g->setData(ramp(n, 1000.0), sines(n, 1)[0]);
    QVERIFY(g->hasPendingData());
    QTRY_VERIFY_WITH_TIMEOUT(!g->hasPendingData(), 5000);
    QCOMPARE(g->dataSource()->keyAt(0), 1000.0);
    QTRY_VERIFY_WITH_TIMEOUT(!g->busy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->hasRenderedRange());
}

void TestDataSwap::graph2DataChangedWhilePendingKeepsDisplayedGeometry()
{
    // A dataChanged() while a replacement is staged refreshes the replacement: it must not
    // bring the displayed source back, nor touch the displayed caches — the on-screen
    // geometry (and GPU translation) must stay put throughout.
    constexpr int n = 120'000;
    auto* g = new QCPGraph2(mPlot->xAxis, mPlot->yAxis);
    g->setData(ramp(n), sines(n, 1)[0]);
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!g->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->hasRenderedRange());

    auto* displayedSource = g->dataSource();

    mPlot->setDataSwapDebounceMs(200);
    g->setData(ramp(n, 1000.0), sines(n, 1)[0]);
    QVERIFY(g->hasPendingData());

    const auto stagedGeneration = g->pipeline().currentGeneration();
    g->dataChanged();
    QVERIFY(g->hasPendingData());
    QVERIFY(g->pipeline().currentGeneration() > stagedGeneration); // summary rebuilt from the edited rows

    // Displayed geometry untouched: a small pan still translates.
    mPlot->xAxis->setRange(50, n + 50);
    QVERIFY(!g->stallPixelOffset().isNull());
    QVERIFY(mPlot->layer("main")->canSkipRepaintForTranslation());

    QTRY_VERIFY_WITH_TIMEOUT(!g->hasPendingData(), 5000);
    QVERIFY(g->dataSource() != displayedSource);
    QCOMPARE(g->dataSource()->keyAt(0), 1000.0);

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->hasRenderedRange());
}

void TestDataSwap::graph2LateLargeJobDoesNotContaminateCommittedSmallSource()
{
    // Deterministic version of the A-large/B-small race — see
    // multiGraphLateLargeJobDoesNotContaminateCommittedSmallSource for why
    // this forces the commit synchronously instead of racing real timing.
    constexpr int n = 120'000;
    auto* g = new QCPGraph2(mPlot->xAxis, mPlot->yAxis);
    g->setData(ramp(n), sines(n, 1)[0]);
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!g->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->hasRenderedRange());

    g->setData(ramp(n, 1000.0), sines(n, 1)[0]); // large source A: stages + dispatches a resample job
    QVERIFY(g->pipeline().isBusy());

    constexpr int nSmall = 500;
    g->setData(ramp(nSmall, 2000.0), sines(nSmall, 1)[0]); // small source B: no transform, ready at once
    QVERIFY(g->hasPendingData());
    QVERIFY(g->commitPendingData()); // force B's commit now, before A's job can have delivered
    QVERIFY(!g->hasPendingData());
    QCOMPARE(g->dataSource()->size(), nSmall);
    QVERIFY(!g->mL1Cache);

    QTRY_VERIFY_WITH_TIMEOUT(!g->pipeline().isBusy(), 5000); // let A's job actually finish
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY2(!g->mL1Cache,
             "A's late resample result leaked into B's cache after B had already committed");
    QCOMPARE(g->dataSource()->size(), nSmall);
}

// A commit's busyChanged slot may remove its plottable from the plot's list mid-walk.
void TestDataSwap::commitRemovingAPlottableStillCommitsTheOthers()
{
    struct SelfRemoving : PendingStub
    {
        using PendingStub::PendingStub;
        bool commitPendingData() override
        {
            parentPlot()->removePlottable(this);
            return true;
        }
    };
    // Not first: Qt erases the front of a list by moving its start, which hides the bug.
    auto* b = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    new SelfRemoving(mPlot->xAxis, mPlot->yAxis);
    auto* c = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    auto* d = new PendingStub(mPlot->xAxis, mPlot->yAxis);
    mPlot->setDataSwapDebounceMs(0);
    mPlot->requestDataSwap();
    QTRY_COMPARE_WITH_TIMEOUT(b->commits, 1, 2000);
    QCOMPARE(c->commits, 1);
    QCOMPARE(d->commits, 1);
    QCOMPARE(mPlot->plottableCount(), 3);
}

namespace {
void view(QCPGraph2* g, const std::vector<double>& x, const std::vector<double>& y)
{
    g->viewData<double, double>(std::span<const double>{x}, std::span<const double>{y});
}
void view(QCPMultiGraph* g, const std::vector<double>& x, const std::vector<double>& y)
{
    g->viewData<double, double>(std::span<const double>{x}, {std::span<const double>{y}});
}

template <typename Graph>
int pointsShownAfterStreaming(QCustomPlot* plot)
{
    constexpr int n = 40;
    std::vector<double> x, y;
    x.reserve(n); // the graph views these buffers: they must not move
    y.reserve(n);
    auto* g = new Graph(plot->xAxis, plot->yAxis);
    plot->setDataSwapDebounceMs(20);
    for (int i = 0; i < n; ++i)
    {
        x.push_back(i);
        y.push_back(std::sin(i * 0.1));
        view(g, x, y);
        g->dataChanged();
        plot->replot(QCustomPlot::rpImmediateRefresh);
    }
    const bool committed = QTest::qWaitFor([g] { return !g->hasPendingData(); }, 5000);
    const int shown = committed ? g->dataSource()->size() : -1;
    plot->removePlottable(g); // before the viewed buffers go
    return shown;
}
} // namespace

void TestDataSwap::graph2StreamingWithDataChangedShowsEveryPoint()
{
    QCOMPARE(pointsShownAfterStreaming<QCPGraph2>(mPlot), 40);
}

void TestDataSwap::multiGraphStreamingWithDataChangedShowsEveryPoint()
{
    QCOMPARE(pointsShownAfterStreaming<QCPMultiGraph>(mPlot), 40);
}
