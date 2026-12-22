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
class QCP_LIB_DECL FeedChannel : public std::enable_shared_from_this<FeedChannel>
{
public:
    using Call = std::function<void()>;

    void push(Call call); // any thread; a closed channel or an empty call: dropped
    void close(); // the plot's thread only
    [[nodiscard]] bool isOpen() const; // any thread

private:
    void drain();
    [[nodiscard]] std::size_t startDrain();
    [[nodiscard]] bool runNext(std::size_t end); // false: no call left before end
    [[nodiscard]] std::list<Call> takeNext(std::size_t end);
    void postDrainIfNeededLocked();

    mutable QMutex mMutex;
    std::list<Call> mQueue;
    std::size_t mTaken = 0; // calls taken off the queue since the start
    bool mOpen = true;
    bool mPosted = false;
};
} // namespace qcp::detail
