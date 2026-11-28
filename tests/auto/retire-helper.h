#ifndef NEOQCP_TEST_RETIRE_HELPER_H
#define NEOQCP_TEST_RETIRE_HELPER_H

#include <QCoreApplication>
#include <QEvent>

//! Runs the deletes Qt posted for later. Plain processEvents() does not deliver a DeferredDelete
//! posted outside an event loop (Qt 6 keeps it for the loop level that posted it), so a test that
//! wants the object gone at the end of the test asks here.
inline void runDeferredDeletes()
{
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

#endif // NEOQCP_TEST_RETIRE_HELPER_H
