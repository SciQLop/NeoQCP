#pragma once
#include "../global.h"

#include <QMutex>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>

namespace qcp::detail
{
// Runs calls on the plot's thread, in the order they were pushed. A call's payload may take a lock
// of its own when freed (Python's GIL), so no call runs or dies while the mutex is held.
class QCP_LIB_DECL FeedChannel : public std::enable_shared_from_this<FeedChannel>
{
public:
    using Call = std::function<void()>;

    void push(Call call); // any thread; a closed channel drops the call
    void close(); // the plot's thread only
    [[nodiscard]] bool isOpen() const; // any thread

private:
    void drain();
    [[nodiscard]] std::size_t startDrain();
    [[nodiscard]] Call takeNext();
    void postDrainIfNeededLocked();

    mutable QMutex mMutex;
    std::deque<Call> mQueue;
    bool mOpen = true;
    bool mPosted = false;
};
} // namespace qcp::detail
