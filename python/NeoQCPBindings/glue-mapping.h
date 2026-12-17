// Native glue for Python custom coordinate mappings: numpy views over mapping batches, NaN fallbacks,
// and the shared pointer a QCPTransform keeps to a Python mapping.
#ifndef NEOQCP_BINDINGS_GLUE_MAPPING_H
#define NEOQCP_BINDINGS_GLUE_MAPPING_H

#include <qcustomplot.h>
#include <shiboken.h>
#include <algorithm>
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
    if (!Shiboken::Object::isValid(object, true) || !raw) {
        if (!PyErr_Occurred())
            PyErr_SetString(PyExc_RuntimeError, "QCPCustomMapping.__init__ was not called");
        return false;
    }
    auto held = holdPython(object);
    std::shared_ptr<const QCPCustomMapping> mapping(raw, [held](const QCPCustomMapping*) {});
    transform = QCPTransform::custom(std::move(mapping), revision);
    return true;
}

// True when \a view is a C-contiguous 1-D float64 buffer with \a count elements.
inline bool mappingHasValuesLayout(const Py_buffer& view, std::size_t count)
{
    return view.ndim == 1 && view.itemsize == static_cast<Py_ssize_t>(sizeof(double))
        && formatCodeOf(view) == 'd' && view.shape[0] == static_cast<Py_ssize_t>(count)
        && view.strides[0] == static_cast<Py_ssize_t>(sizeof(double));
}

