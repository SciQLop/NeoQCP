#include "test-data-feed.h"
#include <chrono>
#include "../misuse-recorder.h"
#include "../retire-helper.h"
#include "datasource/data-feed.h"
#include "datasource/feed-channel.h"
#include "datasource/pipeline-scheduler.h"
#include "qcustomplot.h"
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QPointer>
#include <QSemaphore>
#include <QThread>
#include <QTimer>
#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <numeric>
#include <ranges>
#include <source_location>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using qcp::detail::FeedChannel;

namespace
{
std::unique_ptr<QThread> started(std::function<void()> work)
{
    std::unique_ptr<QThread> thread(QThread::create(std::move(work)));
    thread->start();
    return thread;
}

// Not QTRY_*: that also sends the deferred deletes, which makes an outer pass of Qt's event loop go on
// to the drains posted meanwhile.
void processEventsUntil(const std::function<bool()>& done)
{
    const QDeadlineTimer limit(5000);
    while (!done() && !limit.hasExpired())
        QCoreApplication::processEvents();
}

// For work that would deadlock if the channel ran or freed a call under its mutex.
bool finishesOnAThread(std::function<void()> work)
{
    auto thread = started(std::move(work));
    const bool finished = thread->wait(5000);
    if (!finished)
        thread.release(); // a deadlocked thread can be neither stopped nor deleted
    return finished;
}

// Small and nothrow-copyable: libc++ keeps it inside the std::function and copies it on a move.
struct AsksWhetherOpenWhenCopiedOrFreed
{
    FeedChannel* channel;

    explicit AsksWhetherOpenWhenCopiedOrFreed(FeedChannel* asked) noexcept : channel(asked) {}
    AsksWhetherOpenWhenCopiedOrFreed(const AsksWhetherOpenWhenCopiedOrFreed& other) noexcept
            : channel(other.channel)
    {
        ask();
    }
    ~AsksWhetherOpenWhenCopiedOrFreed() { ask(); }
    void ask() const { [[maybe_unused]] const bool open = channel->isOpen(); }
    void operator()() const {}
};

// Stands for a numpy buffer guard: freeing it runs code that must not find the channel locked.
std::shared_ptr<void> asksWhetherOpenWhenFreed(FeedChannel* channel, std::atomic<int>& freed)
{
    return std::shared_ptr<void>(nullptr,
                                 [channel, &freed](void*)
                                 {
                                     [[maybe_unused]] const bool open = channel->isOpen();
                                     ++freed;
                                 });
}

using Points = std::vector<double>;
using FloatPoints = std::vector<float>;

bool onAWorker(std::function<void()> work)
{
    return started(std::move(work))->wait(5000);
}

QCPGraph* graphWithRows(QCustomPlot& plot, const Points& keys)
{
    QCPGraph* graph = plot.addGraph().get();
    graph->setData(keys, Points(keys.size(), 0.0));
    return graph;
}

struct NamedFeedCall
{
    const char* name;
    std::function<void(const QCPGraphFeed&)> call;
    int rows; // of a graph that had the keys 0, 1 and 2
};

const std::vector<NamedFeedCall>& graphFeedCalls()
{
    static const Points keys { 0, 1 };
    static const Points values { 2, 3 };
    static const std::vector<NamedFeedCall> calls = {
        { "setData(rvalue columns)",
          [](const QCPGraphFeed& f)
          { f.setData(Points { 0, 1 }, std::vector<Points> { { 2, 3 }, { 4, 5 } }); }, 2 },
        { "setData(rvalue float columns)",
          [](const QCPGraphFeed& f)
          { f.setData(FloatPoints { 0, 1 }, std::vector<FloatPoints> { { 2, 3 } }); }, 2 },
        { "setData(columns)",
          [](const QCPGraphFeed& f)
          {
              const std::vector<Points> columns { { 2, 3 }, { 4, 5 } };
              f.setData(keys, columns);
          },
          2 },
        { "setData(ranges)",
          [](const QCPGraphFeed& f)
          { f.setData(std::span<const double>(keys), std::span<const double>(values)); }, 2 },
        { "setData(QVector)",
          [](const QCPGraphFeed& f)
          { f.setData(QVector<double> { 0, 1 }, QVector<double> { 2, 3 }); }, 2 },
        { "setData(std::vector)",
          [](const QCPGraphFeed& f) { f.setData(Points { 0, 1 }, Points { 2, 3 }); }, 2 },
        { "setData(braced lists)",
          [](const QCPGraphFeed& f) { f.setData({ 0, 1 }, { 2, 3 }); }, 2 },
        { "addData(QVector)",
          [](const QCPGraphFeed& f)
          { f.addData(QVector<double> { 3, 4 }, QVector<double> { 2, 3 }); }, 5 },
        { "addData(ranges)",
          [](const QCPGraphFeed& f) { f.addData(FloatPoints { 3, 4 }, std::views::iota(2, 4)); }, 5 },
        { "addData(braced lists)", [](const QCPGraphFeed& f) { f.addData({ 3, 4 }, { 2, 3 }); }, 5 },
        { "addData(float columns)",
          [](const QCPGraphFeed& f)
          { f.addData(Points { 3, 4 }, std::vector<FloatPoints> { { 2, 3 } }); }, 5 },
        { "addData(double)", [](const QCPGraphFeed& f) { f.addData(3, 4); }, 4 },
        { "addData(columns)",
          [](const QCPGraphFeed& f)
          { f.addData(QVector<double> { 3, 4 }, std::vector<QVector<double>> { { 2, 3 } }); }, 5 },
        { "addData(double, span)",
          [](const QCPGraphFeed& f)
          {
              const std::array<double, 1> row { 4 };
              f.addData(3, std::span<const double>(row));
          },
          4 },
        { "removeDataBefore", [](const QCPGraphFeed& f) { f.removeDataBefore(1); }, 2 },
        { "removeDataAfter", [](const QCPGraphFeed& f) { f.removeDataAfter(0); }, 1 },
        { "removeData", [](const QCPGraphFeed& f) { f.removeData(0, 2); }, 0 },
        { "viewData",
          [](const QCPGraphFeed& f)
          {
              f.viewData(std::span<const double>(keys),
                         std::vector<std::span<const double>> { values }, qcp::unowned);
          },
          2 },
        { "viewData(containers)",
          [](const QCPGraphFeed& f) { f.viewData(keys, values, qcp::unowned); }, 2 },
        { "viewData(list of containers)",
          [](const QCPGraphFeed& f)
          {
              static const std::vector<Points> columns { { 2, 3 }, { 4, 5 } };
              f.viewData(keys, columns, qcp::unowned);
          },
          2 },
        { "viewRowMajorData",
          [](const QCPGraphFeed& f)
          { f.viewRowMajorData(std::span<const double>(keys), values.data(), 1, 1, qcp::unowned); },
          2 },
        { "setDataSource(shared)",
          [](const QCPGraphFeed& f)
          {
              f.setDataSource(std::shared_ptr<QCPDataSource>(
                  std::make_shared<QCPGrowableDataSource>(Points { 0, 1 },
                                                               std::vector<Points> { { 2, 3 } })));
          },
          2 },
        { "setDataSource(unique)",
          [](const QCPGraphFeed& f)
          {
              f.setDataSource(std::unique_ptr<QCPDataSource>(
                  std::make_unique<QCPGrowableDataSource>(Points { 0, 1 },
                                                               std::vector<Points> { { 2, 3 } })));
          },
          2 },
    };
    return calls;
}

std::atomic<int> sampleAllocations = 0;

template <class T>
struct CountingAllocator
{
    using value_type = T;
    CountingAllocator() = default;
    template <class U>
    CountingAllocator(const CountingAllocator<U>&) noexcept
    {
    }
    T* allocate(std::size_t n)
    {
        if constexpr (std::is_same_v<T, float>)
            ++sampleAllocations;
        return std::allocator<T>().allocate(n);
    }
    void deallocate(T* p, std::size_t n) { std::allocator<T>().deallocate(p, n); }
    friend bool operator==(const CountingAllocator&, const CountingAllocator&) { return true; }
};

struct Leaving
{
    const char* name;
    std::function<void(std::unique_ptr<QCustomPlot>&, QCPPlottable*)> leave;
};

const std::vector<Leaving>& waysToLeave()
{
    static const std::vector<Leaving> ways = {
        { "removed from the plot", [](std::unique_ptr<QCustomPlot>& plot, QCPPlottable* plottable)
          { plot->removePlottable(QCPHandle<QCPPlottable>(plottable)); } },
        { "deleted",
          [](std::unique_ptr<QCustomPlot>&, QCPPlottable* plottable) { delete plottable; } },
        { "plot deleted",
          [](std::unique_ptr<QCustomPlot>& plot, QCPPlottable*) { plot.reset(); } },
    };
    return ways;
}

QCPHistogram2D* histogramWithSamples(QCustomPlot& plot, const Points& keys)
{
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    histogram->setData(Points(keys), Points(keys.size(), 0.0));
    return histogram;
}

struct NamedHistogramFeedCall
{
    const char* name;
    std::function<void(const QCPHistogram2DFeed&)> call;
};

// Each leaves the two samples (0, 2) and (1, 3).
const std::vector<NamedHistogramFeedCall>& histogramFeedCalls()
{
    static const Points keys { 0, 1 };
    static const Points values { 2, 3 };
    static const auto source = []
    { return std::make_unique<QCPSoADataSource<Points, Points>>(keys, values); };
    static const std::vector<NamedHistogramFeedCall> calls = {
        { "setData(rvalues)",
          [](const QCPHistogram2DFeed& f) { f.setData(Points { 0, 1 }, FloatPoints { 2, 3 }); } },
        { "setData(lvalues)", [](const QCPHistogram2DFeed& f) { f.setData(keys, values); } },
        { "setData(borrowed)",
          [](const QCPHistogram2DFeed& f)
          { f.setData(std::span<const double>(keys), std::span<const double>(values)); } },
        { "setData(QVector)",
          [](const QCPHistogram2DFeed& f)
          { f.setData(QVector<double> { 0, 1 }, QVector<double> { 2, 3 }); } },
        { "viewData(pointers)",
          [](const QCPHistogram2DFeed& f)
          { f.viewData(keys.data(), values.data(), 2, qcp::unowned); } },
        { "viewData(spans)",
          [](const QCPHistogram2DFeed& f)
          {
              f.viewData(std::span<const double>(keys), std::span<const double>(values),
                         qcp::unowned);
          } },
        { "setDataSource(shared)",
          [](const QCPHistogram2DFeed& f)
          { f.setDataSource(std::shared_ptr<QCPDataSource>(source())); } },
        { "setDataSource(unique)",
          [](const QCPHistogram2DFeed& f)
          { f.setDataSource(std::unique_ptr<QCPDataSource>(source())); } },
    };
    return calls;
}

struct NamedQVectorCall
{
    const char* name;
    std::function<void(const QCPGraphFeed&, const QVector<double>&, const QVector<double>&)> call;
};

// Each sends the rows once, to an empty graph.
const std::vector<NamedQVectorCall>& qVectorCalls()
{
    using Column = QVector<double>;
    static const std::vector<NamedQVectorCall> calls = {
        { "addData(one column)", [](const QCPGraphFeed& f, const Column& keys, const Column& values)
          { f.addData(keys, values); } },
        { "addData(several columns)",
          [](const QCPGraphFeed& f, const Column& keys, const Column& values)
          { f.addData(keys, std::vector<Column> { values, values }); } },
        { "setData(one column)", [](const QCPGraphFeed& f, const Column& keys, const Column& values)
          { f.setData(keys, values); } },
        { "setData(several columns)",
          [](const QCPGraphFeed& f, const Column& keys, const Column& values)
          { f.setData(keys, std::vector<Column> { values, values }); } },
    };
    return calls;
}

// Hands \a send the rows (0, 2) and (1, 3) in QVectors over a buffer the caller goes on writing to.
void sendThenReuseTheBuffer(
    bool rawData, const std::function<void(const QVector<double>&, const QVector<double>&)>& send)
{
    Points keyBuffer { 0, 1 };
    Points valueBuffer { 2, 3 };
    QVector<double> keys(keyBuffer.begin(), keyBuffer.end());
    QVector<double> values(valueBuffer.begin(), valueBuffer.end());
    double* k = rawData ? keyBuffer.data() : keys.data();
    double* v = rawData ? valueBuffer.data() : values.data();
    if (rawData)
    {
        keys = QVector<double>(QArrayDataPointer<double>::fromRawData(k, 2));
        values = QVector<double>(QArrayDataPointer<double>::fromRawData(v, 2));
    }
    send(keys, values);
    std::fill_n(k, 2, -1.0);
    std::fill_n(v, 2, -1.0);
}

double countedSamples(const QCPHistogram2D& histogram)
{
    const QCPColorMapData* bins = histogram.pipeline().result();
    double total = 0;
    for (int key = 0; bins && key < bins->keySize(); ++key)
        for (int value = 0; value < bins->valueSize(); ++value)
            total += bins->cell(QCP::CellIndex { key, value });
    return total;
}

void processSomeEvents()
{
    for (int i = 0; i < 10; ++i)
        QCoreApplication::processEvents();
}

constexpr int kFullRows = 300'000; // too many to be moved by the append that finds no room
constexpr int kWaitLimitMs = 20'000;

// The rows (i, i) from setData(), which leaves no room behind them.
Points rampRows(int count)
{
    Points rows(static_cast<std::size_t>(count));
    std::iota(rows.begin(), rows.end(), 0.0);
    return rows;
}

QCPGraph* fullGraph(QCustomPlot& plot, int rows = kFullRows, int columns = 1)
{
    QCPGraph* graph = plot.addGraph().get();
    graph->setData(rampRows(rows), std::vector<Points>(static_cast<std::size_t>(columns), rampRows(rows)));
    const bool drawn = QTest::qWaitFor([graph] { return !graph->busy(); }, kWaitLimitMs);
    return drawn ? graph : nullptr;
}

const QCPDataSource& editedRows(const QCPGraph* graph)
{
    return *graph->editedDataSource().get();
}

// Keeps the one pipeline thread busy until open(), so that no copy is made meanwhile. Not through the
// plot's scheduler: a plot that is deleted would wait for it.
class ClosedPool
{
public:
    ClosedPool()
    {
        QCustomPlot::setMaxPipelineThreads(1);
        QCPPipelineScheduler::sharedPool()->start([gate = mGate] { gate->acquire(); });
    }
    ~ClosedPool()
    {
        open();
        QCustomPlot::setMaxPipelineThreads(mThreadsBefore);
    }
    Q_DISABLE_COPY_MOVE(ClosedPool)

