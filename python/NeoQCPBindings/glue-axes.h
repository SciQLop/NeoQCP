// Native glue for axes: tickers an axis shares with Python, and the Python callables of a linked axis.
// Included by bindings.h after glue-data.h, so every wrapper sees it. Helpers are inline; the guard keeps
// a second include in one translation unit harmless.
#ifndef NEOQCP_BINDINGS_GLUE_AXES_H
#define NEOQCP_BINDINGS_GLUE_AXES_H

#include <shiboken.h>
#include <QSharedPointer>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <unordered_set>
#include "glue-arguments.h"

// Holds a Python object while a C++ value holds the holder. The last copy to go takes the GIL and drops the
// reference. Once the interpreter is gone there is nothing left to drop, so the reference is leaked instead.
inline std::shared_ptr<PyObject> holdPython(PyObject* object)
{
    Py_INCREF(object);
    return std::shared_ptr<PyObject>(object, [](PyObject* held) {
        if (pythonIsGone())
            return;
        Shiboken::GilState gil;
        Py_DECREF(held);
    });
}

// A list of strings as a Python list.
inline PyObject* stringsToPython(const QStringList& strings)
{
    PyObject* list = PyList_New(strings.size());
    if (!list)
        return nullptr;
    for (qsizetype i = 0; i < strings.size(); ++i) {
        const QByteArray utf8 = strings.at(i).toUtf8();
        PyObject* item = PyUnicode_FromStringAndSize(utf8.constData(), utf8.size());
        if (!item) {
            Py_DECREF(list);
            return nullptr;
        }
        PyList_SetItem(list, i, item);
    }
    return list;
}

// The ticker a Python object names, shared with an axis. The axis's pointer holds the Python object, so the
// ticker lives as long as the axis uses it. Sharing, not copying: a QCPAxisTicker cannot be copied, and the
// ticker stays the caller's object, so changing it after setTicker changes the axis.
inline bool sharedTickerOf(PyObject* object, QSharedPointer<QCPAxisTicker>& ticker)
{
    if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPAxisTicker>(), object)) {
        PyErr_SetString(PyExc_TypeError, "the ticker must be an axis ticker");
        return false;
    }
    if (object == Py_None) {
        PyErr_SetString(PyExc_TypeError, "the ticker must be an axis ticker, not None");
        return false;
    }
    QCPAxisTicker* raw = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<QCPAxisTicker>(), object, &raw);
    auto held = holdPython(object);
    ticker = QSharedPointer<QCPAxisTicker>(raw, [held](QCPAxisTicker*) { });
    return true;
}

// The label renderer a Python object names, held like a ticker; None is null. False with the error set otherwise.
inline bool labelRendererOf(PyObject* object, std::shared_ptr<QCPLabelRenderer>& renderer)
{
    renderer.reset();
    if (object == Py_None)
        return true;
    if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPLabelRenderer>(), object)) {
        PyErr_SetString(PyExc_TypeError, "the label renderer must be a label renderer or None");
        return false;
    }
    if (!Shiboken::Object::isValid(object, true))
        return false;
    QCPLabelRenderer* raw = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<QCPLabelRenderer>(), object, &raw);
    renderer = std::shared_ptr<QCPLabelRenderer>(raw, [held = holdPython(object)](QCPLabelRenderer*) { });
    return true;
}

// The Python object for something an axis shares: a ticker, a label renderer. One set from Python answers with
// its own object. One made by C++ (the default) gets a wrapper that does not own it; the wrapper holds a copy of
// the shared pointer in a capsule, so the object outlives the axis, its plot and a later setter for as long as
// the wrapper lives.
inline constexpr const char* kSharedHoldName = "neoqcp.shared_hold";

template <typename Shared>
void deleteSharedHold(PyObject* capsule)
{
    delete static_cast<Shared*>(PyCapsule_GetPointer(capsule, kSharedHoldName));
}

template <typename T, typename Shared>
PyObject* sharedToPython(const Shared& shared)
{
    if (!shared)
        Py_RETURN_NONE;
    const bool known = Shiboken::BindingManager::instance().retrieveWrapper(shared.get()) != nullptr;
    PyObject* wrapper = Shiboken::Conversions::pointerToPython(Shiboken::SbkType<T>(), shared.get());
    if (!wrapper || known)
        return wrapper;
    auto* copy = new Shared(shared);
    PyObject* hold = PyCapsule_New(copy, kSharedHoldName, deleteSharedHold<Shared>);
    if (!hold) {
        delete copy;
        Py_DECREF(wrapper);
        return nullptr;
    }
    Shiboken::Object::keepReference(reinterpret_cast<SbkObject*>(wrapper), "sharedHold", hold);
    Py_DECREF(hold);
    return wrapper;
}

