// The value columns of a plot call: the columns of an array, the keys they share, the source a graph reads them through,
// and the calls a graph's feed queues with them.
// Included through glue-data.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_COLUMNS_H
#define NEOQCP_BINDINGS_GLUE_COLUMNS_H

#include <qcustomplot.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <optional>
#include <source_location>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>
#include "glue-buffers.h"

// values[:, j], a new reference (null with the error set).
inline PyObject* columnAt(PyObject* values, Py_ssize_t j)
{
    PyObject* all = PySlice_New(nullptr, nullptr, nullptr);
    PyObject* index = PyLong_FromSsize_t(j);
    PyObject* key = all && index ? PyTuple_Pack(2, all, index) : nullptr;
    Py_XDECREF(all);
    Py_XDECREF(index);
    if (!key)
        return nullptr;
    PyObject* column = PyObject_GetItem(values, key);
    Py_DECREF(key);
    return column;
}

// The number of dimensions of \a object, or -1 when it has none (a list, say).
inline Py_ssize_t dimensionsOf(PyObject* object)
{
    Shiboken::AutoDecRef ndim(PyObject_GetAttrString(object, "ndim"));
    if (ndim.isNull()) {
        PyErr_Clear();
        return -1;
    }
    const Py_ssize_t dimensions = PyLong_AsSsize_t(ndim.object());
    if (dimensions == -1 && PyErr_Occurred()) {
        PyErr_Clear();
        return -1;
    }
    return dimensions;
}

// One number: a Python float or int, or a numpy number scalar (a 0-d integer or float). Not a bool.
inline bool isOneNumber(PyObject* object)
{
    if (PyBool_Check(object))
        return false;
    if (PyFloat_Check(object) || PyLong_Check(object))
        return true;
    return std::string_view("iuf").find(dtypeKindOf(object)) != std::string_view::npos && dimensionsOf(object) == 0;
}

// The value columns of \a values: one per column of a 2-D array, the array itself when it is 1-D.
// Every column of one array has one element type (they are all views, or all copies), which the
// source dispatch relies on.
inline std::optional<std::vector<NeoqcpColumn>> neoqcpColumns(PyObject* values, const char* name)
{
    if (dimensionsOf(values) != 2) {
        auto column = neoqcpColumn(values, name);
        if (!column)
            return std::nullopt;
        std::vector<NeoqcpColumn> single;
        single.push_back(std::move(*column));
        return single;
    }
    Shiboken::AutoDecRef shape(PyObject_GetAttrString(values, "shape"));
    if (shape.isNull())
        return std::nullopt;
    const Py_ssize_t count = PyLong_AsSsize_t(PyTuple_GetItem(shape.object(), 1));
    if (count <= 0) {
        PyErr_Format(PyExc_ValueError, "%s needs at least one column", name);
        return std::nullopt;
    }
    std::vector<NeoqcpColumn> columns;
    for (Py_ssize_t j = 0; j < count; ++j) {
        Shiboken::AutoDecRef column(columnAt(values, j));
        if (column.isNull())
            return std::nullopt;
        auto converted = neoqcpColumn(column.object(), name);
        if (!converted)
            return std::nullopt;
        columns.push_back(std::move(*converted));
    }
    return columns;
}

inline std::size_t sizeOf(const NeoqcpColumn& column)
{
    return std::visit([](const auto& numbers) { return numbers.size(); }, column.numbers);
}

// True when every value column has as many entries as the keys.
inline bool hasKeyLength(const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    return std::ranges::all_of(columns, [&](const NeoqcpColumn& column) {
        return sizeOf(column) == sizeOf(keys);
    });
}

struct NeoqcpRows {
    NeoqcpColumn keys;
    std::vector<NeoqcpColumn> columns;
};

// The rows of a data call: \a readColumns reads the values. Nullopt with the error set when an input is not
// numbers or the lengths differ.
template <typename ReadColumns>
std::optional<NeoqcpRows> neoqcpRows(PyObject* keys, PyObject* values, ReadColumns readColumns)
{
    auto keyColumn = neoqcpColumn(keys, "keys");
    if (!keyColumn)
        return std::nullopt;
    auto columns = readColumns(values, "values");
    if (!columns)
        return std::nullopt;
    if (!hasKeyLength(*keyColumn, *columns)) {
        PyErr_SetString(PyExc_ValueError, "keys and values must have equal length");
        return std::nullopt;
    }
    return NeoqcpRows { std::move(*keyColumn), std::move(*columns) };
}

template <typename Span>
using SpanValue = std::remove_const_t<typename Span::element_type>;

// Keys a view can serve: finite and sorted, which the data source's searches rely on.
template <typename K>
bool isViewable(std::span<const K> keys)
{
    return std::ranges::is_sorted(keys)
        && std::ranges::all_of(keys, [](K key) { return std::isfinite(static_cast<double>(key)); });
}