    void open()
    {
        if (std::exchange(mClosed, false))
            mGate->release();
    }

private:
    const int mThreadsBefore = QCustomPlot::maxPipelineThreads();
    std::shared_ptr<QSemaphore> mGate = std::make_shared<QSemaphore>();
    bool mClosed = true;
};

// The events of the feeds go to the application object. The rows of the graph may move between two of
// them, when a worker's copy is ready, but not during one.
class RowsSeenByEachDrain : public QObject
{
public:
    explicit RowsSeenByEachDrain(QCPGraph* graph) : mGraph(graph)
    {
        qApp->installEventFilter(this);
        connect(graph, &QCPGraph::dataCommitted, this,
                [this]
                {
                    if (rows() != mRowsBefore)
                        ++moves;
                    mRowsBefore = rows();
                });
    }
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == qApp && event->type() == QEvent::MetaCall)
            mRowsBefore = rows();
        return false;
    }

    int moves = 0;

private:
    [[nodiscard]] const double* rows() const { return editedRows(mGraph).rawKeyData(); }

    QCPGraph* mGraph;
    const double* mRowsBefore = nullptr;
};

struct NamedAppend
{
    const char* name;
    int columns;
    int rows;
    std::function<void(const QCPGraphFeed&)> call;
};

// Each appends rows whose key and values are all kFullRows, or kFullRows + 1 for a second row.
const std::vector<NamedAppend>& appends()
{
    static const QVector<double> block { kFullRows, kFullRows + 1 };
    static const std::vector<NamedAppend> calls = {
        { "addData(QVector)", 1, 2, [](const QCPGraphFeed& f) { f.addData(block, block); } },
        { "addData(double)", 1, 1, [](const QCPGraphFeed& f) { f.addData(kFullRows, kFullRows); } },
        { "addData(columns)", 2, 2,
          [](const QCPGraphFeed& f)
          { f.addData(block, std::vector<QVector<double>> { block, block }); } },
        { "addData(double, span)", 2, 1,
          [](const QCPGraphFeed& f)
          {
              const std::array<double, 2> row { kFullRows, kFullRows };
              f.addData(kFullRows, std::span<const double>(row));
          } },
    };
    return calls;
}

using EditOfAGraph = std::function<void(QCPGraph*)>;

QThread* misuseThread = nullptr;

void recordWithThread(const char* where, const char* what)
{
    misuseThread = QThread::currentThread();
    test_misuse::record(where, what);
}
} // namespace

Q_DECLARE_METATYPE(EditOfAGraph)
Q_DECLARE_METATYPE(Points)

void TestDataFeed::callsRunInOrderOnTheGuiThread()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> order;
    std::vector<QThread*> threads;
    auto worker = started(
        [&]
        {
            for (int i = 0; i < 1000; ++i)
                channel->push(
                    [&, i]
                    {
                        order.push_back(i);
                        threads.push_back(QThread::currentThread());
                    });
        });
    QVERIFY(worker->wait(5000));
    QTRY_COMPARE(order.size(), size_t(1000)); // may take more than one turn

    std::vector<int> expected(1000);
    std::iota(expected.begin(), expected.end(), 0);
    QCOMPARE(order, expected);
    QCOMPARE(threads, std::vector<QThread*>(1000, QThread::currentThread()));
}

void TestDataFeed::nothingRunsBeforeTheEventLoopTurns()
{
    auto channel = std::make_shared<FeedChannel>();
    bool ran = false;
    channel->push([&ran] { ran = true; });
    QVERIFY(!ran);
    QCoreApplication::processEvents();
    QVERIFY(ran);
}

void TestDataFeed::aClosedChannelDropsEverything()
{
    auto channel = std::make_shared<FeedChannel>();
    int ran = 0;
    QVERIFY(channel->isOpen());
    for (int i = 0; i < 3; ++i)
        channel->push([&ran] { ++ran; });
    channel->close();
    channel->close();
    channel->push([&ran] { ++ran; });
    QCoreApplication::processEvents();
    QCOMPARE(ran, 0);
    QVERIFY(!channel->isOpen());
}

void TestDataFeed::closingFromInsideADrain_data()
{
    QTest::addColumn<bool>("fromANestedLoop");
    QTest::newRow("directly") << false;
    QTest::newRow("from a nested event loop") << true;
}

void TestDataFeed::closingFromInsideADrain()
{
    QFETCH(bool, fromANestedLoop);
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    // Also lets go of the channel, as a removed plottable does: the drain must keep it alive.
    auto closeAndForget = [&channel]
    {
        channel->close();
        channel.reset();
    };
    // In the nested case call 2 opens a loop, as a dialog would, and call 3 closes from inside it.
    const int closing = fromANestedLoop ? 3 : 2;
    for (int i = 1; i <= 5; ++i)
        channel->push(
            [&, i]
            {
                ran.push_back(i);
                if (i == closing)
                    closeAndForget();
                else if (fromANestedLoop && i == 2)
                    QCoreApplication::processEvents();
            });
    QCoreApplication::processEvents();
    std::vector<int> expected(closing);
    std::iota(expected.begin(), expected.end(), 1);
    QCOMPARE(ran, expected);
    QVERIFY(!channel);
}

void TestDataFeed::payloadsDieOutsideTheLock()
{
    auto channel = std::make_shared<FeedChannel>();
    std::atomic<int> freed = 0;
    auto pushAPayload = [&]
    { channel->push([payload = asksWhetherOpenWhenFreed(channel.get(), freed)] {}); };

    pushAPayload();
    QCoreApplication::processEvents(); // drained calls can only die on this thread
    QCOMPARE(freed.load(), 1);

    QVERIFY(finishesOnAThread(
        [&]
        {
            pushAPayload();
            channel->close(); // drops the queued call
            pushAPayload(); // refused: the channel is closed
        }));
    QCOMPARE(freed.load(), 3);
}

void TestDataFeed::smallCallsAreNotCopiedUnderTheLock()
{
    auto channel = std::make_shared<FeedChannel>();
    auto push = [&] { channel->push(AsksWhetherOpenWhenCopiedOrFreed(channel.get())); };

    push();
    QCoreApplication::processEvents();

    QVERIFY(finishesOnAThread(
        [&]
        {
            push();
            channel->close();
            push();
        }));
}

void TestDataFeed::anEmptyCallIsDropped()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    channel->push([&ran] { ran.push_back(1); });
    channel->push({});
    channel->push([&ran] { ran.push_back(2); });
    QCoreApplication::processEvents();
    QCOMPARE(ran, (std::vector<int> { 1, 2 }));
}

void TestDataFeed::aNestedLoopKeepsTheOrder()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    auto record = [&ran](int i) { return [&ran, i] { ran.push_back(i); }; };
    channel->push(
        [&]
        {
            channel->push(record(10));
            QCoreApplication::processEvents();
        });
    for (int i = 1; i <= 9; ++i)
        channel->push(record(i));
    QTRY_COMPARE(ran.size(), size_t(10));

    std::vector<int> expected(10);
    std::iota(expected.begin(), expected.end(), 1);
    QCOMPARE(ran, expected);
}

