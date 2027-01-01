// Native glue for the recording context: position lists, point and colour arrays, and the painter
// callback. The context is only valid during a Python draw() override; its members convert Python
// arguments and call the C++ recording methods.
#ifndef NEOQCP_BINDINGS_GLUE_DRAW_H
#define NEOQCP_BINDINGS_GLUE_DRAW_H

#include <shiboken.h>

#include <cmath>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSize>
#include <QString>

#include "glue.h"
#include "glue-positions.h"

inline bool drawFinite(double value)
{
    return std::isfinite(value);
}

inline bool drawPosition(PyObject *object, const char *name, QCP::Position& position)
{
    if (!positionFromPython(object, position)) {
        PyErr_Clear();
        PyErr_Format(PyExc_TypeError,
                     "%s must be a QCP.Data, QCP.AxisRatio, QCP.Pixels, QCP.AnchorOffset, "
                     "QCP.DataOffset, QCP.DataXRatioY or QCP.RatioXDataY", name);
        return false;
    }
    return true;
}

inline bool drawPixelLength(PyObject *object, const char *name, QCP::PixelLength& length)
{
    SbkConverter *converter = Shiboken::Conversions::getConverter("QCP::PixelLength");
    if (!converter || !Shiboken::Conversions::isPythonToCppConvertible(converter, object)) {
        PyErr_Format(PyExc_TypeError, "%s must be a QCP.PixelLength", name);
        return false;
    }
    Shiboken::Conversions::pythonToCppCopy(converter, object, &length);
    return true;
}

inline std::optional<std::vector<QCP::Position>> drawPositions(PyObject *object, const char *name)
{
    if (PyUnicode_Check(object) || PyBytes_Check(object)) {
        PyErr_Format(PyExc_TypeError, "%s must be a sequence of positions", name);
        return std::nullopt;
    }
    Shiboken::AutoDecRef sequence(PySequence_List(object));
    if (sequence.isNull()) {
        PyErr_Clear();
        PyErr_Format(PyExc_TypeError, "%s must be a sequence of positions", name);
        return std::nullopt;
    }
    const Py_ssize_t count = PyList_Size(sequence.object());
    std::vector<QCP::Position> positions;
    positions.reserve(static_cast<std::size_t>(count));
    for (Py_ssize_t i = 0; i < count; ++i) {
        QCP::Position position;
        if (!drawPosition(PyList_GetItem(sequence.object(), i), name, position))
            return std::nullopt;
        positions.push_back(position);
    }
    return positions;
}

inline bool drawStartsAsPositions(PyObject *object)
{
    if (dimensionsOf(object) >= 0 || PyUnicode_Check(object) || PyBytes_Check(object))
        return false;
    Shiboken::AutoDecRef sequence(PySequence_List(object));
    if (sequence.isNull()) {
        PyErr_Clear();
        return false;
    }
    if (PyList_Size(sequence.object()) <= 0)
        return false;
    QCP::Position position;
    bool isPosition = positionFromPython(PyList_GetItem(sequence.object(), 0), position);
    if (!isPosition)
        PyErr_Clear();
    return isPosition;
}

