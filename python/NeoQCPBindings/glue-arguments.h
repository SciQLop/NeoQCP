// The keyword arguments of a call: numbers, pens, brushes, gradients and the options structs built from them.
// Included through glue-data.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_ARGUMENTS_H
#define NEOQCP_BINDINGS_GLUE_ARGUMENTS_H

#include <qcustomplot.h>
#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>
#include "glue-buffers.h"
#include "glue-columns.h"

// The numbers of a 1-D Python array-like as doubles, or nullopt with the error set.
inline std::optional<std::vector<double>> doublesOf(PyObject* object, const char* name)
{
    const auto column = neoqcpColumn(object, name);
    if (!column)
        return std::nullopt;
    return asDoubles(column->numbers);
}

// One 1-D array-like per key, as the doubles of each. Nullopt with the error set.
inline std::optional<std::vector<std::vector<double>>> samplesPerKeyOf(PyObject* object)
{
    Shiboken::AutoDecRef iterator(PyObject_GetIter(object));
    if (iterator.isNull())
        return std::nullopt;
    std::vector<std::vector<double>> samples;
    while (PyObject* item = PyIter_Next(iterator.object())) {
        Shiboken::AutoDecRef element(item);
        const auto values = doublesOf(item, "samples");
        if (!values)
            return std::nullopt;
        samples.push_back(*values);
    }
    if (PyErr_Occurred())
        return std::nullopt;
    return samples;
}

// The items of any iterable as a tuple; empty with a TypeError saying `message` for anything else.
inline Shiboken::AutoDecRef itemsOf(PyObject* object, const char* message)
{
    PyObject* items = PySequence_Tuple(object);
    if (!items && PyErr_ExceptionMatches(PyExc_TypeError))
        PyErr_SetString(PyExc_TypeError, message);
    return Shiboken::AutoDecRef(items);
}

// The strings of a sequence of names; a TypeError for anything else, a single string included.
inline bool namesOf(PyObject* object, QStringList& out)
{
    out.clear();
    const char* message = "names must be a sequence of strings";
    if (PyUnicode_Check(object)) {
        PyErr_SetString(PyExc_TypeError, message);
        return false;
    }
    const auto names = itemsOf(object, message);
    if (names.isNull())
        return false;
    bool strings = true;
    for (Py_ssize_t i = 0; strings && i < PyTuple_Size(names.object()); ++i) {
        PyObject* item = PyTuple_GetItem(names.object(), i);
        Py_ssize_t size = 0;
        const char* utf8 = PyUnicode_Check(item) ? PyUnicode_AsUTF8AndSize(item, &size) : nullptr;
        if (utf8)
            out.append(QString::fromUtf8(utf8, qsizetype(size)));
        else
            strings = false;
    }
    if (!strings)
        PyErr_SetString(PyExc_TypeError, message);
    return strings;
}

// Whether two arrays have the same length; otherwise a ValueError is set and false returned.
inline bool hasSameLength(const std::vector<double>& first, const std::vector<double>& second)
{
    if (first.size() == second.size())
        return true;
    PyErr_SetString(PyExc_ValueError, "the arrays must have equal length");
    return false;
}

// A keyword argument is given when it is neither absent nor None.
inline bool isGiven(PyObject* object)
{
    return object && object != Py_None;
}

// A value of a Qt type, None without one.
inline PyObject* valueToPython(const char* type, const void* value)
{
    if (!value)
        Py_RETURN_NONE;
    SbkConverter* converter = Shiboken::Conversions::getConverter(type);
    if (converter)
        return Shiboken::Conversions::copyToPython(converter, value);
    PyErr_Format(PyExc_RuntimeError, "no converter for %s", type);
    return nullptr;
}

// Takes the references of the members. Null with the error of the first that could not be made.
inline PyObject* dictOf(std::initializer_list<std::pair<const char*, PyObject*>> members)
{
    PyObject* dict = PyDict_New();
    bool whole = dict;
    for (const auto& [name, member] : members) {
        whole = whole && member && PyDict_SetItemString(dict, name, member) == 0;
        Py_XDECREF(member);
    }
    if (whole)
        return dict;
    Py_XDECREF(dict);
    return nullptr;
}

