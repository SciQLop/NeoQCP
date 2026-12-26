#include "test-pipeline.h"
#include "../expect-debug.h"
#include "../misuse-recorder.h"
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QThread>
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed
#include <cmath>
#include <condition_variable>
#include <latch>
#include <mutex>
#include <datasource/async-pipeline.h>
#include <datasource/graph-resampler.h>
#include <datasource/growable-datasource.h>
#include <datasource/histogram-binner.h>
#include <datasource/pipeline-scheduler.h>
#include <datasource/resampled-datasource.h>
#include <datasource/soa-datasource-2d.h>
#include <datasource/soa-datasource.h>
#include <datasource/soa-datasource.h>
#include <future>
#include <limits>
#include <numeric>
#include <optional>
#include <set>
#include <stdexcept>
#include <painting/draw-commands.h>
#include <plottables/plottable-colormap.h>
#include <plottables/plottable-histogram.h>
#include <plottables/plottable-histogram2d.h>
#include <plottables/plottable-graph.h>
#include <plottables/graph-fill.h>
#include <plottables/plottable-waterfall.h>
#include <qcustomplot.h>
#include <thread>

namespace {
using GenericPipeline = QCPAsyncPipeline<QCPDataSource, QCPDataSource>;

std::vector<std::vector<double>> oneColumn(std::vector<double> values)
{
    return std::vector<std::vector<double>> { std::move(values) };
}

std::shared_ptr<QCPSoADataSource<std::vector<double>, std::vector<double>>>
oneColumnSource(std::vector<double> keys, std::vector<double> values)
{
    return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), oneColumn(std::move(values)));
}

const qcp::PolylineDataCmd* recordedLine(const QCPDrawList& recorded)
{
    for (const auto& command : recorded.commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            return line;
    return nullptr;
}

// Synthetic multi-column source that computes data on-the-fly without allocating N arrays.
class SyntheticLargeMultiSource : public QCPDataSource
{
public:
    explicit SyntheticLargeMultiSource(int n, int cols) : mN(n), mCols(cols) {}
    qsizetype size() const override { return mN; }
    bool empty() const override { return mN == 0; }
    int columnCount() const override { return mCols; }
    double keyAt(qsizetype i) const override { return static_cast<double>(i); }
    double valueAt(int col, qsizetype i) const override { return std::sin(i * 0.0001 + col); }
    QCPRange keyRange(bool& found, QCP::SignDomain) const override
    {
        found = mN > 0;
        return QCPRange(0, mN - 1);
    }
    QCPRange valueRange(int, bool& found, QCP::SignDomain, const QCPRange&) const override
    {
        found = mN > 0;
        return QCPRange(-1, 1);
    }
    // Clamp before the cast: a key window widened to a symlog span is far outside int.
    qsizetype findBegin(double sortKey, bool) const override
    {
        return static_cast<qsizetype>(std::clamp(sortKey, 0.0, static_cast<double>(mN)));
    }
    qsizetype findEnd(double sortKey, bool) const override
    {
        return static_cast<qsizetype>(
            std::clamp(std::ceil(sortKey) + 1.0, 0.0, static_cast<double>(mN)));
    }
private:
    qsizetype mN;
    int mCols;
};

// Keys spanning [-span, span] with value = key: a symlog key axis has a real linear band to thin,
// and a bin's value spread says how far from it its rows were.
class SymmetricLargeMultiSource : public QCPDataSource
{
public:
    SymmetricLargeMultiSource(int n, double span) : mN(n), mSpan(span) {}
    qsizetype size() const override { return mN; }
    bool empty() const override { return mN == 0; }
    int columnCount() const override { return 1; }
    double keyAt(qsizetype i) const override { return keyOf(i); }
    double valueAt(int, qsizetype i) const override { return keyOf(i); }
    QCPRange keyRange(bool& found, QCP::SignDomain) const override
    {
        found = mN > 0;
        return QCPRange(-mSpan, mSpan);
    }
    QCPRange valueRange(int, bool& found, QCP::SignDomain, const QCPRange&) const override
    {
        found = mN > 0;
        return QCPRange(-mSpan, mSpan);
    }
    // Clamp before the cast: a key window widened to a symlog span is far outside int.
    qsizetype findBegin(double sortKey, bool) const override
    {
        return static_cast<qsizetype>(
            std::clamp(std::ceil(tOf(sortKey)), 0.0, static_cast<double>(mN)));
    }
    qsizetype findEnd(double sortKey, bool) const override
    {
        return static_cast<qsizetype>(
            std::clamp(std::floor(tOf(sortKey)) + 1.0, 0.0, static_cast<double>(mN)));
    }

private:
    double keyOf(qsizetype i) const
    {
        return mN > 1 ? -mSpan + 2.0 * mSpan * static_cast<double>(i) / (mN - 1) : 0.0;
    }
    double tOf(double key) const { return mN > 1 ? (key + mSpan) / (2.0 * mSpan) * (mN - 1) : 0.0; }

    qsizetype mN;
    double mSpan;
};

// What a view of \a src is drawn from: four bins per pixel, one (min, max) pair of rows each.
std::shared_ptr<QCPResampledDataSource> viewOf(const QCPDataSource& src,
                                                    const QCPRange& range, int pixels)
{
    ViewportParams vp;
    vp.keyRange = range;
    vp.plotWidthPx = pixels;
    std::any cache;
    qcp::algo::buildL1Cache(src, vp, cache);
    return qcp::algo::resampleL2Multi(std::any_cast<const qcp::algo::RowSummary&>(cache), vp, src);
}

using Pairs = std::vector<std::pair<double, double>>;

// Whether the pair of a bin comes from rows that belong there, when value == key: then the spread of
// the pair is that of its rows. Rows read one by one are in the bin. A slot that goes there whole has
// its middle in it and is at most a pixel wide, so half of the first and of the last slot stick out.
bool comesFromItsOwnRows(double min, double max, const QCPScale& scale, double binWidth,
                         const qcp::algo::RowSummary& summary)
{
    const double rowStep = (summary.lastKeys.back() - summary.firstKeys.front())
        / double(summary.rowCount - 1);
    const double slotKeys = rowStep * double(summary.slotSize);
    const auto shownWidth = [&](double from, double to)
    {
        return std::min(scale.toScale(to) - scale.toScale(from),
                        qcp::algo::kLevel2PixelMultiplier * binWidth);
    };
    const auto [low, high] = std::minmax(min, max);
    return scale.toScale(high) - scale.toScale(low)
        <= 1.001 * binWidth
            + 0.5 * (shownWidth(low, low + slotKeys) + shownWidth(high - slotKeys, high));
}

// The lowest and highest value of each bin of \a view, whatever their order in the line.
Pairs extremesOf(const QCPDataSource& view, int column)
{
    Pairs pairs;
    for (qsizetype i = 0; i + 1 < view.size(); i += 2)
        pairs.push_back(std::minmax({ view.valueAt(column, i), view.valueAt(column, i + 1) }));
    return pairs;
}

// Ten rows, at 0 to 9. In a view of two pixels on [0, 9] the eight bins are 1.125 wide: rows 0 and 1
// share the first one, rows 8 and 9 the last one, and each other row has its own.
const std::vector<double> kTenKeys = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
const QCPRange kTenKeysRange(0, 9);
} // namespace

void TestPipeline::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
}

namespace {
// Show the plot, wait for window exposure to drive QRhiWidget::initialize(),
// and report whether a usable QRhi instance was acquired. Tests that exercise
// GPU-backed plottables (MultiGraph/ColorMap — whose draw() and
// pipeline are gated on a live RHI context) call this and QSKIP on failure
// in headless / unsupported-platform environments.
bool showAndHasRhi(QCustomPlot* plot)
{
    plot->show();
    if (!QTest::qWaitForWindowExposed(plot))
        return false;
    QCoreApplication::processEvents();
    return plot->rhi() != nullptr;
}
} // namespace

void TestPipeline::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestPipeline::schedulerSubmitHeavy()
{
    QCPPipelineScheduler scheduler;
    std::atomic<int> counter{0};
    QEventLoop loop;

    scheduler.submit(QCPPipelineScheduler::Priority::Heavy, [&counter]{ ++counter; });

    QTimer::singleShot(100, &loop, &QEventLoop::quit);
    loop.exec();

    QCOMPARE(counter.load(), 1);
}

void TestPipeline::schedulerSubmitFast()
{
    QCPPipelineScheduler scheduler;
    std::atomic<int> counter{0};
    QEventLoop loop;

    scheduler.submit(QCPPipelineScheduler::Priority::Fast, [&counter]{ ++counter; });

    QTimer::singleShot(100, &loop, &QEventLoop::quit);
    loop.exec();

    QCOMPARE(counter.load(), 1);
}

void TestPipeline::schedulerFastPriority()
{
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    QCPPipelineScheduler scheduler(&pool); // 1 thread
    std::atomic<bool> gate{false};
    std::vector<int> order;
    QMutex orderMutex;
    QEventLoop loop;

    std::atomic<bool> blockerStarted{false};
    scheduler.submit(QCPPipelineScheduler::Priority::Heavy, [&gate, &blockerStarted]{
        blockerStarted.store(true);
        while (!gate.load()) QThread::msleep(5);
    });
    while (!blockerStarted.load()) QThread::msleep(1);

    scheduler.submit(QCPPipelineScheduler::Priority::Heavy, [&order, &orderMutex]{
        QMutexLocker lock(&orderMutex);
        order.push_back(1); // heavy
    });
    scheduler.submit(QCPPipelineScheduler::Priority::Fast, [&order, &orderMutex]{
        QMutexLocker lock(&orderMutex);
        order.push_back(2); // fast
    });

    gate.store(true);

    QTimer::singleShot(200, &loop, &QEventLoop::quit);
    loop.exec();

    const QMutexLocker lock(&orderMutex);
    QVERIFY(order.size() == 2);
    QCOMPARE(order[0], 2); // fast ran first
    QCOMPARE(order[1], 1);
}

void TestPipeline::schedulerOnSharedPoolWaitsForItsOwnJob()
{
    QThreadPool pool;
    std::atomic<bool> started{false}, finished{false};
    auto* scheduler = new QCPPipelineScheduler(&pool);
    scheduler->submit(QCPPipelineScheduler::Priority::Heavy, [&]{
        started.store(true);
        QThread::msleep(100);
        finished.store(true);
    });
    while (!started.load()) QThread::msleep(1);
    delete scheduler;
    QVERIFY(finished.load());
}

void TestPipeline::schedulerOnSharedPoolDoesNotWaitForOthers()
{
    // In the browser all plots share one pool: removing a plot must not wait for the others' jobs.
    QThreadPool pool;
    std::atomic<bool> gate{false}, started{false};
    QCPPipelineScheduler busy(&pool);
    busy.submit(QCPPipelineScheduler::Priority::Heavy, [&]{
        started.store(true);
        while (!gate.load()) QThread::msleep(5);
    });
    while (!started.load()) QThread::msleep(1);
    auto destroyed = std::async(std::launch::async, [&]{
        QCPPipelineScheduler idle(&pool);
        idle.submit(QCPPipelineScheduler::Priority::Fast, []{});
    });
    const bool returned = destroyed.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
    gate.store(true);
    QVERIFY(returned);
}

void TestPipeline::everyPlotSharesOnePool()
{
    const int previous = QCustomPlot::maxPipelineThreads();
    const auto restore = qScopeGuard([previous] { QCustomPlot::setMaxPipelineThreads(previous); });
    QCustomPlot::setMaxPipelineThreads(2);

    QCustomPlot plotA;
    QCustomPlot plotB;
    std::latch bothInside(2);
    std::latch release(1);
    std::atomic<int> observedA{-1};
    std::atomic<int> observedB{-1};
    std::atomic<int> finished{0};
    const auto job = [&](std::atomic<int>& observed) {
        bothInside.arrive_and_wait();
        observed.store(QCPPipelineScheduler::sharedPool()->activeThreadCount());
        release.wait();
        finished.fetch_add(1);
    };

    plotA.pipelineScheduler()->submit(QCPPipelineScheduler::Priority::Heavy, [&] { job(observedA); });
    plotB.pipelineScheduler()->submit(QCPPipelineScheduler::Priority::Heavy, [&] { job(observedB); });

    QTRY_COMPARE_WITH_TIMEOUT(observedA.load(), 2, 2000);
    QTRY_COMPARE_WITH_TIMEOUT(observedB.load(), 2, 2000);
    QCOMPARE(QCPPipelineScheduler::sharedPool()->activeThreadCount(), 2);
    release.count_down();
    QTRY_COMPARE_WITH_TIMEOUT(finished.load(), 2, 2000);
}

void TestPipeline::idleThreadsExpire()
{
    QCOMPARE(QCPPipelineScheduler::sharedPool()->expiryTimeout(), 30000);
    QCOMPARE(qcp::algo::innerPool().expiryTimeout(), 30000);
}

void TestPipeline::maxThreadsIsProcessWide()
{
    const int defaultThreads = std::max(1, QThread::idealThreadCount() / 2);
    const auto restore = qScopeGuard([defaultThreads] {
        QCustomPlot::setMaxPipelineThreads(defaultThreads);
    });
    QCustomPlot::setMaxPipelineThreads(2);
    QCOMPARE(QCPPipelineScheduler::sharedPool()->maxThreadCount(), 2);
    QCOMPARE(QCustomPlot::maxPipelineThreads(), 2);
    QCustomPlot::setMaxPipelineThreads(defaultThreads);
    QCOMPARE(QCustomPlot::maxPipelineThreads(), defaultThreads);
}

void TestPipeline::maxThreadsBelowOneIsRefused()
{
    test_misuse::Scoped misuse;
    const int before = QCustomPlot::maxPipelineThreads();
    QCustomPlot::setMaxPipelineThreads(0);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(QCPPipelineScheduler::sharedPool()->maxThreadCount(), before);
    QCOMPARE(QCustomPlot::maxPipelineThreads(), before);
}

void TestPipeline::removingAPlotWaitsOnlyForItsJobs()
{
    auto plotA = std::make_unique<QCustomPlot>();
    auto plotB = std::make_unique<QCustomPlot>();
    std::atomic<bool> gate{false}, started{false}, finished{false};
    plotA->pipelineScheduler()->submit(QCPPipelineScheduler::Priority::Heavy, [&] {
        started.store(true);
        while (!gate.load()) QThread::msleep(5);
        finished.store(true);
    });
    while (!started.load()) QThread::msleep(1);

    std::mutex waitMutex;
    std::condition_variable waitCv;
    bool deleted = false;
    std::thread releaseOnTimeout([&] {
        std::unique_lock lock(waitMutex);
        if (!waitCv.wait_for(lock, std::chrono::seconds(2), [&] { return deleted; }))
            gate.store(true);
    });
    QElapsedTimer timer;
    timer.start();
    plotB.reset();
    const bool returnedAtOnce = timer.elapsed() < 1000;
    {
        std::lock_guard lock(waitMutex);
        deleted = true;
    }
    waitCv.notify_all();
    releaseOnTimeout.join();
    gate.store(true);
    QTRY_VERIFY_WITH_TIMEOUT(finished.load(), 2000);
    plotA.reset();
    QVERIFY(returnedAtOnce);
}

void TestPipeline::pipelinePassthrough()
{
    QCPPipelineScheduler scheduler;
    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1, 2, 3}, std::vector<double>{4, 5, 6});

    GenericPipeline pipeline(&scheduler);
    pipeline.setSource(source);

    QVERIFY(!pipeline.hasTransform());
    QCOMPARE(pipeline.result(), source.get());
}

void TestPipeline::pipelineTransformRuns()
{
    QCPPipelineScheduler scheduler;
    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1, 2, 3}, std::vector<double>{4, 5, 6});

    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    pipeline.setTransform(TransformKind::ViewportIndependent,
        [](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1, 2, 3}, std::vector<double>{10, 20, 30});
        });

    pipeline.setSource(source);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1000);

    QVERIFY(pipeline.result() != nullptr);
    QCOMPARE(pipeline.result()->valueAt(0, 0), 10.0);
}

void TestPipeline::theFirstJobReportsBusyThenIdleWhenItLands()
{
    QCPPipelineScheduler scheduler;
    GenericPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportIndependent,
        [](const QCPDataSource& src, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1, 2, 3}, std::vector<double>{4, 5, 6});
        });
    QList<bool> states;
    connect(&pipeline, &GenericPipeline::busyChanged, this, [&](bool busy) { states << busy; });

    pipeline.setSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1, 2, 3}, std::vector<double>{4, 5, 6}));

    QCOMPARE(states, (QList<bool>{true}));
    QTRY_COMPARE_WITH_TIMEOUT(states, (QList<bool>{true, false}), 1000);
}

// busyChanged is emitted with the pipeline's mutex released: a slot may wait for another
// thread that uses the pipeline.
void TestPipeline::aBusySlotMayWaitForAnotherThreadUsingThePipeline()
{
    QCPPipelineScheduler scheduler;
    GenericPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportIndependent,
        [](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{1});
        });
    std::promise<void> reached;
    auto reachedFuture = reached.get_future();
    std::thread other;
    bool otherThreadGotThrough = false;
    connect(&pipeline, &GenericPipeline::busyChanged, this, [&](bool busy) {
        if (!busy || other.joinable())
            return;
        other = std::thread([&] {
            QCOMPARE(pipeline.lastViewport(), ViewportParams());
            reached.set_value();
        });
        otherThreadGotThrough = reachedFuture.wait_for(std::chrono::seconds(1))
                                == std::future_status::ready;
    });

    pipeline.setSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1}));
    if (other.joinable())
        other.join();
    QVERIFY(otherThreadGotThrough);
}

namespace {
// The pipeline's mutex is the subject of the race test, so the test takes it directly.
struct LockablePipeline : GenericPipeline
{
    using QCPAsyncPipelineBase::mMutex;
    using GenericPipeline::GenericPipeline;
};
}

// Another thread's onDataChanged() while the previous result lands. When the generation was
// bumped before taking the mutex, the landing's idle catch-up counted it as shown before its job
// started, and its result was then dropped as stale. The test parks the other thread on the
// mutex, so the landing races it for the lock.
void TestPipeline::aDataChangeBumpedJustBeforeAResultLandsIsStillShown()
{
    // The other thread wins the lock some of the time: several rounds make the race show.
    for (int round = 0; round < 10; ++round)
    {
        QCPPipelineScheduler scheduler;
        LockablePipeline pipeline(&scheduler);
        pipeline.setTransform(TransformKind::ViewportIndependent,
            [](const QCPDataSource&, const ViewportParams&, std::any&)
                -> std::shared_ptr<QCPDataSource> {
                return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                    std::vector<double>{1}, std::vector<double>{1});
            });
        std::thread other;
        bool otherStarted = false;
        uint64_t lastShown = 0;
        connect(&pipeline, &GenericPipeline::finished, this, [&](uint64_t generation) {
            lastShown = generation;
            if (std::exchange(otherStarted, true))
                return;
            pipeline.mMutex.lock();
            const uint64_t before = pipeline.currentGeneration();
            other = std::thread([&] { pipeline.onDataChanged(); });
                    // With the fix the bump waits for this lock, so the spin always runs out: the
                    // wait is what lets the unfixed bump-before-lock happen while the other thread
                    // is parked.
            QDeadlineTimer deadline(50);
            while (pipeline.currentGeneration() == before && !deadline.hasExpired())
                QThread::yieldCurrentThread();
            pipeline.mMutex.unlock();
        });

        pipeline.setSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
            std::vector<double>{1}, std::vector<double>{1}));
        QTRY_VERIFY_WITH_TIMEOUT(otherStarted, 1000);
        other.join();
        QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 1000);
        QTest::qWait(20);
        QCOMPARE(lastShown, pipeline.currentGeneration());
    }
}

// Nothing newer is on its way when the latest result lands: a finished() slot sees an idle
// pipeline.
void TestPipeline::theLatestResultIsNotBusyWhenItLands()
{
    QCPPipelineScheduler scheduler;
    GenericPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportIndependent,
        [](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{1});
        });
    std::optional<bool> busyWhenItLanded;
    connect(&pipeline, &GenericPipeline::finished, this,
            [&](uint64_t) { busyWhenItLanded = pipeline.isBusy(); });

    pipeline.setSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1}));

    QTRY_VERIFY_WITH_TIMEOUT(busyWhenItLanded.has_value(), 1000);
    QCOMPARE(*busyWhenItLanded, false);
}

void TestPipeline::pipelineCoalescing()
{
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    QCPPipelineScheduler scheduler(&pool);
    std::atomic<int> runCount{0};

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1});

    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    pipeline.setTransform(TransformKind::ViewportIndependent,
        [&runCount](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            ++runCount;
            QThread::msleep(50);
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{1});
        });

    for (int i = 0; i < 5; ++i)
        pipeline.setSource(source);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);
    QThread::msleep(200);

    QVERIFY2(runCount.load() <= 3,
        qPrintable(QString("Expected <= 3 runs, got %1").arg(runCount.load())));
}

void TestPipeline::pipelineViewportIndependentSkipsViewport()
{
    QCPPipelineScheduler scheduler;
    std::atomic<int> runCount{0};

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1});

    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    pipeline.setTransform(TransformKind::ViewportIndependent,
        [&runCount](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            ++runCount;
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{1});
        });

    pipeline.setSource(source);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1000);

    int countAfterData = runCount.load();
    pipeline.onViewportChanged(ViewportParams{});
    QThread::msleep(100);

    QCOMPARE(runCount.load(), countAfterData);
}

void TestPipeline::pipelineViewportDependentRuns()
{
    QCPPipelineScheduler scheduler;
    std::atomic<int> runCount{0};

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1});

    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    pipeline.setTransform(TransformKind::ViewportDependent,
        [&runCount](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            ++runCount;
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{1});
        });

    pipeline.setSource(source);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1000);

    pipeline.onViewportChanged(ViewportParams{{0, 10}, {0, 10}, 400, 300});
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 1000);

    QVERIFY(runCount.load() >= 2);
}

void TestPipeline::pipelineCachePreservedOnViewport()
{
    QCPPipelineScheduler scheduler;

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1});

    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    pipeline.setTransform(TransformKind::ViewportDependent,
        [](const QCPDataSource&, const ViewportParams&, std::any& cache)
            -> std::shared_ptr<QCPDataSource> {
            int* counter = std::any_cast<int>(&cache);
            if (!counter)
                cache = 1;
            else
            {
                *counter += 1;
                cache = *counter;
            }
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{static_cast<double>(std::any_cast<int>(cache))});
        });

    pipeline.setSource(source);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1000);

    pipeline.onViewportChanged(ViewportParams{});
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 1000);

    QCOMPARE(pipeline.result()->valueAt(0, 0), 2.0);
}

void TestPipeline::pipelineCacheClearedOnDataChange()
{
    QCPPipelineScheduler scheduler;

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1});

    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    pipeline.setTransform(TransformKind::ViewportDependent,
        [](const QCPDataSource&, const ViewportParams&, std::any& cache)
            -> std::shared_ptr<QCPDataSource> {
            int val = cache.has_value() ? std::any_cast<int>(cache) + 1 : 1;
            cache = val;
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{static_cast<double>(val)});
        });

    pipeline.setSource(source);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1000);
    QCOMPARE(pipeline.result()->valueAt(0, 0), 1.0);

    pipeline.setSource(source);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 1000);
    QCOMPARE(pipeline.result()->valueAt(0, 0), 1.0);
}

void TestPipeline::pipelineInterimResult()
{
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    QCPPipelineScheduler scheduler(&pool);

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1});

    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    std::atomic<bool> gate{false};

    pipeline.setTransform(TransformKind::ViewportIndependent,
        [&gate](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            while (!gate.load()) QThread::msleep(5);
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{42});
        });

    pipeline.setSource(source);
    QThread::msleep(20);

    pipeline.setSource(source);

    gate.store(true);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);
    QCOMPARE(pipeline.result()->valueAt(0, 0), 42.0);
}

void TestPipeline::pipelineDestructionWhileRunning()
{
    QCPPipelineScheduler scheduler;
    std::atomic<bool> gate{false};
    std::atomic<bool> started{false};

    {
        auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
            std::vector<double>{1}, std::vector<double>{1});

        auto pipeline = std::make_unique<GenericPipeline>(&scheduler);
        pipeline->setTransform(TransformKind::ViewportIndependent,
            [&gate, &started](const QCPDataSource&, const ViewportParams&, std::any&)
                -> std::shared_ptr<QCPDataSource> {
                started.store(true);
                while (!gate.load()) QThread::msleep(5);
                return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                    std::vector<double>{1}, std::vector<double>{1});
            });

        pipeline->setSource(source);
        while (!started.load()) QThread::msleep(5);

        pipeline.reset();
    }

    gate.store(true);
    QThread::msleep(100);
}

namespace {
//! Tells the thread it is destroyed on.
class WatchedSource final : public SyntheticLargeMultiSource
{
public:
    explicit WatchedSource(std::shared_ptr<std::atomic<QThread*>> destroyedOn)
            : SyntheticLargeMultiSource(10, 1), mDestroyedOn(std::move(destroyedOn))
    {
    }
    ~WatchedSource() override { *mDestroyedOn = QThread::currentThread(); }

private:
    std::shared_ptr<std::atomic<QThread*>> mDestroyedOn;
};
} // namespace

// Freeing the rows of a big source takes milliseconds: not on the GUI thread.
void TestPipeline::whatAJobReadIsFreedOnItsWorker()
{
    QCPPipelineScheduler scheduler;
    QCPGraphPipeline pipeline(&scheduler);
    const auto started = std::make_shared<QSemaphore>();
    const auto gate = std::make_shared<QSemaphore>();
    pipeline.setTransform(TransformKind::ViewportIndependent,
                          [started, gate](const QCPDataSource&, const ViewportParams&,
                                          std::any&) -> std::shared_ptr<QCPDataSource>
                          {
                              started->release();
                              gate->acquire();
                              return nullptr;
                          });
    const auto destroyedOn = std::make_shared<std::atomic<QThread*>>(nullptr);
    std::vector<QThread*> seen;
    connect(&pipeline, &QCPGraphPipeline::finished, this,
            [&] { seen.push_back(destroyedOn->load()); });

    pipeline.setSource(std::make_shared<WatchedSource>(destroyedOn));
    started->acquire();
    pipeline.setSource(std::make_shared<SyntheticLargeMultiSource>(10, 1)); // the job is the last owner
    gate->release(2);
    QTRY_COMPARE_WITH_TIMEOUT(seen.size(), std::size_t(2), 10'000);
    QVERIFY2(seen.front(), "the source outlives its job");
    QVERIFY(seen.front() != QThread::currentThread());
}

// An edit in the middle copies all the rows as long as a snapshot sees them.
void TestPipeline::noSnapshotIsLeftWhenAJobLands()
{
    constexpr int rows = 1000;
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    const auto source = std::make_shared<QCPGrowableDataSource>(keys, oneColumn(keys), true);
    QCPPipelineScheduler scheduler;
    QCPGraphPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportIndependent,
                          [](const QCPDataSource&, const ViewportParams&, std::any&)
                              -> std::shared_ptr<QCPDataSource> { return nullptr; });
    std::vector<bool> editedInPlace;
    connect(&pipeline, &QCPGraphPipeline::finished, this,
            [&]
            {
                const double* before = source->rawKeyData();
                const bool removed = source->removeBetween(500, 510);
                editedInPlace.push_back(removed && source->rawKeyData() == before);
            });
    pipeline.setSource(source);
    QTRY_COMPARE_WITH_TIMEOUT(editedInPlace, std::vector<bool> { true }, 10'000);
}

void TestPipeline::multiGraphPipelinePassthrough()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(std::vector<double>{1, 2, 3}, std::vector<double>{4, 5, 6});

    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(graph->dataSource()->size(), 3);
}

// A scale change on a graph with no bins to rebuild only dirties its pixels. It used to replot
// at once, so one setScale() on a shared axis replotted once per graph on it, all inside the call.
// A key billions of bins past the range still lands in the last bin: the slot is clamped as a double,
// never cast to an integer first.
void TestPipeline::keyBinningKeepsAFarKeyInItsEndBin()
{
    const qcp::algo::KeyBinning binning(QCPRange(0.0, 1.0), 100, QCPScale());
    QCOMPARE(binning.index(-1e30), 0);
    QCOMPARE(binning.index(1e30), 99);
    const qcp::algo::KeyBinning scaled(QCPRange(-1.0, 1.0), 100, QCPScale::symlog(2));
    QCOMPARE(scaled.index(1e30), 99);
    QCOMPARE(scaled.index(-1e30), 0);
}

void TestPipeline::aScaleChangeOnASmallGraphDoesNotReplotPerGraph()
{
    for (int i = 0; i < 20; ++i)
        mPlot->addGraph()->setData(QVector<double> { 1.0, 2.0, 3.0 },
                                   QVector<double> { 1.0, 2.0, 3.0 });
    QSignalSpy replotted(mPlot, &QCustomPlot::afterReplot);
    mPlot->xAxis->setScale(QCPScale::log());
    QCOMPARE(replotted.count(), 0); // not one per graph, nor any at all inside the call
    QTest::qWait(50);
    QVERIFY2(replotted.count() <= 1, qPrintable(QString::number(replotted.count())));
}

void TestPipeline::colormapPipelineDefault()
{
    if (!showAndHasRhi(mPlot)) QSKIP("No QRhi available — pipeline needs viewport from draw()");

    auto* cm = mPlot->add<QCPColorMap>().get();

    std::vector<double> x = {0, 1, 2};
    std::vector<double> y = {0, 1};
    std::vector<double> z = {1, 2, 3, 4, 5, 6};
    cm->setData(std::move(x), std::move(y), std::move(z));

    QVERIFY(cm->pipeline().hasTransform());

    QSignalSpy spy(&cm->pipeline(), &QCPColormapPipeline::finished);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);

    QVERIFY(cm->pipeline().result() != nullptr);
}

void TestPipeline::colormapPipelineResample()
{
    if (!showAndHasRhi(mPlot)) QSKIP("No QRhi available — pipeline needs viewport from draw()");

    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 1);

    std::vector<double> x = {0, 1, 2};
    std::vector<double> y = {0, 1};
    std::vector<double> z = {1, 2, 3, 4, 5, 6};
    cm->setData(std::move(x), std::move(y), std::move(z));

    QSignalSpy spy(&cm->pipeline(), &QCPColormapPipeline::finished);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);

    auto* result = cm->pipeline().result();
    QVERIFY(result != nullptr);
    QVERIFY(result->keySize() > 0);
    QVERIFY(result->valueSize() > 0);

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
}

void TestPipeline::colormapFirstDataAfterManyPansWithNoSourceResamplesCorrectly()
{
    // Reproducer for a slow out-of-process producer (e.g. a remote channel
    // with multi-second round trips): many axis pans can elapse before the
    // very first data ever arrives. QCPColorMap::onViewportChanged()
    // early-returns while mDataSource is null, so none of those pans ever
    // update the pipeline's cached viewport (mLastViewport) -- it stays at
    // its zero-initialized default (plotWidthPx = plotHeightPx = 0). When
    // setDataSource() finally installs the first real data, the pipeline's
    // setSource()-triggered resample used to run against that stale
    // zero-sized viewport instead of the axes' real, current state --
    // producing a degenerate ~1px resample (or nullptr, once the zero-width
    // default key/value range no longer intersects the data) that nothing
    // ever corrected once the user stopped panning.
    if (!showAndHasRhi(mPlot)) QSKIP("No QRhi available — pipeline needs viewport from draw()");

    auto* cm = mPlot->add<QCPColorMap>().get();

    // Many pans with NO data source yet -- each is a wasted onViewportChanged().
    for (int i = 0; i < 8; ++i)
    {
        mPlot->xAxis->setRange(i * 10.0, i * 10.0 + 5.0);
        QCoreApplication::processEvents();
    }

    // Settle on the final, real window -- matching the data about to arrive.
    mPlot->xAxis->setRange(70.0, 75.0);
    mPlot->yAxis->setRange(0.0, 1.0);
    QCoreApplication::processEvents();

    // First-ever data, now that the axes are settled far from their
    // construction-time default.
    std::vector<double> x = {70.0, 71.0, 72.0, 73.0, 74.0, 75.0};
    std::vector<double> y = {0.0, 1.0};
    std::vector<double> z(12, 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));

    QSignalSpy spy(&cm->pipeline(), &QCPColormapPipeline::finished);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);

    auto* result = cm->pipeline().result();
    QVERIFY2(result != nullptr,
             "first data after many pre-data pans must still resample, not silently stay null");
    QVERIFY2(result->keySize() > 1,
             "resample must use the axes' real current width, not a degenerate ~1px fallback");
    QVERIFY2(result->valueSize() > 1,
             "resample must use the axes' real current height, not a degenerate ~1px fallback");
}

void TestPipeline::colormapDescendingYAxisResamplesNonEmpty()
{
    // Reproducer for e-Callisto (and any spectrogram whose frequency axis is
    // stored top-of-band-first): the source y is DESCENDING, e.g.
    // {116.75 .. 45}. The resampler's per-cell y-extent used to be computed
    // as halfBelow = (y[j]-y[j-1])*0.5 / halfAbove = (y[j+1]-y[j])*0.5,
    // silently assuming y is ascending. For a descending y both go negative,
    // so yLo > yHi, every target-bin range comes out inverted
    // (ranges.lo > ranges.hi), and the accumulation loop
    // `for (yb = lo; yb <= hi; ++yb)` never runs -- zero cells accumulate and
    // the whole colormap resamples to all-NaN (empty), with the odd single-bin
    // sliver where rounding collapses lo == hi. That is the "thin bars, ~0px,
    // don't always show" symptom.
    if (!showAndHasRhi(mPlot)) QSKIP("No QRhi available — pipeline needs viewport from draw()");

    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0.0, 5.0);
    mPlot->yAxis->setRange(1.0, 5.0);
    QCoreApplication::processEvents();

    // 6 time samples x 5 DESCENDING frequency channels, all-finite z.
    std::vector<double> x = {0.0, 1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<double> y = {5.0, 4.0, 3.0, 2.0, 1.0};
    std::vector<double> z(x.size() * y.size(), 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));

    QSignalSpy spy(&cm->pipeline(), &QCPColormapPipeline::finished);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);

    auto* result = cm->pipeline().result();
    QVERIFY2(result != nullptr, "descending-y colormap must still produce a resample result");

    int finite = 0;
    for (int i = 0; i < result->keySize(); ++i)
        for (int j = 0; j < result->valueSize(); ++j)
            if (!std::isnan(result->cell(QCP::CellIndex { i, j })))
                ++finite;

    QVERIFY2(finite > 0,
             "descending-y source must accumulate cells: an all-NaN grid means the "
             "y-bin ranges came out inverted and nothing was rasterized (empty colormap)");
    // Every cell is fed z == 1.0, so a correct rasterization fills the whole
    // data extent, not just a stray sliver.
    QVERIFY2(finite >= result->keySize(),
             "a fully-populated descending-y spectrogram must fill more than a single sliver");
}