void TestDataFeed::callsPushedAfterANestedLoopWaitForTheNextTurn()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    auto record = [&ran](int i) { return [&ran, i] { ran.push_back(i); }; };
    channel->push(
        [&]
        {
            channel->push(record(10));
            processEventsUntil([&ran] { return ran.size() >= 10; }); // runs 1..10
            for (int i = 11; i <= 19; ++i)
                channel->push(record(i));
        });
    for (int i = 1; i <= 9; ++i)
        channel->push(record(i));

    std::vector<int> expected(10);
    std::iota(expected.begin(), expected.end(), 1);
    QCoreApplication::processEvents();
    QCOMPARE(ran, expected);

    expected.resize(19);
    std::iota(expected.begin(), expected.end(), 1);
    QTRY_COMPARE(ran.size(), size_t(19));
    QCOMPARE(ran, expected);
}

void TestDataFeed::aNestedLoopRunsTheCallsAlreadyQueued()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    std::vector<int> ranInTheNestedLoop;
    channel->push(
        [&]
        {
            QTRY_COMPARE(ran.size(), size_t(4)); // an event loop, as a dialog's, with nobody pushing
            ranInTheNestedLoop = ran;
        });
    for (int i = 1; i <= 4; ++i)
        channel->push([&ran, i] { ran.push_back(i); });
    QCoreApplication::processEvents();
    QCOMPARE(ranInTheNestedLoop, (std::vector<int> { 1, 2, 3, 4 }));
}

void TestDataFeed::aBusyWorkerDoesNotStarveTheEventLoop()
{
    auto channel = std::make_shared<FeedChannel>();
    int runs = 0;
    bool timerFired = false;
    bool firedBeforeTheTenthRun = false;
    std::function<void()> again = [&]
    {
        if (++runs == 10)
            firedBeforeTheTenthRun = timerFired;
        if (runs < 100000)
            channel->push(again);
    };
    channel->push(again);
    QTimer::singleShot(0, this, [&timerFired] { timerFired = true; });
    QTRY_VERIFY(runs >= 10);
    channel->close();
    QVERIFY(firedBeforeTheTenthRun);
}

void TestDataFeed::aLongQueueLetsTimersRun_data()
{
    QTest::addColumn<bool>("byExec");
    QTest::newRow("exec") << true;
    QTest::newRow("processEvents") << false;
}

// 200 ms of queued calls. How often the timer fires meanwhile grows with the time the calls take, so a
// slow machine does not fail this.
void TestDataFeed::aLongQueueLetsTimersRun()
{
    QFETCH(bool, byExec);
    constexpr int count = 200;
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> order;
    int ticks = 0;
    int ticksDuringTheCalls = 0;
    QEventLoop loop;
    QTimer timer;
    connect(&timer, &QTimer::timeout, this,
            [&]
            {
                if (!order.empty())
                    ++ticks;
            });
    timer.start(1);
    for (int i = 0; i < count; ++i)
        channel->push(
            [&, i]
            {
                QThread::msleep(1);
                order.push_back(i);
                if (i == count - 1)
                {
                    ticksDuringTheCalls = ticks;
                    loop.quit();
                }
            });
    if (byExec)
        loop.exec();
    else
        while (order.size() < count)
            QCoreApplication::processEvents();

    std::vector<int> expected(count);
    std::iota(expected.begin(), expected.end(), 0);
    QCOMPARE(order, expected);
    QVERIFY2(ticksDuringTheCalls >= 5, qPrintable(QString::number(ticksDuringTheCalls)));
}

void TestDataFeed::aSlowCallEndsTheTurn()
{
    auto channel = std::make_shared<FeedChannel>();
    int ran = 0;
    for (int i = 0; i < 3; ++i)
        channel->push(
            [&ran]
            {
                QThread::msleep(50); // far over what one turn may take
                ++ran;
            });
    for (int turn = 1; turn <= 3; ++turn)
    {
        QCoreApplication::processEvents();
        QCOMPARE(ran, turn);
    }
}

void TestDataFeed::closingWhileAWorkerPushes()
{
    for (int round = 0; round < 200; ++round)
    {
        auto channel = std::make_shared<FeedChannel>();
        int ran = 0;
        QSemaphore pushed;
        auto worker = started(
            [&]
            {
                channel->push([&ran] { ++ran; });
                pushed.release();
                while (channel->isOpen())
                    channel->push([&ran] { ++ran; });
            });
        const bool workerIsPushing = pushed.tryAcquire(1, 5000);
        channel->close(); // while the worker is in its push loop
        QVERIFY(worker->wait(5000));
        QVERIFY(workerIsPushing);
        QCoreApplication::processEvents();
        QCOMPARE(ran, 0);
    }
}

void TestDataFeed::aHeldCallRunsAgainFirst_data()
{
    QTest::addColumn<bool>("opensALoop");
    QTest::newRow("returns at once") << false;
    QTest::newRow("opens an event loop") << true;
}

void TestDataFeed::aHeldCallRunsAgainFirst()
{
    QFETCH(bool, opensALoop);
    auto channel = std::make_shared<FeedChannel>();
    std::vector<std::string> ran;
    const auto record = [&ran](const char* name) { return [&ran, name] { ran.emplace_back(name); }; };
    channel->push(
        [&, lock = AsksWhetherOpenWhenCopiedOrFreed(channel.get())]
        {
            ran.emplace_back("held");
            if (ran.size() > 1)
                return;
            channel->hold();
            if (opensALoop)
                processSomeEvents();
        });
    channel->push(record("second"));
    channel->push(record("third"));
    processSomeEvents();
    QVERIFY(onAWorker([&] { channel->push(record("pushed while held")); }));
    processSomeEvents();
    QCOMPARE(ran, (std::vector<std::string> { "held" }));

    channel->release();
    QCOMPARE(ran.size(), size_t(1)); // it posts a drain, and runs nothing itself
    processEventsUntil([&ran] { return ran.size() >= 5; });
    processSomeEvents();
    QCOMPARE(ran, (std::vector<std::string> { "held", "held", "second", "third", "pushed while held" }));
}

// The wait may end while the call that asked for it is still on the stack.
void TestDataFeed::aCallReleasedBeforeItReturnsStaysFirst()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    channel->push(
        [&]
        {
            ran.push_back(1);
            if (ran.size() > 1)
                return;
            channel->hold();
            channel->release();
            processSomeEvents(); // the calls behind it may not overtake it here
        });
    for (int i = 2; i <= 4; ++i)
        channel->push([&ran, i] { ran.push_back(i); });
    processEventsUntil([&ran] { return ran.size() >= 5; });
    processSomeEvents();
    QCOMPARE(ran, (std::vector<int> { 1, 1, 2, 3, 4 }));
}

void TestDataFeed::aCallThatGoesBackDoesNotEndTheDrainEarly()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    channel->push(
        [&]
        {
            ran.push_back(1);
            if (ran.size() > 1)
                return;
            channel->hold();
            channel->release();
        });
    channel->push([&ran] { ran.push_back(2); });
    QCoreApplication::processEvents(); // one drain
    QCOMPARE(ran, (std::vector<int> { 1, 1, 2 }));
}

// Call 1 is on the stack while call 2 is held, released and run again in the loop that call 1 opened.
// Only call 2 goes back. The drain that runs call 1 still ends at the last call queued when it started.
void TestDataFeed::aCallHeldInANestedLoopGoesBackAlone()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    std::vector<int> ranWhileHeld;
    channel->push(
        [&]
        {
            ran.push_back(1);
            processSomeEvents();
            ranWhileHeld = ran;
            channel->release();
            processEventsUntil([&ran] { return ran.size() >= 4; });
            channel->push([&ran] { ran.push_back(4); });
        });
    channel->push(
        [&, again = false]() mutable
        {
            ran.push_back(2);
            if (!std::exchange(again, true))
                channel->hold();
        });
    channel->push([&ran] { ran.push_back(3); });
    QCoreApplication::processEvents();
    QCOMPARE(ranWhileHeld, (std::vector<int> { 1, 2 }));
    QCOMPARE(ran, (std::vector<int> { 1, 2, 2, 3 }));
    processEventsUntil([&ran] { return ran.size() >= 5; });
    processSomeEvents();
    QCOMPARE(ran, (std::vector<int> { 1, 2, 2, 3, 4 }));
}

void TestDataFeed::aCallThatHoldsAndThrowsGoesBackToo_data()
{
    QTest::addColumn<bool>("releasedFirst");
    QTest::newRow("released later") << false;
    QTest::newRow("released before it throws") << true;
}

// It held the channel because it had changed nothing yet, so it is not lost.
void TestDataFeed::aCallThatHoldsAndThrowsGoesBackToo()
{
#ifdef Q_OS_MACOS
    QSKIP("no exception passes through Qt's event delivery on macOS: the program ends there");
#endif
    QFETCH(bool, releasedFirst);
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    channel->push(
        [&]
        {
            ran.push_back(1);
            if (ran.size() > 1)
                return;
            channel->hold();
            if (releasedFirst)
                channel->release();
            throw std::runtime_error("no memory");
        });
    channel->push([&ran] { ran.push_back(2); });
    // Not through the event loop, which need not let an exception pass.
    QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                             QCoreApplication::sendPostedEvents(qApp, QEvent::MetaCall));
    QCOMPARE(ran, (std::vector<int> { 1 }));
    channel->release();
    processEventsUntil([&ran] { return ran.size() >= 3; });
    processSomeEvents();
    QCOMPARE(ran, (std::vector<int> { 1, 1, 2 }));
}

void TestDataFeed::closingWhileACallIsHeld_data()
{
    QTest::addColumn<bool>("byTheCall");
    QTest::newRow("later") << false;
    QTest::newRow("by the held call, before it returns") << true;
}

void TestDataFeed::closingWhileACallIsHeld()
{
    QFETCH(bool, byTheCall);
    auto channel = std::make_shared<FeedChannel>();
    std::atomic<int> freed = 0;
    int ran = 0;
    channel->push(
        [&, payload = asksWhetherOpenWhenFreed(channel.get(), freed)]
        {
            ++ran;
            channel->hold();
            if (byTheCall)
                channel->close();
        });
    channel->push([&ran, payload = asksWhetherOpenWhenFreed(channel.get(), freed)] { ++ran; });
    processSomeEvents();
    QCOMPARE(freed.load(), byTheCall ? 2 : 0);

    QVERIFY(finishesOnAThread([&] { channel->close(); }));
    QCOMPARE(freed.load(), 2);
    channel->release();
    processSomeEvents();
    QCOMPARE(ran, 1);
    QCOMPARE(freed.load(), 2);
}

void TestDataFeed::aReleaseWithoutAHoldDoesNothing()
{
    auto channel = std::make_shared<FeedChannel>();
    std::vector<int> ran;
    channel->release();
    for (int i = 1; i <= 3; ++i)
        channel->push(
            [&, i]
            {
                ran.push_back(i);
                channel->release();
            });
    channel->release();
    QVERIFY(ran.empty());
    processSomeEvents();
    QCOMPARE(ran, (std::vector<int> { 1, 2, 3 }));
}

