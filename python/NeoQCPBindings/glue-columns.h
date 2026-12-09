// The value columns of a plot call: the columns of an array, the keys they share, and the source a graph reads them through.
// Included by bindings.h, after glue-buffers.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_COLUMNS_H
#define NEOQCP_BINDINGS_GLUE_COLUMNS_H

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

template <typename Span>
using SpanValue = std::remove_const_t<typename Span::element_type>;

// Keys a view can serve: finite and sorted, which the data source's searches rely on.
template <typename K>
bool isViewable(std::span<const K> keys)
{
    return std::ranges::is_sorted(keys)
        && std::ranges::all_of(keys, [](K key) { return std::isfinite(static_cast<double>(key)); });
}

inline std::shared_ptr<const void> guardOf(const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    auto guards = std::make_shared<std::vector<std::shared_ptr<const void>>>();
    guards->push_back(keys.guard);
    for (const NeoqcpColumn& column : columns)
        guards->push_back(column.guard);
    return guards;
}

template <typename K, typename V>
std::shared_ptr<QCPMultiDataSource> viewSource(const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    std::vector<std::span<const V>> values;
    values.reserve(columns.size());
    for (const NeoqcpColumn& column : columns)
        values.push_back(std::get<std::span<const V>>(column.numbers));
    return std::make_shared<QCPSoAMultiDataSource<std::span<const K>, std::span<const V>>>(
        std::get<std::span<const K>>(keys.numbers), std::move(values), guardOf(keys, columns));
}

inline std::vector<double> asDoubles(const NeoqcpNumbers& numbers)
{
    return std::visit([](const auto& span) { return std::vector<double>(span.begin(), span.end()); }, numbers);
}

// The view over the arrays when every input is a buffer and the keys are finite and sorted; nullptr
// otherwise.
inline std::shared_ptr<QCPMultiDataSource> viewSourceOf(const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    if (keys.copied || std::ranges::any_of(columns, &NeoqcpColumn::copied))
        return nullptr;
    return std::visit([&](auto keySpan) -> std::shared_ptr<QCPMultiDataSource> {
        if (!isViewable(keySpan))
            return nullptr;
        return std::visit([&](auto valueSpan) -> std::shared_ptr<QCPMultiDataSource> {
            return viewSource<SpanValue<decltype(keySpan)>, SpanValue<decltype(valueSpan)>>(keys, columns);
        }, columns.front().numbers);
    }, keys.numbers);
}

// Gives the graph its data, through the thread guard every data call has. A view when the input allows
// it; otherwise the graph's own copy, sorted and finite-checked by setData() as it always was. Only the
// owned copy keeps addData() working.
inline void setDataInPlace(QCPGraph& graph, const NeoqcpColumn& keys, const std::vector<NeoqcpColumn>& columns)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(graph, );
    if (auto view = viewSourceOf(keys, columns)) {
        graph.setDataSource(std::move(view));
        return;
    }
    std::vector<std::vector<double>> copied;
    copied.reserve(columns.size());
    for (const NeoqcpColumn& column : columns)
        copied.push_back(asDoubles(column.numbers));
    graph.setData(asDoubles(keys.numbers), std::move(copied));
}

// A graph whose data is a view of a caller's array cannot grow. Its first append or removal copies the rows
// into the graph's own data, which the edit then changes. A graph that already owns its data is left as it
// is. The copy is taken from the source the edit applies to: a staged swap's data, not the displayed one.
// A waterfall graph refuses appends and has nothing to copy: its edit is left to that refusal.
inline void ownDataForAppend(QCPGraph& graph)
{
    // From another thread the data source belongs to the GUI thread's deferred swap: leave it alone, and the
    // edit that follows reports the refusal.
    if (!qcp::onObjectThread(graph) || dynamic_cast<QCPWaterfallGraph*>(&graph))
        return;
    const auto edited = graph.editedDataSource();
    if (!edited.get() || dynamic_cast<const QCPGrowableMultiDataSource*>(edited.get()))
        return;
    std::vector<double> keys;
    keys.reserve(static_cast<std::size_t>(edited.size()));
    std::vector<std::vector<double>> columns(static_cast<std::size_t>(edited.columnCount()));
    for (auto& column : columns)
        column.reserve(static_cast<std::size_t>(edited.size()));
    for (int i = 0; i < edited.size(); ++i) {
        keys.push_back(edited.keyAt(i));
        for (std::size_t c = 0; c < columns.size(); ++c)
            columns[c].push_back(edited.valueAt(static_cast<int>(c), i));
    }
    graph.setData(std::move(keys), std::move(columns));
}

#endif
