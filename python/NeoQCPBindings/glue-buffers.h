// Native glue for numeric columns: a Python array-like of a number type reaches the plot as a span over its
// own memory, and a guard keeps that memory alive for as long as the plot's data source does. Anything else
// (lists, non-contiguous views, other element types) is copied once. This file reads one column;
// glue-columns.h builds the plot sources from columns. Included by bindings.h, after qcustomplot.h.
#ifndef NEOQCP_BINDINGS_GLUE_BUFFERS_H
#define NEOQCP_BINDINGS_GLUE_BUFFERS_H

#include <shiboken.h>
#include <sbkpep.h>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <variant>
#include <vector>
#include "glue.h"

using NeoqcpNumbers = std::variant<std::span<const double>, std::span<const float>,
                                   std::span<const std::int8_t>, std::span<const std::int16_t>,
                                   std::span<const std::int32_t>, std::span<const std::int64_t>,
                                   std::span<const std::uint8_t>, std::span<const std::uint16_t>,
                                   std::span<const std::uint32_t>, std::span<const std::uint64_t>>;

// One 1-D column. The guard owns the memory the span points into. A copied column is one the plot
// has to own (its data is not the caller's), so it goes to an owned source.
struct NeoqcpColumn {
    NeoqcpNumbers numbers;
    std::shared_ptr<const void> guard;
    bool copied = false;
};

// The buffer of one array. Released when its guard dies, which may be on a worker thread: that takes
// the GIL. Once the interpreter is gone there is nothing to release it with, so it is skipped.
struct NeoqcpBuffer {
    Py_buffer view {};

    ~NeoqcpBuffer()
    {
        const WorkerRelease release;
        if (pythonIsGone())
            return;
        Shiboken::GilState gil;
        PyBuffer_Release(&view);
    }
};

// A byte-order prefix the host reads in place: native ('@', '='), or the host's own order. Any other
// order would read byte-swapped numbers, so such a buffer is copied through its elements instead.
inline bool isNativeOrderPrefix(char prefix)
{
    if (prefix == '@' || prefix == '=')
        return true;
    if (std::endian::native == std::endian::little)
        return prefix == '<';
    return prefix == '>' || prefix == '!';
}

// The format code of \a view as one character ('d' float64, 'l' int64 ...), or '\0' when the format is
// a struct, names another byte order, or is otherwise not one letter.
inline char formatCodeOf(const Py_buffer& view)
{
    std::string_view format = view.format ? view.format : "B";
    const bool hasPrefix = format.size() > 1 && std::string_view("@=<>!").find(format.front()) != std::string_view::npos;
    if (hasPrefix) {
        if (!isNativeOrderPrefix(format.front()))
            return '\0';
        format.remove_prefix(1);
    }
    return format.size() == 1 ? format.front() : '\0';
}

// The element type comes from the itemsize: 'l' is 8 bytes on Linux and 4 on Windows.
template <typename T>
NeoqcpColumn viewColumn(const std::shared_ptr<NeoqcpBuffer>& buffer)
{
    const Py_buffer& view = buffer->view;
    const auto count = static_cast<std::size_t>(view.len / view.itemsize);
    return { std::span<const T>(static_cast<const T*>(view.buf), count), buffer };
}

// simplify: a column read with a stride is copied once into a vector the guard owns. This covers lists,
// strided views, and 2-D C-order (n,k) values, whose columns are all strided: the one copy per column is
// the cost. The upgrade path is a strided span source, which reads those columns in place.
inline NeoqcpColumn ownedColumn(std::vector<double> values)
{
    auto owner = std::make_shared<std::vector<double>>(std::move(values));
    return { std::span<const double>(owner->data(), owner->size()), owner, true };
}

template <typename T>
NeoqcpColumn stridedColumn(const std::shared_ptr<NeoqcpBuffer>& buffer)
{
    const Py_buffer& view = buffer->view;
    std::vector<double> values;
    values.reserve(static_cast<std::size_t>(view.shape[0]));
    for (Py_ssize_t i = 0; i < view.shape[0]; ++i) {
        T element;
        std::memcpy(&element, static_cast<const char*>(view.buf) + i * view.strides[0], sizeof(T));
        values.push_back(static_cast<double>(element));
    }
    return ownedColumn(std::move(values));
}

// True when the elements sit back to back in C order: a 1-D column with unit stride, or a 2-D array in C order.
inline bool isContiguous(const Py_buffer& view)
{
    if (view.ndim == 1)
        return view.strides[0] == view.itemsize;
    return view.strides[1] == view.itemsize && view.strides[0] == view.shape[1] * view.itemsize;
}

template <typename T>
NeoqcpColumn bufferColumn(const std::shared_ptr<NeoqcpBuffer>& buffer)
{
    return isContiguous(buffer->view) ? viewColumn<T>(buffer) : stridedColumn<T>(buffer);
}

inline std::optional<NeoqcpColumn> integerColumn(const std::shared_ptr<NeoqcpBuffer>& buffer, bool isSigned)
{
    switch (buffer->view.itemsize) {
    case 1: return isSigned ? bufferColumn<std::int8_t>(buffer) : bufferColumn<std::uint8_t>(buffer);
    case 2: return isSigned ? bufferColumn<std::int16_t>(buffer) : bufferColumn<std::uint16_t>(buffer);
    case 4: return isSigned ? bufferColumn<std::int32_t>(buffer) : bufferColumn<std::uint32_t>(buffer);
    case 8: return isSigned ? bufferColumn<std::int64_t>(buffer) : bufferColumn<std::uint64_t>(buffer);
    default: return std::nullopt;
    }
}