inline PyObject* tickerToPython(const QSharedPointer<QCPAxisTicker>& ticker)
{
    return sharedToPython<QCPAxisTicker>(ticker);
}

inline PyObject* labelRendererToPython(const std::shared_ptr<QCPLabelRenderer>& renderer)
{
    return sharedToPython<QCPLabelRenderer>(renderer);
}

// What a signal carries and a property holds, by the name Qt gives its type: the object an axis shares arrives
// in Python as the getter gives it, and a signal emitted from Python takes it.
template <auto toPython, typename Shared>
PyObject* sharedArgumentToPython(const void* shared)
{
    return toPython(*static_cast<const Shared*>(shared));
}

template <auto fromPython, typename Shared>
void sharedArgumentFromPython(PyObject* object, void* shared)
{
    fromPython(object, *static_cast<Shared*>(shared)); // false has set the error the caller looks for
}

template <typename T, typename Shared, auto toPython, auto fromPython>
void installSharedConverter(const char* name)
{
    SbkConverter* converter = Shiboken::Conversions::createConverter(
        Shiboken::SbkType<T>(), &sharedArgumentToPython<toPython, Shared>);
    Shiboken::Conversions::registerConverterName(converter, name);
    Shiboken::Conversions::addPythonToCppValueConversion(
        converter, &sharedArgumentFromPython<fromPython, Shared>, [](PyObject* object) {
            return Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<T>(), object)
                ? &sharedArgumentFromPython<fromPython, Shared>
                : nullptr;
        });
}

inline void installSharedConverters()
{
    installSharedConverter<QCPAxisTicker, QSharedPointer<QCPAxisTicker>, &tickerToPython, &sharedTickerOf>(
        "QSharedPointer<QCPAxisTicker>");
    installSharedConverter<QCPLabelRenderer, std::shared_ptr<QCPLabelRenderer>, &labelRendererToPython,
                           &labelRendererOf>("std::shared_ptr<QCPLabelRenderer>");
}

// The Python-side token of a link. Its capsule goes with the plot's wrapper; when it goes, the token expires,
// and a link on a plot that outlives its wrapper (a parent-owned plot) answers NaN instead of calling a
// callable that is gone.
inline constexpr const char* kLinkTokenName = "neoqcp.link_token";

inline void deleteLinkToken(PyObject* capsule)
{
    delete static_cast<std::shared_ptr<int>*>(PyCapsule_GetPointer(capsule, kLinkTokenName));
}

// The keys under which a plot's wrapper keeps one axis's link. One link per linked axis: linking again
// replaces the old one.
inline std::string linkKey(const QCPAxisBase* follower)
{
    return "linkTo." + std::to_string(reinterpret_cast<std::uintptr_t>(follower)) + ".";
}

// A link function is None or a callable. False with the error set otherwise.
inline bool isLinkFunction(PyObject* object)
{
    if (!object || object == Py_None || PyCallable_Check(object))
        return true;
    PyErr_SetString(PyExc_TypeError, "a link function must be callable");
    return false;
}

// The layout of a link's state tuple: the inverse, then the forward callable, then the token. CPython releases a
// tuple's items last to first, so the token (last) expires before either callable is freed. The token check in the
// link then sees the expiry before any read of a freed callable. That order is a CPython implementation detail
// (tuple_dealloc), not a language guarantee: if it ever changes, the link can read a freed callable, so
// test_callables_of_a_dead_plot_are_released and the stress tests are the tripwire.
inline constexpr Py_ssize_t kInverseItem = 0;
inline constexpr Py_ssize_t kForwardItem = 1;

// The function a linked axis calls for each value. It reads its callable from the link's state tuple, which the
// plot's wrapper keeps; the token says whether that tuple is still there. A callable that raises reports the
// error as unraisable and gives NaN, so the axis gets no crash and no value.
inline double callResult(PyObject* callable, double value)
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    PyObject* result = PyObject_CallFunction(callable, "d", value);
    if (!result) {
        PyErr_WriteUnraisable(callable);
        return nan;
    }
    const double converted = PyFloat_AsDouble(result);
    Py_DECREF(result);
    if (converted == -1.0 && PyErr_Occurred()) {
        PyErr_WriteUnraisable(callable);
        return nan;
    }
    return converted;
}

// One side of a link, as the axis stores it. A named type, so the link's current function can be told apart
// from another call's through std::function::target.
struct LinkFunction
{
    PyObject* state;
    Py_ssize_t item;
    std::weak_ptr<int> alive;