void TestPipeline::colormapDescendingYAxisLogScaleResamplesNonEmpty()
{
    // Same descending-y bug as above but through the log-scale branch of
    // computeYBinRanges (a log frequency axis is the common way to view a
    // spectrogram). There the boundaries were yLo = sqrt(prev*yVal),
    // yHi = sqrt(yVal*next) -- for a descending y, prev > yVal > next, so
    // yLo > yHi and the range inverts the same way. Fixed by taking
    // min/max of the two geometric means.
    if (!showAndHasRhi(mPlot)) QSKIP("No QRhi available — pipeline needs viewport from draw()");

    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(0.0, 5.0);
    mPlot->yAxis->setRange(1.0, 5.0);
    QCoreApplication::processEvents();

    std::vector<double> x = {0.0, 1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<double> y = {5.0, 4.0, 3.0, 2.0, 1.0};
    std::vector<double> z(x.size() * y.size(), 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));

    QSignalSpy spy(&cm->pipeline(), &QCPColormapPipeline::finished);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);

    auto* result = cm->pipeline().result();
    QVERIFY2(result != nullptr, "descending-y log-scale colormap must still produce a result");

    int finite = 0;
    for (int i = 0; i < result->keySize(); ++i)
        for (int j = 0; j < result->valueSize(); ++j)
            if (!std::isnan(result->cell(QCP::CellIndex { i, j })))
                ++finite;

    mPlot->yAxis->setScale(QCPScale::linear());

    QVERIFY2(finite > 0,
             "descending-y source on a log value axis must still accumulate cells");
}

void TestPipeline::multiGraphDataFromExternalThread()
{
    auto* graph = mPlot->add<QCPGraph>().get();

    // Large enough to get the resampling transform, so the pipeline has a job to run.
    constexpr int n = 200'000;
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i) { keys[i] = i; values[i] = std::sin(i * 0.01); }
    auto source = oneColumnSource(std::move(keys), std::move(values));

    QSignalSpy spy(&graph->pipeline(), &QCPGraphPipeline::finished);
    QThread thread;
    QObject worker;
    worker.moveToThread(&thread);
    thread.start();
    QMetaObject::invokeMethod(&worker, [&]{
        graph->setDataSource(source);
    }, Qt::BlockingQueuedConnection);

    QVERIFY(graph->pipeline().hasTransform());
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 5000);
    QCOMPARE(graph->dataSource()->size(), n);

    thread.quit();
    thread.wait();
}

void TestPipeline::colormapDataFromExternalThread()
{
    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 1);
    cm->pipeline().onViewportChanged(ViewportParams{{0, 2}, {0, 1}, 400, 300});

    QSignalSpy spy(&cm->pipeline(), &QCPColormapPipeline::finished);

    auto source = std::make_shared<QCPSoADataSource2D<
        std::vector<double>, std::vector<double>, std::vector<double>>>(
        std::vector<double>{0, 1, 2},
        std::vector<double>{0, 1},
        std::vector<double>{1, 2, 3, 4, 5, 6});

    QThread thread;
    QObject worker;
    worker.moveToThread(&thread);
    thread.start();
    QMetaObject::invokeMethod(&worker, [&]{
        cm->setDataSource(source);
    }, Qt::BlockingQueuedConnection);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);
    QVERIFY(cm->pipeline().result() != nullptr);

    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    thread.quit();
    thread.wait();
}

// A colormap made before its plot was laid out is resampled for a tiny axis rect. A resize
// changes no axis range, so the coarse image used to stay until the next pan.
void TestPipeline::colormapResamplesAgainAfterResize()
{
    const int nx = 400, ny = 64;
    std::vector<double> x(nx), y(ny), z(nx * ny);
    for (int i = 0; i < nx; ++i) x[i] = i;
    for (int j = 0; j < ny; ++j) y[j] = j;
    for (int k = 0; k < nx * ny; ++k) z[k] = k % 7;

    auto colormapOn = [&](QCustomPlot* plot) {
        plot->xAxis->setRange(0, nx - 1);
        plot->yAxis->setRange(0, ny - 1);
        auto* cm = plot->add<QCPColorMap>().get();
        cm->setDataSource(std::make_shared<QCPSoADataSource2D<
            std::vector<double>, std::vector<double>, std::vector<double>>>(x, y, z));
        return cm;
    };
    auto* cm = colormapOn(mPlot);
    QVERIFY(cm->pipeline().runSynchronously(
        ViewportParams{{0, nx - 1.0}, {0, ny - 1.0}, 2, 2}));
    QVERIFY(cm->pipeline().result()->keySize() < nx);
    QCustomPlot fresh;
    fresh.resize(mPlot->size());
    colormapOn(&fresh);

    mPlot->replot(QCustomPlot::rpImmediateRefresh); // the coarse image is on screen
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(800, 400) }).toImage();
    QCOMPARE(exported, fresh.toPixmap(QCPExportOptions { .size = QSize(800, 400) }).toImage());
    QTRY_VERIFY(cm->pipeline().result()->keySize() >= nx); // the screen gets its own
}

namespace
{
//! A map with far more columns than pixels, resampled for the screen and shown.
QCPColorMap* shownWideMap(QCustomPlot* plot)
{
    constexpr int nx = 5000, ny = 64;
    std::vector<double> x(nx), y(ny), z(nx * ny);
    std::iota(x.begin(), x.end(), 0.0);
    std::iota(y.begin(), y.end(), 0.0);
    for (int i = 0; i < nx; ++i)
        for (int j = 0; j < ny; ++j)
            z[std::size_t(i * ny + j)] = std::sin(i / 300.0) + j / 32.0;
    plot->xAxis->setRange(0, nx - 1);
    plot->yAxis->setRange(0, ny - 1);
    auto* map = plot->add<QCPColorMap>().get();
    map->setDataSource(std::make_shared<QCPSoADataSource2D<
        std::vector<double>, std::vector<double>, std::vector<double>>>(std::move(x), std::move(y), std::move(z)));
    map->rescaleDataRange();
    plot->replot(QCustomPlot::rpImmediateRefresh);
    const auto isSettled = [&]
    {
        const auto view = ViewportParams::fromAxes(plot->xAxis.get(), plot->yAxis.get());
        return map->pipeline().result() && !map->pipeline().isBusy() && !plot->isRepaintQueued()
            && map->pipeline().resultViewport() == view;
    };
    return QTest::qWaitFor(isSettled, 5000) ? map : nullptr;
}
} // namespace

void TestPipeline::anExportLeavesTheColourMapOnScreen_data()
{
    QTest::addColumn<bool>("hasContours");
    QTest::newRow("image") << false;
    QTest::newRow("contours") << true;
}

// An export has another size. What it draws is its own: the screen goes on with the image it has.
void TestPipeline::anExportLeavesTheColourMapOnScreen()
{
    QFETCH(bool, hasContours);
    auto* map = shownWideMap(mPlot);
    QVERIFY(map);
    if (hasContours)
    {
        map->setAutoContourLevels(4);
        map->setContourLabelEnabled(true);
    }
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QCPColorMapData* shown = map->pipeline().result();
    const ViewportParams viewport = map->pipeline().resultViewport();
    const QImage before = pictureOf(*map);

    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(1600, 700) }).toImage();
    QCOMPARE(map->pipeline().result(), shown);
    QVERIFY(map->pipeline().resultViewport() == viewport);
    QCOMPARE(pictureOf(*map), before);

    QTRY_VERIFY(!map->pipeline().isBusy() && !mPlot->isRepaintQueued());
    QVERIFY(map->pipeline().resultViewport() == viewport);
    QCOMPARE(pictureOf(*map), before);

    // The export has its own size, not the screen's image stretched.
    QCustomPlot wide;
    wide.resize(1600, 700);
    auto* same = shownWideMap(&wide);
    QVERIFY(same);
    if (hasContours)
    {
        same->setAutoContourLevels(4);
        same->setContourLabelEnabled(true);
    }
    QCOMPARE(exported, wide.toPixmap(QCPExportOptions { .size = QSize(1600, 700) }).toImage());
}

void TestPipeline::aJobAfterAnExportIsForTheScreen()
{
    auto* map = shownWideMap(mPlot);
    QVERIFY(map);
    const ViewportParams viewport = map->pipeline().resultViewport();
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(1600, 700) }).isNull());
    QSignalSpy finished(&map->pipeline(), &QCPColormapPipeline::finished);
    map->setGapThreshold(3.0);
    QTRY_VERIFY(finished.count() > 0);
    QVERIFY(map->pipeline().resultViewport() == viewport);
}

static QCPColorMap* gridOnTheSecondAxes(QCustomPlot* plot)
{
    std::vector<double> x(10), y(10), z(100, 1.0);
    for (int i = 0; i < 10; ++i)
        x[i] = y[i] = std::pow(10.0, i / 4.5);
    auto* cm = plot->add<QCPColorMap>().get();
    cm->setDataSource(std::make_shared<QCPSoADataSource2D<
        std::vector<double>, std::vector<double>, std::vector<double>>>(x, y, z));
    return cm;
}

// None of these draws: the axis signal alone must request the new viewport.
void TestPipeline::colormapResamplesForTheLogScaleOfItsKeyAxis()
{
    auto* cm = gridOnTheSecondAxes(mPlot);
    mPlot->xAxis->setRange(1, 100); // a log toggle that leaves the range alone emits no rangeChanged
    mPlot->xAxis->setScale(QCPScale::log());
    QVERIFY(cm->pipeline().lastViewport().keyScale.isLog());
}

void TestPipeline::colormapResamplesForTheScaleOfANewKeyAxis()
{
    auto* cm = gridOnTheSecondAxes(mPlot);
    cm->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setRange(1, 100);
    mPlot->xAxis2->setScale(QCPScale::log());
    QVERIFY(cm->pipeline().lastViewport().keyScale.isLog());
}

void TestPipeline::colormapResamplesForTheScaleOfANewValueAxis()
{
    auto* cm = gridOnTheSecondAxes(mPlot);
    cm->setValueAxis(QCPHandle<QCPAxis>(mPlot->yAxis2));
    mPlot->yAxis2->setRange(1, 100);
    mPlot->yAxis2->setScale(QCPScale::log());
    QVERIFY(cm->pipeline().lastViewport().valueScale.isLog());
}

void TestPipeline::colormapResamplesForTheRangeOfANewKeyAxis()
{
    auto* cm = gridOnTheSecondAxes(mPlot);
    cm->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setRange(2, 7);
    QCOMPARE(cm->pipeline().lastViewport().keyRange, QCPRange(2, 7));
}

void TestPipeline::colormapResamplesForTheRangeOfANewValueAxis()
{
    auto* cm = gridOnTheSecondAxes(mPlot);
    cm->setValueAxis(QCPHandle<QCPAxis>(mPlot->yAxis2));
    mPlot->yAxis2->setRange(2, 7);
    QCOMPARE(cm->pipeline().lastViewport().valueRange, QCPRange(2, 7));
}

// Ranges and scales are set before the swap: no signal fires at the swap itself.
void TestPipeline::colormapResamplesWhenMovedToALogKeyAxis()
{
    auto* cm = gridOnTheSecondAxes(mPlot);
    mPlot->xAxis2->setRange(1, 100);
    mPlot->xAxis2->setScale(QCPScale::log());
    cm->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    QVERIFY(cm->pipeline().lastViewport().keyScale.isLog());
}

void TestPipeline::colormapResamplesWhenMovedToALogValueAxis()
{
    auto* cm = gridOnTheSecondAxes(mPlot);
    mPlot->yAxis2->setRange(1, 100);
    mPlot->yAxis2->setScale(QCPScale::log());
    cm->setValueAxis(QCPHandle<QCPAxis>(mPlot->yAxis2));
    QVERIFY(cm->pipeline().lastViewport().valueScale.isLog());
}

// One axis in both roles must not connect twice: a range change would resample twice.
void TestPipeline::colormapOnOneAxisForBothDirectionsListensOnce()
{
    auto* cm = gridOnTheSecondAxes(mPlot);
    cm->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    cm->setValueAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    QSignalSpy busy(&cm->pipeline(), &QCPColormapPipeline::busyChanged);
    const auto before = cm->pipeline().currentGeneration();
    mPlot->xAxis2->setRange(2, 7);
    QCOMPARE(cm->pipeline().currentGeneration() - before, uint64_t(1));
}

void TestPipeline::pipelineSourceReplacedDuringJob()
{
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    QCPPipelineScheduler scheduler(&pool);
    std::atomic<bool> gate{false};
    std::atomic<bool> started{false};

    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    pipeline.setTransform(TransformKind::ViewportIndependent,
        [&gate, &started](const QCPDataSource& src, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            started.store(true);
            while (!gate.load()) QThread::msleep(5);
            int n = src.size();
            std::vector<double> k(n), v(n);
            for (int i = 0; i < n; ++i) { k[i] = src.keyAt(i); v[i] = src.valueAt(0, i); }
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::move(k), std::move(v));
        });

    auto source1 = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1, 2, 3}, std::vector<double>{10, 20, 30});
    pipeline.setSource(source1);
    while (!started.load()) QThread::msleep(1);

    // Replace data source while job is running
    auto source2 = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{4, 5}, std::vector<double>{40, 50});
    source1.reset();
    pipeline.setSource(source2);

    gate.store(true);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);
    QVERIFY(pipeline.result() != nullptr);
}

void TestPipeline::pipelineRapidFireDeliverResult()
{
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    QCPPipelineScheduler scheduler(&pool);
    GenericPipeline pipeline(&scheduler);
    QSignalSpy spy(&pipeline, &GenericPipeline::finished);

    pipeline.setTransform(TransformKind::ViewportIndependent,
        [](const QCPDataSource& src, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            QThread::msleep(10);
            int n = src.size();
            std::vector<double> k(n), v(n);
            for (int i = 0; i < n; ++i) { k[i] = src.keyAt(i); v[i] = src.valueAt(0, i); }
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::move(k), std::move(v));
        });

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1, 2, 3}, std::vector<double>{4, 5, 6});

    for (int i = 0; i < 20; ++i)
        pipeline.setSource(source);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 3000);
    QVERIFY(pipeline.result() != nullptr);
    QCOMPARE(pipeline.result()->size(), 3);
}

void TestPipeline::pipelineNullSourceWhileJobRunningResyncsGeneration()
{
    // A data change that clears the source while a job for the previous data
    // is still in flight rebuilds an empty pending job (no source to run the
    // transform against). onDataChanged() already bumped mGeneration for that
    // change; nothing resynced mDisplayedGeneration once the in-flight job
    // settled, so isBusy() reported true forever (D-04).
    QCPPipelineScheduler scheduler;
    std::atomic<bool> gate{false};
    std::atomic<bool> started{false};

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1});

    GenericPipeline pipeline(&scheduler);

    pipeline.setTransform(TransformKind::ViewportIndependent,
        [&gate, &started](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            started.store(true);
            while (!gate.load()) QThread::msleep(5);
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double>{1}, std::vector<double>{1});
        });

    pipeline.setSource(source);
    while (!started.load()) QThread::msleep(5);
    QVERIFY(pipeline.isBusy());

    pipeline.setSource(nullptr); // clears source while the first job is still running

    gate.store(true);
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 2000);
}

namespace {
std::shared_ptr<QCPDataSource> onePoint()
{
    return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1}, std::vector<double>{1});
}

//! Destroys the scheduler \a owner holds while the pipeline's job still waits in its queue.
void dieWithAQueuedJob(auto& owner, QThreadPool& pool, GenericPipeline& pipeline)
{
    QSemaphore gate;
    owner->submit(QCPPipelineScheduler::Priority::Heavy, [&gate] { gate.acquire(); });
    pipeline.setScheduler(&*owner);
    pipeline.setTransform(TransformKind::ViewportIndependent,
        [](const QCPDataSource&, const ViewportParams&, std::any&) { return onePoint(); });
    pipeline.setSource(onePoint()); // queued behind the blocker, the pool has one thread
    std::thread releaser([&gate] {
        QThread::msleep(50);
        gate.release();
    });
    owner.reset();
    releaser.join();
    pool.waitForDone();
}
}

void TestPipeline::aTakenGraphResamplesAfterItsOldPlotDroppedTheJob_data()
{
    QTest::addColumn<bool>("joinsBeforeTheDrop");
    QTest::addColumn<bool>("edited");
    QTest::newRow("dropped outside a plot") << false << false;
    QTest::newRow("dropped outside a plot, then edited") << false << true;
    QTest::newRow("dropped once in the new plot") << true << false;
    QTest::newRow("dropped once in the new plot, then edited") << true << true;
}

void TestPipeline::aTakenGraphResamplesAfterItsOldPlotDroppedTheJob()
{
    QFETCH(bool, joinsBeforeTheDrop);
    QFETCH(bool, edited);
    constexpr int rows = 120'000;
    const int previous = QCustomPlot::maxPipelineThreads();
    const auto restore = qScopeGuard([previous] { QCustomPlot::setMaxPipelineThreads(previous); });
    QCustomPlot::setMaxPipelineThreads(1);

    auto oldPlot = std::make_unique<QCustomPlot>();
    QSemaphore gate;
    std::atomic<bool> blocking { false };
    oldPlot->pipelineScheduler()->submit(QCPPipelineScheduler::Priority::Heavy, [&] {
        blocking.store(true);
        gate.acquire();
    });
    QTRY_VERIFY_WITH_TIMEOUT(blocking.load(), 5000);
    auto* graph = oldPlot->add<QCPGraph>().get();
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    graph->setData(std::move(keys), std::vector<double>(rows, 1.0)); // queued behind the blocker

    auto taken = oldPlot->take(QCPHandle<QCPGraph>(graph));
    const auto joinNewPlot = [&] { mPlot->add(std::move(taken)); };
    if (joinsBeforeTheDrop)
        joinNewPlot();
    // The old plot drops its queue, then waits for the blocker.
    std::thread releaser([&] {
        QThread::msleep(50);
        gate.release();
    });
    oldPlot.reset();
    releaser.join();
    if (edited)
        graph->addData(double(rows), 1.0);
    if (!joinsBeforeTheDrop)
        joinNewPlot();

    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), 3000);
    QVERIFY(graph->mL1Cache);
    QCOMPARE(graph->mL1Cache->rowCount, rows + (edited ? 1 : 0));
}

void TestPipeline::aJobThatThrowsIsNotRestarted()
{
    // Only a job that never started is started again: this one would throw for ever.
    expectFailedWork();
    std::atomic<int> runs { 0 };
    QThreadPool pool;
    QCPPipelineScheduler scheduler(&pool);
    GenericPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportIndependent,
        [&runs](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            runs.fetch_add(1);
            throw std::runtime_error("no result");
        });
    pipeline.setSource(onePoint());
    QTRY_COMPARE_WITH_TIMEOUT(runs.load(), 1, 5000);
    QTest::qWait(50);
    QCOMPARE(runs.load(), 1);
}

namespace {
// Throws in a job only, unless told otherwise: what the GUI thread reads is fine.
struct FailsInJobs
{
    std::atomic<bool> failing { true };
    std::atomic<bool> everywhere { false }; // on the GUI thread too
    void check() const
    {
        if (failing.load() && (everywhere.load() || QThread::currentThread() != qApp->thread()))
            throw std::runtime_error("bad row");
    }
};

class FailingRows final : public SyntheticLargeMultiSource, public FailsInJobs
{
public:
    FailingRows(int rows, qsizetype badRow, bool badKey, int columns = 1)
            : SyntheticLargeMultiSource(rows, columns), mBadRow(badRow), mBadKey(badKey) { }
    double keyAt(qsizetype i) const override
    {
        if (mBadKey && i == mBadRow)
            check();
        return SyntheticLargeMultiSource::keyAt(i);
    }
    double valueAt(int column, qsizetype i) const override
    {
        if (!mBadKey && i == mBadRow)
            check();
        return SyntheticLargeMultiSource::valueAt(column, i);
    }

private:
    qsizetype mBadRow;
    bool mBadKey;
};

class FailingSamples final : public QCPDataSource, public FailsInJobs
{
public:
    int columnCount() const override { return 1; }
    qsizetype size() const override { return 1000; }
    double keyAt(qsizetype i) const override { return double(i); }
    double valueAt(int, qsizetype i) const override
    {
        check();
        return double(i % 10);
    }
    QCPRange keyRange(bool& found, QCP::SignDomain) const override
    {
        found = true;
        return QCPRange(0, 999);
    }
    QCPRange valueRange(int, bool& found, QCP::SignDomain, const QCPRange&) const override
    {
        found = true;
        return QCPRange(0, 9);
    }
    qsizetype findBegin(double, bool) const override { return 0; }
    qsizetype findEnd(double, bool) const override { return size(); }
};

class FailingCells final : public QCPDataSource2D, public FailsInJobs
{
public:
    qsizetype xSize() const override { return 100; }
    qsizetype ySize() const override { return 100; }
    bool yIs2D() const override { return false; }
    double xAt(qsizetype i) const override { return double(i); }
    double yAt(qsizetype, qsizetype j) const override { return double(j); }
    double zAt(qsizetype i, qsizetype j) const override
    {
        check();
        return double(i + j);
    }
    QCPRange xRange(bool& found, QCP::SignDomain) const override { return allOf(found, 99); }
    QCPRange yRange(bool& found, QCP::SignDomain) const override { return allOf(found, 99); }
    QCPRange zRange(bool& found, qsizetype, qsizetype) const override { return allOf(found, 198); }
    qsizetype findXBegin(double) const override { return 0; }
    qsizetype findXEnd(double) const override { return xSize(); }

private:
    static QCPRange allOf(bool& found, double last)
    {
        found = true;
        return QCPRange(0, last);
    }
};

// Counts the warnings about an error the tests throw, and keeps them out of the log.
class ErrorWarnings
{
public:
    ErrorWarnings() : mPrevious(qInstallMessageHandler(count)) { sCount = 0; }
    ~ErrorWarnings() { qInstallMessageHandler(mPrevious); }
    Q_DISABLE_COPY_MOVE(ErrorWarnings)
    static int seen() { return sCount.load(); }

private:
    static void count(QtMsgType type, const QMessageLogContext&, const QString& message)
    {
        if (type == QtWarningMsg && message.contains("bad row"))
            sCount.fetch_add(1);
    }
    static inline std::atomic<int> sCount { 0 };
    QtMessageHandler mPrevious;
};

std::shared_ptr<QCPDataSource> throwBadRow() { throw std::runtime_error("bad row"); }
}

void TestPipeline::aRequestBehindAJobThatThrowsStarts_data()
{
    QTest::addColumn<bool>("newData"); // else a new viewport
    QTest::newRow("new data") << true;
    QTest::newRow("new viewport") << false;
}

void TestPipeline::aRequestBehindAJobThatThrowsStarts()
{
    QFETCH(bool, newData);
    const ErrorWarnings warnings;
    QSemaphore gate;
    std::atomic<int> runs { 0 };
    std::atomic<bool> cacheKept { false };
    QThreadPool pool;
    QCPPipelineScheduler scheduler(&pool);
    GenericPipeline pipeline(&scheduler);
    QList<bool> states;
    connect(&pipeline, &GenericPipeline::busyChanged, this, [&](bool busy) { states << busy; });
    pipeline.setTransform(TransformKind::ViewportDependent, [&](const QCPDataSource&, const ViewportParams&, std::any& cache)
    {
        gate.acquire();
        cacheKept = cache.has_value();
        cache = 1; // half made
        return runs.fetch_add(1) == 0 ? throwBadRow() : onePoint();
    });
    pipeline.setSource(onePoint());
    if (newData)
        pipeline.setSource(onePoint());
    else
        pipeline.onViewportChanged({ { 0, 1 }, { 0, 1 }, 10, 10 });
    gate.release(2);
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QCOMPARE(runs.load(), 2);
    QVERIFY(!cacheKept.load());
    QVERIFY(pipeline.result());
    QCOMPARE(states, (QList<bool> { true, false }));
    QCOMPARE(ErrorWarnings::seen(), 1);
}

void TestPipeline::aFailedJobKeepsNoResultOfOlderData()
{
    const ErrorWarnings warnings;
    std::atomic<bool> fails { false };
    QCPPipelineScheduler scheduler;
    GenericPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportDependent, [&](const QCPDataSource&, const ViewportParams&, std::any&)
                          { return fails.load() ? throwBadRow() : onePoint(); });
    pipeline.setSource(onePoint());
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QVERIFY(pipeline.result());

    fails = true;
    pipeline.onViewportChanged({ { 0, 1 }, { 0, 1 }, 10, 10 });
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QVERIFY(pipeline.result()); // of the same data

    pipeline.setSource(onePoint());
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QVERIFY(!pipeline.result());

    fails = false;
    pipeline.onViewportChanged({ { 0, 2 }, { 0, 1 }, 10, 10 });
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QVERIFY(pipeline.result());
    QCOMPARE(ErrorWarnings::seen(), 2);
}

void TestPipeline::aSynchronousRunThatThrowsGivesNoResult()
{
    const ErrorWarnings warnings;
    GenericPipeline pipeline(nullptr);
    pipeline.setTransform(TransformKind::ViewportIndependent,
                          [](const QCPDataSource&, const ViewportParams&, std::any&) { return throwBadRow(); });
    pipeline.setSource(onePoint());
    QVERIFY(!pipeline.runSynchronously({}));
    QCOMPARE(ErrorWarnings::seen(), 1);
}

void TestPipeline::aJobThatThrowsMayOutliveItsPipeline()
{
    const ErrorWarnings warnings;
    QSemaphore gate;
    std::atomic<bool> started { false };
    QThreadPool pool;
    QCPPipelineScheduler scheduler(&pool);
    auto pipeline = std::make_unique<GenericPipeline>(&scheduler);
    pipeline->setTransform(TransformKind::ViewportIndependent, [&](const QCPDataSource&, const ViewportParams&, std::any&)
    {
        started = true;
        gate.acquire();
        return throwBadRow();
    });
    pipeline->setSource(onePoint());
    QTRY_VERIFY_WITH_TIMEOUT(started.load(), 5000);
    pipeline.reset();
    gate.release();
    pool.waitForDone();
    QCoreApplication::processEvents();
    QCOMPARE(ErrorWarnings::seen(), 1);
}

