#ifndef QCP_HANDLE_H
#define QCP_HANDLE_H

#include "misuse.h"
#include "teardown.h"
#include <QDebug>
#include <QHashFunctions>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <concepts>
#include <cstddef>
#include <functional>
#include <source_location>
#include <type_traits>
#include <utility>

class QCPItem;
class QCPPlottable;
class QCPAxis;
class QCPBarsGroup;
class QCPLayer;
class QCPLayoutElement;
class QCPPlottableGroup;

template <typename>
class QCPHandle;

namespace qcp::detail
{
// The owner of each family removes its member: a plottable, an item or a group unlists itself
// when it is deleted, an axis asks its rect, a layer asks its plot (which keeps
// one), a layout element leaves its layout first. Defined in core.cpp.
QCP_LIB_DECL void removeObject(QCPPlottable& plottable);
QCP_LIB_DECL void removeObject(QCPItem& item);
QCP_LIB_DECL void removeObject(QCPAxis& axis);
QCP_LIB_DECL void removeObject(QCPLayer& layer);
QCP_LIB_DECL void removeObject(QCPLayoutElement& element);
QCP_LIB_DECL void removeObject(QCPBarsGroup& group);
QCP_LIB_DECL void removeObject(QCPPlottableGroup& group);

} // namespace qcp::detail

namespace qcp
{
// A handle removes only what its owner knows how to remove. A widget (the plot itself) is not one
// of them: close the window or call deleteLater().
template <typename T>
concept Removable = requires(T& object) { detail::removeObject(object); };

namespace detail
{
    //! \a object as a \a T, or null once it no longer answers as one. A class that carries Q_OBJECT
    //! answers through its meta-object, so the cast runs only once that check passed; a user
    //! subclass without the macro (a QCPGraph subclass, say) answers through its RTTI instead,
    //! because the meta-object it inherits cannot tell it from its base.
    template <typename T>
    [[nodiscard]] T* typedObject(QObject* object)
    {
        if (!object)
            return nullptr;
        if constexpr (QtPrivate::HasQ_OBJECT_Macro<T>::Value)
            return qobject_cast<T*>(object);
        else
            return dynamic_cast<T*>(object);
    }
    //! Whether \a object - which still answers as \a T - has started its teardown. A type that is
    //! no QCPTeardown cannot say, and is taken as live.
    template <typename T>
    [[nodiscard]] bool tearingDown(const T* object)
    {
        if constexpr (std::is_base_of_v<QCPTeardown, T>)
        {
            if (object->isRetired())
                return true;
            return object->isBeingDestroyed();
        }
        else
            return false;
    }

    //! Whether \a object answers as something less than \a T because a base destructor is running,
    //! rather than because the handle was given the wrong type. Two answers are needed, and the
    //! second one is what tells a dying object from a live one of a base class: the meta-object
    //! still names \a T or one of its bases in that window, and the object really is tearing down.
    //! While a base destructor runs the object is no \a T any more, but it is not destroyed either
    //! (class.cdtor/6): QObject, a base of the class whose destructor runs, is still there, so the
    //! dynamic cast below reaches the QCPTeardown part of it. An object that is down to its QObject
    //! part has no QCPTeardown left, and is taken as dying too. A class without Q_OBJECT says
    //! nothing through its meta-object; its RTTI has already shown that it left \a T, and the same
    //! teardown test decides.
    template <typename T>
    [[nodiscard]] bool dyingAsABase(const QObject* object)
    {
        if constexpr (QtPrivate::HasQ_OBJECT_Macro<T>::Value)
        {
            if (!T::staticMetaObject.inherits(object->metaObject()))
                return false;
        }
        return tearingDownAcrossABase(object);
    }
} // namespace detail

//! The four answers a handle read can give; see QCPHandle::read().
enum class HandleState
{
    Live,      //!< names a \a T the caller may use now
    Unset,     //!< names nothing on purpose (a `nullptr`, a default handle)
    Gone,      //!< named an object that is deleted, or never was a \a T: misuse
    GoingAway, //!< the object still exists but is tearing down: Rule B, quiet
};

//! What one read of a handle found. The live object is reachable only through live(), which is
//! non-null exactly when the handle names a live T: no caller can "go on" holding a null.
template <typename T>
class [[nodiscard]] HandleRead
{
public:
    [[nodiscard]] T* live() const noexcept { return mLive; } // non-null iff Live

