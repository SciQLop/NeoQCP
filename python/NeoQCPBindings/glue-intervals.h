// The integer columns, labels and rows of an interval call.
// Included through glue-data.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_INTERVALS_H
#define NEOQCP_BINDINGS_GLUE_INTERVALS_H

#include <qcustomplot.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>
#include "glue-arguments.h"
#include "glue-buffers.h"

// The whole numbers an integer type holds, both ends included.
struct WholeRange
{
    qint64 lowest;
    qint64 highest;
};
inline constexpr WholeRange intRange { std::numeric_limits<qint32>::min(), std::numeric_limits<qint32>::max() };
inline constexpr WholeRange int64Range { std::numeric_limits<qint64>::min(), std::numeric_limits<qint64>::max() };

inline void setOutOfRange(const char* name)
{
    PyErr_Format(PyExc_ValueError, "%s out of range", name);
}

// One integer item (a Python int, a numpy integer: anything with __index__) read exactly: a double holds
// 53 bits, so an id above 2^53 would round. False with the error set: a failing __index__ keeps its own
// error, a value outside \a range is a ValueError.
inline bool exactWholeNumber(PyObject* item, const char* name, WholeRange range, qint64& out)
{
    Shiboken::AutoDecRef index(PyNumber_Index(item));
    if (index.isNull())
        return false;
    int overflow = 0;
    const long long number = PyLong_AsLongLongAndOverflow(index.object(), &overflow);
    if (number == -1 && PyErr_Occurred())
        return false;
    if (overflow || number < range.lowest || number > range.highest) {
        setOutOfRange(name);
        return false;
    }
    out = number;
    return true;
}

// One float item, which must be whole and inside \a range (a cast of such a double is undefined behaviour).
// False with the error set.
inline bool floatWholeNumber(PyObject* item, const char* name, WholeRange range, qint64& out)
{
    const double number = PyFloat_AsDouble(item);
    if (number == -1.0 && PyErr_Occurred()) {
        PyErr_Format(PyExc_TypeError, "%s must contain numbers, got %s", name, Py_TYPE(item)->tp_name);
        return false;
    }
    if (!std::isfinite(number) || number != std::trunc(number)) {
        PyErr_Format(PyExc_ValueError, "%s must be whole numbers", name);
        return false;
    }
    if (number < static_cast<double>(range.lowest) || number >= static_cast<double>(range.highest) + 1.0) {
        setOutOfRange(name);
        return false;
    }
    out = static_cast<qint64>(number);
    return true;
}

// An item read as an integer: a Python int or another integer type (numpy's). A float is not one.
inline bool isIntegerItem(PyObject* item)
{
    return PyLong_Check(item) || (!PyFloat_Check(item) && PyIndex_Check(item));
}

// The items of a contiguous integer buffer, checked against \a range without a Python object per item.
template <typename T>
bool wholeNumbersOfBuffer(const Py_buffer& view, const char* name, WholeRange range, std::vector<qint64>& out)
{
    const auto* items = static_cast<const T*>(view.buf);
    out.assign(items, items + view.len / sizeof(T));
    const bool inRange = std::ranges::all_of(
        std::span<const T>(items, out.size()),
        [&](T value) { return !std::cmp_less(value, range.lowest) && !std::cmp_greater(value, range.highest); });
    if (!inRange)
        setOutOfRange(name);
    return inRange;
}

// A contiguous native 1-D integer buffer of 4 or 8 bytes read in place: whether it was in range. nullopt
// when \a object is not such a buffer; the caller iterates it then.
inline std::optional<bool> wholeNumbersFromBuffer(PyObject* object, const char* name, WholeRange range,
                                                  std::vector<qint64>& out)
{
    const auto buffer = acquireBuffer(object);
    if (!buffer || buffer->view.ndim != 1 || !isContiguous(buffer->view))
        return std::nullopt;
    const bool isSigned = std::string_view("bhilq").find(formatCodeOf(buffer->view)) != std::string_view::npos;
    const bool isUnsigned = std::string_view("BHILQ").find(formatCodeOf(buffer->view)) != std::string_view::npos;
    const auto size = buffer->view.itemsize;
    if (!(isSigned || isUnsigned) || (size != 4 && size != 8))
        return std::nullopt;
    const auto read = size == 8 ? (isSigned ? wholeNumbersOfBuffer<qint64>
                                            : wholeNumbersOfBuffer<quint64>)
                                : (isSigned ? wholeNumbersOfBuffer<qint32>
                                            : wholeNumbersOfBuffer<quint32>);
    return read(buffer->view, name, range, out);
}