inline std::optional<std::shared_ptr<const std::vector<QPointF>>> drawPoints(PyObject *object,
                                                                             const char *name)
{
    const Py_ssize_t ndim = dimensionsOf(object);
    if (ndim >= 0) {
        if (ndim != 2) {
            PyErr_Format(PyExc_ValueError, "%s must have shape (n, 2)", name);
            return std::nullopt;
        }
        Shiboken::AutoDecRef shape(PyObject_GetAttrString(object, "shape"));
        if (shape.isNull() || !PyTuple_Check(shape.object()) || PyTuple_Size(shape.object()) != 2) {
            PyErr_Clear();
            PyErr_Format(PyExc_ValueError, "%s must have shape (n, 2)", name);
            return std::nullopt;
        }
        const Py_ssize_t rows = PyLong_AsSsize_t(PyTuple_GetItem(shape.object(), 0));
        const Py_ssize_t columnsCount = PyLong_AsSsize_t(PyTuple_GetItem(shape.object(), 1));
        if (PyErr_Occurred()) {
            PyErr_Clear();
            PyErr_Format(PyExc_ValueError, "%s must have shape (n, 2)", name);
            return std::nullopt;
        }
        if (columnsCount != 2) {
            PyErr_Format(PyExc_ValueError, "%s must have shape (n, 2)", name);
            return std::nullopt;
        }
        auto columns = neoqcpColumns(object, name);
        if (!columns)
            return std::nullopt;
        if (columns->size() != 2) {
            PyErr_Format(PyExc_ValueError, "%s must have shape (n, 2)", name);
            return std::nullopt;
        }
        const std::vector<double> keys = asDoubles((*columns)[0].numbers);
        const std::vector<double> values = asDoubles((*columns)[1].numbers);
        if (static_cast<Py_ssize_t>(keys.size()) != rows
            || static_cast<Py_ssize_t>(values.size()) != rows) {
            PyErr_Format(PyExc_ValueError, "%s must have shape (n, 2)", name);
            return std::nullopt;
        }
        auto points = std::make_shared<std::vector<QPointF>>();
        points->reserve(static_cast<std::size_t>(rows));
        for (Py_ssize_t i = 0; i < rows; ++i) {
            points->emplace_back(keys[static_cast<std::size_t>(i)],
                                 values[static_cast<std::size_t>(i)]);
        }
        return std::shared_ptr<const std::vector<QPointF>>(std::move(points));
    }

    if (PyUnicode_Check(object) || PyBytes_Check(object)) {
        PyErr_Format(PyExc_TypeError, "%s must be an (n, 2) array or a sequence of QPointF", name);
        return std::nullopt;
    }
    Shiboken::AutoDecRef sequence(PySequence_List(object));
    if (sequence.isNull()) {
        PyErr_Clear();
        PyErr_Format(PyExc_TypeError, "%s must be an (n, 2) array or a sequence of QPointF", name);
        return std::nullopt;
    }
    const Py_ssize_t count = PyList_Size(sequence.object());
    auto points = std::make_shared<std::vector<QPointF>>();
    points->reserve(static_cast<std::size_t>(count));
    SbkConverter *pointConverter = Shiboken::Conversions::getConverter("QPointF");
    for (Py_ssize_t i = 0; i < count; ++i) {
        PyObject *item = PyList_GetItem(sequence.object(), i);
        QPointF point;
        if (pointConverter && Shiboken::Conversions::isPythonToCppConvertible(pointConverter, item)) {
            Shiboken::Conversions::pythonToCppCopy(pointConverter, item, &point);
        } else {
            if (PyUnicode_Check(item) || PyBytes_Check(item)) {
                PyErr_Format(PyExc_TypeError, "%s must contain QPointF or (x, y) pairs", name);
                return std::nullopt;
            }
            Shiboken::AutoDecRef pair(PySequence_List(item));
            if (pair.isNull()) {
                PyErr_Clear();
                PyErr_Format(PyExc_TypeError, "%s must contain QPointF or (x, y) pairs", name);
                return std::nullopt;
            }
            if (PyList_Size(pair.object()) != 2) {
                PyErr_Format(PyExc_ValueError, "%s entries must be (x, y) pairs", name);
                return std::nullopt;
            }
            PyObject *xObject = PyList_GetItem(pair.object(), 0);
            PyObject *yObject = PyList_GetItem(pair.object(), 1);
            if (PyBool_Check(xObject) || PyBool_Check(yObject)) {
                PyErr_Format(PyExc_TypeError, "%s must contain numbers", name);
                return std::nullopt;
            }
            const double x = PyFloat_AsDouble(xObject);
            if (x == -1.0 && PyErr_Occurred()) {
                PyErr_Clear();
                PyErr_Format(PyExc_TypeError, "%s must contain numbers", name);
                return std::nullopt;
            }
            const double y = PyFloat_AsDouble(yObject);
            if (y == -1.0 && PyErr_Occurred()) {
                PyErr_Clear();
                PyErr_Format(PyExc_TypeError, "%s must contain numbers", name);
                return std::nullopt;
            }
            point = QPointF(x, y);
        }
        points->push_back(point);
    }
    return std::shared_ptr<const std::vector<QPointF>>(std::move(points));
}

