#include "test-histogram-plottable.h"
#include "internals.h"
#include "qcustomplot.h"
#include "plottables/plottable-histogram.h"
#include "painting/draw-commands.h"
#include "painting/plottable-rhi-layer.h"
#include "datasource/soa-datasource.h"
#include <misuse.h>
#include <QScopeGuard>
#include <QThread>
#include <algorithm>
#include <atomic>
#include <numeric>
#include <variant>

using qcp::detail::Internals;

namespace {
int gRefusals = 0;
void countRefusal(const char*, const char*) { ++gRefusals; }

struct Probe : QCPHistogram
{
    using QCPHistogram::QCPHistogram;
    using QCPHistogram::canProduceContent;
    void paintOn(QCPPainter* painter) { QCPPlottable::draw(painter); }
    void drawIcon(QCPPainter* painter, const QRectF& rect) const
    {
        QCPPlottable::drawLegendIcon(painter, rect);
    }
    [[nodiscard]] const QCPDrawnCore& core() const { return mCore; }
};

template <typename Command>
int commandCount(const QCPDrawnCore& core)
{
    const auto& commands = Internals::recordedList(core).commands;
    return int(std::count_if(commands.begin(), commands.end(),
                             [](const auto& command) { return std::holds_alternative<Command>(command); }));
}

const qcp::RectsCmd* firstBatch(const QCPDrawnCore& core)
{
    for (const auto& command : Internals::recordedList(core).commands)
        if (const auto* batch = std::get_if<qcp::RectsCmd>(&command))
            return batch;
    return nullptr;
}

const qcp::PolylineDataCmd* firstPolyline(const QCPDrawnCore& core)
{
    for (const auto& command : Internals::recordedList(core).commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            return line;
    return nullptr;
}

using Src = QCPSoADataSource<std::vector<double>, std::vector<double>>;
std::shared_ptr<Src> values(std::vector<double> v)
{
    std::vector<double> keys(v.size());
    for (std::size_t i = 0; i < keys.size(); ++i) keys[i] = double(i);
    return std::make_shared<Src>(std::move(keys), std::vector<std::vector<double>>{std::move(v)});
}
// Leaves the draw as the only thing that can notice the new scale.
void setScaleTypeSilently(QCPAxis* axis, QCPScale type)
{
    const QSignalBlocker noSignal(axis);
    axis->setScale(type);
}
bool waitForResult(QCPHistogram* h)
{
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    return ready.count() > 0 || ready.wait(5000);
}

struct Gate
{
    std::atomic<bool> open { false };
    std::atomic<bool> entered { false };
    [[nodiscard]] bool waitEntered() const
    {
        return QTest::qWaitFor([this] { return entered.load(); }, 5000);
    }
};

// Blocks every read until the gate opens, so the test controls when a binning job ends.
class GatedSource final : public QCPDataSource
{
public:
    GatedSource(std::shared_ptr<Src> inner, std::shared_ptr<Gate> gate)
        : mInner(std::move(inner)), mGate(std::move(gate)) {}
    int columnCount() const override { return mInner->columnCount(); }
    qsizetype size() const override { return mInner->size(); }
    double keyAt(qsizetype i) const override { return mInner->keyAt(i); }
    QCPRange keyRange(bool& found, QCP::SignDomain sd) const override { return mInner->keyRange(found, sd); }
    qsizetype findBegin(double k, bool e) const override { return mInner->findBegin(k, e); }
    qsizetype findEnd(double k, bool e) const override { return mInner->findEnd(k, e); }
    double valueAt(int column, qsizetype i) const override
    {
        mGate->entered.store(true);
        while (!mGate->open.load()) QThread::msleep(1);
        return mInner->valueAt(column, i);
    }
    QCPRange valueRange(int column, bool& found, QCP::SignDomain sd, const QCPRange& r) const override
    {
        return mInner->valueRange(column, found, sd, r);
    }

private:
    std::shared_ptr<Src> mInner;
    std::shared_ptr<Gate> mGate;
};

std::shared_ptr<GatedSource> gated(std::vector<double> v, std::shared_ptr<Gate> gate)
{
    return std::make_shared<GatedSource>(values(std::move(v)), std::move(gate));
}

//! (front, back) of every result shown, in order.
struct EdgeLog
{
    QList<QCPRange> shown;
    explicit EdgeLog(QCPHistogram* h)
    {
        QObject::connect(h, &QCPHistogram::histogramReady, h, [this, h] {
            if (h->histogram())
                shown.append(QCPRange(h->histogram()->edges.front(), h->histogram()->edges.back()));
        });
    }
};

//! How many values each column counted.
std::vector<double> counts(QCPHistogram* h)
{
    std::vector<double> sums;
    for (const auto& column : h->histogram().heights())
        sums.push_back(std::accumulate(column.begin(), column.end(), 0.0));
    return sums;
}

bool settle(QCPHistogram* h)
{
    QTest::qWait(50);
    return QTest::qWaitFor([h] { return !h->pipeline().isBusy(); }, 5000);
}
}

// No grid: the tests sample pixels at round values, where a grid line may pass depending on
// the tick spacing, and so on the fonts.
void TestHistogramPlottable::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->xAxis->grid()->setVisible(false);
    mPlot->yAxis->grid()->setVisible(false);
}
void TestHistogramPlottable::cleanup() { delete mPlot; mPlot = nullptr; }

void TestHistogramPlottable::binsInTheBackground()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(4);
    h->setDataSource(values({0, 1, 2, 3, 4}));
    QVERIFY(waitForResult(h));
    QCOMPARE(h->histogram()->heights[0].size(), std::size_t(4));
}


// The bins follow the key axis scale: no histogram-specific scale setting.
// The rebinning setter starts a job, and the busy report reaches the slots inside it. A slot that
// deletes the histogram must leave the rest of the setter nothing to touch.
void TestHistogramPlottable::aBusySlotMayDeleteTheHistogramMidSetter()
{
    auto histogram = mPlot->add<QCPHistogram>();
    histogram->setBins(4);
    histogram->setDataSource(values({ 0, 1, 2, 3, 4 }));
    QVERIFY(waitForResult(histogram.get())); // the first job's busy edge is over
    const QPointer<QCPHistogram> guard(histogram.get());
    connect(histogram.get(), &QCPPlottable::busyChanged, mPlot,
            [histogram] { delete histogram.get(); });

    histogram->setBins(8);

    QVERIFY(guard.isNull());
    QCOMPARE(mPlot->plottableCount(), 0);
    QCOMPARE(gRefusals, 0);
}

