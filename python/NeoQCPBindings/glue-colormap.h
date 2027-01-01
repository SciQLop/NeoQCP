// The z grid of a colour map and the source a colour map reads it through.
// Included through glue-data.h, so every wrapper sees it.
#ifndef NEOQCP_BINDINGS_GLUE_COLORMAP_H
#define NEOQCP_BINDINGS_GLUE_COLORMAP_H

#include <qcustomplot.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>
#include "glue-buffers.h"
#include "glue-columns.h"
#include "glue-arguments.h"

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

// The two grids of a stream field, u and v on the same nodes. Nullopt with the error set.
inline std::optional<std::pair<std::shared_ptr<QCPDataSource2D>, std::shared_ptr<QCPDataSource2D>>>
streamFieldOf(PyObject* x, PyObject* y, PyObject* u, PyObject* v)
{
    auto us = neoqcpSource2D(x, y, u);
    if (!us && PyErr_Occurred())
        return std::nullopt;
    auto vs = neoqcpSource2D(x, y, v);
    if (!vs && PyErr_Occurred())
        return std::nullopt;
    if (!us && !vs) // all empty: clears the field
        return std::pair { us, vs };
    if (!us || !vs || us->xSize() != vs->xSize() || us->ySize() != vs->ySize()) {
        PyErr_SetString(PyExc_ValueError, "u and v need the same grid");
        return std::nullopt;
    }
    if (us->xSize() < 2 || us->ySize() < 2) {
        PyErr_SetString(PyExc_ValueError, "streamlines need at least two rows and two columns");
        return std::nullopt;
    }
    return std::pair { us, vs };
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

// A new colour map on \a rect over x, y and z, styled as QCPAxisRect::colorMap() styles it. Errors set and
// nullptr returned.
inline QCPColorMap* colorMapInPlace(QCPAxisRect& rect, PyObject* x, PyObject* y, PyObject* z,
                                     const QCPColorMapOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(rect, nullptr);
    auto source = neoqcpSource2D(x, y, z);
    if (!source && PyErr_Occurred())
        return nullptr;
    const auto map = rect.add<QCPColorMap>(qcp::detail::keyAxisOf(rect, options),
                                           qcp::detail::valueAxisOf(rect, options));
    if (!map)
        return nullptr;
    map->setDataSource(std::move(source));
    qcp::detail::styleColorMap(*map, options);
    return map.get();
}

// Gives \a map its polar grid from angles, radii and z (see neoqcpSource2D). Errors set and false returned.
inline bool setPolarGridInPlace(QCPPolarColorMap& map, PyObject* angles, PyObject* radii, PyObject* z)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(map, false);
    auto source = neoqcpSource2D(angles, radii, z);
    if (!source && PyErr_Occurred())
        return false;
    map.setDataSource(std::move(source));
    return true;
}

inline bool feedPolarGrid(const QCPPolarColorMapFeed& feed, PyObject* angles, PyObject* radii,
                          PyObject* z)
{
    auto source = neoqcpSource2D(angles, radii, z);
    if (!source && PyErr_Occurred())
        return false;
    feed.setDataSource(std::move(source));
    return true;
}

inline QCPPolarColorMap* polarColorMapInPlace(QCPPolarArea& area, PyObject* angles, PyObject* radii,
                                              PyObject* z, const QCPPolarColorMapOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(area, nullptr);
    auto source = neoqcpSource2D(angles, radii, z);
    if (!source && PyErr_Occurred())
        return nullptr;
    const auto map = area.add<QCPPolarColorMap>();
    if (!map)
        return nullptr;
    map->setDataSource(std::move(source));
    qcp::detail::styleColors(*map, options);
    return map.get();
}

// The source of a hexbin over x, y and an optional third column. Errors set and nullptr returned.
inline std::shared_ptr<QCPDataSource> hexbinSource(PyObject* x, PyObject* y, PyObject* third)
{
    const auto keys = neoqcpColumn(x, "x");
    if (!keys)
        return nullptr;
    const auto values = neoqcpColumn(y, "y");
    if (!values)
        return nullptr;
    std::vector<double> xs = asDoubles(keys->numbers), ys = asDoubles(values->numbers);
    if (xs.size() != ys.size()) {
        PyErr_SetString(PyExc_ValueError, "x and y must have equal length");
        return nullptr;
    }
    if (third && third != Py_None) {
        const auto extras = neoqcpColumn(third, "values");
        if (!extras)
            return nullptr;
        std::vector<double> zs = asDoubles(extras->numbers);
        if (zs.size() != xs.size()) {
            PyErr_SetString(PyExc_ValueError, "values must have the same length as x and y");
            return nullptr;
        }
        return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
            std::move(xs), std::vector<std::vector<double>> { std::move(ys), std::move(zs) });
    }
    return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(xs), std::move(ys));
}

