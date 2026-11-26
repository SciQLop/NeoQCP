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
#include <type_traits>
#include <utility>

class QCPItem;
class QCPPlottable;
class QCPAxis;
class QCPBarsGroup;
class QCPLayer;
class QCPLayoutElement;
class QCPPlottableGroup;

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

//! Whether an owner frees parts it hands out before its own destructor ends, while its QObject
//! still exists. That is narrower than "the owner's destructor started": most owners keep their
//! parts until their destructor body ends, and a slot run from there (a group's membersChanged, a
//! plot's plottableDestroyed) still reads and writes them normally. The base class rule - a handle
//! asks only while the owner's meta-object is still the owner's - covers every other window. An
//! owner answers true here only when it frees a part before the reports that follow, which is
//! QCPItem's anchors: the item still exists, its parts do not, so the item declares that window.
template <typename Owner>
struct PartsFreedEarly
{
    [[nodiscard]] static bool freed(const Owner&) { return false; }
};

} // namespace qcp::detail

namespace qcp
{
// A handle removes only what its owner knows how to remove. A widget (the plot itself) is not one
// of them: close the window or call deleteLater().
template <typename T>
concept Removable = requires(T& object) { detail::removeObject(object); };
} // namespace qcp

class TestHandle;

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
    explicit QCPHandle(T* object) : mObject(object), mOnPurpose(object == nullptr)
    {
        requireQObject();
    }

    // `QCPHandle<T> h = nullptr;` copy-initialises, like a QPointer (Opus M-2).
    QCPHandle(std::nullptr_t) : mObject(nullptr) { requireQObject(); }

    // A handle of a derived class makes a handle of a base one. K11: the other specialization is
    // read through its public get().
    template <typename U>
        requires std::derived_from<U, T>
    QCPHandle(const QCPHandle<U>& other) : mObject(other.get()), mOnPurpose(other.isUnset())
    {
    }

    // A handle converts implicitly to T*, like QPointer: 2.x code keeps compiling, and
    // QObject::connect(h, ...) reaches the object. It is null when the object is gone, so a handle
    // never hands out a dangling pointer; a raw pointer kept beside it can still dangle. `delete h`
    // therefore compiles through this conversion and bypasses remove().
    operator T*() const noexcept { return mObject.data(); }

    explicit operator bool() const { return !mObject.isNull(); }

    //! Whether this handle names nothing on purpose (a `nullptr`, a default one) rather than having
    //! lost its object: a setter that takes "unset" for an answer tells the two apart here, so a
    //! handle whose object was deleted still gets its one misuse report.
    [[nodiscard]] bool isUnset() const noexcept { return mObject.isNull() && mOnPurpose; }

    //! Whether this handle names \a object. A dead handle names nothing, not even a null pointer:
    //! a setter that compared a stored member to its new value let a cleared one through, so the
    //! member that lost its object was set again instead of staying dead.
    [[nodiscard]] bool names(const T* object) const
    {
        if (const T* const named = get())
            return named == object;
        return isUnset() && object == nullptr;
    }

    // QPointer's assignment. A raw pointer, nullptr, 0 and {} all take this operator: without a
    // separate nullptr_t overload the null spellings are not ambiguous (opencode I-2).
    QCPHandle& operator=(T* object)
    {
        mObject = object;
        mOnPurpose = object == nullptr;
        return *this;
    }

    // A derived handle assigns to a base one (Opus I1). A base handle does not assign to a derived
    // one: the constraint only goes up the hierarchy, like the converting constructor.
    template <typename U>
        requires std::derived_from<U, T>
    QCPHandle& operator=(const QCPHandle<U>& other)
    {
        mObject = other.get();
        mOnPurpose = other.isUnset();
        return *this;
    }

    [[nodiscard]] T* get() const
    {
        requireQObject();
        return mObject.data();
    }

    T* operator->() const
    {
        if (!checkAlive())
            qFatal("NeoQCP: call through a handle whose object was deleted");
        return mObject.data();
    }

    //! A cast keeps the dead state: a handle whose object was deleted, and a cast that does not fit,
    //! both stay "not unset", so a setter handed the result still reports it.
    template <typename U>
    QCPHandle<U> as() const
    {
        QCPHandle<U> cast(qobject_cast<U*>(mObject.data()));
        cast.mOnPurpose = mOnPurpose;
        return cast;
    }

    /*! Removes the object the way its owner does: a plottable, an item or a group
      unlists itself when deleted, an axis goes through QCPAxisRect::removeAxis, a layer through
      QCustomPlot::removeLayer (the plot's last layer is refused with one misuse and stays), a
      layout element is taken out of its layout before it is deleted. A widget is not removable:
      QCPHandle<QCustomPlot> has no remove(), close the window or call deleteLater(). A dead handle
      makes it a no-op.
    */
    void remove() const
        requires qcp::Removable<T>
    {
        if (T* object = mObject.data())
            qcp::detail::removeObject(*object);
    }

    friend bool operator==(const QCPHandle& a, const QCPHandle& b) { return a.get() == b.get(); }

    // A handle still compares against nullptr and 0 without ambiguity: these overloads are exact
    // matches and beat the pointer comparison, which needs the handle's pointer conversion.
    friend bool operator==(const QCPHandle& a, std::nullptr_t) { return a.mObject.isNull(); }

    friend bool operator==(std::nullptr_t, const QCPHandle& b) { return b.mObject.isNull(); }

    // A raw pointer to T or a subclass, const or not. GCC and Clang reach the built-in pointer
    // comparison through operator T*, MSVC does not when the pointer is to a const subclass
    // (`area() == this` in a const QCPAxisRect method). U* rather than const U*: an exact match
    // that beats the built-in for a plain T* too, where const U* would be ambiguous with it.
    template <typename U>
        requires std::derived_from<std::remove_cv_t<U>, T>
    friend bool operator==(const QCPHandle& a, U* b)
    {
        return a.get() == b;
    }

