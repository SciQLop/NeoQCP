// Native glue for axes: tickers an axis shares with Python, and the Python callables of a linked axis.
// Included by bindings.h after glue-buffers.h, so every wrapper sees it. Helpers are inline; the guard keeps
// a second include in one translation unit harmless.
#ifndef NEOQCP_BINDINGS_GLUE_AXES_H
#define NEOQCP_BINDINGS_GLUE_AXES_H

#include <shiboken.h>
#include <QSharedPointer>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>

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

// The ticker a Python object names, shared with an axis. The axis's pointer holds the Python object, so the
// ticker lives as long as the axis uses it. Sharing, not copying: a QCPAxisTicker cannot be copied, and the
// ticker stays the caller's object, so changing it after setTicker changes the axis.
inline bool sharedTickerOf(PyObject* object, QSharedPointer<QCPAxisTicker>& ticker)
{
    if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPAxisTicker>(), object)) {
        PyErr_SetString(PyExc_TypeError, "the ticker must be an axis ticker");
        return false;
    }
    QCPAxisTicker* raw = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<QCPAxisTicker>(), object, &raw);
    auto held = holdPython(object);
    ticker = QSharedPointer<QCPAxisTicker>(raw, [held](QCPAxisTicker*) { });
    return true;
}

// The tick a position and its label give. False with the error set when the position is not a number or the
// label is not a string.
inline bool addTickFrom(QCPAxisTickerText& ticker, PyObject* position, PyObject* label)
{
    const double key = PyFloat_AsDouble(position);
    if (key == -1.0 && PyErr_Occurred())
        return false;
    if (!Shiboken::String::check(label)) {
        PyErr_SetString(PyExc_TypeError, "labels must be strings");
        return false;
    }
    ticker.addTick(key, QString::fromUtf8(Shiboken::String::toCString(label)));
    return true;
}

// A text ticker with one tick per position and label. The two sequences have the same length.
inline PyObject* textTickerFrom(PyObject* positions, PyObject* labels)
{
    const Py_ssize_t count = PySequence_Size(positions);
    if (count < 0)
        return nullptr;
    if (PySequence_Size(labels) != count) {
        PyErr_SetString(PyExc_ValueError, "positions and labels must have equal length");
        return nullptr;
    }
    auto* ticker = new QCPAxisTickerText();
    for (Py_ssize_t i = 0; i < count; ++i) {
        PyObject* position = PySequence_GetItem(positions, i);
        PyObject* label = PySequence_GetItem(labels, i);
        const bool added = position && label && addTickFrom(*ticker, position, label);
        Py_XDECREF(position);
        Py_XDECREF(label);
        if (!added) {
            delete ticker;
            return nullptr;
        }
    }
    return Shiboken::Object::newObject(Shiboken::SbkType<QCPAxisTickerText>(), ticker, true, true);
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

// The function a linked axis calls for each value. It borrows the callable: the plot's wrapper owns it, and
// the token says whether it is still there. A callable that raises reports the error as unraisable and
// gives NaN, so the axis gets no crash and no value.
inline QCPAxisFunction axisFunctionOf(PyObject* callable, const std::weak_ptr<int>& alive)
{
    if (!callable || callable == Py_None)
        return nullptr;
    return [callable, alive](double value) -> double {
        Shiboken::GilState gil;
        const double nan = std::numeric_limits<double>::quiet_NaN();
        if (alive.expired())
            return nan;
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
    };
}

// Keeps a link's token and callables on the plot's wrapper, which gc can traverse. The token goes in first: the
// wrapper releases what it keeps in the order it was kept (a dict), so the token expires before any callable goes.
// False with the error set when the capsule cannot be made.
inline bool keepLinkOnPlot(PyObject* plot, const QCPAxisBase* follower, PyObject* forward, PyObject* inverse,
                           const std::shared_ptr<int>& token)
{
    PyObject* capsule = PyCapsule_New(new std::shared_ptr<int>(token), kLinkTokenName, deleteLinkToken);
    if (!capsule)
        return false;
    const std::string key = linkKey(follower);
    auto* owner = reinterpret_cast<SbkObject*>(plot);
    Shiboken::Object::keepReference(owner, (key + "token").c_str(), capsule);
    Py_DECREF(capsule);
    Shiboken::Object::keepReference(owner, (key + "forward").c_str(), forward);
    Shiboken::Object::keepReference(owner, (key + "inverse").c_str(), inverse);
    return true;
}

// Links \a follower to \a source through the two Python callables (None is the identity). The C++ link is
// made first; the callables and the token are kept on the plot's wrapper only if C++ accepted the link. A refused
// re-link leaves the working link and its callables untouched. False with the error set when a callable is not
// callable or the axis has no plot.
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
    const std::weak_ptr<int> alive = token;
    const auto previous = follower->link();
    follower->linkTo(QCPHandle<QCPAxisBase>(source), axisFunctionOf(forward, alive), axisFunctionOf(inverse, alive));
    const bool accepted = follower->link() != previous;
    const bool kept = !accepted || keepLinkOnPlot(plot, follower, forward, inverse, token);
    Py_DECREF(plot);
    return kept;
}

#endif