inline bool setHexbinInPlace(QCPHexbin& hexbin, PyObject* x, PyObject* y, PyObject* third = nullptr)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(hexbin, false);
    auto source = hexbinSource(x, y, third);
    if (!source && PyErr_Occurred())
        return false;
    hexbin.setDataSource(std::move(source));
    return true;
}

inline bool feedHexbin(const QCPHexbinFeed& feed, PyObject* x, PyObject* y, PyObject* third = nullptr)
{
    auto source = hexbinSource(x, y, third);
    if (!source && PyErr_Occurred())
        return false;
    feed.setDataSource(std::move(source));
    return true;
}

inline QCPHexbin* hexbinInPlace(QCPAxisRect& rect, PyObject* x, PyObject* y, PyObject* third,
                                int columns, int minimumCount, PyObject* gradient,
                                const QString& name, QCPAxis* keyAxis, QCPAxis* valueAxis,
                                QCP::Reduce reduce)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(rect, nullptr);
    if (columns <= 0) {
        PyErr_SetString(PyExc_ValueError, "columns must be positive");
        return nullptr;
    }
    if (minimumCount < 0) {
        PyErr_SetString(PyExc_ValueError, "minimumCount must not be negative");
        return nullptr;
    }
    QCPColorGradient colors;
    if (isGiven(gradient) && !gradientArgument(gradient, colors))
        return nullptr;
    auto source = hexbinSource(x, y, third);
    if (!source && PyErr_Occurred())
        return nullptr;
    QCPHexbinOptions options;
    options.keyAxis = QCPHandle<QCPAxis>(keyAxis);
    options.valueAxis = QCPHandle<QCPAxis>(valueAxis);
    const auto plot = rect.add<QCPHexbin>(qcp::detail::keyAxisOf(rect, options),
                                           qcp::detail::valueAxisOf(rect, options));
    if (!plot)
        return nullptr;
    plot->setColumns(columns);
    plot->setMinimumCount(minimumCount);
    plot->setReduce(reduce);
    if (isGiven(gradient))
        plot->setGradient(colors);
    if (!name.isEmpty())
        plot->setName(name);
    plot->setDataSource(std::move(source));
    plot->rescaleDataRange();
    return plot.get();
}

// The contour levels a call names: a list, a count, True for five automatic ones, False for none. None leaves
// \a out as it is.
inline bool contourLevelsArgument(PyObject* object, const char* name, QCPContourLevels& out)
{
    if (!isGiven(object))
        return true;
    if (PyBool_Check(object)) {
        out = QCPContourLevels(object == Py_True);
        return true;
    }
    if (PyLong_Check(object)) {
        const long count = PyLong_AsLong(object);
        if (count == -1 && PyErr_Occurred())
            return false;
        out = QCPContourLevels(static_cast<int>(count));
        return true;
    }
    const auto levels = neoqcpColumn(object, name);
    if (!levels)
        return false;
    out = QCPContourLevels(asDoubles(levels->numbers));
    return true;
}

// Contour lines over x, y and z, drawn as QCPAxisRect::contour() draws them. Errors set and nullptr returned.
inline QCPColorMap* contourInPlace(QCPAxisRect& rect, PyObject* x, PyObject* y, PyObject* z,
                                   const QCPContourPlotOptions& options)
{
    if (!options.levels.active()) {
        PyErr_SetString(PyExc_ValueError, "contour needs at least one level");
        return nullptr;
    }
    QCPColorMap* map = colorMapInPlace(rect, x, y, z, qcp::detail::mapOptionsOf(options));
    if (map)
        map->setImageVisible(false);
    return map;
}

// The areas between contour levels, as QCPAxisRect::contourf() fills them. Errors set and nullptr returned.
inline QCPColorMap* contourfInPlace(QCPAxisRect& rect, PyObject* x, PyObject* y, PyObject* z,
                                    const QCPContourFillOptions& options)
{
    if (!options.levels.active()) {
        PyErr_SetString(PyExc_ValueError, "contourf needs at least one level");
        return nullptr;
    }
    QCPColorMap* map = colorMapInPlace(rect, x, y, z, qcp::detail::mapOptionsOf(options));
    if (map)
        qcp::detail::fillContours(*map, options);
    return map;
}

