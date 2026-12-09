// Native glue for numeric columns: a Python array-like of a number type reaches the plot as a span over its
// own memory, and a guard keeps that memory alive for as long as the plot's data source does. Anything else
// (lists, non-contiguous views, other element types) is copied once into the graph's own, owned data.
// Included by bindings.h, after qcustomplot.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_BUFFERS_H
#define NEOQCP_BINDINGS_GLUE_BUFFERS_H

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
inline bool refusesNonNumbers(PyObject* object, const char* name)
{
    const bool isText = PyBytes_Check(object) || PyUnicode_Check(object) || PyBool_Check(object);
    if (!isText && std::string_view("bMmSUVc").find(dtypeKindOf(object)) == std::string_view::npos)
        return false;
    PyErr_Format(PyExc_TypeError, "%s must be numbers, not %s", name, Py_TYPE(object)->tp_name);
    return true;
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
        if (!PyFloat_CheckExact(item) && !PyLong_CheckExact(item) && refusesNonNumbers(item, name))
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
    std::vector<std::vector<double>> columns(static_cast<std::size_t>(edited.columnCount()));
    for (int i = 0; i < edited.size(); ++i) {
        keys.push_back(edited.keyAt(i));
        for (std::size_t c = 0; c < columns.size(); ++c)
            columns[c].push_back(edited.valueAt(static_cast<int>(c), i));
    }
    graph.setData(std::move(keys), std::move(columns));
}

// z of a colour map in C order, x-major: z[i * ny + j] belongs to x[i], y[j]. A 2-D array keeps its shape,
// a flat sequence holds x.size() * y.size() values.
struct NeoqcpShape2D {
    std::size_t rows;
    std::size_t cols;
};

struct NeoqcpGrid {
    NeoqcpColumn values;
    std::optional<NeoqcpShape2D> shape;
};

inline NeoqcpShape2D shapeOf(const Py_buffer& view)
{
    return { static_cast<std::size_t>(view.shape[0]), static_cast<std::size_t>(view.shape[1]) };
}

// A 2-D array viewed in place: C order, native, and of a format the bindings read. nullopt otherwise.
inline std::optional<NeoqcpGrid> viewedGrid(const std::shared_ptr<NeoqcpBuffer>& buffer)
{
    if (!buffer || !isContiguous(buffer->view))
        return std::nullopt;
    auto column = formatColumn(buffer);
    if (!column)
        return std::nullopt;
    return NeoqcpGrid { std::move(*column), shapeOf(buffer->view) };
}

// simplify: a strided, F-ordered, non-native or unsupported 2-D z is copied once, by numpy's astype into
// C-order float64. The upgrade path is a strided span source, which reads those in place.
inline PyObject* astypeFloat64C(PyObject* object)
{
    Shiboken::AutoDecRef method(PyObject_GetAttrString(object, "astype"));
    if (method.isNull())
        return nullptr;
    Shiboken::AutoDecRef args(Py_BuildValue("(s)", "float64"));
    Shiboken::AutoDecRef kwargs(Py_BuildValue("{s:s}", "order", "C"));
    return PyObject_Call(method.object(), args.object(), kwargs.object());
}

inline std::optional<NeoqcpGrid> copiedGrid(PyObject* object, const char* name)
{
    if (!PyObject_HasAttrString(object, "astype")) {
        PyErr_Format(PyExc_TypeError, "%s must be a numpy array of numbers", name);
        return std::nullopt;
    }
    Shiboken::AutoDecRef converted(astypeFloat64C(object));
    if (converted.isNull())
        return std::nullopt;
    auto grid = viewedGrid(acquireBuffer(converted.object()));
    if (!grid)
        PyErr_Format(PyExc_TypeError, "%s must be numbers", name);
    return grid;
}

// z as a grid: a 2-D array (any dtype and layout, numbers only), or any 1-D sequence the 1-D reads take.
inline std::optional<NeoqcpGrid> neoqcpGrid(PyObject* object, const char* name)
{
    if (dimensionsOf(object) != 2) {
        auto flat = neoqcpColumn(object, name);
        if (!flat)
            return std::nullopt;
        return NeoqcpGrid { std::move(*flat), std::nullopt };
    }
    if (refusesNonNumbers(object, name))
        return std::nullopt;
    const auto buffer = acquireBuffer(object);
    if (buffer && formatCodeOf(buffer->view) == '?') {
        PyErr_Format(PyExc_TypeError, "%s must be numbers, not bool", name);
        return std::nullopt;
    }
    if (auto grid = viewedGrid(buffer))
        return grid;
    return copiedGrid(object, name);
}