inline std::optional<std::shared_ptr<const std::vector<QRgb>>> drawColors(PyObject *object,
                                                                          const char *name,
                                                                          std::size_t expected,
                                                                          const char *each = "point")
{
    if (dimensionsOf(object) >= 0) {
        auto column = neoqcpColumn(object, name);
        if (!column)
            return std::nullopt;
        if (static_cast<std::size_t>(sizeOf(*column)) != expected) {
            PyErr_Format(PyExc_ValueError, "%s must have one entry per %s", name, each);
            return std::nullopt;
        }
        const std::vector<double> values = asDoubles(column->numbers);
        auto colors = std::make_shared<std::vector<QRgb>>();
        colors->reserve(values.size());
        for (double value : values) {
            if (!drawFinite(value) || value < 0.0 || value > 4294967295.0
                || std::floor(value) != value) {
                PyErr_Format(PyExc_ValueError, "%s must contain uint32 QRgb values", name);
                return std::nullopt;
            }
            colors->push_back(static_cast<QRgb>(value));
        }
        return std::shared_ptr<const std::vector<QRgb>>(std::move(colors));
    }

    if (PyUnicode_Check(object) || PyBytes_Check(object)) {
        PyErr_Format(PyExc_TypeError, "%s must be a uint32 array or a sequence of QColor", name);
        return std::nullopt;
    }
    Shiboken::AutoDecRef sequence(PySequence_List(object));
    if (sequence.isNull()) {
        PyErr_Clear();
        PyErr_Format(PyExc_TypeError, "%s must be a uint32 array or a sequence of QColor", name);
        return std::nullopt;
    }
    if (static_cast<std::size_t>(PyList_Size(sequence.object())) != expected) {
        PyErr_Format(PyExc_ValueError, "%s must have one entry per %s", name, each);
        return std::nullopt;
    }
    auto colors = std::make_shared<std::vector<QRgb>>();
    colors->reserve(expected);
    SbkConverter *colorConverter = Shiboken::Conversions::getConverter("QColor");
    for (Py_ssize_t i = 0; i < static_cast<Py_ssize_t>(expected); ++i) {
        PyObject *item = PyList_GetItem(sequence.object(), i);
        if (colorConverter && Shiboken::Conversions::isPythonToCppConvertible(colorConverter, item)) {
            QColor color;
            Shiboken::Conversions::pythonToCppCopy(colorConverter, item, &color);
            colors->push_back(color.rgba());
        } else if (PyLong_Check(item) && !PyBool_Check(item)) {
            const unsigned long long value = PyLong_AsUnsignedLongLong(item);
            if ((value == 0 || value > 4294967295ULL) && PyErr_Occurred()) {
                PyErr_Clear();
                PyErr_Format(PyExc_ValueError, "%s must contain uint32 QRgb values", name);
                return std::nullopt;
            }
            if (value > 4294967295ULL) {
                PyErr_Format(PyExc_ValueError, "%s must contain uint32 QRgb values", name);
                return std::nullopt;
            }
            colors->push_back(static_cast<QRgb>(value));
        } else {
            PyErr_Format(PyExc_TypeError, "%s must contain QColor objects", name);
            return std::nullopt;
        }
    }
    return std::shared_ptr<const std::vector<QRgb>>(std::move(colors));
}

// A one-shot iterable (zip, generator) can be read only once, so the point sniff and the parsing
// step must share one list. Arrays and str/bytes stay as they are; \a pointsObject points at
// \a points or at \a materialised.
inline bool drawMaterialisePoints(PyObject *points, Shiboken::AutoDecRef& materialised,
                                  PyObject *&pointsObject)
{
    materialised.reset(nullptr);
    pointsObject = points;
    if (dimensionsOf(points) >= 0 || PyUnicode_Check(points) || PyBytes_Check(points))
        return true;
    materialised.reset(PySequence_List(points));
    if (materialised.isNull()) {
        PyErr_Clear();
        PyErr_SetString(PyExc_TypeError,
                        "points must be an (n, 2) array or a sequence of QPointF");
        return false;
    }
    pointsObject = materialised.object();
    return true;
}

