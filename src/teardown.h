#ifndef QCP_TEARDOWN_H
#define QCP_TEARDOWN_H

#include "global.h"

/*!
  The one answer every removal path asks while an object may be dying: is this object's destructor
  running?

  Rounds of fixes patched the symptom one class at a time: a slot a destructor runs asks the library
  to remove that same object, and the library freed it a second time. The rule is one instead: an
  object whose destructor has started is not removed again, and nothing is reported about it either.

  The answer must be true from the FIRST line of the most-derived destructor, because everything a
  destructor runs (a signal, a held report, an owner's callback) runs inside its body. A base class
  destructor is too late: the derived part is already gone by then. So a destructor that can run
  anything calls beginTeardown(this) before its first statement, and the test table in
  tests/auto/test-teardown proves each type needs nothing more.

  Leaving the QObject parent is part of that first line: a slot the destructor runs may delete the
  parent, whose own teardown would otherwise free this object a second time while its destructor is
  still running. A type covered by that table shares this flag: it does not keep one of its own.

  Two answers meet in a setter. An argument the library cannot use -- an unset or dead handle, an
  element of another plot, a taken cell -- is misuse and is reported, whether or not the target is
  dying: the explicit checks run first. The target's own teardown is asked after them, and answers
  quietly.

  take() is the one removal that still reports while the plot's own teardown runs: it hands the
  object out whole, which a dying plot cannot do, so the misuse is real and is reported (see
  QCustomPlot::take).
*/
class QCP_LIB_DECL QCPTeardown
{
public:
    QCPTeardown() = default;
    QCPTeardown(const QCPTeardown&) = delete;
    QCPTeardown& operator=(const QCPTeardown&) = delete;

    //! Whether this object's destructor has started. A removal asked for then is not a mistake: the
    //! object is on its way out, and freeing it again would free it twice.
    [[nodiscard]] bool isBeingDestroyed() const { return mBeingDestroyed; }

protected:
    //! Marks the start of this object's destructor and takes it out of its QObject parent. The
    //! first line of every destructor that can run user code: everything after it may run a slot
    //! that deletes the parent, which would free this object again.
    //!
    //! The object also stops emitting its own signals: a slot reached from its destructor cannot
    //! be told about a change it is already undoing. destroyed() is the exception: ~QObject sets
    //! blockSig back to 0 at its top, before it emits anything, so an owner still hears that the
    //! object is gone.
    void beginTeardown(QObject* self)
    {
        mBeingDestroyed = true;
        self->blockSignals(true);
        self->setParent(nullptr); // never null: every caller passes this, and the lint says so
    }

private:
    bool mBeingDestroyed = false;
};

#endif // QCP_TEARDOWN_H
