#include "test-data-swap.h"
#include <chrono>
#include "misuse.h"
#include "qcustomplot.h"
#include "plottables/plottable-graph.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "datasource/data-feed.h"
#include <QDeadlineTimer>
#include <QPointer>
#include <QSemaphore>
#include <QThread>
#include <cmath>
#include <functional>
#include <memory>
#include <span>
#include <vector>

template <typename T>
concept ExposesDataChanged = requires(T& graph) { graph.dataChanged(); };
static_assert(!ExposesDataChanged<QCPGraph>,
              "dataChanged() is internal: new data enters through the public setters");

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

// A graph above the resampling threshold with its bins on screen, that swaps new data in later.
QCPGraph* drawnLargeGraph(QCustomPlot* plot, int rows)
{
    QCPGraph* graph = plot->addGraph().get();
    graph->setDeferredDataSwap(true);
    graph->setData(ramp(rows), sines(rows, 2));
    plot->xAxis->setRange(0, rows);
    plot->yAxis->setRange(-1.5, 1.5);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    [[maybe_unused]] const bool resampled
        = QTest::qWaitFor([graph] { return !graph->pipeline().isBusy(); }, 5000);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return graph;
}

void appendTo(QCPGraph& graph, double firstKey, int count)
{
    const std::vector<double> keys = ramp(count, firstKey);
    const QVector<double> column(keys.begin(), keys.end());
    graph.addData(column, std::vector<QVector<double>> { column, column }, true);
}

//! Holds back the jobs of a plot, on one pipeline thread, until open().
class JobsHeldBack
{
public:
    explicit JobsHeldBack(QCustomPlot& plot)
    {
        QCustomPlot::setMaxPipelineThreads(1);
        plot.pipelineScheduler()->submit(QCPPipelineScheduler::Priority::Heavy,
                                         [gate = mGate] { gate->acquire(); });
    }
    ~JobsHeldBack()
    {
        open();
        QCustomPlot::setMaxPipelineThreads(mPrevious);
    }
    Q_DISABLE_COPY_MOVE(JobsHeldBack)
    void open() const { mGate->release(); }

private:
    std::shared_ptr<QSemaphore> mGate = std::make_shared<QSemaphore>();
    const int mPrevious = QCustomPlot::maxPipelineThreads();
};

// The rows a stream has so far. The buffers never move: a view of the first ones stays good.
struct Stream
{
    static constexpr int capacity = 40;
    std::shared_ptr<std::vector<double>> keys = std::make_shared<std::vector<double>>();
    std::shared_ptr<std::vector<double>> values = std::make_shared<std::vector<double>>();

    Stream()
    {
        keys->reserve(capacity);
        values->reserve(capacity);
    }
    void grow()
    {
        keys->push_back(double(keys->size()));
        values->push_back(std::sin(keys->back() * 0.1));
    }
};

struct NamedStreaming
{
    const char* name;
    std::function<void(QCPGraph&, const Stream&)> showNewRow;
};

const std::vector<NamedStreaming>& waysToStream()
{
    static const std::vector<NamedStreaming> ways = {
        { "viewData",
          [](QCPGraph& graph, const Stream& rows)
          {
              graph.viewData(std::span<const double>(*rows.keys),
                             std::vector<std::span<const double>> { *rows.values },
                             qcp::keep(rows.keys, rows.values));
          } },
        { "setData", [](QCPGraph& graph, const Stream& rows)
          { graph.setData(*rows.keys, *rows.values); } },
        { "addData", [](QCPGraph& graph, const Stream& rows)
          { graph.addData(rows.keys->back(), rows.values->back()); } },
    };
    return ways;
}

// Minimal plottable that always has pending data and counts commits.
class PendingStub : public QCPPlottable
{
public:
    PendingStub() : QCPPlottable() {}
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

