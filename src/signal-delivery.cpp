#include "signal-delivery.h"
#include "core.h"
#include <iterator>

void QCPEmissionQueue::flushFrom(std::size_t mark)
{
    // A slot may queue more for this same scope: what it queued is delivered after the emissions
    // already due, and none is lost. A slot may also delete anything, this queue included, which is
    // never freed.
    while (mPending.size() > mark)
    {
        const auto first = mPending.begin() + static_cast<std::ptrdiff_t>(mark);
        std::vector<Pending> due(std::make_move_iterator(first),
                                 std::make_move_iterator(mPending.end()));
        mPending.resize(mark);
        for (auto& [sender, plot, namesAPlot, emission] : due)
            if (sender && !(namesAPlot && (!plot || qcp::detail::goingAway(plot.data()))))
                emission();
    }
}

QCPEmissionScope::QCPEmissionScope(QCustomPlot* plot, Kind kind)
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