void TestHistogramPlottable::binsFollowALogKeyAxis()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    mPlot->xAxis->setScale(QCPScale::log());
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(h->histogram()->scale.isLog());
    QCOMPARE(h->histogram()->edges.front(), 1.0);
    QCOMPARE(h->histogram()->edges[1], 10.0);
    QCOMPARE(h->histogram()->edges[2], 100.0);
    QCOMPARE(h->histogram()->edges.back(), 1000.0);
    QCOMPARE(h->histogram()->heights[0], (std::vector<double> {1, 1, 2}));
}
void TestHistogramPlottable::preBinnedNeedsNoPipeline()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{3, 5}});
    QVERIFY(h->histogram());
    bool found = false;
    QCOMPARE(h->getValueRange(found).upper, 5.0);
    QVERIFY(found);
}

void TestHistogramPlottable::preBinnedWithBadEdgesIsIgnored()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1}, {{3, 5}});
    QVERIFY(!h->histogram());
}

void TestHistogramPlottable::autoEdgesStayWhenNewDataFitsInside()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({0, 10}));
    QVERIFY(waitForResult(h));
    const auto first = h->histogram()->edges;
    h->setDataSource(values({2, 8}));
    QVERIFY(waitForResult(h));
    QCOMPARE(h->histogram()->edges, first);
}

void TestHistogramPlottable::autoEdgesWidenForDataOutside()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({0, 10}));
    QVERIFY(waitForResult(h));
    h->setDataSource(values({-5, 8}));
    QVERIFY(waitForResult(h));
    QCOMPARE(h->histogram()->edges.front(), -5.0);
    QCOMPARE(h->histogram()->edges.back(), 10.0);
}

void TestHistogramPlottable::emptyDataAfterDataHasNoRangeAndNoCrash()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({0, 10}));
    QVERIFY(waitForResult(h));
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    h->setDataSource(values({std::numeric_limits<double>::quiet_NaN()}));
    QVERIFY(ready.wait(5000));
    QVERIFY(!h->histogram());
    bool found = true;
    const QCPRange valueRange = h->getValueRange(found);
    QVERIFY(valueRange == QCPRange());
    QVERIFY(!found);
    mPlot->rescaleAxes();
    mPlot->replot();
    h->setDataSource(values({1, 2}));
    QVERIFY(waitForResult(h));
    QVERIFY(h->histogram());
}

void TestHistogramPlottable::exportBinsSynchronously()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({0, 1, 2, 3}));
    const QImage img = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QVERIFY(h->histogram()); // drawn without waiting for the pipeline
    Q_UNUSED(img);
}

void TestHistogramPlottable::logValueAxisRangeSkipsZeroHeights()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2, 3}, {{0, 4, 16}});
    bool found = false;
    const QCPRange r = h->getValueRange(found, QCP::sdPositive);
    QVERIFY(found);
    QCOMPARE(r.lower, 4.0);
}

void TestHistogramPlottable::allZeroHeightsHaveNoValueRange()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{0, 0}});
    bool found = true;
    const QCPRange valueRange = h->getValueRange(found);
    QVERIFY(valueRange == QCPRange());
    QVERIFY(!found);
}

void TestHistogramPlottable::nonPositiveFixedRangeIsRejectedOnLogBins()
{
    mPlot->xAxis->setScale(QCPScale::log());
    auto* h = mPlot->add<QCPHistogram>().get();
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("log"));
    h->setFixedRange(QCPRange(0, 10));
    h->setDataSource(values({1, 100}));
    QVERIFY(waitForResult(h));
    QCOMPARE(h->histogram()->edges.front(), 1.0);
}

void TestHistogramPlottable::nonPositiveFixedRangeFallsBackToAutoWhenTheAxisTurnsLog()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setFixedRange(QCPRange(-1, 100));
    h->setDataSource(values({1, 100}));
    QVERIFY(waitForResult(h));
    QCOMPARE(h->histogram()->edges.front(), -1.0);
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    mPlot->xAxis->setScale(QCPScale::log());
    QVERIFY(ready.wait(5000));
    QVERIFY(h->histogram()->scale.isLog());
    QCOMPARE(h->histogram()->edges.front(), 1.0);
}

// The constructor's scaleChanged link is to the first axis only: draw() notices the rest.
void TestHistogramPlottable::rebinsForTheScaleOfANewKeyAxis()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(!h->histogram()->scale.isLog());
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setScale(QCPScale::log());
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && h->histogram()->scale.isLog(), 5000);
    const auto& edges = h->histogram()->edges;
    QCOMPARE(edges.size(), std::size_t(4));
    QCOMPARE(edges.front(), 1.0);
    QCOMPARE(edges[1], 10.0); // log-spaced, not only flagged log
    QCOMPARE(edges[2], 100.0);
    QCOMPARE(edges.back(), 1000.0);
    QCOMPARE(h->histogram()->heights[0], (std::vector<double>{1, 1, 2}));
}

// Nothing may emit during a paint: the re-bin draw() asks for runs from the event loop.
void TestHistogramPlottable::rebinForANewScaleEmitsNothingDuringPaint()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setScale(QCPScale::log());
    QSignalSpy busy(&h->pipeline(), &QCPHistogram1DPipeline::busyChanged);
    mPlot->replot();
    QCOMPARE(busy.count(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && h->histogram()->scale.isLog(), 5000);
}

// No draw is asked for: only the axis signal can notice the new scale.
void TestHistogramPlottable::rebinsForANewKeyAxisScaleWithoutADraw()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setRange(1, 1000);
    mPlot->xAxis2->setScale(QCPScale::log());
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && h->histogram()->scale.isLog(), 5000);
}

void TestHistogramPlottable::theAxisItLeftIsNoLongerListenedTo()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    QSignalSpy busy(&h->pipeline(), &QCPHistogram1DPipeline::busyChanged);
    mPlot->xAxis->setScale(QCPScale::log());
    QTest::qWait(100);
    QCOMPARE(busy.count(), 0);
}

// The new axis is log before the move: no scale signal re-bins, only the export can notice.
// A scale change after the move re-bins through the signal instead; an export while that job
// runs is exportWhileBinningShowsTheNewData, and the late job only re-applies the same bars.
void TestHistogramPlottable::exportRightAfterAScaleChangeBinsForTheNewScale()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    mPlot->xAxis2->setScale(QCPScale::log());
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(h->histogram()->scale.isLog());
    QCOMPARE(h->histogram()->edges.front(), 1.0);
    QCOMPARE(h->histogram()->edges.back(), 1000.0);
}

