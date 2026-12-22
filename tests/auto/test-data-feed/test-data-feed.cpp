#include "test-data-feed.h"
#include "datasource/feed-channel.h"
#include <QSemaphore>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <functional>
#include <memory>
#include <numeric>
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
} // namespace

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
    QCoreApplication::processEvents();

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
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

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
            QCoreApplication::processEvents(); // runs 1..10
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
    QCoreApplication::processEvents();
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
            QCoreApplication::processEvents(); // as a dialog would, with nobody pushing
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
