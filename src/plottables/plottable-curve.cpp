/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                            **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
**           Author: Emanuel Eichhammer                                   **
**  Website/Contact: https://www.qcustomplot.com/                         **
**             Date: 06.11.22                                             **
**          Version: 2.1.1                                                **
****************************************************************************/

#include "plottable-curve.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../painting/painter.h"
#include "plottable-color-runs.h"

#include <cmath>
#include <limits>
#include <memory>
#include <numeric>
#include <span>
#include <typeinfo>
#include <vector>

namespace
{
//! The colour of the data point \a dataIndex, transparent where it has none (a gap).
QRgb pointColour(const qcp::ColorScalarMapper& mapper, qsizetype dataIndex)
{
    const int bucket = mapper.bucket(dataIndex);
    return bucket == qcp::ColorScalarMapper::kGap ? qRgba(0, 0, 0, 0)
                                                  : qcp::runColor(mapper, bucket).rgba();
}

//! One colour per vertex of the curve, matching the shared line's convention: a segment takes the
//! colour of the point it ends on.
std::shared_ptr<const std::vector<QRgb>> vertexColours(const qcp::ColorScalarMapper& mapper,
                                                       const QVector<qsizetype>& vertexIndices)
{
    const qsizetype count = vertexIndices.size();
    auto colours
        = std::make_shared<std::vector<QRgb>>(static_cast<std::size_t>(count), qRgba(0, 0, 0, 0));
    for (qsizetype k = 0; k < count; ++k)
        (*colours)[static_cast<std::size_t>(k)]
            = pointColour(mapper, vertexIndices[std::min(k + 1, count - 1)]);
    return colours;
}

std::shared_ptr<const std::vector<QPointF>> sharedPoints(std::vector<QPointF> points)
{
    return std::make_shared<const std::vector<QPointF>>(std::move(points));
}
} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPCurveData
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPCurveData
  \brief Holds the data of one single data point for QCPCurve.

  The stored data is:
  \li \a t: the free ordering parameter of this curve point, like in the mathematical vector
  <em>(x(t), y(t))</em>. (This is the \a sortKey)
  \li \a key: coordinate on the key axis of this curve point (this is the \a mainKey)
  \li \a value: coordinate on the value axis of this curve point (this is the \a mainValue)

  \see qcp::RowOfNumbers
*/

/* start documentation of inline functions */

/*! \fn double QCPCurveData::sortKey() const

  Returns the \a t member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn static QCPCurveData QCPCurveData::fromSortKey(double sortKey)

  Returns a data point with the specified \a sortKey (assigned to the data point's \a t member).
  All other members are set to zero.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn static static bool QCPCurveData::sortKeyIsMainKey()

  Since the member \a key is the data point key coordinate and the member \a t is the data ordering
  parameter, this method returns false.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn double QCPCurveData::mainKey() const

  Returns the \a key member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn double QCPCurveData::mainValue() const

  Returns the \a value member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn QCPRange QCPCurveData::valueRange() const

  Returns a QCPRange with both lower and upper boundary set to \a value of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/* end documentation of inline functions */

/*!
  Constructs a curve data point with t, key and value set to zero.
*/
QCPCurveData::QCPCurveData() : t(0), key(0), value(0) { }

