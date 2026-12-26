// Conversions for the value types of the coordinate family: plain numbers where the type has one
// number, and QCP::Length as the three forms it holds. Included through glue.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_TYPES_H
#define NEOQCP_BINDINGS_GLUE_TYPES_H

#include <qcustomplot.h>
#include <shiboken.h>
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

inline bool isPythonValueType(const char* typeName, PyObject* object)
{
    SbkConverter* converter = Shiboken::Conversions::getConverter(typeName);
    return converter && Shiboken::Conversions::isPythonToCppConvertible(converter, object);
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

#endif