inline bool drawPolyline(QCPDrawContext *context, PyObject *points, PyObject *colors,
                         const QPen& pen)
{
    Shiboken::AutoDecRef materialised;
    PyObject *pointsObject = points;
    if (!drawMaterialisePoints(points, materialised, pointsObject))
        return false;
    if (drawStartsAsPositions(pointsObject)) {
        if (colors && colors != Py_None) {
            PyErr_SetString(PyExc_TypeError,
                            "a colored polyline takes data points, not QCP positions");
            return false;
        }
        auto positions = drawPositions(pointsObject, "points");
        if (!positions)
            return false;
        if (!positions->empty())
            context->polyline(std::span<const QCP::Position>(positions->data(), positions->size()), pen);
        return true;
    }
    auto parsed = drawPoints(pointsObject, "points");
    if (!parsed)
        return false;
    if (!colors || colors == Py_None) {
        if (!(*parsed)->empty())
            context->polyline(*parsed, pen);
        return true;
    }
    auto parsedColors = drawColors(colors, "colors", (*parsed)->size());
    if (!parsedColors)
        return false;
    if (!(*parsed)->empty())
        context->polyline(*parsed, *parsedColors, pen);
    return true;
}

inline bool drawPolygon(QCPDrawContext *context, PyObject *points, const QPen& pen,
                        const QBrush& brush)
{
    SbkConverter *polygonConverter = Shiboken::Conversions::getConverter("QPolygonF");
    if (polygonConverter
        && Shiboken::Conversions::isPythonToCppConvertible(polygonConverter, points)) {
        QPolygonF polygon;
        Shiboken::Conversions::pythonToCppCopy(polygonConverter, points, &polygon);
        if (!polygon.isEmpty())
            context->polygon(polygon, pen, brush);
        return true;
    }
    Shiboken::AutoDecRef materialised;
    PyObject *pointsObject = points;
    if (!drawMaterialisePoints(points, materialised, pointsObject))
        return false;
    if (drawStartsAsPositions(pointsObject)) {
        auto positions = drawPositions(pointsObject, "points");
        if (!positions)
            return false;
        if (!positions->empty())
            context->polygon(std::span<const QCP::Position>(positions->data(), positions->size()),
                             pen, brush);
        return true;
    }
    auto parsed = drawPoints(pointsObject, "points");
    if (!parsed)
        return false;
    if (!(*parsed)->empty()) {
        QPolygonF polygon;
        polygon.reserve(static_cast<int>((*parsed)->size()));
        for (const QPointF& point : **parsed)
            polygon << point;
        context->polygon(polygon, pen, brush);
    }
    return true;
}

inline bool drawLine(QCPDrawContext *context, PyObject *a, PyObject *b, const QPen& pen)
{
    QCP::Position start;
    if (!drawPosition(a, "a", start))
        return false;
    QCP::Position end;
    if (!drawPosition(b, "b", end))
        return false;
    context->line(start, end, pen);
    return true;
}

inline bool drawCircle(QCPDrawContext *context, PyObject *centreObject, PyObject *radiusObject,
                       const QPen& pen, const QBrush& brush)
{
    QCP::Position centre;
    if (!drawPosition(centreObject, "centre", centre))
        return false;
    // Each converts to the other, so the type decides: a plain number is in data units.
    PyTypeObject *lengthType = Shiboken::Conversions::getPythonTypeObject("QCP::PixelLength");
    if (lengthType && PyObject_TypeCheck(radiusObject, lengthType)) {
        QCP::PixelLength length;
        if (!drawPixelLength(radiusObject, "radius", length))
            return false;
        context->circle(centre, length, pen, brush);
        return true;
    }
    const double radius = PyFloat_AsDouble(radiusObject);
    if (radius == -1.0 && PyErr_Occurred()) {
        PyErr_Clear();
        PyErr_SetString(PyExc_TypeError, "radius must be a number or a QCP.PixelLength");
        return false;
    }
    context->circle(centre, radius, pen, brush);
    return true;
}

inline bool drawRoundedRect(QCPDrawContext *context, PyObject *a, PyObject *b,
                            PyObject *radiusObject, const QPen& pen, const QBrush& brush)
{
    QCP::Position start;
    if (!drawPosition(a, "a", start))
        return false;
    QCP::Position end;
    if (!drawPosition(b, "b", end))
        return false;
    QCP::PixelLength radius;
    if (!drawPixelLength(radiusObject, "radius", radius))
        return false;
    context->roundedRect(start, end, radius, pen, brush);
    return true;
}