    [[nodiscard]] HandleState state() const noexcept { return mState; }

    [[nodiscard]] bool isUnset() const noexcept { return mState == HandleState::Unset; }

    //! The setter must stop: the object is going away (quiet, Rule B) or was lost (already
    //! reported when the caller gave a message). A setter that accepts "unset" as "detach" asks
    //! this first, then treats live() == nullptr as the detach.
    [[nodiscard]] bool refused() const noexcept
    {
        return mState == HandleState::GoingAway || mState == HandleState::Gone;
    }

private:
    template <typename>
    friend class ::QCPHandle;

    HandleRead(T* live, HandleState state) : mLive(live), mState(state) { }

    T* mLive = nullptr;
    HandleState mState = HandleState::Unset;
};
} // namespace qcp

class TestHandle;

/*! A weak reference to an object the library owns, T being the type it is read as.

  **One invariant.** Whenever the typed accessor can answer null, the caller learns which of four
  things happened before it can reach the object: the handle names a live \a T, the object is
  going away (its destructor started or it has left \a T: the quiet answer of Rule B, see
  teardown.h), it named an object that is deleted or was never a \a T, or it names nothing on
  purpose. state() names all four, and read() is the one gate every setter uses: its live() is the
  object, non-null exactly for the first case, so no caller can go on holding a null.

  get() is the silent query, and operator bool() agrees with it: both answer only while \a T can
  be used. A handle that names nothing on purpose is isUnset(); operator== against nullptr asks
  the same liveness question as get(). Whether an object is named at all, a dying one included, is
  identity: object() and names(). A setter that
  would link to an object takes read() instead: it reports what the caller did wrong, stays quiet
  for a dying object, and hands out the live \a T through live().
*/

template <typename T>
class QCPHandle
{
public:
    // What qcp::pointers() turns a list of these back into; a fluent handle is one of these.
    using Object = T;

    QCPHandle() = default;

    // Take a handle while its object is alive: this ctor reads the object to reach its
    // weak-reference block, so a pointer the plot already deleted is a use-after-free. A handle for
    // an object that may go away first is a getter's job.
    explicit QCPHandle(T* object)
        : mObject(object), mOnPurpose(object == nullptr),
          mIdentity(static_cast<const QObject*>(object))
    {
        requireQObject();
    }

    // `QCPHandle<T> h = nullptr;` copy-initialises, like a QPointer (Opus M-2).
    QCPHandle(std::nullptr_t) : mObject(nullptr) { requireQObject(); }

    // A handle of a derived class makes a handle of a base one. The object is carried untyped: an
    // upcast never loses an object that still exists, so a dying object keeps its identity (and
    // its quiet answer) through the conversion.
    template <typename U>
        requires std::derived_from<U, T>
    QCPHandle(const QCPHandle<U>& other)
        : mObject(other.object()), mOnPurpose(other.isUnset()), mIdentity(other.mIdentity)
    {
    }

    // A handle converts implicitly to T*, like QPointer: 2.x code keeps compiling, and
    // QObject::connect(h, ...) reaches the object. It is null when the object is gone, so a handle
    // never hands out a dangling pointer; a raw pointer kept beside it can still dangle. `delete h`
    // therefore compiles through this conversion and bypasses remove().
    operator T*() const noexcept { return get(); }

    //! Whether this handle names a live \a T: it agrees with get(), so `if (h) h->...` never
    //! reaches null. A dying object answers false here and true to objectIsGoingAway(); the quiet
    //! question a setter asks before reporting anything is read()'s.
    explicit operator bool() const { return get() != nullptr; }

    //! Whether this handle names nothing on purpose (a `nullptr`, a default one) rather than having
    //! lost its object: a setter that takes "unset" for an answer tells the two apart here, so a
    //! handle whose object was deleted still gets its one misuse report.
    [[nodiscard]] bool isUnset() const noexcept { return mObject.isNull() && mOnPurpose; }

