// The position forms of an item call, and the items that take positions.
// Included through glue-data.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_POSITIONS_H
#define NEOQCP_BINDINGS_GLUE_POSITIONS_H

#include <qcustomplot.h>
#include <shiboken.h>
#include <array>
#include <optional>
#include <variant>
#include <vector>
#include "glue-buffers.h"
#include "glue-columns.h"

// The C++ type name each position form converts under (its shiboken converter).
inline const char* positionTypeName(const QCP::Data&) { return "QCP::Data"; }
inline const char* positionTypeName(const QCP::AxisRatio&) { return "QCP::AxisRatio"; }
inline const char* positionTypeName(const QCP::ViewportRatio&) { return "QCP::ViewportRatio"; }
inline const char* positionTypeName(const QCP::Pixels&) { return "QCP::Pixels"; }
inline const char* positionTypeName(const QCP::AnchorOffset&) { return "QCP::AnchorOffset"; }
inline const char* positionTypeName(const QCP::DataOffset&) { return "QCP::DataOffset"; }
inline const char* positionTypeName(const QCP::RatioOffset&) { return "QCP::RatioOffset"; }
inline const char* positionTypeName(const QCP::DataXRatioY&) { return "QCP::DataXRatioY"; }
inline const char* positionTypeName(const QCP::RatioXDataY&) { return "QCP::RatioXDataY"; }

// Sets \a position to the Python object as \a Point when the object is one, and reports whether it was.
template <typename Point>
bool pointFromPython(PyObject* object, QCP::Position& position)
{
    SbkConverter* converter = Shiboken::Conversions::getConverter(positionTypeName(Point {}));
    if (!converter || !Shiboken::Conversions::isPythonToCppConvertible(converter, object))
        return false;
    Point point;
    Shiboken::Conversions::pythonToCppCopy(converter, object, &point);
    position = point;
    return true;
}

// A copy of the value a Python object holds, when the object is a \a typeName (a value type of the typesystem).
// Another object is a TypeError, and false is returned.
template <typename Value>
bool copyValueFromPython(const char* typeName, PyObject* object, Value& value)
{
    SbkConverter* converter = Shiboken::Conversions::getConverter(typeName);
    if (converter && Shiboken::Conversions::isPythonToCppConvertible(converter, object)) {
        Shiboken::Conversions::pythonToCppCopy(converter, object, &value);
        return true;
    }
    PyErr_Format(PyExc_TypeError, "expected a %s", typeName);
    return false;
}

// The capabilities a constructor call names: None or nothing is \a fallback (the C++ default), a QCP.Capability or an
// OR of them is itself. False with the error set when it is anything else.
inline bool capabilitiesArgument(PyObject* object, QCP::Capabilities fallback, QCP::Capabilities& capabilities)
{
    if (!object || object == Py_None) {
        capabilities = fallback;
        return true;
    }
    return copyValueFromPython("QCP::Capabilities", object, capabilities);
}

// The position a Python object names: any of the nine QCP.Position forms. Another object is a TypeError, and
// false is returned.
inline bool positionFromPython(PyObject* object, QCP::Position& position)
{
    if (pointFromPython<QCP::Data>(object, position) || pointFromPython<QCP::AxisRatio>(object, position)
        || pointFromPython<QCP::ViewportRatio>(object, position) || pointFromPython<QCP::Pixels>(object, position)
        || pointFromPython<QCP::AnchorOffset>(object, position) || pointFromPython<QCP::DataOffset>(object, position)
        || pointFromPython<QCP::RatioOffset>(object, position) || pointFromPython<QCP::DataXRatioY>(object, position)
        || pointFromPython<QCP::RatioXDataY>(object, position))
        return true;
    PyErr_SetString(PyExc_TypeError, "a position must be a QCP.Data, QCP.AxisRatio, QCP.ViewportRatio, QCP.Pixels, "
                                     "QCP.AnchorOffset, QCP.DataOffset, QCP.RatioOffset, QCP.DataXRatioY or "
                                     "QCP.RatioXDataY");
    return false;
}