void TestPipeline::aGraphWhoseJobThrowsDrawsItsRows_data()
{
    QTest::addColumn<int>("rows"); // from 1 000 000 on, several threads share them
    QTest::addColumn<bool>("atTheEnd"); // the bad row: in the part of another thread than the job's
    QTest::addColumn<bool>("badKey"); // else a bad value
    QTest::addColumn<bool>("staged"); // the source replaces another one with the next swap
    for (const int rows : { 120'000, 1'200'000 })
        for (const bool atTheEnd : { false, true })
            for (const bool badKey : { false, true })
                for (const bool staged : { false, true })
                    QTest::addRow("%d rows, bad %s at the %s%s", rows, badKey ? "key" : "value", atTheEnd ? "end" : "start",
                                  staged ? ", staged" : "") << rows << atTheEnd << badKey << staged;
}

void TestPipeline::aGraphWhoseJobThrowsDrawsItsRows()
{
    QFETCH(int, rows);
    QFETCH(bool, atTheEnd);
    QFETCH(bool, badKey);
    QFETCH(bool, staged);
    const ErrorWarnings warnings;
    mPlot->resize(500, 300);
    mPlot->xAxis->setRange(0, rows);
    auto* graph = mPlot->add<QCPGraph>().get();
    if (staged)
    {
        graph->setDataSource(oneColumnSource({ 0, 1 }, { 0, 1 }));
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        graph->setDeferredDataSwap(true);
    }
    QSignalSpy jobs(&graph->pipeline(), &QCPGraphPipeline::finished);
    const auto source = std::make_shared<FailingRows>(rows, atTheEnd ? rows - 2 : 1, badKey);
    graph->setDataSource(source);
    QTRY_VERIFY_WITH_TIMEOUT(!graph->busy() && !graph->hasPendingData(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->mCore.recordedPolylinePointCount() > 500);
    QVERIFY(!graph->mL2Result);

    mPlot->xAxis->setRange(0, rows / 2); // nothing asks for the same job again
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(200);
    QVERIFY(!graph->busy());
    QCOMPARE(jobs.count(), 1);
    QCOMPARE(ErrorWarnings::seen(), 1);

    source->failing = false;
    graph->setDeferredDataSwap(false);
    graph->setDataSource(source); // as after an edit of the rows
    QTRY_VERIFY_WITH_TIMEOUT(graph->mL1Cache, 5000);
}

void TestPipeline::aGraphWhoseColouredJobThrowsDrawsItsRows()
{
    const ErrorWarnings warnings;
    constexpr int rows = 120'000;
    mPlot->resize(500, 300);
    mPlot->xAxis->setRange(0, rows);
    auto* graph = mPlot->add<QCPGraph>().get();
    const auto source = std::make_shared<FailingRows>(rows, 1, false);
    source->failing = false;
    graph->setDataSource(source);
    QTRY_VERIFY_WITH_TIMEOUT(graph->mL1Cache, 5000);
    source->failing = true;
    graph->setColorValues(std::vector<double>(rows, 1.0)); // asks for a summary with row numbers
    QTRY_VERIFY_WITH_TIMEOUT(!graph->busy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const auto* line = recordedLine(graph->mCore.recordedList());
    QVERIFY(line && line->points->size() > 500);
    QVERIFY(line->colours);
    QCOMPARE(ErrorWarnings::seen(), 1);
}

void TestPipeline::aMapWhoseJobThrowsKeepsItsImage()
{
    const ErrorWarnings warnings;
    mPlot->resize(300, 300);
    mPlot->xAxis->setRange(0, 99);
    mPlot->yAxis->setRange(0, 99);
    auto* map = mPlot->add<QCPColorMap>().get();
    const auto cells = std::make_shared<FailingCells>();
    cells->failing = false;
    map->setDataSource(cells);
    QTRY_VERIFY_WITH_TIMEOUT(map->pipeline().result() && !map->busy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(100);
    QVERIFY(!map->busy());

    cells->failing = true;
    QSignalSpy jobs(&map->pipeline(), &QCPColormapPipeline::finished);
    mPlot->resize(400, 300);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(jobs.count() >= 1, 5000);
    QTest::qWait(300);
    QVERIFY(!map->busy());
    QCOMPARE(jobs.count(), 1);
    QCOMPARE(ErrorWarnings::seen(), 1);
    QVERIFY(map->pipeline().result());
}

void TestPipeline::binsOfAJobThatThrowsAreNotTheOldOnes_data()
{
    QTest::addColumn<QString>("kind");
    for (const char* kind : { "colour map", "2D histogram", "histogram" })
        QTest::newRow(kind) << kind;
}

void TestPipeline::binsOfAJobThatThrowsAreNotTheOldOnes()
{
    QFETCH(QString, kind);
    const ErrorWarnings warnings;
    mPlot->xAxis->setRange(0, 99);
    mPlot->yAxis->setRange(0, 99);
    int jobs = 0;
    const auto count = [&jobs](uint64_t) { ++jobs; };
    std::function<void(bool)> setSource;
    std::function<bool()> hasResult;
    QCPPlottable* plottable = nullptr;
    const auto failing = [](auto source, bool fails)
    {
        source->failing = fails;
        return source;
    };
    if (kind == "colour map")
    {
        auto* map = mPlot->add<QCPColorMap>().get();
        connect(&map->pipeline(), &QCPColormapPipeline::finished, this, count);
        setSource = [=](bool fails) { map->setDataSource(failing(std::make_shared<FailingCells>(), fails)); };
        hasResult = [=] { return map->pipeline().result() != nullptr; };
        plottable = map;
    }
    else if (kind == "2D histogram")
    {
        auto* histogram = mPlot->add<QCPHistogram2D>().get();
        connect(&histogram->pipeline(), &QCPHistogramPipeline::finished, this, count);
        setSource = [=](bool fails) { histogram->setDataSource(failing(std::make_shared<FailingSamples>(), fails)); };
        hasResult = [=] { return histogram->pipeline().result() != nullptr; };
        plottable = histogram;
    }
    else
    {
        auto* histogram = mPlot->add<QCPHistogram>().get();
        connect(&histogram->pipeline(), &QCPHistogram1DPipeline::finished, this, count);
        setSource = [=](bool fails) { histogram->setDataSource(failing(std::make_shared<FailingRows>(1000, 1, false), fails)); };
        hasResult = [=] { return histogram->histogram() != nullptr; };
        plottable = histogram;
    }
    setSource(false);
    QTRY_VERIFY_WITH_TIMEOUT(hasResult() && !plottable->busy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(100);
    jobs = 0;

    setSource(true);
    QTRY_VERIFY_WITH_TIMEOUT(jobs > 0, 5000);
    for (int i = 0; i < 5; ++i)
    {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QTest::qWait(30);
    }
    QVERIFY(!plottable->busy());
    QVERIFY(!hasResult());
    QCOMPARE(ErrorWarnings::seen(), 1); // and no job after it

    setSource(false);
    QTRY_VERIFY_WITH_TIMEOUT(hasResult() && !plottable->busy(), 5000);
}

// What the layer holds. Without a QRhi there is no framebuffer to read.
QImage TestPipeline::pictureOf(const QCPPlottable& plottable)
{
    QImage layer(plottable.parentPlot()->size(), QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::white);
    QCPPainter painter(&layer);
    plottable.layer()->mPaintBuffer.toStrongRef()->draw(&painter);
    painter.end();
    return layer;
}

namespace {
// Keeps the jobs of a plot from starting, on the one thread they have, until open().
class JobsHeldBack
{
public:
    explicit JobsHeldBack(QCustomPlot& plot)
    {
        QCustomPlot::setMaxPipelineThreads(1);
        plot.pipelineScheduler()->submit(QCPPipelineScheduler::Priority::Heavy, [gate = mGate] { gate->acquire(); });
    }
    ~JobsHeldBack()
    {
        open();
        QCustomPlot::setMaxPipelineThreads(mPrevious);
    }
    Q_DISABLE_COPY_MOVE(JobsHeldBack)
    void open() { mGate->release(); }

private:
    std::shared_ptr<QSemaphore> mGate = std::make_shared<QSemaphore>();
    const int mPrevious = QCustomPlot::maxPipelineThreads();
};

// A plottable that draws what a job made, alone on its layer or beside a line. A level is a colour
// of the map, the height of the bars or the count of every cell.
class PicturedJob
{
public:
    PicturedJob(QCustomPlot* plot, const QString& kind, bool besideALine) : mPlot(plot)
    {
        plot->resize(400, 300);
        mHasRhi = showAndHasRhi(plot);
        if (besideALine)
            plot->add<QCPGraph>()->setData(std::vector<double> { 0, 0.01 }, std::vector<double> { 0, 0.01 });
        const auto count = [this] { ++mJobs; };
        if (kind == "colour map")
        {
            mMap = plot->add<QCPColorMap>().get();
            follow(mMap, mMap->pipeline(), &QCPColormapPipeline::finished, count);
        }
        else if (kind == "2D histogram")
        {
            mCells = plot->add<QCPHistogram2D>().get();
            follow(mCells, mCells->pipeline(), &QCPHistogramPipeline::finished, count);
            mCells->setBins(QCP::GridSize { 2, 2 });
        }
        else
        {
            mBars = plot->add<QCPHistogram>().get();
            follow(mBars, mBars->pipeline(), &QCPHistogram1DPipeline::finished, count);
            mBars->setBins(2);
            mBars->setBrush(Qt::red);
        }
        for (QCPColorMapped* coloured : { static_cast<QCPColorMapped*>(mMap), static_cast<QCPColorMapped*>(mCells) })
            if (coloured)
                coloured->setDataRange(QCPRange(0, 100));
        plot->xAxis->setRange(0, 1);
        plot->yAxis->setRange(0, mBars ? 100 : 1);
    }

    void setLevel(int level)
    {
        std::vector<double> keys, values;
        for (int i = 0; i < 4 * level; ++i)
        {
            keys.push_back(i % 2);
            values.push_back(i / 2 % 2);
        }
        if (mMap)
            mMap->setData(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 }, std::vector<double>(4, level));
        else if (mCells)
            mCells->setData(std::move(keys), std::move(values));
        else
        {
            keys.resize(std::size_t(2 * level));
            values = keys;
            mBars->setDataSource(oneColumnSource(std::move(values), std::move(keys)));
        }
    }
    void setFailingSource(bool everywhere = false)
    {
        if (mMap)
            mMap->setDataSource(failing<FailingCells>(everywhere));
        else if (mCells)
            mCells->setDataSource(failing<FailingSamples>(everywhere));
        else
            mBars->setDataSource(failing<FailingRows>(everywhere, 1000, 1, false));
    }
    void removeSource()
    {
        if (mMap)
            mMap->setDataSource(std::shared_ptr<QCPDataSource2D>());
        else if (mCells)
            mCells->setDataSource(std::shared_ptr<QCPDataSource>());
        else
            mBars->setDataSource(nullptr);
    }

    [[nodiscard]] bool settle() const
    {
        const auto done = [this] { return !mPlottable->busy() && !mPlot->isRepaintQueued(); };
        return QTest::qWaitFor([&] { QCoreApplication::processEvents(); return done(); }, 5000);
    }
    // A bar of level 80 covers the point looked at, one of level 10 does not.
    [[nodiscard]] QRgb onScreen() const
    {
        return colourIn(mHasRhi ? mPlot->grabFramebuffer() : TestPipeline::pictureOf(*mPlottable));
    }
    [[nodiscard]] QRgb exported() const { return colourIn(mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage()); }
    [[nodiscard]] int jobs() const { return mJobs; }

private:
    template <typename Pipeline, typename Count>
    void follow(QCPPlottable* plottable, Pipeline& pipeline, void (QCPAsyncPipelineBase::*finished)(uint64_t), Count count)
    {
        mPlottable = plottable;
        QObject::connect(&pipeline, finished, plottable, count);
    }
    template <typename Source, typename... Args>
    static std::shared_ptr<Source> failing(bool everywhere, Args... args)
    {
        auto source = std::make_shared<Source>(args...);
        source->everywhere = everywhere;
        return source;
    }
    QRgb colourIn(const QImage& image) const
    {
        const QRect area = mPlot->axisRect()->rect();
        const QPointF at(area.left() + 0.3 * area.width(), area.top() + 0.6 * area.height());
        return image.pixel((at * image.devicePixelRatio()).toPoint());
    }

    QCustomPlot* mPlot;
    bool mHasRhi = false;
    QCPPlottable* mPlottable = nullptr;
    QCPColorMap* mMap = nullptr;
    QCPHistogram2D* mCells = nullptr;
    QCPHistogram* mBars = nullptr;
    int mJobs = 0;
};

void addPicturedKinds()
{
    QTest::addColumn<QString>("kind");
    QTest::addColumn<bool>("besideALine");
    for (const char* kind : { "colour map", "2D histogram", "histogram" })
        for (const bool besideALine : { false, true })
            QTest::addRow("%s, %s", kind, besideALine ? "beside a line" : "alone") << QString(kind) << besideALine;
}
}

void TestPipeline::aFailedJobIsNotAskedForAgain_data()
{
    addPicturedKinds();
}

void TestPipeline::aFailedJobIsNotAskedForAgain()
{
    QFETCH(QString, kind);
    QFETCH(bool, besideALine);
    const ErrorWarnings warnings;
    PicturedJob shown(mPlot, kind, besideALine);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(shown.settle());

    shown.setFailingSource();
    QTRY_COMPARE_GE_WITH_TIMEOUT(ErrorWarnings::seen(), 1, 5000);
    QTest::qWait(300);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(100);
    QVERIFY(shown.settle());
    QCOMPARE(ErrorWarnings::seen(), 1);

    if (kind != "colour map")
        return; // the bins do not depend on the view
    mPlot->xAxis->setRange(0, 2);
    QTRY_COMPARE_WITH_TIMEOUT(ErrorWarnings::seen(), 2, 5000);
    QTest::qWait(200);
    mPlot->resize(500, 300);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_COMPARE_WITH_TIMEOUT(ErrorWarnings::seen(), 3, 5000);
    QTest::qWait(200);
    QVERIFY(shown.settle());
    QCOMPARE(ErrorWarnings::seen(), 3);
}

void TestPipeline::aMapOutsideTheViewIsNotAskedForAgain()
{
    PicturedJob shown(mPlot, "colour map", true);
    mPlot->xAxis->setRange(5, 6);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    shown.setLevel(80);
    QTest::qWait(300);
    QVERIFY(shown.settle());
    QVERIFY2(shown.jobs() <= 2, qPrintable(QString::number(shown.jobs())));
    mPlot->xAxis->setRange(0, 1);
    QVERIFY(shown.settle());
    QVERIFY(shown.onScreen() != QColor(Qt::white).rgb());
}

void TestPipeline::theOldPictureGoesWithAFailedJob_data()
{
    addPicturedKinds();
}

void TestPipeline::theOldPictureGoesWithAFailedJob()
{
    QFETCH(QString, kind);
    QFETCH(bool, besideALine);
    const ErrorWarnings warnings;
    PicturedJob shown(mPlot, kind, besideALine);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(shown.settle());
    const QRgb nothing = shown.onScreen();
    shown.setLevel(80);
    QVERIFY(shown.settle());
    const QRgb old = shown.onScreen();
    QVERIFY(old != nothing);
    {
        JobsHeldBack jobs(*mPlot);
        shown.setFailingSource();
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QCOMPARE(shown.onScreen(), old); // the job is on its way
    }
    QTRY_COMPARE_WITH_TIMEOUT(ErrorWarnings::seen(), 1, 5000);
    QVERIFY(shown.settle());
    QCOMPARE(shown.onScreen(), nothing);

    shown.setLevel(80);
    QVERIFY(shown.settle());
    QCOMPARE(shown.onScreen(), old);
}

void TestPipeline::newDataTakesOneFrame_data()
{
    addPicturedKinds();
}

// The old picture stays until the job lands, and the frame after it shows the new one.
void TestPipeline::newDataTakesOneFrame()
{
    QFETCH(QString, kind);
    QFETCH(bool, besideALine);
    PicturedJob shown(mPlot, kind, besideALine);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    shown.setLevel(80);
    QVERIFY(shown.settle());
    QTest::qWait(50);
    const QRgb old = shown.onScreen();

    int framesOfTheOld = 0, framesOfTheNew = 0;
    connect(mPlot, &QCustomPlot::afterReplot, this, [&] { ++(shown.onScreen() == old ? framesOfTheOld : framesOfTheNew); });
    shown.setLevel(10);
    QVERIFY(shown.settle());
    QTest::qWait(50);
    mPlot->disconnect(this);
    QCOMPARE(framesOfTheNew, 1);
    QVERIFY(framesOfTheOld <= 1); // setDataSource() may repaint at once
}

void TestPipeline::thePictureGoesWithTheSource_data()
{
    addPicturedKinds();
}

void TestPipeline::thePictureGoesWithTheSource()
{
    QFETCH(QString, kind);
    QFETCH(bool, besideALine);
    PicturedJob shown(mPlot, kind, besideALine);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(shown.settle());
    const QRgb nothing = shown.onScreen();
    shown.setLevel(80);
    QVERIFY(shown.settle());
    QVERIFY(shown.onScreen() != nothing);

    shown.removeSource();
    QVERIFY(shown.settle());
    QCOMPARE(shown.onScreen(), nothing);

    JobsHeldBack jobs(*mPlot);
    shown.setLevel(80);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(shown.onScreen(), nothing); // not the picture from before the removal
}

void TestPipeline::anExportRightAfterNewDataDrawsIt_data()
{
    addPicturedKinds();
}

void TestPipeline::anExportRightAfterNewDataDrawsIt()
{
    QFETCH(QString, kind);
    QFETCH(bool, besideALine);
    const ErrorWarnings warnings;
    PicturedJob shown(mPlot, kind, besideALine);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QRgb nothing = shown.exported();
    shown.setLevel(10);
    QVERIFY(shown.settle());
    const QRgb low = shown.exported();
    shown.setLevel(80);
    QVERIFY(shown.settle());
    const QRgb high = shown.exported();
    QVERIFY(high != low);

    JobsHeldBack jobs(*mPlot);
    shown.setLevel(10);
    QCOMPARE(shown.exported(), low);
    shown.setLevel(80);
    QCOMPARE(shown.exported(), high);
    // Data that cannot be read shows nothing: neither picture is of it.
    shown.setFailingSource(true);
    QCOMPARE(shown.exported(), nothing);
    QVERIFY(ErrorWarnings::seen() >= 1);
}

void TestPipeline::aFailedSynchronousRunKeepsTheResultOnlyWhileAJobIsDue()
{
    const ErrorWarnings warnings;
    std::atomic<bool> fails { false };
    QCPPipelineScheduler scheduler;
    GenericPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportDependent, [&](const QCPDataSource&, const ViewportParams&, std::any&)
                          { return fails.load() ? throwBadRow() : onePoint(); });
    pipeline.setSource(onePoint());
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    fails = true;
    pipeline.setSource(onePoint());
    QVERIFY(!pipeline.runSynchronously({}));
    QVERIFY(pipeline.result() && pipeline.isBusy());
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QVERIFY(!pipeline.result());
}

void TestPipeline::aRescaleAtEachBinningEndsWithAFailedJob()
{
    const ErrorWarnings warnings;
    auto* histogram = mPlot->add<QCPHistogram2D>().get();
    connect(histogram, &QCPHistogram2D::histogramReady, histogram, [histogram] { histogram->rescaleDataRange(true); });
    histogram->setDataSource(std::make_shared<FailingSamples>());
    QTRY_COMPARE_GE_WITH_TIMEOUT(ErrorWarnings::seen(), 1, 5000);
    QTest::qWait(200);
    QCOMPARE(ErrorWarnings::seen(), 1);
}

void TestPipeline::aSummaryAfterAFailedJobIsUsed_data()
{
    QTest::addColumn<bool>("staged");
    QTest::newRow("shown rows") << false;
    QTest::newRow("staged rows") << true;
}

// Colours ask for a second job, with row numbers. It works, the first one did not.
void TestPipeline::aSummaryAfterAFailedJobIsUsed()
{
    QFETCH(bool, staged);
    const ErrorWarnings warnings;
    constexpr int rows = 200'000;
    mPlot->resize(500, 300);
    mPlot->xAxis->setRange(0, rows);
    auto* graph = mPlot->add<QCPGraph>().get();
    if (staged)
    {
        graph->setDataSource(oneColumnSource({ 0, 1 }, { 0, 1 }));
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        graph->setDeferredDataSwap(true);
    }
    const auto source = std::make_shared<FailingRows>(rows, 1, false);
    connect(&graph->pipeline(), &QCPGraphPipeline::finished, this, [&] { source->failing = false; });
    graph->setDataSource(source);
    if (staged)
        graph->setColorValues(std::vector<double>(rows, 1.0));
    QTRY_VERIFY_WITH_TIMEOUT(!graph->busy() && !graph->hasPendingData(), 5000);
    if (!staged)
        graph->setColorValues(std::vector<double>(rows, 1.0));
    QTRY_VERIFY_WITH_TIMEOUT(graph->mL1Cache && !graph->busy(), 5000);
    QCOMPARE(ErrorWarnings::seen(), 1);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->mL2Result);
    const auto* line = recordedLine(graph->mCore.recordedList());
    QVERIFY(line && line->colours);
    QVERIFY(line->points->size() < 10'000);
}

void TestPipeline::workOnThePoolThatThrowsWarnsOnce()
{
    const ErrorWarnings warnings;
    GenericPipeline pipeline(nullptr);
    bool ended = false;
    pipeline.runOnPool([] { throw std::runtime_error("bad row"); }, [&] { ended = true; });
    QTRY_VERIFY_WITH_TIMEOUT(ended, 5000);
    QCOMPARE(ErrorWarnings::seen(), 1);
}

void TestPipeline::aJobDroppedByItsDeadSchedulerWaitsForTheNext()
{
    // A scheduler the caller owns can die while a pipeline bound to it has a job in its queue.
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    auto scheduler = std::make_unique<QCPPipelineScheduler>(&pool);
    GenericPipeline pipeline(nullptr);
    dieWithAQueuedJob(scheduler, pool, pipeline);

    QCoreApplication::processEvents();
    QVERIFY(pipeline.waitsForScheduler());

    scheduler = std::make_unique<QCPPipelineScheduler>(&pool);
    pipeline.setScheduler(scheduler.get());
    QTRY_VERIFY_WITH_TIMEOUT(pipeline.result() != nullptr, 3000);
    QVERIFY(!pipeline.isBusy());
}

void TestPipeline::aNewSchedulerAtADeadOnesAddressGetsTheDroppedJob()
{
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    std::optional<QCPPipelineScheduler> scheduler(std::in_place, &pool);
    GenericPipeline pipeline(nullptr);
    dieWithAQueuedJob(scheduler, pool, pipeline);

    scheduler.emplace(&pool); // before the event loop has turned
    pipeline.setScheduler(&*scheduler);
    QTRY_VERIFY_WITH_TIMEOUT(pipeline.result() != nullptr, 3000);
    QVERIFY(!pipeline.isBusy());
}

void TestPipeline::aJobReadsTheRowsItStartsWith_data()
{
    QTest::addColumn<bool>("waitsForAScheduler");
    QTest::newRow("running") << false;
    QTest::newRow("deferred") << true;
}

// The source a graph owns is edited while its jobs run or wait: each reads a snapshot taken when it
// starts.
void TestPipeline::aJobReadsTheRowsItStartsWith()
{
    QFETCH(bool, waitsForAScheduler);
    QSemaphore gate;
    std::vector<std::vector<double>> keysRead; // by each job, one at a time
    QThreadPool pool;
    QCPPipelineScheduler scheduler(&pool);
    QCPGraphPipeline pipeline(waitsForAScheduler ? nullptr : &scheduler);
    pipeline.setTransform(
        TransformKind::ViewportIndependent,
        [&](const QCPDataSource& source, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource>
        {
            gate.acquire();
            keysRead.emplace_back(source.rawKeyData(), source.rawKeyData() + source.size());
            return {};
        });
    const auto source = std::make_shared<QCPGrowableDataSource>(std::vector<double> { 0, 1, 2 },
                                                                     oneColumn({ 0, 1, 2 }));
    const double value[] = { 9 };
    QSignalSpy finished(&pipeline, &QCPGraphPipeline::finished);
    pipeline.setSource(source);
    QVERIFY(source->append(3, value));
    QVERIFY(source->removeBefore(1));
    pipeline.onDataChanged(); // its job waits behind the running one, or for the scheduler
    QVERIFY(source->append(1.5, value));
    QVERIFY(source->removeAfter(2));

    if (waitsForAScheduler)
        pipeline.setScheduler(&scheduler);
    else
    {
        gate.release();
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    }
    QVERIFY(source->removeAfter(1.2)); // the job has started
    gate.release();
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    std::vector<std::vector<double>> expected { { 1, 1.5, 2 } };
    if (!waitsForAScheduler)
        expected.insert(expected.begin(), { 0, 1, 2 });
    QCOMPARE(keysRead, expected);
}

// The source of a waterfall stays the user's, who may edit it while a job of the graph runs.
void TestPipeline::aWaterfallsJobReadsTheRowsItWasMadeFor()
{
    const int previous = QCustomPlot::maxPipelineThreads();
    const auto restore = qScopeGuard([previous] { QCustomPlot::setMaxPipelineThreads(previous); });
    QCustomPlot::setMaxPipelineThreads(1);
    const auto gate = std::make_shared<QSemaphore>();
    const auto open = qScopeGuard([gate] { gate->release(2); });
    mPlot->pipelineScheduler()->submit(QCPPipelineScheduler::Priority::Heavy, [gate] { gate->acquire(); });

    constexpr int rows = 300'000;
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    const auto source = std::make_shared<QCPGrowableDataSource>(std::move(keys), oneColumn(std::vector<double>(rows, 1.0)));
    auto* graph = mPlot->add<QCPWaterfallGraph>().get();
    graph->setDataSource(source); // its job waits behind the gate
    const double value[] = { 1.0 };
    QVERIFY(source->removeAfter(rows / 2 - 1));
    QVERIFY(source->append(1e6, value));
    gate->release();
    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), 5000);
    QVERIFY(graph->mL1Cache);
    QCOMPARE(graph->mL1Cache->rowCount, rows);
    QCOMPARE(graph->mL1Cache->lastKeys.back(), rows - 1.0);

    graph->invalidateNormalization(); // the rows have changed
    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), 5000);
    QCOMPARE(graph->mL1Cache->rowCount, rows / 2 + 1);
    QCOMPARE(graph->mL1Cache->lastKeys.back(), 1e6);
}

void TestPipeline::pendingDataRunsBeforeAPendingViewport()
{
    struct Run
    {
        double keyEnd;
        bool hadCache;
        bool operator==(const Run&) const = default;
    };
    QSemaphore gate;
    std::vector<Run> runs; // one at a time
    QThreadPool pool;
    QCPPipelineScheduler scheduler(&pool);
    QCPGraphPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportDependent,
                          [&](const QCPDataSource&, const ViewportParams& viewport, std::any& cache)
                              -> std::shared_ptr<QCPDataSource>
                          {
                              gate.acquire();
                              runs.push_back({ viewport.keyRange.upper, cache.has_value() });
                              cache = 1;
                              return {};
                          });
    const auto show = [&](double keyEnd)
    {
        ViewportParams viewport;
        viewport.keyRange = QCPRange(0, keyEnd);
        pipeline.onViewportChanged(viewport);
    };
    QSignalSpy finished(&pipeline, &QCPGraphPipeline::finished);
    pipeline.setSource(oneColumnSource({ 0, 1 }, { 0, 1 }));
    show(1);
    pipeline.onDataChanged();
    show(2);
    show(3);
    gate.release(3);
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QCOMPARE(runs.size(), std::size_t(3));
    QVERIFY((runs[1] == Run { 1, false }));
    QVERIFY((runs[2] == Run { 3, true }));
    QCOMPARE(finished.count(), 3);
    QCOMPARE(finished.last().first().toULongLong(), pipeline.currentGeneration());
}

void TestPipeline::aDeferredRequestSettlesWhenTheTransformIsGone()
{
    QCPPipelineScheduler scheduler;
    QCPGraphPipeline pipeline(nullptr);
    pipeline.setTransform(TransformKind::ViewportIndependent,
                          [](const QCPDataSource&, const ViewportParams&, std::any&)
                              -> std::shared_ptr<QCPDataSource> { return {}; });
    pipeline.setSource(oneColumnSource({ 0, 1 }, { 0, 1 }));
    QVERIFY(pipeline.isBusy());
    pipeline.clearTransform();

    QSignalSpy busyChanged(&pipeline, &QCPGraphPipeline::busyChanged);
    pipeline.setScheduler(&scheduler);
    QVERIFY(!pipeline.waitsForScheduler());
    QCOMPARE(busyChanged.count(), 0); // a slot may delete the plottable, not from in here
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QCOMPARE(busyChanged.count(), 1);
}

void TestPipeline::aViewRequestDiesWithTheInput_data()
{
    QTest::addColumn<bool>("arrivesWithoutInput");
    QTest::newRow("the source goes outside a plot") << false;
    QTest::newRow("the transform is gone when a scheduler comes") << true;
}

void TestPipeline::aViewRequestDiesWithTheInput()
{
    QFETCH(bool, arrivesWithoutInput);
    QSemaphore started, gate;
    std::atomic<int> jobs { 0 };
    QThreadPool pool;
    QCPPipelineScheduler scheduler(&pool);
    QCPGraphPipeline pipeline(&scheduler);
    const auto setTransform = [&]
    {
        pipeline.setTransform(TransformKind::ViewportDependent,
                              [&](const QCPDataSource&, const ViewportParams&, std::any&)
                                  -> std::shared_ptr<QCPDataSource>
                              {
                                  ++jobs;
                                  started.release();
                                  gate.acquire();
                                  return {};
                              });
    };
    setTransform();
    QSignalSpy finished(&pipeline, &QCPGraphPipeline::finished);
    pipeline.setSource(oneColumnSource({ 0, 1 }, { 0, 1 }));
    QVERIFY(started.tryAcquire(1, 5000));
    pipeline.onDataChanged();
    ViewportParams view;
    view.keyRange = QCPRange(0, 1);
    pipeline.onViewportChanged(view); // waits behind the new data
    pipeline.deferJobs();
    gate.release();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QVERIFY(pipeline.waitsForScheduler());

    if (arrivesWithoutInput)
    {
        pipeline.clearTransform();
        pipeline.setScheduler(&scheduler);
        setTransform();
    }
    else
        pipeline.setSource(nullptr);
    pipeline.setSource(oneColumnSource({ 0, 2 }, { 0, 2 }));
    gate.release(10);
    pipeline.setScheduler(&scheduler);
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    pool.waitForDone();
    QCoreApplication::processEvents();
    pool.waitForDone();
    QCOMPARE(jobs.load(), 2); // the first one, and one for the new source
}

void TestPipeline::aJobReadsAUsersSourceItself()
{
    std::atomic<const QCPDataSource*> read { nullptr };
    QThreadPool pool;
    QCPPipelineScheduler scheduler(&pool);
    QCPGraphPipeline pipeline(&scheduler);
    pipeline.setTransform(TransformKind::ViewportIndependent,
                          [&](const QCPDataSource& source, const ViewportParams&, std::any&)
                              -> std::shared_ptr<QCPDataSource>
                          {
                              read = &source;
                              return {};
                          });
    const auto source = oneColumnSource({ 0, 1 }, { 0, 1 });
    pipeline.setSource(source);
    QTRY_VERIFY_WITH_TIMEOUT(!pipeline.isBusy(), 5000);
    QCOMPARE(read.load(), static_cast<const QCPDataSource*>(source.get()));
}

void TestPipeline::workOnThePoolEndsOnThePipelinesThread()
{
    GenericPipeline pipeline(nullptr);
    std::atomic<QThread*> worker { nullptr };
    QThread* endedOn = nullptr;
    expectFailedWork();
    for (const bool fails : { false, true })
    {
        endedOn = nullptr;
        pipeline.runOnPool(
            [&]
            {
                worker = QThread::currentThread();
                if (fails)
                    throw std::bad_alloc();
            },
            [&] { endedOn = QThread::currentThread(); });
        QTRY_VERIFY_WITH_TIMEOUT(endedOn, 5000);
        QCOMPARE(endedOn, QThread::currentThread());
        QVERIFY(worker.load() != endedOn);
        QVERIFY(!pipeline.isBusy());
    }
}

void TestPipeline::workOnThePoolOfADeadPipelineEndsNowhere()
{
    QSemaphore gate;
    bool ended = false;
    auto pipeline = std::make_unique<GenericPipeline>(nullptr);
    pipeline->runOnPool([&] { gate.acquire(); }, [&] { ended = true; });
    pipeline.reset();
    gate.release();
    QCPPipelineScheduler::sharedPool()->waitForDone();
    QCoreApplication::processEvents();
    QVERIFY(!ended);
}

void TestPipeline::schedulerDtorDropsQueuedJobs()
{
    // Jobs still queued when the scheduler dies belong to plottables that may
    // already be destroyed — the destructor must drop them, not run them
    // (waitForDone lets a finishing task's epilogue start queued work).
    std::atomic<bool> gate{false};
    std::atomic<bool> started{false};
    std::atomic<bool> queuedRan{false};
    std::thread releaser;
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    {
        QCPPipelineScheduler scheduler(&pool);
        scheduler.submit(QCPPipelineScheduler::Priority::Heavy, [&] {
            started.store(true);
            while (!gate.load()) QThread::msleep(2);
        });
        while (!started.load()) QThread::msleep(2);
        scheduler.submit(QCPPipelineScheduler::Priority::Heavy, [&] { queuedRan.store(true); });
        releaser = std::thread([&] {
            QThread::msleep(100);
            gate.store(true);
        });
        // ~QCPPipelineScheduler runs here: drop the queued job, join the blocker
    }
    releaser.join();
    QVERIFY(!queuedRan.load());
}

void TestPipeline::colormapQueuedJobAfterDeleteDoesNotTouchFreedMemory()
{
    // The colormap resample transform used to capture the member mGapThreshold
    // by reference; a job dequeued after removePlottable() then read freed
    // memory. Fails under ASan before the fix (silent in a plain build).
    QCPPipelineScheduler* scheduler = mPlot->pipelineScheduler().get();
    const int threads = QCPPipelineScheduler::sharedPool()->maxThreadCount();
    std::atomic<bool> gate{false};
    std::atomic<int> started{0};
    for (int i = 0; i < threads; ++i)
        scheduler->submit(QCPPipelineScheduler::Priority::Heavy, [&] {
            started.fetch_add(1);
            while (!gate.load()) QThread::msleep(2);
        });
    while (started.load() < threads) QThread::msleep(2);

    auto* cm = mPlot->add<QCPColorMap>().get();
    std::vector<double> x = {0, 1, 2};
    std::vector<double> y = {0, 1};
    std::vector<double> z = {1, 2, 3, 4, 5, 6};
    cm->setData(std::move(x), std::move(y), std::move(z)); // job queued behind blockers
    mPlot->removePlottable(QCPHandle<QCPPlottable>(cm)); // deletes the colormap; its job is still queued

    gate.store(true);
    QThread::msleep(200); // let the orphaned job run (or be dropped, post-fix)
}

void TestPipeline::colormapGapThresholdBeforeDataDoesNotStickBusy()
{
    // setGapThreshold() triggers a re-resample, but before any data source is
    // set there is no job to run: onDataChanged() must not bump the pipeline
    // generation, or isBusy() reports true until some future job delivers.
    auto* cm = mPlot->add<QCPColorMap>().get();
    cm->setGapThreshold(5.0);
    QVERIFY(!cm->pipeline().isBusy());
}

void TestPipeline::colormapSetNullSourceAfterDataDoesNotStickBusy()
{
    // SciQLopColorMap::set_data's empty-input path clears an existing source
    // via setDataSource({}) (Speasy sends a "well-formed empty" spectrogram
    // for windows with no samples). onDataChanged() bumps mGeneration before
    // makeJob() can tell there is no data to build a job for; nothing resynced
    // mDisplayedGeneration for that case, so isBusy() reported true forever.
    auto* cm = mPlot->add<QCPColorMap>().get();
    std::vector<double> x = {0, 1, 2};
    std::vector<double> y = {0, 1};
    std::vector<double> z = {1, 2, 3, 4, 5, 6};
    cm->setData(x, y, z);
    QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);

    cm->setDataSource(std::shared_ptr<QCPDataSource2D>{});

    QVERIFY(!cm->pipeline().isBusy());
}

// --- Graph resampler tests ---

void TestPipeline::graphResamplerBinMinMax()
{
    const auto src = oneColumnSource(kTenKeys, { 5, 3, 8, 1, 7, 2, 9, 4, 6, 0 });
    const auto view = viewOf(*src, kTenKeysRange, 2);
    QVERIFY(view);
    QCOMPARE(extremesOf(*view, 0),
             (Pairs { { 3, 5 }, { 8, 8 }, { 1, 1 }, { 7, 7 }, { 2, 2 }, { 9, 9 }, { 4, 4 }, { 0, 6 } }));
}

void TestPipeline::graphResamplerLevel1AndLevel2()
{
    const int N = 200'000;
    std::vector<double> keys(N), vals(N);
    for (int i = 0; i < N; ++i)
    {
        keys[i] = i;
        vals[i] = std::sin(i * 0.01);
    }
    const auto src = oneColumnSource(keys, vals);
    const auto keysAreIn = [](const QCPDataSource& view, const QCPRange& range)
    {
        for (qsizetype i = 0; i < view.size(); ++i)
            if (view.keyAt(i) < range.lower - 1 || view.keyAt(i) > range.upper + 1)
                return false;
        return true;
    };

    // 31 rows per bin: each of the 1600 bins holds several slots.
    const QCPRange wide(50'000, 100'000);
    const auto wideView = viewOf(*src, wide, 400);
    QVERIFY(wideView);
    QCOMPARE(wideView->size(), qsizetype(400 * 4 * 2));
    QVERIFY(keysAreIn(*wideView, wide));

    // 3 rows per bin, 12.5 per pixel: a pair for each slot of 8 rows from row 5000 to row 10000.
    const QCPRange narrow(5'000, 10'000);
    const auto narrowView = viewOf(*src, narrow, 400);
    QVERIFY(narrowView);
    QCOMPARE(narrowView->size(), qsizetype(626 * 2));
    QVERIFY(keysAreIn(*narrowView, narrow));
}

void TestPipeline::graphResamplerL2BinsRawPointsInsideBurst()
{
    // A sample every 10 s over 48 h plus a 20 s burst of 25 samples per ms: the burst holds
    // 500k raw points, which a summary too coarse there made the graph draw all raw.
    std::vector<double> keys;
    for (double t = 0; t < 48 * 3600.0; t += 10.0)
        keys.push_back(t);
    const double burst = 10 * 3600.0;
    for (int ms = 0; ms < 20'000; ++ms)
        keys.insert(keys.end(), 25, burst + ms * 1e-3);
    std::sort(keys.begin(), keys.end());
    std::vector<double> vals(keys.size());
    for (std::size_t i = 0; i < keys.size(); ++i)
        vals[i] = static_cast<double>(i % 1000);
    const auto src = oneColumnSource(std::move(keys), std::move(vals));

    ViewportParams vp;
    vp.keyRange = QCPRange(burst, burst + 20.0);
    vp.plotWidthPx = 1000;
    std::any cache;
    qcp::algo::buildL1Cache(*src, vp, cache);
    const auto* l1 = std::any_cast<qcp::algo::RowSummary>(&cache);
    QVERIFY(l1 != nullptr);
    const auto l2 = qcp::algo::resampleL2Multi(*l1, vp, *src);
    QVERIFY(l2 != nullptr);
    QVERIFY2(l2->size() > 1000, "L2 must be as fine as the view");
    bool found = false;
    const auto range = l2->valueRange(0, found);
    QVERIFY(found);
    QCOMPARE(range.lower, 0.0);
    QCOMPARE(range.upper, 999.0);
}

// A min/max bin used to emit (min, max) whatever order its samples came in. A falling line then
// went up and down inside every bin and looked thicker than a rising one.
template <typename Source, typename ValueAt>
static int rises(const Source& s, ValueAt valueAt)
{
    int count = 0;
    for (int i = 1; i < s.size(); ++i)
        if (valueAt(s, i) > valueAt(s, i - 1))
            ++count;
    return count;
}

void TestPipeline::multiGraphL2FollowsFallingData()
{
    const int N = 1'000'000;
    std::vector<double> keys(N);
    std::vector<std::vector<double>> cols = {std::vector<double>(N), std::vector<double>(N)};
    for (int i = 0; i < N; ++i)
        keys[i] = i, cols[0][i] = -i, cols[1][i] = i;
    QCPSoADataSource<std::vector<double>, std::vector<double>> src(keys, cols);
    const auto falling = [](const QCPDataSource& s, int i) { return s.valueAt(0, i); };
    const auto rising = [](const QCPDataSource& s, int i) { return -s.valueAt(1, i); };

    for (const bool withOrigin : {false, true})
    {
        std::any cache;
        qcp::algo::buildL1Cache(src, ViewportParams{}, cache, withOrigin);
        auto* c = std::any_cast<qcp::algo::RowSummary>(&cache);
        QVERIFY(c != nullptr);
        ViewportParams vp;
        vp.plotWidthPx = 200;
        for (const auto range : {QCPRange(0, N - 1), QCPRange(1000, 1500)})
        {
            vp.keyRange = range;
            const auto l2 = qcp::algo::resampleL2Multi(*c, vp, src);
            QVERIFY(l2 != nullptr);
            QCOMPARE(rises(*l2, falling), 0);
            QCOMPARE(rises(*l2, rising), 0);
        }
    }
}

void TestPipeline::orderPairsByTrendMovesOriginsWithValues()
{
    std::vector<double> values = {5, 6, 3, 4, 1, 2};
    std::vector<qsizetype> origin = {11, 10, 21, 20, 31, 30};
    qcp::algo::orderPairsByTrend(values, origin);
    QCOMPARE(values, (std::vector<double>{6, 5, 4, 3, 2, 1}));
    QCOMPARE(origin, (std::vector<qsizetype>{10, 11, 20, 21, 30, 31}));
}

void TestPipeline::graphResamplerCacheReuse()
{
    const int N = 10000;
    std::vector<double> keys(N), vals(N);
    for (int i = 0; i < N; ++i)
    {
        keys[i] = i;
        vals[i] = std::sin(i * 0.001);
    }
    const auto src = oneColumnSource(keys, vals);

    std::any cache;
    ViewportParams vp;
    vp.keyRange = QCPRange(0, N - 1);
    vp.plotWidthPx = 100;

    qcp::algo::buildL1Cache(*src, vp, cache);
    const auto* l1 = std::any_cast<qcp::algo::RowSummary>(&cache);
    QVERIFY(l1 != nullptr);
    QCOMPARE(l1->rowCount, N);

    // Level 2 from the cache, then a pan: another viewport, same cache.
    vp.keyRange = QCPRange(1000, 5000);
    QVERIFY(qcp::algo::resampleL2Multi(*l1, vp, *src) != nullptr);
    vp.keyRange = QCPRange(2000, 3000);
    QVERIFY(qcp::algo::resampleL2Multi(*l1, vp, *src) != nullptr);
}

void TestPipeline::graphResamplerNaNSkipped()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const auto src = oneColumnSource(kTenKeys, { nan, 3, 8, nan, 7, 2, 9, 4, 6, nan });
    const auto view = viewOf(*src, kTenKeysRange, 2);
    QVERIFY(view);
    // The bin of row 3 has no value at all.
    QCOMPARE(extremesOf(*view, 0),
             (Pairs { { 3, 3 }, { 8, 8 }, { 7, 7 }, { 2, 2 }, { 9, 9 }, { 4, 4 }, { 6, 6 } }));
}

void TestPipeline::graphResamplerEmptyBinsAreLeftOut()
{
    // The same rows twice as wide a view: nothing past 9.
    const auto src = oneColumnSource(kTenKeys, { 5, 3, 8, 1, 7, 2, 9, 4, 6, 0 });
    const auto view = viewOf(*src, QCPRange(0, 18), 2); // bins 2.25 wide
    QVERIFY(view);
    QVERIFY(view->size() > 0);
    QVERIFY(view->size() <= 2 * 5);
    for (qsizetype i = 0; i < view->size(); ++i)
    {
        QVERIFY(view->keyAt(i) <= 5 * 2.25);
        QVERIFY(!std::isnan(view->valueAt(0, i)));
    }
}

