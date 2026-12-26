// The z grid of a colour map and the source a colour map reads it through.
// Included through glue-data.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_COLORMAP_H
#define NEOQCP_BINDINGS_GLUE_COLORMAP_H

#include <qcustomplot.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>
#include "glue-buffers.h"
#include "glue-columns.h"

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

template <typename Z>
std::shared_ptr<QCPDataSource2D> gridSourceOf(std::vector<double> x, std::vector<double> y, std::span<const Z> z,
                                              bool xEdges, bool yEdges, qcp::Keeper keeper)
{
    return std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::span<const Z>>>(
        std::move(x), std::move(y), z, xEdges, yEdges, std::move(keeper));
}

inline std::shared_ptr<QCPDataSource2D> gridSource(std::vector<double> x, std::vector<double> y, const NeoqcpGrid& grid,
                                                   bool xEdges, bool yEdges)
{
    return std::visit([&](auto z) -> std::shared_ptr<QCPDataSource2D> {
        return gridSourceOf(std::move(x), std::move(y), z, xEdges, yEdges, qcp::Keeper(grid.values.guard));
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
    return gridSourceOf(std::move(xs), std::move(ys), std::span<const double>(owner->data(), owner->size()),
                        false, false, qcp::Keeper(owner));
}

inline const char* const kGridMismatch
    = "z needs one value per grid point: x.size() * y.size() values, or an array of shape (x.size(), y.size())";

// The columns and rows of the map x, y and z describe, or nullopt with the error set. A 2-D y or z says it
// itself; flat ones are told by their sizes, as in C++.
inline std::optional<qcp::algo2d::GridShape> neoqcpGridShape(std::size_t nx, const NeoqcpGrid& y,
                                                             const std::vector<double>& ys, const NeoqcpGrid& z)
{
    using qcp::algo2d::GridShapeStatus;
    const auto refuse = [](const char* why) {
        PyErr_SetString(PyExc_ValueError, why);
        return std::nullopt;
    };
    const auto known = z.shape ? z.shape : y.shape;
    if (!known) {
        const auto flat = qcp::algo2d::gridShape(static_cast<qsizetype>(nx), ys, static_cast<qsizetype>(sizeOf(z.values)));
        if (flat.status == GridShapeStatus::Ambiguous)
            return refuse(qcp::algo2d::kAmbiguousGridMessage);
        if (flat.status != GridShapeStatus::Ok && flat.status != GridShapeStatus::SingleCentre)
            return refuse(kGridMismatch);
        return flat.shape;
    }
    const auto [columns, rows] = *known;
    if (sizeOf(z.values) != columns * rows || (nx != columns && nx != columns + 1))
        return refuse(kGridMismatch);
    const bool rowsPerColumn = y.shape ? y.shape->rows == columns && y.shape->cols == rows : ys.size() == columns * rows;
    const bool oneRowForAll = !y.shape && (ys.size() == rows || ys.size() == rows + 1);
    if (!rowsPerColumn && !oneRowForAll)
        return refuse(y.shape ? "a 2-D y holds the rows of each column: it needs one value per value of z" : kGridMismatch);
    return qcp::algo2d::GridShape { static_cast<qsizetype>(columns), static_cast<qsizetype>(rows), nx == columns + 1,
                                    oneRowForAll && ys.size() == rows + 1 };
}

// The source of a colour map over x and y. An axis with one more value than the cells holds their
// edges, and a y with as many values as z the rows of each column; a sorted, finite pair of axes keeps z as a
// view, and other centred axes are normalised (normalisedSource). Only all-empty input (x, y and z) gives no
// source and no error, which clears the map. nullptr with the error set otherwise.
inline std::shared_ptr<QCPDataSource2D> neoqcpSource2D(PyObject* x, PyObject* y, PyObject* z)
{
    const auto keys = neoqcpColumn(x, "x");
    if (!keys)
        return nullptr;
    const auto axis = neoqcpGrid(y, "y");
    if (!axis)
        return nullptr;
    const auto grid = neoqcpGrid(z, "z");
    if (!grid)
        return nullptr;
    if (sizeOf(grid->values) == 0) {
        if (sizeOf(*keys) == 0 && sizeOf(axis->values) == 0)
            return nullptr;
        PyErr_SetString(PyExc_ValueError, "z is empty, so x and y must be empty too: only all-empty input clears the map");
        return nullptr;
    }
    const auto xs = asDoubles(keys->numbers);
    const auto ys = asDoubles(axis->values.numbers);
    const auto shape = neoqcpGridShape(xs.size(), *axis, ys, *grid);
    if (!shape)
        return nullptr;
    if ((shape->columns == 1 && !shape->xEdges) || (shape->rows == 1 && !shape->yEdges))
        qcp::reportWarning(Q_FUNC_INFO, qcp::algo2d::kSingleCentreGridMessage);
    const bool xSorted = isSortedFinite(xs);
    if (axis->shape || static_cast<qsizetype>(ys.size()) > shape->rows + 1) {
        if (!xSorted) {
            PyErr_SetString(PyExc_ValueError, "x must be finite and sorted when y holds the rows of each column");
            return nullptr;
        }
        return gridSource(xs, ys, *grid, shape->xEdges, false);
    }
    const bool ySorted = isSortedFinite(ys);
    if (shape->xEdges || shape->yEdges) {
        if ((shape->xEdges && !xSorted) || (shape->yEdges && !ySorted)) {
            PyErr_SetString(PyExc_ValueError, "cell edges of a colour map must be finite and increasing");
            return nullptr;
        }
        if (!xSorted || !ySorted) {
            PyErr_SetString(PyExc_ValueError, "axes of a colour map with cell edges must be finite and sorted");
            return nullptr;
        }
        return gridSource(xs, ys, *grid, shape->xEdges, shape->yEdges);
    }
    if (xSorted && ySorted)
        return gridSource(xs, ys, *grid, false, false);
    if (orderedIndexes(xs).empty() || orderedIndexes(ys).empty()) {
        PyErr_SetString(PyExc_ValueError, "an axis of a colour map needs at least one finite value");
        return nullptr;
    }
    return normalisedSource(xs, ys, *grid, ys.size());
}

// Gives \a map its data from x, y and z (see neoqcpSource2D). Errors set and false returned.
inline bool setGridInPlace(QCPColorMap& map, PyObject* x, PyObject* y, PyObject* z)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(map, false);
    auto source = neoqcpSource2D(x, y, z);
    if (!source && PyErr_Occurred())
        return false;
    map.setDataSource(std::move(source));
    return true;
}

// The same through a feed: the calling thread reads x and y and checks z, which is viewed as above.
inline bool feedGrid(const QCPColorMapFeed& feed, PyObject* x, PyObject* y, PyObject* z)
{
    auto source = neoqcpSource2D(x, y, z);
    if (!source && PyErr_Occurred())
        return false;
    feed.setDataSource(std::move(source));
    return true;
}

// The styling a colour map takes from QCPColorMapOptions.
inline void styleColorMap(QCPColorMap& map, const QCPColorMapOptions& options)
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
inline QCPColorMap* colorMapInPlace(QCPAxisRect& rect, PyObject* x, PyObject* y, PyObject* z,
                                     const QCPColorMapOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(rect, nullptr);
    auto source = neoqcpSource2D(x, y, z);
    if (!source && PyErr_Occurred())
        return nullptr;
    const auto map = rect.add<QCPColorMap>();
    if (!map)
        return nullptr;
    map->setDataSource(std::move(source));
    styleColorMap(*map, options);
    return map.get();
}

#endif
