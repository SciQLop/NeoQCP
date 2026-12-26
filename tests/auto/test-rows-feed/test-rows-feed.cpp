#include "test-rows-feed.h"
#include "../misuse-recorder.h"
#include "polar/polar-area.h"
#include "polar/polargraph.h"
#include "qcustomplot.h"
#include <QThread>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <vector>

namespace
{
using Numbers = std::vector<double>;

// The feed must be used off the plot's thread: a call made on it proves less.
void onAWorker(std::function<void()> work)
{
    const std::unique_ptr<QThread> thread(QThread::create(std::move(work)));
    thread->start();
    QVERIFY(thread->wait(5000));
}

template <class Plottable>
QCPHandle<Plottable> onAPlot(QCustomPlot& plot)
{
    return plot.axisRect()->add<Plottable>();
}

// Sends \a calls from a worker and returns how many rows the plottable has once they ran.
template <class Plottable, class Calls>
qsizetype rowsAfter(Calls calls)
{
    QCustomPlot plot;
    const auto plottable = onAPlot<Plottable>(plot);
    const auto feed = plottable->feed();
    onAWorker([&] { calls(feed); });
    if (plottable->dataCount() != 0)
        return -1; // it ran on the worker
    QCoreApplication::processEvents();
    return plottable->dataCount();
}

qcp::intervals::Columns oneInterval()
{
    return { .start = { 0 }, .stop = { 1 }, .lane = { 0 }, .category = { 0 }, .ids = { 7 }, .labels = {} };
}
} // namespace

void TestRowsFeed::everyCallReachesThePlottable_data()
{
    QTest::addColumn<std::function<qsizetype()>>("rows");
    QTest::addColumn<int>("expected");
    using Rows = std::function<qsizetype()>;
    static const Numbers three { 1, 2, 3 };
    static const QVector<double> qThree { 1, 2, 3 };

    QTest::newRow("bars") << Rows([] {
        return rowsAfter<QCPBars>([](const QCPBarsFeed& feed) {
            feed.setData(three, three);
            feed.addData(three, qThree);
            feed.addData(4.0, 4.0);
            feed.removeDataBefore(2);
            feed.removeDataAfter(3.5);
        });
    }) << 4;
    QTest::newRow("bars, rows") << Rows([] {
        return rowsAfter<QCPBars>([](const QCPBarsFeed& feed) {
            feed.setData(std::vector<QCPBarsData> { { 1, 1 }, { 2, 2 } });
            feed.addData(QCPBarsData(3, 3));
        });
    }) << 3;
    QTest::newRow("curve") << Rows([] {
        return rowsAfter<QCPCurve>([](const QCPCurveFeed& feed) {
            feed.setData(three, three);
            feed.addData(5.0, 5.0);
            feed.removeData(0, 0);
        });
    }) << 3;
    QTest::newRow("candles") << Rows([] {
        return rowsAfter<QCPFinancial>([](const QCPFinancialFeed& feed) {
            feed.setData(three, three, three, three, three);
            feed.addData(QCPFinancialData { .key = 5, .open = 5, .high = 5, .low = 5, .close = 5 });
        });
    }) << 4;
    QTest::newRow("boxes") << Rows([] {
        return rowsAfter<QCPStatisticalBox>([](const QCPStatisticalBoxFeed& feed) {
            feed.setData(three, three, three, three, three, three);
            feed.addData(QCPStatisticalBoxData { .key = 5, .minimum = 5, .lowerQuartile = 5, .median = 5, .upperQuartile = 5, .maximum = 5 }, QVector<double> { 9 });
        });
    }) << 4;
    QTest::newRow("error bars") << Rows([] {
        return rowsAfter<QCPErrorBars>([](const QCPErrorBarsFeed& feed) {
            feed.setData(three, three);
            feed.addData(1.0);
            feed.addData(qThree);
            feed.removeFirst(2);
        });
    }) << 5;
    QTest::newRow("polar graph") << Rows([] {
        QCustomPlot plot;
        const auto graph = plot.add<QCPPolarArea>(0, 1)->add<QCPPolarGraph>();
        const QCPPolarGraphFeed feed = graph->feed();
        onAWorker([&] {
            feed.setData(three, three);
            feed.addData(5.0, 5.0);
        });
        QCoreApplication::processEvents();
        return graph->dataCount();
    }) << 4;
    QTest::newRow("intervals") << Rows([] {
        QCustomPlot plot;
        const auto intervals = plot.axisRect()->add<QCPIntervals>();
        const QCPIntervalsFeed feed = intervals->feed();
        onAWorker([&] { feed.setData(oneInterval()); });
        QCoreApplication::processEvents();
        return qsizetype(intervals->rowCount());
    }) << 1;
    QTest::newRow("intervals, data calls") << Rows([] {
        QCustomPlot plot;
        const auto intervals = plot.axisRect()->add<QCPIntervals>();
        const QCPIntervalsFeed feed = intervals->feed();
        onAWorker([&] {
            feed.setData(oneInterval());
            auto later = oneInterval();
            later.start = { 10 };
            later.stop = { 11 };
            later.ids = { 8 };
            feed.addData(std::move(later));
            feed.removeDataBefore(1);
            feed.addData(oneInterval());
            feed.removeDataAfter(5);
            feed.removeData(0, 0);
            feed.clearData();
            feed.addData(oneInterval());
        });
        QCoreApplication::processEvents();
        return qsizetype(intervals->rowCount());
    }) << 1;
    QTest::newRow("histogram") << Rows([] {
        QCustomPlot plot;
        const auto histogram = onAPlot<QCPHistogram>(plot);
        const QCPHistogramFeed feed = histogram->feed();
        QSignalSpy committed(histogram.get(), &QCPPlottable::dataCommitted);
        onAWorker([&] {
            feed.setData(three);
            feed.addData(4.0);
            feed.addData(qThree);
            feed.removeFirst(2);
        });
        if (!committed.wait(5000))
            return qsizetype(-1);
        qsizetype counted = 0;
        for (const double height : histogram->histogram().heights().front())
            counted += qsizetype(height);
        return counted;
    }) << 5;
}