void TestPipeline::multiGraphLineCacheRebuiltOnQueuedZoomWithBigData()
{
    // Driven the way real interaction drives it: several range changes fired in quick
    // succession, each via rpQueuedReplot (what QCPAxisRect::wheelEvent/mouseMoveEvent use),
    // with only one event-loop pump at the end -- not one synchronous replot per step.
    auto* g = mPlot->add<QCPGraph>().get();

    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 1);

    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);

    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    g->setDataSource(source);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL2Result);

    const int fullRangeRecordings = g->mCore.recordingCount();
    QVERIFY(fullRangeRecordings > 0);

    double lo = 0, hi = N - 1;
    for (int i = 0; i < 6; ++i) {
        double width = (hi - lo) * 0.5;
        double center = (hi + lo) / 2.0;
        lo = center - width / 2.0;
        hi = center + width / 2.0;
        mPlot->xAxis->setRange(lo, hi);
        mPlot->replot(QCustomPlot::rpQueuedReplot);
    }
    QCoreApplication::processEvents();
    QTest::qWait(50);
    QCoreApplication::processEvents();

    const int zoomedInRecordings = g->mCore.recordingCount();
    QVERIFY2(zoomedInRecordings > fullRangeRecordings,
             "queued zoom-in did not record fresh lines");

    mPlot->xAxis->setRange(0, N - 1);
    mPlot->replot(QCustomPlot::rpQueuedReplot);
    QCoreApplication::processEvents();
    QTest::qWait(50);
    QCoreApplication::processEvents();

    QVERIFY2(g->mCore.recordingCount() > zoomedInRecordings,
             "queued zoom-out did not record fresh lines");
}

void TestPipeline::multiGraphLargeToSmallDataFallback()
{
    // When a graph that previously had a large dataset (with resampling transform)
    // receives a smaller dataset, the transform should be cleared so the raw
    // data source is used directly — no nullptr result, no blank rendering.
    auto* g = mPlot->add<QCPGraph>().get();

    // Install the resampling transform (simulates prior large-data assignment)
    g->pipeline().setTransform(TransformKind::ViewportDependent,
        [](const QCPDataSource& src, const ViewportParams& vp, std::any& cache)
            -> std::shared_ptr<QCPDataSource> {
            return qcp::algo::buildL1Cache(src, vp, cache);
        });
    QVERIFY(g->pipeline().hasTransform());

    // Assign small data — transform should be cleared
    g->setData(std::vector<double>{1, 2, 3}, std::vector<double>{4, 5, 6});

    // Transform is removed; pipeline passes through raw data source
    QVERIFY(!g->pipeline().hasTransform());

    // result() returns the raw source directly (no transform = passthrough)
    auto* result = g->pipeline().result();
    QVERIFY(result);
    QCOMPARE(result->size(), 3);

    // draw() should render normally and not crash
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 7);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY(g->dataSource());
    QCOMPARE(g->dataSource()->size(), 3);
}

void TestPipeline::graphResamplerBinMinMaxKeyPositions()
{
    // A pair stands at the centre and at the upper edge of its bin.
    const auto view = viewOf(*oneColumnSource(kTenKeys, kTenKeys), kTenKeysRange, 2);
    QVERIFY(view);
    QCOMPARE(view->size(), qsizetype(16));
    for (int bin = 0; bin < 8; ++bin)
    {
        QCOMPARE(view->keyAt(2 * bin), (bin + 0.5) * 1.125);
        QCOMPARE(view->keyAt(2 * bin + 1), (bin + 1) * 1.125);
    }
}

void TestPipeline::graphResamplerZeroWidthView()
{
    // A plot without a width divided by zero.
    std::vector<double> keys(5000);
    std::iota(keys.begin(), keys.end(), 0.0);
    const auto view = viewOf(*oneColumnSource(keys, keys), QCPRange(0, 4999), 0);
    QVERIFY(view);
    QVERIFY(view->size() > 0);
    for (qsizetype i = 0; i < view->size(); ++i)
        QVERIFY(std::isfinite(view->keyAt(i)));
}

void TestPipeline::graphResamplerNonFiniteKeysSkipped()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const auto src = oneColumnSource({ 0, 1, nan, 3, 4, 5, inf, 7, 8, 9 },
                                     { 5, 3, 80, 1, 7, 2, 90, 4, 6, 0 });
    const auto view = viewOf(*src, kTenKeysRange, 2);
    QVERIFY(view);
    QCOMPARE(extremesOf(*view, 0),
             (Pairs { { 3, 5 }, { 1, 1 }, { 7, 7 }, { 2, 2 }, { 4, 4 }, { 0, 6 } }));
}

// --- Multi-column resampler tests ---

void TestPipeline::multiGraphBinMinMaxMulti()
{
    const QCPSoADataSource<std::vector<double>, std::vector<double>> src(
        kTenKeys, { { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100 },
                    { 100, 90, 80, 70, 60, 50, 40, 30, 20, 10 },
                    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } });
    const auto view = viewOf(src, kTenKeysRange, 2);
    QVERIFY(view);
    QCOMPARE(view->columnCount(), 3);
    QCOMPARE(view->size(), qsizetype(16));
    QCOMPARE(extremesOf(*view, 0), (Pairs { { 10, 20 }, { 30, 30 }, { 40, 40 }, { 50, 50 },
                                            { 60, 60 }, { 70, 70 }, { 80, 80 }, { 90, 100 } }));
    QCOMPARE(extremesOf(*view, 1), (Pairs { { 90, 100 }, { 80, 80 }, { 70, 70 }, { 60, 60 },
                                            { 50, 50 }, { 40, 40 }, { 30, 30 }, { 10, 20 } }));
    QCOMPARE(extremesOf(*view, 2), Pairs(8, { 1, 1 }));
}

void TestPipeline::multiGraphBinMinMaxMultiNaN()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const QCPSoADataSource<std::vector<double>, std::vector<double>> src(
        kTenKeys, { { 10, nan, 30, 40, 50, 60, 70, 80, 90, 100 }, kTenKeys });
    const auto view = viewOf(src, kTenKeysRange, 2);
    QVERIFY(view);
    // The NaN of row 1 is skipped in column 0 and touches no other column.
    QCOMPARE(extremesOf(*view, 0).front(), std::pair(10.0, 10.0));
    QCOMPARE(extremesOf(*view, 1).front(), std::pair(0.0, 1.0));
}

void TestPipeline::multiGraphParallelSummaryMatchesSingleThreaded()
{
    const int N = 1'100'000;
    const int cols = 3;
    std::vector<double> keys(N);
    std::vector<std::vector<double>> valueCols(cols, std::vector<double>(N));
    for (int i = 0; i < N; ++i) {
        keys[i] = static_cast<double>(i);
        for (int c = 0; c < cols; ++c)
            valueCols[c][i] = std::sin(i * 0.01 + c);
    }
    const QCPSoADataSource<std::vector<double>, std::vector<double>> src(keys, valueCols);

    const auto parallel = qcp::algo::summarize(src, QCPScale(), false);
    auto single = qcp::algo::unfilledSummary(src, QCPScale(), false);
    qcp::algo::summarizeSlots(single, src, { 0, single.slotCount() });

    QCOMPARE(parallel.firstKeys, single.firstKeys);
    QCOMPARE(parallel.lastKeys, single.lastKeys);
    QCOMPARE(parallel.gapRatios, single.gapRatios);
    for (std::size_t c = 0; c < std::size_t(cols); ++c)
    {
        QCOMPARE(parallel.columns[c].minima, single.columns[c].minima);
        QCOMPARE(parallel.columns[c].maxima, single.columns[c].maxima);
    }
}

// --- L2 lazy rebuild tests ---

void TestPipeline::multiGraphL2RebuildDeferredToDraw()
{
    // Verify that changing the viewport does NOT immediately rebuild L2,
    // but that L2 IS rebuilt when draw() runs (via replot).
    auto* g = mPlot->add<QCPGraph>().get();
    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 1);

    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    g->setDataSource(source);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    // Wait for L1 build
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL1Cache);
    QVERIFY(g->mL2Result);

    auto oldL2 = g->mL2Result;

    // Change viewport — L2 should NOT be rebuilt yet
    mPlot->xAxis->setRange(0, N / 2);
    QVERIFY(!g->binsFitTheView(0.0));
    QCOMPARE(g->mL2Result, oldL2); // still the old L2

    // Now replot — draw() should rebuild L2
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->binsFitTheView(0.0));
    QVERIFY(g->mL2Result);
    QVERIFY(g->mL2Result != oldL2); // rebuilt with new viewport
}

void TestPipeline::multiGraphL2CoalescesMultipleViewportChanges()
{
    // Simulate rapid pan: many range changes, one replot.
    // L2 should only be built once (at draw time), not per range change.
    auto* g = mPlot->add<QCPGraph>().get();
    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 1);

    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    g->setDataSource(source);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL2Result);

    auto oldL2 = g->mL2Result;

    // Simulate 10 rapid viewport changes (like 10 mouse move events during pan)
    for (int i = 0; i < 10; ++i)
    {
        double offset = i * 1000.0;
        mPlot->xAxis->setRange(offset, offset + N / 2);
    }

    // L2 should still be the old one — not yet rebuilt
    QVERIFY(!g->binsFitTheView(0.0));
    QCOMPARE(g->mL2Result, oldL2);

    // Single replot rebuilds L2 once with the final viewport
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->binsFitTheView(0.0));
    QVERIFY(g->mL2Result != oldL2);
}

void TestPipeline::multiGraphL2DirtyAfterL1Ready()
{
    // When L1 finishes, L2 is not built inline: the next frame does it.
    auto* g = mPlot->add<QCPGraph>().get();
    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 1);

    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);

    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    g->setDataSource(source);

    // Before L1 finishes: no L1 cache, no L2
    QVERIFY(!g->mL1Cache);
    QVERIFY(!g->mL2Result);

    // Wait for L1
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    // Process the queued replot from onL1Ready
    QCoreApplication::processEvents();

    // After L1 delivery: L1 cache exists, and the queued replot should have built L2
    QVERIFY(g->mL1Cache);
    QVERIFY(g->mL2Result);
    QVERIFY(g->binsFitTheView(0.0));
}

// --- Histogram binner tests ---

void TestPipeline::bin2dBasicCounts()
{
    std::vector<double> keys = {0.25, 0.25, 0.75, 0.75};
    std::vector<double> vals = {0.25, 0.75, 0.25, 0.75};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 2, 2);
    QVERIFY(result);
    QCOMPARE(result->keySize(), 2);
    QCOMPARE(result->valueSize(), 2);
    QCOMPARE(result->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QCOMPARE(result->cell(QCP::CellIndex { 1, 0 }), 1.0);
    QCOMPARE(result->cell(QCP::CellIndex { 0, 1 }), 1.0);
    QCOMPARE(result->cell(QCP::CellIndex { 1, 1 }), 1.0);
    delete result;
}

void TestPipeline::bin2dNaNSkipped()
{
    std::vector<double> keys = {0.5, std::nan(""), 0.5};
    std::vector<double> vals = {0.5, 0.5, std::nan("")};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 1, 1);
    QVERIFY(result);
    QCOMPARE(result->cell(QCP::CellIndex { 0, 0 }), 1.0);
    delete result;
}

void TestPipeline::bin2dEmptyInput()
{
    std::vector<double> keys, vals;
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 10, 10);
    QVERIFY(!result);
}

void TestPipeline::bin2dSingleBin()
{
    std::vector<double> keys = {1.0, 1.0, 1.0};
    std::vector<double> vals = {2.0, 2.0, 2.0};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 1, 1);
    QVERIFY(result);
    QCOMPARE(result->cell(QCP::CellIndex { 0, 0 }), 3.0);
    delete result;
}

// Histogram input is scattered, NOT sorted by key. The bin range must be the
// true min/max of the keys, not the first/last sample. Here the min (1.0) and
// max (9.0) are interior; the endpoints are both 2.0.
void TestPipeline::bin2dUnsortedKeyRange()
{
    std::vector<double> keys = {2.0, 1.0, 9.0, 2.0};
    std::vector<double> vals = {0.0, 0.0, 0.0, 0.0};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 4, 1);
    QVERIFY(result);

    // The grid must span the real key extent [1, 9], not the endpoints [2, 2].
    QCOMPARE(result->keyRange().lower, 1.0);
    QCOMPARE(result->keyRange().upper, 9.0);

    // With binWidth = 8/4 = 2: keys 2,1,2 fall in column 0, key 9 clamps to 3.
    QCOMPARE(result->cell(QCP::CellIndex { 0, 0 }), 3.0);
    QCOMPARE(result->cell(QCP::CellIndex { 1, 0 }), 0.0);
    QCOMPARE(result->cell(QCP::CellIndex { 2, 0 }), 0.0);
    QCOMPARE(result->cell(QCP::CellIndex { 3, 0 }), 1.0);
    delete result;
}

// A non-finite sample at the first/last key position must not poison the range.
// The finite points must still bin against the finite min/max.
void TestPipeline::bin2dNaNAtKeyEndpoint()
{
    const double nan = std::nan("");
    std::vector<double> keys = {nan, 2.0, 6.0, nan};
    std::vector<double> vals = {1.0, 0.0, 0.0, 1.0};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 2, 1);
    QVERIFY(result);

    // Range derives only from finite keys: [2, 6].
    QCOMPARE(result->keyRange().lower, 2.0);
    QCOMPARE(result->keyRange().upper, 6.0);

    // binWidth = 4/2 = 2: key 2 -> col 0, key 6 -> clamps to col 1. NaN dropped.
    QCOMPARE(result->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QCOMPARE(result->cell(QCP::CellIndex { 1, 0 }), 1.0);
    delete result;
}

// All keys non-finite: no finite sample to bin, so no grid.
void TestPipeline::bin2dAllNaNNoGrid()
{
    const double nan = std::nan("");
    std::vector<double> keys = {nan, nan, nan};
    std::vector<double> vals = {1.0, 2.0, 3.0};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 4, 4);
    QVERIFY(!result);
}

// Log key binning: bin edges are evenly spaced in log space, so a decade of
// keys lands one-per-bin instead of all piling into the first linear bin.
void TestPipeline::bin2dLogKeyBinning()
{
    std::vector<double> keys = {1.0, 10.0, 100.0, 1000.0};
    std::vector<double> vals = {5.0, 5.0, 5.0, 5.0};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    // keyLog = true, valueLog = false
    auto* result = qcp::algo::bin2d(*src, 3, 1, QCPScale::log(), QCPScale());
    QVERIFY(result);

    // Grid keeps the linear coordinate extent [1, 1000]; the renderer's
    // uniform-pixel stretch turns these log-spaced cells into log positions.
    QCOMPARE(result->keyRange().lower, 1.0);
    QCOMPARE(result->keyRange().upper, 1000.0);

    // log10 range [0, 3], width/3 per bin: 1->bin0, 10->bin1, 100->bin2,
    // 1000 (log 3) clamps to bin2.
    QCOMPARE(result->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QCOMPARE(result->cell(QCP::CellIndex { 1, 0 }), 1.0);
    QCOMPARE(result->cell(QCP::CellIndex { 2, 0 }), 2.0);
    delete result;
}

// On a log axis, non-positive keys can't be placed and are dropped like NaN;
// the range derives from the positive keys only.
void TestPipeline::bin2dLogDropsNonPositive()
{
    std::vector<double> keys = {-5.0, 1.0, 10.0, 100.0};
    std::vector<double> vals = {5.0, 5.0, 5.0, 5.0};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 2, 1, QCPScale::log(), QCPScale());
    QVERIFY(result);

    // -5 dropped: range is the positive extent [1, 100].
    QCOMPARE(result->keyRange().lower, 1.0);
    QCOMPARE(result->keyRange().upper, 100.0);

    // log10 range [0, 2], width/2 per bin: 1->bin0, 10->bin1, 100->clamp bin1.
    QCOMPARE(result->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QCOMPARE(result->cell(QCP::CellIndex { 1, 0 }), 2.0);
    delete result;
}

// All keys non-positive on a log axis: nothing to bin, so no grid.
void TestPipeline::bin2dLogAllNonPositiveNoGrid()
{
    std::vector<double> keys = {-1.0, -2.0, 0.0};
    std::vector<double> vals = {1.0, 2.0, 3.0};
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(vals));
    auto* result = qcp::algo::bin2d(*src, 4, 4, QCPScale::log(), QCPScale());
    QVERIFY(!result);
}

// --- QCPHistogram2D tests ---

// Axis auto-scaling asks the plottable for its key range. Histogram keys are
// scattered, not sorted, so it must report the true min/max, not first/last.
void TestPipeline::histogram2dKeyRangeUnsorted()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    std::vector<double> keys = {5.0, 1.0, 9.0, 2.0}; // front=5, back=2; min=1, max=9
    std::vector<double> vals = {0.0, 0.0, 0.0, 0.0};
    hist->setData(std::move(keys), std::move(vals));

    bool found = false;
    QCPRange kr = hist->getKeyRange(found);
    QVERIFY(found);
    QCOMPARE(kr.lower, 1.0);
    QCOMPARE(kr.upper, 9.0);
}

void TestPipeline::histogram2dValueRangeRestrictedUnsortedKeys()
{
    // Histogram keys are scattered: a key-restricted value range must NOT use
    // the sorted-keys binary-search window (that's only valid for graphs).
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    std::vector<double> keys = {5.0, 1.0, 9.0, 2.0, 7.0};
    std::vector<double> vals = {50.0, 10.0, 90.0, 20.0, 70.0};
    hist->setData(std::move(keys), std::move(vals));

    bool found = false;
    QCPRange vr = hist->getValueRange(found, QCP::sdBoth, QCPRange(1.5, 6.0));
    QVERIFY(found);
    QCOMPARE(vr.lower, 20.0); // keys 5.0 and 2.0 are inside [1.5, 6.0]
    QCOMPARE(vr.upper, 50.0);
}

void TestPipeline::histogram2dSelectTestReflectsNewData()
{
    // Bounds used by selectTest are memoized per data generation: a data
    // change must invalidate the cache, not keep answering for the old data.
    mPlot->xAxis->setRange(0, 100);
    mPlot->yAxis->setRange(0, 100);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setData(std::vector<double>{10.0, 20.0}, std::vector<double>{10.0, 20.0});

    const QPointF inside_old(mPlot->xAxis->coordToPixel(15.0),
                             mPlot->yAxis->coordToPixel(15.0));
    QVERIFY(hist->selectTest(inside_old, false) >= 0);
    QVERIFY(hist->selectTest(inside_old, false) >= 0); // cached round

    hist->setData(std::vector<double>{60.0, 80.0}, std::vector<double>{60.0, 80.0});
    const QPointF inside_new(mPlot->xAxis->coordToPixel(70.0),
                             mPlot->yAxis->coordToPixel(70.0));
    QVERIFY(hist->selectTest(inside_old, false) < 0);  // stale cache would say yes
    QVERIFY(hist->selectTest(inside_new, false) >= 0);
}

void TestPipeline::histogram2dRefusesASourceOfTwoColumns()
{
    using Numbers = std::vector<double>;
    using Source = QCPSoADataSource<Numbers, Numbers>;
    auto* histogram = mPlot->add<QCPHistogram2D>().get();
    histogram->setData(Numbers { 1, 2 }, Numbers { 3, 4 });
    test_misuse::Scoped misuse;
    histogram->setDataSource(std::make_shared<Source>(Numbers { 5 }, std::vector { Numbers { 6 }, Numbers { 7 } }));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    // An empty one too: it can grow while the histogram shows it.
    histogram->setDataSource(std::make_shared<QCPGrowableDataSource>(Numbers {}, std::vector<Numbers>(2)));
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(histogram->dataSource().size(), 2); // as it was
}

void TestPipeline::histogram2dPipelineBins()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    std::vector<double> keys, vals;
    for (int i = 0; i < 1000; ++i) {
        keys.push_back(i * 0.01);
        vals.push_back(std::sin(i * 0.01));
    }
    hist->setBins(QCP::GridSize { 10, 20 });
    hist->setData(std::move(keys), std::move(vals));

    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));

    auto* result = hist->pipeline().result();
    QVERIFY(result);
    QCOMPARE(result->keySize(), 10);
    QCOMPARE(result->valueSize(), 20);
}

void TestPipeline::histogram2dBinCountsDefaultAndSettable()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    QCOMPARE(hist->keyBins(), 100);
    QCOMPARE(hist->valueBins(), 100);
    QCOMPARE(hist->normalization(), QCP::HistogramNormalization::Count);
    hist->setBins(QCP::GridSize { 3, 4 });
    QCOMPARE(hist->keyBins(), 3);
    QCOMPARE(hist->valueBins(), 4);
}

void TestPipeline::histogram2dSaysReady()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 4, 4 });
    QSignalSpy ready(hist, &QCPHistogram2D::histogramReady);
    std::vector<double> keys = {0.5, 1.5, 2.5, 3.5};
    std::vector<double> vals = {0.5, 1.5, 2.5, 3.5};
    hist->setData(std::move(keys), std::move(vals));
    QVERIFY(ready.wait(2000));
    QCOMPARE(ready.count(), 1); // one binning, one signal
}

void TestPipeline::dataCommittedNotForAPan()
{
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 1);
    auto* cm = mPlot->add<QCPColorMap>().get();
    QSignalSpy committedCm(cm, &QCPPlottable::dataCommitted);
    cm->setData(std::vector<double>{0, 1, 2}, std::vector<double>{0, 1},
                std::vector<double>{1, 2, 3, 4, 5, 6});
    QTRY_COMPARE_WITH_TIMEOUT(committedCm.count(), 1, 2000);

    QSignalSpy finishedCm(&cm->pipeline(), &QCPColormapPipeline::finished);
    mPlot->xAxis->setRange(0, 1);
    QTRY_VERIFY_WITH_TIMEOUT(finishedCm.count() >= 1, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
    QCOMPARE(committedCm.count(), 1);
    mPlot->removePlottable(QCPHandle<QCPPlottable>(cm));

    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 4, 4 });
    QSignalSpy committedHist(hist, &QCPPlottable::dataCommitted);
    std::vector<double> keys = {0.5, 1.5, 2.5, 3.5};
    std::vector<double> vals = {0.5, 1.5, 2.5, 3.5};
    hist->setData(std::move(keys), std::move(vals));
    QTRY_COMPARE_WITH_TIMEOUT(committedHist.count(), 1, 2000);

    QSignalSpy finishedHist(&hist->pipeline(), &QCPHistogramPipeline::finished);
    mPlot->xAxis->setScale(QCPScale::log());
    QTRY_VERIFY_WITH_TIMEOUT(finishedHist.count() >= 1, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!hist->pipeline().isBusy(), 2000);
    QTest::qWait(100);
    QCOMPARE(committedHist.count(), 1);

    QSignalSpy finishedBins(&hist->pipeline(), &QCPHistogramPipeline::finished);
    hist->setBins(QCP::GridSize { 4, 2 });
    QTRY_VERIFY_WITH_TIMEOUT(finishedBins.count() >= 1, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!hist->pipeline().isBusy(), 2000);
    QTest::qWait(100);
    QCOMPARE(committedHist.count(), 1);
}

void TestPipeline::histogram2dBinsFollowALogKeyAxis()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 3, 1 });
    mPlot->xAxis->setScale(QCPScale::log());

    std::vector<double> keys = {1.0, 10.0, 100.0, 1000.0};
    std::vector<double> vals = {5.0, 5.0, 5.0, 5.0};
    hist->setData(std::move(keys), std::move(vals));

    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));

    auto* data = hist->pipeline().result();
    QVERIFY(data);
    // Log key bins spread the decade one-per-bin (vs all in bin 0 if linear).
    QCOMPARE(data->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QCOMPARE(data->cell(QCP::CellIndex { 1, 0 }), 1.0);
    QCOMPARE(data->cell(QCP::CellIndex { 2, 0 }), 2.0);
}

// One normalization rule for both histograms: the same sample, the same enum, the same meaning.
void TestPipeline::bothHistogramsShareTheNormalization()
{
    // 100 samples: keys alternate 0.5/1.5, values 1.0 for the first 50 and 3.0 for the rest.
    std::vector<double> keys(100), vals(100);
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        keys[i] = i % 2 ? 1.5 : 0.5;
        vals[i] = i < 50 ? 1.0 : 3.0;
    }

    auto* hist2d = mPlot->add<QCPHistogram2D>().get();
    hist2d->setBins(QCP::GridSize { 2, 2 });
    hist2d->setData(keys, vals);
    QSignalSpy ready2d(hist2d, &QCPHistogram2D::histogramReady);
    QVERIFY(ready2d.wait(2000));
    // Keys 0.5..1.5 in two bins, values 1..3 in two: 25 per cell, cell area 0.5 * 1.
    QVERIFY(hist2d->shown());
    QCOMPARE(hist2d->shown()->cell(QCP::CellIndex { 0, 0 }), 25.0);
    hist2d->setNormalization(QCP::HistogramNormalization::Probability);
    QCOMPARE(hist2d->shown()->cell(QCP::CellIndex { 0, 0 }), 0.25);
    hist2d->setNormalization(QCP::HistogramNormalization::Density);
    QCOMPARE(hist2d->shown()->cell(QCP::CellIndex { 0, 0 }), 0.5);

    auto* hist1d = mPlot->add<QCPHistogram>().get();
    hist1d->setBins(2);
    QSignalSpy ready1d(hist1d, &QCPHistogram::histogramReady);
    // The 1-D histogram bins its value columns: the samples are the keys of the 2-D sample.
    std::vector<double> index(keys.size());
    for (std::size_t i = 0; i < index.size(); ++i)
        index[i] = double(i);
    hist1d->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        index, std::vector<std::vector<double>> { keys }));
    QTRY_COMPARE_WITH_TIMEOUT(hist1d->histogram() ? hist1d->histogram()->heights[0] : std::vector<double>(),
                              (std::vector<double> { 50, 50 }), 5000);
    hist1d->setNormalization(QCP::HistogramNormalization::Probability);
    QTRY_COMPARE_WITH_TIMEOUT(hist1d->histogram()->heights[0], (std::vector<double> { 0.5, 0.5 }), 5000);
    hist1d->setNormalization(QCP::HistogramNormalization::Density);
    QTRY_COMPARE_WITH_TIMEOUT(hist1d->histogram()->heights[0], (std::vector<double> { 1, 1 }), 5000);
}

// The core of "changing the scale changes the look": toggling the key axis
// between linear and log after data is set must re-bin, since the renderer can
// only stretch cells uniformly and cannot redistribute them itself.
void TestPipeline::histogram2dAxisScaleTogglesRebinning()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 3, 1 });
    std::vector<double> keys = {1.0, 10.0, 100.0, 1000.0};
    std::vector<double> vals = {5.0, 5.0, 5.0, 5.0};
    hist->setData(std::move(keys), std::move(vals));

    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    auto* lin = hist->pipeline().result();
    QVERIFY(lin);
    // Linear range [1, 1000], binWidth 333: 1/10/100 -> bin 0, 1000 -> bin 2.
    QCOMPARE(lin->cell(QCP::CellIndex { 0, 0 }), 3.0);
    QCOMPARE(lin->cell(QCP::CellIndex { 2, 0 }), 1.0);

    // Toggle the key axis to log -> the histogram must re-bin in log space.
    QSignalSpy spy2(&hist->pipeline(), &QCPHistogramPipeline::finished);
    mPlot->xAxis->setScale(QCPScale::log());
    QVERIFY(spy2.wait(2000));
    auto* log = hist->pipeline().result();
    QVERIFY(log);
    // log10 range [0, 3]: 1->0, 10->1, 100->2, 1000 clamps to 2.
    QCOMPARE(log->cell(QCP::CellIndex { 0, 0 }), 1.0);
    QCOMPARE(log->cell(QCP::CellIndex { 1, 0 }), 1.0);
    QCOMPARE(log->cell(QCP::CellIndex { 2, 0 }), 2.0);
}

namespace
{
// Four samples a decade apart, in 3 bins: linear puts 3 in bin 0, log spreads them.
QCPHistogram2D* decadeHistogram(QCustomPlot* plot, bool alongKeys)
{
    auto* hist = plot->add<QCPHistogram2D>().get();
    std::vector<double> decades = { 1.0, 10.0, 100.0, 1000.0 };
    std::vector<double> flat(4, 5.0);
    hist->setBins(QCP::GridSize { alongKeys ? 3 : 1, alongKeys ? 1 : 3 });
    if (alongKeys)
        hist->setData(std::move(decades), std::move(flat));
    else
        hist->setData(std::move(flat), std::move(decades));
    return hist;
}

bool spreadOverDecades(const QCPColorMapData* data, bool alongKeys)
{
    const auto cell = [&](int i) { return alongKeys ? data->cell(QCP::CellIndex { i, 0 }) : data->cell(QCP::CellIndex { 0, i }); };
    return data && cell(0) == 1.0 && cell(1) == 1.0 && cell(2) == 2.0;
}
} // namespace

// Moving onto an axis that is already log sends no scaleChanged: draw() notices the scale.
void TestPipeline::histogram2dRebinsForTheScaleOfANewKeyAxis()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    QVERIFY(!spreadOverDecades(hist->pipeline().result(), true));
    mPlot->xAxis2->setScale(QCPScale::log());
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(spreadOverDecades(hist->pipeline().result(), true), 2000);
}

void TestPipeline::histogram2dRebinsForTheScaleOfANewValueAxis()
{
    auto* hist = decadeHistogram(mPlot, false);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    QVERIFY(!spreadOverDecades(hist->pipeline().result(), false));
    mPlot->yAxis2->setScale(QCPScale::log());
    hist->setValueAxis(QCPHandle<QCPAxis>(mPlot->yAxis2));
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(spreadOverDecades(hist->pipeline().result(), false), 2000);
}

// No draw is asked for: a scale change that leaves the range alone does not replot.
void TestPipeline::histogram2dRebinsForANewKeyAxisScaleWithoutADraw()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setRange(1, 1000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(50);
    mPlot->xAxis2->setScale(QCPScale::log());
    QTRY_VERIFY_WITH_TIMEOUT(spreadOverDecades(hist->pipeline().result(), true), 2000);
}

void TestPipeline::histogram2dRebinsForANewValueAxisScaleWithoutADraw()
{
    auto* hist = decadeHistogram(mPlot, false);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    hist->setValueAxis(QCPHandle<QCPAxis>(mPlot->yAxis2));
    mPlot->yAxis2->setRange(1, 1000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(50);
    mPlot->yAxis2->setScale(QCPScale::log());
    QTRY_VERIFY_WITH_TIMEOUT(spreadOverDecades(hist->pipeline().result(), false), 2000);
}

// The axis the histogram left is someone else's now: toggling its scale must not re-bin.
void TestPipeline::histogram2dIgnoresTheScaleOfTheKeyAxisItLeft()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    QSignalSpy busy(&hist->pipeline(), &QCPHistogramPipeline::busyChanged);
    mPlot->xAxis->setScale(QCPScale::log());
    QCOMPARE(busy.count(), 0);
}

void TestPipeline::histogram2dIgnoresTheScaleOfTheValueAxisItLeft()
{
    auto* hist = decadeHistogram(mPlot, false);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    hist->setValueAxis(QCPHandle<QCPAxis>(mPlot->yAxis2));
    QSignalSpy busy(&hist->pipeline(), &QCPHistogramPipeline::busyChanged);
    mPlot->yAxis->setScale(QCPScale::log());
    QCOMPARE(busy.count(), 0);
}

// Bins land in the background, after the replot that asked for them: they repaint on their own.
void TestPipeline::histogram2dNewBinsAreRepaintedWhenTheyLand()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    QTest::qWait(20);
    QSignalSpy replotted(mPlot, &QCustomPlot::afterReplot);
    hist->setData(std::vector<double>{1.0, 2.0}, std::vector<double>{5.0, 5.0});
    QVERIFY(finished.wait(2000));
    QTRY_VERIFY_WITH_TIMEOUT(replotted.count() > 0, 2000);
}

// Nothing may emit during a paint: the re-bin draw() asks for runs from the event loop.
void TestPipeline::histogram2dRebinForANewScaleEmitsNothingDuringPaint()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setScale(QCPScale::log());
    QSignalSpy busy(&hist->pipeline(), &QCPHistogramPipeline::busyChanged);
    mPlot->replot();
    QCOMPARE(busy.count(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(spreadOverDecades(hist->pipeline().result(), true), 2000);
}

// Export does not pump the event loop: the re-bin started by the scale change cannot land.
void TestPipeline::histogram2dExportRightAfterAScaleChangeShowsTheNewBins()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    mPlot->xAxis->setScale(QCPScale::log());
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(spreadOverDecades(hist->pipeline().result(), true));
}

void TestPipeline::histogram2dExportRightAfterANewAxisShowsItsScale()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setScale(QCPScale::log());
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(spreadOverDecades(hist->pipeline().result(), true));
}

// The export re-binned for the new scale: the re-bin queued by the paint before it is moot.
void TestPipeline::histogram2dQueuedRebinIsDroppedAfterAnExportRebinned()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    {
        const QSignalBlocker noSignal(mPlot->xAxis2); // only the paint notices the new scale
        mPlot->xAxis2->setScale(QCPScale::log());
    }
    mPlot->replot(); // queues the re-bin
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QSignalSpy busy(&hist->pipeline(), &QCPHistogramPipeline::busyChanged);
    QTest::qWait(100);
    QCOMPARE(busy.count(), 0);
    QVERIFY(spreadOverDecades(hist->pipeline().result(), true));
}

namespace
{
// Four keys a decade apart, all at value 5. Reads off the GUI thread wait for the gate, so a
// background job can be held while an export bins synchronously.
class GatedDecadeSource final : public QCPDataSource
{
public:
    explicit GatedDecadeSource(std::shared_ptr<std::atomic<bool>> open) : mOpen(std::move(open)) {}
    int columnCount() const override { return 1; }
    qsizetype size() const override { return 4; }
    double keyAt(qsizetype i) const override
    {
        if (QThread::currentThread() != qApp->thread())
            while (!mOpen->load()) QThread::msleep(1);
        return std::pow(10.0, i);
    }
    double valueAt(int, qsizetype) const override { return 5.0; }
    QCPRange keyRange(bool& found, QCP::SignDomain) const override { found = true; return {1, 1000}; }
    QCPRange valueRange(int, bool& found, QCP::SignDomain, const QCPRange&) const override
    {
        found = true;
        return {5, 5};
    }
    qsizetype findBegin(double, bool) const override { return 0; }
    qsizetype findEnd(double, bool) const override { return 4; }

private:
    std::shared_ptr<std::atomic<bool>> mOpen;
};
} // namespace

// An export bins for the new scale at once; a job started before it, in the old scale, must not
// replace that result when it lands.
void TestPipeline::histogram2dExportResultIsNotReplacedByAnOlderJob()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 3, 1 });
    auto open = std::make_shared<std::atomic<bool>>(false);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    hist->setDataSource(std::make_shared<GatedDecadeSource>(open));
    mPlot->xAxis2->setScale(QCPScale::log()); // already log: no re-bin is queued
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(spreadOverDecades(hist->pipeline().result(), true));
    open->store(true);
    QTest::qWait(200);
    QVERIFY(spreadOverDecades(hist->pipeline().result(), true));
}

