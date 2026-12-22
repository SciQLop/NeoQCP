#include "feed-channel.h"

#include <QCoreApplication>
#include <QMutexLocker>
#include <utility>

namespace qcp::detail
{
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

bool FeedChannel::isOpen() const
{
    const QMutexLocker lock(&mMutex);
    return mOpen;
}

// Stops at the last call queued when it starts, even if a nested drain got there first: a fast
// worker cannot starve the event loop.
void FeedChannel::drain()
{
    const auto self = shared_from_this(); // a call may drop the last outside reference
    const std::size_t end = startDrain();
    while (true)
    {
        const std::list<Call> next = takeNext(end); // dies here, unlocked
        if (next.empty())
            break;
        next.front()();
    }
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
    if (mTaken < end && !mQueue.empty())
    {
        next.splice(next.end(), mQueue, mQueue.begin());
        ++mTaken;
        postDrainIfNeededLocked();
    }
    return next;
}

// Posts to the application object: it outlives every plot, and the event holds only a weak pointer.
void FeedChannel::postDrainIfNeededLocked()
{
    QCoreApplication* app = QCoreApplication::instance();
    if (mPosted || mQueue.empty() || !app)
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