/*!
  Constructs a curve data point with the specified \a t, \a key and \a value.
*/
QCPCurveData::QCPCurveData(double t, double key, double value) : t(t), key(key), value(value) { }

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPCurve
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPCurve
  \brief A plottable representing a parametric curve in a plot.

  \image html QCPCurve.png

  Unlike QCPGraph, plottables of this type may have multiple points with the same key coordinate,
  so their visual representation can have \a loops. This is realized by introducing a third
  coordinate \a t, which defines the order of the points described by the other two coordinates \a
  x and \a y.

  To plot data, assign it with the \ref setData or \ref addData functions. \ref at and \ref rows
  read it back.

  Gaps in the curve can be created by adding data points with NaN as key and value
  (<tt>qQNaN()</tt> or <tt>std::numeric_limits<double>::quiet_NaN()</tt>) in between the two data
  points that shall be separated.

  \section qcpcurve-appearance Changing the appearance

  The appearance of the curve is determined by the pen and the brush (\ref setPen, \ref setBrush).

  \section qcpcurve-usage Usage

  Like all data representing objects in QCustomPlot, the QCPCurve is a plottable
  (QCPPlottable). So the plottable-interface of QCustomPlot applies
  (QCustomPlot::plottable, QCustomPlot::removePlottable, etc.)

  Usually, you first create an instance:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcurve-creation-1
  which registers it with the QCustomPlot instance of the passed axes. Note that this QCustomPlot
  instance takes ownership of the plottable, so do not delete it manually but use
  QCustomPlot::removePlottable() instead. The newly created plottable can be modified, e.g.:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcurve-creation-2
*/

/*!
  Constructs a curve which uses \a keyAxis as its key axis ("x") and \a valueAxis as its value
  axis ("y"). \a keyAxis and \a valueAxis must reside in the same QCustomPlot instance and not have
  the same orientation. If either of these restrictions is violated, a corresponding message is
  printed to the debug output (qDebug), the construction is not aborted, though.

  The created QCPCurve is automatically registered with the QCustomPlot instance inferred from \a
  keyAxis. This QCustomPlot instance takes ownership of the QCPCurve, so do not delete it manually
  but use QCustomPlot::removePlottable() instead.
*/
QCPCurve::QCPCurve()
        // A curve needs a straight segment and nothing else: no rectangle, no straight key axis.
        : QCPPlottable1D<QCPCurveData, QCPLine>(QCP::capStraightSegments)
{
    // One component: the whole curve is one line, with one pen and one marker style.
    mComponents.resize(1);
    mComponents[0].name = QStringLiteral("curve");

    // modify inherited properties from abstract plottable:
    // The pen is the plottable's default, not a colour named by a user: the curve takes the cycle
    // colour, at the cosmetic width 2.x gave it.
    mPen = QPen(Qt::black, 0);
    mComponents[0].pen = mPen;
    mComponents[0].selectedPen = defaultSelectedPen(mPen);
    mBrush = Qt::NoBrush;

    QCPLine::setScatterStyle(QCPScatterStyle());
    QCPLine::setLineStyle(lsLine);
    QCPLine::setScatterSkip(0);
}

QCPCurve::~QCPCurve() { }

QString QCPCurve::componentDefaultName(int index) const
{
    Q_UNUSED(index);
    return QStringLiteral("curve");
}

QCPCurveFeed QCPCurve::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return { feedChannel(), this };
}

/*! \overload

  Replaces the current data with the provided points in \a t, \a keys and \a values. Vectors
  of different lengths are refused.

  If you can guarantee that the passed data points are sorted by \a t in ascending order, you can
  set \a alreadySorted to true, to improve performance by saving a sorting run.

  \see addData
*/
void QCPCurve::setData(std::vector<double> t, std::vector<double> keys,
                       std::vector<double> values, bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(t, keys, values),
                        "ts, keys and values have different sizes");
    setColumns(std::move(t),
               qcp::detail::listOf(std::move(keys), std::move(values)),
               alreadySorted);
}

/*! \overload

  Replaces the current data with the provided points in \a keys and \a values. Vectors of
  different lengths are refused.

  The t parameter of each data point will be set to the integer index of the respective key/value
  pair.

  \see addData
*/
void QCPCurve::setData(std::vector<double> keys, std::vector<double> values)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values), "keys and values have different sizes");
    std::vector<double> t(keys.size());
    std::iota(t.begin(), t.end(), 0.0);
    setColumns(std::move(t), qcp::detail::listOf(std::move(keys), std::move(values)), true);
}

