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

#include "plottable-statisticalbox.h"
#include "../misuse.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../painting/draw-context.h"
#include "../painting/painter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <span>
#include <typeinfo>
#include <vector>

namespace
{
//! A separator between two segments of one polyline.
constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPStatisticalBoxData
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPStatisticalBoxData
  \brief Holds the data of one single data point for QCPStatisticalBox.

  The stored data is:

  \li \a key: coordinate on the key axis of this data point (this is the \a mainKey and the \a
  sortKey)

  \li \a minimum: the position of the lower whisker, typically the minimum measurement of the
  sample that's not considered an outlier.

  \li \a lowerQuartile: the lower end of the box. The lower and the upper quartiles are the two
  statistical quartiles around the median of the sample, they should contain 50% of the sample
  data.

  \li \a median: the value of the median mark inside the quartile box. The median separates the
  sample data in half (50% of the sample data is below/above the median). (This is the \a mainValue)

  \li \a upperQuartile: the upper end of the box. The lower and the upper quartiles are the two
  statistical quartiles around the median of the sample, they should contain 50% of the sample
  data.

  \li \a maximum: the position of the upper whisker, typically the maximum measurement of the
  sample that's not considered an outlier.

  Outliers are points of their own, see \ref QCPStatisticalBox::setOutliers.

  \see qcp::RowOfNumbers
*/

/* start documentation of inline functions */

/*! \fn double QCPStatisticalBoxData::sortKey() const

  Returns the \a key member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn static QCPStatisticalBoxData QCPStatisticalBoxData::fromSortKey(double sortKey)

  Returns a data point with the specified \a sortKey. All other members are set to zero.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn static static bool QCPStatisticalBoxData::sortKeyIsMainKey()

  Since the member \a key is both the data point key coordinate and the data ordering parameter,
  this method returns true.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn double QCPStatisticalBoxData::mainKey() const

  Returns the \a key member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn double QCPStatisticalBoxData::mainValue() const

  Returns the \a median member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn QCPRange QCPStatisticalBoxData::valueRange() const

  Returns a QCPRange spanning from the \a minimum to the \a maximum member of this statistical box
  data point. The outliers are not part of it.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/* end documentation of inline functions */

/*!
  Constructs a data point with key and all values set to zero.
*/
/*!
  Constructs a data point with the specified \a key, \a minimum, \a lowerQuartile, \a median, \a
  upperQuartile and \a maximum.
*/
////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPStatisticalBox
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPStatisticalBox
  \brief A plottable representing a single statistical box in a plot.

  \image html QCPStatisticalBox.png

  To plot data, assign it with the \ref setData or \ref addData functions. \ref at and \ref rows
  read it back.

  A box can have outliers, drawn as scatter points at its key: give them to \ref setOutliers, or with
  the box to \ref addData(double,double,double,double,double,double,const QVector<double>&) "addData".

  \section qcpstatisticalbox-appearance Changing the appearance

  The appearance of each data point box, ranging from the lower to the upper quartile, is
  controlled via \ref setPen and \ref setBrush. You may change the width of the boxes with \ref
  setWidth in plot coordinates.

  Each data point's visual representation also consists of two whiskers. Whiskers are the lines
  which reach from the upper quartile to the maximum, and from the lower quartile to the minimum.
  The appearance of the whiskers can be modified with: \ref setWhiskerPen, \ref setWhiskerBarPen,
  \ref setWhiskerWidth. The whisker width is the width of the bar perpendicular to the whisker at
  the top (for maximum) and bottom (for minimum). If the whisker pen is changed, make sure to set
  the \c capStyle to \c Qt::FlatCap. Otherwise the backbone line might exceed the whisker bars by a
  few pixels due to the pen cap being not perfectly flat.

  \ref setNotches narrows a box round its median.

  The median indicator line inside the box has its own pen, \ref setMedianPen.

  The outlier data points are drawn as normal scatter points. Their look can be controlled with
  \ref setOutlierStyle

  \section qcpstatisticalbox-usage Usage

