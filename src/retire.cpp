#include "retire.h"

#include "core.h"
#include "misuse.h"
#include "teardown.h"

#include <QObject>
#include <QScopeGuard>

namespace
{
// The parts the library is freeing on this thread: another part's destructor, or a LibraryFree
// bracket around a delete the library runs itself.
thread_local int libraryFrees = 0;

//! Frees \a object now when nothing may queue it (ruling 1: its own owner is tearing down, or the
//! plot has run its last drain), and retires it otherwise, with a null \a plot included.
void retireOrDelete(std::unique_ptr<QObject> object, QCustomPlot* plot, bool ownerTeardown)
{
    if (!object)
        return;
    if (ownerTeardown || qcp::detail::destructorStarted(plot))
    {
        object.reset();
        return;
    }
    qcp::detail::retire(std::move(object), plot);
}

} // namespace

void qcp::detail::markRetired(QObject& object)
{
    if (auto* const teardown = dynamic_cast<QCPTeardown*>(&object))
        teardown->markRetired();
}

bool qcp::detail::parkRemoval(QObject& object, QCustomPlot* plot, std::function<void()> removal)
{
    if (!plot || goingAway(plot) || plot->mPassDepth == 0)
        return false;
    // One report for the removal the caller asked for: what it frees on its way (a legend row, an
    // axis's bookkeeping) is the same removal, and those path go through retire(), not here.
    const auto* const teardown = dynamic_cast<const QCPTeardown*>(&object);
    if (teardown && teardown->isAPlotPart())
        qcp::reportMisuse(Q_FUNC_INFO, "removed inside a draw, hit test or layout pass");
    // The object leaves no list the pass walks, but it is gone from the caller's point of view at
    // once, as every removal promises: handles read GoingAway, signals are blocked and what it owns
    // that can still run on its own stops.
    markRetired(object);
    if (auto* const dying = dynamic_cast<QCPTeardown*>(&object))
        dying->retireParts();
    object.blockSignals(true);
    plot->mParkedTakes.push_back(std::move(removal));
    return true;
}

void qcp::detail::enterPartTeardown()
{
    ++libraryFrees;
}

void qcp::detail::leavePartTeardown()
{
    --libraryFrees;
}

bool qcp::detail::aPartIsDying()
{
    return libraryFrees > 0;
}

qcp::detail::LibraryFree::LibraryFree()
{
    ++libraryFrees;
}

qcp::detail::LibraryFree::~LibraryFree()
{
    --libraryFrees;
}

QCPTeardown::~QCPTeardown()
{
    // Runs no user code: it only closes the chain the object's beginTeardown opened, so a part freed
    // inside this destructor was the cascade of this part, not a delete the caller wrote.
    if (isBeingDestroyed())
        qcp::detail::leavePartTeardown();
}

void qcp::detail::reportAPlainDeleteInsideAnOperation(const QCPTeardown& part, QCustomPlot* plot)
{
    // Only the parts the plot hands out are the caller's to delete: a piece one of them owns (a
    // label layer, a coordinate system, an anchor) is created and freed by the library itself.
    if (!part.isAPlotPart() || part.isRetired())
        return;
    if (!plot || goingAway(plot))
        return;
    // A part the library is freeing (a destructor chain, a take, a refusing door) is not the
    // caller's delete, whatever its destructor happens to be running.
    if (libraryFrees > 0)
        return;
    // Only an operation the caller opened counts: a slot the queue flush runs is at its base depth
    // (the operation that emitted closed before it), while one it opens itself is above it.
    if (!threadEmissions().anOperationIsOpen())
        return;
    qcp::reportMisuse(Q_FUNC_INFO,
                      "a part was deleted inside an operation: use remove() or deleteLater()");
}

qcp::detail::PassScope::PassScope(const QCustomPlot* plot)
        : // The count lives on the plot; a hit test is const but still a pass that may be reported.
          mPlot(const_cast<QCustomPlot*>(plot))
{
    if (auto* const live = static_cast<QCustomPlot*>(mPlot.data()))
        ++live->mPassDepth;
}

qcp::detail::PassScope::~PassScope()
{
    auto* const live = static_cast<QCustomPlot*>(mPlot.data());
    if (!live)
        return;
    if (live->mPassDepth > 0)
        --live->mPassDepth;
    if (live->mPassDepth > 0)
        return;
    // The outermost pass closed: what it parked leaves its lists now, and a take here may delete the
    // plot, so the loop asks the guarded pointer again on every turn. A plot that died in the pass
    // took its parked takes with it: they are dropped, not run.
    while (auto* const plot = static_cast<QCustomPlot*>(mPlot.data()))
    {
        if (plot->mParkedTakes.empty())
            return;
        const std::function<void()> parked = std::move(plot->mParkedTakes.front());
        plot->mParkedTakes.erase(plot->mParkedTakes.begin());
        parked();
    }
}

void qcp::detail::retire(std::unique_ptr<QObject> object, QCustomPlot* plot)
{
    if (!object)
        return;
    if (auto* const teardown = dynamic_cast<QCPTeardown*>(object.get()))
    {
        teardown->markRetired();
        teardown->retireParts();
    }
    object->blockSignals(true);
    if (plot)
        plot->rememberRetired(object.get());
    object.release()->deleteLater();
}

void qcp::detail::takeAndRetire(QObject* object, std::function<std::unique_ptr<QObject>()> take,
                                QCustomPlot* plot, bool ownerTeardown)
{
    // The take is moved into the parked removal only when one is parked: asking parkRemoval with it
    // as an argument would leave an empty take behind when no pass is open.
    if (plot && !goingAway(plot) && plot->mPassDepth > 0)
    {
        std::function<std::unique_ptr<QObject>()> parked = std::move(take);
        if (parkRemoval(*object, plot,
                        [object, parked = std::move(parked), plot, ownerTeardown]() mutable
                        { takeAndRetire(object, std::move(parked), plot, ownerTeardown); }))
            return;
    }
    // The scope holds every slot the take runs, so \a plot is still whatever it was afterwards.
    const QCPEmissionScope scope(plot);
    const LibraryFree libraryFree;
    retireOrDelete(take(), plot, ownerTeardown);
}