// True when z holds one value per point of an nx-by-ny grid: a 2-D array of that shape, or a flat sequence
// of that many values.
inline bool gridFits(const NeoqcpGrid& grid, std::size_t nx, std::size_t ny)
{
    if (!grid.shape)
        return sizeOf(grid.values) == nx * ny;
    return grid.shape->rows == nx && grid.shape->cols == ny;
}

template <typename Z>
std::shared_ptr<QCPDataSource2D> gridSourceOf(std::vector<double> x, std::vector<double> y, std::span<const Z> z,
                                              std::shared_ptr<const void> guard)
{
    return std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::span<const Z>>>(
        std::move(x), std::move(y), z, std::move(guard));
}

inline std::shared_ptr<QCPDataSource2D> gridSource(std::vector<double> x, std::vector<double> y, const NeoqcpGrid& grid)
{
    return std::visit([&](auto z) -> std::shared_ptr<QCPDataSource2D> {
        return gridSourceOf(std::move(x), std::move(y), z, grid.values.guard);
    }, grid.values.numbers);
}

// True when every entry is finite and the entries never decrease: the 2-D source's contract on an axis.
inline bool isSortedFinite(const std::vector<double>& axis)
{
    return std::ranges::is_sorted(axis) && std::ranges::all_of(axis, [](double value) { return std::isfinite(value); });
}

// The indexes of the finite entries of \a axis, in ascending order of value: the axis as the source needs it.
inline std::vector<std::size_t> orderedIndexes(const std::vector<double>& axis)
{
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < axis.size(); ++i) {
        if (std::isfinite(axis[i]))
            order.push_back(i);
    }
    std::ranges::stable_sort(order, std::ranges::less {}, [&axis](std::size_t i) { return axis[i]; });
    return order;
}

// simplify: an axis the source cannot read as it is (unsorted, or with non-finite entries) is normalised by
// copying z in the order the axes now have. The upgrade path is a source that sorts through an index map.
inline std::shared_ptr<QCPDataSource2D> normalisedSource(const std::vector<double>& x, const std::vector<double>& y,
                                                         const NeoqcpGrid& grid, std::size_t ny)
{
    const auto rows = orderedIndexes(x);
    const auto cols = orderedIndexes(y);
    auto owner = std::make_shared<std::vector<double>>();
    owner->reserve(rows.size() * cols.size());
    std::visit([&](const auto& z) {
        for (const std::size_t i : rows) {
            for (const std::size_t j : cols)
                owner->push_back(static_cast<double>(z[i * ny + j]));
        }
    }, grid.values.numbers);
    std::vector<double> xs, ys;
    for (const std::size_t i : rows)
        xs.push_back(x[i]);
    for (const std::size_t j : cols)
        ys.push_back(y[j]);
    return gridSourceOf(std::move(xs), std::move(ys), std::span<const double>(owner->data(), owner->size()), owner);
}

// The source of a colour map over x and y. A sorted, finite pair of axes keeps z as a view; any other axes are
// normalised (normalisedSource). Only all-empty input (x, y and z) gives no source and no error, which clears
// the map. nullptr with the error set otherwise.
inline std::shared_ptr<QCPDataSource2D> neoqcpSource2D(PyObject* x, PyObject* y, PyObject* z)
{
    const auto keys = neoqcpColumn(x, "x");
    if (!keys)
        return nullptr;
    const auto axis = neoqcpColumn(y, "y");
    if (!axis)
        return nullptr;
    const auto grid = neoqcpGrid(z, "z");
    if (!grid)
        return nullptr;
    const std::size_t nx = sizeOf(*keys);
    const std::size_t ny = sizeOf(*axis);
    if (!gridFits(*grid, nx, ny)) {
        PyErr_SetString(PyExc_ValueError, "z needs one value per grid point: x.size() * y.size() values, or an array of shape (x.size(), y.size())");
        return nullptr;
    }
    if (sizeOf(grid->values) == 0) {
        if (nx == 0 && ny == 0)
            return nullptr;
        PyErr_SetString(PyExc_ValueError, "z is empty, so x and y must be empty too: only all-empty input clears the map");
        return nullptr;
    }
    const auto xs = asDoubles(keys->numbers);
    const auto ys = asDoubles(axis->numbers);
    if (isSortedFinite(xs) && isSortedFinite(ys))
        return gridSource(xs, ys, *grid);
    if (orderedIndexes(xs).empty() || orderedIndexes(ys).empty()) {
        PyErr_SetString(PyExc_ValueError, "an axis of a colour map needs at least one finite value");
        return nullptr;
    }
    return normalisedSource(xs, ys, *grid, ny);
}