  Like all data representing objects in QCustomPlot, the QCPStatisticalBox is a plottable
  (QCPPlottable). So the plottable-interface of QCustomPlot applies
  (QCustomPlot::plottable, QCustomPlot::removePlottable, etc.)

  Usually, you first create an instance:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpstatisticalbox-creation-1
  which registers it with the QCustomPlot instance of the passed axes. Note that this QCustomPlot
  instance takes ownership of the plottable, so do not delete it manually but use
  QCustomPlot::removePlottable() instead. The newly created plottable can be modified, e.g.:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpstatisticalbox-creation-2
*/

/*! \fn void QCPStatisticalBox::widthChanged(double width)

  This signal is emitted when \ref width changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPStatisticalBox::whiskerWidthChanged(double whiskerWidth)

  This signal is emitted when \ref whiskerWidth changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPStatisticalBox::whiskerPenChanged(const QPen& whiskerPen)

  This signal is emitted when \ref whiskerPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPStatisticalBox::whiskerBarPenChanged(const QPen& whiskerBarPen)

  This signal is emitted when \ref whiskerBarPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPStatisticalBox::whiskerAntialiasedChanged(bool whiskerAntialiased)

  This signal is emitted when \ref whiskerAntialiased changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPStatisticalBox::medianPenChanged(const QPen& medianPen)

  This signal is emitted when \ref medianPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPStatisticalBox::outlierStyleChanged(const QCPScatterStyle& outlierStyle)

  This signal is emitted when \ref outlierStyle changes, after the plot delivers its deferred
  signals.
*/

/*!
  Constructs a statistical box which uses \a keyAxis as its key axis ("x") and \a valueAxis as its
  value axis ("y"). \a keyAxis and \a valueAxis must reside in the same QCustomPlot instance and
  not have the same orientation. If either of these restrictions is violated, a corresponding
  message is printed to the debug output (qDebug), the construction is not aborted, though.

  The created QCPStatisticalBox is automatically registered with the QCustomPlot instance inferred
  from \a keyAxis. This QCustomPlot instance takes ownership of the QCPStatisticalBox, so do not
  delete it manually but use QCustomPlot::removePlottable() instead.
*/
QCPStatisticalBox::QCPStatisticalBox()
        : QCPPlottable1D<QCPStatisticalBoxData>()
        , mWidth(0.5)
        , mWhiskerWidth(0.2)
        , mWhiskerPen(Qt::black, 0, Qt::DashLine, Qt::FlatCap)
        , mWhiskerBarPen(Qt::black)
        , mWhiskerAntialiased(false)
        , mMedianPen(Qt::black, 3, Qt::SolidLine, Qt::FlatCap)
        , mOutlierStyle(QCPScatterStyle::ssCircle, Qt::blue, QCP::PixelLength { 6 })
{
    mPen = QPen(Qt::black);
    setBrush(Qt::NoBrush);
}

void QCPStatisticalBox::followTheme(const QCPTheme& theme)
{
    using enum qcp::detail::ThemedColor;
    const QColor color = theme.foreground();
    mThemedColors.follow(*this, Pen, color, &QCPStatisticalBox::pen, &QCPStatisticalBox::setPen);
    mThemedColors.follow(*this, WhiskerPen, color, &QCPStatisticalBox::whiskerPen,
                         &QCPStatisticalBox::setWhiskerPen);
    mThemedColors.follow(*this, WhiskerBarPen, color, &QCPStatisticalBox::whiskerBarPen,
                         &QCPStatisticalBox::setWhiskerBarPen);
    mThemedColors.follow(*this, MedianPen, color, &QCPStatisticalBox::medianPen,
                         &QCPStatisticalBox::setMedianPen);
}

QCPStatisticalBox::~QCPStatisticalBox()
{
    beginTeardown(this);
    closeFeed(); // before the outliers go
}

QCPStatisticalBoxFeed QCPStatisticalBox::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return { feedChannel(), this };
}