// nullopt for a format the bindings do not read directly; the caller then iterates the object instead.
inline std::optional<NeoqcpColumn> formatColumn(const std::shared_ptr<NeoqcpBuffer>& buffer)
{
    switch (formatCodeOf(buffer->view)) {
    case 'd': return bufferColumn<double>(buffer);
    case 'f': return bufferColumn<float>(buffer);
    case 'b': case 'h': case 'i': case 'l': case 'q': return integerColumn(buffer, true);
    case 'B': case 'H': case 'I': case 'L': case 'Q': return integerColumn(buffer, false);
    default: return std::nullopt;
    }
}

// The buffer of \a object with strides allowed, or null (the error cleared) when it exports none.
// The view is filled in place: with PyBUF_STRIDES the exporter points view.strides at view.itemsize, so a
// copy of the struct would keep a pointer into the local it was copied from.
inline std::shared_ptr<NeoqcpBuffer> acquireBuffer(PyObject* object)
{
    auto buffer = std::make_shared<NeoqcpBuffer>();
    if (PyObject_GetBuffer(object, &buffer->view, PyBUF_STRIDES | PyBUF_FORMAT) != 0) {
        PyErr_Clear();
        return nullptr;
    }
    return buffer;
}

// The numpy dtype kind letter of \a object ('f' float, 'i' int ...), or '\0' when it has no dtype.
inline char dtypeKindOf(PyObject* object)
{
    Shiboken::AutoDecRef dtype(PyObject_GetAttrString(object, "dtype"));
    if (dtype.isNull()) {
        PyErr_Clear();
        return '\0';
    }
    Shiboken::AutoDecRef kind(PyObject_GetAttrString(dtype.object(), "kind"));
    const Py_UCS4 letter = kind.isNull() ? static_cast<Py_UCS4>(-1) : PyUnicode_ReadChar(kind.object(), 0);
    if (letter == static_cast<Py_UCS4>(-1)) {
        PyErr_Clear();
        return '\0';
    }
    return static_cast<char>(letter);
}

// Strings, bytes, booleans (Python's and numpy's), datetimes and timedeltas are not numbers: a TypeError, true when refused.
// Nor are dicts and sets: iterating one would read a dict's keys, or a set's numbers in any order.
inline bool refusesNonNumbers(PyObject* object, const char* name)
{
    const bool isRefusedType = PyBytes_Check(object) || PyUnicode_Check(object) || PyBool_Check(object)
        || PyDict_Check(object) || PyAnySet_Check(object);
    if (!isRefusedType && std::string_view("bMmSUVc").find(dtypeKindOf(object)) == std::string_view::npos)
        return false;
    PyErr_Format(PyExc_TypeError, "%s must be numbers, not %s", name, Py_TYPE(object)->tp_name);
    return true;
}

// A Python float (numpy's float64 is one) or an int that is not a bool: read without the dtype lookup
// refusesNonNumbers costs per item.
inline bool isPlainNumber(PyObject* item)
{
    return PyFloat_Check(item) || (PyLong_Check(item) && !PyBool_Check(item));
}

// simplify: a list, a tuple, or an element type the buffer path does not read is copied once, here.
// Reading those in place needs a strided span type in the data source; add it when copying shows up.
inline std::optional<NeoqcpColumn> copiedColumn(PyObject* object, const char* name)
{
    Shiboken::AutoDecRef iterator(PyObject_GetIter(object));
    if (iterator.isNull())
        return std::nullopt;
    std::vector<double> values;
    while (PyObject* item = PyIter_Next(iterator.object())) {
        Shiboken::AutoDecRef element(item);
        if (!isPlainNumber(item) && refusesNonNumbers(item, name))
            return std::nullopt;
        const double value = PyFloat_AsDouble(item);
        if (value == -1.0 && PyErr_Occurred()) {
            PyErr_Format(PyExc_TypeError, "%s must contain numbers, got %s", name, Py_TYPE(item)->tp_name);
            return std::nullopt;
        }
        values.push_back(value);
    }
    if (PyErr_Occurred())
        return std::nullopt;
    return ownedColumn(std::move(values));
}

// One 1-D numeric column of \a object: viewed in place when it is a buffer of a number type, copied
// once otherwise. Errors are set and nullopt returned.
inline std::optional<NeoqcpColumn> neoqcpColumn(PyObject* object, const char* name)
{
    // A creator reads all its arrays before it tests them: a later read must keep the first one's error.
    if (PyErr_Occurred())
        return std::nullopt;
    if (refusesNonNumbers(object, name))
        return std::nullopt;
    const auto buffer = acquireBuffer(object);
    if (!buffer)
        return copiedColumn(object, name);
    if (buffer->view.ndim != 1) {
        PyErr_Format(PyExc_ValueError, "%s must be 1-dimensional", name);
        return std::nullopt;
    }
    if (formatCodeOf(buffer->view) == '?') {
        PyErr_Format(PyExc_TypeError, "%s must be numbers, not bool", name);
        return std::nullopt;
    }
    if (auto column = formatColumn(buffer))
        return column;
    return copiedColumn(object, name);
}

#endif