void TestDataFeed::aWorkerSetsAndAppends()
{
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph().get();
    std::vector<QThread*> commits;
    connect(graph, &QCPGraph::dataCommitted, this,
            [&commits] { commits.push_back(QThread::currentThread()); }, Qt::DirectConnection);
    const QCPGraphFeed feed = graph->feed();
    QVERIFY(onAWorker(
        [feed]
        {
            feed.setData({ 0, 1 }, { 2, 3 });
            feed.addData(2, 4);
            feed.removeDataBefore(1);
        }));
    QCOMPARE(graph->dataCount(), qsizetype(0));
    QTRY_COMPARE(commits.size(), size_t(3));

    QCOMPARE(graph->dataCount(), qsizetype(2));
    QCOMPARE(graph->dataMainKey(0), 1.0);
    QCOMPARE(graph->dataMainKey(1), 2.0);
    QCOMPARE(commits, std::vector<QThread*>(3, QThread::currentThread()));
}

void TestDataFeed::aStreamOfABigGraphStartsNoJob()
{
    constexpr int rows = 120'000;
    constexpr int batches = 50;
    QCustomPlot plot;
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    QCPGraph* graph = plot.addGraph().get();
    graph->setData(keys, keys);
    QTRY_VERIFY_WITH_TIMEOUT(!graph->busy(), 5000);
    const auto generation = graph->pipeline().currentGeneration();
    QSignalSpy committed(graph, &QCPGraph::dataCommitted);
    QVERIFY(onAWorker(
        [feed = graph->feed()]
        {
            for (int key = rows; key < rows + batches; ++key)
            {
                feed.addData(key, key);
                feed.removeDataBefore(key - rows + 1);
            }
        }));
    QTRY_COMPARE(committed.count(), 2 * batches);
    QCOMPARE(graph->dataCount(), qsizetype(rows));
    QCOMPARE(graph->pipeline().currentGeneration(), generation);
}

void TestDataFeed::everyGraphFeedMethodReachesTheGraph_data()
{
    QTest::addColumn<int>("index");
    int index = 0;
    for (const NamedFeedCall& named : graphFeedCalls())
        QTest::newRow(named.name) << index++;
}

void TestDataFeed::everyGraphFeedMethodReachesTheGraph()
{
    QFETCH(int, index);
    const NamedFeedCall& named = graphFeedCalls().at(index);
    QCustomPlot plot;
    QCPGraph* graph = graphWithRows(plot, { 0, 1, 2 });
    QVERIFY(onAWorker([feed = graph->feed(), &named] { named.call(feed); }));
    QCOMPARE(graph->dataCount(), qsizetype(3));
    QCoreApplication::processEvents();
    QCOMPARE(graph->dataCount(), qsizetype(named.rows));
}

void TestDataFeed::setDataCopiesARangeOnTheCallingThread()
{
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph().get();
    QVERIFY(onAWorker(
        [feed = graph->feed()]
        {
            Points keys { 0, 1 };
            Points values { 2, 3 };
            feed.setData(std::span<double>(keys), std::vector<std::span<double>> { values });
            std::fill(keys.begin(), keys.end(), -1.0);
            std::fill(values.begin(), values.end(), -1.0);
        }));
    QCoreApplication::processEvents();
    QCOMPARE(graph->dataCount(), qsizetype(2));
    QCOMPARE(graph->dataMainKey(1), 1.0);
    QCOMPARE(graph->dataMainValue(1), 3.0);
}

void TestDataFeed::aQueuedQVectorIsNotTheWorkersBuffer_data()
{
    QTest::addColumn<int>("index");
    QTest::addColumn<bool>("rawData");
    int index = 0;
    for (const NamedQVectorCall& named : qVectorCalls())
    {
        QTest::addRow("%s, pointer taken before", named.name) << index << false;
        QTest::addRow("%s, borrowed buffer", named.name) << index << true;
        ++index;
    }
}

void TestDataFeed::aQueuedQVectorIsNotTheWorkersBuffer()
{
    QFETCH(int, index);
    QFETCH(bool, rawData);
    const NamedQVectorCall& named = qVectorCalls().at(index);
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph().get();
    QVERIFY(onAWorker(
        [feed = graph->feed(), &named, rawData]
        {
            sendThenReuseTheBuffer(rawData,
                                   [&](const QVector<double>& keys, const QVector<double>& values)
                                   { named.call(feed, keys, values); });
        }));
    QCoreApplication::processEvents();
    QCOMPARE(graph->dataCount(), qsizetype(2));
    QCOMPARE(graph->dataMainKey(1), 1.0);
    for (int column = 0; column < graph->dataSource().columnCount(); ++column)
        QCOMPARE(graph->dataSource().valueAt(column, 1), 3.0);
}

void TestDataFeed::setDataMovesAnRvalueContainer()
{
    using Samples = std::vector<float, CountingAllocator<float>>;
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph().get();
    Samples keys { 0, 1 };
    std::vector<Samples> columns(1, Samples { 2, 3 });
    const int before = sampleAllocations;
    graph->feed().setData(std::move(keys), std::move(columns));
    QCoreApplication::processEvents();
    QCOMPARE(sampleAllocations.load(), before);
    QCOMPARE(graph->dataCount(), qsizetype(2));
    QCOMPARE(graph->dataMainValue(1), 3.0);
}

void TestDataFeed::aViewKeepsItsBufferThroughTheQueue()
{
    struct Buffer
    {
        Points keys { 0, 1 };
        Points values { 2, 3 };
    };
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph().get();
    std::weak_ptr<Buffer> buffer;
    QVERIFY(onAWorker(
        [feed = graph->feed(), &buffer]
        {
            const auto owner = std::make_shared<Buffer>();
            buffer = owner;
            feed.viewData(std::span<const double>(owner->keys),
                          std::vector<std::span<const double>> { owner->values }, owner);
        }));
    QVERIFY(!buffer.expired());
    QCoreApplication::processEvents();
    QCOMPARE(graph->dataCount(), qsizetype(2));
    QVERIFY(!buffer.expired());

    plot.removePlottable(QCPHandle<QCPPlottable>(graph));
    runDeferredDeletes();
    QVERIFY(buffer.expired());
}

void TestDataFeed::removalDeletionAndPlotDeletionDisconnect_data()
{
    QTest::addColumn<int>("way");
    int index = 0;
    for (const Leaving& way : waysToLeave())
        QTest::newRow(way.name) << index++;
}

void TestDataFeed::removalDeletionAndPlotDeletionDisconnect()
{
    QFETCH(int, way);
    const test_misuse::Scoped misuses;
    auto plot = std::make_unique<QCustomPlot>();
    QCPGraph* graph = plot->addGraph().get();
    const QCPGraphFeed feed = graph->feed();
    QVERIFY(feed.connected());
    feed.addData(0, 0); // still queued when the graph goes

    waysToLeave().at(way).leave(plot, graph);

    QVERIFY(!feed.connected());
    QVERIFY(onAWorker([feed] { feed.addData(1, 1); }));
    QCoreApplication::processEvents();
    runDeferredDeletes();
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestDataFeed::aRemovedGraphGivesAClosedFeed_data()
{
    QTest::addColumn<bool>("fedBefore");
    QTest::newRow("first feed") << false;
    QTest::newRow("fed before") << true;
}

void TestDataFeed::aRemovedGraphGivesAClosedFeed()
{
    QFETCH(bool, fedBefore);
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph().get();
    if (fedBefore)
        QVERIFY(graph->feed().connected());
    // A slot of the removal finds the graph already gone from the plot.
    bool connectedDuringTheRemoval = true;
    connect(&plot, &QCustomPlot::plottableRemoved, this,
            [&] { connectedDuringTheRemoval = graph->feed().connected(); });
    plot.removePlottable(QCPHandle<QCPPlottable>(graph));
    QVERIFY(!connectedDuringTheRemoval);

    const QCPGraphFeed feed = graph->feed();
    QVERIFY(!feed.connected());
    feed.addData(0, 0);
    QCoreApplication::processEvents();
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestDataFeed::aTakenGraphKeepsItsFeed()
{
    QCustomPlot plot;
    QCPHandle<QCPGraph> graph(graphWithRows(plot, { 0, 1 }));
    const QCPGraphFeed feed = graph->feed();
    const std::unique_ptr<QCPGraph> taken = plot.take(graph);
    QVERIFY(feed.connected());
    QVERIFY(onAWorker([feed] { feed.addData(2, 2); }));
    QCoreApplication::processEvents();
    QCOMPARE(taken->dataCount(), qsizetype(3));
}

void TestDataFeed::aSlotRemovingTheGraphStopsTheDrain_data()
{
    QTest::addColumn<int>("way");
    QTest::addColumn<bool>("bySetData");
    int index = 0;
    for (const Leaving& way : waysToLeave())
    {
        QTest::addRow("addData, %s", way.name) << index << false;
        QTest::addRow("setData, %s", way.name) << index << true;
        ++index;
    }
}

void TestDataFeed::aSlotRemovingTheGraphStopsTheDrain()
{
    QFETCH(int, way);
    QFETCH(bool, bySetData);
    auto plot = std::make_unique<QCustomPlot>();
    QCPGraph* graph = graphWithRows(*plot, { 0, 1 });
    int commits = 0;
    connect(graph, &QCPGraph::dataCommitted, this,
            [&]
            {
                ++commits;
                waysToLeave().at(way).leave(plot, graph);
            });
    const QCPGraphFeed feed = graph->feed();
    for (int i = 2; i < 7; ++i)
    {
        if (bySetData)
            feed.setData({ 0, 1 }, { 2, 3 });
        else
            feed.addData(i, 0);
    }
    QCoreApplication::processEvents();
    runDeferredDeletes();
    QCOMPARE(commits, 1);
    QVERIFY(!feed.connected());
}

void TestDataFeed::aGraphLeavingInANestedLoopStopsTheDrain_data()
{
    removalDeletionAndPlotDeletionDisconnect_data();
}

// The first call's slot opens an event loop, as a dialog would. The second call runs in that loop
// and its slot makes the graph leave, while the first call is still on the stack.
void TestDataFeed::aGraphLeavingInANestedLoopStopsTheDrain()
{
    QFETCH(int, way);
    auto plot = std::make_unique<QCustomPlot>();
    QCPGraph* graph = graphWithRows(*plot, { 0, 1 });
    int commits = 0;
    bool leftInTheNestedLoop = false;
    const QCPGraphFeed feed = graph->feed();
    connect(graph, &QCPGraph::dataCommitted, this,
            [&]
            {
                if (++commits == 1)
                {
                    QCoreApplication::processEvents();
                    leftInTheNestedLoop = !feed.connected();
                }
                else
                    waysToLeave().at(way).leave(plot, graph);
            });
    for (int i = 2; i < 7; ++i)
        feed.addData(i, 0);
    QCoreApplication::processEvents();
    runDeferredDeletes();
    QCOMPARE(commits, 2);
    QVERIFY(leftInTheNestedLoop);
    QVERIFY(!feed.connected());
}

void TestDataFeed::refusedDataIsReportedOnThePlotThread()
{
    const test_misuse::Scoped misuses;
    qcp::setMisuseHandler(recordWithThread);
    misuseThread = nullptr;
    QCustomPlot plot;
    QCPGraph* graph = graphWithRows(plot, { 0, 1, 2 });
    QVERIFY(onAWorker([feed = graph->feed()]
                      { feed.setData(Points { 0, 1 }, Points { 1, 2, 3 }); }));
    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCoreApplication::processEvents();

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(misuseThread, QThread::currentThread());
    QVERIFY2(test_misuse::calls[0].where.find("QCPGraphFeed::setData") != std::string::npos,
             test_misuse::calls[0].where.c_str());
    QCOMPARE(graph->dataCount(), qsizetype(3));
}

void TestDataFeed::aCallRunInANestedLoopIsNamedItself()
{
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPGraph* graph = graphWithRows(plot, { 0, 1 });
    connect(graph, &QCPGraph::dataCommitted, this,
            [graph]
            {
                QCoreApplication::processEvents(); // refuses the queued setData
                graph->addData(qQNaN(), 0); // refused within the outer call
            });
    const QCPGraphFeed feed = graph->feed();
    feed.addData(2, 0);
    feed.setData(Points { 0, 1 }, Points { 1, 2, 3 });
    QCoreApplication::processEvents();

    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QVERIFY2(test_misuse::calls[0].where.find("QCPGraphFeed::setData") != std::string::npos,
             test_misuse::calls[0].where.c_str());
    QVERIFY2(test_misuse::calls[1].where.find("QCPGraphFeed::addData") != std::string::npos,
             test_misuse::calls[1].where.c_str());
}

void TestDataFeed::aDefaultFeedReportsMisuse()
{
    const test_misuse::Scoped misuses;
    const QCPGraphFeed feed;
    QVERIFY(!feed.connected());
    feed.addData(0, 0);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what, std::string("the feed names no plottable"));
    QVERIFY(test_misuse::calls[0].where.find("QCPGraphFeed::addData") != std::string::npos);
}

// A burst that fits in one turn of the queue repaints once, a longer one at most once per turn.
void TestDataFeed::aBurstRepaintsOnce()
{
    QCustomPlot plot;
    plot.resize(300, 200);
    QCPGraph* graph = plot.addGraph().get();
    plot.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plot));
    QTRY_VERIFY(!plot.isRepaintQueued()); // the repaints of the show itself are over
    int replots = 0;
    connect(&plot, &QCustomPlot::afterReplot, this, [&replots] { ++replots; });

    QVERIFY(onAWorker(
        [feed = graph->feed()]
        {
            for (int i = 0; i < 1000; ++i)
                feed.addData(i, i);
        }));
    QElapsedTimer burst;
    burst.start();
    QTRY_COMPARE(graph->dataCount(), qsizetype(1000));
    const int turns = 1 + static_cast<int>(burst.elapsed() / 10);
    const int mostReplots = std::min(turns + 1, 100); // a repaint per call would make 1000
    QTRY_VERIFY(replots >= 1);
    QTest::qWait(50);
    QVERIFY2(replots <= mostReplots, qPrintable(QString::number(replots)));
}