// An export while a bin job runs drops that job's result: it must announce the data itself,
// exactly once, and later scale or bin changes must not announce it again.
void TestPipeline::histogram2dExportAnnouncesDataOnce()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 3, 1 });
    auto open = std::make_shared<std::atomic<bool>>(false);
    const auto release = qScopeGuard([&] { open->store(true); });
    QSignalSpy committed(hist, &QCPPlottable::dataCommitted);
    hist->setDataSource(std::make_shared<GatedDecadeSource>(open));
    QTRY_VERIFY_WITH_TIMEOUT(hist->pipeline().isBusy(), 2000);

    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(committed.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(committed.count(), 1, 2000);

    open->store(true);
    QTest::qWait(200);
    QCOMPARE(committed.count(), 1);

    QSignalSpy finishedScale(&hist->pipeline(), &QCPHistogramPipeline::finished);
    mPlot->xAxis->setScale(QCPScale::log());
    QTRY_VERIFY_WITH_TIMEOUT(finishedScale.count() >= 1, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!hist->pipeline().isBusy(), 2000);
    QTest::qWait(100);
    QCOMPARE(committed.count(), 1);

    QSignalSpy finishedBins(&hist->pipeline(), &QCPHistogramPipeline::finished);
    hist->setBins(QCP::GridSize { 4, 1 });
    QTRY_VERIFY_WITH_TIMEOUT(finishedBins.count() >= 1, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!hist->pipeline().isBusy(), 2000);
    QTest::qWait(100);
    QCOMPARE(committed.count(), 1);
}

// Nothing finite bins to no cells: draw() must not take that for "not binned yet" and loop.
void TestPipeline::histogram2dWithNothingFiniteBinsOnce()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    // A layer whose plottables all have nothing to show is not drawn: give it one that has.
    mPlot->addGraph()->setData(QVector<double>{0, 1}, QVector<double>{0, 1});
    const double nan = std::numeric_limits<double>::quiet_NaN();
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    hist->setData(std::vector<double>(10, nan), std::vector<double>(10, nan));
    QVERIFY(finished.wait(2000));
    for (int i = 0; i < 20; ++i)
    {
        mPlot->replot();
        QTest::qWait(10);
    }
    QVERIFY2(finished.count() <= 2, qPrintable(QString::number(finished.count())));
    QVERIFY(hist->pipeline().result()->isEmpty());
}

// The pipeline keeps its previous result when a job returns none: old cells would stay.
void TestPipeline::histogram2dDataWithNothingFiniteClearsTheOldCells()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    QVERIFY(hist->pipeline().result());
    const double nan = std::numeric_limits<double>::quiet_NaN();
    hist->setData(std::vector<double>(4, nan), std::vector<double>(4, nan));
    QVERIFY(finished.wait(2000));
    const auto* result = hist->pipeline().result();
    QVERIFY(result && result->isEmpty());
    QCOMPARE(result->keySize(), 0);
    QCOMPARE(result->valueSize(), 0);
    bool found = true;
    const QCPRange bounds = hist->colorDataBounds(found);
    QVERIFY(bounds == QCPRange());
    QVERIFY(!found);
}

// The scale the cells were binned for is remembered at install time: a log axis from the start
// is fresh, not stale, so draw() must not ask for a re-bin again and again.
void TestPipeline::histogram2dLogValueAxisFromTheStartIsNotStale()
{
    mPlot->yAxis->setScale(QCPScale::log());
    auto* hist = decadeHistogram(mPlot, false);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    QVERIFY(spreadOverDecades(hist->pipeline().result(), false));
    for (int i = 0; i < 20; ++i)
    {
        mPlot->replot();
        QTest::qWait(10);
    }
    QCOMPARE(finished.count(), 1);
}

// A queued re-bin is done once it ran: the next stale scale needs a new one.
// The axes swap scales without a signal, so only draw() sees each change.
void TestPipeline::histogram2dStaleScaleIsReboundAgainAfterAQueuedRebin()
{
    auto* hist = decadeHistogram(mPlot, true);
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(finished.wait(2000));
    mPlot->xAxis2->setScale(QCPScale::log());
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(spreadOverDecades(hist->pipeline().result(), true), 2000);
    hist->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis));
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(!spreadOverDecades(hist->pipeline().result(), true), 2000);
}

namespace
{
QImage exportedLogKeyDecades(QCustomPlot* plot, bool drawnLinearFirst)
{
    auto* hist = plot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 3, 1 });
    hist->setDataRange(QCPRange(0, 3));
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    hist->setData(std::vector<double>{1.0, 10.0, 100.0, 1000.0}, std::vector<double>{1.0, 2.0, 3.0, 4.0});
    finished.wait(2000);
    plot->xAxis->setRange(1, 1000);
    plot->yAxis->setRange(0, 5);
    if (drawnLinearFirst)
        plot->replot(QCustomPlot::rpImmediateRefresh);
    plot->xAxis->setScale(QCPScale::log());
    plot->xAxis->setRange(1, 1000);
    return plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
}
} // namespace

// The export bins for the new scale itself: the picture of the old cells must not be reused.
// Values span a range: a histogram of one value is a zero-height strip, which paints nothing.
void TestPipeline::histogram2dExportDrawsTheNewBins()
{
    QCustomPlot reference;
    reference.resize(400, 300);
    const QImage expected = exportedLogKeyDecades(&reference, false);
    const QImage exported = exportedLogKeyDecades(mPlot, true);
    QVERIFY(!expected.isNull());
    QVERIFY(exported == expected);
}

void TestPipeline::histogram2dAdoptsTheRangeOfANewColorScale()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    auto* scale = new QCPColorScale(mPlot);
    scale->setDataRange(QCPRange(5, 6));
    hist->setColorScale(QCPHandle<QCPColorScale>(scale));
    QCOMPARE(hist->dataRange(), QCPRange(5, 6));
    delete scale;
}

bool TestPipeline::repaintFollows(QCPHistogram2D* hist, const std::function<void()>& change)
{
    QSignalSpy finished(&hist->pipeline(), &QCPHistogramPipeline::finished);
    if (!finished.wait(2000))
    {
        qWarning("no binned result");
        return false;
    }
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(20);
    const auto buffer = hist->layer()->mPaintBuffer.toStrongRef();
    if (!buffer || buffer->contentDirty())
    {
        qWarning("no clean paint buffer to start from");
        return false;
    }
    QSignalSpy replotted(mPlot, &QCustomPlot::afterReplot);
    change();
    if (!buffer->contentDirty())
    {
        qWarning("no dirty flag");
        return false;
    }
    if (!replotted.wait(2000))
    {
        qWarning("no replot");
        return false;
    }
    return true;
}

// The label tile is drawn in pixels, computed from the grid's image rect: that rect must keep
// the axes' direction, or every label is mirrored away from its line on a reversed axis.
void TestPipeline::reversedKeyAxisKeepsContourLabelsWithTheirLines()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 3, 2 });
    const double keyOfColumn[3] = { 1.0, 11.0, 21.0 };
    const int samplesOfColumn[3] = { 1, 3, 3 };
    std::vector<double> keys;
    std::vector<double> values;
    for (int column = 0; column < 3; ++column)
        for (int row = 0; row < 2; ++row)
            for (int sample = 0; sample < samplesOfColumn[column]; ++sample)
            {
                keys.push_back(keyOfColumn[column]);
                values.push_back(row == 0 ? 0.25 : 0.75);
            }
    hist->setData(std::move(keys), std::move(values));

    mPlot->xAxis->setRange(0, 30);
    mPlot->xAxis->setRangeReversed(true);
    mPlot->yAxis->setRange(0, 1);
    hist->setContourLevels({ 2.0 });
    hist->setContourPen(QPen(Qt::red, 2));
    hist->setContourLabelEnabled(true);

    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    QVERIFY(!mPlot->toPixmap().isNull());

    const auto& labels = hist->lastContourLabels();
    QCOMPARE(labels.size(), 1);
    // Level 2 sits between the 1 and 3 sample columns: u = 0.25 of the grid, key 6 here.
    double key = qQNaN();
    for (const auto& command : hist->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& candidate : *line->points)
                if (!std::isnan(candidate.x()))
                {
                    key = candidate.x();
                    break;
                }
    QVERIFY2(std::isfinite(key), "the recording holds a contour point");
    const double linePixel = mPlot->xAxis->coordToPixel(key);
    QVERIFY2(std::abs(labels.first().position.x() - linePixel) < 2.0,
             qPrintable(QString("label at x %1, its line at x %2")
                            .arg(labels.first().position.x())
                            .arg(linePixel)));
}

// A contour sits where the image's cell boundary sits: on a log key axis the extractor's
// key coordinate must be mapped geometrically, like the image corners and the value rows.
void TestPipeline::histogram2dContoursMapALogKeyGeometrically()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 10, 2 });
    mPlot->xAxis->setScale(QCPScale::log());

    // Column i holds i + 1 samples in each value row, so level 5.5 separates column 4 from
    // column 5: u = 0.5 of the grid.
    std::vector<double> keys;
    std::vector<double> values;
    for (int column = 0; column < 10; ++column)
    {
        const double centre = std::pow(10.0, 0.3 * (column + 0.5));
        for (int row = 0; row < 2; ++row)
            for (int sample = 0; sample <= column; ++sample)
            {
                const double key = column == 0 ? 1.0 : column == 9 && sample == 0 ? 1000.0 : centre;
                keys.push_back(key);
                values.push_back(row == 0 ? 0.25 : 0.75);
            }
    }
    hist->setData(std::move(keys), std::move(values));

    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    hist->setContourLevels({ 5.5 });
    hist->setContourPen(QPen(Qt::red, 2));
    QVERIFY(!mPlot->toPixmap().isNull());

    QPointF point(qQNaN(), qQNaN());
    for (const auto& command : hist->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
        {
            for (const QPointF& candidate : *line->points)
                if (!std::isnan(candidate.x()))
                {
                    point = candidate;
                    break;
                }
            if (std::isfinite(point.x()))
                break;
        }
    QVERIFY2(std::isfinite(point.x()), "the recording holds a contour point");
    const double midpoint = std::sqrt(1000.0);
    QVERIFY2(std::abs(point.x() - midpoint) < 1.0,
             qPrintable(QString("contour key %1 is not the geometric midpoint %2")
                            .arg(point.x())
                            .arg(midpoint)));
}

void TestPipeline::histogram2dChangingTheGradientRequestsARepaint()
{
    auto* hist = decadeHistogram(mPlot, true);
    QVERIFY(repaintFollows(hist, [&] { hist->setGradient(QCPColorGradient(QCPColorGradient::gpHot)); }));
}

void TestPipeline::histogram2dChangingTheDataRangeRequestsARepaint()
{
    auto* hist = decadeHistogram(mPlot, true);
    QVERIFY(repaintFollows(hist, [&] { hist->setDataRange(QCPRange(1, 2)); }));
}

void TestPipeline::histogram2dChangingTheDataScaleTypeRequestsARepaint()
{
    auto* hist = decadeHistogram(mPlot, true);
    QVERIFY(repaintFollows(hist, [&] { hist->setDataScale(QCPScale::log()); }));
}

void TestPipeline::histogram2dChangingTheNormalizationRequestsARepaint()
{
    auto* hist = decadeHistogram(mPlot, true);
    QVERIFY(repaintFollows(hist, [&] { hist->setNormalization(QCP::HistogramNormalization::Density); }));
}

void TestPipeline::histogram2dColumnNormalizedSumsEachKeyColumnToOne()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    // col 0: counts [3, 1] (sum=4), col 1: counts [0, 2] (sum=2)
    std::vector<double> keys = {0.25, 0.25, 0.25, 0.25, 0.75, 0.75};
    std::vector<double> vals = {0.25, 0.25, 0.25, 0.75, 0.75, 0.75};
    hist->setBins(QCP::GridSize { 2, 2 });
    hist->setColumnNormalized(true);
    hist->setData(std::move(keys), std::move(vals));

    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));

    // The counts are untouched: column normalization is a view of them.
    auto* data = hist->pipeline().result();
    QVERIFY(data);
    QCOMPARE(data->cell(QCP::CellIndex { 0, 0 }), 3.0);
    QCOMPARE(data->cell(QCP::CellIndex { 0, 1 }), 1.0);
    QCOMPARE(data->cell(QCP::CellIndex { 1, 0 }), 0.0);
    QCOMPARE(data->cell(QCP::CellIndex { 1, 1 }), 2.0);

    auto* shown = hist->shown();
    QVERIFY(shown);
    QCOMPARE(shown->cell(QCP::CellIndex { 0, 0 }), 0.75);
    QCOMPARE(shown->cell(QCP::CellIndex { 0, 1 }), 0.25);
    QCOMPARE(shown->cell(QCP::CellIndex { 1, 0 }), 0.0);
    QCOMPARE(shown->cell(QCP::CellIndex { 1, 1 }), 1.0);

    // Column normalization replaces the normalization; what the user set is still reported.
    QCOMPARE(hist->normalization(), QCP::HistogramNormalization::Count);
    QSignalSpy rebin(&hist->pipeline(), &QCPHistogramPipeline::finished);
    hist->setNormalization(QCP::HistogramNormalization::Density);
    QCOMPARE(hist->normalization(), QCP::HistogramNormalization::Density);
    QCOMPARE(rebin.count(), 0);
    QVERIFY(hist->shown());
    QCOMPARE(hist->shown()->cell(QCP::CellIndex { 0, 0 }), 0.75);

    hist->rescaleDataRange();
    mPlot->rescaleAxes();
    mPlot->replot();
    QCoreApplication::processEvents();
}

void TestPipeline::histogram2dColumnNormalizedDoesNotRebin()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 1, 1 }); // set bins before data to avoid double pipeline trigger
    std::vector<double> keys = {0.5, 0.5, 0.5};
    std::vector<double> vals = {0.5, 0.5, 0.5};
    hist->setData(std::move(keys), std::move(vals));

    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    // Drain any queued events
    QCoreApplication::processEvents();
    int finishedCount = spy.count();

    // Toggling column normalization should NOT trigger a new pipeline run
    hist->setColumnNormalized(true);
    QCoreApplication::processEvents();
    QCOMPARE(spy.count(), finishedCount);
}

void TestPipeline::histogram2dRenderSmokeTest()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    std::vector<double> keys = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<double> vals = {1.0, 4.0, 2.0, 5.0, 3.0};
    hist->setData(std::move(keys), std::move(vals));

    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));

    hist->rescaleDataRange();
    mPlot->rescaleAxes();
    mPlot->replot();
    QCoreApplication::processEvents();
}

void TestPipeline::resampledMultiDataSourceInterface()
{
    qcp::algo::MultiColumnBinResult bins;
    bins.numColumns = 2;
    bins.keys = {1.0, 1.5, 3.0, 3.5, 5.0, 5.5};
    int s = 6;
    bins.values.resize(2 * s);
    bins.values[0*s+0]=10; bins.values[0*s+1]=20;
    bins.values[0*s+2]=30; bins.values[0*s+3]=40;
    bins.values[0*s+4]=50; bins.values[0*s+5]=60;
    bins.values[1*s+0]=5; bins.values[1*s+1]=15;
    bins.values[1*s+2]=25; bins.values[1*s+3]=35;
    bins.values[1*s+4]=std::numeric_limits<double>::quiet_NaN();
    bins.values[1*s+5]=std::numeric_limits<double>::quiet_NaN();

    QCPResampledDataSource ds(std::move(bins));

    QCOMPARE(ds.columnCount(), 2);
    QCOMPARE(ds.size(), 6);
    QCOMPARE(ds.keyAt(0), 1.0);
    QCOMPARE(ds.keyAt(3), 3.5);
    QCOMPARE(ds.valueAt(0, 0), 10.0);
    QCOMPARE(ds.valueAt(0, 5), 60.0);
    QCOMPARE(ds.valueAt(1, 1), 15.0);
    QVERIFY(std::isnan(ds.valueAt(1, 4)));
    QVERIFY(ds.findBegin(2.0) <= 2);
    QVERIFY(ds.findEnd(4.0) >= 4);
    QVERIFY(!ds.empty());
}

void TestPipeline::multiGraphL1AndL2()
{
    // resampleL2Multi() returns nullptr (sparse path — render directly from L1)
    // when visible-L1-points <= l2Bins, where l2Bins = plotWidthPx * 4.
    // Use enough points to force the L2 binning path.
    const int N = 5000;
    std::vector<double> keys(N);
    std::vector<std::vector<double>> cols = {
        std::vector<double>(N), std::vector<double>(N)
    };
    for (int i = 0; i < N; ++i) {
        keys[i] = static_cast<double>(i);
        cols[0][i] = std::sin(i * 0.01);
        cols[1][i] = std::cos(i * 0.01);
    }
    auto src = std::make_shared<QCPSoADataSource<
        std::vector<double>, std::vector<double>>>(keys, cols);

    std::any cache;
    qcp::algo::buildL1Cache(*src, ViewportParams{}, cache);
    auto* c = std::any_cast<qcp::algo::RowSummary>(&cache);
    QVERIFY(c != nullptr);
    QCOMPARE(c->columns.size(), std::size_t(2));
    QVERIFY(c->slotCount() > 0);

    ViewportParams vp;
    vp.keyRange = QCPRange(0, N - 1); // ~5000 visible points
    vp.plotWidthPx = 200;              // l2Bins = 800; 5000 > 800 ⇒ L2 path
    auto l2 = qcp::algo::resampleL2Multi(*c, vp, *src);
    QVERIFY(l2 != nullptr);
    QCOMPARE(l2->columnCount(), 2);
    QVERIFY(l2->size() > 0);
    QVERIFY(l2->keyAt(0) >= 0.0);
}

// --- QCPGraph pipeline integration tests ---

void TestPipeline::multiGraphSmallDataNoResampling()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> keys = {0, 1, 2, 3, 4};
    std::vector<std::vector<double>> cols = {{10,20,30,40,50}, {5,15,25,35,45}};
    mg->setData(std::move(keys), std::move(cols));

    QVERIFY(!mg->pipeline().hasTransform());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
}

void TestPipeline::multiGraphLargeDataL1L2()
{
    auto* mg = mPlot->add<QCPGraph>().get();

    // 10M+1 points * 3 columns — above threshold on both conditions
    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 3);
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(source);

    QVERIFY(mg->pipeline().hasTransform());

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.start(30000);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(&mg->pipeline(), &QCPGraphPipeline::finished,
            &loop, &QEventLoop::quit);
    loop.exec();

    QVERIFY(mg->mL1Cache);

    // Trigger replot to build L2
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2Result);
    QVERIFY(mg->mL2Result->size() > 0);
    QVERIFY(mg->mL2Result->size() < N / 10);
}

void TestPipeline::multiGraphLineCacheRebuiltOnZoom()
{
    // Zooming a big resampled dataset must rebuild the lines, for
    // QCPGraph, which is what SciQLopMultiGraphBase (SciQLop's real
    // multi-component line graphs) actually uses under the hood.
    auto* mg = mPlot->add<QCPGraph>().get();

    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 3);
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(source);

    QVERIFY(mg->pipeline().hasTransform());

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.start(30000);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(&mg->pipeline(), &QCPGraphPipeline::finished,
            &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(mg->mL1Cache);

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2Result);

    QVERIFY(mg->hasRenderedRange());
    const int fullRangeRecordings = mg->mCore.recordingCount();

    // Zoom IN on the big (resampled) dataset.
    mPlot->xAxis->setRange(N * 0.25, N * 0.75);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int zoomedInRecordings = mg->mCore.recordingCount();
    QVERIFY2(zoomedInRecordings > fullRangeRecordings, "zoom-in did not record fresh lines");

    // Zoom back OUT to the full range.
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(mg->mCore.recordingCount() > zoomedInRecordings,
             "zoom-out did not record fresh lines");
}

void TestPipeline::multiGraphPendingSourceCommitsAfterZoomTriggeredRefetch()
{
    // Simulates real usage: a zoom triggers a fresh data fetch for the new
    // visible range (SciQLopMultiGraphBase::set_data -> setDataSource on an
    // already-rendered graph). Checks the newly fetched/resampled data
    // actually reaches the display, not just that a job runs.
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true); // keep the old data until the fetched one commits

    const int N1 = 10'000'001;
    auto source1 = std::make_shared<SyntheticLargeMultiSource>(N1, 3);
    mPlot->xAxis->setRange(0, N1 - 1);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(source1);

    {
        QEventLoop loop;
        QTimer timeout; timeout.setSingleShot(true); timeout.start(30000);
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(&mg->pipeline(), &QCPGraphPipeline::finished, &loop, &QEventLoop::quit);
        loop.exec();
    }
    QVERIFY(mg->mL1Cache);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());

    // Zoom in and, as a real zoom-triggered refetch would, supply fresh
    // (still large) data for the new range.
    mPlot->xAxis->setRange(N1 * 0.25, N1 * 0.75);
    const int N2 = 5'000'001;
    auto source2 = std::make_shared<SyntheticLargeMultiSource>(N2, 3);
    mg->setDataSource(source2);

    // Wait for the pending source's L1 build to finish.
    {
        QEventLoop loop;
        QTimer timeout; timeout.setSingleShot(true); timeout.start(30000);
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(&mg->pipeline(), &QCPGraphPipeline::finished, &loop, &QEventLoop::quit);
        loop.exec();
    }

    // Give the debounced swap (default 200ms debounce, 1000ms cap) every
    // chance to fire, pumping the event loop the whole time.
    QTest::qWait(1500);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY2(mg->dataSource() == source2.get(),
             "the newly fetched data source never got committed as displayed");
}

void TestPipeline::multiGraphMultipleRapidLegitimateSupersessionsCommitLast()
{
    // Per the user: assume the remote side is well-behaved (every request
    // honoured, responses arrive in order) -- the question is whether
    // NeoQCP's OWN pending-source generation-guard ("the fast feedback
    // loop": keep old data shown, swap when the new source commits) holds up
    // when it is superseded MULTIPLE times in a row before any of the
    // earlier pending sources ever finish their async L1 build or commit.
    // multiGraphRapidSetDataSource() (above) only calls setDataSource()
    // before the graph has ever rendered, so canDefer() is false both times
    // and neither call actually stages a pending source -- it doesn't
    // exercise this path at all.
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true); // the staging path this test exercises is opt-in

    const int N = 10'000'001;
    auto source0 = std::make_shared<SyntheticLargeMultiSource>(N, 3);
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(source0);
    {
        QEventLoop loop;
        QTimer timeout; timeout.setSingleShot(true); timeout.start(30000);
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(&mg->pipeline(), &QCPGraphPipeline::finished, &loop, &QEventLoop::quit);
        loop.exec();
    }
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange()); // canDefer() now possible

    // Five legitimate, in-order, back-to-back "remote responses" -- each
    // superseding the previous PENDING one before it has any chance to
    // finish its own L1 build or commit.
    std::vector<std::shared_ptr<SyntheticLargeMultiSource>> sources;
    for (int i = 1; i <= 5; ++i)
    {
        auto s = std::make_shared<SyntheticLargeMultiSource>(N, 3);
        sources.push_back(s);
        mg->setDataSource(s);
    }
    auto lastSource = sources.back();

    // Replot until it settles. Waiting for one `finished` and a fixed delay raced on slow CI
    // runners: that `finished` could be an earlier, superseded job's.
    auto lastIsDisplayed = [&] {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        return mg->dataSource() == lastSource.get();
    };
    QTRY_VERIFY2_WITH_TIMEOUT(lastIsDisplayed(),
                              "the last of 5 rapid, legitimate, in-order supersessions never "
                              "got committed as displayed",
                              30000);
}

void TestPipeline::multiGraphThresholdScalesWithColumnCount()
{
    // 200 points * 2 columns = 400 < 100K threshold → no resampling
    auto* mg1 = mPlot->add<QCPGraph>().get();
    const int N = 200;
    auto src1 = std::make_shared<SyntheticLargeMultiSource>(N, 2);
    mg1->setDataSource(src1);
    QVERIFY(!mg1->pipeline().hasTransform());

    // 200K points * 100 columns = 20M > 100K threshold → resampling
    auto* mg2 = mPlot->add<QCPGraph>().get();
    auto src2 = std::make_shared<SyntheticLargeMultiSource>(200'000, 100);
    mg2->setDataSource(src2);
    QVERIFY(mg2->pipeline().hasTransform());

    // 50 points * 200 columns = 10K but 50 < 100K floor → no resampling
    auto* mg3 = mPlot->add<QCPGraph>().get();
    auto src3 = std::make_shared<SyntheticLargeMultiSource>(50, 200);
    mg3->setDataSource(src3);
    QVERIFY(!mg3->pipeline().hasTransform());
}

void TestPipeline::multiGraphRapidSetDataSource()
{
    auto* mg = mPlot->add<QCPGraph>().get();

    // Set large data source twice rapidly — second should supersede first
    for (int round = 0; round < 2; ++round)
    {
        const int N = 10'000'001;
        auto source = std::make_shared<SyntheticLargeMultiSource>(N, 2);
        mg->setDataSource(source);
    }

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.start(30000);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(&mg->pipeline(), &QCPGraphPipeline::finished,
            &loop, &QEventLoop::quit);
    loop.exec();

    // Should not crash, and L1 should be available
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
}

void TestPipeline::multiGraphExportSynchronousFallback()
{
    mPlot->resize(400, 300);
    auto* mg = mPlot->add<QCPGraph>().get();

    // Large data above threshold — pipeline has transform but no async result yet
    const int N = 5'000'000;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 3);
    mg->setDataSource(source);
    mPlot->xAxis->setRange(0, N);
    mPlot->yAxis->setRange(-1, 1);

    QVERIFY(mg->pipeline().hasTransform());

    // Export immediately — no event loop, synchronous fallback path
    QPixmap pix = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });
    QVERIFY(!pix.isNull());

    // Center should not be white (data was rendered via synchronous fallback)
    QImage img = pix.toImage();
    QColor center = img.pixelColor(img.width() / 2, img.height() / 2);
    QVERIFY(center != Qt::white);
}

void TestPipeline::multiGraphLogScaleFallback()
{
    mPlot->xAxis->setScale(QCPScale::log());
    auto* mg = mPlot->add<QCPGraph>().get();

    // 10M+1 points: above threshold, pipeline is installed
    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 2);
    mPlot->xAxis->setRange(1, N);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(source);

    QVERIFY(mg->pipeline().hasTransform());

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.start(30000);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(&mg->pipeline(), &QCPGraphPipeline::finished,
            &loop, &QEventLoop::quit);
    loop.exec();

    // Draw should not crash — log scale draw path falls back to raw data for L2
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
}

void TestPipeline::multiGraphDataChangedInvalidatesL1()
{
    auto* mg = mPlot->add<QCPGraph>().get();

    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 2);
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(source);

    QVERIFY(mg->pipeline().hasTransform());

    {
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        timeout.start(30000);
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(&mg->pipeline(), &QCPGraphPipeline::finished,
                &loop, &QEventLoop::quit);
        loop.exec();
    }
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL1Cache);

    // A new source should invalidate L1 and trigger a rebuild
    mg->setDataSource(std::make_shared<SyntheticLargeMultiSource>(N, 2));
    QVERIFY(!mg->mL1Cache);

    {
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        timeout.start(30000);
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(&mg->pipeline(), &QCPGraphPipeline::finished,
                &loop, &QEventLoop::quit);
        loop.exec();
    }

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL1Cache);
}

// Whether the graph kept the first result to land. The `finished` slot added here runs after the
// graph's own, so the L1 cache already holds the result if the graph accepted it.
static bool keepsTheFirstL1ToLand(QCPGraph* mg, const std::function<bool()>& hasL1)
{
    bool landed = false, kept = false;
    const auto connection = QObject::connect(
        &mg->pipeline(), &QCPGraphPipeline::finished, mg, [&](uint64_t) {
            if (!std::exchange(landed, true))
                kept = hasL1();
        });
    QCP_CHECK(QTest::qWaitFor([&] { return landed; }, 30000), "the pipeline never finished");
    QObject::disconnect(connection);
    return landed && kept;
}

// The job running for the old data lands first and must not be taken for the new data's.
void TestPipeline::multiGraphDataChangedRejectsAStaleL1()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    const int N = 10'000'001;
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(std::make_shared<SyntheticLargeMultiSource>(N, 2));
    mg->setDataSource(std::make_shared<SyntheticLargeMultiSource>(N, 2));
    QVERIFY(!keepsTheFirstL1ToLand(mg, [mg] { return bool(mg->mL1Cache); }));
}

// No job is coming for a source too small to resample, so the running one is the only L1 left.
void TestPipeline::multiGraphReplacedBySmallSourceRejectsAStaleL1()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    const int N = 10'000'001;
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(std::make_shared<SyntheticLargeMultiSource>(N, 2));
    mg->setData(std::vector<double>{1, 2, 3}, std::vector<std::vector<double>>{{1, 2, 3}});
    QVERIFY(!mg->pipeline().hasTransform());
    QVERIFY(!keepsTheFirstL1ToLand(mg, [mg] { return bool(mg->mL1Cache); }));
}

void TestPipeline::multiGraphHiddenComponentsStillResampled()
{
    auto* mg = mPlot->add<QCPGraph>().get();

    const int N = 10'000'001;
    auto source = std::make_shared<SyntheticLargeMultiSource>(N, 3);
    mPlot->xAxis->setRange(0, N - 1);
    mPlot->yAxis->setRange(-1, 1);
    mg->setDataSource(source);

    // Hide component 1 before L1 finishes
    mg->setComponentVisible(1, false);

    // Pipeline should still resample all columns
    QVERIFY(mg->pipeline().hasTransform());

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.start(30000);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(&mg->pipeline(), &QCPGraphPipeline::finished,
            &loop, &QEventLoop::quit);
    loop.exec();

    QVERIFY(mg->mL1Cache);
    QCOMPARE(mg->mL1Cache->columns.size(), std::size_t(3));

    // Draw with one hidden component — should not crash
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
}

void TestPipeline::multiGraphLineCacheRebuiltOnLargePan()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    const int N = 10000;
    std::vector<double> keys(N), values(N);
    for (int i = 0; i < N; ++i) { keys[i] = i; values[i] = std::sin(i * 0.01); }
    graph->setDataSource(oneColumnSource(keys, values));
    mPlot->xAxis->setRange(0, N);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const int recordingsBefore = graph->mCore.recordingCount();
    QVERIFY(recordingsBefore > 0);

    // Large pan: shift by 110% — should trigger rebuild (threshold is now 100%)
    double shift = N * 1.1;
    mPlot->xAxis->setRange(shift, N + shift);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QTRY_VERIFY_WITH_TIMEOUT(graph->mCore.recordingCount() > recordingsBefore, 2000);
}

void TestPipeline::multiGraphLineCacheSurvives75PercentPan()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    std::vector<double> keys(500), vals(500);
    for (int i = 0; i < 500; ++i) { keys[i] = i; vals[i] = i; }
    graph->setData(std::move(keys), std::move(vals));

    mPlot->xAxis->setRange(0, 100);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->hasRenderedRange());

    // Pan 75% of axis range — now survives with 100% threshold
    mPlot->xAxis->setRange(75, 175);
    QPointF offset = graph->stallPixelOffset();
    QVERIFY(!offset.isNull());
}

void TestPipeline::multiGraphSmallDataLineCacheRebuiltOnZoom()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    const int N = 10000;
    std::vector<double> keys(N), values(N);
    for (int i = 0; i < N; ++i) { keys[i] = i; values[i] = std::sin(i * 0.01); }
    graph->setDataSource(oneColumnSource(keys, values));
    mPlot->xAxis->setRange(0, N);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const int recordingsBefore = graph->mCore.recordingCount();
    QVERIFY(recordingsBefore > 0);

    // Zoom in 2x (center stays same, range halved) — should trigger rebuild
    mPlot->xAxis->setRange(N * 0.25, N * 0.75);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QTRY_VERIFY_WITH_TIMEOUT(graph->mCore.recordingCount() > recordingsBefore, 2000);
}

void TestPipeline::multiGraphLineCacheRebuiltOnSmallZoom()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    const int N = 10000;
    std::vector<double> keys(N), values(N);
    for (int i = 0; i < N; ++i) { keys[i] = i; values[i] = std::sin(i * 0.01); }
    graph->setDataSource(oneColumnSource(keys, values));
    mPlot->xAxis->setRange(0, N);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const int recordingsBefore = graph->mCore.recordingCount();
    QVERIFY(recordingsBefore > 0);

    // Zoom by 0.5% — simulates Wayland smooth scrolling fine zoom step.
    // Must still trigger cache rebuild (translation-only offset is wrong for zoom).
    double half = N * 0.5;
    double shrink = N * 0.0025; // 0.5% of range on each side
    mPlot->xAxis->setRange(half - (N / 2.0 - shrink), half + (N / 2.0 - shrink));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QTRY_VERIFY_WITH_TIMEOUT(graph->mCore.recordingCount() > recordingsBefore, 2000);
}

void TestPipeline::multiGraphLineCacheInvalidatedOnDataChange()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    const int N = 10000;
    std::vector<double> keys(N), values(N);
    for (int i = 0; i < N; ++i) { keys[i] = i; values[i] = std::sin(i * 0.01); }
    graph->setDataSource(oneColumnSource(keys, values));
    mPlot->xAxis->setRange(0, N);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const int recordingsBefore = graph->mCore.recordingCount();
    QVERIFY(recordingsBefore > 0);

    // Replace data — the graph is already rendered, so the replacement is staged;
    // committing it (via the plot's swap window) also triggers the plot's automatic
    // post-commit replot, which immediately rebuilds the lines from the new source.
    // So the meaningful assertion is "the lines now reflect the new data".
    std::vector<double> keys2(N), values2(N);
    for (int i = 0; i < N; ++i) { keys2[i] = i; values2[i] = std::cos(i * 0.01); }
    graph->setDataSource(oneColumnSource(std::move(keys2), std::move(values2)));

    QTRY_VERIFY_WITH_TIMEOUT(!graph->hasPendingData(), 5000);
    QCOMPARE(graph->dataSource()->valueAt(0, 0), std::cos(0.0));
    QTRY_VERIFY_WITH_TIMEOUT(graph->mCore.recordingCount() > recordingsBefore, 2000);
}

void TestPipeline::multiGraphLineCacheReusedOnSmallPan()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    const int N = 10000;
    const int cols = 3;
    std::vector<double> keys(N);
    std::vector<std::vector<double>> values(cols, std::vector<double>(N));
    for (int i = 0; i < N; ++i) {
        keys[i] = i;
        for (int c = 0; c < cols; ++c)
            values[c][i] = std::sin(i * 0.01 + c);
    }
    mg->setDataSource(std::make_shared<QCPSoADataSource<
        std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(values)));
    mPlot->xAxis->setRange(0, N);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY(mg->hasRenderedRange());
    const int recordings = mg->mCore.recordingCount();

    // Small pan
    double shift = N * 0.05;
    mPlot->xAxis->setRange(shift, N + shift);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(mg->mCore.recordingCount(), recordings); // a pan inside the window is a translation
}

void TestPipeline::multiGraphFastPanNeverBlank()
{
    if (!showAndHasRhi(mPlot)) QSKIP("No QRhi available — hasRenderedRange() requires GPU draw()");

    auto* mg = mPlot->add<QCPGraph>().get();

    int N = 500'000;
    std::vector<double> keys(N);
    std::vector<std::vector<double>> cols(2, std::vector<double>(N));
    for (int i = 0; i < N; ++i) {
        keys[i] = i;
        cols[0][i] = std::sin(i * 0.0001);
        cols[1][i] = std::cos(i * 0.0001);
    }
    mg->setData(std::move(keys), std::move(cols));

    mPlot->xAxis->setRange(0, 100000);
    // Wait for the first render.
    QTRY_VERIFY_WITH_TIMEOUT((mPlot->replot(), mg->hasRenderedRange()), 10000);

    for (int p = 0; p < 20; ++p)
    {
        double lo = mPlot->xAxis->range().lower + 30000;
        mPlot->xAxis->setRange(lo, lo + 100000);
        mPlot->replot();
        QCoreApplication::processEvents();
        QVERIFY(mg->hasRenderedRange());
    }
}