/*! \overload

  The curve has one component, so the pen it remembers is the pen it draws with: handing it the
  same pen again must not repaint.
*/
void QCPCurve::setPen(const QPen& pen)
{
    if (mPen == pen && component(0).pen == pen
        && component(0).selectedPen == QCPLine::defaultSelectedPen(pen))
        return;
    QCPLine::setPen(pen);
}

/*! \overload

  Adds the provided points in \a t, \a keys and \a values to the current data. Vectors of
  different lengths are refused.

  If you can guarantee that the passed data points are sorted by \a keys in ascending order, you
  can set \a alreadySorted to true, to improve performance by saving a sorting run.
*/
void QCPCurve::addData(std::vector<double> t, std::vector<double> keys,
                       std::vector<double> values, bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(t, keys, values),
                        "ts, keys and values have different sizes");
    addColumns(t, qcp::detail::listOf(std::move(keys), std::move(values)), alreadySorted);
}

/*! \overload

  Adds the provided points in \a keys and \a values to the current data. Vectors of
  different lengths are refused.

  The t parameter of each data point will be set to the integer index of the respective key/value
  pair.
*/
void QCPCurve::addData(std::vector<double> keys, std::vector<double> values)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values), "keys and values have different sizes");
    std::vector<double> t(keys.size());
    std::iota(t.begin(), t.end(), nextT());
    addColumns(t, qcp::detail::listOf(std::move(keys), std::move(values)), true);
}

/*! \overload
  Adds the provided data point as \a t, \a key and \a value to the current data.
*/
void QCPCurve::addData(double t, double key, double value)
{
    addRow(QCPCurveData(t, key, value));
}

/*! \overload

  Adds the provided data point as \a key and \a value to the current data.

  The t parameter is generated automatically by increments of 1 for each point, starting at the
  highest t of previously existing data or 0, if the curve data is empty.
*/
void QCPCurve::addData(double key, double value)
{
    addRow(QCPCurveData(nextT(), key, value));
}

// The t of a point that is given none: one after the last.
double QCPCurve::nextT() const
{
    return hasRows() ? at(dataCount() - 1).t + 1.0 : 0.0;
}

void QCPCurve::rowsChanged()
{
    if (mColor.hasValues() && mColor.size() != dataCount())
        clearColorValues();
}

/*!
  Implements a selectTest specific to this plottable's point geometry.

  If \a details is not 0, it will be set to a \ref QCPDataSelection, describing the closest data
  point to \a pos.

  \seebaseclassmethod \ref QCPPlottable::selectTest
*/
double QCPCurve::selectTest(const QPointF& pos, bool onlySelectable, QVariant* details) const
{
    if ((onlySelectable && mSelectable == QCP::stNone) || !hasRows())
        return -1;
    if (!mSystem)
        return -1;

    if (mSystem->contains(pos)
        || mParentPlot->interactions().testFlag(QCP::iSelectPlottablesBeyondAxisRect))
    {
        qsizetype closest = dataCount();
        double result = pointDistance(pos, closest);
        if (details && result >= 0)
            details->setValue(QCPDataSelection(QCPDataRange(closest, closest + 1)));
        return result;
    }
    else
        return -1;
}

std::optional<QCP::Data> QCPCurve::followedPoint(double key, int column, bool interpolating) const
{
    if (column != 0)
        return std::nullopt;
    const QCPPlottableInterface1D* data
        = const_cast<QCPCurve*>(this)->interface1D().get();
    if (!data)
        return std::nullopt;
    const std::optional<qcp::detail::FollowedRows> rows
        = qcp::detail::followedRows(*data, key, interpolating);
    if (!rows)
        return std::nullopt;
    const auto pointAt = [data](qsizetype index)
    { return QCP::Data { data->dataMainKey(index), data->dataMainValue(index) }; };
    if (rows->previous == rows->next)
        return pointAt(rows->previous);
    const QCP::Data a = pointAt(rows->previous), b = pointAt(rows->next);
    return QCP::Data { a.x + (b.x - a.x) * rows->fraction, a.y + (b.y - a.y) * rows->fraction };
}