void TestRowsFeed::everyCallReachesThePlottable()
{
    QFETCH(std::function<qsizetype()>, rows);
    QFETCH(int, expected);
    const test_misuse::Scoped misuse;
    QCOMPARE(rows(), qsizetype(expected));
    QVERIFY(test_misuse::calls.empty());
}

void TestRowsFeed::theArraysAreCopiedBeforeTheCallReturns()
{
    QCustomPlot plot;
    const auto bars = onAPlot<QCPBars>(plot);
    const QCPBarsFeed feed = bars->feed();
    onAWorker([&] {
        Numbers keys { 1, 2 }, values { 3, 4 };
        double raw[] = { 5, 6 };
        const double keysOfRaw[] = { 3, 4 };
        feed.setData(std::span<const double>(keys), values);
        feed.addData(std::span<const double>(keysOfRaw), std::span<const double>(raw));
        keys.assign(2, 0);
        values.assign(2, 0);
        raw[0] = raw[1] = 0;
    });
    QCoreApplication::processEvents();
    QCOMPARE(bars->dataCount(), 4);
    for (int i = 0; i < 4; ++i)
        QCOMPARE(bars->at(i).value, 3.0 + i);
}

void TestRowsFeed::aViewKeepsItsArraysThroughTheQueue()
{
    QCustomPlot plot;
    const auto curve = onAPlot<QCPCurve>(plot);
    const QCPCurveFeed feed = curve->feed();
    auto numbers = std::make_shared<Numbers>(Numbers { 1, 2, 3 });
    const std::weak_ptr<Numbers> watched = numbers;
    onAWorker([&] {
        const std::span<const double> view(*numbers);
        feed.viewData(view, view, view, qcp::keep(std::move(numbers)));
    });
    QVERIFY(!watched.expired());
    QCoreApplication::processEvents();
    QCOMPARE(curve->at(2).value, 3.0);
    QCOMPARE(watched.lock()->size(), size_t(3));
    curve->setData(Numbers { 1 }, Numbers { 1 });
    QVERIFY(watched.expired());
}