    //! Whether this handle names \a object. Identity for a named object, and only a handle that
    //! names nothing on purpose names a null pointer: a member that lost its object and one that
    //! was cleared to none are different answers, and a setter comparing its stored member to the
    //! value it is given lets a cleared one through (the member that lost its object stays dead
    //! instead of being set again).
    [[nodiscard]] bool names(const T* object) const
    {
        // Identity, not liveness: the question every caller here asks is whether this handle already
        // names that object, on its way out included. get() and the nullptr comparisons ask the
        // other question, whether the object is still live.
        return object ? mObject.data() == static_cast<const QObject*>(object) : isUnset();
    }

    // QPointer's assignment. A raw pointer, nullptr, 0 and {} all take this operator: without a
    // separate nullptr_t overload the null spellings are not ambiguous (opencode I-2).
    QCPHandle& operator=(T* object)
    {
        mObject = object;
        mOnPurpose = object == nullptr;
        mIdentity = static_cast<const QObject*>(object);
        return *this;
    }

    // A derived handle assigns to a base one (Opus I1). A base handle does not assign to a derived
    // one: the constraint only goes up the hierarchy, like the converting constructor.
    template <typename U>
        requires std::derived_from<U, T>
    QCPHandle& operator=(const QCPHandle<U>& other)
    {
        mObject = other.object();
        mOnPurpose = other.isUnset();
        mIdentity = other.mIdentity;
        return *this;
    }

    [[nodiscard]] T* get() const
    {
        requireQObject();
        T* const typed = qcp::detail::typedObject<T>(mObject.data());
        // A live \a T, and nothing else: an object that left the plot, or started its destructor,
        // answers through no handle any more. It is still there until the event loop frees it,
        // which is what state() tells apart; a teardown path that must reach it asks object() or
        // the raw pointer it already held.
        return typed && !qcp::detail::tearingDown(typed) ? typed : nullptr;
    }

    //! The object untyped, as every teardown path reads it: a handle asked about a target that may
    //! be gone asks this first, so no downcast lands on an object that has left its own type.
    [[nodiscard]] QObject* object() const noexcept { return mObject.data(); }

    //! The address this handle was made for, kept even after that object was freed: the key QSet
    //! and std::unordered_set hash, so a key outlives its object. Never dereference it, and never
    //! compare it with a pointer: the address may name another object by now, which is why
    //! operator== also asks whether both handles have lost their object.
    [[nodiscard]] const QObject* identity() const noexcept { return mIdentity; }

    //! Which of the four states this handle is in. The silent question behind read(): a setter
    //! that must tell "unset means detach" from "dying means keep" asks this, everything else uses
    //! read().
    [[nodiscard]] qcp::HandleState state() const
    {
        requireQObject();
        const QObject* const object = mObject.data();
        if (!object)
            return mOnPurpose ? qcp::HandleState::Unset : qcp::HandleState::Gone;
        if (const T* const typed = qcp::detail::typedObject<T>(mObject.data()))
            return qcp::detail::tearingDown(typed) ? qcp::HandleState::GoingAway
                                                   : qcp::HandleState::Live;
        return qcp::detail::dyingAsABase<T>(object) ? qcp::HandleState::GoingAway
                                                    : qcp::HandleState::Gone;
    }

    /*! The one gate a setter uses. Its live() is the live \a T when there is one, and null
      otherwise: no caller can go on with a null. An unset handle is reported with \a ifUnset -
      unless that is null, which says the caller takes "unset" for an answer - and a lost object
      with \a ifGone (null to stay quiet, for a documented no-op). A dying object answers quietly
      and stores nothing (Rule B). The report names the caller's function, \a where, so a misuse
      points at the setter and not at this helper.
    */
    [[nodiscard]] qcp::HandleRead<T> read(
        const char* ifUnset, const char* ifGone,
        std::source_location where = std::source_location::current()) const
    {
        const qcp::HandleState found = state();
        switch (found)
        {
        case qcp::HandleState::Live:
            break;
        case qcp::HandleState::Unset:
            if (ifUnset)
                qcp::reportMisuse(where.function_name(), ifUnset);
            break;
        case qcp::HandleState::Gone:
            if (ifGone)
                qcp::reportMisuse(where.function_name(), ifGone);
            break;
        case qcp::HandleState::GoingAway:
            break;
        }
        return qcp::HandleRead<T>(found == qcp::HandleState::Live ? get() : nullptr, found);
    }