inline bool drawEllipse(QCPDrawContext *context, PyObject *a, PyObject *b, const QPen& pen,
                        const QBrush& brush)
{
    QCP::Position start;
    if (!drawPosition(a, "a", start))
        return false;
    QCP::Position end;
    if (!drawPosition(b, "b", end))
        return false;
    context->ellipse(start, end, pen, brush);
    return true;
}

inline bool drawRect(QCPDrawContext *context, PyObject *a, PyObject *b, const QPen& pen,
                     const QBrush& brush)
{
    QCP::Position start;
    if (!drawPosition(a, "a", start))
        return false;
    QCP::Position end;
    if (!drawPosition(b, "b", end))
        return false;
    context->rect(start, end, pen, brush);
    return true;
}

inline bool drawFillBetween(QCPDrawContext *context, PyObject *upperObject,
                            PyObject *lowerObject, const QBrush& brush)
{
    auto upper = drawPoints(upperObject, "upper");
    if (!upper)
        return false;
    auto lower = drawPoints(lowerObject, "lower");
    if (!lower)
        return false;
    if ((*upper)->size() != (*lower)->size()) {
        PyErr_SetString(PyExc_ValueError, "upper and lower must have the same length");
        return false;
    }
    if (!(*upper)->empty())
        context->fillBetween(*upper, *lower, brush);
    return true;
}

inline bool drawTriangles(QCPDrawContext *context, PyObject *cornersObject, PyObject *colorsObject)
{
    auto corners = drawPoints(cornersObject, "corners");
    if (!corners)
        return false;
    if ((*corners)->size() % 3 != 0) {
        PyErr_SetString(PyExc_ValueError, "corners must have three points for each triangle");
        return false;
    }
    auto colors = drawColors(colorsObject, "colors", (*corners)->size() / 3, "triangle");
    if (!colors)
        return false;
    if (!(*corners)->empty())
        context->triangles(*corners, *colors);
    return true;
}

inline bool drawMarkers(QCPDrawContext *context, PyObject *pointsObject, PyObject *colorsObject,
                        const QCPScatterStyle& style)
{
    auto points = drawPoints(pointsObject, "points");
    if (!points)
        return false;
    if (!colorsObject || colorsObject == Py_None) {
        if (!(*points)->empty())
            context->markers(*points, style);
        return true;
    }
    auto colors = drawColors(colorsObject, "colors", (*points)->size());
    if (!colors)
        return false;
    if (!(*points)->empty())
        context->markers(*points, *colors, style);
    return true;
}

inline bool drawErrorBars(QCPDrawContext *context, PyObject *centresObject,
                          PyObject *spansObject, const QPen& pen)
{
    auto centres = drawPoints(centresObject, "centres");
    if (!centres)
        return false;
    auto spans = drawPoints(spansObject, "spans");
    if (!spans)
        return false;
    if ((*centres)->size() != (*spans)->size()) {
        PyErr_SetString(PyExc_ValueError, "centres and spans must have the same length");
        return false;
    }
    if (!(*centres)->empty())
        context->errorBars(*centres, *spans, pen);
    return true;
}

inline bool drawErrorBars(QCPDrawContext *context, PyObject *centresObject,
                          PyObject *endsObject, bool alongKeys, double whiskerWidth,
                          double symbolGap, const QPen& pen, bool inPixels)
{
    auto centres = drawPoints(centresObject, "centres");
    if (!centres)
        return false;
    auto ends = drawPoints(endsObject, "ends");
    if (!ends)
        return false;
    if ((*ends)->size() != 2 * (*centres)->size()) {
        PyErr_SetString(PyExc_ValueError, "ends must have two entries per centre");
        return false;
    }
    if (!(*centres)->empty())
        context->errorBars(*centres, *ends, alongKeys, whiskerWidth, symbolGap, pen, inPixels);
    return true;
}