    void draw(QCPDrawContext&) const override { } // only the swap is under test: records nothing
    double selectTest(const QPointF&, bool, QVariant* = nullptr) const override { return -1; }
    QCPRange getKeyRange(bool& found, QCP::SignDomain = QCP::sdBoth) const override
    { found = false; return {}; }
    QCPRange getValueRange(bool& found, QCP::SignDomain = QCP::sdBoth,
                           const QCPRange& = QCPRange()) const override
    { found = false; return {}; }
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
    auto* p = mPlot->add<PendingStub>().get();
    p->notifyBusy();
    QVERIFY(p->busy());
    p->pending = false;
    p->notifyBusy();
    QVERIFY(!p->busy());
}

void TestDataSwap::requestsWithinWindowCommitOnce()
{
    auto* a = mPlot->add<PendingStub>().get();
    auto* b = mPlot->add<PendingStub>().get();
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 400 });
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
    QTRY_VERIFY_WITH_TIMEOUT(replots.count() >= 1, 2000); // the repaint is queued

    QTest::qWait(500);                  // no second firing from the second request
    QCOMPARE(a->commits, 1);
    QCOMPARE(b->commits, 1);
}

void TestDataSwap::requestAfterWindowCommitsAgain()
{
    auto* a = mPlot->add<PendingStub>().get();
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 20 });
    mPlot->requestDataSwap();
    QTRY_COMPARE_WITH_TIMEOUT(a->commits, 1, 2000);
    mPlot->requestDataSwap();
    QTRY_COMPARE_WITH_TIMEOUT(a->commits, 2, 2000);
}

void TestDataSwap::swapWaitsForPanToSettle()
{
    auto* a = mPlot->add<PendingStub>().get();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    a->stall = QPointF(3, 0);              // from now on replots translate
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 100 });
    mPlot->setDataSwapMaxWait(std::chrono::milliseconds { 5000 });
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
    auto* a = mPlot->add<PendingStub>().get();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    a->stall = QPointF(3, 0);
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 100 });
    mPlot->setDataSwapMaxWait(std::chrono::milliseconds { 300 });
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

void TestDataSwap::newDataIsSeenAtOnceByDefault()
{
    // A rendered graph takes the new data at once: the getters answer for it before any
    // event-loop turn, so nothing that runs right after setData() sees the old data.
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(ramp(200), sines(200, 1));
    mPlot->xAxis->setRange(0, 200);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    constexpr int m = 100;
    mg->setData(ramp(m, 1000.0), sines(m, 1));

    bool found = false;
    const QCPRange range = mg->getKeyRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, 1000.0);
    QCOMPARE(range.upper, 1000.0 + m - 1);
    QCOMPARE(mg->dataCount(), m);
    QVERIFY(!mg->hasPendingData());
}

void TestDataSwap::rescaleAxesSeesNewDataAtOnce()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(ramp(10), std::vector<std::vector<double>>{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}});
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    mg->setData(ramp(10, 100.0),
                std::vector<std::vector<double>>{{0, 10, 20, 30, 40, 50, 60, 70, 80, 90}});
    mPlot->xAxis->setRescaleMargin(0); // the new data is this test's business, not the margin
    mPlot->yAxis->setRescaleMargin(0);
    mg->rescaleAxes();

    QCOMPARE(mPlot->xAxis->range(), QCPRange(100.0, 109.0));
    QCOMPARE(mPlot->yAxis->range().upper, 90.0);
    QCOMPARE(mPlot->yAxis->range().lower, 0.0);
}

void TestDataSwap::deferredSwapKeepsTheOldDataUntilCommit()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    QVERIFY(mg->deferredDataSwap());
    mg->setData(ramp(200), sines(200, 1));
    mPlot->xAxis->setRange(0, 200);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 60'000 }); // the test commits by hand
    constexpr int m = 100;
    mg->setData(ramp(m, 1000.0), sines(m, 1));

    // Staged: the old data is still what the getters answer for.
    QVERIFY(mg->hasPendingData());
    QCOMPARE(mg->dataCount(), 200);
    bool found = false;
    QCOMPARE(mg->getKeyRange(found).upper, 199.0);

    QVERIFY(mg->commitPendingData());
    QVERIFY(!mg->hasPendingData());
    QCOMPARE(mg->dataCount(), m);
    QCOMPARE(mg->getKeyRange(found).lower, 1000.0);
}