/* inherits documentation from base class */
QCPRange QCPCurve::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    return currentRows().keyRange(foundRange, inSignDomain);
}

/* inherits documentation from base class */
QCPRange QCPCurve::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                 const QCPRange& inKeyRange) const
{
    return currentRows().valueRange(foundRange, inSignDomain, inKeyRange);
}

std::optional<qsizetype> QCPCurve::colorValueCount() const
{
    return hasRows() ? std::optional<qsizetype>(dataCount()) : std::nullopt;
}

bool QCPCurve::showsColorScale() const
{
    return mColor.hasValues() && mColor.size() == dataCount();
}

bool QCPCurve::acceptsLineStyle(LineStyle style) const
{
    QCP_CHECK_OR_RETURN(style == lsNone || style == lsLine,
                        "a curve draws a plain line or none: a step or impulse style needs "
                        "vertices the curve does not have",
                        false);
    return true;
}

/* inherits documentation from base class */
void QCPCurve::draw(QCPDrawContext& context) const
{
    if (!mSystem || !hasRows())
        return;
    const QCPLineComponent& comp = component(0);
    if (!comp.visible)
        return;

    if (mBrush.style() != Qt::NoBrush && mBrush.color().alpha() != 0)
        recordFill(context);

    // Values set for other data, of another size, would colour the wrong points.
    const bool coloured = showsColorScale();
    QList<QCPDataRange> selectedSegments, unselectedSegments;
    getDataSegments(selectedSegments, unselectedSegments);
    recordSegments(context, unselectedSegments, false, coloured);
    recordSegments(context, selectedSegments, true, coloured);

    // Only a decorator subclass draws a decoration of its own: the base class's is empty, and
    // recording a painter callback for it would make every selection change a view change.
    if (mSelectionDecorator && !selection().isEmpty()
        && typeid(*mSelectionDecorator) != typeid(QCPSelectionDecorator))
        context.painter(
            [this](QCPPainter& painter, const QCPTransform&)
            {
                if (mSelectionDecorator)
                    mSelectionDecorator->drawDecoration(&painter, selection());
            });
}

// The fill is one polygon per finite run, in data space: a NaN row is a gap, as it is in the line,
// and a self-crossing run needs the rasteriser's rule, not a triangulation.
void QCPCurve::recordFill(QCPDrawContext& context) const
{
    std::vector<QCP::Position> polygon;
    const auto flush = [&] {
        if (!polygon.empty())
            context.polygon(polygon, QPen(Qt::NoPen), mBrush);
        polygon.clear();
    };
    const Rows rows = currentRows();
    for (const QCPCurveData point : rows)
    {
        if (std::isfinite(point.key) && std::isfinite(point.value))
            polygon.push_back(QCP::Data { point.key, point.value });
        else
            flush();
    }
    flush();
}

/*! \internal

  Records \a segments in order, each with the pen and marker style its selection state draws with:
  the selection decorator's for a selected range, the component's otherwise.
*/
void QCPCurve::recordSegments(QCPDrawContext& context, const QList<QCPDataRange>& segments,
                              bool selected, bool coloured) const
{
    const QCPLineComponent& comp = component(0);
    const QPen pen = selected && mSelectionDecorator ? mSelectionDecorator->pen() : comp.pen;
    for (const QCPDataRange& segment : segments)
    {
        // An unselected range reaches one point into the selected one, so the two lines meet.
        const QCPDataRange lineRange(selected ? segment.begin() : qMax(0, segment.begin() - 1),
                                     selected ? segment.end()
                                              : qMin(dataCount(), segment.end() + 1));
        recordLine(context, lineRange, pen, coloured);

        const QCPScatterStyle style = markerStyle(
            selected && mSelectionDecorator
                ? mSelectionDecorator->getFinalScatterStyle(comp.scatterStyle)
                : comp.scatterStyle,
            comp.pen);
        if (style.isNone())
            continue;
        recordMarkers(context, segment, style, coloured);
    }
}