void TestDataFeed::aDirectAppendRepaintsInTheNextTurn()
{
    QCustomPlot plot;
    QCPGraph* graph = graphWithRows(plot, { 0, 1 });
    graph->feed().addData(2, 0);
    QCoreApplication::processEvents();
    QCOMPARE(graph->dataCount(), qsizetype(3));

    int replots = 0;
    connect(&plot, &QCustomPlot::afterReplot, this, [&replots] { ++replots; });
    graph->addData(3, 0);
    QCOMPARE(replots, 0);
    QTRY_COMPARE(replots, 1);
}

// A slot's own edit of the graph being fed counts as part of the feed call: it repaints through the
// queue too. The first repaint is over when the slot edits, so the last one is the edit's own.
void TestDataFeed::aSlotsOwnEditDuringAFeedCallReachesTheScreen()
{
    QCustomPlot plot;
    QCPGraph* graph = graphWithRows(plot, { 0, 1 });
    int replots = 0;
    qsizetype rowsShown = 0;
    connect(&plot, &QCustomPlot::afterReplot, this,
            [&]
            {
                ++replots;
                rowsShown = graph->dataCount();
            });
    int replotsBeforeTheEdit = -1;
    int replotsRightAfterTheEdit = -1;
    connect(
        graph, &QCPGraph::dataCommitted, this,
        [&]
        {
            QTRY_COMPARE(rowsShown, qsizetype(3)); // the repaint of the feed call is over
            replotsBeforeTheEdit = replots;
            graph->addData(3, 0);
            replotsRightAfterTheEdit = replots;
        },
        Qt::SingleShotConnection);
    graph->feed().addData(2, 0);
    QTRY_COMPARE(rowsShown, qsizetype(4));
    QVERIFY(replotsBeforeTheEdit >= 1);
    QCOMPARE(replotsRightAfterTheEdit, replotsBeforeTheEdit);
    QCOMPARE(replots, replotsBeforeTheEdit + 1);
}

void TestDataFeed::aWaterfallTakesAFeed()
{
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPWaterfallGraph* graph = plot.add<QCPWaterfallGraph>().get();
    const QCPGraphFeed feed = graph->feed();
    QVERIFY(onAWorker([feed] { feed.setData({ 0, 1 }, { 2, 3 }); }));
    QCoreApplication::processEvents();
    QCOMPARE(graph->dataCount(), qsizetype(2));
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    graph->addData(2, 4);
    feed.addData(2, 4);
    QCoreApplication::processEvents();
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(test_misuse::calls[1].what, test_misuse::calls[0].what);
    QCOMPARE(graph->dataCount(), qsizetype(2));
}

void TestDataFeed::aGraphRemovedWhileItIsFed()
{
    QCustomPlot plot;
    for (int round = 0; round < 100; ++round)
    {
        QCPGraph* graph = plot.addGraph().get();
        QSemaphore pushed;
        auto worker = started(
            [feed = graph->feed(), &pushed]
            {
                feed.addData(0, 0);
                pushed.release();
                for (int i = 1; feed.connected(); ++i)
                    feed.addData(i, i);
            });
        const bool workerIsFeeding = pushed.tryAcquire(1, 5000);
        if (round % 2 == 0)
            QCoreApplication::processEvents();
        plot.removePlottable(QCPHandle<QCPPlottable>(graph));
        runDeferredDeletes(); // the graph is freed while the worker may still feed it
        QVERIFY(worker->wait(5000));
        QVERIFY(workerIsFeeding);
        QCoreApplication::processEvents();
    }
    QCOMPARE(plot.plottableCount(), 0);
}

void TestDataFeed::aFastStreamMovesNoRowsInACall()
{
    constexpr int rows = 1'500'000;
    constexpr int batches = 50;
    constexpr int batchRows = 1000;
    QCustomPlot plot;
    QCPGraph* graph = fullGraph(plot, rows);
    QVERIFY(graph);
    const RowsSeenByEachDrain seen(graph);
    QVERIFY(onAWorker(
        [feed = graph->feed()]
        {
            for (int batch = 0; batch < batches; ++batch)
            {
                QVector<double> block(batchRows);
                std::iota(block.begin(), block.end(), double(rows + batch * batchRows));
                feed.addData(block, block);
            }
        }));
    constexpr qsizetype allRows = rows + batches * batchRows;
    QTRY_VERIFY_WITH_TIMEOUT(graph->dataCount() >= allRows, kWaitLimitMs);
    QCOMPARE(seen.moves, 0);
    QCOMPARE(graph->dataCount(), allRows);
    const QCPDataSource& all = editedRows(graph);
    qsizetype wrongRows = 0;
    for (qsizetype i = 0; i < all.size(); ++i)
        if (all.keyAt(i) != double(i) || all.valueAt(0, i) != double(i))
            ++wrongRows;
    QCOMPARE(wrongRows, qsizetype(0));
}

void TestDataFeed::everyAppendWaitsForRoomWithItsRows_data()
{
    QTest::addColumn<int>("index");
    int index = 0;
    for (const NamedAppend& named : appends())
        QTest::newRow(named.name) << index++;
}

void TestDataFeed::everyAppendWaitsForRoomWithItsRows()
{
    QFETCH(int, index);
    const NamedAppend& named = appends().at(index);
    QCustomPlot plot;
    QCPGraph* graph = fullGraph(plot, kFullRows, named.columns);
    QVERIFY(graph);
    ClosedPool pool;
    named.call(graph->feed());
    processSomeEvents();
    QCOMPARE(graph->dataCount(), qsizetype(kFullRows));

    pool.open();
    QTRY_COMPARE_WITH_TIMEOUT(graph->dataCount(), qsizetype(kFullRows + named.rows), kWaitLimitMs);
    for (int row = kFullRows; row < kFullRows + named.rows; ++row)
    {
        QCOMPARE(graph->dataMainKey(row), double(row));
        for (int column = 0; column < named.columns; ++column)
            QCOMPARE(graph->componentValueAt(column, row), double(row));
    }
}

void TestDataFeed::anEditThatMakesRoomEndsTheWait_data()
{
    QTest::addColumn<EditOfAGraph>("edit");
    QTest::addColumn<int>("rowsAfterTheEdit");
    QTest::addColumn<Points>("lastValues"); // once the held calls have run
    QTest::addColumn<int>("refused");
    QTest::newRow("a direct append")
        << EditOfAGraph([](QCPGraph* graph) { graph->addData(kFullRows, -3); }) << kFullRows + 1
        << Points { -3, -1, -2 } << 0;
    QTest::newRow("new data")
        << EditOfAGraph([](QCPGraph* graph) { graph->setData({ 0, 1 }, { 5, 6 }); }) << 2
        << Points { 5, 6, -1, -2 } << 0;
    QTest::newRow("a tail cut")
        << EditOfAGraph([](QCPGraph* graph) { graph->removeDataAfter(kFullRows - 11); })
        << kFullRows - 10 << Points { kFullRows - 11, -1, -2 } << 0;
    QTest::newRow("a small window")
        << EditOfAGraph([](QCPGraph* graph) { graph->removeDataBefore(kFullRows - 1); }) << 1
        << Points { kFullRows - 1, -1, -2 } << 0;
    QTest::newRow("a source that takes no rows")
        << EditOfAGraph(
               [](QCPGraph* graph)
               {
                   graph->setDataSource(std::make_shared<QCPSoADataSource<Points, Points>>(
                       Points { 0, 1 }, std::vector<Points> { { 5, 6 } }));
               })
        << 2 << Points { 5, 6 } << 2;
}

