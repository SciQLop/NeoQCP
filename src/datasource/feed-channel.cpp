#include "feed-channel.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QMutexLocker>
#include <QScopeGuard>
#include <chrono>
#include <utility>

namespace qcp::detail
{
namespace
{
constexpr std::chrono::milliseconds longestTurn(10); // under one frame at 60 Hz
}

void FeedChannel::push(Call call)
{
    if (!call)
        return;
    std::list<Call> node; // declared before the locker: a refused call dies after the unlock
    node.push_back(std::move(call));
    const QMutexLocker lock(&mMutex);
    if (!mOpen)
        return;
    mQueue.splice(mQueue.end(), node);
    postDrainIfNeededLocked();
}

void FeedChannel::close()
{
    std::list<Call> dropped; // declared before the locker, so it dies after the unlock
    const QMutexLocker lock(&mMutex);
    mOpen = false;
    mQueue.swap(dropped);
}

void FeedChannel::hold()
{
    const QMutexLocker lock(&mMutex);
    mHeld = true;
    mGoesBack = true;
}

void FeedChannel::release()
{
    const QMutexLocker lock(&mMutex);
    if (std::exchange(mHeld, false))
        postDrainIfNeededLocked();
}

bool FeedChannel::isOpen() const
{
    const QMutexLocker lock(&mMutex);
    return mOpen;
}

// Stops at the last call queued when it starts, even if a nested drain got there first, and earlier once
// its time is up: neither a fast worker nor a long queue starves the event loop. takeNext() has then
// posted the drain that goes on. Qt runs an event posted during a pass over its posted events in a
// later pass, so timers, input and paint events get their turn in between.
void FeedChannel::drain()
{
    const auto self = shared_from_this(); // a call may drop the last outside reference
    const std::size_t end = startDrain();
    const QDeadlineTimer turnEnd(longestTurn);
    while (runNext(end) && !turnEnd.hasExpired()) { }
}

bool FeedChannel::runNext(std::size_t end)
{
    std::list<Call> next = takeNext(end); // dies here, unlocked, unless it goes back
    if (next.empty())
        return false;
    const auto afterTheCall = qScopeGuard([&] { putBackIfHeld(next); }); // also when it throws
    next.front()();
    return true;
}

std::size_t FeedChannel::startDrain()
{
    const QMutexLocker lock(&mMutex);
    mPosted = false; // a call that opens an event loop needs a drain of its own
    return mTaken + mQueue.size();
}

// Posts for the calls behind this one before it runs: it may open an event loop.
std::list<FeedChannel::Call> FeedChannel::takeNext(std::size_t end)
{
    std::list<Call> next;
    const QMutexLocker lock(&mMutex);
    if (mayRunLocked() && mTaken < end && !mQueue.empty())
    {
        next.splice(next.end(), mQueue, mQueue.begin());
        ++mTaken;
        postDrainIfNeededLocked();
    }
    return next;
}

// No call starts between hold() and the return of the call that asked for it, even when the release comes
// first. So the call that returns here with mGoesBack set is that one, however deep the event loops are.
void FeedChannel::putBackIfHeld(std::list<Call>& ran)
{
    const QMutexLocker lock(&mMutex);
    if (!std::exchange(mGoesBack, false) || !mOpen)
        return;
    mQueue.splice(mQueue.begin(), ran);
    --mTaken;
    postDrainIfNeededLocked();
}

// Posts to the application object: it outlives every plot, and the event holds only a weak pointer.
void FeedChannel::postDrainIfNeededLocked()
{
    QCoreApplication* app = QCoreApplication::instance();
    if (mPosted || !mayRunLocked() || mQueue.empty() || !app)
        return;
    mPosted = QMetaObject::invokeMethod(
        app,
        [channel = weak_from_this()]
        {
            if (const auto alive = channel.lock())
                alive->drain();
        },
        Qt::QueuedConnection);
}
} // namespace qcp::detail