void TestRowsFeed::aRemovedPlottableDisconnects_data()
{
    QTest::addColumn<bool>("takesThePlot");
    QTest::newRow("removed") << false;
    QTest::newRow("its plot deleted") << true;
}

void TestRowsFeed::aRemovedPlottableDisconnects()
{
    QFETCH(bool, takesThePlot);
    const test_misuse::Scoped misuse;
    auto plot = std::make_unique<QCustomPlot>();
    const auto bars = onAPlot<QCPBars>(*plot);
    const auto errors = onAPlot<QCPErrorBars>(*plot);
    const auto histogram = onAPlot<QCPHistogram>(*plot);
    const auto intervals = onAPlot<QCPIntervals>(*plot);
    const QCPBarsFeed toBars = bars->feed();
    const QCPErrorBarsFeed toErrors = errors->feed();
    const QCPHistogramFeed toHistogram = histogram->feed();
    const QCPIntervalsFeed toIntervals = intervals->feed();
    const auto send = [&] {
        toBars.addData(1.0, 1.0);
        toErrors.addData(1.0);
        toHistogram.addData(1.0);
        toIntervals.setData(oneInterval());
    };
    QVERIFY(toBars.connected() && toErrors.connected() && toHistogram.connected() && toIntervals.connected());
    onAWorker(send); // on their way when the plottables go
    if (takesThePlot)
        plot.reset();
    else
        for (const QCPHandle<QCPPlottable>& gone :
             { QCPHandle<QCPPlottable>(bars), QCPHandle<QCPPlottable>(errors),
               QCPHandle<QCPPlottable>(histogram), QCPHandle<QCPPlottable>(intervals) })
            plot->removePlottable(gone);
    QVERIFY(!toBars.connected() && !toErrors.connected() && !toHistogram.connected()
            && !toIntervals.connected());
    onAWorker(send);
    QCoreApplication::processEvents();
    QVERIFY(test_misuse::calls.empty());
}

// A plottable lets go of the arrays it viewed while it dies, which runs the caller's code.
void TestRowsFeed::aKeeperThatRunsTheEventLoopFeedsNoDyingPlottable()
{
    struct RunsTheEventLoop
    {
        ~RunsTheEventLoop() { QCoreApplication::processEvents(); }
    };
    const test_misuse::Scoped misuse;
    const Numbers numbers { 1, 2 };
    const std::span<const double> view(numbers);
    const auto dies = [&](auto plottable, auto showView, auto send) {
        showView(*plottable, qcp::keep(std::make_shared<RunsTheEventLoop>()));
        QCoreApplication::processEvents();
        const auto feed = plottable->feed();
        onAWorker([&] { send(feed); });
        plottable.reset();
        QVERIFY(!feed.connected());
    };
    const auto addPoint = [](const auto& feed) { feed.addData(3.0, 3.0); };
    const auto addValue = [](const auto& feed) { feed.addData(3.0); };
    dies(std::make_unique<QCPErrorBars>(), [&](auto& p, auto keeper) { p.viewData(view, keeper); }, addValue);
    dies(std::make_unique<QCPHistogram>(), [&](auto& p, auto keeper) { p.viewData(view, keeper); }, addValue);
    dies(std::make_unique<QCPBars>(), [&](auto& p, auto keeper) { p.viewData(view, view, keeper); }, addPoint);
    dies(std::make_unique<QCPCurve>(), [&](auto& p, auto keeper) { p.viewData(view, view, view, keeper); }, addPoint);
    QVERIFY(test_misuse::calls.empty());
}