// Two calls wait. The rows of a direct append show at once, before theirs.
void TestDataFeed::anEditThatMakesRoomEndsTheWait()
{
    QFETCH(EditOfAGraph, edit);
    QFETCH(int, rowsAfterTheEdit);
    QFETCH(Points, lastValues);
    QFETCH(int, refused);
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPGraph* graph = fullGraph(plot);
    QVERIFY(graph);
    const ClosedPool pool; // closed to the end: no copy ends the wait
    const QCPGraphFeed feed = graph->feed();
    feed.addData(kFullRows, -1);
    feed.addData(kFullRows, -2);
    processSomeEvents();
    QCOMPARE(graph->dataCount(), qsizetype(kFullRows));

    edit(graph);
    QCOMPARE(graph->dataCount(), qsizetype(rowsAfterTheEdit));
    processSomeEvents();
    QCOMPARE(graph->dataCount(), qsizetype(rowsAfterTheEdit + 2 - refused));
    const auto shown = static_cast<int>(lastValues.size());
    for (int i = 0; i < shown; ++i)
        QCOMPARE(graph->dataMainValue(static_cast<int>(graph->dataCount()) - shown + i), lastValues[i]);
    QCOMPARE(test_misuse::calls.size(), size_t(refused));
}

void TestDataFeed::aWaitGoesOnUntilThereIsRoom_data()
{
    QTest::addColumn<EditOfAGraph>("edit");
    QTest::addColumn<int>("rowsAfterTheEdit");
    QTest::newRow("nothing") << EditOfAGraph([](QCPGraph*) {}) << kFullRows;
    QTest::newRow("a removal at the front")
        << EditOfAGraph([](QCPGraph* graph) { graph->removeDataBefore(10); }) << kFullRows - 10;
    QTest::newRow("new data without room")
        << EditOfAGraph([](QCPGraph* graph)
                        { graph->setData(rampRows(kFullRows - 20), rampRows(kFullRows - 20)); })
        << kFullRows - 20;
}

// With new data, the copy on its way is of the old rows. Its end must not strand the queue.
void TestDataFeed::aWaitGoesOnUntilThereIsRoom()
{
    QFETCH(EditOfAGraph, edit);
    QFETCH(int, rowsAfterTheEdit);
    QCustomPlot plot;
    QCPGraph* graph = fullGraph(plot);
    QVERIFY(graph);
    ClosedPool pool;
    const QCPGraphFeed feed = graph->feed();
    feed.addData(kFullRows, -1);
    feed.addData(kFullRows, -2);
    processSomeEvents();
    edit(graph);
    processSomeEvents();
    QCOMPARE(graph->dataCount(), qsizetype(rowsAfterTheEdit));

    const RowsSeenByEachDrain seen(graph);
    pool.open();
    QTRY_COMPARE_WITH_TIMEOUT(graph->dataCount(), qsizetype(rowsAfterTheEdit + 2), kWaitLimitMs);
    QCOMPARE(seen.moves, 0);
    QCOMPARE(graph->dataMainValue(rowsAfterTheEdit), -1.0);
    QCOMPARE(graph->dataMainValue(rowsAfterTheEdit + 1), -2.0);
}

void TestDataFeed::aStagedGraphWaitsForRoomThroughTheSwap()
{
    QCustomPlot plot;
    plot.setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    QCPGraph* graph = graphWithRows(plot, { 0, 1 });
    plot.replot(QCustomPlot::rpImmediateRefresh);
    graph->setDeferredDataSwap(true);
    graph->setData(rampRows(kFullRows), rampRows(kFullRows));
    QVERIFY(graph->hasPendingData());
    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), kWaitLimitMs);

    ClosedPool pool;
    graph->feed().addData(kFullRows, -1);
    processSomeEvents();
    QCOMPARE(editedRows(graph).size(), qsizetype(kFullRows));
    QCOMPARE(graph->dataCount(), qsizetype(2));
    QVERIFY(graph->commitPendingData());
    processSomeEvents();
    QCOMPARE(graph->dataCount(), qsizetype(kFullRows));

    pool.open();
    QTRY_COMPARE_WITH_TIMEOUT(graph->dataCount(), qsizetype(kFullRows + 1), kWaitLimitMs);
    QCOMPARE(graph->dataMainValue(kFullRows), -1.0);
}

void TestDataFeed::aBlockLargerThanTheGraphEndsItsWait()
{
    constexpr int blockRows = 2 * kFullRows;
    QCustomPlot plot;
    QCPGraph* graph = fullGraph(plot);
    QVERIFY(graph);
    const RowsSeenByEachDrain seen(graph);
    QVector<double> block(blockRows);
    std::iota(block.begin(), block.end(), double(kFullRows));
    graph->feed().addData(block, block);
    QTRY_COMPARE_WITH_TIMEOUT(graph->dataCount(), qsizetype(kFullRows + blockRows), kWaitLimitMs);
    QCOMPARE(seen.moves, 0);
    QCOMPARE(graph->dataMainKey(kFullRows + blockRows - 1), double(kFullRows + blockRows - 1));
}

void TestDataFeed::leavingWhileACallWaits_data()
{
    removalDeletionAndPlotDeletionDisconnect_data();
}