/*! \internal

  Records the line of \a range: one data-space polyline, with one colour per vertex when the curve
  is coloured. NaNs stay in the polyline, where both replays split the line.
*/
void QCPCurve::recordLine(QCPDrawContext& context, const QCPDataRange& range, const QPen& pen,
                          bool coloured) const
{
    if (component(0).lineStyle == lsNone || range.size() < 2)
        return;

    const Rows rows = currentRows();
    std::vector<QPointF> points;
    points.reserve(static_cast<std::size_t>(range.size()));
    QVector<qsizetype> indices;
    if (coloured)
        indices.reserve(range.size());
    for (qsizetype index = range.begin(); index < range.end(); ++index)
    {
        const QCPCurveData point = rows[index];
        points.emplace_back(point.key, point.value);
        if (coloured)
            indices.append(index);
    }
    context.polyline(sharedPoints(std::move(points)),
                     coloured ? vertexColours(mColor, indices) : nullptr, pen);
}

/*! \internal

  Records the markers of \a range: every mScatterSkip+1-th data point, skipping non-finite ones,
  as the old getScatters() did.
*/
void QCPCurve::recordMarkers(QCPDrawContext& context, const QCPDataRange& range,
                             const QCPScatterStyle& style, bool coloured) const
{
    const int skip = mScatterSkip + 1;
    qsizetype first = range.begin();
    const qsizetype remainder = first % skip;
    if (remainder != 0)
        first += skip - remainder;

    const Rows rows = currentRows();
    auto points = std::make_shared<std::vector<QPointF>>();
    auto colours = std::make_shared<std::vector<QRgb>>();
    for (qsizetype index = first; index < range.end(); index += skip)
    {
        const QCPCurveData point = rows[index];
        if (!qIsFinite(point.key) || !qIsFinite(point.value))
            continue;
        points->emplace_back(point.key, point.value);
        if (coloured)
            colours->push_back(pointColour(mColor, index));
    }
    if (!points->empty())
        context.markers(points, coloured ? colours : nullptr, style);
}

/* inherits documentation from base class */
void QCPCurve::drawLegendIcon(QCPDrawContext& icon) const
{
    const QCPLineComponent& comp = component(0);
    // The icon has no data of its own: an invisible box gives the replay the extent it fits the
    // drawing to, as the old icon filled the legend rect.
    icon.rect(QCP::Data { 0.0, -0.5 }, QCP::Data { 1.0, 0.5 }, QPen(Qt::NoPen),
              QBrush(Qt::NoBrush));

    if (mBrush.style() != Qt::NoBrush && mBrush.color().alpha() != 0)
        icon.rect(QCP::Data { 0.0, -0.15 }, QCP::Data { 1.0, 0.15 }, QPen(Qt::NoPen), mBrush);

    if (component(0).lineStyle != lsNone)
    {
        std::vector<QPointF> points;
        std::shared_ptr<const std::vector<QRgb>> colours;
        if (mColor.hasValues())
        {
            auto lineColours = std::make_shared<std::vector<QRgb>>();
            for (int s = 0; s <= 4; ++s)
            {
                points.emplace_back(s / 4.0, 0.0);
                lineColours->push_back(qcp::runColor(mColor, s * 255 / 4).rgba());
            }
            colours = lineColours;
        }
        else
        {
            points.emplace_back(0.0, 0.0);
            points.emplace_back(1.0, 0.0);
        }
        icon.polyline(sharedPoints(std::move(points)), colours, comp.pen);
    }

    if (!comp.scatterStyle.isNone())
    {
        std::vector<QPointF> marker { { 0.5, 0.0 } };
        icon.markers(sharedPoints(std::move(marker)), markerStyle(comp.scatterStyle, comp.pen));
    }
}