    //! Whether the object still exists and is tearing down: its destructor has started, or it has
    //! already left \a T (a base destructor is running). A setter that would link to it refuses
    //! quietly then (Rule B), and nothing is stored.
    [[nodiscard]] bool objectIsGoingAway() const { return state() == qcp::HandleState::GoingAway; }

    T* operator->() const
    {
        // A call is answered for as long as the object still is a \a T: a destructor that has
        // started leaves its setters to answer the call quietly, and teardown code reaches a dying
        // object through children it walks. Once the object has left \a T there is no \a T to call:
        // the quiet form is the fluent setter (handle-ops.h), which returns the handle without
        // calling. Every other answer is fatal, and never a null pointer to call through: the case
        // is asked below, so the report names what the caller did.
        // A dying object answers: teardown code calls through a handle to reach an object that is
        // going, which is what its setters are for. get(), the live question, says nothing about
        // it, so the object is named here directly.
        if (T* const typed = qcp::detail::typedObject<T>(mObject.data()))
            return typed;
        // The object is still there, but no \a T: a destructor of a class derived from \a T has
        // reached a base of it. It is not deleted, it has left its type.
        if (!mObject.isNull())
        {
            QCP_CHECK(false,
                      "call through a handle whose object has left its type: it is being destroyed");
            qFatal("NeoQCP: call through a handle whose object has left its type: it is being "
                   "destroyed");
        }
        if (isUnset())
        {
            QCP_CHECK(false, "call through a handle that names nothing");
            qFatal("NeoQCP: call through a handle that names nothing");
        }
        QCP_CHECK(false, "call through a handle whose object was deleted");
        qFatal("NeoQCP: call through a handle whose object was deleted");
    }

    //! A cast carries the object untyped, like the converting constructor: a dying object keeps its
    //! identity and its quiet answer, a cast that does not fit names no \a U (it answers null, and
    //! a use of it is reported like a dead handle's), and a handle whose object was deleted stays
    //! "not unset".
    template <typename U>
    [[nodiscard]] QCPHandle<U> as() const
    {
        QCPHandle<U> cast;
        cast.mObject = mObject;
        cast.mOnPurpose = mOnPurpose;
        cast.mIdentity = mIdentity;
        return cast;
    }

    /*! Removes the object the way its owner does: a plottable, an item or a group
      unlists itself when deleted, an axis goes through QCPAxisRect::removeAxis, a layer through
      QCustomPlot::removeLayer (the plot's last layer is refused with one misuse and stays), an
      area's own inset layout through its area (its remove() is refused with one misuse, the layout
      left in place), a layout element is taken out of its layout before it is deleted. A widget is
      not removable: QCPHandle<QCustomPlot> has no remove(), close the window or call
      deleteLater(). A dead handle makes it a no-op.
    */
    void remove() const
        requires qcp::Removable<T>
    {
        if (T* const object = read(nullptr, nullptr).live())
            qcp::detail::removeObject(*object);
    }

    // One rule per spelling. Liveness: operator bool, get(), operator T* and the nullptr comparisons
    // below, which all answer "names a live T". Identity: object(), names(), operator==(U*) and the
    // handle comparison below, which answer "names that object", retired included.
    // A key for the object it was made for, and one while that object is on its way out or gone: the
    // stored address, plus whether both handles still have their object. The second half is what
    // keeps a freed key from matching a live handle to a new object at the reused address, while
    // the freed key is still found by the dead handle that names it. Liveness is asked with get().
    // Its limit: once both objects are gone, two keys for one reused address are equal, and no live
    // object is left to tell them apart.
    friend bool operator==(const QCPHandle& a, const QCPHandle& b)
    {
        return a.mIdentity == b.mIdentity && a.mObject.isNull() == b.mObject.isNull();
    }

    // A handle still compares against nullptr and 0 without ambiguity: these overloads are exact
    // matches and beat the pointer comparison, which needs the handle's pointer conversion. They
    // answer what operator bool answers.
    friend bool operator==(const QCPHandle& a, std::nullptr_t) { return a.get() == nullptr; }

