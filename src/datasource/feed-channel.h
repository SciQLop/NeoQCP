#pragma once
#include "../global.h"

#include <QMutex>
#include <cstddef>
#include <functional>
#include <list>
#include <memory>

namespace qcp::detail
{
// Runs calls on the plot's thread, in the order they were pushed. A call's payload may take a lock
// of its own when copied or freed (Python's GIL), so no call runs, moves or dies while the mutex is
// held. Hence a list: splicing hands a call over without touching it.
// A long queue is run in turns of about 10 ms, with other events in between. The queue has no limit.
// A call that cannot be applied yet holds the channel: it runs again, before the others, after the release.
class QCP_LIB_DECL FeedChannel : public std::enable_shared_from_this<FeedChannel>
{
public:
    using Call = std::function<void()>;

    void push(Call call); // any thread; a closed channel or an empty call: dropped
    void close(); // the plot's thread only
    [[nodiscard]] bool isOpen() const; // any thread
    //! For the call that runs now, before it changed anything: it goes back to the head of the queue when
    //! it returns or throws, and no call runs until release().
    void hold();
    void release(); // the plot's thread only; nothing when not held

private:
    void drain();
    [[nodiscard]] std::size_t startDrain();
    [[nodiscard]] bool runNext(std::size_t end); // false: no call left before end
    [[nodiscard]] std::list<Call> takeNext(std::size_t end);
    void putBackIfHeld(std::list<Call>& ran);
    [[nodiscard]] bool mayRunLocked() const { return !mHeld && !mGoesBack; }
    void postDrainIfNeededLocked();

    mutable QMutex mMutex;
    std::list<Call> mQueue;
    std::size_t mTaken = 0; // calls taken off the queue since the start, less those put back
    bool mHeld = false;
    bool mGoesBack = false; // the innermost running call has held the channel and not returned yet
    bool mOpen = true;
    bool mPosted = false;
};
} // namespace qcp::detail
