#include "retire.h"

#include "core.h"
#include "teardown.h"

#include <QObject>

void qcp::detail::markRetired(QObject& object)
{
    if (auto* const teardown = dynamic_cast<QCPTeardown*>(&object))
        teardown->markRetired();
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
    retireOrDelete(take(), plot, ownerTeardown);
}