// What \a make gives for the positions the Python objects name, one per object, in order. Nullopt with the error
// set when an object is not a position, or when \a make set an error (it parses the other arguments, so a bad
// position is reported before a bad pen). The creators of the position-taking items all go through it.
template <typename Make, typename... Objects>
auto itemAtPositions(Make make, Objects... objects)
{
    using Positions = std::array<QCP::Position, sizeof...(Objects)>;
    using Item = decltype(std::apply(make, std::declval<Positions>()));
    Positions positions;
    std::size_t next = 0;
    if (!(positionFromPython(objects, positions[next++]) && ...))
        return std::optional<Item>();
    const Item item = std::apply(make, positions);
    return PyErr_Occurred() ? std::optional<Item>() : std::optional<Item>(item);
}

// The Python object of a position, in the form it is held.
inline PyObject* positionToPython(const QCP::Position& position)
{
    return std::visit(
        [](const auto& form) {
            return Shiboken::Conversions::copyToPython(Shiboken::Conversions::getConverter(positionTypeName(form)), &form);
        },
        position);
}

// numpy.empty looked up once: numpy keeps the function alive for the process.
inline PyObject* numpyEmpty()
{
    static PyObject* empty = nullptr;
    if (!empty) {
        Shiboken::AutoDecRef numpy(PyImport_ImportModule("numpy"));
        if (numpy.isNull())
            return nullptr;
        empty = PyObject_GetAttrString(numpy.object(), "empty");
    }
    return empty;
}

// Pixels as an (n, 2) float64 numpy array, x and y per row.
inline PyObject* numpyPoints(std::span<const QPointF> points)
{
    PyObject* empty = numpyEmpty();
    if (!empty)
        return nullptr;
    Shiboken::AutoDecRef shape(Py_BuildValue("(nn)", static_cast<Py_ssize_t>(points.size()), Py_ssize_t{2}));
    if (shape.isNull())
        return nullptr;
    Shiboken::AutoDecRef args(PyTuple_Pack(1, shape.object()));
    if (args.isNull())
        return nullptr;
    Shiboken::AutoDecRef result(PyObject_Call(empty, args.object(), nullptr));
    if (result.isNull())
        return nullptr;
    if (points.empty())
        return result.release();
    Py_buffer view {};
    if (PyObject_GetBuffer(result.object(), &view, PyBUF_WRITABLE | PyBUF_STRIDES | PyBUF_FORMAT) != 0)
        return nullptr;
    const bool expected = view.ndim == 2 && view.itemsize == static_cast<Py_ssize_t>(sizeof(double))
        && formatCodeOf(view) == 'd' && view.shape[0] == static_cast<Py_ssize_t>(points.size())
        && view.shape[1] == 2 && view.strides[0] == static_cast<Py_ssize_t>(2 * sizeof(double))
        && view.strides[1] == static_cast<Py_ssize_t>(sizeof(double));
    if (!expected) {
        PyBuffer_Release(&view);
        PyErr_SetString(PyExc_RuntimeError, "numpy.empty gave an array of an unexpected layout");
        return nullptr;
    }
    auto* data = static_cast<double*>(view.buf);
    for (std::size_t i = 0; i < points.size(); ++i) {
        data[2 * i] = points[i].x();
        data[2 * i + 1] = points[i].y();
    }
    PyBuffer_Release(&view);
    return result.release();
}

// A transform's span map through Python: keys and values are 1-D numeric array-likes of equal length;
// the result is an (n, 2) float64 numpy array of pixels.
inline PyObject* transformMapToNumpy(const QCPTransform& transform, PyObject* keysObject, PyObject* valuesObject)
{
    const auto keysColumn = neoqcpColumn(keysObject, "keys");
    if (!keysColumn)
        return nullptr;
    const auto valuesColumn = neoqcpColumn(valuesObject, "values");
    if (!valuesColumn)
        return nullptr;
    if (sizeOf(*keysColumn) != sizeOf(*valuesColumn)) {
        PyErr_SetString(PyExc_ValueError, "keys and values must have equal length");
        return nullptr;
    }
    const std::vector<double> keys = asDoubles(keysColumn->numbers);
    const std::vector<double> values = asDoubles(valuesColumn->numbers);
    std::vector<QPointF> pixels(keys.size());
    transform.map(std::span<const double>(keys.data(), keys.size()), std::span<const double>(values.data(), values.size()),
                  std::span<QPointF>(pixels.data(), pixels.size()));
    return numpyPoints(pixels);
}

#endif