void TestPipeline::colormapResultSurvivesNullViewport()
{
    // Reproducer: when a viewport-dependent transform returns nullptr (no data
    // overlap), applyResult must not overwrite the previous valid result.
    // This caused colormaps to go permanently blank after panning through gaps.
    auto scheduler = std::make_unique<QCPPipelineScheduler>();
    using Pipeline = QCPAsyncPipeline<QCPDataSource, QCPDataSource>;
    Pipeline pipeline(scheduler.get());

    // Transform that returns nullptr when viewport key range starts above 50
    pipeline.setTransform(TransformKind::ViewportDependent,
        [](const QCPDataSource& src, const ViewportParams& vp, std::any&)
            -> std::shared_ptr<QCPDataSource> {
            if (vp.keyRange.lower > 50)
                return nullptr;
            int n = src.size();
            std::vector<double> k(n), v(n);
            for (int i = 0; i < n; ++i) { k[i] = src.keyAt(i); v[i] = src.valueAt(0, i); }
            return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::move(k), std::move(v));
        });

    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1, 2, 3}, std::vector<double>{4, 5, 6});
    pipeline.setSource(source);

    // First result with valid viewport
    ViewportParams validVp;
    validVp.keyRange = {0, 10};
    validVp.plotWidthPx = 400;
    validVp.plotHeightPx = 300;
    pipeline.onViewportChanged(validVp);

    QSignalSpy spy(&pipeline, &Pipeline::finished);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);
    QVERIFY2(pipeline.result() != nullptr, "Valid viewport must produce a result");

    // Viewport with no data overlap — transform returns nullptr
    spy.clear();
    ViewportParams invalidVp;
    invalidVp.keyRange = {100, 200};
    invalidVp.plotWidthPx = 400;
    invalidVp.plotHeightPx = 300;
    pipeline.onViewportChanged(invalidVp);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 2000);

    QVERIFY2(pipeline.result() != nullptr,
             "Null transform result must not erase previous valid pipeline result");
}

namespace {
// Irregular state changes (SciQLopPlots#118): with the default threshold the
// steps 1 -> 5 and 6 -> 12 are gaps; with 0 the whole trace is one line.
const std::vector<double> kIrregularKeys = {0, 1, 5, 6, 12};
const std::vector<double> kStateValues = {1, 0, 1, 0, 0};

}

void TestPipeline::multiGraphGapThresholdZeroDrawsIrregularSteps()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setLineStyle(QCPGraph::lsStepLeft);
    g->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        kIrregularKeys, std::vector<std::vector<double>>{kStateValues}));
    mPlot->xAxis->setRange(0, 12);
    mPlot->yAxis->setRange(-1, 2);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(g->mCore.recordedCommandCount(), 1);
    QVERIFY(g->mCore.recordedPolylineNaNs() > 0);

    g->setGapThreshold(0);
    QCOMPARE(g->gapThreshold(), 0.0);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(g->mCore.recordedPolylineNaNs(), 0);
}

namespace {
// Big enough to be drawn from the resampled (L2) source, with a hole as wide as
// the data in the middle of the keys.
constexpr int kHoleN = 400'000;

std::vector<double> keysWithHole()
{
    std::vector<double> keys(kHoleN);
    for (int i = 0; i < kHoleN; ++i)
        keys[i] = i < kHoleN / 2 ? i : i + kHoleN;
    return keys;
}

std::vector<double> sineValues()
{
    std::vector<double> values(kHoleN);
    for (int i = 0; i < kHoleN; ++i)
        values[i] = std::sin(i * 1e-3);
    return values;
}
}

void TestPipeline::multiGraphGapThresholdReachesResampledSource()
{
    auto* g = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setRange(0, 2 * kHoleN);
    mPlot->yAxis->setRange(-1, 1);
    g->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        keysWithHole(), std::vector<std::vector<double>>{sineValues()}));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL2Result);
    QVERIFY(g->mCore.recordedPolylineNaNs() > 0);

    g->setGapThreshold(0);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(g->mCore.recordedPolylineNaNs(), 0);
}

namespace {
// MMS FGM survey: 16 S/s, enough samples to be resampled.
constexpr int kUniformN = 200'000;
constexpr double kUniformStep = 0.0625;

std::vector<double> uniformKeys()
{
    std::vector<double> keys(kUniformN);
    for (int i = 0; i < kUniformN; ++i)
        keys[i] = i * kUniformStep;
    return keys;
}

std::vector<double> uniformValues()
{
    std::vector<double> values(kUniformN);
    for (int i = 0; i < kUniformN; ++i)
        values[i] = std::sin(i * 0.01);
    return values;
}

// From raw rows (< 1.3 samples per pixel) through slots wider than a pixel, read row by row, to
// slots narrower than one.
const std::vector<double> kSamplesPerPixel = {0.5, 1.0, 1.5, 2.0, 3.4, 5.0, 8.0, 12.0, 20.0, 40.0};

// The zooms at which the graph breaks a line drawn from gap-free data.
template <typename Breaks, typename UsesL2>
QStringList zoomsThatBreakUniformData(QCustomPlot* plot, Breaks breaks, UsesL2 usesL2,
                                     const std::vector<double>& zooms = kSamplesPerPixel)
{
    QStringList broken;
    const double width = plot->xAxis->axisRect()->width();
    for (const double perPixel : zooms)
    {
        const double start = kUniformN * kUniformStep / 2;
        plot->xAxis->setRange(start, start + perPixel * width * kUniformStep);
        plot->replot(QCustomPlot::rpImmediateRefresh);
        if (const int count = breaks(); count > 0)
            broken << QString("%1 samples/px (%2): %3 breaks")
                          .arg(perPixel)
                          .arg(usesL2() ? "L2" : "raw")
                          .arg(count);
    }
    return broken;
}
}

void TestPipeline::multiGraphUniformDataNeverBreaksAtAnyZoom()
{
    auto* g = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->yAxis->setRange(-1.5, 1.5);
    g->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        uniformKeys(), std::vector<std::vector<double>>{uniformValues()}));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);

    const auto broken = zoomsThatBreakUniformData(
        mPlot, [g] { return g->mCore.recordedPolylineNaNs(); }, [g] { return bool(g->mL2Result); });
    QVERIFY2(broken.isEmpty(), qPrintable(broken.join("; ")));
    QVERIFY2(g->mL2Result, "the widest zoom must be drawn from L2, or this test checks nothing");
}

void TestPipeline::multiGraphNaNHoleBreaksTheResampledLine()
{
    // The hole must be narrower than the view at both zooms, so the line has data on both sides of
    // it: at 3.4 samples per pixel a 360-pixel axis rect shows about 1 200 samples.
    constexpr int hole = 300;
    auto values = uniformValues();
    std::fill(values.begin() + kUniformN / 2, values.begin() + kUniformN / 2 + hole, qQNaN());
    auto* g = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->yAxis->setRange(-1.5, 1.5);
    g->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        uniformKeys(), std::vector<std::vector<double>>{values}));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);

    for (const double perPixel : {3.4, 12.0})
    {
        const double centre = (kUniformN / 2 + hole / 2) * kUniformStep;
        const double span = perPixel * mPlot->xAxis->axisRect()->width() * kUniformStep;
        mPlot->xAxis->setRange(centre - span / 2, centre + span / 2);
        g->setGapThreshold(0);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QVERIFY(g->mL2Result);
        QVERIFY2(g->mCore.recordedPolylineNaNs() > 0, qPrintable(QString::number(perPixel)));
    }
}

void TestPipeline::multiGraphNaNHoleInOneColumnBreaksThatLine()
{
    // Column 0 is NaN over 4800 samples (5 min at 16 S/s); column 1 has data everywhere.
    auto hole = uniformValues();
    std::fill(hole.begin() + kUniformN / 2, hole.begin() + kUniformN / 2 + 4'800, qQNaN());
    auto* g = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->yAxis->setRange(-1.5, 1.5);
    g->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        uniformKeys(), std::vector<std::vector<double>>{hole, uniformValues()}));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);

    const double centre = (kUniformN / 2 + 2'400) * kUniformStep;
    const double span = 3 * 3600;  // 3 h view: the hole is ~1/36 of the width
    mPlot->xAxis->setRange(centre - span / 2, centre + span / 2);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL2Result);
    const int breaks = g->mCore.recordedPolylineNaNs();
    qInfo() << "plot width" << mPlot->xAxis->axisRect()->width() << "px, column 0 breaks" << breaks;
    QVERIFY2(breaks > 0, "the hole was bridged: the recorded line has no break");
}

// A NaN narrower than a pixel cannot be seen: it must not break a resampled line. Narrower means
// its two neighbours are less than a pixel apart, so more than 2 samples per pixel.
void TestPipeline::sporadicNaNNeverBreaksTheResampledLine()
{
    const std::vector<double> subPixelNaN = {3.4, 5.0, 8.0, 12.0, 20.0, 40.0};
    auto values = uniformValues();
    for (int i = 0; i < kUniformN; i += 37)
        values[i] = qQNaN();
    auto* g = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->yAxis->setRange(-1.5, 1.5);
    g->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        uniformKeys(), std::vector<std::vector<double>>{values, values}));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    QStringList broken = zoomsThatBreakUniformData(
        mPlot, [g] { return g->mCore.recordedPolylineNaNs(); }, [g] { return bool(g->mL2Result); },
        subPixelNaN);

    QVERIFY2(broken.isEmpty(), qPrintable(broken.join("; ")));
}

void TestPipeline::densePanIsRedrawnFreshBesideASmallGraph()
{
    // Both graphs share the "main" layer. The small one is drawn raw: its lines never go
    // dirty after a pan, so it keeps offering a translation for the whole layer.
    if (!showAndHasRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* small = mPlot->add<QCPGraph>().get();
    QVector<double> sk(500), sv(500);
    for (int i = 0; i < 500; ++i)
    {
        sk[i] = i * 800.0;
        sv[i] = 0.5;
    }
    small->setData(sk, sv);
    auto* dense = mPlot->add<QCPGraph>().get();
    QVector<double> keys(400000), values(400000);
    for (int i = 0; i < 400000; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 0.001);
    }
    dense->setData(keys, values);
    mPlot->xAxis->setRange(0, 100000);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!dense->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(dense->mL2Result);
    QCOMPARE(small->layer(), dense->layer());

    const int recordings = dense->mCore.recordingCount();
    mPlot->xAxis->setRange(25000, 125000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY2_WITH_TIMEOUT(dense->mCore.recordingCount() > recordings,
                              "the dense graph was never drawn fresh", 2000);
}

void TestPipeline::colormapNewDataShowsWhileAnotherLayerIsDirty()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* cm = mPlot->add<QCPColorMap>().get();
    cm->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));
    cm->setDataRange(QCPRange(0, 1));
    const auto fill = [](double value) {
        std::vector<double> x(50), y(50), z(50 * 50, value);
        for (int i = 0; i < 50; ++i)
            x[i] = y[i] = i;
        return std::tuple { std::move(x), std::move(y), std::move(z) };
    };
    auto [x0, y0, z0] = fill(0.0);
    cm->setData(std::move(x0), std::move(y0), std::move(z0));
    mPlot->xAxis->setRange(0, 49);
    mPlot->yAxis->setRange(0, 49);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const auto centre = [&] {
        const QImage frame = mPlot->grabFramebuffer();
        const QPoint c = mPlot->axisRect()->rect().center() * frame.devicePixelRatio();
        return frame.pixelColor(c);
    };
    QVERIFY2(centre().lightness() < 60, qPrintable(centre().name()));

    // Like a crosshair following the mouse: some other layer is dirty on every replot.
    connect(mPlot, &QCustomPlot::beforeReplot, mPlot, [this] { mPlot->layer("overlay")->markDirty(); });
    auto [x1, y1, z1] = fill(1.0);
    cm->setData(std::move(x1), std::move(y1), std::move(z1));
    QTRY_VERIFY2_WITH_TIMEOUT(centre().lightness() > 200, "the new colormap data never showed", 3000);
}

void TestPipeline::multiGraphSetterRedrawsWhileAnotherLayerIsDirty()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(QVector<double> { 0, 1, 2, 3 }, QVector<double> { 0, 1, 0, 1 });
    mPlot->xAxis->setRange(0, 3);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->hasRenderedRange());
    const int recordings = graph->mCore.recordingCount();
    // Like a crosshair following the mouse: some other layer is dirty on every replot.
    connect(mPlot, &QCustomPlot::beforeReplot, mPlot, [this] { mPlot->layer("overlay")->markDirty(); });
    graph->setGapThreshold(0);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(graph->mCore.recordingCount() > recordings,
             "the graph was not drawn after setGapThreshold");
}

namespace
{
//! Positive values over keys 1..10^4, drawn once on the given axis scales.
QCPGraph* drawnPositiveGraph(QCustomPlot* plot, bool logKeys, bool logValues)
{
    auto* graph = plot->add<QCPGraph>().get();
    QVector<double> keys(2000), values(2000);
    for (int i = 0; i < 2000; ++i)
    {
        keys[i] = std::pow(10.0, 4.0 * i / 1999.0);
        values[i] = 2.0 + std::sin(i * 0.05);
    }
    graph->setData(std::move(keys), std::move(values));
    if (logKeys)
        plot->xAxis->setScale(QCPScale::log());
    if (logValues)
        plot->yAxis->setScale(QCPScale::log());
    plot->xAxis->setRange(10, 100);
    plot->yAxis->setRange(0.5, 5);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return graph;
}
} // namespace

void TestPipeline::logValueAxisPanTranslates()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    // A pan on a log axis multiplies both ends (QCPAxisRect drag, QCPAxis::moveRange): every
    // point moves by the same number of pixels, so the cached lines can be shifted.
    auto* graph = drawnPositiveGraph(mPlot, false, true);
    mPlot->yAxis->moveRange(2.0);
    QVERIFY(!graph->stallPixelOffset().isNull());
}

void TestPipeline::logKeyAxisPanStaysCovered()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* graph = drawnPositiveGraph(mPlot, true, false);
    mPlot->xAxis->moveRange(2.0); // [10, 100] -> [20, 200]
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    // The thinned lines depend on the key view, so a pan records them again (no translation):
    // the recording holds data coordinates and must still span the view. A linear key window would stop at 190 and leave the right edge blank.
    double left = std::numeric_limits<double>::max(), right = std::numeric_limits<double>::lowest();
    for (const auto& command : graph->mCore.recordedList().commands)
    {
        const auto* polyline = std::get_if<qcp::PolylineDataCmd>(&command);
        if (!polyline || !polyline->points)
            continue;
        for (const QPointF& p : *polyline->points)
            if (std::isfinite(p.x()))
            {
                left = std::min(left, p.x());
                right = std::max(right, p.x());
            }
    }
    const QCPRange view = mPlot->xAxis->range();
    QVERIFY2(left <= view.lower && right >= view.upper,
             qPrintable(QString("lines span %1..%2, view %3..%4").arg(left).arg(right).arg(view.lower).arg(view.upper)));
}

void TestPipeline::additiveShiftOnLogAxisIsNotATranslation()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    // [10, 100] -> [20, 110] squeezes the low end: points move by different amounts.
    auto* graph = drawnPositiveGraph(mPlot, true, false);
    mPlot->xAxis->setRange(20, 110);
    QVERIFY(graph->stallPixelOffset().isNull());
}

void TestPipeline::lineCacheCoversADecadeEachSideOnLogKeys()
{
    const QCPRange log = qcp::algo::lineCacheKeyRange(QCPRange(1, 10), true);
    QCOMPARE(log.lower, 0.1);
    QCOMPARE(log.upper, 100.0);
    for (const QCPRange& wide : { QCPRange(1e-250, 1), QCPRange(1, 1e200), QCPRange(1e-250, 1e200),
                                  QCPRange(-1, -1e-250), QCPRange(-1e200, -1) })
    {
        const QCPRange window = qcp::algo::lineCacheKeyRange(wide, true);
        QVERIFY(std::isfinite(window.lower) && std::isfinite(window.upper));
        QVERIFY(window.lower * window.upper > 0);
        QVERIFY(window.lower <= wide.lower && window.upper >= wide.upper);
    }
    const QCPRange lin = qcp::algo::lineCacheKeyRange(QCPRange(1, 10), false);
    QCOMPARE(lin.lower, -8.0);
    QCOMPARE(lin.upper, 19.0);
    const QCPRange narrow = qcp::algo::lineCacheKeyRange(QCPRange(1, 100), true, 0.5);
    QCOMPARE(narrow.lower, 0.1);
    QCOMPARE(narrow.upper, 1000.0);
    QCOMPARE(qcp::algo::lineCacheKeyRange(QCPRange(1, 9), QCPScale(), 0.125), QCPRange(0, 10));
}

// Below the resampling threshold a data change replots at once, so beforeReplot slots run inside
// it; one deleting the graph must end the data change.
void TestPipeline::multiGraphDataChangedReplotSlotDeletingTheGraphIsSafe()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setData(std::vector<double>{ 0, 1, 2 }, std::vector<double>{ 0, 1, 2 });
    QVERIFY(!g->pipeline().hasTransform());
    connect(mPlot, &QCustomPlot::beforeReplot, mPlot,
            [this, g] { mPlot->removePlottable(QCPHandle<QCPPlottable>(g)); }, Qt::SingleShotConnection);
    g->addData(3.0, 3.0);
    QCOMPARE(mPlot->plottableCount(), 0);
}

namespace
{
//! One sample in every cell of a 40×40 grid, plus a round bump of up to 10 more in the middle.
QCPHistogram2D* bumpHistogram(QCustomPlot* plot)
{
    auto* hist = plot->add<QCPHistogram2D>().get();
    std::vector<double> keys, values;
    for (int i = 0; i < 40; ++i)
        for (int j = 0; j < 40; ++j)
        {
            const int extra = qRound(10 * std::exp(-((i - 20) * (i - 20) + (j - 20) * (j - 20)) / 60.0));
            for (int n = 0; n <= extra; ++n)
            {
                keys.push_back(i + 0.5);
                values.push_back(j + 0.5);
            }
        }
    hist->setBins(QCP::GridSize { 40, 40 });
    hist->setData(std::move(keys), std::move(values));
    plot->resize(400, 400);
    plot->xAxis->setRange(0, 40);
    plot->yAxis->setRange(0, 40);
    return hist;
}

//! How many contour lines the last recording holds, one polyline per level.
int recordedContourLines(const QCPDrawnCore& core)
{
    int lines = 0;
    for (const auto& command : core.recordedList().commands)
        lines += std::get_if<qcp::PolylineDataCmd>(&command) != nullptr;
    return lines;
}

int redPixels(const QImage& img)
{
    int red = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
        {
            const QColor c = img.pixelColor(x, y);
            red += c.red() > 200 && c.green() < 60 && c.blue() < 60;
        }
    return red;
}
} // namespace

// The label tile is drawn in pixels, so a zoom must rebuild it: otherwise it is replayed
// stretched, and the area a pan reveals has no labels at all.
void TestPipeline::zoomRebuildsTheContourLabelTile()
{
    auto* hist = bumpHistogram(mPlot);
    hist->setAutoContourLevels(3);
    hist->setContourLabelEnabled(true);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    mPlot->replot();
    QVERIFY(!hist->lastContourLabels().isEmpty());
    const int recordings = hist->mCore.recordingCount();

    mPlot->xAxis->setRange(10, 20);
    mPlot->replot();
    QVERIFY2(hist->mCore.recordingCount() > recordings, "the label tile was replayed stretched");
}

// Without labels the recording is all data geometry, so a zoom may replay it as is.
void TestPipeline::zoomKeepsTheContourRecordingWithoutLabels()
{
    auto* hist = bumpHistogram(mPlot);
    hist->setAutoContourLevels(3);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    mPlot->replot();
    const int recordings = hist->mCore.recordingCount();

    mPlot->xAxis->setRange(10, 20);
    mPlot->replot();
    QCOMPARE(hist->mCore.recordingCount(), recordings);
}

void TestPipeline::histogram2dContoursFollowTheCounts()
{
    auto* hist = bumpHistogram(mPlot);
    hist->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));
    hist->rescaleDataRange(true);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    const QImage without = mPlot->toPixmap().toImage();
    hist->setContourLevels({ 3.0, 6.0 });
    hist->setContourPen(QPen(Qt::red, 2));
    const QImage with = mPlot->toPixmap().toImage();
    QCOMPARE(hist->lastContourLevels(), (QVector<double> { 3.0, 6.0 }));
    QVERIFY2(recordedContourLines(hist->mCore) == 2, "one polyline per contour level");
    QVERIFY2(redPixels(without) == 0 && redPixels(with) > 50,
             qPrintable(QString("red pixels: %1 without, %2 with").arg(redPixels(without)).arg(redPixels(with))));
}

// With column normalization the image shows fractions of each column: the lines must too.
void TestPipeline::histogram2dContoursFollowTheNormalizedCounts()
{
    auto* hist = bumpHistogram(mPlot);
    hist->setColumnNormalized(true);
    hist->setAutoContourLevels(3);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    QVERIFY(!mPlot->toPixmap().isNull());
    const QVector<double> levels = hist->lastContourLevels();
    QCOMPARE(levels.size(), 3);
    for (double level : levels)
        QVERIFY2(level > 0 && level < 1, qPrintable(QString("level %1 is not a column fraction").arg(level)));
    QVERIFY2(recordedContourLines(hist->mCore) == 3, "one polyline per auto level");
}

// Auto levels change with the colour scale type, which does not re-bin: the labels must follow.
void TestPipeline::histogram2dContourLabelsFollowAColourScaleToggle()
{
    auto* hist = bumpHistogram(mPlot);
    hist->setAutoContourLevels(3);
    hist->setContourLabelEnabled(true);
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));
    QVERIFY(!mPlot->toPixmap().isNull());
    const QVector<double> linear = hist->lastContourLevels();
    hist->setDataScale(QCPScale::log());
    QVERIFY(!mPlot->toPixmap().isNull());
    const QVector<double> levels = hist->lastContourLevels();
    QVERIFY2(levels != linear, "sanity: log auto levels differ from linear ones");
    QVERIFY(!hist->lastContourLabels().isEmpty());
    for (const auto& label : hist->lastContourLabels())
        QVERIFY2(levels.contains(label.level),
                 qPrintable(QString("label level %1 is not a current level").arg(label.level)));
}

// Thinning, L2 bins and the line cache are equal spans of scale space: a symlog axis gets as
// many buckets per pixel in its linear band as on its log sides.
void TestPipeline::symlogThinningIsEvenInScaleSpace()
{
    const QCPScale symlog = QCPScale::symlog(2);
    constexpr int kPoints = 100001;
    const double lo = symlog.toScale(-50.0);
    const double hi = symlog.toScale(50.0);
    // Uniform in scale space, so a bucket count per window measures the bucket grid, not the
    // sample density.
    std::vector<double> keys(kPoints), values(kPoints);
    for (int i = 0; i < kPoints; ++i)
    {
        keys[i] = symlog.fromScale(lo + (hi - lo) * i / (kPoints - 1));
        values[i] = (i % 2) ? 1.0 : -1.0;
    }
    const double pixelsPerScale = 1000.0 / (hi - lo);
    const auto points = qcp::algo::linesInData(keys, values, 0, kPoints, pixelsPerScale, nullptr,
                                               qcp::algo::kDefaultGapThreshold, nullptr, symlog);
    QVERIFY(!points.empty());

    // Count the buckets the envelope actually used: a bucket is one pixel of scale space, so a
    // 100 px window holds ~100 of them inside the band as well as outside it.
    const double bucketWidth = 1.0 / pixelsPerScale;
    const double anchor = symlog.toScale(points.front().x());
    const auto bucketsIn = [&](double fromPx, double toPx) {
        std::set<long long> seen;
        for (const QPointF& point : points)
            if (std::isfinite(point.x()))
            {
                const double pos = symlog.toScale(point.x());
                const double px = (pos - lo) * pixelsPerScale;
                if (px >= fromPx && px < toPx)
                    seen.insert(static_cast<long long>(
                        std::floor((pos - anchor) / bucketWidth + 0.5)));
            }
        return static_cast<int>(seen.size());
    };
    for (const auto& window : { std::pair { 0.0, 100.0 }, std::pair { 450.0, 550.0 },
                                std::pair { 900.0, 1000.0 } })
    {
        const int columns = bucketsIn(window.first, window.second);
        QVERIFY2(columns >= 98 && columns <= 102,
                 qPrintable(QString("window [%1,%2) holds %3 pixel columns of a scan that "
                                    "should hold one per pixel")
                                .arg(window.first)
                                .arg(window.second)
                                .arg(columns)));
    }

    // The log case is unchanged: same fixture as BASE, recorded there (8dff255).
    std::vector<double> logKeys(kPoints), logValues(kPoints);
    for (int i = 0; i < kPoints; ++i)
    {
        logKeys[i] = std::pow(10.0, 3.0 * i / (kPoints - 1));
        logValues[i] = (i % 2) ? 1.0 : -1.0;
    }
    const auto logPoints = qcp::algo::linesInData(logKeys, logValues, 0, kPoints, 1000.0 / 3.0,
                                                  nullptr, qcp::algo::kDefaultGapThreshold,
                                                  nullptr, QCPScale::log());
    // The pins in the log case are glibc's: the keys are pow(10, 3i/(n-1)) and the buckets are
    // log10, so MSVC's and Apple's libm differ in the last ulp and a key sitting on a bucket edge
    // changes bucket (2037 buckets here, 2026 there). Linux runs the bit-identical pins as the
    // regression guard; the other platforms assert what the test is about - the log case thins to
    // one bucket per pixel - with room for an edge key changing bucket.
    QVERIFY(std::abs(logPoints.front().x() - 1.001732917212951)
            <= 1e-9 * 1.001732917212951);
#if defined(__GLIBC__)
    QCOMPARE(logPoints.size(), std::size_t(2037));
#else
    QVERIFY2(logPoints.size() >= std::size_t(2037) * 99 / 100
                 && logPoints.size() <= std::size_t(2037) * 101 / 100,
             qPrintable(QString("the log case thins to %1 buckets, not ~2037")
                            .arg(logPoints.size())));
#endif
    int logColumns[3] = { 0, 0, 0 };
    const int windows[3][2] = { { 0, 100 }, { 450, 550 }, { 900, 1000 } };
    std::set<long long> seen[3];
    for (const QPointF& point : logPoints)
    {
        if (!std::isfinite(point.x())) continue;
        const double px = (std::log10(point.x()) / 3.0) * 1000.0;
        for (int w = 0; w < 3; ++w)
            if (px >= windows[w][0] && px < windows[w][1])
                seen[w].insert(static_cast<long long>(std::floor(px)));
    }
    for (int w = 0; w < 3; ++w) logColumns[w] = static_cast<int>(seen[w].size());
#if defined(__GLIBC__)
    QCOMPARE(logColumns[0], 100);
    QCOMPARE(logColumns[1], 100);
    QCOMPARE(logColumns[2], 100);
#else
    // Off glibc an edge key can change bucket, which can leave the window's border pixel empty.
    for (int w = 0; w < 3; ++w)
        QVERIFY2(logColumns[w] >= 98 && logColumns[w] <= 100,
                 qPrintable(QString("window %1 holds %2 of 100 pixel columns")
                                .arg(w)
                                .arg(logColumns[w])));
#endif
}

// An L2 level on a symlog key axis bins the data in scale space, one bin per L2 unit of scale.
void TestPipeline::l2OnSymlog()
{
    const QCPScale symlog = QCPScale::symlog(2);
    constexpr int kPoints = 20000;
    const double lo = symlog.toScale(-50.0);
    const double hi = symlog.toScale(50.0);
    std::vector<double> keys(kPoints), values(kPoints);
    for (int i = 0; i < kPoints; ++i)
    {
        keys[i] = symlog.fromScale(lo + (hi - lo) * i / (kPoints - 1));
        values[i] = (i % 2) ? 1.0 : -1.0;
    }
    const auto src = oneColumnSource(keys, values);

    ViewportParams vp;
    vp.keyRange = QCPRange(-50, 50);
    vp.plotWidthPx = 200;
    vp.keyScale = symlog;
    std::any cache;
    qcp::algo::buildL1Cache(*src, vp, cache);
    const auto* l1 = std::any_cast<qcp::algo::RowSummary>(&cache);
    QVERIFY(l1 != nullptr);
    QVERIFY(l1->slotCount() > 0);

    const auto l2 = qcp::algo::resampleL2Multi(*l1, vp, *src);
    QVERIFY2(l2 != nullptr, "a symlog key axis is resampled to L2, not drawn raw");
    const int bins = qcp::algo::l2BinCount(vp);
    QCOMPARE(l2->size(), 2 * bins);
    for (int b = 0; b < bins; ++b)
    {
        const double lower = l2->keyAt(2 * b);
        const double upper = l2->keyAt(2 * b + 1);
        QVERIFY(std::isfinite(lower) && std::isfinite(upper));
        QVERIFY(lower < upper);
        const double centre = symlog.fromScale(lo + (b + 0.5) * (hi - lo) / bins);
        QVERIFY2(std::abs(lower - centre) <= 1e-9 * std::max(1.0, std::abs(centre)),
                 qPrintable(QString("bin %1 starts at %2, not at the scale-space centre %3")
                                .arg(b).arg(lower).arg(centre)));
        QVERIFY(std::isfinite(l2->valueAt(0, 2 * b)));
        QVERIFY(std::isfinite(l2->valueAt(0, 2 * b + 1)));
    }

    // A log axis cannot show a range that holds zero: the rows are drawn as they are.
    vp.keyScale = QCPScale::log();
    QVERIFY(qcp::algo::resampleL2Multi(*l1, vp, *src) == nullptr);
}

// Automatic contour levels on a symlog data scale are evenly spaced in scale space; on a log
// data scale they stay geometric (recorded at BASE: bounds [1, 1000] give 10 and 100).
void TestPipeline::contourLevelsOnSymlog()
{
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setBins(QCP::GridSize { 4, 2 }); // two value rows: contours need a grid, not a line of cells
    // Both value rows hold the same counts, so the grid's data bounds are the counts (1..4).
    std::vector<double> keys, values;
    for (int bin = 0; bin < 4; ++bin)
        for (int row = 0; row < 2; ++row)
            for (int sample = 0; sample <= bin; ++sample)
            {
                keys.push_back(0.2 + 0.8 * bin);
                values.push_back(row == 0 ? 0.25 : 0.75);
            }
    hist->setData(std::move(keys), std::move(values));
    QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(spy.wait(2000));

    const QCPScale symlog = QCPScale::symlog(2);
    hist->setDataScale(symlog);
    hist->setAutoContourLevels(2);
    QTRY_VERIFY_WITH_TIMEOUT((!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull()
                              && hist->lastContourLevels().size() == 2), 5000);
    const QVector<double> levels = hist->lastContourLevels();
    QCOMPARE(levels.size(), 2);
    const double span = symlog.toScale(4.0) - symlog.toScale(1.0);
    for (int i = 0; i < 2; ++i)
    {
        const double want = symlog.fromScale(symlog.toScale(1.0) + (i + 1) * span / 3.0);
        QVERIFY2(std::abs(levels[i] - want) <= 1e-9 * std::max(1.0, std::abs(want)),
                 qPrintable(QString("level %1 is %2, not the scale-space step %3")
                                .arg(i).arg(levels[i]).arg(want)));
    }
    QVERIFY2(std::abs(levels[0] - 2.0) > 1e-6 && std::abs(levels[1] - 3.0) > 1e-6,
             "levels are linear: even steps of the data, not of the scale");

    auto* logHist = mPlot->add<QCPHistogram2D>().get();
    logHist->setBins(QCP::GridSize { 2, 2 });
    std::vector<double> logKeys, logValues;
    for (int row = 0; row < 2; ++row)
    {
        logKeys.push_back(0.25);
        logValues.push_back(row == 0 ? 0.25 : 0.75);
        for (int sample = 0; sample < 1000; ++sample)
        {
            logKeys.push_back(0.75);
            logValues.push_back(row == 0 ? 0.25 : 0.75);
        }
    }
    logHist->setData(std::move(logKeys), std::move(logValues));
    QSignalSpy logSpy(&logHist->pipeline(), &QCPHistogramPipeline::finished);
    QVERIFY(logSpy.wait(2000));
    logHist->setDataScale(QCPScale::log());
    logHist->setAutoContourLevels(2);
    QTRY_VERIFY_WITH_TIMEOUT((!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull()
                              && logHist->lastContourLevels().size() == 2), 5000);
    const QVector<double> logLevels = logHist->lastContourLevels();
    QCOMPARE(logLevels.size(), 2);
    QVERIFY(std::abs(logLevels[0] - 10.0) < 1e-9);
    QVERIFY(std::abs(logLevels[1] - 100.0) < 1e-9);
}

// The L1 job is ViewportIndependent, so the axis' key scale reaches it through the transform, and
// L2 must be rebuilt for it. A graph draws its symlog band as densely as its log flanks only if
// both hold.
void TestPipeline::graphBinsASymlogKeyAxisInScaleSpace()
{
    const QCPScale symlog = QCPScale::symlog(2);
    auto* g = mPlot->add<QCPGraph>().get();
    auto source = std::make_shared<SymmetricLargeMultiSource>(200'000, 1e6);
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setScale(symlog);
    mPlot->xAxis->setRange(-1e6, 1e6);
    mPlot->yAxis->setRange(-1e6, 1e6);
    g->setDataSource(source);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(g->mL1Cache, "the L1 cache landed");
    QVERIFY2(g->mL2Result, "L2 was built for the symlog key axis");

    const ViewportParams vp = ViewportParams::fromAxes(mPlot->xAxis, mPlot->yAxis);
    const int bins = qcp::algo::l2BinCount(vp);
    const double lo = symlog.toScale(vp.keyRange.lower);
    const double span = symlog.toScale(vp.keyRange.upper) - lo;
    const double binWidth = span / bins;
    int populated = 0;
    for (int b = 0; 2 * b + 1 < g->mL2Result->size(); ++b)
    {
        const double centre = g->mL2Result->keyAt(2 * b);
        const double upperEdge = g->mL2Result->keyAt(2 * b + 1);
        const double min = g->mL2Result->valueAt(0, 2 * b);
        const double max = g->mL2Result->valueAt(0, 2 * b + 1);
        if (std::isnan(min) || std::isnan(max))
            continue;
        ++populated;
        QVERIFY2(std::abs((symlog.toScale(upperEdge) - symlog.toScale(centre)) - 0.5 * binWidth)
                     <= 1e-9 * span,
                 qPrintable(QString("bin %1: its keys are not L2 scale-space steps").arg(b)));
        QVERIFY2(comesFromItsOwnRows(min, max, symlog, binWidth, *g->mL1Cache),
                 qPrintable(QString("bin %1: its values span %2 scale units, over its width %3")
                                .arg(b)
                                .arg(symlog.toScale(max) - symlog.toScale(min))
                                .arg(binWidth)));
    }
    QVERIFY2(populated > bins / 2, "most L2 bins hold data");
}

void TestPipeline::aGraphRebinsWhenTheKeyScaleChanges()
{
    // Finding 2: a key scale change with no range change. Both L1 and L2 must be rebuilt in the new
    // space; the L2 keys of a kept bin are half its width from its centre.
    auto* g = mPlot->add<QCPGraph>().get();
    auto source = std::make_shared<SymmetricLargeMultiSource>(200'000, 1e6);
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setRange(-1e6, 1e6);
    mPlot->yAxis->setRange(-1e6, 1e6);
    g->setDataSource(source);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL2Result);

    const auto keysAreEvenIn = [&](const QCPScale& scale)
    {
        const ViewportParams vp = ViewportParams::fromAxes(mPlot->xAxis, mPlot->yAxis);
        const int bins = qcp::algo::l2BinCount(vp);
        const double lo = scale.toScale(vp.keyRange.lower);
        const double span = scale.toScale(vp.keyRange.upper) - lo;
        const double binWidth = span / bins;
        for (int b = 0; 2 * b + 1 < g->mL2Result->size(); ++b)
        {
            const double centre = g->mL2Result->keyAt(2 * b);
            const double upper = g->mL2Result->keyAt(2 * b + 1);
            QVERIFY2(std::abs((scale.toScale(upper) - scale.toScale(centre)) - 0.5 * binWidth)
                         <= 1e-9 * span,
                     "the L2 keys are not even in the axis' current scale");
            const double min = g->mL2Result->valueAt(0, 2 * b);
            const double max = g->mL2Result->valueAt(0, 2 * b + 1);
            if (std::isnan(min) || std::isnan(max))
                continue;
            QVERIFY2(comesFromItsOwnRows(min, max, scale, binWidth, *g->mL1Cache),
                     "rows of other bins in the current scale");
        }
    };
    keysAreEvenIn(QCPScale());
    QCOMPARE(g->mL1Cache->gapSpace, QCPScale());

    mPlot->xAxis->setScale(QCPScale::symlog(2));
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 2, 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL2Result);
    keysAreEvenIn(QCPScale::symlog(2));
    QCOMPARE(g->mL1Cache->gapSpace, QCPScale::symlog(2));

    mPlot->xAxis->setScale(QCPScale::symlog(3));
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 3, 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    keysAreEvenIn(QCPScale::symlog(3));
    QCOMPARE(g->mL1Cache->gapSpace, QCPScale::symlog(3));
}