// Gives \a map its data from x, y and z (see neoqcpSource2D). Errors set and false returned.
inline bool setGridInPlace(QCPColorMap2& map, PyObject* x, PyObject* y, PyObject* z)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(map, false);
    auto source = neoqcpSource2D(x, y, z);
    if (!source && PyErr_Occurred())
        return false;
    map.setDataSource(std::move(source));
    return true;
}

// The styling both colour maps take from QCPColorMapOptions.
template <typename Map>
void styleColorMap(Map& map, const QCPColorMapOptions& options)
{
    if (!options.colorBar)
        map.setColorScale(nullptr);
    map.setGradient(options.gradient);
    map.setDataScale(options.dataScale);
    map.setName(options.name);
    if (options.dataRange)
        map.setDataRange(*options.dataRange);
    else
        map.rescaleDataRange(true);
}

// A new colour map on \a rect over x, y and z, styled as QCPAxisRect::colorMap() styles it. Errors set and
// nullptr returned.
inline QCPColorMap2* colorMapInPlace(QCPAxisRect& rect, PyObject* x, PyObject* y, PyObject* z,
                                     const QCPColorMapOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(rect, nullptr);
    auto source = neoqcpSource2D(x, y, z);
    if (!source && PyErr_Occurred())
        return nullptr;
    const auto map = rect.add<QCPColorMap2>();
    if (!map)
        return nullptr;
    map->setDataSource(std::move(source));
    styleColorMap(*map, options);
    return map.get();
}

// The C++ type name each position form converts under (its shiboken converter).
inline const char* positionTypeName(const QCP::Data&) { return "QCP::Data"; }
inline const char* positionTypeName(const QCP::AxisRatio&) { return "QCP::AxisRatio"; }
inline const char* positionTypeName(const QCP::Pixels&) { return "QCP::Pixels"; }
inline const char* positionTypeName(const QCP::AnchorOffset&) { return "QCP::AnchorOffset"; }
inline const char* positionTypeName(const QCP::DataOffset&) { return "QCP::DataOffset"; }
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

// The position a Python object names: any of the seven QCP.Position forms. Another object is a TypeError, and
// false is returned.
inline bool positionFromPython(PyObject* object, QCP::Position& position)
{
    if (pointFromPython<QCP::Data>(object, position) || pointFromPython<QCP::AxisRatio>(object, position)
        || pointFromPython<QCP::Pixels>(object, position) || pointFromPython<QCP::AnchorOffset>(object, position)
        || pointFromPython<QCP::DataOffset>(object, position) || pointFromPython<QCP::DataXRatioY>(object, position)
        || pointFromPython<QCP::RatioXDataY>(object, position))
        return true;
    PyErr_SetString(PyExc_TypeError, "a position must be a QCP.Data, QCP.AxisRatio, QCP.Pixels, QCP.AnchorOffset, "
                                     "QCP.DataOffset, QCP.DataXRatioY or QCP.RatioXDataY");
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

// The gradient a colour map call names: a QCPColorGradient object, or a preset (QCPColorGradient.gp...). False
// with the error set when it is neither.
inline bool gradientArgument(PyObject* object, QCPColorGradient& gradient)
{
    if (Shiboken::Conversions::isPythonToCppValueConvertible(Shiboken::SbkType<QCPColorGradient>(), object)) {
        Shiboken::Conversions::pythonToCppCopy(Shiboken::SbkType<QCPColorGradient>(), object, &gradient);
        return true;
    }
    using Preset = QCPColorGradient::GradientPreset;
    if (!Shiboken::Conversions::isPythonToCppValueConvertible(Shiboken::SbkType<Preset>(), object)) {
        PyErr_SetString(PyExc_TypeError, "gradient must be a QCPColorGradient or a gradient preset");
        return false;
    }
    Preset preset {};
    Shiboken::Conversions::pythonToCppCopy(Shiboken::SbkType<Preset>(), object, &preset);
    gradient = QCPColorGradient(preset);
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
// False with the error set when the pen is not a pen.
inline bool shapeOptionsFrom(QCPShapeOptions& options, PyObject* pen, PyObject* brush)
{
    std::optional<QPen> outline;
    std::optional<QBrush> fill;
    if (!penArgument(pen, outline) || !brushArgument(brush, fill))
        return false;
    if (outline)
        options.pen = *outline;
    if (fill)
        options.brush = *fill;
    return true;
}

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