void TestDataSwap::turningTheDeferredSwapOffAppliesThePendingData()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(ramp(200), sines(200, 1));
    mPlot->xAxis->setRange(0, 200);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 60'000 }); // nothing would commit before the test ends
    constexpr int m = 100;
    mg->setData(ramp(m, 1000.0), sines(m, 1));
    QVERIFY(mg->hasPendingData());

    mg->setDeferredDataSwap(false);
    QVERIFY(!mg->hasPendingData());
    QCOMPARE(mg->dataCount(), m);
    QCOMPARE(mg->dataSource()->keyAt(0), 1000.0);
}

void TestDataSwap::viewDataTwiceWhilePendingShowsTheLatest()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(ramp(200), sines(200, 1));
    mPlot->xAxis->setRange(0, 200);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 60'000 });
    const std::vector<double> keysA = ramp(20, 1000.0);
    const std::vector<double> keysB = ramp(20, 2000.0);
    const std::vector<double> valuesA(20, 1.0);
    const std::vector<double> valuesB(20, 2.0);
    mg->viewData(std::span<const double>(keysA),
                 std::vector<std::span<const double>>{std::span<const double>(valuesA)},
                 qcp::unowned);
    QVERIFY(mg->hasPendingData());
    mg->viewData(std::span<const double>(keysB),
                 std::vector<std::span<const double>>{std::span<const double>(valuesB)},
                 qcp::unowned);
    QVERIFY(mg->hasPendingData());

    QVERIFY(mg->commitPendingData());
    QVERIFY(!mg->hasPendingData());
    QCOMPARE(mg->dataSource()->keyAt(0), 2000.0);
}

void TestDataSwap::dataCommittedOncePerInstall()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    QSignalSpy committed(mg, &QCPPlottable::dataCommitted);
    mg->setData(ramp(10), sines(10, 1));
    QCOMPARE(committed.count(), 1);
    mg->addData(10.0, 0.5);
    QCOMPARE(committed.count(), 2);
}

void TestDataSwap::dataCommittedAtTheSwap()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(ramp(200), sines(200, 1));
    mPlot->xAxis->setRange(0, 200);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    QSignalSpy committed(mg, &QCPPlottable::dataCommitted);
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 60'000 });
    mg->setData(ramp(100, 1000.0), sines(100, 1));
    QVERIFY(mg->hasPendingData());
    QCOMPARE(committed.count(), 0);
    QVERIFY(mg->commitPendingData());
    QCOMPARE(committed.count(), 1);
}

void TestDataSwap::gettersReadTheDisplayedData()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(ramp(10), sines(10, 1));
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 60'000 });
    mg->setData(ramp(20, 1000.0), sines(20, 1));
    QVERIFY(mg->hasPendingData());
    QCOMPARE(mg->dataCount(), 10);
    QCOMPARE(mg->dataSource()->size(), 10);
    QCOMPARE(mg->editedDataSource()->size(), 20);

    QVERIFY(mg->commitPendingData());
    QVERIFY(!mg->hasPendingData());
    QCOMPARE(mg->dataCount(), 20);
    QCOMPARE(mg->dataSource()->size(), 20);
}