// A number a call names, when it is given. False with the error set when it is not a number.
inline bool optionalNumber(PyObject* object, std::optional<double>& number)
{
    if (!isGiven(object))
        return true;
    const double value = PyFloat_AsDouble(object);
    if (value == -1.0 && PyErr_Occurred())
        return false;
    number = value;
    return true;
}

// A flag that None or nothing leaves out. False with the error set when \a object is no bool.
inline bool optionalFlag(PyObject* object, const char* name, std::optional<bool>& flag)
{
    if (!isGiven(object))
        return true;
    if (!PyBool_Check(object)) {
        PyErr_Format(PyExc_TypeError, "%s must be True, False or None, got %s", name, Py_TYPE(object)->tp_name);
        return false;
    }
    flag = object == Py_True;
    return true;
}

// The options of a fit, from its keywords. A bare number is no bool: rescale(0.1) is refused instead of read as True.
inline bool flagArgument(PyObject* object, const char* name, bool& flag)
{
    std::optional<bool> given;
    if (!optionalFlag(object, name, given))
        return false;
    flag = given.value_or(flag);
    return true;
}

inline bool rescaleArguments(PyObject* onlyVisible, PyObject* margin, QCPRescaleOptions& options)
{
    return flagArgument(onlyVisible, "onlyVisible", options.onlyVisible) && optionalNumber(margin, options.margin);
}

inline bool fitArguments(PyObject* onlyEnlarge, PyObject* inKeyRange, QCPValueFitOptions& options)
{
    return flagArgument(onlyEnlarge, "onlyEnlarge", options.onlyEnlarge)
        && flagArgument(inKeyRange, "inKeyRange", options.inKeyRange);
}

// The brush a call names. None or nothing is no brush (the item's own). Anything else a QBrush converts from is
// a brush: a QBrush, a QColor, a Qt.GlobalColor or a gradient. False with the error set when it is none of those.
// As for pens, a pointer conversion would take only a QBrush.
inline bool brushArgument(PyObject* object, std::optional<QBrush>& brush)
{
    brush.reset();
    if (!isGiven(object))
        return true;
    if (!Shiboken::Conversions::isPythonToCppValueConvertible(Shiboken::SbkType<QBrush>(), object)) {
        PyErr_SetString(PyExc_TypeError, "brush must be a QBrush or a QColor");
        return false;
    }
    QBrush converted;
    Shiboken::Conversions::pythonToCppCopy(Shiboken::SbkType<QBrush>(), object, &converted);
    brush = converted;
    return true;
}

//! A sequence of brushes or colours, None for an empty one.
inline bool brushesArgument(PyObject* object, std::vector<QBrush>& brushes)
{
    if (!object || object == Py_None)
        return true;
    if (!PySequence_Check(object))
    {
        PyErr_SetString(PyExc_TypeError, "brushes must be a sequence of brushes or colours");
        return false;
    }
    const Py_ssize_t count = PySequence_Size(object);
    for (Py_ssize_t i = 0; i < count; ++i)
    {
        PyObject* item = PySequence_GetItem(object, i);
        std::optional<QBrush> brush;
        const bool read = item && brushArgument(item, brush);
        Py_XDECREF(item);
        if (!read)
            return false;
        if (!brush)
        {
            PyErr_SetString(PyExc_TypeError, "brushes must hold brushes or colours, not None");
            return false;
        }
        brushes.push_back(*brush);
    }
    return count >= 0;
}

