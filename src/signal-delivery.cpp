#include "signal-delivery.h"
#include "core.h"
#include <QScopeGuard>

#include <atomic>
#include <iterator>

#if defined(QCP_SHARED_LIBRARY)
namespace qcp::detail
{
// The library's one copy of the thread's queue, flag, and guard (see the header): defined here
// alone, so every module that calls the exported accessor opens the same queue.
inline thread_local QCPEmissionQueue* qcpEmissionQueue = nullptr;
inline thread_local bool qcpEmissionQueueGuardGone = false;
inline thread_local EmissionQueueGuard qcpEmissionQueueGuard;   // touched only to arm it

[[nodiscard]] QCPEmissionQueue* newThreadQueue()
{
    if (!qcpEmissionQueueGuardGone)
        [[maybe_unused]] auto& guard = qcpEmissionQueueGuard;
    return new QCPEmissionQueue;
}

QCPEmissionQueue& threadEmissions()
{
    QCPEmissionQueue*& queue = qcpEmissionQueue;
    if (!queue)
        queue = newThreadQueue();
    return *queue;
}
} // namespace qcp::detail
#endif

namespace qcp::detail
{
// The process's live queues: shared across threads, so atomic, and in one place for both build
// modes.
std::atomic<std::size_t> qcpEmissionQueueCount{0};

[[nodiscard]] std::size_t liveEmissionQueues()
{
    return qcpEmissionQueueCount.load(std::memory_order_relaxed);
}
} // namespace qcp::detail

// Frees the thread's queue at the thread's exit (see the header). A thread may end inside an open
// scope: its pending emissions are not delivered, only freed.
qcp::detail::EmissionQueueGuard::~EmissionQueueGuard()
{
    delete qcp::detail::qcpEmissionQueue;
    qcp::detail::qcpEmissionQueue = nullptr;
    qcp::detail::qcpEmissionQueueGuardGone = true;
}

QCPEmissionQueue::QCPEmissionQueue()
{
    ++qcp::detail::qcpEmissionQueueCount;
}

QCPEmissionQueue::~QCPEmissionQueue()
{
    --qcp::detail::qcpEmissionQueueCount;
}

void QCPEmissionQueue::flushFrom(std::size_t mark)
{
    // A slot may queue more for this same scope: what it queued is delivered after the emissions
    // already due, and none is lost. A slot may also delete anything, this queue included; its own
    // free, the thread's exit, is not happening here.
    const int outerBase = mFlushBase;
    mFlushBase = mDepth;
    const auto restoreBase = qScopeGuard([this, outerBase] { mFlushBase = outerBase; });
    while (mPending.size() > mark)
    {
        const auto first = mPending.begin() + static_cast<std::ptrdiff_t>(mark);
        std::vector<Pending> due(std::make_move_iterator(first),
                                 std::make_move_iterator(mPending.end()));
        mPending.erase(first, mPending.end());
        for (auto& [sender, plot, namesAPlot, emission] : due)
            if (sender && !qcp::detail::goingAway(sender.data())
                && !(namesAPlot && (!plot || qcp::detail::goingAway(plot.data()))))
                emission();
    }
}

QCPEmissionScope::QCPEmissionScope()
        : QCPEmissionScope(Kind::Method)
{
}

QCPEmissionScope::QCPEmissionScope(Kind kind, QCustomPlot* plot)
        : mPlot(enterWidgetEvent(kind == Kind::WidgetEvent ? plot : nullptr)), mKind(kind),
          mMark(qcp::detail::threadEmissions().size())
{
    qcp::detail::threadEmissions().open();
}

QCPEmissionScope::~QCPEmissionScope()
{
    QCPEmissionQueue& queue = qcp::detail::threadEmissions();
    if (queue.close() || mKind != Kind::Method)
        queue.flushFrom(mMark); // may delete anything, the plot below included
    // A plot the flush deleted is null here; its destructor already reported the misuse.
    if (mPlot)
        --mPlot->mWidgetEventDepth;
}

// qobject_cast is null once the plot is down to ~QObject, deleting its last children: a QPointer
// to it must not be made then.
QCustomPlot* QCPEmissionScope::enterWidgetEvent(QCustomPlot* plot)
{
    // qobject_cast dereferences its argument: a null plot must be answered before it, not by it.
    if (!plot)
        return nullptr;
    auto* live = qobject_cast<QCustomPlot*>(plot);
    if (!live || qcp::detail::goingAway(live))
        return nullptr;
    ++live->mWidgetEventDepth;
    return live;
}