void TestDataSwap::multiGraphKeepsTranslationWhileDataPending()
{
    // Large data so the L1 cache is built asynchronously.
    constexpr int n = 120'000;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 200 });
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
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 30 });
    QSignalSpy replots(mPlot, &QCustomPlot::afterReplot);
    mg->setData(ramp(n, 1000.0), sines(n, 2));
    QVERIFY(mg->hasPendingData());

    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QCOMPARE(mg->dataSource()->keyAt(0), 1000.0);
    // The commit queues its repaint for a later event-loop turn: wait for it, do not assume it ran.
    QTRY_VERIFY_WITH_TIMEOUT(replots.count() >= 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->busy(), 5000);
    // The committed source draws from its own resampled cache: the next replot
    // must not fall back to the "pipeline active, no L1" early return.
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
}

void TestDataSwap::multiGraphFirstDataCommitsImmediately()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(ramp(10), sines(10, 1));
    QVERIFY(!mg->hasPendingData());
    QVERIFY(mg->dataSource());
    QCOMPARE(mg->componentCount(), 1);
}

void TestDataSwap::multiGraphLatestPendingWins()
{
    constexpr int n = 120'000;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 30 });
    mg->setData(ramp(n, 1000.0), sines(n, 2));
    mg->setData(ramp(n, 2000.0), sines(n, 3));
    QCOMPARE(mg->componentCount(), 3);

    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QCOMPARE(mg->dataSource()->keyAt(0), 2000.0);
    QCOMPARE(mg->dataSource()->columnCount(), 3);
}

void TestDataSwap::multiGraphPendingWiderSourceDrawsSafely()
{
    // The displayed source (QCPRowMajorDataSource, 2 columns) has no
    // clamping of its own — draw()/getValueRange()/selectTest() must clamp
    // to its columnCount() themselves once mComponents was resized for a
    // wider pending source, or this reads past the row-major buffer.
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setAdaptiveSampling(false); // every row drawn, no envelope

    constexpr int n = 500;
    std::vector<double> keys(n);
    std::vector<double> rowMajor(n * 2); // 2 tightly-packed columns
    for (int i = 0; i < n; ++i) {
        keys[i] = i;
        rowMajor[i * 2 + 0] = std::sin(i * 0.05);
        rowMajor[i * 2 + 1] = std::cos(i * 0.05);
    }
    mg->viewRowMajorData<double, double>(std::span<const double>(keys), rowMajor.data(), 2, 2,
                                         qcp::unowned);
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
    QCOMPARE(mg->dataSource()->columnCount(), 2);

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 200 });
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
    const QCPRange valueRange = mg->getValueRange(found);
    // Both displayed columns are a sine and a cosine over the visible keys: the range stays inside
    // their bounds and covers most of them. A read past the two packed columns would leave them.
    QVERIFY2(valueRange.lower >= -1.0 && valueRange.upper <= 1.0,
             qPrintable(QStringLiteral("the staged swap read outside the drawn data: [%1, %2]")
                            .arg(valueRange.lower)
                            .arg(valueRange.upper)));
    QVERIFY(valueRange.size() > 1.5);

    QVariant details;
    QVERIFY2(mg->selectTest(mPlot->xAxis->axisRect()->rect().center(), false, &details) >= 0.0,
             "the drawn graph answers a hit distance during a staged swap");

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
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(ramp(n), sines(n, 2));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 300 });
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
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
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

// An edit while a replacement is staged belongs to the replacement: it neither brings the displayed
// data back nor touches what is on screen.
void TestDataSwap::anEditWhilePendingKeepsTheDisplayedGeometry()
{
    constexpr int n = 120'000;
    QCPGraph* graph = drawnLargeGraph(mPlot, n);
    QVERIFY(graph->hasRenderedRange());
    const auto* displayed = graph->dataSource().get();

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 200 });
    graph->setData(ramp(n, 1000.0), sines(n, 2));
    QVERIFY(graph->hasPendingData());
    const auto stagedGeneration = graph->pipeline().currentGeneration();
    graph->removeDataBefore(1500.0);
    QVERIFY(graph->hasPendingData());
    QCOMPARE(graph->pipeline().currentGeneration(), stagedGeneration); // its job goes on

    mPlot->xAxis->setRange(50, n + 50);
    QVERIFY(!graph->stallPixelOffset().isNull());
    QVERIFY(mPlot->layer("main")->canSkipRepaintForTranslation());
    QCOMPARE(graph->dataSource().get(), displayed);

    QTRY_VERIFY_WITH_TIMEOUT(!graph->hasPendingData(), 5000);
    QCOMPARE(graph->dataSource()->keyAt(0), 1500.0);
    QCOMPARE(graph->dataCount(), n - 500);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->hasRenderedRange());
}