// The pen a call names. None or nothing is no pen (the item's own). Anything else a QPen converts from is a
// pen: a QPen, a Qt.PenStyle or a QColor. False with the error set when it is none of those. A pointer
// conversion would take only a QPen, so the pen arrives as the object and converts here.
inline bool penArgument(PyObject* object, std::optional<QPen>& pen)
{
    pen.reset();
    if (!isGiven(object))
        return true;
    if (!Shiboken::Conversions::isPythonToCppValueConvertible(Shiboken::SbkType<QPen>(), object)) {
        PyErr_SetString(PyExc_TypeError, "pen must be a QPen, a Qt.PenStyle or a QColor");
        return false;
    }
    QPen converted;
    Shiboken::Conversions::pythonToCppCopy(Shiboken::SbkType<QPen>(), object, &converted);
    pen = converted;
    return true;
}

// The two bubble diameters of a call: None keeps the defaults, any sequence of two numbers sets them.
inline bool bubbleDiametersOf(PyObject* object, std::pair<QCP::PixelLength, QCP::PixelLength>& out)
{
    if (!isGiven(object))
        return true;
    const auto numbers = itemsOf(object, "diameters must be a pair of numbers");
    if (numbers.isNull())
        return false;
    if (PyTuple_Size(numbers.object()) != 2) {
        PyErr_SetString(PyExc_ValueError, "diameters needs two numbers");
        return false;
    }
    const double minimum = PyFloat_AsDouble(PyTuple_GetItem(numbers.object(), 0));
    if (minimum == -1.0 && PyErr_Occurred())
        return false;
    const double maximum = PyFloat_AsDouble(PyTuple_GetItem(numbers.object(), 1));
    if (maximum == -1.0 && PyErr_Occurred())
        return false;
    out = { QCP::PixelLength{minimum}, QCP::PixelLength{maximum} };
    return true;
}

// The gradient a colour map call names: a QCPColorGradient object, or a preset (QCPColorGradient.gp...). False
// with the error set when it is neither.
inline bool gradientArgument(PyObject* object, QCPColorGradient& gradient)
{
    if (!Shiboken::Conversions::isPythonToCppValueConvertible(Shiboken::SbkType<QCPColorGradient>(), object)) {
        PyErr_SetString(PyExc_TypeError, "gradient must be a QCPColorGradient or a gradient preset");
        return false;
    }
    Shiboken::Conversions::pythonToCppCopy(Shiboken::SbkType<QCPColorGradient>(), object, &gradient);
    return true;
}

//! Leaves \a gradient alone when none is given; false with a Python error for anything else.
inline bool optionalGradient(PyObject* object, std::optional<QCPColorGradient>& gradient)
{
    QCPColorGradient given;
    if (!isGiven(object))
        return true;
    if (!gradientArgument(object, given))
        return false;
    gradient = given;
    return true;
}

// The value a keyword pointer names, or nullopt (the item's own default) when it is null.
template <typename T>
std::optional<T> optionalOf(const T* value)
{
    return value ? std::optional<T>(*value) : std::nullopt;
}

inline QCPHandle<QCPAxis> axisHandle(QCPAxis* axis)
{
    return axis ? QCPHandle<QCPAxis>(axis) : QCPHandle<QCPAxis>();
}

// The options of a line call: a pen, a width (None keeps the pen's own), a name, a marker style and the axes.
inline bool lineOptionsFrom(QCPLineOptions& options, PyObject* pen, PyObject* width, const QString& name,
                            QCPScatterStyle* scatterStyle, QCPAxis* keyAxis, QCPAxis* valueAxis)
{
    std::optional<double> number;
    if (!optionalNumber(width, number) || !penArgument(pen, options.pen))
        return false;
    if (number)
        options.width = QCP::PixelLength { *number };
    options.name = name;
    if (scatterStyle)
        options.scatterStyle = *scatterStyle;
    options.keyAxis = axisHandle(keyAxis);
    options.valueAxis = axisHandle(valueAxis);
    return true;
}

// The options of a shape call: its outline pen and its fill brush, each kept at the item's own when null.
// False with the error set when one is something else.
inline bool shapeOptionsFrom(QCPShapeOptions& options, PyObject* pen, PyObject* brush)
{
    return penArgument(pen, options.pen) && brushArgument(brush, options.brush);
}

#endif