void TestRowsFeed::refusedDataIsReportedOnThePlotThread()
{
    const test_misuse::Scoped misuse;
    QCustomPlot plot;
    const auto bars = onAPlot<QCPBars>(plot);
    const QCPBarsFeed feed = bars->feed();
    onAWorker([&] { feed.setData(Numbers { 1, 2 }, Numbers { 1 }); });
    QVERIFY(test_misuse::calls.empty());
    QCoreApplication::processEvents();
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(QString::fromStdString(test_misuse::calls[0].where).contains(QStringLiteral("setData")));
    QCOMPARE(bars->dataCount(), 0);
}

void TestRowsFeed::aDefaultFeedReportsMisuse()
{
    const test_misuse::Scoped misuse;
    QCPBarsFeed().addData(1.0, 1.0);
    QCPIntervalsFeed().setData(oneInterval());
    QCOMPARE(test_misuse::calls.size(), size_t(2));
}

void TestRowsFeed::aUsersRowTypeHasAFeed()
{
    // A user's own plot type is a QCPPlottable1D of its row, with nothing else to write.
    struct Points : QCPPlottable1D<QCPGraphData>
    {
        void draw(QCPDrawContext&) const override {}
        void drawLegendIcon(QCPDrawContext&) const override {}
        double selectTest(const QPointF&, bool, QVariant*) const override { return -1; }
        QCPRange getKeyRange(bool& found, QCP::SignDomain) const override { found = false; return {}; }
        QCPRange getValueRange(bool& found, QCP::SignDomain, const QCPRange&) const override { found = false; return {}; }
    };
    QCustomPlot plot;
    const auto points = plot.axisRect()->add<Points>();
    const auto feed = points->feed();
    onAWorker([&] {
        feed.setData(std::vector<QCPGraphData> { { 1, 1 }, { 2, 2 } });
        feed.removeDataBefore(2);
    });
    QCoreApplication::processEvents();
    QCOMPARE(points->dataCount(), 1);
}

void TestRowsFeed::invalidIntervalsThrowOnTheCallingThread()
{
    QCustomPlot plot;
    const auto intervals = plot.axisRect()->add<QCPIntervals>();
    const QCPIntervalsFeed feed = intervals->feed();
    qcp::intervals::Columns wrong = oneInterval();
    wrong.stop.clear();
    bool threw = false;
    onAWorker([&] {
        try
        {
            feed.setData(wrong);
        }
        catch (const std::invalid_argument&)
        {
            threw = true;
        }
    });
    QVERIFY(threw);
}

void TestRowsFeed::addingARowWithAnIdAlreadyPresentReportsMisuseOnThePlotThread()
{
    QCustomPlot plot;
    const auto intervals = onAPlot<QCPIntervals>(plot);
    const QCPIntervalsFeed feed = intervals->feed();
    const test_misuse::Scoped misuse;
    onAWorker([&] { feed.setData(oneInterval()); });
    QCoreApplication::processEvents();
    QCOMPARE(intervals->rowCount(), 1);
    QVERIFY(test_misuse::calls.empty());
    qcp::intervals::Columns clashing = oneInterval();
    clashing.start = { 10 };
    clashing.stop = { 11 };
    onAWorker([&] { feed.addData(clashing); });
    QVERIFY(test_misuse::calls.empty());
    QCoreApplication::processEvents();
    QCOMPARE(intervals->rowCount(), 1);
    QCOMPARE(intervals->columns().start.front(), 0.0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY(QString::fromStdString(test_misuse::calls[0].what).contains(QStringLiteral("7")));
}

void TestRowsFeed::intervalDataCallsReachThePlottable()
{
    QCustomPlot plot;
    const auto intervals = plot.axisRect()->add<QCPIntervals>();
    const QCPIntervalsFeed feed = intervals->feed();
    onAWorker([&] {
        feed.setData(oneInterval());
        auto later = oneInterval();
        later.start = { 10 };
        later.stop = { 11 };
        later.ids = { 8 };
        feed.addData(std::move(later));
        feed.removeDataBefore(5);
    });
    QCoreApplication::processEvents();
    QCOMPARE(intervals->rowCount(), 1);
    QCOMPARE(intervals->columns().start.front(), 10.0);
    QCOMPARE(intervals->columns().ids.front(), qint64 { 8 });
}