// A reset queued by a stale scale must not land once the scale is fresh again: it would drop
// auto edges that are still right.
void TestHistogramPlottable::queuedResetIsDroppedWhenTheScaleIsFreshAgain()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    const auto edges = h->histogram()->edges;
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    setScaleTypeSilently(mPlot->xAxis2, QCPScale::log());
    mPlot->replot(); // queues the reset
    setScaleTypeSilently(mPlot->xAxis2, QCPScale::linear());
    QSignalSpy busy(&h->pipeline(), &QCPHistogram1DPipeline::busyChanged);
    QTest::qWait(100);
    QCOMPARE(busy.count(), 0);
    QCOMPARE(h->histogram()->edges, edges);
}

// A job started before the toggle lands after the reset was queued: its result moves the auto
// edges, which reinstalls the transform for the new scale. Its own linear bars must not stay.
void TestHistogramPlottable::resultOfTheOldScaleIsNotShownUnderTheNewOne()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    auto gate = std::make_shared<Gate>();
    h->setDataSource(gated({1, 10, 100, 1000}, gate));
    QVERIFY(gate->waitEntered());
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setScale(QCPScale::log());
    gate->open = true;
    QThread::msleep(100); // the job ends and posts its result, which nothing handles yet
    mPlot->replot();      // queues the reset behind that result
    QVERIFY(settle(h));
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && h->histogram()->scale.isLog(), 2000);
}

// Every frame showing stale bars asks for a reset; all but the first would supersede the job
// before it, so under a steady replot stream the new bars would never land.
void TestHistogramPlottable::staleScaleIsResetOnceUnderAReplotStream()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    auto gate = std::make_shared<Gate>();
    const auto release = qScopeGuard([gate] { gate->open = true; }); // a failure must not hang
    h->setDataSource(gated({1, 10, 100, 1000}, gate));
    QVERIFY(gate->waitEntered());
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setScale(QCPScale::log());
    const auto before = h->pipeline().currentGeneration();
    for (int i = 0; i < 20; ++i)
    {
        mPlot->replot();
        QCoreApplication::processEvents();
    }
    QCOMPARE(h->pipeline().currentGeneration() - before, uint64_t(1));
    gate->open = true;
    QVERIFY(settle(h));
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && h->histogram()->scale.isLog(), 2000);
}

void TestHistogramPlottable::autoEdgesNeverShrinkWhileJobsOverlap()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({0, 10}));
    QVERIFY(waitForResult(h));
    EdgeLog log(h);
    auto gate = std::make_shared<Gate>();
    h->setDataSource(gated({-5, 8}, gate));
    QVERIFY(gate->waitEntered());
    h->setDataSource(values({2, 8})); // queued behind the blocked job, with the old edges
    gate->open = true;
    QVERIFY(settle(h));
    QVERIFY(!log.shown.isEmpty());
    for (int i = 1; i < log.shown.size(); ++i)
    {
        QVERIFY(log.shown[i].lower <= log.shown[i - 1].lower);
        QVERIFY(log.shown[i].upper >= log.shown[i - 1].upper);
    }
    QCOMPARE(h->histogram()->edges.front(), -5.0);
    QCOMPARE(h->histogram()->edges.back(), 10.0);
}

// The last result is narrower than the edges and re-bins from finished(): that job must land.
void TestHistogramPlottable::rebinningAfterOverlappingJobsShowsTheLastSource()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    auto gate = std::make_shared<Gate>();
    h->setDataSource(gated({0, 10}, gate));
    QVERIFY(gate->waitEntered());
    h->setDataSource(values({2, 5, 8})); // queued, binned without the edges of the first
    gate->open = true;
    QVERIFY(settle(h));
    QVERIFY(h->histogram());
    const auto& heights = h->histogram()->heights.front();
    QCOMPARE(std::accumulate(heights.begin(), heights.end(), 0.0), 3.0);
}

void TestHistogramPlottable::preBinnedBarsDropAnOlderSourcesResultAndRange()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({-100, -90}));
    QVERIFY(waitForResult(h));
    auto gate = std::make_shared<Gate>();
    h->setDataSource(gated({0, 10}, gate));
    QVERIFY(gate->waitEntered());
    h->setBinned({100, 101, 102}, {{1, 2}});
    h->setDataSource(values({50, 60}));
    EdgeLog log(h);
    gate->open = true;
    QVERIFY(settle(h));
    for (const QCPRange& shown : log.shown)
        QCOMPARE(shown.lower, 50.0); // neither the stale source nor its range
    QCOMPARE(h->histogram()->edges.front(), 50.0);
    QCOMPARE(h->histogram()->edges.back(), 60.0);
}

void TestHistogramPlottable::resetEdgesDropsAResultBinnedBeforeTheReset()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({-100, -90}));
    QVERIFY(waitForResult(h));
    auto gate = std::make_shared<Gate>();
    h->setDataSource(gated({0, 10}, gate));
    QVERIFY(gate->waitEntered());
    EdgeLog log(h);
    h->resetEdges();
    gate->open = true;
    QVERIFY(settle(h));
    for (const QCPRange& shown : log.shown)
        QCOMPARE(shown.lower, 0.0);
    QCOMPARE(h->histogram()->edges.front(), 0.0);
    QCOMPARE(h->histogram()->edges.back(), 10.0);
}

void TestHistogramPlottable::clearingTheSourceClearsTheBars()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({0, 10}));
    QVERIFY(waitForResult(h));
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    h->setDataSource(nullptr);
    QVERIFY(!h->histogram());
    QCOMPARE(ready.count(), 1);
}

void TestHistogramPlottable::clearingTheSourceDropsAnInFlightResult()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    auto gate = std::make_shared<Gate>();
    h->setDataSource(gated({0, 10}, gate));
    QVERIFY(gate->waitEntered());
    h->setDataSource(nullptr);
    gate->open = true;
    QVERIFY(settle(h));
    QVERIFY(!h->histogram());
}

void TestHistogramPlottable::exportBinningEmitsNothing()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    h->setDataSource(values({0, 1, 2, 3}));
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(h->histogram());
    QCOMPARE(ready.count(), 0);
}

