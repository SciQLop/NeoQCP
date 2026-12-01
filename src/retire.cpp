#include "retire.h"

#include "core.h"
#include "misuse.h"
#include "teardown.h"

#include <QObject>

void qcp::detail::markRetired(QObject& object)
{
    if (auto* const teardown = dynamic_cast<QCPTeardown*>(&object))
        teardown->markRetired();
}

namespace
{
// The parts whose destructor is running on this thread, outermost first. A part freed inside one is
// the cascade of that destructor, not a delete the caller wrote at that point.
thread_local int dyingParts = 0;
} // namespace

void qcp::detail::enterPartTeardown()
{
    ++dyingParts;
}

void qcp::detail::leavePartTeardown()
{
    --dyingParts;
}

bool qcp::detail::aPartIsDying()
{
    return dyingParts > 0;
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
    if (part.isRetired() || !plot || goingAway(plot))
        return;
    // Only the parts the plot hands out are the caller's to delete: a piece one of them owns (a
    // label layer, a coordinate system) is created and freed by the library itself.
    if (!part.isAPlotPart())
        return;
    // A part freed with the owner it belongs to has nowhere to be deferred to: the owner is dying
    // or already retired, and the delete is that owner's, not the caller's.
    if (aPartIsDying())
        return;
    // Outside every scope the delete is plain code the caller owns, inside a flush the operation
    // that emitted has already closed, and during one of the plot's own removals the delete is the
    // library's: none of them is a delete to report. The operation must also be this part's own:
    // a scope opened without a plot, or for another plot, does not make this plot busy.
    const QCPEmissionQueue& queue = threadEmissions();
    if (!queue.isOpen() || queue.delivering() || queue.operationPlot() != plot
        || plot->mRemovalDepth > 0)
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
    if (auto* const live = static_cast<QCustomPlot*>(mPlot.data()))
        --live->mPassDepth;
}

void qcp::detail::retire(std::unique_ptr<QObject> object, QCustomPlot* plot)
{
    if (!object)
        return;
    // A removal asked of a pass is out of contract: the pass may still be drawing, hit testing or
    // laying out what just left. The break is reported, and the removal itself runs as usual: the
    // free is deferred, so the rest of the pass never reads a freed object. A plot that is already
    // tearing down removes its own parts, and those removals are nobody's to defer; a part freed by
    // the event loop may remove another in its destructor, and that too is the library's own doing.
    if (plot && !goingAway(plot) && plot->mPassDepth > 0 && !aPartIsDying())
        qcp::reportMisuse(Q_FUNC_INFO, "removed inside a draw, hit test or layout pass");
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

namespace
{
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

void qcp::detail::takeAndRetire(std::function<std::unique_ptr<QObject>()> take, QCustomPlot* plot,
                                bool ownerTeardown)
{
    // The scope holds every slot the take runs, so \a plot is still whatever it was afterwards.
    const QCPEmissionScope scope(plot);
    // What the take frees on its way (a coordinate system, a legend row) is the library freeing what
    // the removal made it free, not the caller deleting inside an operation. \a plot may go with it.
    const QPointer<QCustomPlot> alive(plot);
    if (alive)
        ++alive->mRemovalDepth;
    std::unique_ptr<QObject> taken = take();
    if (alive)
        --alive->mRemovalDepth;
    retireOrDelete(std::move(taken), plot, ownerTeardown);
}