inline bool drawText(QCPDrawContext *context, PyObject *atObject, PyObject *textObject,
                     PyObject *styleObject)
{
    QCP::Position at;
    if (!drawPosition(atObject, "at", at))
        return false;
    QString text;
    if (!copyValueFromPython<QString>("QString", textObject, text))
        return false;
    QCPTextStyle style;
    if (!copyValueFromPython<QCPTextStyle>("QCPTextStyle", styleObject, style))
        return false;
    context->text(at, text, style);
    return true;
}

inline bool drawText(QCPDrawContext *context, PyObject *first, PyObject *second,
                     PyObject *third, PyObject *fourth)
{
    QCP::Position a;
    if (!drawPosition(first, "a", a))
        return false;
    QCP::Position b;
    bool secondIsPosition = positionFromPython(second, b);
    if (secondIsPosition) {
        QString text;
        if (!copyValueFromPython<QString>("QString", third, text))
            return false;
        QCPTextStyle style;
        if (!copyValueFromPython<QCPTextStyle>("QCPTextStyle", fourth, style))
            return false;
        context->text(a, b, text, style);
        return true;
    }
    PyErr_Clear();
    QString text;
    SbkConverter *textConverter = Shiboken::Conversions::getConverter("QString");
    if (!textConverter || !Shiboken::Conversions::isPythonToCppConvertible(textConverter, second)) {
        PyErr_SetString(PyExc_TypeError, "text must be a QString or a position");
        return false;
    }
    Shiboken::Conversions::pythonToCppCopy(textConverter, second, &text);
    QCPTextStyle style;
    if (!copyValueFromPython<QCPTextStyle>("QCPTextStyle", third, style))
        return false;
    QSize glyphSize;
    if (!copyValueFromPython<QSize>("QSize", fourth, glyphSize))
        return false;
    context->text(a, text, style, glyphSize);
    return true;
}

inline bool drawPath(QCPDrawContext *context, PyObject *originObject, const QPainterPath& path,
                     const QPen& pen, const QBrush& brush)
{
    QCP::Position origin;
    if (!drawPosition(originObject, "origin", origin))
        return false;
    context->path(origin, path, pen, brush);
    return true;
}

inline bool drawImage(QCPDrawContext *context, PyObject *a, PyObject *b, const QImage& image,
                      const QRectF& source, bool smooth)
{
    QCP::Position start;
    if (!drawPosition(a, "a", start))
        return false;
    QCP::Position end;
    if (!drawPosition(b, "b", end))
        return false;
    context->image(start, end, image, source, smooth);
    return true;
}

inline bool drawThemeIsContextFallback(const QCPTheme& theme)
{
    return theme.parent() == nullptr
        && !Shiboken::BindingManager::instance().retrieveWrapper(
            static_cast<const void*>(&theme));
}

inline PyObject *drawContextTheme(QCPDrawContext *context)
{
    const QCPTheme& theme = context->theme();
    if (drawThemeIsContextFallback(theme))
        return PyObject_CallObject(reinterpret_cast<PyObject*>(Shiboken::SbkType<QCPTheme>()),
                                   nullptr);
    return neoqcpOwnedToPython(Shiboken::SbkType<QCPTheme>(), const_cast<QCPTheme*>(&theme),
                               nullptr);
}

inline std::shared_ptr<PyObject> drawHoldCallable(PyObject *callable)
{
    Py_INCREF(callable);
    return std::shared_ptr<PyObject>(callable, [](PyObject *held) {
        if (pythonIsGone())
            return;
        Shiboken::GilState gil;
        Py_DECREF(held);
    });
}

// QCPItem::createAnchor() is protected; a member pointer named through a subclass may call it.
struct ItemAnchorAccess : QCPItem
{
    static constexpr auto create = &ItemAnchorAccess::createAnchor;
};

// The functions of an item's own anchors, by name. They stay on the item's Python object, not in C++: such a
// function mostly holds its item, and Python's collector sees that circle there.
constexpr const char *anchorFunctions = "_anchorFunctions";