void TestHistogramPlottable::exportWhileBinningShowsTheNewData()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(1);
    h->setFixedRange(QCPRange(0, 10));
    h->setDataSource(values({1, 2}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    h->setDataSource(values({1, 2, 3, 4, 5}));
    QVERIFY(h->pipeline().isBusy());
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(h->histogram()->heights[0][0], 5.0);
}

void TestHistogramPlottable::exportAfterAScreenFrameWhileBinningShowsTheNewBars()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(1);
    h->setFixedRange(QCPRange(0, 10));
    h->setColumnColors({ Qt::red });
    h->setDataSource(values({ 1, 2 }));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 6);
    mPlot->replot(); // screen frame: the two-sample bars

    h->setDataSource(values({ 1, 2, 3, 4, 5 }));
    QVERIFY(h->pipeline().isBusy());
    mPlot->replot(); // screen frame while the new binning runs: still the old bars
    const QImage img = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QColor inside = img.pixelColor(int(mPlot->xAxis->coordToPixel(5)),
                                         int(mPlot->yAxis->coordToPixel(4)));
    QVERIFY2(inside.red() > 150 && inside.green() < 120 && inside.blue() < 120,
             qPrintable(QString("the export replayed the screen bars: pixel is %1").arg(inside.name())));
}

static bool isRedish(QColor c) { return c.red() > 150 && c.green() < 120 && c.blue() < 120; }

void TestHistogramPlottable::barsAreDrawnUpToTheirHeight()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({Qt::red});
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    const QImage img = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const auto px = [&](double x, double y) {
        return img.pixelColor(int(mPlot->xAxis->coordToPixel(x)), int(mPlot->yAxis->coordToPixel(y)));
    };
    QVERIFY(isRedish(px(0.5, 2)));
    QVERIFY(!isRedish(px(0.5, 4.5)));
    QVERIFY(isRedish(px(1.5, 4.5)));
}


void TestHistogramPlottable::barsRecordFillAndOutline()
{
    auto* h = mPlot->add<Probe>().get();
    h->setColumnColors({Qt::red});
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const auto* batch = firstBatch(h->core());
    QVERIFY(batch);
    QCOMPARE(batch->brush.color(), QColor(Qt::red));
    QCOMPARE(batch->pen.color(), QColor(Qt::red).darker(125));
}

void TestHistogramPlottable::barsRecordAtTheirAxisCoordinates()
{
    auto* h = mPlot->add<Probe>().get();
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const auto* batch = firstBatch(h->core());
    QVERIFY(batch);
    QCOMPARE(batch->boxes->aKey, (std::vector<double> {0, 1}));
    QCOMPARE(batch->boxes->aValue, (std::vector<double> {0, 0}));
    QCOMPARE(batch->boxes->bKey, (std::vector<double> {1, 2}));
    QCOMPARE(batch->boxes->bValue, (std::vector<double> {3, 6}));
}

void TestHistogramPlottable::histogramColumnIsOneBatch()
{
    auto* h = mPlot->add<Probe>().get();
    h->setBinned({0, 1, 2, 3}, {{3, 6, 2}});
    mPlot->xAxis->setRange(0, 3);
    mPlot->yAxis->setRange(0, 8);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(int(Internals::recordedCommandCount(h->core())), 1);
    const auto* batch = firstBatch(h->core());
    QVERIFY(batch);
    QCOMPARE(int(batch->boxes->aKey.size()), 3);
}

void TestHistogramPlottable::aPanKeepsTheRecording()
{
    auto* h = mPlot->add<Probe>().get();
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(h->core().hasRecording());
    const auto recordings = h->core().recordingCount();
    mPlot->xAxis->moveRange(0.5);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(h->core().recordingCount(), recordings);
}

void TestHistogramPlottable::stepIsOnePolylinePerColumn()
{
    auto* h = mPlot->add<Probe>().get();
    h->setColumnColors({Qt::red, Qt::blue});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}, {1, 2}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(commandCount<qcp::PolylineDataCmd>(h->core()), 2);
    QCOMPARE(commandCount<qcp::RectsCmd>(h->core()), 2);
}

void TestHistogramPlottable::stepRecordsOnlyAPolyline()
{
    auto* h = mPlot->add<Probe>().get();
    h->setColumnColors({Qt::red});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(commandCount<qcp::RectsCmd>(h->core()), 0);
    const auto* line = firstPolyline(h->core());
    QVERIFY(line);
    QCOMPARE(line->points->front(), QPointF(0, 0));
    QCOMPARE(line->points->back(), QPointF(2, 0));
    QVERIFY(std::find(line->points->begin(), line->points->end(), QPointF(1, 3)) != line->points->end());
    QVERIFY(std::find(line->points->begin(), line->points->end(), QPointF(2, 6)) != line->points->end());
}

// A step is the top profile: it drops to the base only where a run of bars starts or ends, not
// at every inner edge (that would draw one box per bin).
void TestHistogramPlottable::stepDropsToTheBaseOnlyAtRunEnds()
{
    auto* h = mPlot->add<Probe>().get();
    h->setColumnColors({Qt::red});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2, 3}, {{3, 6, 2}});
    mPlot->xAxis->setRange(0, 3);
    mPlot->yAxis->setRange(0, 8);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const auto* line = firstPolyline(h->core());
    QVERIFY(line);
    const std::vector<QPointF> expected {{0, 0}, {0, 3}, {1, 3}, {1, 6}, {2, 6}, {2, 2}, {3, 2}, {3, 0}};
    QCOMPARE(*line->points, expected);
}

void TestHistogramPlottable::logValueAxisDrawsOnlyPositiveHeights()
{
    auto* h = mPlot->add<Probe>().get();
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(1, 10);
    h->setBinned({0, 1, 2, 3, 4, 5}, {{1, 0, -3, qQNaN(), 4}});
    mPlot->xAxis->setRange(0, 5);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const auto* batch = firstBatch(h->core());
    QVERIFY(batch);
    QCOMPARE(int(batch->boxes->aKey.size()), 2);
    QCOMPARE(batch->boxes->bValue, (std::vector<double> {1, 4}));
}