/*!
  Returns the distance in pixels from \a pixelPoint to the curve: the nearest data point, or the
  nearest segment between two finite points. Sets \a closest to the nearest data point, since
  the distance to the curve line is also taken into account.

  If either the curve has no data or if the line style is \ref lsNone and the scatter style's shape
  is \ref QCPScatterStyle::ssNone (i.e. there is no visual representation of the curve), returns
  -1.0.
*/
double QCPCurve::pointDistance(const QPointF& pixelPoint, qsizetype& closest) const
{
    const Rows rows = currentRows();
    closest = rows.size();
    if (rows.isEmpty())
        return -1.0;
    if (component(0).lineStyle == lsNone && component(0).scatterStyle.isNone())
        return -1.0;

    const qcp::NearestRow found = keyAxisRaw() ? nearestRow(pixelPoint) : nearestMappedRow(pixelPoint);
    if (found.row < 0)
        return -1.0;
    closest = found.row;
    return qSqrt(found.distanceSqr());
}

qcp::NearestRow QCPCurve::nearestRow(const QPointF& click) const
{
    const Rows rows = currentRows();
    const auto toPixel = [this](double key, double value) { return coordsToPixels(key, value); };
    const auto pixelOf = [&](qsizetype row)
    {
        const QCPCurveData point = rows[row];
        return coordsToPixels(point.key, point.value);
    };
    const bool hasLine = component(0).lineStyle != lsNone;
    return rowBoxes().nearest(click, toPixel, [&](qsizetype begin, qsizetype end, qcp::NearestRow& found)
    {
        QPointF pixel = pixelOf(begin);
        for (qsizetype row = begin; row < end; ++row)
        {
            found.addRow(QCPVector2D(pixel - click).lengthSquared(), row);
            if (row + 1 >= rows.size())
                return;
            const QPointF next = pixelOf(row + 1);
            if (hasLine)
                found.addLine(QCPVector2D(click).distanceSquaredToLine(pixel, next));
            pixel = next;
        }
    });
}

const qcp::RowBoxes& QCPCurve::rowBoxes() const
{
    const quint64 revision = dependencyRevision();
    if (!mRowBoxes || mRowBoxes->revision != revision)
    {
        const Rows rows = currentRows();
        mRowBoxes = { revision, qcp::RowBoxes(rows.size(), [&](qsizetype row)
        {
            const QCPCurveData point = rows[row];
            return QPointF(point.key, point.value);
        }) };
    }
    return mRowBoxes->boxes;
}

// A user system may bend the axes, so a box of rows says nothing in pixels: every row is mapped, in one batch
// (C-6), since the system may build its mapping on every ask.
qcp::NearestRow QCPCurve::nearestMappedRow(const QPointF& click) const
{
    qcp::NearestRow found;
    if (!mSystem)
        return found;
    const Rows rows = currentRows();
    std::vector<QPointF> data, pixels(static_cast<std::size_t>(rows.size()));
    data.reserve(pixels.size());
    for (qsizetype row = 0; row < rows.size(); ++row)
    {
        const QCPCurveData point = rows[row];
        data.emplace_back(point.key, point.value);
    }
    mSystem->transform().map(std::span<const QPointF>(data), std::span<QPointF>(pixels));
    const bool hasLine = component(0).lineStyle != lsNone;
    for (std::size_t row = 0; row < pixels.size(); ++row)
    {
        found.addRow(QCPVector2D(pixels[row] - click).lengthSquared(), static_cast<qsizetype>(row));
        if (hasLine && row + 1 < pixels.size())
            found.addLine(QCPVector2D(click).distanceSquaredToLine(pixels[row], pixels[row + 1]));
    }
    return found;
}