/*! \overload

  Replaces the current data with the provided points in \a keys, \a minimum, \a lowerQuartile, \a
  median, \a upperQuartile and \a maximum. Vectors of different lengths are refused.
  The outliers go with the boxes they belonged to.

  If you can guarantee that the passed data points are sorted by \a keys in ascending order, you
  can set \a alreadySorted to true, to improve performance by saving a sorting run.

  \see addData
*/
void QCPStatisticalBox::setData(std::vector<double> keys, std::vector<double> minimum,
                                std::vector<double> lowerQuartile, std::vector<double> median,
                                std::vector<double> upperQuartile,
                                std::vector<double> maximum, bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(
        qcp::sameSize(keys, minimum, lowerQuartile, median, upperQuartile, maximum),
        "keys, minimum, lowerQuartile, median, upperQuartile, maximum have different sizes");
    setColumns(std::move(keys),
               qcp::detail::listOf(std::move(minimum), std::move(lowerQuartile),
                                   std::move(median), std::move(upperQuartile), std::move(maximum)),
               alreadySorted);
}

void QCPStatisticalBox::setOutliers(std::vector<double> keys, std::vector<double> values)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values), "keys and values have different sizes");
    auto outliers = std::make_shared<QCPGrowableDataSource>();
    if (!outliers->append(keys, { values }))
        return; // refused and reported
    mOutliers = std::move(outliers);
    update();
    emitDataCommitted();
}

void QCPStatisticalBox::setNotches(std::vector<double> keys, std::vector<double> halfHeights)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, halfHeights), "keys and halfHeights have different sizes");
    QCP_CHECK_OR_RETURN(std::ranges::all_of(halfHeights, [](double h) { return std::isfinite(h) && h >= 0; }),
                        "the half height of a notch is finite and not negative");
    auto notches = std::make_shared<QCPGrowableDataSource>();
    if (!notches->append(keys, { halfHeights }))
        return; // refused and reported
    mNotches = std::move(notches);
    update();
    emitDataCommitted();
}

double QCPStatisticalBox::notch(double key) const
{
    const Outliers all(mNotches);
    const auto found = all.findBegin(key, false);
    return found != all.end() && found->key == key ? found->value : 0;
}

QVector<double> QCPStatisticalBox::outliers(double key) const
{
    const Outliers all = outlierRows();
    QVector<double> values;
    const auto end = all.findEnd(key, false);
    for (auto it = all.findBegin(key, false); it != end; ++it)
        values.append(it->value);
    return values;
}

void QCPStatisticalBox::rowsRemoved(double from, double to)
{
    // False when no outlier was there: nothing to do.
    [[maybe_unused]] const bool removed = mOutliers->removeBetween(from, to);
    [[maybe_unused]] const bool notchRemoved = mNotches->removeBetween(from, to);
}

/*!
  Sets the width of the boxes in key coordinates.

  \see setWhiskerWidth
*/
void QCPStatisticalBox::setWidth(double width)
{
    change(mWidth, width, &QCPStatisticalBox::widthChanged);
}

/*!
  Sets the width of the whiskers in key coordinates.

  Whiskers are the lines which reach from the upper quartile to the maximum, and from the lower
  quartile to the minimum.

  \see setWidth
*/
void QCPStatisticalBox::setWhiskerWidth(double width)
{
    change(mWhiskerWidth, width, &QCPStatisticalBox::whiskerWidthChanged);
}

/*!
  Sets the pen used for drawing the whisker backbone.

  Whiskers are the lines which reach from the upper quartile to the maximum, and from the lower
  quartile to the minimum.

  Make sure to set the \c capStyle of the passed \a pen to \c Qt::FlatCap. Otherwise the backbone
  line might exceed the whisker bars by a few pixels due to the pen cap being not perfectly flat.

  \see setWhiskerBarPen
*/
void QCPStatisticalBox::setWhiskerPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::WhiskerPen);
    change(mWhiskerPen, pen, &QCPStatisticalBox::whiskerPenChanged);
}

/*!
  Sets the pen used for drawing the whisker bars. Those are the lines parallel to the key axis at
  each end of the whisker backbone.

  Whiskers are the lines which reach from the upper quartile to the maximum, and from the lower
  quartile to the minimum.

  \see setWhiskerPen
*/
void QCPStatisticalBox::setWhiskerBarPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::WhiskerBarPen);
    change(mWhiskerBarPen, pen, &QCPStatisticalBox::whiskerBarPenChanged);
}