// A log axis has no zero: the bars and the step start at the axis' lower bound, and a pan of
// that axis moves the bound, so the recording follows it instead of keeping a stale base.
void TestHistogramPlottable::logValueAxisBaseFollowsTheAxisBottom()
{
    auto* bars = mPlot->add<Probe>().get();
    bars->setBinned({0, 1, 2}, {{20, 50}});
    auto* step = mPlot->add<Probe>().get();
    step->setStyle(QCPHistogram::Style::Step);
    step->setBinned({0, 1, 2}, {{20, 50}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(1, 100);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(firstBatch(bars->core())->boxes->aValue, (std::vector<double> {1, 1}));
    QCOMPARE(firstPolyline(step->core())->points->front(), QPointF(0, 1));
    mPlot->yAxis->setRange(10, 1000);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(firstBatch(bars->core())->boxes->aValue, (std::vector<double> {10, 10}));
    QCOMPARE(firstPolyline(step->core())->points->front(), QPointF(0, 10));
}

void TestHistogramPlottable::stepBreaksAtAnAbsentBar()
{
    auto* h = mPlot->add<Probe>().get();
    h->setStyle(QCPHistogram::Style::Step);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(1, 10);
    h->setBinned({0, 1, 2, 3}, {{4, 0, 4}});
    mPlot->xAxis->setRange(0, 3);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(Internals::recordedPolylineNaNs(h->core()) > 0);
}

void TestHistogramPlottable::emptyBinsOnALogAxisHaveNoBoxes()
{
    auto* h = mPlot->add<Probe>().get();
    h->setBinned({0, 1, 2, 3}, {{4, 0, 4}});
    mPlot->xAxis->setRange(0, 3);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(1, 10);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const auto* batch = firstBatch(h->core());
    QVERIFY(batch);
    QCOMPARE(int(batch->boxes->aKey.size()), 2);
}
// Drawing ignores the selection state, so a click must not select something that looks the same.
void TestHistogramPlottable::aHistogramIsNotSelectable()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    mPlot->replot();
    const QPointF insideABar(mPlot->xAxis->coordToPixel(0.5), mPlot->yAxis->coordToPixel(2));
    QCOMPARE(h->selectTest(insideABar, false), -1.0);
    QCOMPARE(h->selectTest(insideABar, true), -1.0);
}

void TestHistogramPlottable::verticalKeyAxisGrowsBarsAlongX()
{
    auto* h = mPlot->axisRect()->add<QCPHistogram>(mPlot->yAxis, mPlot->xAxis).get();
    h->setColumnColors({Qt::red});
    h->setBinned({0, 1, 2}, {{6, 2}});
    mPlot->yAxis->setRange(0, 2);
    mPlot->xAxis->setRange(0, 8);
    const QImage img = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const auto at = [&](double value, double key) {
        return QPointF(mPlot->xAxis->coordToPixel(value), mPlot->yAxis->coordToPixel(key));
    };

    for (const double key : {0.25, 0.75, 1.25, 1.75})
        for (const double value : {0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5})
        {
            const bool inABar = value < (key < 1 ? 6 : 2);
            QVERIFY2(isRedish(img.pixelColor(at(value, key).toPoint())) == inABar,
                     qPrintable(QStringLiteral("value %1, key %2").arg(value).arg(key)));
        }
}

namespace {
bool showWithRhi(QCustomPlot* plot)
{
    plot->show();
    if (!QTest::qWaitForWindowExposed(plot))
        return false;
    QCoreApplication::processEvents();
    return plot->rhi() != nullptr;
}
}

void TestHistogramPlottable::barsAreDrawnOnTheGpu()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({Qt::red});
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    mPlot->replot();
    const QImage frame = mPlot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const auto px = [&](double x, double y) {
        return frame.pixelColor(qRound(mPlot->xAxis->coordToPixel(x) * dpr),
                                qRound(mPlot->yAxis->coordToPixel(y) * dpr));
    };
    QVERIFY(isRedish(px(1.5, 4.5)));
    QVERIFY(!isRedish(px(0.5, 4.5)));
}

void TestHistogramPlottable::emptyBinOnALinearAxisKeepsTheStepLine()
{
    auto* h = mPlot->add<Probe>().get();
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2, 3}, {{4, 0, 4}});
    mPlot->xAxis->setRange(0, 3);
    mPlot->yAxis->setRange(0, 10);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(Internals::recordedPolylineNaNs(h->core()), 0);
}
namespace {
QColor exportedPixel(QCustomPlot* plot, double x, double y)
{
    const QImage img = plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    return img.pixelColor(int(plot->xAxis->coordToPixel(x)), int(plot->yAxis->coordToPixel(y)));
}
bool isLightRed(QColor c) { return c.red() > 200 && c.green() > 150 && c.green() < 235; }
}

void TestHistogramPlottable::stepWithOneColumnIsTheOutlineOnly()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({Qt::red});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    const QColor inside = exportedPixel(mPlot, 0.5, 2);
    QVERIFY2(inside.green() > 240 && inside.blue() > 240, qPrintable(inside.name()));
}

void TestHistogramPlottable::stepWithSeveralColumnsHasALightFill()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({Qt::red, Qt::blue});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}, {0, 0}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    const QColor inside = exportedPixel(mPlot, 0.5, 2);
    QVERIFY2(isLightRed(inside), qPrintable(inside.name()));
}

void TestHistogramPlottable::stepLegendIconIsAStepLine()
{
    auto* h = mPlot->add<Probe>().get();
    h->setColumnColors({Qt::red});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}});
    QImage image(60, 20, QImage::Format_ARGB32);
    image.fill(Qt::white);
    {
        QCPPainter painter(&image);
        h->drawIcon(&painter, QRectF(0, 0, 60, 20));
    }
    const QColor onStep = image.pixelColor(30, 9);
    QVERIFY2(isRedish(onStep), qPrintable(onStep.name()));
}

void TestHistogramPlottable::stepLegendIconFillsOnlyBelowTheStep()
{
    auto* h = mPlot->add<Probe>().get();
    h->setColumnColors({Qt::red, Qt::blue});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}, {0, 0}});
    QImage image(60, 20, QImage::Format_ARGB32);
    image.fill(Qt::white);
    {
        QCPPainter painter(&image);
        h->drawIcon(&painter, QRectF(0, 0, 60, 20));
    }
    const QColor above = image.pixelColor(8, 3);
    QVERIFY2(above.green() > 240, qPrintable(above.name()));
    const QColor below = image.pixelColor(8, 15);
    QVERIFY2(isLightRed(below), qPrintable(below.name()));
}

void TestHistogramPlottable::barsKeepATranslucentUserColour()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({QColor(255, 0, 0, 64)});
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    const QColor inside = exportedPixel(mPlot, 0.5, 2);
    QVERIFY2(isLightRed(inside), qPrintable(inside.name()));
}