// One x, y and z for each point, and the corners of the triangles when given: three indices for each.
struct NeoqcpTriangles {
    std::vector<double> x, y, z;
    QCPTriangleList triangles;
};

// Errors set and nullopt returned.
inline std::optional<NeoqcpTriangles> trianglesFromPython(PyObject* x, PyObject* y, PyObject* z, PyObject* triangles)
{
    NeoqcpTriangles result;
    for (const auto& [object, name, into] : { std::tuple(x, "x", &result.x), std::tuple(y, "y", &result.y), std::tuple(z, "z", &result.z) }) {
        const auto column = neoqcpColumn(object, name);
        if (!column)
            return std::nullopt;
        *into = asDoubles(column->numbers);
    }
    if (isGiven(triangles)) {
        Shiboken::AutoDecRef rows(PySequence_List(triangles));
        if (rows.isNull())
            return std::nullopt;
        for (Py_ssize_t i = 0; i < PyList_Size(rows.object()); ++i) {
            Shiboken::AutoDecRef row(PySequence_List(PyList_GetItem(rows.object(), i)));
            if (row.isNull())
                return std::nullopt;
            if (PyList_Size(row.object()) != 3) {
                PyErr_SetString(PyExc_ValueError, "a triangle is three point indices");
                return std::nullopt;
            }
            auto& corners = result.triangles.emplace_back();
            for (int k = 0; k < 3; ++k) {
                Shiboken::AutoDecRef index(PyNumber_Index(PyList_GetItem(row.object(), k)));
                const Py_ssize_t corner = index.isNull() ? -1 : PyNumber_AsSsize_t(index.object(), PyExc_OverflowError);
                if (PyErr_Occurred())
                    return std::nullopt;
                corners[std::size_t(k)] = corner < 0 || corner > std::numeric_limits<int>::max() ? -1 : int(corner);
            }
        }
    }
    if (const char* mistake = QCPTriangleData::mistakeIn(result.x.size(), result.y.size(), result.z.size(), result.triangles)) {
        PyErr_SetString(PyExc_ValueError, mistake);
        return std::nullopt;
    }
    return result;
}

// Calls draw with the points, as QCPAxisRect::tripcolor() and its two siblings take them.
inline QCPTriangleMap* triangleMapInPlace(QCPAxisRect& rect, PyObject* x, PyObject* y, PyObject* z, PyObject* triangles,
                                          auto&& draw)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(rect, nullptr);
    auto data = trianglesFromPython(x, y, z, triangles);
    return data ? draw(std::move(data->x), std::move(data->y), std::move(data->z), std::move(data->triangles)).get() : nullptr;
}

inline bool hasLevels(const QCPContourLevels& levels)
{
    if (!levels.active())
        PyErr_SetString(PyExc_ValueError, "contours need at least one level");
    return levels.active();
}

// A contour style list, one dict per level: {"level": number, "pen": pen or None, "label": str}.
inline bool contourStylesFromPython(PyObject* object, QVector<QCPContourStyle>& out)
{
    out.clear();
    if (!isGiven(object))
        return true;
    const auto readOne = [&](PyObject* item) -> bool {
        if (!PyDict_Check(item)) {
            PyErr_SetString(PyExc_TypeError, "each contour style must be a dict");
            return false;
        }
        QCPContourStyle style;
        PyObject* level = PyDict_GetItemString(item, "level");
        if (!level || level == Py_None) {
            PyErr_SetString(PyExc_ValueError, "a contour style needs a level");
            return false;
        }
        style.level = PyFloat_AsDouble(level);
        if (style.level == -1.0 && PyErr_Occurred())
            return false;
        if (PyObject* pen = PyDict_GetItemString(item, "pen"); pen && pen != Py_None) {
            if (!penArgument(pen, style.pen))
                return false;
        }
        if (PyObject* label = PyDict_GetItemString(item, "label"); label && label != Py_None) {
            if (!PyUnicode_Check(label)) {
                PyErr_SetString(PyExc_TypeError, "a contour style label must be a string");
                return false;
            }
            Py_ssize_t size = 0;
            const char* text = PyUnicode_AsUTF8AndSize(label, &size);
            if (!text)
                return false;
            style.label = QString::fromUtf8(text, int(size));
        }
        out.append(style);
        return true;
    };
    if (PyDict_Check(object))
        return readOne(object);
    const auto styles = itemsOf(object, "contour styles must be a list of dicts");
    if (styles.isNull())
        return false;
    for (Py_ssize_t i = 0; i < PyTuple_Size(styles.object()); ++i)
        if (!readOne(PyTuple_GetItem(styles.object(), i)))
            return false;
    return true;
}