/*!
  Sets whether the statistical boxes whiskers are drawn with antialiasing or not.

  Note that antialiasing settings may be overridden by QCustomPlot::setAntialiasedElements and
  QCustomPlot::setNotAntialiasedElements.
*/
void QCPStatisticalBox::setWhiskerAntialiased(bool enabled)
{
    change(mWhiskerAntialiased, enabled, &QCPStatisticalBox::whiskerAntialiasedChanged);
}

/*!
  Sets the pen used for drawing the median indicator line inside the statistical boxes.
*/
void QCPStatisticalBox::setMedianPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::MedianPen);
    change(mMedianPen, pen, &QCPStatisticalBox::medianPenChanged);
}

/*!
  Sets the appearance of the outlier data points.

  Outliers can be specified with the method
  \ref addData(double key, double minimum, double lowerQuartile, double median, double
  upperQuartile, double maximum, const QVector<double> &outliers)
*/
void QCPStatisticalBox::setOutlierStyle(const QCPScatterStyle& style)
{
    change(mOutlierStyle, style, &QCPStatisticalBox::outlierStyleChanged);
}

/*! \overload

  Adds the provided points in \a keys, \a minimum, \a lowerQuartile, \a median, \a upperQuartile and
  \a maximum to the current data. Vectors of different lengths are refused.

  If you can guarantee that the passed data points are sorted by \a keys in ascending order, you
  can set \a alreadySorted to true, to improve performance by saving a sorting run.
*/
void QCPStatisticalBox::addData(std::vector<double> keys, std::vector<double> minimum,
                                std::vector<double> lowerQuartile, std::vector<double> median,
                                std::vector<double> upperQuartile,
                                std::vector<double> maximum, bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(
        qcp::sameSize(keys, minimum, lowerQuartile, median, upperQuartile, maximum),
        "keys, minimum, lowerQuartile, median, upperQuartile, maximum have different sizes");
    addColumns(keys,
               qcp::detail::listOf(std::move(minimum), std::move(lowerQuartile),
                                   std::move(median), std::move(upperQuartile), std::move(maximum)),
               alreadySorted);
}

/*! \overload

  Adds the provided data point as \a key, \a minimum, \a lowerQuartile, \a median, \a upperQuartile
  and \a maximum to the current data, with its \a outliers.
*/
void QCPStatisticalBox::addData(const QCPStatisticalBoxData& data,
                                std::vector<double> outliers)
{
    const QCPEmissionScope scope; // the box and its outliers are one change
    if (!addRow(data))
        return;
    [[maybe_unused]] const bool taken
        = mOutliers->append(QVector<double>(outliers.size(), data.key), { outliers });
    Q_ASSERT(taken); // the row was, with the same key
}

/*!
  \copydoc QCPPlottableInterface1D::selectTestRect
*/
QCPDataSelection QCPStatisticalBox::selectTestRect(const QRectF& rect, bool onlySelectable) const
{
    QCPDataSelection result;
    if ((onlySelectable && mSelectable == QCP::stNone) || !hasRows())
        return result;
    if (!keyAxisRaw() || !valueAxisRaw())
        return result;

    const Rows rows = currentRows();
    const QCPDataRange visible = visibleRows(rows);
    for (qsizetype i = visible.begin(); i < visible.end(); ++i)
        if (rect.intersects(getQuartileBox(rows[i])))
            result.addDataRange(QCPDataRange(i, i + 1), false);
    result.simplify();
    return result;
}

