#include "signal-delivery.h"
#include "core.h"
#include <iterator>

namespace
{
// The queue whose flush runs on this thread. A pointer in a thread local, not a flag in the queue:
// a slot the flush runs may delete the plot that owns the queue, so nothing of the queue may be
// read after the first emission.
thread_local const QCPEmissionQueue* flushingNow = nullptr;

struct Flushing
{
    explicit Flushing(const QCPEmissionQueue& queue) : mPrevious(flushingNow)
    {
        flushingNow = &queue;
    }
    ~Flushing() { flushingNow = mPrevious; }
    Flushing(const Flushing&) = delete;
    Flushing& operator=(const Flushing&) = delete;
    const QCPEmissionQueue* mPrevious;
};
} // namespace

bool QCPEmissionQueue::isFlushing() const { return flushingNow == this; }

void QCPEmissionQueue::flushFrom(std::size_t mark)
{
    const Flushing flushing(*this);
    const auto first = mPending.begin() + static_cast<std::ptrdiff_t>(mark);
    std::vector<Pending> due(std::make_move_iterator(first), std::make_move_iterator(mPending.end()));
    mPending.erase(first, mPending.end());
    for (auto& [sender, emission] : due)
        if (sender)
            emission();
}

// simplify: one queue per thread, never freed. A thread_local object would be destroyed at thread
// exit, when a static plot may still be delivering through it; this one is a depth counter and a
// vector, so leaking it costs a page at most.
QCPEmissionQueue& qcp::detail::threadEmissions()
{
    static thread_local QCPEmissionQueue* queue = new QCPEmissionQueue;
    return *queue;
}

QCPEmissionScope::QCPEmissionScope(QCustomPlot* plot, Kind kind)
        : mPlot(openOn(plot, kind)), mKind(kind), mMark(mPlot ? mPlot->mEmissions.size() : 0),
          mFallbackMark(qcp::detail::threadEmissions().size())
{
    qcp::detail::threadEmissions().open();
}

QCPEmissionScope::~QCPEmissionScope()
{
    QCPEmissionQueue& fallback = qcp::detail::threadEmissions();
    const bool flushNow = mKind != Kind::Method;
    if (mPlot)
    {
        if (mPlot->mEmissions.close() || flushNow)
            mPlot->mEmissions.flushFrom(mMark); // may delete the plot
    }
    if (mPlot && mKind == Kind::WidgetEvent)
        mPlot->mEmissions.leaveWidgetEvent();
    // After the plot's own flush: a plotless emission a slot of that flush queued belongs to this
    // scope, not to the caller's. A flush may delete the plot, but never this queue.
    if (fallback.close() || flushNow)
        fallback.flushFrom(mFallbackMark);
}

// qobject_cast is null once the plot is down to ~QObject, deleting its last children: a QPointer
// to it must not be made then.
QCustomPlot* QCPEmissionScope::openOn(QCustomPlot* plot, Kind kind)
{
    // qobject_cast dereferences its argument: a null plot must be answered before it, not by it.
    if (!plot)
        return nullptr;
    auto* live = qobject_cast<QCustomPlot*>(plot);
    if (!live || qcp::detail::goingAway(live))
        return nullptr;
    live->mEmissions.open();
    if (kind == Kind::WidgetEvent)
        live->mEmissions.enterWidgetEvent();
    return live;
}
