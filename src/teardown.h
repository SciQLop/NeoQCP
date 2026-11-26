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

  Two answers meet in a setter, and their order is fixed. An argument the library cannot even read
  -- an unset or dead handle, an empty unique_ptr -- is misuse and is reported. Then either end's
  teardown is asked: a dying object neither takes nor is taken, so the call answers quietly and
  stores nothing. Only then run the checks that read the target's own state -- a cell already taken,
  an element of another plot, an axis that is not this rect's -- and those report, because a live
  target still has to refuse them.

  A plot is such an owner too: a call into a plot whose destructor has started answers quietly, and
  so does a removal asked of it then, take() included (see QCustomPlot::take).

  The question is asked through the three answers below, never written out by hand:
  tests/check-old-idioms.py refuses a dying check spelled outside this file and these helpers.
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

namespace qcp::detail
{
//! Whether either end of an attachment is on its way out. Rule B is symmetric: a dying object
//! neither takes nor is taken, so every setter that links two objects asks this before it stores
//! anything, and answers quietly.
template <typename T>
[[nodiscard]] bool goingAway(const T* object)
{
    return object && object->isBeingDestroyed();
}

template <typename First, typename Second>
[[nodiscard]] bool eitherDying(const First* first, const Second* second)
{
    return goingAway(first) || goingAway(second);
}

//! Whether \a object, or the area it draws in, is on its way out: an axis is no anchor once either
//! is going, because the area frees its axes and its systems together. The only spelling of that
//! pair of questions: a setter that asks one of them by hand is what the lint in
//! tests/check-old-idioms.py refuses.
template <typename T>
[[nodiscard]] bool goingAwayWithArea(const T* object)
{
    return goingAway(object) || (object && goingAway(object->area().get()));
}

//! The pointer, unless its object is on its way out: a part built from a dying owner is built free
//! of it instead of holding it.
template <typename T>
[[nodiscard]] T* liveOrNull(T* pointer)
{
    return pointer && pointer->isBeingDestroyed() ? nullptr : pointer;
}
} // namespace qcp::detail

#endif // QCP_TEARDOWN_H