/*!
  Implements a selectTest specific to this plottable's point geometry.

  If \a details is not 0, it will be set to a \ref QCPDataSelection, describing the closest data
  point to \a pos.

  \seebaseclassmethod \ref QCPPlottable::selectTest
*/
double QCPStatisticalBox::selectTest(const QPointF& pos, bool onlySelectable,
                                     [[maybe_unused]] QVariant* details) const
{
    if ((onlySelectable && mSelectable == QCP::stNone) || !hasRows())
        return -1;
    if (!keyAxisRaw() || !valueAxisRaw())
        return -1;

    if (axisRectOf(keyAxisRaw())->rect().contains(pos.toPoint())
        || mParentPlot->interactions().testFlag(QCP::iSelectPlottablesBeyondAxisRect))
    {
        const Rows rows = currentRows();
        const QCPDataRange near = visibleRows(rows).intersection(rowsReaching(rows, keysAround(pos)));
        qsizetype closest = rows.size();
        double minDistSqr = (std::numeric_limits<double>::max)();
        const auto consider = [&](qsizetype row, double distSqr)
        {
            if (distSqr < minDistSqr)
            {
                minDistSqr = distSqr;
                closest = row;
            }
        };
        const double inBoxDist = mParentPlot->selectionTolerance().px * 0.99;
        for (qsizetype i = near.begin(); i < near.end(); ++i)
        {
            const QCPStatisticalBoxData box = rows[i];
            if (getQuartileBox(box).contains(pos))
                consider(i, inBoxDist * inBoxDist);
            else
                for (const QLineF& backbone : getWhiskerBackboneLines(box))
                    consider(i, QCPVector2D(pos).distanceSquaredToLine(backbone));
        }
        if (closest == rows.size())
            return -1;
        if (details)
            details->setValue(QCPDataSelection(QCPDataRange(closest, closest + 1)));
        return qSqrt(minDistSqr);
    }
    return -1;
}

/* inherits documentation from base class */
QCPRange QCPStatisticalBox::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    return keyRangeWithWidth(currentRows(), mWidth, foundRange, inSignDomain);
}

QCPRange QCPStatisticalBox::dataValueRange(qsizetype index) const
{
    QCPRange range = QCPPlottable1D::dataValueRange(index);
    if (index >= 0 && index < dataCount())
        for (const double outlier : outliers(at(index).key))
            range.expand(outlier);
    return range;
}

/* inherits documentation from base class */
QCPRange QCPStatisticalBox::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                          const QCPRange& inKeyRange) const
{
    const Rows rows = currentRows();
    const QCPRange boxes = rows.valueRange(foundRange, inSignDomain, inKeyRange);
    bool foundOutliers = false;
    const QCPRange outliers = outlierRows().valueRange(
        foundOutliers, inSignDomain, inKeyRange,
        [&rows](const QCPGraphData& outlier)
        {
            const auto box = rows.findBegin(outlier.key, false);
            return box != rows.end() && box->key == outlier.key;
        });
    if (!foundOutliers)
        return boxes;
    const QCPRange both = foundRange ? boxes.expanded(outliers) : outliers;
    foundRange = true;
    return both;
}

/* inherits documentation from base class */
void QCPStatisticalBox::draw(QCPDrawContext& context) const
{
    if (!hasRows())
        return;
    QCPAxis* keyAxis = keyAxisRaw();
    QCPAxis* valueAxis = valueAxisRaw();
    if (!keyAxis || !valueAxis)
    {
        return;
    }

    // Selected boxes go last, as they always did, with the decorator's look baked in.
    QList<QCPDataRange> selectedSegments, unselectedSegments;
    getDataSegments(selectedSegments, unselectedSegments);
    for (const QCPDataRange& segment : unselectedSegments)
        recordSegment(context, segment, false);
    for (const QCPDataRange& segment : selectedSegments)
        recordSegment(context, segment, true);

    // Only a decorator subclass draws a decoration of its own: the base class's is empty, and
    // recording a painter callback for it would make every selection change a view change.
    if (mSelectionDecorator && !selection().isEmpty()
        && typeid(*mSelectionDecorator) != typeid(QCPSelectionDecorator))
    {
        context.painter(
            [this](QCPPainter& painter, const QCPTransform&)
            {
                if (mSelectionDecorator)
                    mSelectionDecorator->drawDecoration(&painter, selection());
            });
    }
}

