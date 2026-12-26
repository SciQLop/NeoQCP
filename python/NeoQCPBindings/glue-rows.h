// The rows of a one-dimensional plottable (bars, a curve, candles, boxes, a polar graph) read from Python: one
// array per member of the row, or one number per member for a single row. The plottable and its feed read
// their arguments with the same calls, on the calling thread; what a feed queues holds no Python object.
// Included through glue-data.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_ROWS_H
#define NEOQCP_BINDINGS_GLUE_ROWS_H

#include <qcustomplot.h>
#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>
#include "glue-buffers.h"
#include "glue-columns.h"
#include "glue-arguments.h"

struct NamedArgument {
    PyObject* object;
    const char* name;
};

inline QVector<double> asQVector(const std::vector<double>& numbers)
{
    return QVector<double>(numbers.begin(), numbers.end());
}

using NumberColumns = std::vector<std::vector<double>>;

// One column per argument, all of one length. Nullopt with the error set otherwise.
inline std::optional<NumberColumns> columnsOf(std::initializer_list<NamedArgument> arguments)
{
    NumberColumns columns;
    for (const NamedArgument& argument : arguments) {
        const auto column = neoqcpColumn(argument.object, argument.name);
        if (!column)
            return std::nullopt;
        columns.push_back(asDoubles(column->numbers));
        if (columns.back().size() != columns.front().size()) {
            PyErr_Format(PyExc_ValueError, "%s and %s must have equal length", arguments.begin()->name, argument.name);
            return std::nullopt;
        }
    }
    return columns;
}

// The same, and one number per argument is a column of one.
inline std::optional<NumberColumns> addedColumnsOf(std::initializer_list<NamedArgument> arguments)
{
    if (!isOneKey(arguments.begin()->object))
        return columnsOf(arguments);
    NumberColumns columns;
    for (const NamedArgument& argument : arguments) {
        const auto number = doubleOf(argument.object);
        if (!number)
            return std::nullopt;
        columns.push_back({ *number });
    }
    return columns;
}

template <typename Row, std::size_t... Member>
std::vector<Row> rowsOf(const NumberColumns& columns, std::index_sequence<Member...>)
{
    std::vector<Row> rows;
    rows.reserve(columns.front().size());
    for (std::size_t i = 0; i < columns.front().size(); ++i)
        rows.push_back(Row { columns[Member][i]... });
    return rows;
}

template <typename Row>
std::vector<Row> rowsOf(const NumberColumns& columns)
{
    return rowsOf<Row>(columns, std::make_index_sequence<qcp::valueColumnsOf<Row> + 1> {});
}

// The value columns of \a values as doubles, one vector per column.
inline std::optional<NumberColumns> columnCopiesOf(PyObject* values, const char* name)
{
    const auto columns = appendedColumns(values, name);
    if (!columns)
        return std::nullopt;
    return copiesOf(*columns);
}

// A list or tuple of category names. False, with no error set, for anything else.
inline bool stringListOf(PyObject* object, QStringList& out)
{
    out.clear();
    if (!PyList_Check(object) && !PyTuple_Check(object))
        return false;
    const Py_ssize_t size = PySequence_Size(object);
    if (size <= 0)
        return false;
    PyObject* first = PySequence_GetItem(object, 0);
    const bool strings = first && PyUnicode_Check(first);
    Py_XDECREF(first);
    if (!strings)
        return false;
    for (Py_ssize_t i = 0; i < size; ++i) {
        PyObject* item = PySequence_GetItem(object, i);
        Py_ssize_t size = 0;
        const char* utf8 = item && PyUnicode_Check(item) ? PyUnicode_AsUTF8AndSize(item, &size) : nullptr;
        if (!utf8) {
            Py_XDECREF(item);
            if (!PyErr_Occurred())
                PyErr_SetString(PyExc_TypeError, "category names must be strings");
            return false;
        }
        out.append(QString::fromUtf8(utf8, static_cast<qsizetype>(size)));
        Py_DECREF(item);
    }
    return true;
}

// \a plottable is the plottable or its feed.
template <typename Row, typename Plottable>
bool setRows(Plottable& plottable, std::initializer_list<NamedArgument> arguments, bool alreadySorted)
{
    const auto columns = columnsOf(arguments);
    if (!columns)
        return false;
    plottable.setData(rowsOf<Row>(*columns), alreadySorted);
    return true;
}

template <typename Row, typename Plottable>
bool addRows(Plottable& plottable, std::initializer_list<NamedArgument> arguments, bool alreadySorted)
{
    const auto columns = addedColumnsOf(arguments);
    if (!columns)
        return false;
    plottable.addData(rowsOf<Row>(*columns), alreadySorted);
    return true;
}

// addData of the boxes: rows, or one box with its outliers.
template <typename Plottable>
bool addBoxes(Plottable& boxes, std::initializer_list<NamedArgument> arguments, PyObject* outliers)
{
    const auto columns = addedColumnsOf(arguments);
    if (!columns)
        return false;
    const auto rows = rowsOf<QCPStatisticalBoxData>(*columns);
    if (!isGiven(outliers)) {
        boxes.addData(rows);
        return true;
    }
    const auto beyond = neoqcpColumn(outliers, "outliers");
    if (!beyond)
        return false;
    if (rows.size() != 1) {
        PyErr_SetString(PyExc_ValueError, "outliers belong to one box: add the boxes that have some one by one");
        return false;
    }
    const QCPStatisticalBoxData& box = rows.front();
    boxes.addData(box.key, box.minimum, box.lowerQuartile, box.median, box.upperQuartile, box.maximum, asQVector(*beyond));
    return true;
}

// The columns of a histogram: any number of values, the same in each.
inline bool haveOneLength(const std::vector<NeoqcpColumn>& columns)
{
    if (columns.empty() || hasKeyLength(columns.front(), columns))
        return true;
    PyErr_SetString(PyExc_ValueError, "the columns must have equal length");
    return false;
}

template <typename Histogram>
bool addValues(Histogram& histogram, PyObject* values)
{
    if (isOneKey(values)) {
        const auto value = doubleOf(values);
        if (value)
            histogram.addData(*value);
        return value.has_value();
    }
    const auto columns = appendedColumns(values, "values");
    if (!columns || !haveOneLength(*columns))
        return false;
    std::vector<QVector<double>> copies;
    std::ranges::transform(*columns, std::back_inserter(copies), [](const NeoqcpColumn& column) { return asQVector(column); });
    histogram.addData(std::move(copies));
    return true;
}

#endif
