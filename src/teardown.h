#ifndef QCP_TEARDOWN_H
#define QCP_TEARDOWN_H

#include "global.h"
#include "retire.h"

#include <QObject>
#include <QVarLengthArray>

#include <algorithm>
#include <atomic>
#include <type_traits>

class QCPTeardown;

namespace qcp::detail
{
//! Reports the plain delete of \a part when \a plot has an operation of the caller's open: a part
//! the caller could have removed with remove() or deleteLater() instead. Defined in retire.cpp,
//! which knows the plot: this header cannot include core.h. A part the library is freeing (another
//! part's cascade, a take, a refusing door) is not reported: see aPartIsDying.
QCP_LIB_DECL void reportAPlainDeleteInsideAnOperation(const QCPTeardown& part, QCustomPlot* plot);
//! Opens and closes the chain of parts dying on this thread (see QCPTeardown::beginTeardown). A part
//! freed while another part dies is that part's cascade: the library freeing what a destructor owns,
//! not the caller deleting inside an operation.
QCP_LIB_DECL void enterPartTeardown();
QCP_LIB_DECL void leavePartTeardown();
//! Whether a part's destructor is running on this thread right now, below this one.
//!
//! simplify: one thread-local count for both, because both mean the same thing to the report. It is
//! the whole story for the destructor chain; a delete the library runs outside one (the take inside
//! a removal, a refusing door) is bracketed by hand. Known ceiling: a part freed by Qt's ~QObject
//! child pass, after the part's own ~QCPTeardown left the chain, is not covered; it is a library
//! free too, but nothing raises the count then.
[[nodiscard]] QCP_LIB_DECL bool aPartIsDying();
} // namespace qcp::detail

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

  An owner that hands out parts (see QCPPartHandle) has a second window: the parts may go while the
  owner's QObject still exists. A class's members are freed right after its own destructor body,
  before the base class destructors run, and a QObject member among them (a graph's pipeline) can
  run a slot from its own destructor, after the parts it served are gone. The window is per class:
  the parts a class hands out belong to that class, and its destructor body declares them gone with
  beginPartsFreed<TheClass>() before the first of them is freed. A handle asks the level it was
  built on, so a graph's data source reads none in that window while the base class's selection
  decorator - freed later, by the base destructor - still answers there.

  The question is asked through the three answers below, never written out by hand:
  tests/check-old-idioms.py refuses a dying check spelled outside this file and these helpers.
*/
class QCP_LIB_DECL QCPTeardown
{
public:
    QCPTeardown() = default;
    virtual ~QCPTeardown();
    QCPTeardown(const QCPTeardown&) = delete;
    QCPTeardown& operator=(const QCPTeardown&) = delete;

    //! Whether this object's destructor has started. A removal asked for then is not a mistake: the
    //! object is on its way out, and freeing it again would free it twice.
    [[nodiscard]] bool isBeingDestroyed() const
    {
        return mBeingDestroyed.load(std::memory_order_relaxed);
    }

    //! Whether this object has been retired: taken out of its owner and handed to deleteLater.
    //! It still exists and a slot may run inside the operation that removed it, but nothing finds
    //! it again: every handle to it reads GoingAway (see qcp::detail::retire).
    [[nodiscard]] bool isRetired() const
    {
        return mRetired.load(std::memory_order_relaxed);
    }

    //! Whether \a Level has declared the parts it hands out gone (see beginPartsFreed). A part
    //! handle built on a \a Level owner reads this before anything else, so a window in which a part
    //! is freed while the owner still answers as its own type (a member, freed after the destructor
    //! body) reads as none. A level that declares nothing - every level before the object is dying -
    //! answers quickly, without reading the list.
    template <typename Level>
    [[nodiscard]] bool partsFreed() const
    {
        return std::find(mFreedLevels.cbegin(), mFreedLevels.cend(), &Level::staticMetaObject)
            != mFreedLevels.cend();
    }

    //! The plot this object belongs to, for the report beginTeardown makes: a plain delete inside a
    //! draw, hit test or layout pass of that plot is the caller's to avoid. Null for a part that
    //! never joined a plot, or whose class does not override this: a pipeline scheduler, an
    //! alignment group, a plottable group and a bars group (the last two hold a plot pointer but
    //! never answer with it). Such a part is never reported.
    [[nodiscard]] virtual QCustomPlot* teardownPlot() const { return nullptr; }

    //! Whether this object is one of the parts the plot hands out (a layer, a plottable, an item, an
    //! axis, a layout element), rather than a piece one of those owns (a label layer, a coordinate
    //! system, an anchor, a legend row's subject link). Only the former is the caller's to delete:
    //! the library creates and frees the latter itself, inside its own operations, so beginTeardown
    //! never reports those. A class that hands its objects to the caller overrides this.
    [[nodiscard]] virtual bool isAPlotPart() const { return false; }

protected:
    //! Stops what this object owns that can still run on its own after it leaves its owner: a
    //! debounce timer, a pipeline job waiting for a scheduler. retire() calls it once, before the
    //! deferred free; an override that has parts of its own calls the base class's too. A timer
    //! that was already running would otherwise fire on a retired object, and a job that lands
    //! later would install its result and emit (see QCPAsyncPipelineBase::retire).
    virtual void retireParts() { }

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
        // Only the first call reports and opens the chain: a class that calls this again from a base
        // destructor finds the object already dying, and its ~QCPTeardown leaves the chain once.
        // The report runs with the object already marked dying, because the misuse handler is user
        // code: it asks isBeingDestroyed() and must be told the truth. It runs before the chain
        // opens, so a part freed by another part's destructor still reads as that part's cascade.
        if (!mBeingDestroyed.exchange(true, std::memory_order_relaxed))
        {
            qcp::detail::reportAPlainDeleteInsideAnOperation(*this, teardownPlot());
            qcp::detail::enterPartTeardown();
        }
        self->blockSignals(true);
        self->setParent(nullptr); // never null: every caller passes this, and the lint says so
    }

    //! Declares the parts \a Level hands out gone, before the first of them is freed. A destructor
    //! whose class owns part members (a graph's caches, freed after its destructor body, before the
    //! pipeline member that can still run a slot) or frees a part in its body (an item's anchors, a
    //! colour map's data) calls this at that point: from there every part handle built on that
    //! level reads as none, quietly, instead of finding a freed part. The parts stay readable before
    //! the call, so a slot the destructor body runs still writes them normally.
    template <typename Level>
    void beginPartsFreed()
    {
        mFreedLevels.append(&Level::staticMetaObject);
    }

private:
    friend void qcp::detail::retire(std::unique_ptr<QObject> object, QCustomPlot* plot);
    friend void qcp::detail::markRetired(QObject& object);
    friend void qcp::detail::takeAndRetire(QObject* object,
                                           std::function<std::unique_ptr<QObject>()> take,
                                           QCustomPlot* plot, bool ownerTeardown);

    //! Marks this object retired, before qcp::detail::retire posts its deletion. A removal marks it
    //! first, because its leave path runs slots that must find it gone; retire() marks it again and
    //! completes the job.
    void markRetired() { mRetired.store(true, std::memory_order_relaxed); }

    // Atomic, relaxed: a scheduler another thread submits to asks this while its destructor runs.
    std::atomic<bool> mBeingDestroyed { false };
    // Atomic, relaxed: read by a handle from whichever thread held the owner when it was retired.
    std::atomic<bool> mRetired { false };
    // The classes whose parts are gone, in the order their destructors declared them: one entry per
    // level of the object's chain that hands parts out. A vector, so the list grows with the chain
    // instead of overrunning a fixed bound.
    QVarLengthArray<const QMetaObject*, 4> mFreedLevels;
};