// The whole numbers of \a object inside \a range. False with the error set when one is not whole or out of range.
inline bool wholeNumbersIn(PyObject* object, const char* name, WholeRange range, std::vector<qint64>& out)
{
    if (refusesNonNumbers(object, name))
        return false;
    if (const auto fromBuffer = wholeNumbersFromBuffer(object, name, range, out))
        return *fromBuffer;
    Shiboken::AutoDecRef iterator(PyObject_GetIter(object));
    if (iterator.isNull())
        return false;
    out.clear();
    while (PyObject* next = PyIter_Next(iterator.object())) {
        Shiboken::AutoDecRef item(next);
        qint64 number = 0;
        if (!isPlainNumber(next) && refusesNonNumbers(next, name))
            return false;
        const bool read = isIntegerItem(next) ? exactWholeNumber(next, name, range, number)
                                              : floatWholeNumber(next, name, range, number);
        if (!read)
            return false;
        out.push_back(number);
    }
    return !PyErr_Occurred();
}

// An integer column of an interval call: the whole numbers of \a object, or \a count defaults (all 0, or 0..count-1
// when \a ascending).
inline bool wholeNumbersOf(PyObject* object, const char* name, std::size_t count, bool ascending, WholeRange range,
                           std::vector<qint64>& out)
{
    if (isGiven(object))
        return wholeNumbersIn(object, name, range, out);
    out.assign(count, 0);
    if (ascending)
        std::iota(out.begin(), out.end(), qint64 { 0 });
    return true;
}

// The labels of an interval call: none, or one string per row. False with the error set otherwise.
inline bool labelsOf(PyObject* object, QStringList& out)
{
    if (!isGiven(object))
        return true;
    Shiboken::AutoDecRef iterator(PyObject_GetIter(object));
    if (iterator.isNull())
        return false;
    while (PyObject* item = PyIter_Next(iterator.object())) {
        Shiboken::AutoDecRef label(item);
        Py_ssize_t size = 0;
        const char* utf8 = PyUnicode_Check(item) ? PyUnicode_AsUTF8AndSize(item, &size) : nullptr;
        if (!utf8) {
            if (!PyErr_Occurred())
                PyErr_SetString(PyExc_TypeError, "labels must be strings");
            return false;
        }
        out.append(QString::fromUtf8(utf8, static_cast<qsizetype>(size)));
    }
    return !PyErr_Occurred();
}

// The rows of an interval call as the column struct, checked as QCPIntervals::setData checks them (a ValueError
// here, where the C++ call would throw). Nullopt with the error set.
inline std::optional<qcp::intervals::Columns> intervalColumnsFrom(PyObject* start, PyObject* stop, PyObject* lane,
                                                                  PyObject* category, PyObject* ids, PyObject* labels)
{
    const auto starts = doublesOf(start, "start");
    const auto stops = doublesOf(stop, "stop");
    if (!starts || !stops || !hasSameLength(*starts, *stops))
        return std::nullopt;
    const std::size_t count = starts->size();
    std::vector<qint64> lanes, categories, rowIds;
    qcp::intervals::Columns columns;
    if (!wholeNumbersOf(lane, "lane", count, false, intRange, lanes)
        || !wholeNumbersOf(category, "category", count, false, intRange, categories)
        || !wholeNumbersOf(ids, "ids", count, true, int64Range, rowIds) || !labelsOf(labels, columns.labels))
        return std::nullopt;
    columns.start = *starts;
    columns.stop = *stops;
    columns.lane.assign(lanes.begin(), lanes.end());
    columns.category.assign(categories.begin(), categories.end());
    columns.ids = std::move(rowIds);
    if (const auto error = qcp::intervals::invalidColumns(columns)) {
        PyErr_SetString(PyExc_ValueError, error->c_str());
        return std::nullopt;
    }
    return columns;
}

#endif
