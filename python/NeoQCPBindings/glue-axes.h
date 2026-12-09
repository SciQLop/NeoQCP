// Native glue for axes: tickers an axis shares with Python, and the Python callables of a linked axis.
// Included by bindings.h after glue-buffers.h, so every wrapper sees it. Helpers are inline; the guard keeps
// a second include in one translation unit harmless.
#ifndef NEOQCP_BINDINGS_GLUE_AXES_H
#define NEOQCP_BINDINGS_GLUE_AXES_H

#include <shiboken.h>
#include <QSharedPointer>
#include <limits>
#include <memory>

// Holds a Python object while a C++ value holds the holder. The last copy to go takes the GIL and drops the
// reference. Once the interpreter is gone there is nothing left to drop, so the reference is leaked instead.
inline std::shared_ptr<PyObject> holdPython(PyObject* object)
{
    Py_INCREF(object);
    return std::shared_ptr<PyObject>(object, [](PyObject* held) {
        if (!Py_IsInitialized())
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

// The function a linked axis calls for each value: a Python callable, held while the axis holds the function.
// A callable that raises reports the error as unraisable and gives NaN, so the axis gets no crash and no value.
// False with the error set when the object is not callable.
inline bool axisFunctionOf(PyObject* callable, QCPAxisFunction& function)
{
    if (!callable || callable == Py_None) {
        function = nullptr;
        return true;
    }
    if (!PyCallable_Check(callable)) {
        PyErr_SetString(PyExc_TypeError, "a link function must be callable");
        return false;
    }
    auto held = holdPython(callable);
    function = [held](double value) -> double {
        Shiboken::GilState gil;
        const double nan = std::numeric_limits<double>::quiet_NaN();
        PyObject* result = PyObject_CallFunction(held.get(), "d", value);
        if (!result) {
            PyErr_WriteUnraisable(held.get());
            return nan;
        }
        const double converted = PyFloat_AsDouble(result);
        Py_DECREF(result);
        if (converted == -1.0 && PyErr_Occurred()) {
            PyErr_WriteUnraisable(held.get());
            return nan;
        }
        return converted;
    };
    return true;
}

#endif
