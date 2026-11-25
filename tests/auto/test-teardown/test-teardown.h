#ifndef NEOQCP_TEST_TEARDOWN_H
#define NEOQCP_TEST_TEARDOWN_H

#include <QtTest/QtTest>

#include <functional>

#include "qcustomplot.h"

//! The slot the table's per-signal connections run. A Q_OBJECT, so moc gives the QMetaMethod that
//! QObject::connect(sender, signal, receiver, method) needs to reach one signal at a time: Qt has
//! no functor form for a signal named by its QMetaMethod.
class TeardownRelay : public QObject
{
    Q_OBJECT

public:
    explicit TeardownRelay(QObject* parent = nullptr) : QObject(parent) { }

    std::function<void()> ask;
    bool* delivered = nullptr;
    //! Set when the object is gone. A report the library holds past a removal arrives then, and a
    //! dead handle is by design (the review's M4): the slot records and asks nothing.
    const QPointer<QObject>* alive = nullptr;

public slots:

    //! A signal that reaches a slot while the object still exists: it asks for the removal again.
    void askAgain()
    {
        if (delivered)
            *delivered = true;
        if (ask && alive && !alive->isNull())
            ask();
    }

    //! destroyed(): the object's own parts are already gone, so there is nothing left to name.
    void noteOnly()
    {
        if (delivered)
            *delivered = true;
    }
};

// One row per concrete type the user can make: while its destruction runs, a slot asks the library
// to remove it again, through every public path. Nothing may be reported, and the owner must stay
// consistent. The table lives in test-teardown.cpp.
class TestTeardown : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void aRemovalAskedForWhileTheObjectDiesIsQuiet_data();
    void aRemovalAskedForWhileTheObjectDiesIsQuiet();
};

#endif // NEOQCP_TEST_TEARDOWN_H