inline qcp::Keeper keeperOf(const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    auto guards = std::make_shared<std::vector<std::shared_ptr<const void>>>();
    guards->push_back(keys.guard);
    for (const NeoqcpColumn& column : columns)
        guards->push_back(column.guard);
    return qcp::Keeper(std::move(guards));
}

template <typename K, typename V>
std::shared_ptr<QCPDataSource> viewSource(const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    std::vector<std::span<const V>> values;
    values.reserve(columns.size());
    for (const NeoqcpColumn& column : columns)
        values.push_back(std::get<std::span<const V>>(column.numbers));
    return std::make_shared<QCPSoADataSource<std::span<const K>, std::span<const V>>>(
        std::get<std::span<const K>>(keys.numbers), std::move(values), keeperOf(keys, columns));
}

inline std::vector<double> asDoubles(const NeoqcpNumbers& numbers)
{
    return std::visit([](const auto& span) { return std::vector<double>(span.begin(), span.end()); }, numbers);
}

inline std::vector<std::vector<double>> copiesOf(const std::vector<NeoqcpColumn>& columns)
{
    std::vector<std::vector<double>> copies;
    copies.reserve(columns.size());
    for (const NeoqcpColumn& column : columns)
        copies.push_back(asDoubles(column.numbers));
    return copies;
}

// The view over the arrays when every input is a buffer and the keys are finite and sorted; nullptr
// otherwise.
inline std::shared_ptr<QCPDataSource> viewSourceOf(const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    if (keys.copied || std::ranges::any_of(columns, &NeoqcpColumn::copied))
        return nullptr;
    return std::visit([&](auto keySpan) -> std::shared_ptr<QCPDataSource> {
        if (!isViewable(keySpan))
            return nullptr;
        return std::visit([&](auto valueSpan) -> std::shared_ptr<QCPDataSource> {
            return viewSource<SpanValue<decltype(keySpan)>, SpanValue<decltype(valueSpan)>>(keys, columns);
        }, columns.front().numbers);
    }, keys.numbers);
}

// Gives the graph its data, through the thread guard every data call has. A view when the input allows
// it; otherwise the graph's own copy, sorted and finite-checked by setData() as it always was. A later edit
// of a view copies it first: see ownDataForEdit().
inline void setDataInPlace(QCPGraph& graph, const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(graph, );
    if (auto view = viewSourceOf(keys, columns)) {
        graph.setDataSource(std::move(view));
        return;
    }
    graph.setData(asDoubles(keys.numbers), copiesOf(columns));
}

// Copies the rows an edit applies to, a staged swap's or the displayed ones, into data the graph owns. setData()
// sorts the keys, or refuses them with a warning.
inline void setCopyOfEditedRows(QCPGraph& graph)
{
    const auto edited = graph.editedDataSource();
    std::vector<double> keys;
    keys.reserve(static_cast<std::size_t>(edited.size()));
    std::vector<std::vector<double>> columns(static_cast<std::size_t>(edited.columnCount()));
    for (auto& column : columns)
        column.reserve(static_cast<std::size_t>(edited.size()));
    for (qsizetype i = 0; i < edited.size(); ++i) {
        keys.push_back(edited.keyAt(i));
        for (std::size_t c = 0; c < columns.size(); ++c)
            columns[c].push_back(edited.valueAt(static_cast<int>(c), i));
    }
    graph.setData(std::move(keys), std::move(columns));
}

// A graph whose data is a view of a caller's array cannot grow. Its first edit, an append of \a rows or a
// removal (0), copies the viewed rows into the graph's own data, which the edit then changes. A caller who has
// changed the keys in place since setData() may have left them unsorted: then the copy is new data.
inline void ownDataForEdit(QCPGraph& graph, qsizetype rows)
{
    // From another thread the data belongs to the GUI thread: leave it alone, and the edit that follows reports
    // the refusal.
    if (qcp::onObjectThread(graph) && !qcp::detail::ownRowsNow(graph, rows))
        setCopyOfEditedRows(graph);
}

// A sequence of columns, [[...], [...]]: neither an array nor a string, and its first entry is a sequence.
inline bool isSequenceOfColumns(PyObject* values)
{
    if (!PySequence_Check(values) || PyUnicode_Check(values) || PyBytes_Check(values) || dimensionsOf(values) >= 0)
        return false;
    Shiboken::AutoDecRef first(PySequence_GetItem(values, 0));
    if (first.isNull()) {
        PyErr_Clear();
        return false;
    }
    return !isOneNumber(first.object()) && PySequence_Check(first.object());
}

// The columns of an append: what neoqcpColumns reads, or a sequence of columns.
inline std::optional<std::vector<NeoqcpColumn>> appendedColumns(PyObject* values, const char* name)
{
    if (!isSequenceOfColumns(values))
        return neoqcpColumns(values, name);
    Shiboken::AutoDecRef iterator(PyObject_GetIter(values));
    if (iterator.isNull())
        return std::nullopt;
    std::vector<NeoqcpColumn> columns;
    while (PyObject* item = PyIter_Next(iterator.object())) {
        Shiboken::AutoDecRef held(item);
        auto column = neoqcpColumn(item, name);
        if (!column)
            return std::nullopt;
        columns.push_back(std::move(*column));
    }
    if (PyErr_Occurred())
        return std::nullopt;
    return columns;
}

