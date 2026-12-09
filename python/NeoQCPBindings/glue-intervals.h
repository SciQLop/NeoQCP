// The integer columns, labels and rows of an interval call.
// Included by bindings.h, after glue-buffers.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_INTERVALS_H
#define NEOQCP_BINDINGS_GLUE_INTERVALS_H

#include <shiboken.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

// The whole numbers an integer type holds: [lowest, ceiling) as doubles, so the 64-bit ceiling (2^63) is exact.
struct WholeRange
{
    double lowest;
    double ceiling;
};
inline constexpr WholeRange intRange { -2147483648.0, 2147483648.0 };
inline constexpr WholeRange int64Range { -9223372036854775808.0, 9223372036854775808.0 };

// The whole numbers of \a object inside \a range. False with the error set when one is not whole or out of range
// (a cast of such a double is undefined behaviour).
inline bool wholeNumbersIn(PyObject* object, const char* name, WholeRange range, std::vector<qint64>& out)
{
    const auto numbers = doublesOf(object, name);
    if (!numbers)
        return false;
    out.clear();
    for (const double number : *numbers) {
        if (!std::isfinite(number) || number != std::trunc(number)) {
            PyErr_Format(PyExc_ValueError, "%s must be whole numbers", name);
            return false;
        }
        if (number < range.lowest || number >= range.ceiling) {
            PyErr_Format(PyExc_ValueError, "%s out of range", name);
            return false;
        }
        out.push_back(static_cast<qint64>(number));
    }
    return true;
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