    friend bool operator==(std::nullptr_t, const QCPHandle& b) { return b.get() == nullptr; }

    // A raw pointer to T or a subclass, const or not. It compares identity, like the handle
    // comparison above: a raw pointer is what code holding one asks about, retired included, and it
    // agrees with object() == b. GCC and Clang reach the built-in pointer comparison through
    // operator T*, MSVC does not when the pointer is to a const subclass
    // (`area() == this` in a const QCPAxisRect method). U* rather than const U*: an exact match
    // that beats the built-in for a plain T* too, where const U* would be ambiguous with it.
    template <typename U>
        requires std::derived_from<std::remove_cv_t<U>, T>
    friend bool operator==(const QCPHandle& a, U* b)
    {
        return a.mObject.data() == static_cast<const QObject*>(b);
    }

private:
    friend class ::TestHandle;
    template <typename>
    friend class QCPHandle;

    static void requireQObject()
    {
        static_assert(std::derived_from<T, QObject>, "QCPHandle<T> needs T derived from QObject");
    }

    // Stored untyped, so every reader can ask the object itself before naming a type it may have
    // left: a QPointer<T> would downcast on its own data() while the object is tearing down.
    QPointer<QObject> mObject;
    // Set when the handle was given nothing on purpose; an object that dies afterwards leaves it
    // false, which is how isUnset() tells the two apart.
    bool mOnPurpose = true;
    // The address mObject was given, kept past its death: never dereferenced, only hashed and
    // compared together with whether the object is still there. Captured at every construction and
    // assignment, including as<U>() and the converting constructor, so every spelling of a handle
    // for one object carries one identity.
    const QObject* mIdentity = nullptr;
};

namespace qcp
{
namespace detail
{
    // What a handle in a list hands out: the object of a QCPHandle, the part of a part handle.
    template <typename H, typename = void>
    struct Handled
    {
        using type = typename H::Object;
    };

    template <typename H>
    struct Handled<H, std::void_t<typename H::PartType>>
    {
        using type = typename H::PartType;
    };
} // namespace detail

// The raw paths that still read a list of pointers take a list of handles through this: a list of
// fluent handles or of part handles as well.
template <typename H>
QList<typename detail::Handled<H>::type*> pointers(const QList<H>& handles)
{
    // An empty list stays unallocated: reserve(0) would allocate a header on every call.
    if (handles.isEmpty())
        return { };
    QList<typename detail::Handled<H>::type*> result;
    result.reserve(handles.size());
    for (const H& handle : handles)
        result.append(handle.get());
    return result;
}
} // namespace qcp

// A handle hashes as the address it was made for, so QSet<QCPHandle<T>> and std::unordered_set
// work: a key keeps its hash when its object is retired or freed, so the set that holds it still
// finds it, and operator== keeps a new object at that address from matching.
template <typename T>
[[nodiscard]] size_t qHash(const QCPHandle<T>& handle, size_t seed = 0) noexcept
{
    return qHash(handle.identity(), seed);
}

namespace std
{
template <typename T>
struct hash<QCPHandle<T>>
{
    size_t operator()(const QCPHandle<T>& handle) const noexcept
    {
        // The address it was made for, as operator== compares, so a key outlives its object.
        return hash<const QObject*> { }(handle.identity());
    }
};
} // namespace std

template <typename T>
QDebug operator<<(QDebug debug, const QCPHandle<T>& handle)
{
    const QDebugStateSaver saver(debug);
    debug.nospace() << "QCPHandle(" << handle.get() << ')';
    return debug;
}

/*!
  The handle of a part that is not a QObject: \a Owner is the object that owns the part, \a Part is
  what the getter hands out (an item position, a colour map data, a data source, ...). The owner is
  watched, so a handle whose owner was deleted reads nothing: every access reports one misuse and
  returns a default, exactly as a dead QCPHandle does. A part that is a QObject gets a QCPHandle.

  \a Owner is the class the part belongs to, which is also the class the part's destructor declares
  freed (QCPTeardown::beginPartsFreed). The handle asks that level, so a graph's data source reads
  none once ~QCPGraph's body ends, while the plottable's selection decorator - freed later, by the
  base class - still answers in that same window.
*/
template <typename Owner, typename Part>
class QCPPartHandle
{
public:
    //! An owner that is a QObject subclass without Q_OBJECT could not say which type still answers
    //! for its parts, which is the rule the handle reads before every access: refuse it here.
    static_assert(QtPrivate::HasQ_OBJECT_Macro<Owner>::Value,
                  "a part handle's owner must carry Q_OBJECT");

