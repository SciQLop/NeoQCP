// Native glue for Python custom coordinate mappings: numpy views over mapping batches, NaN fallbacks,
// and the shared pointer a QCPTransform keeps to a Python mapping.
#ifndef NEOQCP_BINDINGS_GLUE_MAPPING_H
#define NEOQCP_BINDINGS_GLUE_MAPPING_H

#include <qcustomplot.h>
#include <shiboken.h>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "glue-axes.h"
#include "glue-positions.h"

// The NaN values a failed override returns.
inline QCP::Data mappingNanData()
{
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    return QCP::Data { nan, nan };
}

inline QCP::Pixels mappingNanPixels()
{
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    return QCP::Pixels { nan, nan };
}

// The mapping a Python object names, held by a transform. The Python object stays alive for as long as
// the transform's shared pointer holds it; the reference is dropped under the GIL.
inline bool customTransformFromPython(PyObject* object, quint64 revision, QCPTransform& transform)
{
    if (!Shiboken::Conversions::isPythonToCppPointerConvertible(Shiboken::SbkType<QCPCustomMapping>(), object)) {
        PyErr_SetString(PyExc_TypeError, "the mapping must be a QCPCustomMapping");
        return false;
    }
    if (object == Py_None) {
        PyErr_SetString(PyExc_TypeError, "the mapping must be a QCPCustomMapping, not None");
        return false;
    }
    QCPCustomMapping* raw = nullptr;
    Shiboken::Conversions::pythonToCppPointer(Shiboken::SbkType<QCPCustomMapping>(), object, &raw);
    auto held = holdPython(object);
    std::shared_ptr<const QCPCustomMapping> mapping(raw, [held](const QCPCustomMapping*) {});
    transform = QCPTransform::custom(std::move(mapping), revision);
    return true;
}

// A 1-D float64 numpy array with a copy of \a values. The copy makes a view kept past the call safe.
inline PyObject* mappingValuesToNumpy(std::span<const double> values)
{
    PyObject* empty = numpyEmpty();
    if (!empty)
        return nullptr;
    Shiboken::AutoDecRef shape(Py_BuildValue("(n)", static_cast<Py_ssize_t>(values.size())));
    if (shape.isNull())
        return nullptr;
    Shiboken::AutoDecRef args(PyTuple_Pack(1, shape.object()));
    if (args.isNull())
        return nullptr;
    Shiboken::AutoDecRef result(PyObject_Call(empty, args.object(), nullptr));
    if (result.isNull())
        return nullptr;
    if (!values.empty()) {
        Py_buffer view {};
        if (PyObject_GetBuffer(result.object(), &view, PyBUF_WRITABLE | PyBUF_STRIDES | PyBUF_FORMAT) != 0)
            return nullptr;
        const bool expected = view.ndim == 1 && view.itemsize == static_cast<Py_ssize_t>(sizeof(double))
            && formatCodeOf(view) == 'd' && view.shape[0] == static_cast<Py_ssize_t>(values.size())
            && view.strides[0] == static_cast<Py_ssize_t>(sizeof(double));
        if (!expected) {
            PyBuffer_Release(&view);
            PyErr_SetString(PyExc_RuntimeError, "numpy.empty gave an array of an unexpected layout");
            return nullptr;
        }
        auto* data = static_cast<double*>(view.buf);
        for (std::size_t i = 0; i < values.size(); ++i)
            data[i] = values[i];
        PyBuffer_Release(&view);
    }
    Shiboken::AutoDecRef readonly(PyObject_CallMethod(result.object(), "setflags", "O", Py_False));
    if (readonly.isNull())
        return nullptr;
    return result.release();
}

// Interleaved points as a read-only (n, 2) float64 numpy array.
inline PyObject* mappingPointsToNumpy(std::span<const QPointF> points)
{
    Shiboken::AutoDecRef result(numpyPoints(points));
    if (result.isNull())
        return nullptr;
    Shiboken::AutoDecRef readonly(PyObject_CallMethod(result.object(), "setflags", "O", Py_False));
    if (readonly.isNull())
        return nullptr;
    return result.release();
}

// A writable (n, 2) numpy array filled with NaN. The C++ output span is NaN-filled too, so a raising
// override leaves NaN everywhere.
inline PyObject* mappingOutToNumpy(std::span<QPointF> out)
{
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    const QPointF nanPoint(nan, nan);
    std::vector<QPointF> points(out.size(), nanPoint);
    for (QPointF& point : out)
        point = nanPoint;
    return numpyPoints(points);
}

// Copies the array a Python override wrote back into the C++ output span. Called only when the override
// returned normally; rows it left untouched stay NaN.
inline void mappingCopyOut(std::span<QPointF> out, PyObject* array)
{
    if (!array)
        return;
    Py_buffer view {};
    if (PyObject_GetBuffer(array, &view, PyBUF_WRITABLE | PyBUF_STRIDES | PyBUF_FORMAT) != 0) {
        PyErr_Clear();
        return;
    }
    const bool expected = view.ndim == 2 && view.itemsize == static_cast<Py_ssize_t>(sizeof(double))
        && formatCodeOf(view) == 'd' && view.shape[0] == static_cast<Py_ssize_t>(out.size())
        && view.shape[1] == 2 && view.strides[0] == static_cast<Py_ssize_t>(2 * sizeof(double))
        && view.strides[1] == static_cast<Py_ssize_t>(sizeof(double));
    if (expected) {
        const auto* data = static_cast<const double*>(view.buf);
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = QPointF(data[2 * i], data[2 * i + 1]);
    }
    PyBuffer_Release(&view);
}