inline QCP::Position itemAnchorFromPython(const QCPItem *item, const QByteArray& name)
{
    const QCP::Position nowhere = QCP::Data { qQNaN(), qQNaN() };
    if (pythonIsGone())
        return nowhere;
    Shiboken::GilState gil;
    SbkObject *wrapper = Shiboken::BindingManager::instance().retrieveWrapper(static_cast<const void *>(item));
    if (!wrapper)
        return nowhere;
    Shiboken::AutoDecRef owner(reinterpret_cast<PyObject *>(wrapper));
    Py_INCREF(owner.object()); // the function may drop the last reference to its item
    Shiboken::AutoDecRef functions(PyObject_GetAttrString(owner, anchorFunctions));
    Shiboken::AutoDecRef where(functions.isNull() ? nullptr : PyMapping_GetItemString(functions, name.constData()));
    Shiboken::AutoDecRef position(where.isNull() ? nullptr : PyObject_CallObject(where, nullptr));
    QCP::Position result;
    if (!position.isNull() && drawPosition(position, "an anchor's place", result))
        return result;
    PyErr_WriteUnraisable(where.isNull() ? owner.object() : where.object());
    return nowhere;
}

inline std::optional<QCPItemAnchorOps> createItemAnchor(PyObject *self, QCPItem *item, const QString& name, PyObject *where)
{
    if (!Shiboken::Object::hasCppWrapper(reinterpret_cast<SbkObject *>(self))) {
        PyErr_SetString(PyExc_TypeError, "createAnchor is protected: call it from a QCPItem subclass");
        return std::nullopt;
    }
    if (!PyCallable_Check(where)) {
        PyErr_SetString(PyExc_TypeError, "createAnchor() needs a callable that returns a position");
        return std::nullopt;
    }
    if (item->hasAnchor(name)) {
        PyErr_Format(PyExc_ValueError, "the item has an anchor named %s already", qUtf8Printable(name));
        return std::nullopt;
    }
    if (!PyObject_HasAttrString(self, anchorFunctions)) {
        Shiboken::AutoDecRef empty(PyDict_New());
        if (empty.isNull() || PyObject_SetAttrString(self, anchorFunctions, empty) < 0)
            return std::nullopt;
    }
    const QByteArray key = name.toUtf8();
    Shiboken::AutoDecRef functions(PyObject_GetAttrString(self, anchorFunctions));
    if (functions.isNull() || PyMapping_SetItemString(functions, key.constData(), where) < 0)
        return std::nullopt;
    return (item->*ItemAnchorAccess::create)(name, [item, key] { return itemAnchorFromPython(item, key); });
}

inline PyObject *drawPainterToPython(QPainter& painter)
{
    SbkConverter *converter = Shiboken::Conversions::getConverter("QPainter");
    if (!converter)
        return nullptr;
    PyObject *wrapper = Shiboken::Conversions::pointerToPython(
        converter, static_cast<QPainter*>(&painter));
    if (!wrapper)
        return nullptr;
    Shiboken::Object::releaseOwnership(reinterpret_cast<SbkObject *>(wrapper));
    return wrapper;
}

inline bool drawContextPainter(QCPDrawContext *context, PyObject *callback)
{
    if (!PyCallable_Check(callback)) {
        PyErr_SetString(PyExc_TypeError, "painter() needs a callable");
        return false;
    }
    const std::shared_ptr<PyObject> held = drawHoldCallable(callback);
    context->painter([held](QCPPainter& painter, const QCPTransform& transform) {
        if (pythonIsGone())
            return;
        Shiboken::GilState gil;
        Shiboken::AutoDecRef painterObject(drawPainterToPython(painter));
        if (painterObject.isNull()) {
            PyErr_WriteUnraisable(held.get());
            return;
        }
        SbkConverter *transformConverter = Shiboken::Conversions::getConverter("QCPTransform");
        Shiboken::AutoDecRef transformObject(
            Shiboken::Conversions::copyToPython(transformConverter, &transform));
        if (transformObject.isNull()) {
            PyErr_WriteUnraisable(held.get());
            Shiboken::Object::invalidate(painterObject.object());
            return;
        }
        Shiboken::AutoDecRef result(PyObject_CallFunctionObjArgs(
            held.get(), painterObject.object(), transformObject.object(), nullptr));
        if (result.isNull())
            PyErr_WriteUnraisable(held.get());
        Shiboken::Object::invalidate(painterObject.object());
    });
    return true;
}

#endif
