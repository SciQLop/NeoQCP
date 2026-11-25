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
  anything calls beginTeardown() before its first statement, and the test table in
  tests/auto/test-teardown proves each type needs nothing more.

  A type covered by that table shares this flag: it does not keep one of its own.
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
    //! Marks the start of this object's destructor. The first line of every destructor that can run
    //! user code.
    void beginTeardown() { mBeingDestroyed = true; }

private:
    bool mBeingDestroyed = false;
};

#endif // QCP_TEARDOWN_H