    using OwnerType = Owner;
    using PartType = Part;

    //! Where a part that its owner replaces is found again, on every access.
    using Resolver = Part* (*)(const Owner&);

    QCPPartHandle() = default;

    QCPPartHandle(Owner* owner, Part* part) : mObject(owner), mPart(part), mBound(owner != nullptr)
    {
    }

    QCPPartHandle(Owner* owner, std::nullptr_t) : mObject(owner), mBound(owner != nullptr) { }

    QCPPartHandle(Owner* owner, Resolver resolve)
            : mObject(owner), mResolve(resolve), mBound(owner != nullptr)
    {
    }

    //! The same owner's part seen as a base part, a position as an anchor. It keeps the owner
    //! watch and the binding, so a dead position stays a refused handle rather than a none. A
    //! resolver answers with the derived part type, so only a handle on a fixed part converts.
    template <typename OtherPart>
        requires std::derived_from<OtherPart, Part>
    QCPPartHandle(const QCPPartHandle<Owner, OtherPart>& other)
            : mObject(other.mObject), mPart(other.mPart), mBound(other.mBound)
    {
    }

    //! The part, or null once its owner is gone or hands out none. A query: it reports nothing, as
    //! QCPHandle::get(). A handle built on a resolver asks the owner again on every call.
    [[nodiscard]] Part* get() const
    {
        if (const Owner* const owner = liveOwner())
            return mResolve ? mResolve(*owner) : mPart;
        return nullptr;
    }

    //! The owning object, null on a default handle, once it no longer answers as its own type (it
    //! is down to a base destructor), once it has declared its parts freed (a member-phase
    //! window: the part is gone, the owner still exists), or once it was removed.
    [[nodiscard]] Owner* owner() const { return liveOwner(); }

    //! True when the owner still exists but is tearing its parts down: what it hands out is gone.
    [[nodiscard]] bool ownerIsGoingAway() const
    {
        const QObject* const object = mObject.data();
        if (!object)
            return false;
        if (!answersAsOwner(*object))
            return true;
        return qcp::detail::partsFreed(*static_cast<const Owner*>(object));
    }

    //! True once the handle was built on an owner, living or not. An empty handle built on nothing
    //! means "none"; one built on an owner that has no such part is a refusal.
    [[nodiscard]] bool isBoundToAnOwner() const noexcept { return mBound; }

    explicit operator bool() const { return get() != nullptr; }

    //! Like QCPHandle's: a call through a handle whose part is gone is a fatal misuse.
    Part* operator->() const
    {
        if (Part* part = get())
            return part;
        qcp::reportMisuse(Q_FUNC_INFO, misuseText());
        qFatal("NeoQCP: %s", misuseText());
        return nullptr;
    }

    // Every spelling of a part handle answers liveness: a part has no identity of its own once its
    // owner stops handing it out, and owner() is what names the object.
    friend bool operator==(const QCPPartHandle& a, const QCPPartHandle& b)
    {
        return a.get() == b.get();
    }

    friend bool operator==(const QCPPartHandle& a, const Part* part) { return a.get() == part; }

    friend bool operator==(const Part* part, const QCPPartHandle& b) { return part == b.get(); }

    friend bool operator==(const QCPPartHandle& a, std::nullptr_t) { return a.get() == nullptr; }

    friend bool operator==(std::nullptr_t, const QCPPartHandle& b) { return b.get() == nullptr; }

protected:
    friend class ::TestHandle;
    template <typename, typename>
    friend class QCPPartHandle;

    //! One misuse report naming the caller: the default argument reads the call site, so what is
    //! reported is the setter the user called rather than this function.
    void refuse(std::source_location where = std::source_location::current()) const
    {
        qcp::reportMisuse(where.function_name(), misuseText());
    }