namespace qcp::detail
{
//! Whether either end of an attachment is on its way out. Rule B is symmetric: a dying object
//! neither takes nor is taken, so every setter that links two objects asks this before it stores
//! anything, and answers quietly. A retired object counts: it has left the plot and is only waiting
//! for its deferred free, so nothing may attach to it or use it again.
template <typename T>
[[nodiscard]] bool goingAway(const T* object)
{
    if (!object)
        return false;
    if (object->isBeingDestroyed())
        return true;
    // The plot itself is no QCPTeardown: it never retires, it drains.
    if constexpr (requires { object->isRetired(); })
        return object->isRetired();
    return false;
}

//! The same question for a sender known only as a QObject (a queued emission's): the teardown part
//! answers when there is one, and a plain QObject is live. A retired sender's emission is dropped.
[[nodiscard]] inline bool goingAway(const QObject* object)
{
    const auto* const teardown = dynamic_cast<const QCPTeardown*>(object);
    return teardown != nullptr && goingAway(teardown);
}

//! Whether \a object has started its destructor, as opposed to being retired and only waiting for
//! its free: the question a teardown path asks before it frees something directly instead of
//! leaving it to the event loop.
template <typename T>
[[nodiscard]] bool destructorStarted(const T* object)
{
    return object && object->isBeingDestroyed();
}

template <typename First, typename Second>
[[nodiscard]] bool eitherDying(const First* first, const Second* second)
{
    return goingAway(first) || goingAway(second);
}

//! Whether \a object, which no longer answers as its own type, is really tearing down. While a base
//! destructor runs the object is no longer the class it was, but it is not destroyed either
//! (class.cdtor/6): QObject, a base of the class whose destructor runs, is still there, so the
//! dynamic cast reaches the QCPTeardown part. Null means only the QObject level is left, which is
//! the last window of a teardown.
[[nodiscard]] inline bool tearingDownAcrossABase(const QObject* object)
{
    const auto* const teardown = dynamic_cast<const QCPTeardown*>(object);
    return teardown == nullptr || teardown->isBeingDestroyed();
}

//! Whether \a object, or the area it draws in, is on its way out: an axis is no anchor once either
//! is going, because the area frees its axes and its systems together. The only spelling of that
//! pair of questions: a setter that asks one of them by hand is what the lint in
//! tests/check-old-idioms.py refuses.
template <typename T>
[[nodiscard]] bool goingAwayWithArea(const T* object)
{
    if (goingAway(object))
        return true;
    if (!object)
        return false;
    // The area it names, live or on its way out: an area that left the plot answers nothing through
    // a handle any more, and one only waiting for its free is gone all the same.
    const auto area = object->area();
    if (area.isUnset())
        return false;
    const auto* const teardown = dynamic_cast<const QCPTeardown*>(area.object());
    return !teardown || goingAway(teardown);
}

//! The pointer, unless its object is on its way out: a part built from a dying owner is built free
//! of it instead of holding it.
template <typename T>
[[nodiscard]] T* liveOrNull(T* pointer)
{
    return pointer && pointer->isBeingDestroyed() ? nullptr : pointer;
}

//! Deletes \a pointer unless its object has already begun to go: a destructor runs once, so a
//! second delete would pull the same object down over itself. The one spelling of that deletion: a
//! caller that hands an object back while it tears down asks this, not its own check.
template <typename T>
void deleteUnlessDying(T* pointer)
{
    if (pointer && !pointer->isBeingDestroyed())
        delete pointer;
}

//! Whether \a owner has declared the parts it hands out gone. The one spelling of that question: a
//! part handle asks it before reading anything from the owner, so no downcast lands on a half-torn
//! object. The level asked is the handle's own owner type, which is the class the part belongs to.
//! An owner that is no QCPTeardown cannot free a part before its destructor ends and answers false.
template <typename Owner>
[[nodiscard]] bool partsFreed(const Owner& owner)
{
    if constexpr (std::is_base_of_v<QCPTeardown, Owner>)
        return owner.template partsFreed<Owner>();
    else
        return false;
}
} // namespace qcp::detail

#endif // QCP_TEARDOWN_H