// The rows of \a values: one array per row of a 2-D array, else what appendedColumns() reads.
inline std::optional<std::vector<NeoqcpColumn>> rowsOfArray(PyObject* values, const char* name)
{
    if (dimensionsOf(values) != 2)
        return appendedColumns(values, name);
    Shiboken::AutoDecRef transposed(PyObject_GetAttrString(values, "T"));
    return transposed.isNull() ? std::nullopt : neoqcpColumns(transposed.object(), name);
}

inline QVector<double> asQVector(const NeoqcpColumn& column)
{
    return std::visit([](const auto& span) { return QVector<double>(span.begin(), span.end()); }, column.numbers);
}

// The feed calls below read and check their arguments on the calling thread, which holds the GIL. What they
// queue runs on the plot's thread, or is freed on either one, without it: so it holds C++ numbers, or a view
// whose guard (NeoqcpBuffer) takes the GIL itself.

inline bool feedData(const QCPGraphFeed& feed, PyObject* keys, PyObject* values)
{
    const auto rows = neoqcpRows(keys, values, neoqcpColumns);
    if (!rows)
        return false;
    if (auto view = viewSourceOf(rows->keys, rows->columns))
        feed.setDataSource(std::move(view));
    else
        feed.setData(asDoubles(rows->keys.numbers), copiesOf(rows->columns));
    return true;
}

// Applies \a edit, an append of \a rows or a removal (0), after the copy of a viewed array it needs. The scope
// holds the signals of that copy back until the edit is done: a slot may delete the graph.
template <typename Edit>
void editOwnData(QCPGraph& graph, qsizetype rows, const Edit& edit)
{
    const QCPEmissionScope scope;
    ownDataForEdit(graph, rows);
    edit(graph);
}

// The same through a feed. A big viewed array is copied by a worker, and an append then waits for room as any
// append of a feed: the call runs again after each wait.
template <typename Edit>
void feedEdit(const QCPGraphFeed& feed, qsizetype rows, Edit edit, std::source_location where)
{
    qcp::detail::post<QCPGraph>(
        feed,
        [rows, edit = std::move(edit)](QCPGraph& graph) {
            if (qcp::detail::waitForOwnRows(graph, rows))
                return;
            editOwnData(graph, rows, [&](QCPGraph& own) {
                if (!qcp::detail::waitForRoom(own, rows))
                    edit(own);
            });
        },
        where);
}

// The double of one number. Nullopt with the error set when it is too large, or not a number after all.
inline std::optional<double> doubleOf(PyObject* number)
{
    const double value = PyFloat_AsDouble(number);
    if (value == -1.0 && PyErr_Occurred())
        return std::nullopt;
    return value;
}

// A key that asks for one row: a number, or another object Python turns into one (a Decimal, say). Not a
// bool, and not an array: numpy arrays pass PyNumber_Check too.
inline bool isOneKey(PyObject* key)
{
    if (isOneNumber(key))
        return true;
    return PyNumber_Check(key) && !PySequence_Check(key) && !PyBool_Check(key) && dtypeKindOf(key) == '\0';
}

// The two readers of addData, shared by the graph and its feed. They hand \a apply the number of rows and the
// edit to make, a copyable call on the graph that holds no Python object. False with the error set, and
// nothing applied, when an argument is bad.

template <typename Apply>
bool appendRow(PyObject* key, PyObject* value, const Apply& apply)
{
    const auto newKey = doubleOf(key);
    if (!newKey)
        return false;
    if (isOneNumber(value)) {
        const auto number = doubleOf(value);
        if (!number)
            return false;
        apply(1, [k = *newKey, v = *number](QCPGraph& graph) { graph.addData(k, v); });
        return true;
    }
    const auto row = neoqcpColumn(value, "value");
    if (!row)
        return false;
    apply(1, [k = *newKey, numbers = asDoubles(row->numbers)](QCPGraph& graph) {
        graph.addData(k, std::span<const double>(numbers));
    });
    return true;
}

template <typename Apply>
bool appendRows(PyObject* keys, PyObject* values, bool alreadySorted, const Apply& apply)
{
    if (isOneKey(keys))
        return appendRow(keys, values, apply);
    const auto rows = neoqcpRows(keys, values, appendedColumns);
    if (!rows)
        return false;
    std::vector<QVector<double>> columns;
    std::ranges::transform(rows->columns, std::back_inserter(columns), asQVector);
    auto newKeys = asQVector(rows->keys);
    const qsizetype count = newKeys.size();
    apply(count, [newKeys = std::move(newKeys), columns = std::move(columns), alreadySorted](QCPGraph& graph) {
        graph.addData(newKeys, columns, alreadySorted);
    });
    return true;
}

#endif
