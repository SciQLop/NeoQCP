// Conversions for the value types of the coordinate family: plain numbers where the type has one
// number, and QCP::Length as the three forms it holds. Included through glue.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_TYPES_H
#define NEOQCP_BINDINGS_GLUE_TYPES_H

#include <qcustomplot.h>
#include <shiboken.h>
#include <cmath>
#include <utility>
#include <type_traits>

// A Python int or float, not a bool: bool is an int subclass and never names a length or an angle.
inline bool isPythonRealNumber(PyObject* object)
{
    return (PyLong_Check(object) && !PyBool_Check(object)) || PyFloat_Check(object);
}

inline double pythonRealNumber(PyObject* object)
{
    return PyFloat_AsDouble(object);
}

// An object of the bound class itself. The converter's own check also says yes to what converts implicitly
// (a tuple for a QCP::CellIndex), and those conversions call the readers below: asking it here would recurse.
inline bool isPythonValueType(const char* typeName, PyObject* object)
{
    SbkConverter* converter = Shiboken::Conversions::getConverter(typeName);
    return converter && PyObject_TypeCheck(object, Shiboken::Conversions::getPythonTypeObject(converter));
}

template <typename Value>
Value pythonValueType(const char* typeName, PyObject* object)
{
    SbkConverter* converter = Shiboken::Conversions::getConverter(typeName);
    Value value {};
    Shiboken::Conversions::pythonToCppCopy(converter, object, &value);
    return value;
}

inline bool isPythonLength(PyObject* object)
{
    return isPythonRealNumber(object) || isPythonValueType("QCP::PixelLength", object)
           || isPythonValueType("QCP::RatioLength", object);
}

inline QCP::Length lengthFromPython(PyObject* object)
{
    if (isPythonRealNumber(object))
        return QCP::Length { pythonRealNumber(object) };
    if (isPythonValueType("QCP::PixelLength", object))
        return QCP::Length { pythonValueType<QCP::PixelLength>("QCP::PixelLength", object) };
    return QCP::Length { pythonValueType<QCP::RatioLength>("QCP::RatioLength", object) };
}

inline PyObject* lengthToPython(const QCP::Length& length)
{
    return std::visit(
        [](const auto& form) -> PyObject* {
            using Form = std::decay_t<decltype(form)>;
            if constexpr (std::is_same_v<Form, double>)
                return PyFloat_FromDouble(form);
            else if constexpr (std::is_same_v<Form, QCP::PixelLength>)
                return Shiboken::Conversions::copyToPython(
                    Shiboken::Conversions::getConverter("QCP::PixelLength"), &form);
            else
                return Shiboken::Conversions::copyToPython(
                    Shiboken::Conversions::getConverter("QCP::RatioLength"), &form);
        },
        length.value());
}

inline bool numberFormatFromPython(PyObject* object, char& format)
{
    if (!object || object == Py_None) {
        format = 'g';
        return true;
    }
    if (PyUnicode_Check(object)) {
        Py_ssize_t length = 0;
        const char* text = PyUnicode_AsUTF8AndSize(object, &length);
        if (!text)
            return false;
        if (length != 1) {
            PyErr_SetString(PyExc_ValueError, "NumberFormat.format must be a single character");
            return false;
        }
        format = text[0];
        return true;
    }
    PyErr_SetString(PyExc_TypeError, "NumberFormat.format must be a single-character string");
    return false;
}

inline bool pixelLengthFromPython(PyObject* object, std::optional<QCP::PixelLength>& out)
{
    if (!object || object == Py_None)
    {
        out.reset();
        return true;
    }
    if (isPythonRealNumber(object))
    {
        out = QCP::PixelLength { pythonRealNumber(object) };
        return true;
    }
    if (isPythonValueType("QCP::PixelLength", object))
    {
        out = pythonValueType<QCP::PixelLength>("QCP::PixelLength", object);
        return true;
    }
    PyErr_SetString(PyExc_TypeError,
                    "a row height or column width is a QCP.PixelLength, a number or None");
    return false;
}

inline PyObject* optionalPixelLengthToPython(const std::optional<QCP::PixelLength>& value)
{
    if (!value)
        Py_RETURN_NONE;
    return Shiboken::Conversions::copyToPython(
        Shiboken::Conversions::getConverter("QCP::PixelLength"), &*value);
}

inline bool isPythonInt(PyObject* object)
{
    return PyLong_Check(object) && !PyBool_Check(object);
}