private:
    friend class ::TestHandle;
    template <typename>
    friend class QCPHandle;

    static void requireQObject()
    {
        static_assert(std::derived_from<T, QObject>, "QCPHandle<T> needs T derived from QObject");
    }

    [[nodiscard]] bool checkAlive() const
    {
        QCP_CHECK_OR_RETURN(!mObject.isNull(), "call through a handle whose object was deleted",
                            false);
        return true;
    }

    QPointer<T> mObject;
    // Set when the handle was given nothing on purpose; an object that dies afterwards leaves it
    // false, which is how isUnset() tells the two apart.
    bool mOnPurpose = true;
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

// A handle hashes as the pointer it holds, so QSet<QCPHandle<T>> and std::unordered_set work.
template <typename T>
size_t qHash(const QCPHandle<T>& handle, size_t seed = 0) noexcept
{
    return qHash(handle.get(), seed);
}

namespace std
{
template <typename T>
struct hash<QCPHandle<T>>
{
    size_t operator()(const QCPHandle<T>& handle) const noexcept
    {
        return hash<T*> { }(handle.get());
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
*/
template <typename Owner, typename Part>
class QCPPartHandle
{
public:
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

    //! The part, or null once its owner is gone or hands out none. A query: it reports nothing, as
    //! QCPHandle::get(). A handle built on a resolver asks the owner again on every call.
    [[nodiscard]] Part* get() const
    {
        if (const Owner* const owner = liveOwner())
            return mResolve ? mResolve(*owner) : mPart;
        return nullptr;
    }

    //! The owning object, null on a default handle or once it no longer answers as its own type.
    [[nodiscard]] Owner* owner() const { return liveOwner(); }

    //! True when the owner still exists but is tearing its parts down: what it hands out is gone.
    [[nodiscard]] bool ownerIsGoingAway() const
    {
        const QObject* const object = mObject.data();
        if (!object)
            return false;
        if (!answersAsOwner(*object))
            return true;
        return qcp::detail::PartsFreedEarly<Owner>::freed(*static_cast<const Owner*>(object));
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

    [[nodiscard]] bool checkAlive() const { return get() != nullptr; }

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
    //! The owner answers for its parts while its meta-object is still an \a Owner's: a base
    //! destructor reports the base, so the members a resolver reads are already gone. The cast runs
    //! only once that holds, so no downcast ever lands on a half-destroyed object.
    [[nodiscard]] static bool answersAsOwner(const QObject& object)
    {
        return object.metaObject()->inherits(&Owner::staticMetaObject);
    }

    //! The owner while it answers for its parts, null otherwise. \a Owner is a Q_OBJECT type: a
    //! class without a meta-object does not compile here, which is the point - it could not answer.
    [[nodiscard]] Owner* liveOwner() const
    {
        QObject* const object = mObject.data();
        if (!object || !answersAsOwner(*object))
            return nullptr;
        const Owner* const owner = static_cast<const Owner*>(object);
        return qcp::detail::PartsFreedEarly<Owner>::freed(*owner) ? nullptr
                                                                  : const_cast<Owner*>(owner);
    }

    [[nodiscard]] const char* misuseText() const
    {
        const QObject* const object = mObject.data();
        if (!object)
            return "access through a part handle whose owner was deleted";
        if (!answersAsOwner(*object)
            || qcp::detail::PartsFreedEarly<Owner>::freed(*static_cast<const Owner*>(object)))
            return "access through a part handle whose owner is tearing its parts down";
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
size_t qHash(const QCPPartHandle<Owner, Part>& handle, size_t seed = 0)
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