void TestDataSwap::streamingShowsEveryRow_data()
{
    QTest::addColumn<int>("way");
    int index = 0;
    for (const NamedStreaming& way : waysToStream())
        QTest::newRow(way.name) << index++;
}

// New data on every tick, faster than the swap: the plot must not stay on its first rows.
void TestDataSwap::streamingShowsEveryRow()
{
    QFETCH(int, way);
    QCPGraph* graph = mPlot->addGraph().get();
    graph->setDeferredDataSwap(true);
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 20 });
    Stream rows;
    bool staged = false;
    for (int i = 0; i < Stream::capacity; ++i)
    {
        rows.grow();
        waysToStream().at(way).showNewRow(*graph, rows);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        staged = staged || graph->hasPendingData();
    }
    QCOMPARE(staged, qstrcmp(waysToStream().at(way).name, "addData") != 0); // appends do not swap
    QTRY_VERIFY_WITH_TIMEOUT(!graph->hasPendingData(), 5000);
    QCOMPARE(graph->dataCount(), Stream::capacity);
    QCOMPARE(graph->dataMainKey(Stream::capacity - 1), double(Stream::capacity - 1));
}

void TestDataSwap::aFeedOnAStagedSourceShowsEveryRow()
{
    constexpr int n = 120'000;
    constexpr int batches = 50;
    constexpr int batchRows = 100;
    QCPGraph* graph = drawnLargeGraph(mPlot, n);
    QVERIFY(graph->hasRenderedRange());
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 20 });
    bool stagedWhileFed = false;
    connect(&graph->pipeline(), &QCPGraphPipeline::busyChanged, this,
            [&] { stagedWhileFed = stagedWhileFed || graph->hasPendingData(); });

    const std::unique_ptr<QThread> worker(QThread::create(
        [feed = graph->feed()]
        {
            feed.setData(ramp(n, 1000.0), sines(n, 2));
            for (int batch = 0; batch < batches; ++batch)
            {
                QVector<double> keys(batchRows);
                for (int i = 0; i < batchRows; ++i)
                    keys[i] = 1000.0 + n + batch * batchRows + i;
                feed.addData(keys, std::vector<QVector<double>> { keys, keys }, true);
                QThread::msleep(1);
            }
        }));
    worker->start();
    const bool finished = QTest::qWaitFor([&] { return worker->isFinished(); }, 5000);
    QVERIFY(worker->wait(5000));
    QVERIFY(finished);

    constexpr int rows = n + batches * batchRows;
    QTRY_VERIFY_WITH_TIMEOUT(!graph->hasPendingData() && graph->dataCount() == rows, 5000);
    QVERIFY(stagedWhileFed);
    QCOMPARE(graph->dataMainKey(0), 1000.0);
    QCOMPARE(graph->dataMainKey(rows - 1), 1000.0 + rows - 1);
    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), 5000);
    QCOMPARE(graph->mL1Cache->rowCount, rows); // the bins on screen hold them too
}