/* inherits documentation from base class */
void QCPStatisticalBox::drawLegendIcon(QCPDrawContext& icon) const
{
    // The icon names positions in the icon rect, so it needs no data of its own: the box covers
    // the middle 67% of the rect, as it always did.
    icon.rect(QCP::AxisRatio { 0.165, 0.165 }, QCP::AxisRatio { 0.835, 0.835 }, mPen, mBrush);
}

static bool isDrawable(const QCPStatisticalBoxData& box)
{
    return qIsFinite(box.key) && qIsFinite(box.minimum) && qIsFinite(box.lowerQuartile)
        && qIsFinite(box.median) && qIsFinite(box.upperQuartile) && qIsFinite(box.maximum);
}

//! Half as wide at the median, as matplotlib draws it. Of few samples the notch is higher than the box.
static std::array<QCP::Position, 10> notchedBox(const QCPStatisticalBoxData& box, double half, double notch)
{
    const auto at = [&](double side, double value) { return QCP::Position(QCP::Data { box.key + side * half, value }); };
    return { at(-1, box.lowerQuartile), at(1, box.lowerQuartile), at(1, box.median - notch), at(0.5, box.median),
             at(1, box.median + notch), at(1, box.upperQuartile), at(-1, box.upperQuartile), at(-1, box.median + notch),
             at(-0.5, box.median), at(-1, box.median - notch) };
}

//! Boxes at one key share the outliers there: the first box that is drawn draws them.
static bool drawsItsOutliers(const QCPPlottable1D<QCPStatisticalBoxData>::Rows& rows, qsizetype index)
{
    const double key = rows.begin()[index].key;
    for (qsizetype i = index - 1; i >= 0 && rows.begin()[i].key == key; --i)
        if (isDrawable(rows.begin()[i]))
            return false;
    return true;
}

/*! \internal

  Records one segment of the data, with the pen and brush its boxes draw with: the
  selection decorator's for a selected segment.

  Only the boxes whose bars touch the key window are recorded: the window reaches one view width
  past each side, so a pan inside it only shifts them, and the recording is remade once it leaves.
*/
void QCPStatisticalBox::recordSegment(QCPDrawContext& context, const QCPDataRange& segment,
                                      bool selected) const
{
    // A box straddles its key by half its width, so the window grows by that much in keys.
    const QCPKeyWindow window = context.keyWindow();
    const double margin = qMax(mWidth, mWhiskerWidth) * 0.5;
    const Rows rows = currentRows();
    auto begin = rows.findBegin(window.keys.lower - margin);
    auto end = rows.findEnd(window.keys.upper + margin);
    rows.limitIteratorsToDataRange(begin, end, segment);
    if (begin == end)
        return;

    const QPen pen = selected && mSelectionDecorator ? mSelectionDecorator->pen() : mPen;
    const QBrush brush = selected && mSelectionDecorator ? mSelectionDecorator->brush() : mBrush;
    QCPScatterStyle outlierStyle = mOutlierStyle;
    if (selected && mSelectionDecorator)
        outlierStyle = mSelectionDecorator->getFinalScatterStyle(mOutlierStyle);
    // An outlier style with no pen of its own is drawn in the box's pen, as 2.x's applyTo(painter,
    // mPen) did: the replay has no box pen to fall back to.
    if (!outlierStyle.isPenDefined())
        outlierStyle.setPen(pen);

    std::vector<QCP::Position> medians;
    std::vector<QCP::Position> backbones, whiskerBars;
    std::vector<QPointF> outliers;
    for (auto it = begin; it != end; ++it)
    {
        const QCPStatisticalBoxData entry = *it;
        if (!isDrawable(entry))
            continue;
        const double half = mWidth * 0.5;
        // The quartile box, filled with the box's brush and stroked with its pen.
        const double notch = this->notch(entry.key);
        if (notch > 0)
            context.polygon(notchedBox(entry, half, notch), pen, brush);
        else
            context.rect(QCP::Data { entry.key - half, entry.upperQuartile },
                         QCP::Data { entry.key + half, entry.lowerQuartile }, pen, brush);
        const double medianHalf = notch > 0 ? half / 2 : half;
        // The median spans the box, so the box's own edges clip it: it needs no clip of its own.
        medians.push_back(QCP::Data { entry.key - medianHalf, entry.median });
        medians.push_back(QCP::Data { entry.key + medianHalf, entry.median });
        medians.push_back(QCP::Data { kNan, kNan });
        const double whiskerHalf = mWhiskerWidth * 0.5;
        backbones.push_back(QCP::Data { entry.key, entry.lowerQuartile });
        backbones.push_back(QCP::Data { entry.key, entry.minimum });
        backbones.push_back(QCP::Data { kNan, kNan });
        backbones.push_back(QCP::Data { entry.key, entry.upperQuartile });
        backbones.push_back(QCP::Data { entry.key, entry.maximum });
        backbones.push_back(QCP::Data { kNan, kNan });
        whiskerBars.push_back(QCP::Data { entry.key - whiskerHalf, entry.minimum });
        whiskerBars.push_back(QCP::Data { entry.key + whiskerHalf, entry.minimum });
        whiskerBars.push_back(QCP::Data { kNan, kNan });
        whiskerBars.push_back(QCP::Data { entry.key - whiskerHalf, entry.maximum });
        whiskerBars.push_back(QCP::Data { entry.key + whiskerHalf, entry.maximum });
        whiskerBars.push_back(QCP::Data { kNan, kNan });
        if (!drawsItsOutliers(rows, it.index()))
            continue;
        for (const double outlier : this->outliers(entry.key))
            if (qIsFinite(outlier))
                outliers.emplace_back(entry.key, outlier);
    }
    if (!medians.empty())
        context.polyline(std::span<const QCP::Position>(medians), mMedianPen);
    if (!backbones.empty())
        context.polyline(std::span<const QCP::Position>(backbones), mWhiskerPen);
    if (!whiskerBars.empty())
        context.polyline(std::span<const QCP::Position>(whiskerBars), mWhiskerBarPen);
    if (!outliers.empty())
        context.markers(std::make_shared<const std::vector<QPointF>>(std::move(outliers)),
                        outlierStyle);
}