// The copy ends after the graph has left.
void TestDataFeed::leavingWhileACallWaits()
{
    QFETCH(int, way);
    const test_misuse::Scoped misuses;
    auto plot = std::make_unique<QCustomPlot>();
    QCPGraph* graph = fullGraph(*plot);
    QVERIFY(graph);
    const QCPGraphFeed feed = graph->feed();
    int freed = 0;
    int applied = 0;
    const auto payload = [&freed] { return std::shared_ptr<void>(nullptr, [&freed](void*) { ++freed; }); };
    ClosedPool pool;
    qcp::detail::postEdit(feed, 1, [&applied, held = payload()](QCPGraph&) { ++applied; },
                            std::source_location::current());
    qcp::detail::post<QCPGraph>(feed, [&applied, held = payload()](QCPGraph&) { ++applied; },
                                std::source_location::current());
    processSomeEvents();
    QCOMPARE(freed, 0);

    waysToLeave().at(way).leave(plot, graph);
    QCOMPARE(freed, 2);
    QVERIFY(!feed.connected());
    pool.open();
    QCPPipelineScheduler::sharedPool()->waitForDone();
    processSomeEvents();
    runDeferredDeletes();
    QCOMPARE(freed, 2);
    QCOMPARE(applied, 0);
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestDataFeed::aCallRefusedAfterAWaitIsReportedOnce()
{
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPGraph* graph = fullGraph(plot);
    QVERIFY(graph);
    const QVector<double> row { kFullRows };
    const QCPGraphFeed feed = graph->feed();
    feed.addData(row, std::vector<QVector<double>> { row, row });
    feed.addData(kFullRows, -1);
    QTRY_COMPARE_WITH_TIMEOUT(graph->dataCount(), qsizetype(kFullRows + 1), kWaitLimitMs);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(test_misuse::calls[0].where.find("QCPGraphFeed::addData") != std::string::npos,
             test_misuse::calls[0].where.c_str());
}

void TestDataFeed::theFirstEditOfABigGraphOfMovedFloatsWaitsForAWorker_data()
{
    QTest::addColumn<bool>("removes");
    QTest::newRow("append") << false;
    QTest::newRow("removal") << true;
}

void TestDataFeed::theFirstEditOfABigGraphOfMovedFloatsWaitsForAWorker()
{
    QFETCH(bool, removes);
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph().get();
    const QCPGraphFeed feed = graph->feed();
    const Points ramp = rampRows(kFullRows);
    const FloatPoints floats(ramp.begin(), ramp.end());
    feed.setData(FloatPoints(floats), std::vector<FloatPoints> { floats });
    QTRY_VERIFY_WITH_TIMEOUT(graph->dataCount() == kFullRows && !graph->busy(), kWaitLimitMs);
    QCOMPARE(graph->dataSource()->rawColumn(0).type, QCPRawColumn::Type::Float);

    ClosedPool pool;
    if (removes)
        feed.removeDataBefore(1);
    else
        feed.addData(kFullRows, kFullRows);
    processSomeEvents();
    QCOMPARE(graph->dataCount(), qsizetype(kFullRows));
    pool.open();
    QTRY_COMPARE_WITH_TIMEOUT(graph->dataCount(), qsizetype(kFullRows + (removes ? -1 : 1)), kWaitLimitMs);
    QCOMPARE(graph->dataSource()->rawColumn(0).type, QCPRawColumn::Type::Double);
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

// A slot of a feed call calls addData() itself: its rows are there when it returns, as always.
void TestDataFeed::aDirectAppendInAFeedCallDoesNotWait()
{
    QCustomPlot plot;
    QCPGraph* graph = graphWithRows(plot, { 0, 1 });
    const ClosedPool pool;
    qsizetype rowsAfterTheAppend = 0;
    connect(
        graph, &QCPGraph::dataCommitted, this,
        [&]
        {
            graph->addData(kFullRows, -1);
            rowsAfterTheAppend = graph->dataCount();
        },
        Qt::SingleShotConnection);
    graph->feed().setData(rampRows(kFullRows), rampRows(kFullRows));
    processSomeEvents();
    QCOMPARE(rowsAfterTheAppend, qsizetype(kFullRows + 1));
}

void TestDataFeed::aWorkerFeedsAHistogram()
{
    QCustomPlot plot;
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    int commits = 0;
    connect(histogram, &QCPHistogram2D::dataCommitted, this, [&commits] { ++commits; });
    QVERIFY(onAWorker(
        [feed = histogram->feed()]
        {
            Points samples(1000);
            std::iota(samples.begin(), samples.end(), 0.0);
            feed.setData(samples, samples);
        }));
    QVERIFY(!histogram->pipeline().isBusy()); // nothing before the event loop turns

    QTRY_COMPARE(commits, 1);
    QCOMPARE(countedSamples(*histogram), 1000.0);
    QTest::qWait(50);
    QCOMPARE(commits, 1);
}

void TestDataFeed::everyHistogramFeedMethodReachesIt_data()
{
    QTest::addColumn<int>("index");
    int index = 0;
    for (const NamedHistogramFeedCall& named : histogramFeedCalls())
        QTest::newRow(named.name) << index++;
}

void TestDataFeed::everyHistogramFeedMethodReachesIt()
{
    QFETCH(int, index);
    const NamedHistogramFeedCall& named = histogramFeedCalls().at(index);
    QCustomPlot plot;
    QCPHistogram2D* histogram = histogramWithSamples(plot, { 5, 6, 7 });
    QVERIFY(onAWorker([feed = histogram->feed(), &named] { named.call(feed); }));
    QCOMPARE(histogram->dataSource().size(), qsizetype(3));
    QCoreApplication::processEvents();

    QCOMPARE(histogram->dataSource().size(), qsizetype(2));
    QCOMPARE(histogram->dataSource().keyAt(1), 1.0);
    QCOMPARE(histogram->dataSource().valueAt(0, 1), 3.0);
}

void TestDataFeed::aHistogramFeedCopiesARangeOnTheCallingThread()
{
    QCustomPlot plot;
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    QVERIFY(onAWorker(
        [feed = histogram->feed()]
        {
            Points keys { 0, 1 };
            Points values { 2, 3 };
            feed.setData(std::span<double>(keys), std::span<double>(values));
            std::fill(keys.begin(), keys.end(), -1.0);
            std::fill(values.begin(), values.end(), -1.0);
        }));
    QCoreApplication::processEvents();
    QCOMPARE(histogram->dataSource().keyAt(1), 1.0);
    QCOMPARE(histogram->dataSource().valueAt(0, 1), 3.0);
}

void TestDataFeed::aQVectorQueuedForAHistogramIsNotTheWorkersBuffer_data()
{
    QTest::addColumn<bool>("rawData");
    QTest::newRow("pointer taken before") << false;
    QTest::newRow("borrowed buffer") << true;
}

void TestDataFeed::aQVectorQueuedForAHistogramIsNotTheWorkersBuffer()
{
    QFETCH(bool, rawData);
    QCustomPlot plot;
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    QVERIFY(onAWorker(
        [feed = histogram->feed(), rawData]
        {
            sendThenReuseTheBuffer(rawData,
                                   [&](const QVector<double>& keys, const QVector<double>& values)
                                   { feed.setData(keys, values); });
        }));
    QCoreApplication::processEvents();
    QCOMPARE(histogram->dataSource().keyAt(1), 1.0);
    QCOMPARE(histogram->dataSource().valueAt(0, 1), 3.0);
}

void TestDataFeed::aHistogramFeedMovesAnRvalueContainer()
{
    using Samples = std::vector<float, CountingAllocator<float>>;
    QCustomPlot plot;
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    Samples keys { 0, 1 };
    Samples values { 2, 3 };
    const int before = sampleAllocations;
    histogram->feed().setData(std::move(keys), std::move(values));
    QCoreApplication::processEvents();
    QCOMPARE(sampleAllocations.load(), before);
    QCOMPARE(histogram->dataSource().valueAt(0, 1), 3.0);
}

void TestDataFeed::aHistogramViewKeepsItsBufferThroughTheQueue_data()
{
    QTest::addColumn<bool>("bySpans");
    QTest::newRow("pointers") << false;
    QTest::newRow("spans") << true;
}

void TestDataFeed::aHistogramViewKeepsItsBufferThroughTheQueue()
{
    QFETCH(bool, bySpans);
    struct Buffer
    {
        Points keys { 0, 1 };
        Points values { 2, 3 };
    };
    QCustomPlot plot;
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    std::weak_ptr<Buffer> buffer;
    QVERIFY(onAWorker(
        [feed = histogram->feed(), &buffer, bySpans]
        {
            const auto owner = std::make_shared<Buffer>();
            buffer = owner;
            if (bySpans)
                feed.viewData(std::span<const double>(owner->keys),
                              std::span<const double>(owner->values), owner);
            else
                feed.viewData(owner->keys.data(), owner->values.data(), 2, owner);
        }));
    QVERIFY(!buffer.expired());
    QCoreApplication::processEvents();
    QCOMPARE(histogram->dataSource().size(), qsizetype(2));
    QVERIFY(!buffer.expired());

    plot.removePlottable(QCPHandle<QCPPlottable>(histogram));
    runDeferredDeletes();
    QTRY_VERIFY(buffer.expired()); // a binning job may still read it
}

void TestDataFeed::aRemovedHistogramDisconnects_data()
{
    removalDeletionAndPlotDeletionDisconnect_data();
}

void TestDataFeed::aRemovedHistogramDisconnects()
{
    QFETCH(int, way);
    const test_misuse::Scoped misuses;
    auto plot = std::make_unique<QCustomPlot>();
    QCPHistogram2D* histogram = plot->add<QCPHistogram2D>().get();
    const QCPHistogram2DFeed feed = histogram->feed();
    QVERIFY(feed.connected());
    feed.setData(Points { 0 }, Points { 0 }); // still queued when the histogram goes

    waysToLeave().at(way).leave(plot, histogram);

    QVERIFY(!feed.connected());
    QVERIFY(onAWorker([feed] { feed.setData(Points { 1 }, Points { 1 }); }));
    QCoreApplication::processEvents();
    runDeferredDeletes();
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

// A data source may run code of its own when it is freed, inside the histogram's destructor.
void TestDataFeed::aDeletedHistogramClosesItsFeedBeforeItsData()
{
    QCustomPlot plot;
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    const QCPHistogram2DFeed feed = histogram->feed();
    bool connectedWhileTheDataDied = true;
    bool freed = false;
    const Points keys { 0 };
    histogram->viewData(std::span<const double>(keys), std::span<const double>(keys),
                        std::shared_ptr<const Points>(&keys,
                                                      [&](const Points*)
                                              {
                                                  connectedWhileTheDataDied = feed.connected();
                                                  freed = true;
                                              }));
    QTRY_VERIFY(!histogram->pipeline().isBusy());
    // The result lands before the job that made it lets go of the data.
    QVERIFY(QCPPipelineScheduler::sharedPool()->waitForDone(5000));
    QVERIFY(!freed);
    delete histogram;
    QVERIFY(freed);
    QVERIFY(!connectedWhileTheDataDied);
}

// At most a repaint per turn of the queue and one per binning that lands, during the burst or after
// it, plus a few for the busy state.
void TestDataFeed::aBurstOnAHistogramRepaintsAFewTimes()
{
    constexpr int count = 1000;
    QCustomPlot plot;
    plot.resize(300, 200);
    QCPHistogram2D* histogram = histogramWithSamples(plot, { 0, 1 });
    plot.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plot));
    QTRY_VERIFY(!histogram->pipeline().isBusy());
    QTRY_VERIFY(!plot.isRepaintQueued()); // the repaints of the show itself are over
    int replots = 0;
    connect(&plot, &QCustomPlot::afterReplot, this, [&replots] { ++replots; });
    int binnings = 0;
    connect(&histogram->pipeline(), &QCPHistogramPipeline::finished, this, [&binnings] { ++binnings; });

    QVERIFY(onAWorker(
        [feed = histogram->feed()]
        {
            for (int i = 1; i <= count; ++i)
                feed.setData(Points { 0, double(i) }, Points { 0, 1 });
        }));
    QElapsedTimer burst;
    burst.start();
    QTRY_COMPARE(histogram->dataSource().keyAt(1), double(count));
    const int turns = 1 + static_cast<int>(burst.elapsed() / 10);
    QTRY_VERIFY(!histogram->pipeline().isBusy());
    QTRY_VERIFY(replots >= 1);
    QTest::qWait(50);
    const int mostReplots = std::min(turns + binnings + 3, count / 10);
    QVERIFY2(replots <= mostReplots, qPrintable(QString::number(replots)));
}

void TestDataFeed::aBusySlotMayMakeTheHistogramLeave_data()
{
    removalDeletionAndPlotDeletionDisconnect_data();
}

void TestDataFeed::aBusySlotMayMakeTheHistogramLeave()
{
    QFETCH(int, way);
    const test_misuse::Scoped misuses;
    auto plot = std::make_unique<QCustomPlot>();
    QCPHistogram2D* histogram = plot->add<QCPHistogram2D>().get();
    const QCPHistogram2DFeed feed = histogram->feed();
    int busyStarts = 0;
    connect(histogram, &QCPPlottable::busyChanged, this,
            [&]
            {
                ++busyStarts;
                waysToLeave().at(way).leave(plot, histogram);
            });
    QVERIFY(onAWorker(
        [feed]
        {
            for (int i = 0; i < 5; ++i)
                feed.setData(Points { 0, 1 }, Points { 0, 1 });
        }));
    QCOMPARE(busyStarts, 0);
    QCoreApplication::processEvents();
    runDeferredDeletes();
    QCOMPARE(busyStarts, 1);
    QVERIFY(!feed.connected());
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestDataFeed::aTakenHistogramKeepsItsFeed()
{
    QCustomPlot first;
    QCustomPlot second;
    QCPHandle<QCPHistogram2D> histogram(histogramWithSamples(first, { 0, 1 }));
    const QCPHistogram2DFeed feed = histogram->feed();
    std::unique_ptr<QCPHistogram2D> taken = first.take(histogram);
    QVERIFY(feed.connected());
    QCPHistogram2D* moved = second.add(std::move(taken)).get();
    QVERIFY(onAWorker([feed] { feed.setData(Points { 0, 1, 2 }, Points { 0, 0, 0 }); }));
    QCoreApplication::processEvents();
    QCOMPARE(moved->dataSource().size(), qsizetype(3));
}

void TestDataFeed::aRefusedHistogramViewIsNamedAfterTheFeed()
{
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPHistogram2D* histogram = histogramWithSamples(plot, { 0, 1 });
    const Points buffer { 0, 1 };
    histogram->feed().viewData(buffer.data(), buffer.data(), -1, qcp::unowned);
    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCoreApplication::processEvents();

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(test_misuse::calls[0].where.find("QCPHistogram2DFeed::viewData") != std::string::npos,
             test_misuse::calls[0].where.c_str());
}

void TestDataFeed::aHistogramFeedIsTakenOnThePlotThread()
{
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();
    QCPHistogram2DFeed feed;
    QVERIFY(onAWorker([&] { feed = histogram->feed(); }));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(!feed.connected());
}

namespace
{
struct NamedColourMapFeedCall
{
    const char* name;
    std::function<void(const QCPColorMapFeed&)> call;
};

// Each leaves the columns 0 and 1, the rows 0, 1 and 2, and z = 10 * column + row.
const std::vector<NamedColourMapFeedCall>& colourMapFeedCalls()
{
    static const Points x { 0, 1 };
    static const Points y { 0, 1, 2 };
    static const Points z { 0, 1, 2, 10, 11, 12 };
    static const auto source = []
    { return std::make_unique<QCPSoADataSource2D<Points, Points, Points>>(x, y, z); };
    static const std::vector<NamedColourMapFeedCall> calls = {
        { "setData(rvalues)",
          [](const QCPColorMapFeed& f)
          { f.setData(Points(x), FloatPoints { 0, 1, 2 }, FloatPoints { 0, 1, 2, 10, 11, 12 }); } },
        { "setData(lvalues)", [](const QCPColorMapFeed& f) { f.setData(x, y, z); } },
        { "setData(borrowed)",
          [](const QCPColorMapFeed& f)
          {
              f.setData(std::span<const double>(x), std::span<const double>(y),
                        std::span<const double>(z));
          } },
        { "setData(cells)",
          [](const QCPColorMapFeed& f)
          {
              f.setData(QCPColorMapData(QCP::GridSize { 2, 3 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 2) }, { 0, 10, 1, 11, 2, 12 }));
          } },
        { "viewData(pointers)",
          [](const QCPColorMapFeed& f)
          { f.viewData(x.data(), 2, y.data(), 3, z.data(), 6, qcp::unowned); } },
        { "viewData(spans)",
          [](const QCPColorMapFeed& f)
          {
              f.viewData(std::span<const double>(x), std::span<const double>(y),
                         std::span<const double>(z), qcp::unowned);
          } },
        { "setDataSource(shared)",
          [](const QCPColorMapFeed& f)
          { f.setDataSource(std::shared_ptr<QCPDataSource2D>(source())); } },
        { "setDataSource(unique)",
          [](const QCPColorMapFeed& f)
          { f.setDataSource(std::unique_ptr<QCPDataSource2D>(source())); } },
    };
    return calls;
}

QCPColorMap* mapOfZeros(QCustomPlot& plot, int columns)
{
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    map->setData(QCPColorMapData(QCP::GridSize { columns, 2 }, QCP::Extent { QCPRange(0, columns - 1), QCPRange(0, 1) }));
    return map;
}

int columnsOf(const QCPColorMap* map)
{
    bool found = false;
    const QCPRange keys = map->getKeyRange(found);
    return found ? int(keys.upper) + 1 : 0;
}

QCPColorMapData gridOf(double z)
{
    QCPColorMapData cells(QCP::GridSize { 4, 4 }, QCP::Extent { QCPRange(0, 3), QCPRange(0, 3) });
    cells.fill(z);
    return cells;
}
}

void TestDataFeed::aWorkerFeedsAColourMap()
{
    QCustomPlot plot;
    plot.xAxis->setRange(0, 3);
    plot.yAxis->setRange(0, 3);
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    int commits = 0;
    connect(map, &QCPColorMap::dataCommitted, this, [&commits] { ++commits; });
    QVERIFY(onAWorker([feed = map->feed()] { feed.setData(gridOf(7)); }));
    QVERIFY(map->data().isEmpty()); // nothing before the event loop turns

    QTRY_COMPARE(commits, 1);
    QCOMPARE(map->pipeline().result()->dataBounds(), QCPRange(7, 7));
    QCOMPARE(map->data()->cell(QCP::CellIndex { 2, 2 }), 7.0);
    QTest::qWait(50);
    QCOMPARE(commits, 1);
}

void TestDataFeed::everyColourMapFeedMethodReachesIt_data()
{
    QTest::addColumn<int>("index");
    int index = 0;
    for (const NamedColourMapFeedCall& named : colourMapFeedCalls())
        QTest::newRow(named.name) << index++;
}

void TestDataFeed::everyColourMapFeedMethodReachesIt()
{
    QFETCH(int, index);
    const NamedColourMapFeedCall& named = colourMapFeedCalls().at(index);
    QCustomPlot plot;
    QCPColorMap* map = mapOfZeros(plot, 5);
    plot.replot();
    QVERIFY(onAWorker([feed = map->feed(), &named] { named.call(feed); }));
    QCOMPARE(columnsOf(map), 5);
    QCoreApplication::processEvents();
    plot.replot();

    QCOMPARE(columnsOf(map), 2);
    QCOMPARE(map->dataSource().ySize(), qsizetype(3));
    for (int column = 0; column < 2; ++column)
        for (int row = 0; row < 3; ++row)
            QCOMPARE(map->dataSource().zAt(column, row), 10.0 * column + row);
}

void TestDataFeed::aColourMapFeedCopiesRangesOnTheCallingThread()
{
    QCustomPlot plot;
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    QVERIFY(onAWorker(
        [feed = map->feed()]
        {
            Points x { 0, 1 }, y { 0, 1 }, z { 1, 2, 3, 4 };
            feed.setData(std::span<double>(x), std::span<double>(y),
                         QVector<double>(QArrayDataPointer<double>::fromRawData(z.data(), 4)));
            for (Points* sent : { &x, &y, &z })
                std::fill(sent->begin(), sent->end(), -1.0);
        }));
    QCoreApplication::processEvents();
    QCOMPARE(map->dataSource().xAt(1), 1.0);
    QCOMPARE(map->dataSource().yAt(0, 1), 1.0);
    QCOMPARE(map->dataSource().zAt(1, 1), 4.0);
}

void TestDataFeed::aGridSentFromAWorkerIsASnapshot()
{
    QCustomPlot plot;
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    std::vector<double> shown;
    connect(map, &QCPColorMap::dataCommitted, this,
            [&] { shown.push_back(map->pipeline().result()->dataBounds().upper); });
    QVERIFY(onAWorker(
        [feed = map->feed()]
        {
            QCPColorMapData cells = gridOf(1);
            feed.setData(cells);
            cells.fill(-5); // for the next frame, never sent
        }));
    plot.xAxis->setRange(0, 3);
    plot.yAxis->setRange(0, 3);
    QTRY_COMPARE(shown.size(), std::size_t(1));
    QCOMPARE(shown.front(), 1.0);
    QCOMPARE(map->data()->cell(QCP::CellIndex { 3, 3 }), 1.0);
}

void TestDataFeed::aColourMapViewKeepsItsBufferThroughTheQueue()
{
    QCustomPlot plot;
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    std::weak_ptr<Points> buffer;
    QVERIFY(onAWorker(
        [feed = map->feed(), &buffer]
        {
            const auto owner = std::make_shared<Points>(Points { 0, 1, 2, 3 });
            buffer = owner;
            const std::span<const double> numbers(*owner);
            feed.viewData(numbers.first(2), numbers.first(2), numbers, owner);
        }));
    QVERIFY(!buffer.expired());
    QCoreApplication::processEvents();
    QCOMPARE(map->dataSource().zAt(1, 1), 3.0);

    plot.removePlottable(QCPHandle<QCPPlottable>(map));
    runDeferredDeletes();
    QTRY_VERIFY(buffer.expired()); // a job may still read it
}

void TestDataFeed::aRemovedColourMapDisconnects_data()
{
    removalDeletionAndPlotDeletionDisconnect_data();
}

void TestDataFeed::aRemovedColourMapDisconnects()
{
    QFETCH(int, way);
    const test_misuse::Scoped misuses;
    auto plot = std::make_unique<QCustomPlot>();
    QCPColorMap* map = plot->add<QCPColorMap>().get();
    const QCPColorMapFeed feed = map->feed();
    QVERIFY(feed.connected());
    feed.setData(gridOf(1)); // still queued when the map goes

    waysToLeave().at(way).leave(plot, map);

    QVERIFY(!feed.connected());
    QVERIFY(onAWorker([feed] { feed.setData(gridOf(2)); }));
    QCoreApplication::processEvents();
    runDeferredDeletes();
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

// A data source may run code of its own when it is freed, inside the map's destructor.
void TestDataFeed::aDeletedColourMapClosesItsFeedBeforeItsData()
{
    QCustomPlot plot;
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    const QCPColorMapFeed feed = map->feed();
    bool connectedWhileTheDataDied = true;
    bool freed = false;
    const Points numbers { 0, 1, 2, 3 };
    const std::span<const double> all(numbers);
    map->viewData(all.first(2), all.first(2), all,
                  std::shared_ptr<const Points>(&numbers,
                                                [&](const Points*)
                                                {
                                                    connectedWhileTheDataDied = feed.connected();
                                                    freed = true;
                                                }));
    QTRY_VERIFY(!map->pipeline().isBusy());
    // The result lands before the job that made it lets go of the data.
    QVERIFY(QCPPipelineScheduler::sharedPool()->waitForDone(5000));
    QVERIFY(!freed);
    delete map;
    QVERIFY(freed);
    QVERIFY(!connectedWhileTheDataDied);
}

void TestDataFeed::aBurstOfGridsShowsTheLast()
{
    constexpr int count = 1000;
    QCustomPlot plot;
    plot.xAxis->setRange(0, 3);
    plot.yAxis->setRange(0, 3);
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    int jobs = 0;
    connect(&map->pipeline(), &QCPColormapPipeline::finished, this, [&jobs] { ++jobs; });
    QVERIFY(onAWorker(
        [feed = map->feed()]
        {
            for (int i = 1; i <= count; ++i)
                feed.setData(gridOf(i));
        }));
    QTRY_VERIFY(map->pipeline().result() && map->pipeline().result()->dataBounds().upper == count);
    QVERIFY2(jobs < count / 10, qPrintable(QString::number(jobs)));
}

void TestDataFeed::aBusySlotMayMakeTheColourMapLeave_data()
{
    removalDeletionAndPlotDeletionDisconnect_data();
}

void TestDataFeed::aBusySlotMayMakeTheColourMapLeave()
{
    QFETCH(int, way);
    const test_misuse::Scoped misuses;
    auto plot = std::make_unique<QCustomPlot>();
    QCPColorMap* map = plot->add<QCPColorMap>().get();
    const QCPColorMapFeed feed = map->feed();
    int busyStarts = 0;
    connect(map, &QCPPlottable::busyChanged, this,
            [&]
            {
                ++busyStarts;
                waysToLeave().at(way).leave(plot, map);
            });
    QVERIFY(onAWorker(
        [feed]
        {
            for (int i = 0; i < 5; ++i)
                feed.setData(Points { 0, 1 }, Points { 0, 1 }, Points { 0, 1, 2, 3 });
            feed.setData(gridOf(1));
        }));
    QCOMPARE(busyStarts, 0);
    QCoreApplication::processEvents();
    runDeferredDeletes();
    QCOMPARE(busyStarts, 1);
    QVERIFY(!feed.connected());
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestDataFeed::aTakenColourMapKeepsItsFeed()
{
    QCustomPlot first;
    QCustomPlot second;
    QCPHandle<QCPColorMap> map(mapOfZeros(first, 5));
    const QCPColorMapFeed feed = map->feed();
    std::unique_ptr<QCPColorMap> taken = first.take(map);
    QVERIFY(feed.connected());
    QCPColorMap* moved = second.add(std::move(taken)).get();
    QVERIFY(onAWorker([feed] { feed.setData(gridOf(1)); }));
    QCoreApplication::processEvents();
    QCOMPARE(columnsOf(moved), 4);
}

void TestDataFeed::aRefusedColourMapViewIsNamedAfterTheFeed()
{
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPColorMap* map = mapOfZeros(plot, 2);
    const Points buffer { 0, 1, 2, 3 };
    map->feed().viewData(buffer.data(), 2, buffer.data(), 2, buffer.data(), -1, qcp::unowned);
    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCoreApplication::processEvents();

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(test_misuse::calls[0].where.find("QCPColorMapFeed::viewData") != std::string::npos,
             test_misuse::calls[0].where.c_str());
}

void TestDataFeed::aColourMapFeedIsTakenOnThePlotThread()
{
    const test_misuse::Scoped misuses;
    QCustomPlot plot;
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    QCPColorMapFeed feed;
    QVERIFY(onAWorker([&] { feed = map->feed(); }));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(!feed.connected());
}