void TestPipeline::graphThinningFollowsTheScaleWindow()
{
    // A graph thins on its key window: one bucket per pixel, four points each, so a 20 px window
    // holds ~20 distinct pixel columns inside the symlog band as well as outside it.
    const QCPScale symlog = QCPScale::symlog(2);
    const int n = 50'000;
    const double lo = symlog.toScale(-1e6);
    const double hi = symlog.toScale(1e6);
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = symlog.fromScale(lo + (hi - lo) * i / (n - 1));
        values[i] = (i % 2) ? 1.0 : -1.0;
    }
    auto* g = mPlot->add<QCPGraph>().get();
    mPlot->xAxis->setScale(symlog);
    mPlot->xAxis->setRange(-1e6, 1e6);
    mPlot->yAxis->setRange(-2, 2);
    g->setDataSource(oneColumnSource(std::move(keys), std::move(values)));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    std::set<int> columns;
    for (const auto& command : g->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& p : *line->points)
                if (std::isfinite(p.x()))
                    columns.insert(static_cast<int>(std::floor(mPlot->xAxis->coordToPixel(p.x()))));
    QVERIFY2(!columns.empty(), "the line was recorded");
    const int width = mPlot->axisRect()->rect().width();
    const auto columnsIn = [&](int from, int to)
    {
        int count = 0;
        for (int c : columns)
            if (c >= from && c < to)
                ++count;
        return count;
    };
    const int band = columnsIn(width / 2 - 10, width / 2 + 10);
    const int edge = columnsIn(width - 20, width);
    QVERIFY2(band >= 18 && edge >= 18,
             qPrintable(QString("columns in a 20 px window: %1 at the band centre, %2 at the edge")
                            .arg(band)
                            .arg(edge)));
}

void TestPipeline::stepCentreOnASymlogAxis()
{
    // A centre step sits halfway between two points on screen: on a symlog key axis that is
    // halfway in its scale space, not at the geometric or the arithmetic midpoint.
    const QCPScale symlog = QCPScale::symlog(2);
    auto* g = mPlot->add<QCPGraph>().get();
    g->setLineStyle(QCPGraph::lsStepCenter);
    mPlot->xAxis->setScale(symlog);
    mPlot->xAxis->setRange(0.5, 2000);
    mPlot->yAxis->setRange(-1, 1);
    g->setData(std::vector<double> { 1.0, 1000.0 }, std::vector<double> { 0.0, 0.0 });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    double centre = qQNaN();
    for (const auto& command : g->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& p : *line->points)
                if (std::isfinite(p.x()) && std::abs(p.x() - 1.0) > 1e-9
                    && std::abs(p.x() - 1000.0) > 1e-9)
                    centre = p.x();
    const double want = symlog.fromScale(0.5 * (symlog.toScale(1.0) + symlog.toScale(1000.0)));
    QVERIFY2(std::isfinite(centre), "a centre vertex was recorded");
    QVERIFY2(std::abs(centre - want) <= 1e-9 * want,
             qPrintable(QString("step centre %1, not the scale-space midpoint %2")
                            .arg(centre)
                            .arg(want)));
    QVERIFY2(std::abs(centre - std::sqrt(1000.0)) > 1e-6, "not the log midpoint");
    QVERIFY2(std::abs(centre - 500.5) > 1e-6, "not the linear midpoint");
}

void TestPipeline::stepCentreOnANegativeLogAxis()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setLineStyle(QCPGraph::lsStepCenter);
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(-2000, -0.5);
    mPlot->yAxis->setRange(-1, 1);
    g->setData(std::vector<double> { -1000.0, -10.0 }, std::vector<double> { 0.0, 0.5 });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    std::vector<QPointF> line;
    for (const auto& command : g->mCore.recordedList().commands)
        if (const auto* polyline = std::get_if<qcp::PolylineDataCmd>(&command))
            line = *polyline->points;
    const std::vector<QPointF> want { { -1000, 0 }, { -100, 0 }, { -100, 0.5 }, { -10, 0.5 } };
    QCOMPARE(line, want);

    // The fill under the line has the same corners.
    const auto fill = qcp::fill::steppedOnScreen(
        { { -1000, 0, 1, false, 0 }, { -10, 0.5, 1, false, 1 } }, qcp::fill::Step::Center,
        qcp::fill::StepSpace(mPlot->xAxis));
    QCOMPARE(fill.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i)
    {
        QCOMPARE(fill[i].key, want[i].x());
        QCOMPARE(fill[i].a, want[i].y());
    }
}

namespace
{
// How many of the pixel columns of the plot a recorded line has a point in.
int columnsDrawn(const QCPDrawList& recorded, const QCPAxis& keyAxis)
{
    std::set<int> columns;
    for (const auto& command : recorded.commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& p : *line->points)
                if (std::isfinite(p.x()) && keyAxis.range().contains(p.x()))
                    columns.insert(int(std::floor(keyAxis.coordToPixel(p.x()))));
    return int(columns.size());
}
}

void TestPipeline::aPanShowsTheNewPartAtOnce_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<QCPRange>("data"); // the rows are even in the shown space
    QTest::addColumn<QCPRange>("before");
    QTest::addColumn<QCPRange>("after");
    QTest::addColumn<bool>("oneEdgeAtATime");
    const QCPScale log = QCPScale::log(), symlog = QCPScale::symlog(10);
    const auto symlogRange = [&](double lower, double upper)
    { return QCPRange(symlog.fromScale(lower), symlog.fromScale(upper)); };
    for (const bool edges : { false, true })
    {
        const char* how = edges ? "one edge at a time" : "at once";
        QTest::addRow("linear, %s", how)
            << QCPScale() << QCPRange(0, 1000) << QCPRange(200, 400) << QCPRange(300, 500) << edges;
        QTest::addRow("log, %s", how)
            << log << QCPRange(1, 1e6) << QCPRange(1e2, 1e3) << QCPRange(3e2, 3e3) << edges;
        QTest::addRow("negative log, %s", how)
            << log << QCPRange(-1e6, -1) << QCPRange(-1e4, -1e3) << QCPRange(-3e3, -3e2) << edges;
        QTest::addRow("symlog, %s", how) << symlog << QCPRange(-1e6, 1e6) << symlogRange(0, 20)
                                         << symlogRange(10, 30) << edges;
    }
}

void TestPipeline::aPanShowsTheNewPartAtOnce()
{
    QFETCH(QCPScale, scale);
    QFETCH(QCPRange, data);
    QFETCH(QCPRange, before);
    QFETCH(QCPRange, after);
    QFETCH(bool, oneEdgeAtATime);
    constexpr int rows = 1'000'000;
    std::vector<double> keys(rows), values(rows, 0.0);
    const double from = scale.toScale(data.lower), to = scale.toScale(data.upper);
    for (int i = 0; i < rows; ++i)
    {
        const double place = from + (to - from) * i / (rows - 1);
        keys[std::size_t(i)] = scale.isLog() && data.upper < 0 ? -scale.fromScale(place) : scale.fromScale(place);
    }
    mPlot->resize(500, 300);
    mPlot->xAxis->setScale(scale);
    mPlot->xAxis->setRange(before);
    auto* graph = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(&graph->pipeline(), &QCPGraphPipeline::finished);
    graph->setDataSource(oneColumnSource(std::move(keys), std::move(values)));
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->mL2Result);
    const int width = mPlot->axisRect()->rect().width();
    QVERIFY(columnsDrawn(graph->mCore.recordedList(), *mPlot->xAxis) > width * 9 / 10);
    QTest::qWait(300); // whatever the first frames started is over
    const int recordings = graph->mCore.recordingCount();

    if (oneEdgeAtATime)
    {
        mPlot->xAxis->setRangeUpper(after.upper);
        mPlot->xAxis->setRangeLower(after.lower);
    }
    else
        mPlot->xAxis->setRange(after);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(graph->mCore.recordingCount(), recordings); // the pan itself moves what is there
    QVERIFY2(columnsDrawn(graph->mCore.recordedList(), *mPlot->xAxis) > width * 9 / 10,
             "the part that came into view is blank");

    // The next pan starts from lines made around this view.
    QTRY_COMPARE_WITH_TIMEOUT(graph->mCore.recordingCount(), recordings + 1, 1500);
    QVERIFY(columnsDrawn(graph->mCore.recordedList(), *mPlot->xAxis) > width * 9 / 10);
}

QCPGraph* TestPipeline::drawnMillionRows(const QCPScale& scale, const QCPRange& data, const QCPRange& view)
{
    constexpr int rows = 1'000'000;
    std::vector<double> keys(rows), values(rows, 0.0);
    const double from = scale.toScale(data.lower), to = scale.toScale(data.upper);
    for (int i = 0; i < rows; ++i)
        keys[std::size_t(i)] = scale.fromScale(from + (to - from) * i / (rows - 1));
    mPlot->resize(500, 300);
    mPlot->xAxis->setScale(scale);
    mPlot->xAxis->setRange(view);
    auto* graph = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(&graph->pipeline(), &QCPGraphPipeline::finished);
    graph->setDataSource(oneColumnSource(std::move(keys), std::move(values)));
    if (!QTest::qWaitFor([&] { return spy.count() >= 1; }, 30000))
        return nullptr;
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(300);
    return graph;
}

void TestPipeline::aResizeWithANewRangeDrawsTheWholeView_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<QString>("order");
    QTest::addColumn<bool>("shown");
    for (const QString& order : { "range first", "resize first", "range at the replot" })
        for (const bool shown : { false, true })
            for (const auto& [name, scale] : { std::pair("linear", QCPScale()), std::pair("log", QCPScale::log()) })
                QTest::addRow("%s, %s, %s", name, qPrintable(order), shown ? "shown" : "not shown")
                    << scale << order << shown;
}

void TestPipeline::aResizeWithANewRangeDrawsTheWholeView()
{
    // The range grows as much as the axis: the pixels per key stay, and the recording is kept.
    QFETCH(QCPScale, scale);
    QFETCH(QString, order);
    QFETCH(bool, shown);
    if (shown)
    {
        mPlot->show();
        QVERIFY(QTest::qWaitForWindowExposed(mPlot));
    }
    auto* graph = drawnMillionRows(scale, QCPRange(1, 1e6), QCPRange(1e2, 1e3));
    QVERIFY(graph && graph->mL2Result);
    const auto width = [&] { return mPlot->axisRect()->rect().width(); };
    const double growth = double(width() + 200) / width();
    const double from = scale.toScale(1e2), to = scale.toScale(1e3);
    const QCPRange wider(1e2, scale.fromScale(from + (to - from) * growth));
    const int oldWidth = width();
    const auto setWider = [&] { mPlot->xAxis->setRange(wider); };

    if (order == "range first")
        setWider();
    if (order == "range at the replot")
        connect(mPlot, &QCustomPlot::beforeReplot, mPlot, setWider);
    mPlot->resize(mPlot->width() + 200, mPlot->height());
    if (order == "resize first")
        setWider();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(width(), oldWidth + 200);

    QTest::qWait(400); // past the 150 ms settle
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int columns = columnsDrawn(graph->mCore.recordedList(), *mPlot->xAxis);
    QVERIFY2(columns > width() * 9 / 10, qPrintable(QString("%1 of %2 columns").arg(columns).arg(width())));
}

void TestPipeline::aFreshFrameNeedsNoSettle_data()
{
    QTest::addColumn<bool>("resizeAndPan"); // else a zoom
    QTest::addColumn<bool>("askForTheFrame"); // else the range change alone brings it
    QTest::addColumn<bool>("visible");
    QTest::newRow("zoom") << false << true << true;
    QTest::newRow("zoom without a replot() call") << false << false << true;
    QTest::newRow("zoom of a hidden graph") << false << true << false;
    QTest::newRow("resize, then pan") << true << true << true;
}

void TestPipeline::aFreshFrameNeedsNoSettle()
{
    QFETCH(bool, resizeAndPan);
    QFETCH(bool, askForTheFrame);
    QFETCH(bool, visible);
    auto* graph = drawnMillionRows(QCPScale(), QCPRange(0, 1000), QCPRange(200, 400));
    QVERIFY(graph && graph->mL2Result);
    graph->setVisible(visible);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(50);
    const int recordings = graph->mCore.recordingCount();
    QSignalSpy replots(mPlot, &QCustomPlot::afterReplot);

    if (resizeAndPan)
        mPlot->resize(mPlot->width() + 200, mPlot->height());
    mPlot->xAxis->setRange(resizeAndPan ? QCPRange(300, 500) : QCPRange(250, 350));
    if (askForTheFrame)
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(50); // the frame the range change asks for by itself
    const auto frames = replots.count();
    QVERIFY(frames >= 1);

    QTest::qWait(400); // past the 150 ms settle
    QCOMPARE(replots.count(), frames);
    QCOMPARE(graph->mCore.recordingCount(), recordings + (visible ? 1 : 0));
}

void TestPipeline::aGraphHiddenDuringAPanIsRightWhenShown()
{
    auto* graph = drawnMillionRows(QCPScale(), QCPRange(0, 1000), QCPRange(200, 400));
    QVERIFY(graph && graph->mL2Result);
    graph->setVisible(false);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->xAxis->setRange(300, 500);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(400); // past the 150 ms settle

    graph->setVisible(true);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(columnsDrawn(graph->mCore.recordedList(), *mPlot->xAxis) > mPlot->axisRect()->rect().width() * 9 / 10);
}

void TestPipeline::aGraphOnlyMeasuredBeforeAPanIsRightWhenShown()
{
    // The range query makes a recording that no frame ever painted.
    auto* measured = drawnMillionRows(QCPScale(), QCPRange(0, 1000), QCPRange(200, 400));
    QVERIFY(measured && measured->mL2Result);
    measured->setVisible(false);
    mPlot->xAxis->setRange(600, 800);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(400);
    const int recordings = measured->mCore.recordingCount();
    QVERIFY(measured->drawnDataRange());
    QCOMPARE(measured->mCore.recordingCount(), recordings + 1);
    mPlot->xAxis->setRange(700, 900);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(400);

    measured->setVisible(true);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(columnsDrawn(measured->mCore.recordedList(), *mPlot->xAxis) > mPlot->axisRect()->rect().width() * 9 / 10);
}

void TestPipeline::anExportDoesNotSettleAPanOnTheScreen()
{
    auto* graph = drawnMillionRows(QCPScale(), QCPRange(0, 1000), QCPRange(200, 400));
    QVERIFY(graph && graph->mL2Result);
    mPlot->xAxis->setRange(300, 500);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->mCore.drawnForAnotherRange(graph->view()));
    const int recordings = graph->mCore.recordingCount();

    // Both draw the lines anew, and neither on the screen.
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(500, 300) }).isNull());
    QVERIFY(graph->drawnDataRange());
    QCOMPARE(graph->mCore.recordingCount(), recordings + 2);
    QVERIFY(graph->mCore.drawnForAnotherRange(graph->view()));

    QTRY_VERIFY_WITH_TIMEOUT(!graph->mCore.drawnForAnotherRange(graph->view()), 1500);
}

void TestPipeline::theBinsFitTheSizeTheyAreDrawnAt_data()
{
    QTest::addColumn<bool>("keysGoUp");
    QTest::addColumn<QSize>("exportBefore"); // empty: none
    QTest::addColumn<QSize>("window"); // of the last frame on the screen; empty: the export is what counts
    const QSize none;
    for (const bool up : { false, true })
    {
        const auto along = [up](int length) { return up ? QSize(300, length) : QSize(length, 300); };
        const char* keys = up ? "keys go up" : "keys go right";
        QTest::addRow("%s, the first frame", keys) << up << none << along(500);
        QTest::addRow("%s, the window grows", keys) << up << none << along(3000);
        QTest::addRow("%s, the window shrinks", keys) << up << none << along(400);
        QTest::addRow("%s, a small export, then a frame", keys) << up << along(150) << along(500);
        QTest::addRow("%s, a large export", keys) << up << along(3000) << none;
    }
}

void TestPipeline::theBinsFitTheSizeTheyAreDrawnAt()
{
    QFETCH(bool, keysGoUp);
    QFETCH(QSize, exportBefore);
    QFETCH(QSize, window);
    constexpr std::size_t rows = 1'000'000;
    std::vector<double> keys(rows), values(rows);
    for (std::size_t i = 0; i < rows; ++i)
    {
        keys[i] = 0.001 * double(i);
        values[i] = double(i % 2);
    }
    const auto keyAxis = keysGoUp ? mPlot->yAxis : mPlot->xAxis;
    mPlot->resize(keysGoUp ? QSize(300, 500) : QSize(500, 300));
    keyAxis->setRange(200, 400);
    auto* graph = mPlot->axisRect()->add<QCPGraph>(keyAxis, keysGoUp ? mPlot->xAxis : mPlot->yAxis).get();
    QSignalSpy spy(&graph->pipeline(), &QCPGraphPipeline::finished);
    graph->setDataSource(oneColumnSource(std::move(keys), std::move(values)));
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->mL2Result);
    QTest::qWait(300); // whatever the first frames started is over

    const auto keyPixels = [&] { return keysGoUp ? mPlot->axisRect()->height() : mPlot->axisRect()->width(); };
    int pixels = 0;
    if (!exportBefore.isEmpty())
    {
        if (!window.isEmpty())
            keyAxis->setRange(200, 401); // the export is the first to draw this view
        const auto noted = connect(mPlot, &QCustomPlot::afterLayout, mPlot, [&] { pixels = std::max(pixels, keyPixels()); });
        QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(exportBefore.width(), exportBefore.height()) }).isNull());
        disconnect(noted);
    }
    if (!window.isEmpty())
    {
        mPlot->resize(window);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        pixels = keyPixels();
    }

    const auto* line = recordedLine(graph->mCore.recordedList());
    QVERIFY(line);
    // A lowest and a highest value for each pixel of the view.
    const auto inView = std::ranges::count_if(*line->points, [&](const QPointF& p) { return keyAxis->range().contains(p.x()); });
    QVERIFY2(inView > 1.9 * pixels, qPrintable(QString("%1 points for %2 pixels").arg(inView).arg(pixels)));
}

void TestPipeline::anExportOfAnotherSizeAsksForNoFrame()
{
    auto* graph = drawnMillionRows(QCPScale(), QCPRange(0, 1000), QCPRange(200, 400));
    QVERIFY(graph && graph->mL2Result);
    QSignalSpy frames(mPlot, &QCustomPlot::afterReplot);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(3000, 300) }).isNull());
    const auto duringTheExport = frames.count();
    QTest::qWait(300);
    QCOMPARE(frames.count(), duringTheExport);
}

namespace {
// Notes the key range of the last recording made for the screen.
class NotingBand : public QCPFillBetween
{
public:
    mutable QCPRange screenRange;

protected:
    void draw(QCPDrawContext& context) const override
    {
        if (!context.exporting())
            screenRange = keyAxis()->range();
        QCPFillBetween::draw(context);
    }
};
}

void TestPipeline::aBandBetweenLinesOfAHiddenLayerSettles_data()
{
    QTest::addColumn<QCPRange>("range");
    QTest::addColumn<QSize>("exportBefore"); // the frame; empty: none
    QTest::addColumn<QSize>("exportAfter");
    QTest::addColumn<bool>("otherBandDrawnAgain");
    QTest::addColumn<int>("framesAtTheSettle");
    const QCPRange pan(-50, 150), zoom(-20, 80);
    const QSize none, same(500, 300), small(150, 100);
    QTest::newRow("pan") << pan << none << none << false << 1;
    QTest::newRow("pan, then an export") << pan << none << same << false << 1;
    QTest::newRow("pan, then a small export") << pan << none << small << false << 1;
    QTest::newRow("an export before the frame") << pan << same << none << false << 0;
    QTest::newRow("a small export before the frame") << pan << small << none << false << 0;
    QTest::newRow("a small export on each side of the frame") << pan << small << small << false << 0;
    QTest::newRow("the other band drawn again") << pan << none << none << true << 1;
    QTest::newRow("zoom") << zoom << none << none << false << 0;
    QTest::newRow("zoom, then an export") << zoom << none << same << false << 0;
}

void TestPipeline::aBandBetweenLinesOfAHiddenLayerSettles()
{
    QFETCH(QCPRange, range);
    QFETCH(QSize, exportBefore);
    QFETCH(QSize, exportAfter);
    QFETCH(bool, otherBandDrawnAgain);
    QFETCH(int, framesAtTheSettle);
    // Rows in one half of the view: too few for the band to bin them, so a pan keeps its recording.
    auto* first = drawnMillionRows(QCPScale(), QCPRange(0, 1000), QCPRange(-100, 100));
    auto* second = drawnMillionRows(QCPScale(), QCPRange(0, 1000), QCPRange(-100, 100));
    QVERIFY(first && second);
    const auto addBand = [&]
    {
        auto* band = mPlot->add<NotingBand>().get();
        band->setLines(QCPHandle<QCPGraph>(first), 0, QCPHandle<QCPGraph>(second), 0);
        return band;
    };
    const NotingBand* band = addBand();
    NotingBand* other = addBand();
    QVERIFY(mPlot->addLayer("lines"));
    first->setLayer("lines");
    second->setLayer("lines");
    mPlot->layer("lines")->setVisible(false);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(300);
    const auto exportAt = [&](QSize size) { return size.isEmpty() || !mPlot->toPixmap(QCPExportOptions { .size = QSize(size.width(), size.height()) }).isNull(); };

    mPlot->xAxis->setRange(range);
    QVERIFY(exportAt(exportBefore));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    if (otherBandDrawnAgain)
    {
        other->setBrush(Qt::blue);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QCOMPARE(other->screenRange, range);
        QVERIFY(band->screenRange != range);
    }
    QVERIFY(exportAt(exportAfter));
    QSignalSpy replots(mPlot, &QCustomPlot::afterReplot);
    QTest::qWait(400); // past the 150 ms settle
    QCOMPARE(band->screenRange, range);
    QCOMPARE(other->screenRange, range);
    QCOMPARE(replots.count(), framesAtTheSettle);
}

namespace {
class OutlinedBand : public QCPFillBetween
{
public:
    std::vector<QPointF> outline() const
    {
        std::vector<QPointF> points;
        for (const auto& command : mCore.recordedList().commands)
            if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
                for (const auto& side : { fill->upper, fill->lower })
                    points.insert(points.end(), side->begin(), side->end());
        return points;
    }
    // The lines are level: the keys where each side starts and ends in the view say what is seen.
    std::vector<std::pair<int, int>> seen() const
    {
        const QCPRange shown = keyAxis()->range();
        std::vector<std::pair<int, int>> sides; // pixels
        const auto pixelInView = [&](double key)
        { return qRound(keyAxis()->coordToPixel(std::clamp(key, shown.lower, shown.upper))); };
        for (const auto& command : mCore.recordedList().commands)
            if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
                for (const auto& side : { fill->upper, fill->lower })
                    if (!side->empty())
                        sides.emplace_back(pixelInView(side->front().x()), pixelInView(side->back().x()));
        return sides;
    }
    bool isInView() const
    {
        const QCPRange shown = keyAxis()->range();
        return std::ranges::any_of(outline(), [&](const QPointF& point) { return shown.contains(point.x()); });
    }
};

// Two lines, the band between them and their plot, which has shown the view 0..200.
struct BandedPlot
{
    std::unique_ptr<QCustomPlot> plot = std::make_unique<QCustomPlot>();
    QCPGraph* first = nullptr;
    QCPGraph* second = nullptr;
    OutlinedBand* band = nullptr;
    QString bandIs; // how the band is hidden, or "shown"

    QCPGraph* addLine(double firstKey, double value)
    {
        constexpr std::size_t rows = 100'000;
        std::vector<double> keys(rows), values(rows, value);
        for (std::size_t i = 0; i < rows; ++i)
            keys[i] = firstKey + 0.01 * double(i);
        auto* line = plot->add<QCPGraph>().get();
        line->setLayer("lines");
        QSignalSpy spy(&line->pipeline(), &QCPGraphPipeline::finished);
        line->setDataSource(oneColumnSource(std::move(keys), std::move(values)));
        return QTest::qWaitFor([&] { return spy.count() >= 1; }, 30000) ? line : nullptr;
    }
    OutlinedBand* addBand()
    {
        auto* added = plot->add<OutlinedBand>().get();
        added->setLines(QCPHandle<QCPGraph>(first), 0, QCPHandle<QCPGraph>(second), 0);
        return added;
    }
    void hideLines(const QString& how)
    {
        if (how == "hidden by themselves")
            for (QCPGraph* line : { first, second })
                line->setVisible(false);
        else if (how != "shown")
            plot->layer("lines")->setVisible(false);
    }
    void hideBand()
    {
        if (bandIs == "hidden by its layer")
            plot->layer("band")->setVisible(false);
        else if (bandIs != "shown")
            band->setVisible(false);
    }
    void showEverything()
    {
        for (const char* layer : { "lines", "band" })
            plot->layer(layer)->setVisible(true);
        for (QCPLayerable* one : std::initializer_list<QCPLayerable*> { first, second, band })
            one->setVisible(true);
    }
    void frame() { plot->replot(QCustomPlot::rpImmediateRefresh); }
};

void changeTheView(QCustomPlot& plot, const QString& event)
{
    QCPAxis& axis = *plot.xAxis;
    const auto frame = [&] { plot.replot(QCustomPlot::rpImmediateRefresh); };
    const int oldWidth = plot.axisRect()->rect().width();
    if (event.contains("resize"))
        plot.resize(plot.width() + 200, plot.height());
    if (event == "zoom")
        axis.setRange(0, 600);
    else if (event == "resize that keeps the pixels per key")
        axis.setRange(0, 200.0 * (oldWidth + 200) / oldWidth);
    else if (event == "other axis scale")
    {
        axis.setRange(10, 400);
        axis.setScale(QCPScale::log());
    }
    else
        axis.setRange(200, 400);
    if (event == "pan without a replot() call")
        return;
    frame();
    if (event == "pan and back")
    {
        axis.setRange(0, 200);
        frame();
    }
    if (event == "pan, then an export")
        QVERIFY(!plot.toPixmap(QCPExportOptions { .size = QSize(150, 100) }).isNull());
}
}

void TestPipeline::aBandIsDrawnForThePresentRange_data()
{
    QTest::addColumn<QString>("lines");
    QTest::addColumn<QString>("event");
    QTest::addColumn<bool>("onlyMoves"); // the frames move the recordings, until the settle
    QTest::addColumn<bool>("emptyAtFirst"); // the lines share no key in the first view, but beside it
    const std::pair<const char*, bool> events[] = {
        { "pan", true }, { "pan without a replot() call", true }, { "pan, then an export", true },
        { "pan and back", false }, { "zoom", false }, { "resize that keeps the pixels per key", true },
        { "resize, then pan", false }, { "other axis scale", false } };
    for (const char* lines : { "shown", "hidden after a frame", "never drawn", "hidden by themselves" })
        for (const auto& [event, onlyMoves] : events)
            for (const bool empty : { false, true })
            {
                QTest::addRow("lines %s, %s, %s band", lines, event, empty ? "empty" : "filled")
                    << QString(lines) << QString(event) << onlyMoves << empty;
            }
}

void TestPipeline::aBandIsDrawnForThePresentRange()
{
    QFETCH(QString, lines);
    QFETCH(QString, event);
    QFETCH(bool, onlyMoves);
    QFETCH(bool, emptyAtFirst);
    const bool scaleChanges = !onlyMoves && event != "pan and back";
    std::vector<BandedPlot> plots;
    for (const QString& bandIs : { "shown", "hidden by itself", "hidden by its layer", "never drawn" })
    {
        BandedPlot& shown = plots.emplace_back();
        shown.bandIs = bandIs;
        shown.plot->resize(500, 300);
        shown.plot->xAxis->setRange(0, 200);
        QVERIFY(shown.plot->addLayer("lines") && shown.plot->addLayer("band"));
        shown.plot->layer("lines")->setVisible(lines != "never drawn");
        // Rows in a quarter of the view: too few for the band to bin them, so a pan keeps its recording.
        shown.first = shown.addLine(150, 0);
        shown.second = shown.addLine(emptyAtFirst ? 250 : 150, 1);
        QVERIFY(shown.first && shown.second);
        shown.band = shown.addBand();
        shown.band->setLayer("band");
        if (bandIs == "never drawn")
            shown.hideBand();
        shown.frame();
        QCOMPARE(shown.first->mCore.hasRecording(), lines != "never drawn");
        QCOMPARE(shown.band->isInView(), !emptyAtFirst && bandIs != "never drawn");
        shown.hideLines(lines);
        shown.hideBand();
        shown.frame();
    }
    // The settle is not waited for but made here: on a slow machine its 150 ms end before the frames
    // of the change are drawn, or in another turn of the event loop for each line.
    const auto drawWhatWasAskedFor = [](const BandedPlot& shown)
    { return QTest::qWaitFor([&] { return !shown.plot->isRepaintQueued(); }); };
    const auto linesThatWait = [](const BandedPlot& shown)
    {
        std::vector<QCPGraph*> waiting;
        for (QCPGraph* line : { shown.first, shown.second })
            if (line->mViewportDebounce.isActive())
                waiting.push_back(line);
        return waiting;
    };
    for (const BandedPlot& shown : plots)
    {
        QVERIFY(drawWhatWasAskedFor(shown));
        changeTheView(*shown.plot, event);
        const std::vector<QCPGraph*> waiting = linesThatWait(shown);
        QCOMPARE(waiting.size(), 2u);
        for (QCPGraph* line : waiting)
            line->mViewportDebounce.stop();
        QVERIFY(drawWhatWasAskedFor(shown)); // the frame the range change asks for by itself

        const QSignalSpy frames(shown.plot.get(), &QCustomPlot::afterReplot);
        for (QCPGraph* line : waiting)
            line->redrawMovedLines();
        QVERIFY(drawWhatWasAskedFor(shown));
        // A line hidden by itself hides its band.
        const bool onTheScreen = lines == "shown" || (shown.bandIs == "shown" && lines != "hidden by themselves");
        QVERIFY2(frames.count() == (onlyMoves && onTheScreen ? 1 : 0),
                 qPrintable(QString("band %1: %2 frames at the settle").arg(shown.bandIs).arg(frames.count())));
    }
    for (BandedPlot& shown : plots)
    {
        shown.showEverything();
        const OutlinedBand* madeNow = shown.addBand();
        shown.frame();
        QCOMPARE(madeNow->isInView(), !(emptyAtFirst && event == "pan and back"));
        // A change of scale leaves a narrower recording: the same in the view, less beside it.
        const bool asWanted = scaleChanges ? shown.band->seen() == madeNow->seen()
                                           : shown.band->outline() == madeNow->outline();
        QVERIFY2(asWanted, qPrintable("band " + shown.bandIs + ": not that of the present range"));
    }
}

namespace {
// Counts the values read.
class CountingRows final : public SyntheticLargeMultiSource
{
public:
    using SyntheticLargeMultiSource::SyntheticLargeMultiSource;
    double valueAt(int column, qsizetype i) const override
    {
        mRead.fetch_add(1, std::memory_order_relaxed);
        return SyntheticLargeMultiSource::valueAt(column, i);
    }
    qint64 takeCount() const { return mRead.exchange(0); }

private:
    mutable std::atomic<qint64> mRead { 0 };
};
}

void TestPipeline::anExportBeforeTheSummaryMakesOne()
{
    constexpr int rows = 500'000;
    mPlot->resize(500, 300);
    mPlot->xAxis->setRange(0, rows);
    JobsHeldBack jobs(*mPlot);
    auto* graph = mPlot->add<QCPGraph>().get();
    const auto source = std::make_shared<CountingRows>(rows, 1);
    graph->setDataSource(source);

    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(500, 300) }).isNull());
    const auto first = source->takeCount();
    QVERIFY2(first < 1.5 * rows, qPrintable(QString::number(first))); // each row once, and those of a few slots
    const auto* line = recordedLine(graph->mCore.recordedList());
    QVERIFY(line && line->points->size() > 500);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(800, 300) }).isNull());
    QVERIFY(source->takeCount() < rows / 10);

    // The screen still waits for its job, and that one lands.
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!graph->mL1Cache && !graph->mL2Result);
    jobs.open();
    QTRY_VERIFY_WITH_TIMEOUT(graph->mL1Cache, 5000);
    QVERIFY(!graph->busy());
}

void TestPipeline::anExportOfEditedRowsLeavesTheScreenAlone_data()
{
    QTest::addColumn<bool>("coloured");
    QTest::newRow("plain") << false;
    QTest::newRow("coloured") << true;
}