    double operator()(double value) const
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        if (pythonIsGone())
            return nan;
        Shiboken::GilState gil;
        if (alive.expired())
            return nan;
        // Strong reference: the callable may unlink or re-link its own axis, which frees the state tuple.
        PyObject* callable = PyTuple_GetItem(state, item);
        Py_INCREF(callable);
        const double converted = callResult(callable, value);
        Py_DECREF(callable);
        return converted;
    }
};

inline QCPAxisFunction axisFunctionOf(PyObject* state, Py_ssize_t item, const std::weak_ptr<int>& alive)
{
    if (PyTuple_GetItem(state, item) == Py_None)
        return nullptr;
    return LinkFunction { state, item, alive };
}

// The state tuple of the link \a axis has now, if its functions are ours. Null for an identity link or none.
inline const PyObject* currentLinkState(const QCPAxisBase* axis)
{
    const auto link = axis->link();
    if (!link)
        return nullptr;
    const auto* function = link->forward.target<LinkFunction>();
    return function ? function->state : nullptr;
}

inline PyObject* orNone(PyObject* object)
{
    return object ? object : Py_None;
}

// Makes the plot's wrapper drop \a follower's link state when the follower is destroyed, once per follower.
// The plot's wrapper is found by address: the follower's own plot pointer is no longer reachable from its
// destroyed signal.
inline void dropLinkStateWhenDestroyed(QCPAxisBase* follower, QCustomPlot* parent)
{
    static std::unordered_set<const QObject*> watched;
    if (!watched.insert(follower).second)
        return;
    QObject::connect(follower, &QObject::destroyed,
                     [key = static_cast<const QObject*>(follower), plotKey = static_cast<const void*>(static_cast<const QObject*>(parent)),
                      name = linkKey(follower)] {
        watched.erase(key);
        if (pythonIsGone())
            return;
        Shiboken::GilState gil;
        if (SbkObject* plot = Shiboken::BindingManager::instance().retrieveWrapper(plotKey))
            Shiboken::Object::keepReference(plot, name.c_str(), Py_None);
    });
}

// Links \a follower to \a source through the two Python callables (None is the identity). The C++ link is
// made first, and its state tuple is kept on the plot's wrapper only if C++ accepted the link: a refused re-link
// leaves the working link and its state untouched. The plot keeps one tuple per linked axis, so re-linking
// replaces it. False with the error set when a callable is not callable or the axis has no plot.
inline bool linkAxisTo(QCPAxisBase* follower, QCPAxis* source, PyObject* forward, PyObject* inverse)
{
    if (!isLinkFunction(forward) || !isLinkFunction(inverse))
        return false;
    QCustomPlot* parent = follower->parentPlot();
    if (!parent) {
        PyErr_SetString(PyExc_RuntimeError, "the axis has no plot to link through");
        return false;
    }
    PyObject* plot = partPointerToPython<QCustomPlot>(parent);
    if (!plot)
        return false;
    const auto token = std::make_shared<int>(0);
    auto* owned = new std::shared_ptr<int>(token);
    PyObject* capsule = PyCapsule_New(owned, kLinkTokenName, deleteLinkToken);
    if (!capsule)
        delete owned;
    PyObject* state = capsule ? PyTuple_Pack(3, orNone(inverse), orNone(forward), capsule) : nullptr;
    Py_XDECREF(capsule);
    if (!state) {
        Py_DECREF(plot);
        return false;
    }
    const std::weak_ptr<int> alive = token;
    const auto previous = follower->link();
    follower->linkTo(QCPHandle<QCPAxisBase>(source), axisFunctionOf(state, kForwardItem, alive),
                     axisFunctionOf(state, kInverseItem, alive));
    if (follower->link() != previous)
    {
        const PyObject* current = currentLinkState(follower);
        if (current == state || !current) {
            Shiboken::Object::keepReference(reinterpret_cast<SbkObject*>(plot), linkKey(follower).c_str(),
                                            current ? state : Py_None);
            dropLinkStateWhenDestroyed(follower, parent);
        }
    }
    Py_DECREF(state);
    Py_DECREF(plot);
    return true;
}

// Drops the Python callables of \a follower's link from its plot's wrapper (unlink). A follower that dies
// without unlink drops it when it is destroyed (dropLinkStateWhenDestroyed).
inline void dropLinkState(const QCPAxisBase* follower)
{
    QCustomPlot* parent = follower->parentPlot();
    if (!parent)
        return;
    PyObject* plot = partPointerToPython<QCustomPlot>(parent);
    if (!plot)
        return;
    Shiboken::Object::keepReference(reinterpret_cast<SbkObject*>(plot), linkKey(follower).c_str(), Py_None);
    Py_DECREF(plot);
}

#endif