/*!  \internal

  The rows whose boxes reach into the visible key range. The first and the last may lie just outside.
  Empty without a key axis.
*/
QCPDataRange QCPStatisticalBox::visibleRows(const Rows& rows) const
{
    return keyAxisRaw() ? rowsReaching(rows, keyAxisRaw()->range()) : QCPDataRange();
}

QCPDataRange QCPStatisticalBox::rowsReaching(const Rows& rows, const QCPRange& keys) const
{
    return { rows.findBegin(keys.lower - mWidth * 0.5).index(),
             rows.findEnd(keys.upper + mWidth * 0.5).index() };
}

/*!  \internal

  Returns the box in plot coordinates (keys in x, values in y of the returned rect) that covers the
  value range from the lower to the upper quartile, of \a box.

  \see getWhiskerBackboneLines, QCPStatisticalBox::draw
*/
QRectF QCPStatisticalBox::getQuartileBox(const QCPStatisticalBoxData& box) const
{
    QRectF result;
    result.setTopLeft(coordsToPixels(box.key - mWidth * 0.5, box.upperQuartile));
    result.setBottomRight(coordsToPixels(box.key + mWidth * 0.5, box.lowerQuartile));
    return result;
}

/*!  \internal

  Returns the whisker backbones (keys in x, values in y of the returned lines) that cover the value
  range from the minimum to the lower quartile, and from the upper quartile to the maximum of \a
  box.

  \see getQuartileBox, QCPStatisticalBox::draw
*/
QVector<QLineF>
QCPStatisticalBox::getWhiskerBackboneLines(const QCPStatisticalBoxData& box) const
{
    QVector<QLineF> result(2);
    result[0].setPoints(coordsToPixels(box.key, box.lowerQuartile),
                        coordsToPixels(box.key, box.minimum)); // min backbone
    result[1].setPoints(coordsToPixels(box.key, box.upperQuartile),
                        coordsToPixels(box.key, box.maximum)); // max backbone
    return result;
}