// True when \a view is a C-contiguous (n, 2) float64 buffer with \a count rows (strides 16 and 8).
inline bool mappingHasPointsLayout(const Py_buffer& view, std::size_t count)
{
    return view.ndim == 2 && view.itemsize == static_cast<Py_ssize_t>(sizeof(double))
        && formatCodeOf(view) == 'd' && view.shape[0] == static_cast<Py_ssize_t>(count)
        && view.shape[1] == 2 && view.strides[0] == static_cast<Py_ssize_t>(2 * sizeof(double))
        && view.strides[1] == static_cast<Py_ssize_t>(sizeof(double));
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
        if (!mappingHasValuesLayout(view, values.size())) {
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
    for (QPointF& point : out)
        point = nanPoint;
    return numpyPoints(out);
}

// A writable (rows, 2) float64 buffer, or false with the Python error set. The caller releases \a view.
inline bool mappingAcquireWritablePointsBuffer(PyObject* array, std::size_t rows, Py_buffer& view)
{
    if (!array) {
        PyErr_SetString(PyExc_TypeError, "the mapping output array is missing");
        return false;
    }
    if (PyObject_GetBuffer(array, &view, PyBUF_WRITABLE | PyBUF_STRIDES | PyBUF_FORMAT) != 0)
        return false;
    if (!mappingHasPointsLayout(view, rows)) {
        PyBuffer_Release(&view);
        PyErr_SetString(PyExc_RuntimeError, "the mapping output array has an unexpected layout");
        return false;
    }
    return true;
}

// Copies the array a Python override wrote back into the C++ output span. Called only when the override
// returned normally; rows it left untouched stay NaN. A bad buffer is reported by OverrideErrorReporter.
inline void mappingCopyOut(std::span<QPointF> out, PyObject* array)
{
    Py_buffer view {};
    if (!mappingAcquireWritablePointsBuffer(array, out.size(), view))
        return;
    const auto* data = static_cast<const double*>(view.buf);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = QPointF(data[2 * i], data[2 * i + 1]);
    PyBuffer_Release(&view);
}

// Serves the batch virtual from a Python map that takes the interleaved (data, out) form: it packs
// keys and values into an owned (n, 2) read-only array and calls it with a writable output array.
inline void mappingCallInterleavedFromBatch(PyObject* callable,
                                            std::span<const double> keys,
                                            std::span<const double> values,
                                            std::span<QPointF> out,
                                            const char* ownerClassName, const char* funcName)
{
    OverrideErrorReporter overrideErrorReporter;
    const std::size_t rows = std::min(keys.size(), values.size());
    std::vector<QPointF> points(rows);
    for (std::size_t i = 0; i < rows; ++i)
        points[i] = QPointF(keys[i], values[i]);
    Shiboken::AutoDecRef data(mappingPointsToNumpy(std::span<const QPointF>(points)));
    if (data.isNull())
        return;
    Shiboken::AutoDecRef outArray(mappingOutToNumpy(out));
    if (outArray.isNull())
        return;
    Shiboken::AutoDecRef pyArgs(PyTuple_Pack(2, data.object(), outArray.object()));
    if (pyArgs.isNull())
        return;
    Shiboken::AutoDecRef pyResult(PyObject_Call(callable, pyArgs.object(), nullptr));
    if (pyResult.isNull()) {
        Shiboken::Errors::storePythonOverrideErrorOrPrint(ownerClassName, funcName);
        return;
    }
    mappingCopyOut(out, outArray.object());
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
    const auto rows = view.shape ? static_cast<std::size_t>(view.shape[0]) : 0;
    if (!mappingHasPointsLayout(view, rows)) {
        PyBuffer_Release(&view);
        PyErr_SetString(PyExc_TypeError, "expected an (n, 2) float64 array");
        return std::nullopt;
    }
    std::vector<QPointF> points(rows);
    const auto* data = static_cast<const double*>(view.buf);
    for (std::size_t i = 0; i < points.size(); ++i)
        points[i] = QPointF(data[2 * i], data[2 * i + 1]);
    PyBuffer_Release(&view);
    return points;
}

inline bool mappingCopyPointsToPython(PyObject* object, const std::vector<QPointF>& points)
{
    Py_buffer view {};
    if (!mappingAcquireWritablePointsBuffer(object, points.size(), view))
        return false;
    auto* data = static_cast<double*>(view.buf);
    for (std::size_t i = 0; i < points.size(); ++i) {
        data[2 * i] = points[i].x();
        data[2 * i + 1] = points[i].y();
    }
    PyBuffer_Release(&view);
    return true;
}

// Python attributes with the error cleared when absent.
inline PyObject* mappingOptionalAttr(PyObject* object, const char* name)
{
    PyObject* value = PyObject_GetAttrString(object, name);
    if (!value)
        PyErr_Clear();
    return value;
}

// A Python override of the batch map takes three positional parameters after self (keys, values, out),
// even when out has a default such as None; an interleaved override takes two (data, out). Anything
// else (varargs, partials, C callables) falls back to the C++ default, which calls the batch override.
inline bool mappingOverrideAcceptsInterleaved(PyObject* callable)
{
    if (!callable)
        return false;
    Shiboken::AutoDecRef function(mappingOptionalAttr(callable, "__func__"));
    PyObject* target = function.isNull() ? callable : function.object();
    Shiboken::AutoDecRef code(mappingOptionalAttr(target, "__code__"));
    if (code.isNull())
        return false;
    Shiboken::AutoDecRef argCountObject(mappingOptionalAttr(code.object(), "co_argcount"));
    if (argCountObject.isNull() || !PyLong_Check(argCountObject.object()))
        return false;
    const long positional = PyLong_AsLong(argCountObject.object()) - (function.isNull() ? 0 : 1);
    return positional == 2;
}

inline void mappingCallDefaultInterleaved(const QCPCustomMapping* mapping, std::span<const QPointF> data,
                                          std::span<QPointF> out)
{
    mapping->QCPCustomMapping::map(data, out);
}

// The equivalentTo override result as (bool, QPointF); sets delta only when the override says true.
inline bool mappingEquivalentFromPython(PyObject* result, QPointF* delta)
{
    if (!PyTuple_Check(result) || PyTuple_Size(result) != 2) {
        PyErr_SetString(PyExc_TypeError, "equivalentTo must return a (bool, QPointF) tuple");
        return false;
    }
    const int truth = PyObject_IsTrue(PyTuple_GetItem(result, 0));
    if (truth <= 0)
        return false;
    QPointF offset;
    if (!copyValueFromPython("QPointF", PyTuple_GetItem(result, 1), offset))
        return false;
    if (delta)
        *delta = offset;
    return true;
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