namespace {
template <typename Signal>
void removeOn(QCustomPlot* plot, QCPHistogram* h, Signal signal)
{
    QObject::connect(
        h, signal, plot,
        [plot, alive = QPointer<QCPHistogram>(h)] {
            if (alive)
                plot->removePlottable(QCPHandle<QCPPlottable>(alive));
        },
        Qt::SingleShotConnection);
}
} // namespace

void TestHistogramPlottable::readySlotRemovingTheHistogramIsSafe()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    removeOn(mPlot, h, &QCPHistogram::histogramReady);
    h->setDataSource(values({0, 1, 2, 3, 4}));
    QTRY_COMPARE_WITH_TIMEOUT(mPlot->plottableCount(), 0, 5000);
    QTest::qWait(50);
}

void TestHistogramPlottable::preBinnedReadySlotRemovingTheHistogramIsSafe()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    removeOn(mPlot, h, &QCPHistogram::histogramReady);
    h->setBinned({0, 1, 2}, {{3, 5}});
    QCOMPARE(mPlot->plottableCount(), 0);
}

namespace {
QImage exportWithoutAntialiasing(QCustomPlot* plot)
{
    plot->setNotAntialiasedElements(QCP::aeAll);
    return plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
}

int pixelX(QCustomPlot* plot, double x) { return int(plot->xAxis->coordToPixel(x)); }
int pixelY(QCustomPlot* plot, double y) { return int(plot->yAxis->coordToPixel(y)); }

int rowsOfColor(const QImage& img, int x, int firstRow, int lastRow, QColor color)
{
    int count = 0;
    for (int y = firstRow; y <= lastRow; ++y)
        count += img.pixelColor(x, y).rgb() == color.rgb();
    return count;
}

bool isDark(QColor c) { return c.red() < 100 && c.green() < 100 && c.blue() < 100; }
}

void TestHistogramPlottable::logBinsHonourAFixedRangeStartingAtOne()
{
    mPlot->xAxis->setScale(QCPScale::log());
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setFixedRange(QCPRange(1, 100));
    h->setDataSource(values({5, 50}));
    QVERIFY(waitForResult(h));
    QCOMPARE(h->histogram()->edges.front(), 1.0);
    QCOMPARE(h->histogram()->edges.back(), 100.0);
}

void TestHistogramPlottable::fixedRangeStartingAtZeroFallsBackWhenTheAxisTurnsLog()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setFixedRange(QCPRange(0, 100));
    h->setDataSource(values({1, 100}));
    QVERIFY(waitForResult(h));
    QCOMPARE(h->histogram()->edges.front(), 0.0);
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    mPlot->xAxis->setScale(QCPScale::log());
    QVERIFY(ready.wait(5000));
    QVERIFY(h->histogram()->scale.isLog());
    QCOMPARE(h->histogram()->edges.front(), 1.0);
}

void TestHistogramPlottable::flatDataGetsAWidenedRange()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setDataSource(values({5, 5}));
    QVERIFY(waitForResult(h));
    QVERIFY(h->histogram()->edges.front() < 5.0);
    QVERIFY(h->histogram()->edges.back() > 5.0);
}

void TestHistogramPlottable::aSingleBinCanBePreBinned()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1}, {{3}});
    QVERIFY(h->histogram());
}

void TestHistogramPlottable::preBinnedCountsNothing()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{3, 5}, {1, 2}});
    QCOMPARE(h->histogram()->counted, (std::vector<int>{0, 0}));
}

void TestHistogramPlottable::positiveValueRangeStartsAtTheSmallestHeight()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2, 3}, {{0.5, 4, 16}});
    bool found = false;
    QCOMPARE(h->getValueRange(found, QCP::sdPositive).lower, 0.5);
    QVERIFY(found);
}

// Hidden, so no draw notices the scale: only the axis signal can trigger the re-bin.
void TestHistogramPlottable::keyAxisScaleChangeRebinsWithoutADraw()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setVisible(false);
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    mPlot->xAxis->setScale(QCPScale::log());
    QVERIFY(ready.wait(5000));
    QVERIFY(h->histogram()->scale.isLog());
}

// The transform was rebuilt for the new scale (setBins), so only the bars on show tell they are
// from the old one.
void TestHistogramPlottable::shownResultOfTheOtherScaleIsStaleEvenWhenTheTransformIsFresh()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    auto gate = std::make_shared<Gate>();
    const auto release = qScopeGuard([gate] { gate->open = true; });
    h->setDataSource(gated({1, 10, 100, 1000}, gate));
    QVERIFY(gate->waitEntered());
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setScale(QCPScale::log());
    h->setBins(7);
    const auto before = h->pipeline().currentGeneration();
    for (int i = 0; i < 5; ++i)
    {
        mPlot->replot();
        QCoreApplication::processEvents();
    }
    QCOMPARE(h->pipeline().currentGeneration() - before, uint64_t(1));
}

void TestHistogramPlottable::logAxisFromTheStartIsNotStale()
{
    mPlot->xAxis->setScale(QCPScale::log());
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    const auto before = h->pipeline().currentGeneration();
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    for (int i = 0; i < 3; ++i)
    {
        mPlot->replot();
        QCoreApplication::processEvents();
    }
    QTest::qWait(50);
    QCOMPARE(h->pipeline().currentGeneration(), before);
    QCOMPARE(ready.count(), 0);
}

void TestHistogramPlottable::normalizationIsAppliedToTheBars()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(2);
    h->setNormalization(QCP::HistogramNormalization::Probability);
    h->setDataSource(values({0, 1, 2, 3}));
    QVERIFY(waitForResult(h));
    QCOMPARE(h->histogram()->heights[0], (std::vector<double>{0.5, 0.5}));
}

// A reset for a scale stays in flight until its job delivers; the next stale scale needs a new one.
// xAxis2 is log before each move, so both log re-bins go through draw(), not the scale signal.
void TestHistogramPlottable::staleScaleIsResetAgainAfterAJobDelivered()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 10, 100, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    mPlot->xAxis2->setScale(QCPScale::log());
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && h->histogram()->scale.isLog(), 5000);
    QVERIFY(settle(h));
    h->setVisible(false);
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis));
    h->setBins(4);
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && !h->histogram()->scale.isLog(), 5000);
    QVERIFY(settle(h));
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    h->setVisible(true);
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && h->histogram()->scale.isLog(), 5000);
}