// Python array-likes to temporary spans, for direct Python calls of the bound virtuals.
inline std::optional<std::vector<double>> mappingDoublesFromPython(PyObject* object, const char* what)
{
    const auto column = neoqcpColumn(object, what);
    if (!column)
        return std::nullopt;
    return asDoubles(column->numbers);
}

inline std::optional<std::vector<QPointF>> mappingPointsFromPython(PyObject* object)
{
    Py_buffer view {};
    if (PyObject_GetBuffer(object, &view, PyBUF_STRIDES | PyBUF_FORMAT) != 0)
        return std::nullopt;
    const bool expected = view.ndim == 2 && view.itemsize == static_cast<Py_ssize_t>(sizeof(double))
        && formatCodeOf(view) == 'd' && view.shape[1] == 2
        && view.strides[0] == static_cast<Py_ssize_t>(2 * sizeof(double))
        && view.strides[1] == static_cast<Py_ssize_t>(sizeof(double));
    if (!expected) {
        PyBuffer_Release(&view);
        PyErr_SetString(PyExc_TypeError, "expected an (n, 2) float64 array");
        return std::nullopt;
    }
    std::vector<QPointF> points(static_cast<std::size_t>(view.shape[0]));
    const auto* data = static_cast<const double*>(view.buf);
    for (std::size_t i = 0; i < points.size(); ++i)
        points[i] = QPointF(data[2 * i], data[2 * i + 1]);
    PyBuffer_Release(&view);
    return points;
}

inline void mappingCopyPointsToPython(PyObject* object, const std::vector<QPointF>& points)
{
    if (!object)
        return;
    Py_buffer view {};
    if (PyObject_GetBuffer(object, &view, PyBUF_WRITABLE | PyBUF_STRIDES | PyBUF_FORMAT) != 0) {
        PyErr_Clear();
        return;
    }
    const bool expected = view.ndim == 2 && view.itemsize == static_cast<Py_ssize_t>(sizeof(double))
        && formatCodeOf(view) == 'd' && view.shape[0] == static_cast<Py_ssize_t>(points.size())
        && view.shape[1] == 2 && view.strides[0] == static_cast<Py_ssize_t>(2 * sizeof(double))
        && view.strides[1] == static_cast<Py_ssize_t>(sizeof(double));
    if (expected) {
        auto* data = static_cast<double*>(view.buf);
        for (std::size_t i = 0; i < points.size(); ++i) {
            data[2 * i] = points[i].x();
            data[2 * i + 1] = points[i].y();
        }
    }
    PyBuffer_Release(&view);
}

// True when the Python override can take the interleaved map's two arguments (data, out).
// The batch-only override takes three, so the C++ default interleaved map calls it through batch.
inline bool mappingOverrideAcceptsInterleaved(PyObject* callable)
{
    if (!callable)
        return false;
    Shiboken::AutoDecRef function(PyObject_GetAttrString(callable, "__func__"));
    const bool bound = !function.isNull();
    if (function.isNull())
        PyErr_Clear();
    PyObject* target = bound ? function.object() : callable;
    Shiboken::AutoDecRef code(PyObject_GetAttrString(target, "__code__"));
    if (code.isNull()) {
        PyErr_Clear();
        return true;
    }
    Shiboken::AutoDecRef argCountObject(PyObject_GetAttrString(code.object(), "co_argcount"));
    if (argCountObject.isNull()) {
        PyErr_Clear();
        return true;
    }
    const long argCount = PyLong_AsLong(argCountObject.object());
    if (argCount < 0) {
        PyErr_Clear();
        return true;
    }
    Shiboken::AutoDecRef flagsObject(PyObject_GetAttrString(code.object(), "co_flags"));
    if (flagsObject.isNull()) {
        PyErr_Clear();
        return true;
    }
    const long flags = PyLong_AsLong(flagsObject.object());
    if (flags < 0) {
        PyErr_Clear();
        return true;
    }
    if ((flags & 0x04) != 0)
        return true;
    long defaults = 0;
    Shiboken::AutoDecRef defaultsObject(PyObject_GetAttrString(target, "__defaults__"));
    if (defaultsObject.isNull())
        PyErr_Clear();
    else if (PyTuple_Check(defaultsObject.object()))
        defaults = PyTuple_Size(defaultsObject.object());
    const long required = argCount - defaults - (bound ? 1 : 0);
    return required <= 2;
}

inline void mappingCallDefaultInterleaved(const QCPCustomMapping* mapping, std::span<const QPointF> data,
                                          std::span<QPointF> out)
{
    mapping->QCPCustomMapping::map(data, out);
}

// The equivalentTo override result as (bool, QPointF); sets delta when the parse succeeds.
inline bool mappingEquivalentFromPython(PyObject* result, QPointF* delta)
{
    if (!PyTuple_Check(result) || PyTuple_Size(result) != 2) {
        PyErr_SetString(PyExc_TypeError, "equivalentTo must return a (bool, QPointF) tuple");
        return false;
    }
    const bool equivalent = PyObject_IsTrue(PyTuple_GetItem(result, 0)) == 1;
    if (PyErr_Occurred())
        return false;
    QPointF offset;
    if (!copyValueFromPython("QPointF", PyTuple_GetItem(result, 1), offset))
        return false;
    if (delta)
        *delta = offset;
    return equivalent;
}

inline PyObject* mappingEquivalentToPython(bool equivalent, const QPointF& delta)
{
    QPointF copied = delta;
    PyObject* offset = Shiboken::Conversions::copyToPython(Shiboken::Conversions::getConverter("QPointF"), &copied);
    if (!offset)
        return nullptr;
    PyObject* result = PyTuple_New(2);
    if (!result) {
        Py_DECREF(offset);
        return nullptr;
    }
    PyTuple_SetItem(result, 0, PyBool_FromLong(equivalent));
    PyTuple_SetItem(result, 1, offset);
    return result;
}

#endif