inline PyObject* contourStylesToPython(const QVector<QCPContourStyle>& styles)
{
    SbkConverter* penConverter = Shiboken::Conversions::getConverter("QPen");
    PyObject* list = PyList_New(styles.size());
    if (!list)
        return nullptr;
    for (qsizetype i = 0; i < styles.size(); ++i) {
        PyObject* item = PyDict_New();
        if (!item) {
            Py_DECREF(list);
            return nullptr;
        }
        const QCPContourStyle& style = styles[i];
        PyObject* level = PyFloat_FromDouble(style.level);
        if (!level || PyDict_SetItemString(item, "level", level) < 0) {
            Py_XDECREF(level);
            Py_DECREF(item);
            Py_DECREF(list);
            return nullptr;
        }
        Py_DECREF(level);
        PyObject* pen = nullptr;
        if (style.pen) {
            if (!penConverter) {
                PyErr_SetString(PyExc_RuntimeError, "no converter for QPen");
                Py_DECREF(item);
                Py_DECREF(list);
                return nullptr;
            }
            pen = Shiboken::Conversions::copyToPython(penConverter, &*style.pen);
        } else {
            Py_INCREF(Py_None);
            pen = Py_None;
        }
        if (!pen || PyDict_SetItemString(item, "pen", pen) < 0) {
            Py_XDECREF(pen);
            Py_DECREF(item);
            Py_DECREF(list);
            return nullptr;
        }
        Py_DECREF(pen);
        const QByteArray labelText = style.label.toUtf8();
        PyObject* label = PyUnicode_FromStringAndSize(labelText.constData(), labelText.size());
        if (!label || PyDict_SetItemString(item, "label", label) < 0) {
            Py_XDECREF(label);
            Py_DECREF(item);
            Py_DECREF(list);
            return nullptr;
        }
        Py_DECREF(label);
        PyList_SetItem(list, i, item);
    }
    return list;
}

inline bool contourLabelFormatChar(PyObject* object, char& out)
{
    if (!PyUnicode_Check(object)) {
        PyErr_SetString(PyExc_TypeError, "contour label format must be a string");
        return false;
    }
    Py_ssize_t size = 0;
    const char* text = PyUnicode_AsUTF8AndSize(object, &size);
    if (!text)
        return false;
    if (size != 1) {
        PyErr_SetString(PyExc_ValueError, "contour label format must be one character");
        return false;
    }
    out = text[0];
    return true;
}

inline bool contourLabelFormatFromPython(PyObject* formatObject, PyObject* precisionObject,
                                         QCPContourLabelFormat& out)
{
    out = QCPContourLabelFormat{};
    if (formatObject && PyDict_Check(formatObject)) {
        if (PyObject* value = PyDict_GetItemString(formatObject, "format"); isGiven(value)) {
            if (!contourLabelFormatChar(value, out.format))
                return false;
        }
        if (PyObject* value = PyDict_GetItemString(formatObject, "precision"); isGiven(value)) {
            const long precision = PyLong_AsLong(value);
            if (precision == -1 && PyErr_Occurred())
                return false;
            out.precision = int(precision);
        }
        return true;
    }
    if (isGiven(formatObject) && !contourLabelFormatChar(formatObject, out.format))
        return false;
    if (isGiven(precisionObject)) {
        const long precision = PyLong_AsLong(precisionObject);
        if (precision == -1 && PyErr_Occurred())
            return false;
        out.precision = int(precision);
    }
    return true;
}

inline PyObject* contourLabelFormatToPython(const QCPContourLabelFormat& format)
{
    PyObject* dict = PyDict_New();
    if (!dict)
        return nullptr;
    PyObject* formatChar = PyUnicode_FromStringAndSize(&format.format, 1);
    PyObject* precision = PyLong_FromLong(format.precision);
    if (!formatChar || !precision || PyDict_SetItemString(dict, "format", formatChar) < 0
        || PyDict_SetItemString(dict, "precision", precision) < 0) {
        Py_XDECREF(formatChar);
        Py_XDECREF(precision);
        Py_DECREF(dict);
        return nullptr;
    }
    Py_DECREF(formatChar);
    Py_DECREF(precision);
    return dict;
}

#endif