// A job of the old scale lands on a hidden plot: nothing but its own check can ask for the new bars.
void TestHistogramPlottable::resultOfTheOldScaleIsResetWithoutADraw()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setVisible(false);
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    h->setBins(3);
    auto gate = std::make_shared<Gate>();
    const auto release = qScopeGuard([gate] { gate->open = true; });
    h->setDataSource(gated({1, 10, 100, 1000}, gate));
    QVERIFY(gate->waitEntered());
    mPlot->xAxis2->setScale(QCPScale::log());
    gate->open = true;
    QTRY_VERIFY_WITH_TIMEOUT(h->histogram() && h->histogram()->scale.isLog(), 5000);
}

void TestHistogramPlottable::nonPositiveBinCountsAreIgnored()
{
    gRefusals = 0;
    const auto previous = qcp::setMisuseHandler(countRefusal);
    const auto restore = qScopeGuard([previous] { qcp::setMisuseHandler(previous); });
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(4);
    h->setBins(0);
    QCOMPARE(h->bins(), 4);
    h->setBins(-3);
    QCOMPARE(h->bins(), 4);
    QCOMPARE(gRefusals, 2); // refused, saying why
}

void TestHistogramPlottable::theSameBinCountDoesNotRebin()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(4);
    h->setDataSource(values({0, 1, 2, 3}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    const auto before = h->pipeline().currentGeneration();
    h->setBins(4);
    QCOMPARE(h->pipeline().currentGeneration(), before);
}

bool TestHistogramPlottable::repaintFollows(QCPHistogram* h, const std::function<void()>& change)
{
    mPlot->replot();
    QTest::qWait(20);
    const auto buffer = h->layer()->mPaintBuffer.toStrongRef();
    if (!buffer || buffer->contentDirty())
        return false;
    QSignalSpy replotted(mPlot, &QCustomPlot::afterReplot);
    change();
    return buffer->contentDirty() && replotted.wait(2000);
}

void TestHistogramPlottable::changingTheStyleRequestsARepaint()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{3, 6}});
    QVERIFY(repaintFollows(h, [&] { h->setStyle(QCPHistogram::Style::Step); }));
}

void TestHistogramPlottable::changingTheColoursRequestsARepaint()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{3, 6}});
    QVERIFY(repaintFollows(h, [&] { h->setColumnColors({Qt::red}); }));
}

void TestHistogramPlottable::newBarsRequestARepaint()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{3, 6}});
    QVERIFY(repaintFollows(h, [&] { h->setBinned({0, 1, 2}, {{4, 5}}); }));
}

// No source, so there is nothing to bin for the other scale: the export itself must not re-bin.
void TestHistogramPlottable::exportOfPreBinnedBarsDoesNotRebin()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{3, 6}});
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->xAxis2->setScale(QCPScale::log());
    const auto before = h->pipeline().currentGeneration();
    QSignalSpy ready(h, &QCPHistogram::histogramReady);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(h->pipeline().currentGeneration(), before);
    QCOMPARE(ready.count(), 0);
}

// The export paints a stale scale, which queues the one reset; a fresh transform would drop it.
void TestHistogramPlottable::exportOfPreBinnedBarsOnAStaleScaleQueuesOneReset()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1, 2}, {{3, 6}});
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    setScaleTypeSilently(mPlot->xAxis2, QCPScale::log());
    const auto before = h->pipeline().currentGeneration();
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QTest::qWait(50);
    QCOMPARE(h->pipeline().currentGeneration() - before, uint64_t(1));
}

// The automatic edges of the old scale must not outlive it: they may be wider than the data.
// The new axis is log before the move, so only the export can notice the scale.
void TestHistogramPlottable::exportOfAStaleScaleForgetsTheAutoRange()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBins(3);
    h->setDataSource(values({1, 1000}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    h->setDataSource(values({10, 100}));
    QVERIFY(waitForResult(h));
    QVERIFY(settle(h));
    QCOMPARE(h->histogram()->edges.front(), 1.0);
    mPlot->xAxis2->setScale(QCPScale::log());
    h->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(h->histogram()->scale.isLog());
    QCOMPARE(h->histogram()->edges.front(), 10.0);
    QCOMPARE(h->histogram()->edges.back(), 100.0);
}

void TestHistogramPlottable::emptyHistogramHasNoContent()
{
    auto* h = mPlot->add<Probe>().get();
    QVERIFY(!h->canProduceContent());
    h->setBinned({0, 1, 2}, {{3, 5}});
    QVERIFY(h->canProduceContent());
}

void TestHistogramPlottable::withoutBarsThereIsNoKeyRange()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    bool found = true;
    const QCPRange keyRange = h->getKeyRange(found);
    QVERIFY(keyRange == QCPRange());
    QVERIFY(!found);
}

void TestHistogramPlottable::noPositiveEdgeMeansNoPositiveKeyRange()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({-2, -1, 0}, {{1, 1}});
    bool found = true;
    const QCPRange keyRange = h->getKeyRange(found, QCP::sdPositive);
    QVERIFY(keyRange == QCPRange());
    QVERIFY(!found);
}

void TestHistogramPlottable::positiveKeyRangeStartsAtTheFirstPositiveEdge()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({-1, 0, 0.5, 2}, {{1, 1, 1}});
    bool found = false;
    const QCPRange r = h->getKeyRange(found, QCP::sdPositive);
    QVERIFY(found);
    QCOMPARE(r.lower, 0.5);
    QCOMPARE(r.upper, 2.0);
}

void TestHistogramPlottable::keyRangeSpansTheEdges()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({-2, -1, 0}, {{1, 1}});
    bool found = false;
    const QCPRange r = h->getKeyRange(found);
    QVERIFY(found);
    QCOMPARE(r.lower, -2.0);
    QCOMPARE(r.upper, 0.0);
}

void TestHistogramPlottable::valueRangeOfSmallHeightsStartsAtZero()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setBinned({0, 1}, {{0.5}});
    bool found = false;
    const QCPRange r = h->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(r.lower, 0.0);
    QCOMPARE(r.upper, 0.5);
}

void TestHistogramPlottable::barsHaveADarkerOutlineAroundTheBase()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({Qt::red});
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(-2, 8);
    const QImage img = exportWithoutAntialiasing(mPlot);
    const int base = pixelY(mPlot, 0);
    QVERIFY(rowsOfColor(img, pixelX(mPlot, 0.5), base - 1, base + 1, QColor(Qt::red).darker(125)) > 0);
}

