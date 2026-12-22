#include "feed-channel.h"

#include <QCoreApplication>
#include <QMutexLocker>
#include <utility>

namespace qcp::detail
{
void FeedChannel::push(Call call)
{
    // A refused call stays in the parameter, which dies after the locker.
    const QMutexLocker lock(&mMutex);
    if (!mOpen)
        return;
    mQueue.push_back(std::move(call));
    postDrainIfNeededLocked();
}

void FeedChannel::close()
{
    std::deque<Call> dropped; // declared before the locker, so it dies after the unlock
    const QMutexLocker lock(&mMutex);
    mOpen = false;
    mQueue.swap(dropped);
}

bool FeedChannel::isOpen() const
{
    const QMutexLocker lock(&mMutex);
    return mOpen;
}

// Runs only the calls queued when it starts, so a fast worker cannot starve the event loop.
void FeedChannel::drain()
{
    const auto self = shared_from_this(); // a call may drop the last outside reference
    for (std::size_t left = startDrain(); left > 0; --left)
    {
        const Call call = takeNext();
        if (!call)
            break;
        call();
    }
    const QMutexLocker lock(&mMutex);
    postDrainIfNeededLocked();
}

std::size_t FeedChannel::startDrain()
{
    const QMutexLocker lock(&mMutex);
    mPosted = false; // a call that opens an event loop needs a drain of its own
    return mQueue.size();
}

FeedChannel::Call FeedChannel::takeNext()
{
    Call next;
    const QMutexLocker lock(&mMutex);
    if (!mQueue.empty())
    {
        next = std::move(mQueue.front());
        mQueue.pop_front();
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
