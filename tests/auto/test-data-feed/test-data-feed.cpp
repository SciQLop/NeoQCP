#include "test-data-feed.h"
#include "datasource/feed-channel.h"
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
    for (int i = 1; i <= 5; ++i)
        channel->push(
            [&, i]
            {
                ran.push_back(i);
                if (i != 2)
                    return;
                if (!fromANestedLoop)
                    return closeAndForget();
                QTimer::singleShot(0, qApp, closeAndForget);
                QCoreApplication::processEvents();
            });
    QCoreApplication::processEvents();
    QCOMPARE(ran, (std::vector<int> { 1, 2 }));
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

    auto worker = started(
        [&]
        {
            pushAPayload();
            channel->close(); // drops the queued call
            pushAPayload(); // refused: the channel is closed
        });
    const bool finished = worker->wait(5000);
    if (!finished)
        worker.release(); // a deadlocked thread can be neither stopped nor deleted
    QVERIFY(finished);
    QCOMPARE(freed.load(), 3);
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
        auto worker = started(
            [&]
            {
                while (channel->isOpen())
                    channel->push([&ran] { ++ran; });
            });
        channel->close();
        QVERIFY(worker->wait(5000));
        QCoreApplication::processEvents();
        QCOMPARE(ran, 0);
    }
}