void TestDataSwap::aStagedSourceBecomesReadyInAStream()
{
    constexpr int n = 120'000;
    QCPGraph* graph = drawnLargeGraph(mPlot, n);
    QVERIFY(graph->hasRenderedRange());
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 1 });
    const JobsHeldBack jobs(*mPlot);
    graph->setData(ramp(n, 1000.0), sines(n, 2));
    const auto generation = graph->pipeline().currentGeneration();

    int rows = n;
    const auto appendEveryTurn = [&]
    {
        appendTo(*graph, 1000.0 + rows, 100);
        rows += 100;
        QCoreApplication::processEvents();
    };
    for (int i = 0; i < 20; ++i)
        appendEveryTurn();
    QVERIFY(graph->hasPendingData());
    QCOMPARE(graph->pipeline().currentGeneration(), generation);
    jobs.open();
    for (const QDeadlineTimer limit(10'000); graph->hasPendingData() && !limit.hasExpired();)
    {
        appendEveryTurn();
        QThread::msleep(1); // on a busy machine, the rows of a slow job would else be enough for another one
    }
    QVERIFY(!graph->hasPendingData());
    appendEveryTurn();
    QVERIFY(!graph->hasPendingData());

    QCOMPARE(graph->pipeline().currentGeneration(), generation);
    QCOMPARE(graph->dataCount(), rows);
    QVERIFY(graph->mL1Cache);
    QCOMPARE(graph->mL1Cache->rowCount, rows);
    QCOMPARE(graph->mL1Cache->lastKeys.back(), 1000.0 + rows - 1);
}

void TestDataSwap::aReadyStagedSourceTakesAStream_data()
{
    QTest::addColumn<int>("stagedRows");
    QTest::addColumn<int>("block");
    QTest::addColumn<bool>("needsAJob");
    QTest::newRow("a summary follows") << 120'000 << 1000 << false;
    QTest::newRow("past the threshold") << 45'000 << 10'000 << false; // two columns
    QTest::newRow("a big block") << 120'000 << 300'000 << true;
    QTest::newRow("a big block, no row before") << 0 << 300'000 << true;
}

// Edits between the end of the staged source's job and the swap.
void TestDataSwap::aReadyStagedSourceTakesAStream()
{
    QFETCH(int, stagedRows);
    QFETCH(int, block);
    QFETCH(bool, needsAJob);
    QCPGraph* graph = drawnLargeGraph(mPlot, 120'000);
    QVERIFY(graph->hasRenderedRange());
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 100'000 });
    graph->setData(ramp(stagedRows), sines(stagedRows, 2));
    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), 5000);
    const auto generation = graph->pipeline().currentGeneration();

    appendTo(*graph, stagedRows, block);
    if (stagedRows > 0)
        graph->removeDataBefore(10);
    QVERIFY(graph->hasPendingData());
    QCOMPARE(graph->pipeline().currentGeneration(), generation + (needsAJob ? 1 : 0));
    if (stagedRows > 0)
        QVERIFY(graph->commitPendingData()); // the rows of the block may still be on their way
    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), 5000);
    QVERIFY(stagedRows > 0 || graph->commitPendingData());

    const int rows = stagedRows + block - (stagedRows > 0 ? 10 : 0);
    QCOMPARE(graph->dataCount(), rows);
    QVERIFY(graph->mL1Cache);
    QCOMPARE(graph->mL1Cache->rowCount, rows);
    QCOMPARE(graph->mL1Cache->lastKeys.back(), stagedRows + block - 1.0);
    QCOMPARE(graph->pipeline().currentGeneration(), generation + (needsAJob ? 1 : 0));
}

void TestDataSwap::aStagedJobWithoutASummaryGivesWayToNewerRows()
{
    constexpr int n = 120'000;
    constexpr int block = 50'000;
    QCPGraph* graph = drawnLargeGraph(mPlot, n);
    QVERIFY(graph->hasRenderedRange());
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 1 });
    const JobsHeldBack jobs(*mPlot);
    graph->setData(std::vector<double>(n, 0.0), sines(n, 2)); // one key: no summary
    const auto generation = graph->pipeline().currentGeneration();
    for (int i = 0; i < 4; ++i)
        appendTo(*graph, 1 + i * block, block);
    jobs.open();
    QTRY_VERIFY_WITH_TIMEOUT(!graph->hasPendingData() && !graph->pipeline().isBusy(), 10'000);

    QCOMPARE(graph->pipeline().currentGeneration(), generation + 1);
    QVERIFY(graph->mL1Cache);
    QCOMPARE(graph->mL1Cache->rowCount, n + 4 * block);
    QCOMPARE(graph->mL1Cache->lastKeys.back(), 4.0 * block);
}