void TestPipeline::anExportOfEditedRowsLeavesTheScreenAlone()
{
    QFETCH(bool, coloured);
    constexpr int rows = 200'000;
    std::vector<double> keys(rows), values(rows);
    for (int i = 0; i < rows; ++i)
    {
        keys[std::size_t(i)] = i;
        values[std::size_t(i)] = i % 2;
    }
    mPlot->resize(500, 300);
    mPlot->xAxis->setRange(0, rows + 10);
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(std::move(keys), std::move(values));
    QTRY_VERIFY_WITH_TIMEOUT(graph->mL1Cache, 5000);
    JobsHeldBack jobs(*mPlot);
    for (int i = 0; i < 3; ++i)
        graph->addData(rows - 3 + i + 0.5, 5.0); // between two rows: a job makes the next summary
    if (coloured)
        graph->setColorValues(std::vector<double>(rows + 3, 1.0));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!graph->mL1Cache && graph->mL2Result);
    const auto oldBins = graph->mL2Result;
    const auto points = [&] { return std::vector<QPointF>(*recordedLine(graph->mCore.recordedList())->points); };
    const auto onScreen = points();
    QSignalSpy frames(mPlot, &QCustomPlot::afterReplot);

    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(900, 300) }).isNull());
    const auto framesOfTheExport = frames.count();
    const auto* exported = recordedLine(graph->mCore.recordedList());
    QCOMPARE(std::ranges::max(*exported->points, {}, &QPointF::y).y(), 5.0); // the new rows
    QVERIFY(exported->points->size() > 1.8 * 800);
    QCOMPARE(bool(exported->colours), coloured);
    QTest::qWait(300);
    QCOMPARE(frames.count(), framesOfTheExport);

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!graph->mL1Cache);
    QCOMPARE(graph->mL2Result, oldBins);
    QVERIFY(points().size() == onScreen.size());
    QVERIFY(std::ranges::max(points(), {}, &QPointF::y).y() < 5.0);

    jobs.open();
    QTRY_VERIFY_WITH_TIMEOUT(graph->mL1Cache, 5000);
    QCOMPARE(graph->mL1Cache->rowCount, rows + 3);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(std::ranges::max(points(), {}, &QPointF::y).y(), 5.0);
}

void TestPipeline::anExportRightAfterColouringIsColoured()
{
    constexpr int rows = 200'000;
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    mPlot->resize(500, 300);
    mPlot->xAxis->setRange(0, rows);
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(std::move(keys), std::vector<double>(rows, 1.0));
    QTRY_VERIFY_WITH_TIMEOUT(graph->mL1Cache, 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    JobsHeldBack jobs(*mPlot);
    graph->setColorValues(std::vector<double>(rows, 1.0)); // the bins there are know no row numbers
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(500, 300) }).isNull());
    const auto* line = recordedLine(graph->mCore.recordedList());
    QVERIFY(line && line->colours);
    QVERIFY(line->points->size() < 10'000); // thinned
}

void TestPipeline::aBandInAnExportFollowsTheNewBins()
{
    BandedPlot shown;
    shown.plot->resize(500, 300);
    shown.plot->xAxis->setRange(0, 1000);
    QVERIFY(shown.plot->addLayer("lines"));
    JobsHeldBack jobs(*shown.plot);
    for (QCPGraph** line : { &shown.first, &shown.second })
    {
        *line = shown.plot->add<QCPGraph>().get();
        std::vector<double> keys(100'000);
        for (std::size_t i = 0; i < keys.size(); ++i)
            keys[i] = 0.01 * double(i);
        std::vector<double> values(keys.size());
        const double base = line == &shown.first ? 0 : 10;
        std::ranges::transform(keys, values.begin(), [&](double key) { return base + std::sin(1000 * key); });
        (*line)->setAdaptiveSampling(false);
        (*line)->setData(std::move(keys), std::move(values));
    }
    shown.band = shown.addBand();
    QVERIFY(!shown.plot->toPixmap(QCPExportOptions { .size = QSize(500, 300) }).isNull());

    // Not thinned again for the pixels, a line draws the bins one by one. The band is thinned: it has
    // values of theirs from the same pixel, and nothing else.
    std::vector<QPointF> ofTheLines;
    for (const QCPGraph* line : { shown.first, shown.second })
    {
        const auto* bins = recordedLine(line->mCore.recordedList());
        QVERIFY(bins && bins->points->size() > 500 && bins->points->size() < 10'000); // all rows: 100 000
        ofTheLines.insert(ofTheLines.end(), bins->points->begin(), bins->points->end());
    }
    const auto band = shown.band->outline();
    QVERIFY(band.size() > 1000);
    const double pixel = 1000.0 / shown.plot->axisRect()->width();
    const auto isABin = [&](const QPointF& point)
    {
        return std::ranges::any_of(ofTheLines, [&](const QPointF& bin)
                                   { return std::abs(bin.x() - point.x()) < pixel && std::abs(bin.y() - point.y()) < 1e-9; });
    };
    const auto elsewhere = std::ranges::count_if(band, [&](const QPointF& point)
                                                 { return point.x() <= 1000 && !isABin(point); });
    QCOMPARE(elsewhere, 0);
}

void TestPipeline::anExportDrawsTheShownRowsNotTheStagedOnes()
{
    constexpr int rows = 120'000;
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    mPlot->resize(500, 300);
    mPlot->xAxis->setRange(0, rows);
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(keys, std::vector<double>(rows, 1.0));
    QTRY_VERIFY_WITH_TIMEOUT(graph->mL1Cache, 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    JobsHeldBack jobs(*mPlot);
    graph->addData(rows, 1.0);
    graph->setDeferredDataSwap(true);
    graph->setData(keys, std::vector<double>(rows, 2.0));
    QVERIFY(graph->hasPendingData());

    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(500, 300) }).isNull());
    const auto* line = recordedLine(graph->mCore.recordedList());
    QVERIFY(line);
    for (const QPointF& p : *line->points)
        QCOMPARE(p.y(), 1.0);
}

void TestPipeline::aBandOfARemovedLineIsEmptyAfterAPan()
{
    BandedPlot shown;
    shown.plot->xAxis->setRange(0, 200);
    QVERIFY(shown.plot->addLayer("lines"));
    shown.first = shown.addLine(100, 0);
    shown.second = shown.addLine(100, 1);
    QVERIFY(shown.first && shown.second);
    shown.band = shown.addBand();
    shown.frame();
    QVERIFY(!shown.band->outline().empty());
    changeTheView(*shown.plot, "pan");
    shown.plot->removeGraph(QCPHandle<QCPGraph>(shown.second));
    QTest::qWait(250); // past the 150 ms settle
    QVERIFY(shown.band->outline().empty());
}

void TestPipeline::aLineCrossesAViewWithoutRows()
{
    // 100 000 rows on 0..100, as many on 200..300, and a view between them.
    std::vector<double> keys(200'000), values(200'000);
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        keys[i] = (i < 100'000 ? 0.001 : 100.001) + 0.001 * double(i);
        values[i] = i < 100'000 ? -0.5 : 0.5;
    }
    auto* graph = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(&graph->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setRange(110, 190);
    mPlot->yAxis->setRange(-1, 1);
    graph->setGapThreshold(0);
    graph->setDataSource(oneColumnSource(std::move(keys), std::move(values)));
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);

    for (const QCPScale& scale : { QCPScale(), QCPScale::log() })
    {
        mPlot->xAxis->setScale(scale);
        mPlot->xAxis->setRange(110, 190);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QVERIFY(graph->mL2Result);
        QVERIFY(graph->mCore.recordedPolylinePointCount() >= 2);
        QCOMPARE(graph->mCore.recordedPolylineNaNs(), 0);

        // The bins say nothing of the rows beside the view: a pan is drawn at once, not when it settles.
        mPlot->xAxis->setRange(150, 230);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QVERIFY(columnsDrawn(graph->mCore.recordedList(), *mPlot->xAxis) > mPlot->axisRect()->rect().width() / 4);
    }
    graph->setGapThreshold(qcp::algo::kDefaultGapThreshold);
    mPlot->xAxis->setRange(110, 190);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(graph->mCore.recordedPolylineNaNs(), 1);
}

void TestPipeline::aLoneRowBesideAHoleLeavesTheRawRowsThinned_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<QCPRange>("rows"); // of the 50 000 rows beside the lone one
    QTest::addColumn<double>("loneKey");
    QTest::addColumn<QCPRange>("view");
    QTest::addColumn<bool>("coloured");
    const QCPRange rows(0, 5000), left(0, 1000), right(4000, 5000);
    for (const bool coloured : { false, true })
        for (const double hole : { 5000.0, 9000.0, 1e9 })
        {
            const char* lines = coloured ? "coloured" : "plain";
            QTest::addRow("hole of %g at the left, %s", hole, lines)
                << QCPScale() << rows << -hole << left << coloured;
            QTest::addRow("hole of %g at the right, %s", hole, lines)
                << QCPScale() << rows << 5000 + hole << right << coloured;
        }
    QTest::newRow("a key of zero on a log axis")
        << QCPScale::log() << QCPRange(1, 1000) << 0.0 << QCPRange(1, 100) << false;
    QTest::newRow("a small span below zero on a log axis")
        << QCPScale::log() << QCPRange(1e-4, 1e-1) << -1e-3 << QCPRange(1e-4, 1e-2) << false;
}

void TestPipeline::aLoneRowBesideAHoleLeavesTheRawRowsThinned()
{
    // The draw takes one row outside the key window: it must not make the rows look too few to thin.
    QFETCH(QCPScale, scale);
    QFETCH(QCPRange, rows);
    QFETCH(double, loneKey);
    QFETCH(QCPRange, view);
    QFETCH(bool, coloured);
    constexpr int count = 50'000;
    std::vector<double> keys(count), values(count);
    const double from = scale.toScale(rows.lower), to = scale.toScale(rows.upper);
    for (int i = 0; i < count; ++i)
    {
        keys[std::size_t(i)] = scale.fromScale(from + (to - from) * i / (count - 1));
        values[std::size_t(i)] = i % 101 == 50 ? qQNaN() : std::sin(i * 0.01);
    }
    mPlot->resize(1000, 300);
    mPlot->xAxis->setScale(scale);
    mPlot->xAxis->setRange(view);
    const auto drawn = [&](const std::vector<double>& k, const std::vector<double>& v)
    {
        auto* graph = mPlot->add<QCPGraph>().get();
        graph->setDataSource(oneColumnSource(std::vector(k), std::vector(v)));
        if (coloured)
            graph->setColorValues(std::vector<double>(k.size(), 1.0));
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        return std::pair(graph->mCore.recordedPolylinePointCount(), graph->mCore.recordedPolylineNaNs());
    };
    const auto [pointsAlone, breaksAlone] = drawn(keys, values);
    QVERIFY(pointsAlone > 1000 && pointsAlone < 8000);
    QCOMPARE(breaksAlone, 0);

    const bool atTheLeft = loneKey < keys.front();
    keys.insert(atTheLeft ? keys.begin() : keys.end(), loneKey);
    values.insert(atTheLeft ? values.begin() : values.end(), 0.0);
    const auto [points, breaks] = drawn(keys, values);
    QVERIFY2(std::abs(points - pointsAlone) <= 8,
             qPrintable(QString("%1 points, %2 without the lone row").arg(points).arg(pointsAlone)));
    QVERIFY(breaks <= 1); // the hole itself
}

namespace {
// Rows of value 1 that the source itself draws at 2, every one of them: a resampled level of the user.
class SelfDrawnSource : public QCPDataSource
{
public:
    explicit SelfDrawnSource(std::vector<double> keys) : mKeys(std::move(keys)) { }
    int columnCount() const override { return 1; }
    qsizetype size() const override { return qsizetype(mKeys.size()); }
    double keyAt(qsizetype i) const override { return mKeys[std::size_t(i)]; }
    double valueAt(int, qsizetype) const override { return 1.0; }
    qsizetype findBegin(double key, bool expanded) const override { return qcp::algo::findBegin(mKeys, key, expanded); }
    qsizetype findEnd(double key, bool expanded) const override { return qcp::algo::findEnd(mKeys, key, expanded); }
    QCPRange keyRange(bool& found, QCP::SignDomain) const override
    {
        found = true;
        return QCPRange(mKeys.front(), mKeys.back());
    }
    QCPRange valueRange(int, bool& found, QCP::SignDomain, const QCPRange&) const override
    {
        found = true;
        return QCPRange(1, 2);
    }
    std::vector<QPointF> linesInData(int, qsizetype begin, qsizetype end, double, std::vector<qsizetype>* rows,
                                     const QCPScale&, bool) const override
    {
        std::vector<QPointF> line;
        if (rows)
            rows->clear();
        for (qsizetype i = begin; i < end; ++i)
        {
            line.emplace_back(keyAt(i), 2.0);
            if (rows)
                rows->push_back(i);
        }
        return line;
    }

private:
    std::vector<double> mKeys;
};

}

void TestPipeline::theSourcesOwnLinesAreAskedInEveryView_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<double>("loneKey"); // before the 50 000 others
    QTest::addColumn<double>("step"); // of those, from 1 on
    QTest::addColumn<QCPRange>("view");
    for (const double lower : { 1.0, 10.0, 100.0, 1000.0, 10000.0 })
        QTest::addRow("log axis with a key of 0, view from %g", lower) << QCPScale::log() << 0.0 << 1.0 << QCPRange(lower, 50'000);
    for (const double hole : { 7000.0, 9000.0, 1e6 })
        QTest::addRow("linear axis, hole of %g", hole) << QCPScale() << 1.0 - hole << 0.1 << QCPRange(1, 1001);
    QTest::addRow("symlog axis") << QCPScale::symlog(1) << -1e300 << 1.0 << QCPRange(1, 100);
}

void TestPipeline::theSourcesOwnLinesAreAskedInEveryView()
{
    QFETCH(QCPScale, scale);
    QFETCH(double, loneKey);
    QFETCH(QCPRange, view);
    QFETCH(double, step);
    std::vector<double> keys { loneKey };
    for (int i = 0; i < 50'000; ++i)
        keys.push_back(1.0 + i * step);
    mPlot->resize(1000, 300);
    mPlot->xAxis->setScale(scale);
    mPlot->xAxis->setRange(view);
    auto* graph = mPlot->add<QCPGraph>().get();
    auto source = std::make_shared<SelfDrawnSource>(keys);
    graph->setDataSource(source);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const auto* line = recordedLine(graph->mCore.recordedList());
    QVERIFY(line);
    const QCPRange window = qcp::algo::lineCacheKeyRange(view, scale);
    // Every row the draw takes, once, as the source draws it.
    const std::vector<QPointF> expected
        = source->linesInData(0, source->findBegin(window.lower, true), source->findEnd(window.upper, true), 0.0, nullptr, scale, false);
    QCOMPARE(line->points->size(), expected.size());
    QVERIFY(*line->points == expected);
}

void TestPipeline::aGapStaysAGapWhereverTheWindowEnds_data()
{
    QTest::addColumn<bool>("mirrored");
    QTest::addColumn<bool>("thinned");
    QTest::addColumn<double>("firstView"); // where the first one starts, all are 1000 long
    QTest::addColumn<double>("viewStep");
    QTest::addColumn<int>("views");
    for (const bool mirrored : { false, true })
        for (const bool thinned : { false, true })
        {
            const char* line = thinned ? "thinned" : "every row";
            const char* side = mirrored ? "right" : "left";
            QTest::addRow("window ends beside the gap, %s, %s", side, line) << mirrored << thinned << 960.0 << 1.0 << 40;
            QTest::addRow("window ends in the gap, %s, %s", side, line) << mirrored << thinned << 1000.0 << 1.0 << 100;
        }
}

void TestPipeline::aGapStaysAGapWhereverTheWindowEnds()
{
    // The step from 0 to 600 is a gap only next to the steps of 10 before it: the one after it is 700.
    QFETCH(bool, mirrored);
    QFETCH(bool, thinned);
    QFETCH(double, firstView);
    QFETCH(double, viewStep);
    QFETCH(int, views);
    std::vector<double> keys;
    for (int key = -1000; key <= 0; key += 10)
        keys.push_back(key);
    keys.push_back(600);
    for (int i = 0; i < 30'000; ++i)
        keys.push_back(1300 + 0.05 * i);
    keys.push_back(1e7);
    const auto placed = [&](double lower, double upper) { return mirrored ? QCPRange(-upper, -lower) : QCPRange(lower, upper); };
    if (mirrored)
    {
        std::ranges::reverse(keys);
        std::ranges::transform(keys, keys.begin(), std::negate());
    }
    mPlot->resize(1000, 300);
    mPlot->xAxis->setRange(placed(firstView, firstView + 1000));
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setAdaptiveSampling(thinned);
    const std::size_t rows = keys.size();
    graph->setDataSource(oneColumnSource(std::move(keys), std::vector<double>(rows, 1.0)));
    const auto crossesTheGap = [&]
    {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        const auto* line = recordedLine(graph->mCore.recordedList());
        const auto isBefore = [&](const QPointF& p) { return (mirrored ? -p.x() : p.x()) < 300; };
        return !line || std::ranges::adjacent_find(*line->points, [&](const QPointF& a, const QPointF& b)
                                                   { return std::isfinite(a.x()) && std::isfinite(b.x())
                                                         && isBefore(a) != isBefore(b); }) != line->points->end();
    };
    int wrong = 0, wrongAfterAPan = 0;
    for (int i = 0; i < views; ++i)
    {
        const double lower = firstView + i * viewStep;
        mPlot->xAxis->setRange(placed(lower - 5000, lower + 5000)); // a zoom: the next view is recorded anew
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        mPlot->xAxis->setRange(placed(lower, lower + 1000)); // the narrow window of a zoom
        wrong += crossesTheGap();
        mPlot->xAxis->setRange(placed(lower + 1500, lower + 2500));
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        mPlot->xAxis->setRange(placed(lower, lower + 1000)); // the wide window of a pan
        wrong += crossesTheGap();
        const int recordings = graph->mCore.recordingCount();
        mPlot->xAxis->setRange(placed(0, 1000));
        wrongAfterAPan += crossesTheGap();
        QCOMPARE(graph->mCore.recordingCount(), recordings + (lower > 1000 ? 1 : 0));
    }
    QCOMPARE(wrong, 0);
    QCOMPARE(wrongAfterAPan, 0);
}

namespace {
// Draws the rows it is asked for as if there were no others.
class SourceThatSeesOnlyTheRowsAskedFor final : public SelfDrawnSource
{
public:
    using SelfDrawnSource::SelfDrawnSource;
    std::vector<QPointF> linesInData(int column, qsizetype begin, qsizetype end, double pixelsPerKey,
                                     std::vector<qsizetype>*, const QCPScale& scale, bool) const override
    {
        std::vector<double> keys, values;
        for (qsizetype i = begin; i < end; ++i)
        {
            keys.push_back(keyAt(i));
            values.push_back(valueAt(column, i));
        }
        return qcp::algo::linesInData(keys, values, 0, end - begin, pixelsPerKey, nullptr, gapThreshold(), nullptr, scale);
    }
};
}

void TestPipeline::aFarRowStaysApartForASourceThatSeesOnlyTheRowsAskedFor_data()
{
    QTest::addColumn<bool>("mirrored");
    QTest::newRow("far row at the right") << false;
    QTest::newRow("far row at the left") << true;
}

void TestPipeline::aFarRowStaysApartForASourceThatSeesOnlyTheRowsAskedFor()
{
    QFETCH(bool, mirrored);
    std::vector<double> keys;
    for (int i = 0; i < 30'000; ++i)
        keys.push_back(0.05 * i);
    keys.push_back(1e7);
    if (mirrored)
    {
        std::ranges::reverse(keys);
        std::ranges::transform(keys, keys.begin(), std::negate());
    }
    mPlot->resize(1000, 300);
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setDataSource(std::make_shared<SourceThatSeesOnlyTheRowsAskedFor>(std::move(keys)));
    int wrong = 0;
    for (int lower = 0; lower < 140; ++lower)
    {
        mPlot->xAxis->setRange(mirrored ? QCPRange(-lower - 1000, -lower) : QCPRange(lower, lower + 1000));
        graph->update(); // each view is recorded anew
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        const auto* line = recordedLine(graph->mCore.recordedList());
        QVERIFY(line);
        QVERIFY(line->points->size() < 15'000); // thinned
        wrong += std::ranges::adjacent_find(*line->points, [](const QPointF& a, const QPointF& b)
                                            { return std::abs(b.x() - a.x()) > 1e6; }) != line->points->end();
    }
    QCOMPARE(wrong, 0);
}

void TestPipeline::theRowsOutsideJoinTheThinnedLine_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<bool>("viewed"); // a row major view, else columns
    QTest::addColumn<bool>("atTheRight");
    QTest::addColumn<int>("rowsInside");
    QTest::addColumn<int>("nanRow"); // counted from the lone row, which is 0; -1: none
    for (const auto& [name, scale] : { std::pair("linear", QCPScale()), std::pair("log", QCPScale::log()),
                                       std::pair("symlog", QCPScale::symlog(1)) })
        for (const bool right : { false, true })
            for (const int nan : { -1, 0, 1, 2 })
                for (const int rows : { 1, 2, 20'000 })
                    for (const bool viewed : { false, true })
                        QTest::addRow("%s, %s, %d rows inside, NaN %d, %s", name, right ? "right" : "left", rows, nan,
                                      viewed ? "viewed" : "owned")
                            << scale << viewed << right << rows << nan;
}

void TestPipeline::theRowsOutsideJoinTheThinnedLine()
{
    QFETCH(QCPScale, scale);
    QFETCH(bool, viewed);
    QFETCH(bool, atTheRight);
    QFETCH(int, rowsInside);
    QFETCH(int, nanRow);
    // Mirrored for the right side: on a log axis the keys are then negative, up to a key of 0.
    std::vector<double> keys { scale.isLog() ? 0.0 : -1e7 }, values(std::size_t(rowsInside) + 1, 1.0);
    for (int i = 0; i < rowsInside; ++i)
        keys.push_back(100.0 + i * 0.01);
    if (nanRow >= 0 && nanRow <= rowsInside)
        values[std::size_t(nanRow)] = qQNaN();
    std::vector<double> colours(keys.size(), 0.0);
    colours.front() = 1.0;
    QCPRange view(100, 300);
    if (atTheRight)
    {
        for (auto* column : { &keys, &values, &colours })
            std::reverse(column->begin(), column->end());
        for (double& key : keys)
            key = -key;
        view = QCPRange(-300, -100);
    }
    std::vector<double> matrix;
    for (std::size_t i = 0; i < keys.size(); ++i)
        matrix.insert(matrix.end(), { values[i], 0.0 });
    mPlot->resize(1000, 300);
    mPlot->xAxis->setScale(scale);
    mPlot->xAxis->setRange(view);
    auto* graph = mPlot->add<QCPGraph>().get();
    if (viewed)
        graph->setDataSource(std::make_shared<QCPRowMajorDataSource<double, double>>(
            std::span<const double>(keys), matrix.data(), int(keys.size()), 1, 2, qcp::unowned));
    else
        graph->setDataSource(oneColumnSource(std::vector(keys), std::vector(values)));
    graph->setColorValues(std::vector(colours));

    // The far point of the line, whether a break follows it, and how many points are in its colour.
    struct Edge
    {
        double key = qQNaN();
        bool breaks = false;
        qsizetype inItsColour = 0, points = 0;
    };
    const auto edgeDrawn = [&]
    {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        const auto* line = recordedLine(graph->mCore.recordedList());
        if (!line)
            return Edge {};
        std::vector<QPointF> points = *line->points;
        std::vector<QRgb> shown = line->colours ? *line->colours : std::vector<QRgb>(points.size());
        if (atTheRight)
        {
            std::ranges::reverse(points);
            std::ranges::reverse(shown);
        }
        const auto far = std::ranges::find_if(points, [](const QPointF& p) { return std::isfinite(p.x()); });
        if (far == points.end())
            return Edge {};
        const QRgb itsColour = shown[std::size_t(far - points.begin())];
        qsizetype coloured = 0;
        for (std::size_t i = 0; i < points.size(); ++i)
            coloured += std::isfinite(points[i].x()) && shown[i] == itsColour;
        return Edge { far->x(), far + 1 != points.end() && std::isnan((far + 1)->x()),
                      coloured, qsizetype(points.size()) };
    };
    const Edge thinned = edgeDrawn();
    graph->setAdaptiveSampling(false);
    const Edge everyRow = edgeDrawn();

    if (rowsInside > 2)
        QVERIFY(thinned.points < everyRow.points / 2);
    if (std::isnan(everyRow.key))
    {
        QVERIFY(std::isnan(thinned.key));
        return;
    }
    QVERIFY2(std::abs(thinned.key - everyRow.key) < 0.3, qPrintable(QString("%1, not %2").arg(thinned.key).arg(everyRow.key)));
    QCOMPARE(thinned.breaks, everyRow.breaks);
    if (nanRow != 0)
        QCOMPARE(thinned.inItsColour, rowsInside > 2 ? 1 : everyRow.inItsColour);
}

void TestPipeline::fillThinningOnSymlog()
{
    // Fill rows are binned by pixel; on a symlog axis the bins are equal spans of scale space.
    const QCPScale symlog = QCPScale::symlog(2);
    auto* g = mPlot->add<QCPGraph>().get();
    mPlot->xAxis->setScale(symlog);
    mPlot->xAxis->setRange(-1e6, 1e6);
    mPlot->yAxis->setRange(-1, 1);
    // A real pixel width: the binning is a pixel decision, and an unlaid-out rect is 0 px wide.
    mPlot->resize(400, 300);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int width = mPlot->axisRect()->rect().width();
    QVERIFY2(width > 100, qPrintable(QString("axis rect is %1 px wide").arg(width)));

    const int n = 4000;
    const double keysLo = symlog.toScale(-1e6);
    const double keysHi = symlog.toScale(1e6);
    std::vector<qcp::fill::StripPoint> rows;
    rows.reserve(n);
    for (int i = 0; i < n; ++i)
        rows.push_back({ symlog.fromScale(keysLo + (keysHi - keysLo) * i / (n - 1)), 0.0,
                         (i % 2) ? 1.0 : -1.0, false, i });
    const auto spans = qcp::fill::binnedWhenDense(*g->keyAxis(), std::move(rows));
    QVERIFY2(spans.size() >= 2, "the fill was binned");

    // Four bins per pixel, so a full scan is about 4 * width spans: a 0 px rect would say 4.
    QVERIFY2(spans.size() > std::size_t(2 * width),
             qPrintable(QString("%1 spans over %2 px").arg(spans.size()).arg(width)));
    const double lo = symlog.toScale(-1e6);
    const double span = symlog.toScale(1e6) - lo;
    const double binWidth = span / (4.0 * width);
    for (std::size_t i = 1; i < spans.size(); ++i)
        QVERIFY2(std::abs((symlog.toScale(spans[i].key) - symlog.toScale(spans[i - 1].key))
                          - binWidth)
                     <= 1e-9 * span,
                 qPrintable(QString("spans %1 and %2 are not one scale-space bin apart")
                                .arg(i - 1)
                                .arg(i)));
}

void TestPipeline::histogramsRebinOnASymlogScaleChange()
{
    // A scale change with no range change rebins both histograms in the new space.
    const QCPScale symlog2 = QCPScale::symlog(2);
    const QCPScale symlog3 = QCPScale::symlog(3);
    auto* h1 = mPlot->add<QCPHistogram>().get();
    mPlot->xAxis->setScale(symlog2);
    mPlot->xAxis->setRange(-1000, 1000);
    h1->setBins(4);
    // The 1D histogram bins the values: these five span the range a 4-bin symlog grid splits.
    h1->setDataSource(oneColumnSource({ 0.0, 1.0, 2.0, 3.0, 4.0 },
                                      { -900.0, -5.0, 0.0, 5.0, 900.0 }));
    QSignalSpy spy1(&h1->pipeline(), &QCPHistogram1DPipeline::finished);
    QTRY_VERIFY_WITH_TIMEOUT(spy1.count() >= 1, 5000);
    QVERIFY(h1->histogram());
    const std::vector<double> edges2 = h1->histogram()->edges;
    QCOMPARE(h1->histogram()->scale, symlog2);

    mPlot->xAxis->setScale(symlog3);
    QTRY_VERIFY_WITH_TIMEOUT((!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull() && spy1.count() >= 2
                              && h1->histogram()->scale == symlog3), 5000);
    const std::vector<double> edges3 = h1->histogram()->edges;
    QVERIFY2(edges2 != edges3, "the 1D histogram rebinned in the new scale space");
    const auto evenIn = [](const std::vector<double>& edges, const QCPScale& scale)
    {
        const double step = scale.toScale(edges[1]) - scale.toScale(edges[0]);
        for (std::size_t i = 1; i + 1 < edges.size(); ++i)
            if (std::abs((scale.toScale(edges[i + 1]) - scale.toScale(edges[i])) - step) > 1e-9)
                return false;
        return true;
    };
    QVERIFY(evenIn(edges3, symlog3));

    auto* h2 = mPlot->add<QCPHistogram2D>().get();
    h2->setBins(QCP::GridSize { 20, 2 });
    std::vector<double> keys, values;
    // A spread the two threshold values bin differently: 20 bins over [-900, 900] put their edges
    // at different keys on symlog(2) and symlog(3).
    for (double key : { -900.0, -377.0, -233.0, -144.0, -89.0, -55.0, -34.0, -21.0, -13.0,
                        -8.0, -5.0, -3.0, -2.0, 2.0, 3.0, 5.0, 8.0, 13.0, 21.0, 34.0, 55.0,
                        89.0, 144.0, 233.0, 377.0, 900.0 })
        for (int row = 0; row < 2; ++row)
        {
            keys.push_back(key);
            values.push_back(row == 0 ? 0.25 : 0.75);
        }
    h2->setData(std::move(keys), std::move(values));
    QSignalSpy spy2(&h2->pipeline(), &QCPHistogramPipeline::finished);
    QTRY_VERIFY_WITH_TIMEOUT(spy2.count() >= 1, 5000);
    QVERIFY(h2->shown());
    const QCPColorMapData before = *h2->shown();
    // The 2D histogram rebins on the axis' scaleChanged (no draw needed); the grid's counts are
    // what says so: -15 and 15 share a bin on symlog(3) and take different ones on symlog(2).
    const auto rebinned = [&]
    {
        const QCPColorMapData* cells = h2->pipeline().result();
        if (!cells || cells->keySize() != before.keySize()
            || cells->valueSize() != before.valueSize())
            return false;
        for (int i = 0; i < cells->keySize(); ++i)
            for (int j = 0; j < cells->valueSize(); ++j)
                if (before.cell(QCP::CellIndex { i, j }) != cells->cell(QCP::CellIndex { i, j }))
                    return true;
        return false;
    };
    mPlot->xAxis->setScale(symlog2);
    QTRY_VERIFY_WITH_TIMEOUT(rebinned(), 5000);

}

void TestPipeline::aLogToLinearScaleChangeKeepsTheL1Bins()
{
    // Only a symlog axis measures gaps in another space than key units: turning a log axis into a
    // linear one keeps the summary.
    auto* g = mPlot->add<QCPGraph>().get();
    std::vector<double> keys(200'000);
    std::vector<double> values(keys.size());
    for (size_t i = 0; i < keys.size(); ++i)
    {
        keys[i] = std::pow(10.0, -3.0 + 9.0 * static_cast<double>(i) / keys.size());
        values[i] = std::sin(static_cast<double>(i) * 0.0001);
    }
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1e-3, 1e6);
    mPlot->yAxis->setRange(-1.0, 1.0);
    g->setDataSource(oneColumnSource(std::move(keys), std::move(values)));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL1Cache);
    const auto* keptBins = g->mL1Cache.get();
    const int jobsBefore = spy.count();

    mPlot->xAxis->setScale(QCPScale::linear());

    QVERIFY2(g->mL1Cache.get() == keptBins,
             "the linear axis dropped L1 bins that were still valid in its own space");
    QCOMPARE(spy.count(), jobsBefore);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(g->mL2Result, "the frame after the scale change drew nothing from the kept bins");
}

void TestPipeline::aGraphFollowsANewKeyAxisScale()
{
    // Moving a graph to another key axis is not a branch change, but the new axis' scale is a
    // different space: the bins of the old one must go.
    auto* g = mPlot->add<QCPGraph>().get();
    auto source = std::make_shared<SymmetricLargeMultiSource>(200'000, 1e6);
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setRange(-1e6, 1e6);
    mPlot->yAxis->setRange(-1e6, 1e6);
    g->setDataSource(source);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 30000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL1Cache);
    QCOMPARE(g->mL1Cache->gapSpace, QCPScale());

    const QCPScale symlog = QCPScale::symlog(2);
    mPlot->xAxis2->setScale(symlog);
    mPlot->xAxis2->setRange(-1e6, 1e6);
    const int finishedBefore = spy.count();
    g->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() > finishedBefore, 10000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL1Cache);
    QVERIFY2(g->mL1Cache->gapSpace == symlog, "the summary measures gaps in the new key axis' scale");

    const ViewportParams vp = ViewportParams::fromAxes(mPlot->xAxis2, mPlot->yAxis);
    const int bins = qcp::algo::l2BinCount(vp);
    const double lo = symlog.toScale(vp.keyRange.lower);
    const double span = symlog.toScale(vp.keyRange.upper) - lo;
    const double binWidth = span / bins;
    for (int b = 0; 2 * b + 1 < g->mL2Result->size(); ++b)
    {
        const double min = g->mL2Result->valueAt(0, 2 * b);
        const double max = g->mL2Result->valueAt(0, 2 * b + 1);
        if (std::isnan(min) || std::isnan(max))
            continue;
        QVERIFY2(comesFromItsOwnRows(min, max, symlog, binWidth, *g->mL1Cache),
                 "rows of other bins in the new axis' scale");
    }
}

void TestPipeline::aGraphRejectsAnOldScaleBinLandingLate()
{
    // The L1 job runs on a pool: one started before the scale change lands after it. Its bins are
    // meaningless in the new space and must never be installed -- not even for one frame.
    auto* g = mPlot->add<QCPGraph>().get();
    auto source = std::make_shared<SymmetricLargeMultiSource>(2'000'000, 1e6);
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setRange(-1e6, 1e6);
    mPlot->yAxis->setRange(-1e6, 1e6);

    bool scaleChanged = false;
    bool sawOldScale = false;
    // The graph's own slot runs first (it is connected in the constructor), so this one sees what
    // the graph just installed.
    QObject::connect(&g->pipeline(), &QCPGraphPipeline::finished, g, [&](uint64_t) {
        if (scaleChanged && g->mL1Cache && !g->mL1Cache->gapSpace.isSymlog())
            sawOldScale = true;
    });
    g->setDataSource(source); // starts an L1 build in the linear space
    scaleChanged = true;
    mPlot->xAxis->setScale(QCPScale::symlog(2)); // before it lands
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 60000);
    QVERIFY2(!sawOldScale, "the linear bins of the superseded job were installed");
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(g->mL1Cache && g->mL1Cache->gapSpace.isSymlog(), 60000);
}

void TestPipeline::aGraphRestartsAnL1BuildWhenItsAxisMoves()
{
    // The first L1 job is still in flight when the graph moves to an axis of another scale: there is
    // no cache yet, but the closure that job was made from bins in the old space.
    auto* g = mPlot->add<QCPGraph>().get();
    auto source = std::make_shared<SymmetricLargeMultiSource>(2'000'000, 1e6);
    QSignalSpy spy(&g->pipeline(), &QCPGraphPipeline::finished);
    mPlot->xAxis->setRange(-1e6, 1e6);
    mPlot->yAxis->setRange(-1e6, 1e6);

    const QCPScale symlog = QCPScale::symlog(2);
    mPlot->xAxis2->setScale(symlog);
    mPlot->xAxis2->setRange(-1e6, 1e6);
    g->setDataSource(source); // the L1 build starts here, in the linear space
    QVERIFY(!g->mL1Cache);
    g->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2)); // and moves before it lands

    QTRY_VERIFY_WITH_TIMEOUT(g->mL1Cache != nullptr, 60000);
    QVERIFY2(g->mL1Cache->gapSpace == symlog,
             "the bins of the job started on the old axis were installed");
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(g->mL2Result);
}