    // Runs \a change on the part while the owner hands one out; otherwise one misuse report and
    // nothing. \a where defaults to the setter that calls it, so a refusal names the user's call.
    template <typename Change>
    void change(Change&& change, std::source_location where = std::source_location::current()) const
    {
        if (Part* part = get())
        {
            const qcp::MisuseSite site(where);
            change(*part);
            return;
        }
        qcp::reportMisuse(where.function_name(), misuseText());
    }

    // Reads the part while the owner hands one out; otherwise one misuse report and \a fallback.
    template <typename Fallback, typename Read>
    auto read(Fallback&& fallback, Read&& read,
              std::source_location where = std::source_location::current()) const
    {
        if (Part* part = get())
            return read(*part);
        qcp::reportMisuse(where.function_name(), misuseText());
        return static_cast<Fallback&&>(fallback);
    }

private:
    //! The part a handle built on a fixed part names, without the owner check. The owner's own
    //! per-frame code reads its parts this way: the owner is alive while its code runs (R-6).
    [[nodiscard]] Part* rawPart() const { return mPart; }
    friend Owner;

    //! The owner answers for its parts while its meta-object is still an \a Owner's: a base
    //! destructor reports the base, so the members a resolver reads are already gone. The cast runs
    //! only once that holds, so no downcast ever lands on a half-destroyed object.
    [[nodiscard]] static bool answersAsOwner(const QObject& object)
    {
        return object.metaObject()->inherits(&Owner::staticMetaObject);
    }

    //! The owner while it answers for its parts, null otherwise. \a Owner carries Q_OBJECT: without
    //! it the owner could not say which type still answers, which is the point of the rule.
    [[nodiscard]] Owner* liveOwner() const
    {
        QObject* const object = mObject.data();
        if (!object || !answersAsOwner(*object))
            return nullptr;
        const Owner* const owner = static_cast<const Owner*>(object);
        if (qcp::detail::partsFreed(*owner) || isRetired(*owner))
            return nullptr;
        return const_cast<Owner*>(owner);
    }

    //! A removed owner still exists until the event loop frees it, but nothing finds it again: its
    //! own handle reads none at once, so its parts do too. An owner that never retires is live.
    [[nodiscard]] static bool isRetired(const Owner& owner)
    {
        if constexpr (requires { owner.isRetired(); })
            return owner.isRetired();
        else
            return false;
    }

    [[nodiscard]] const char* misuseText() const
    {
        const QObject* const object = mObject.data();
        if (!object)
            return "access through a part handle whose owner was deleted";
        if (!answersAsOwner(*object) || qcp::detail::partsFreed(*static_cast<const Owner*>(object)))
            return "access through a part handle whose owner is tearing its parts down";
        if (isRetired(*static_cast<const Owner*>(object)))
            return "access through a part handle whose owner was removed";
        return "access through a part handle whose owner has no such part";
    }

    QPointer<QObject> mObject;
    Part* mPart = nullptr;
    Resolver mResolve = nullptr;
    bool mBound = false;
};

// A part handle hashes as the part it hands out, so QSet and std::unordered_set work as they do
// for QCPHandle. The part is not fixed for the life of the owner: a colour map's setData() installs
// a new one, so a handle already in a QSet sits under a stale hash and must be removed or rehashed
// after the part it follows is replaced.
template <typename Owner, typename Part>
[[nodiscard]] size_t qHash(const QCPPartHandle<Owner, Part>& handle, size_t seed = 0)
{
    return qHash(handle.get(), seed);
}

namespace std
{
template <typename Owner, typename Part>
struct hash<QCPPartHandle<Owner, Part>>
{
    size_t operator()(const QCPPartHandle<Owner, Part>& handle) const noexcept
    {
        return hash<Part*> { }(handle.get());
    }
};
} // namespace std

template <typename Owner, typename Part>
QDebug operator<<(QDebug debug, const QCPPartHandle<Owner, Part>& handle)
{
    const QDebugStateSaver saver(debug);
    debug.nospace() << "QCPPartHandle(" << handle.get() << ')';
    return debug;
}

#endif // QCP_HANDLE_H