void TestDataSwap::aSlotOfAStagedEditMayDeleteTheGraph_data()
{
    QTest::addColumn<int>("rows");
    QTest::newRow("below the threshold") << 100;
    QTest::newRow("summarised at once") << 60'000;
    QTest::newRow("a big block") << 200'000;
}

// The first rows of the staged source have a column less: its error bars go, and their other bound
// comes back to the legend.
void TestDataSwap::aSlotOfAStagedEditMayDeleteTheGraph()
{
    QFETCH(int, rows);
    QPointer<QCPGraph> graph = mPlot->addGraph().get();
    graph->setDeferredDataSwap(true);
    graph->setData(ramp(100), sines(100, 3));
    graph->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    mPlot->xAxis->setRange(0, 100);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(graph->hasRenderedRange());
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 100'000 });
    graph->setData(ramp(0), sines(0, 2));
    QVERIFY(graph->hasPendingData());
    QCOMPARE(graph->legendComponents(), QVector<int> { 0 });

    connect(graph, &QCPLine::componentVisibilityChanged, mPlot, [&graph] { delete graph.data(); },
            Qt::DirectConnection);
    appendTo(*graph, 0, rows);
    QVERIFY(!graph);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
}

void TestDataSwap::anAppendWithNothingStagedStagesNothing()
{
    constexpr int n = 120'000;
    QCPGraph* graph = drawnLargeGraph(mPlot, n);
    QVERIFY(graph->hasRenderedRange());
    const auto generation = graph->pipeline().currentGeneration();
    QSignalSpy committed(graph, &QCPGraph::dataCommitted);
    appendTo(*graph, n, 100);
    QVERIFY(!graph->hasPendingData());
    QCOMPARE(committed.count(), 1);
    QCOMPARE(graph->dataCount(), n + 100);
    QVERIFY(graph->mL1Cache);
    QCOMPARE(graph->mL1Cache->rowCount, n + 100);
    QCOMPARE(graph->pipeline().currentGeneration(), generation);
}

void TestDataSwap::noCommitNoReplot()
{
    auto* p = mPlot->add<PendingStub>().get();
    p->committer = false; // commitPendingData() returns false: nothing was committed
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 20 });
    mPlot->replot(); // the first draw a new plot queues
    QSignalSpy replots(mPlot, &QCustomPlot::afterReplot);

    mPlot->requestDataSwap();
    QTest::qWait(120);

    QCOMPARE(p->commits, 1); // commitPendingData() still runs...
    QCOMPARE(replots.count(), 0); // ...but reported nothing to commit, so no replot
}

// A commit's busyChanged slot may remove its plottable from the plot's list mid-walk.
void TestDataSwap::commitRemovingAPlottableStillCommitsTheOthers()
{
    struct SelfRemoving : PendingStub
    {
        using PendingStub::PendingStub;
        bool commitPendingData() override
        {
            parentPlot()->removePlottable(QCPHandle<QCPPlottable>(this));
            return true;
        }
    };
    // Not first: Qt erases the front of a list by moving its start, which hides the bug.
    auto* b = mPlot->add<PendingStub>().get();
    mPlot->add<SelfRemoving>();
    auto* c = mPlot->add<PendingStub>().get();
    auto* d = mPlot->add<PendingStub>().get();
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 0 });
    mPlot->requestDataSwap();
    QTRY_COMPARE_WITH_TIMEOUT(b->commits, 1, 2000);
    QCOMPARE(c->commits, 1);
    QCOMPARE(d->commits, 1);
    QCOMPARE(mPlot->plottableCount(), 3);
}
