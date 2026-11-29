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
        teardown->markRetired();
    object->blockSignals(true);
    if (plot)
        plot->rememberRetired(object.get());
    object.release()->deleteLater();
}

void qcp::detail::retireOrDelete(std::unique_ptr<QObject> object, QCustomPlot* plot,
                                 bool ownerTeardown)
{
    if (!object)
        return;
    if (ownerTeardown || qcp::detail::destructorStarted(plot))
    {
        object.reset();
        return;
    }
    retire(std::move(object), plot);
}