inline bool readInt(PyObject* object, int& out)
{
    if (!isPythonInt(object)) {
        PyErr_SetString(PyExc_TypeError, "cell indices must be integers");
        return false;
    }
    const long value = PyLong_AsLong(object);
    if (value == -1 && PyErr_Occurred())
        return false;
    if (!std::in_range<int>(value)) {
        PyErr_SetString(PyExc_OverflowError, "cell indices must fit in 32 bits");
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

inline bool readCellIndex(PyObject* object, QCP::CellIndex& out)
{
    if (isPythonValueType("QCP::CellIndex", object)) {
        out = pythonValueType<QCP::CellIndex>("QCP::CellIndex", object);
        return true;
    }
    if (!PyTuple_Check(object) || PyTuple_Size(object) != 2) {
        PyErr_SetString(PyExc_TypeError, "cell index must be a QCP.CellIndex or a (key, value) tuple");
        return false;
    }
    return readInt(PyTuple_GetItem(object, 0), out.key)
           && readInt(PyTuple_GetItem(object, 1), out.value);
}

inline bool readGridSize(PyObject* object, QCP::GridSize& out)
{
    if (isPythonValueType("QCP::GridSize", object)) {
        out = pythonValueType<QCP::GridSize>("QCP::GridSize", object);
        return true;
    }
    if (!PyTuple_Check(object) || PyTuple_Size(object) != 2) {
        PyErr_SetString(PyExc_TypeError, "grid size must be a QCP.GridSize or a (key, value) tuple");
        return false;
    }
    return readInt(PyTuple_GetItem(object, 0), out.key)
           && readInt(PyTuple_GetItem(object, 1), out.value);
}

inline bool isIntPairTuple(PyObject* object)
{
    return PyTuple_Check(object) && PyTuple_Size(object) == 2
           && isPythonInt(PyTuple_GetItem(object, 0))
           && isPythonInt(PyTuple_GetItem(object, 1));
}

inline bool isPythonCellIndexTuple(PyObject* object) { return isIntPairTuple(object); }
inline bool isPythonGridSizeTuple(PyObject* object) { return isIntPairTuple(object); }

inline QCP::CellIndex cellIndexFromPython(PyObject* object)
{
    QCP::CellIndex value;
    readCellIndex(object, value);
    return value;
}

inline QCP::GridSize gridSizeFromPython(PyObject* object)
{
    QCP::GridSize value;
    readGridSize(object, value);
    return value;
}

inline bool readRangeTuple(PyObject* object, QCPRange& out)
{
    if (PyTuple_Check(object) && PyTuple_Size(object) == 2
        && isPythonRealNumber(PyTuple_GetItem(object, 0))
        && isPythonRealNumber(PyTuple_GetItem(object, 1))) {
        out = QCPRange(pythonRealNumber(PyTuple_GetItem(object, 0)),
                       pythonRealNumber(PyTuple_GetItem(object, 1)));
        return true;
    }
    if (isPythonValueType("QCPRange", object)) {
        out = pythonValueType<QCPRange>("QCPRange", object);
        return true;
    }
    PyErr_SetString(PyExc_TypeError, "an extent range must be a QCPRange or a (lower, upper) tuple");
    return false;
}

inline bool readExtent(PyObject* object, QCP::Extent& out)
{
    if (!PyTuple_Check(object)) {
        PyErr_SetString(PyExc_TypeError, "extent must be a 4-number or 2-range tuple");
        return false;
    }
    if (PyTuple_Size(object) == 4) {
        double numbers[4] = {};
        for (Py_ssize_t i = 0; i < 4; ++i) {
            if (!isPythonRealNumber(PyTuple_GetItem(object, i))) {
                PyErr_SetString(PyExc_TypeError, "extent must be a 4-number tuple");
                return false;
            }
            numbers[i] = pythonRealNumber(PyTuple_GetItem(object, i));
        }
        out = QCP::Extent { QCPRange(numbers[0], numbers[1]), QCPRange(numbers[2], numbers[3]) };
        return true;
    }
    if (PyTuple_Size(object) == 2)
        return readRangeTuple(PyTuple_GetItem(object, 0), out.key)
               && readRangeTuple(PyTuple_GetItem(object, 1), out.value);
    PyErr_SetString(PyExc_TypeError, "extent must be a 4-number or 2-range tuple");
    return false;
}

inline bool isPythonExtentTuple(PyObject* object)
{
    if (!PyTuple_Check(object))
        return false;
    if (PyTuple_Size(object) == 4) {
        for (Py_ssize_t i = 0; i < 4; ++i)
            if (!isPythonRealNumber(PyTuple_GetItem(object, i)))
                return false;
        return true;
    }
    if (PyTuple_Size(object) != 2)
        return false;
    for (Py_ssize_t i = 0; i < 2; ++i) {
        PyObject* item = PyTuple_GetItem(object, i);
        if (PyTuple_Check(item) && PyTuple_Size(item) == 2
            && isPythonRealNumber(PyTuple_GetItem(item, 0))
            && isPythonRealNumber(PyTuple_GetItem(item, 1)))
            continue;
        if (isPythonValueType("QCPRange", item))
            continue;
        return false;
    }
    return true;
}

inline QCP::Extent extentFromPython(PyObject* object)
{
    QCP::Extent value;
    readExtent(object, value);
    return value;
}

inline bool readData(PyObject* object, QCP::Data& out)
{
    if (isPythonValueType("QCP::Data", object)) {
        out = pythonValueType<QCP::Data>("QCP::Data", object);
        return true;
    }
    if (PyTuple_Check(object) && PyTuple_Size(object) == 2
        && isPythonRealNumber(PyTuple_GetItem(object, 0))
        && isPythonRealNumber(PyTuple_GetItem(object, 1))) {
        out = QCP::Data { pythonRealNumber(PyTuple_GetItem(object, 0)),
                          pythonRealNumber(PyTuple_GetItem(object, 1)) };
        return true;
    }
    PyErr_SetString(PyExc_TypeError, "a coordinate must be a QCP.Data or a (key, value) tuple");
    return false;
}

inline QCP::Data dataFromPython(const char* function, PyObject* object)
{
    QCP::Data value;
    if (!readData(object, value))
        PyErr_Format(PyExc_TypeError, "%s expects a QCP.Data or a (key, value) tuple", function);
    return value;
}


inline bool installFloatSlot(PyTypeObject* type)
{
    Shiboken::AutoDecRef descriptor(PyObject_GetAttrString(reinterpret_cast<PyObject*>(type), "__float__"));
    if (!descriptor.object())
        return false;
    return PyObject_SetAttrString(reinterpret_cast<PyObject*>(type), "__float__", descriptor.object()) == 0;
}

// CPython only fills nb_float from a method table built before type creation; setting the method
// on the type afterwards makes the slot wrapper pick up the shiboken descriptor.
inline bool installFloatSlots()
{
    return installFloatSlot(Shiboken::SbkType<QCP::PixelLength>())
           && installFloatSlot(Shiboken::SbkType<QCP::Degrees>());
}
#endif