void TestHistogramPlottable::stepOutlineIsOnePixelThick()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({Qt::red});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(-2, 8);
    const QImage img = exportWithoutAntialiasing(mPlot);
    const int top = pixelY(mPlot, 3);
    QCOMPARE(rowsOfColor(img, pixelX(mPlot, 0.5), top - 3, top + 3, Qt::red), 1);
}

void TestHistogramPlottable::stepOutlineHasNoBase()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({Qt::red});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(-2, 8);
    const QImage img = exportWithoutAntialiasing(mPlot);
    const int base = pixelY(mPlot, 0);
    QCOMPARE(rowsOfColor(img, pixelX(mPlot, 0.5), base - 1, base + 1, Qt::red), 0);
}

void TestHistogramPlottable::fillHasNoBorderWhateverPenThePainterHad()
{
    auto* h = mPlot->add<Probe>().get();
    h->setColumnColors({Qt::red, Qt::blue});
    h->setStyle(QCPHistogram::Style::Step);
    h->setBinned({0, 1, 2}, {{3, 6}, {0, 0}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(-2, 8);
    mPlot->setViewport(QRect(0, 0, 400, 300));
    mPlot->replot();
    QImage img(400, 300, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    {
        QCPPainter painter(&img);
        painter.setPen(QPen(Qt::green));
        h->paintOn(&painter);
    }
    const int y = pixelY(mPlot, 1.5), edge = pixelX(mPlot, 1.0);
    for (int x = edge - 1; x <= edge + 1; ++x)
    {
        const QColor c = img.pixelColor(x, y);
        QVERIFY2(!(c.green() > c.red() + 60 && c.green() > c.blue() + 60), qPrintable(c.name()));
    }
}

void TestHistogramPlottable::anAlmostTransparentFillStillPaints()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setColumnColors({QColor(255, 0, 0, 1)});
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(-2, 8);
    const QImage img = exportWithoutAntialiasing(mPlot);
    const QColor inside = img.pixelColor(pixelX(mPlot, 0.5), pixelY(mPlot, 1.5));
    QCOMPARE(inside.red(), 255);
    QCOMPARE(inside.green(), 254);
    QCOMPARE(inside.blue(), 254);
}

void TestHistogramPlottable::anAlmostTransparentFillIsRecorded()
{
    auto* h = mPlot->add<Probe>().get();
    h->setColumnColors({QColor(255, 0, 0, 1)});
    h->setBinned({0, 1, 2}, {{3, 6}});
    mPlot->xAxis->setRange(0, 2);
    mPlot->yAxis->setRange(0, 8);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const auto* batch = firstBatch(h->core());
    QVERIFY(batch);
    QCOMPARE(batch->brush.color().alpha(), 1);
    QCOMPARE(int(batch->boxes->aKey.size()), 2);
}

void TestHistogramPlottable::dataCallsAreCounted()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    const auto countsAre = [&](const std::vector<double>& expected)
    { return settle(h) && counts(h) == expected; };
    h->setData(QVector<double> { 1, 2, 3 });
    QVERIFY(countsAre({ 3 }));
    h->addData(4);
    h->addData(std::vector<float> { 5, 6 });
    QVERIFY(countsAre({ 6 }));
    h->removeFirst(2);
    QVERIFY(countsAre({ 4 }));
    h->setData(std::vector<std::vector<double>> { { 1, 2 }, { 3, 4 } });
    h->addData(std::vector<std::vector<double>> { { 1 }, { 3 } });
    QVERIFY(countsAre({ 3, 3 }));
    h->removeFirst(100);
    QVERIFY(settle(h));
    QVERIFY(!h->histogram());

    gRefusals = 0;
    qcp::setMisuseHandler(countRefusal);
    const auto restore = qScopeGuard([] { qcp::setMisuseHandler(nullptr); });
    h->setData(std::vector<std::vector<double>> { { 1, 2 }, { 3 } });
    h->setData(std::vector<std::vector<double>> { { 1, 2 }, { 3, 4 } });
    h->addData(1); // two columns
    h->addData(std::vector<std::vector<double>> { {}, { 3 } });
    h->removeFirst(-1);
    QCOMPARE(gRefusals, 4);
    QVERIFY(countsAre({ 2, 2 }));
}

void TestHistogramPlottable::eachDataCallIsAnnouncedOnceItsBarsAreThere()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    QList<qsizetype> announced;
    connect(h, &QCPPlottable::dataCommitted, h, [&] { announced << qsizetype(counts(h).at(0)); });
    h->setData(QVector<double> { 1, 2, 3 });
    QVERIFY(announced.isEmpty());
    QVERIFY(settle(h));
    h->addData(4);
    QVERIFY(settle(h));
    h->setBins(7); // the same data
    QVERIFY(settle(h));
    QCOMPARE(announced, (QList<qsizetype> { 3, 4 }));
    h->setBinned({ 0, 1, 2 }, { { 5, 5 } });
    QCOMPARE(announced, (QList<qsizetype> { 3, 4, 10 }));
    h->setDataSource(nullptr);
    QVERIFY(settle(h));
    QCOMPARE(announced.size(), 3);
}

// Under the thread sanitizer this is the test of the rows a worker reads while more are added.
void TestHistogramPlottable::aRunningJobDoesNotSeeRowsAddedLater()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setData(std::vector<double>(200'000, 1.0));
    for (int i = 0; i < 50; ++i)
    {
        h->addData(std::vector<double>(1'000, 2.0));
        h->removeFirst(500);
        QCoreApplication::processEvents();
    }
    QVERIFY(settle(h));
    QCOMPARE(counts(h), std::vector<double> { 225'000 });
}

void TestHistogramPlottable::viewedValuesCannotBeEdited()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    const std::vector<float> values { 1, 2, 3 };
    h->viewData(values, qcp::unowned);
    QVERIFY(settle(h));
    QCOMPARE(counts(h), std::vector<double> { 3 });
    gRefusals = 0;
    qcp::setMisuseHandler(countRefusal);
    const auto restore = qScopeGuard([] { qcp::setMisuseHandler(nullptr); });
    h->addData(4);
    h->removeFirst(1);
    QCOMPARE(gRefusals, 2);
}

void TestHistogramPlottable::aHistogramShownAlreadyBinnedStartsAnew()
{
    auto* h = mPlot->add<QCPHistogram>().get();
    h->setData(std::vector<double> { 1, 2, 3 });
    h->setBinned({ 0, 1, 2 }, { { 5, 5 } });
    h->addData(1);
    QVERIFY(settle(h));
    QCOMPARE(counts(h), std::vector<double> { 1 });
}
