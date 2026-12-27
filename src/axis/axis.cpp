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

#include "axis.h"
#include "axisticker-utils.h"
#include "axistickercategory.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "../Profiling.hpp"
#include "../core.h"
#include "../internals.h"
#include "../items/item.h"
#include "../items/item-axis-tag.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../painting/grid-rhi-layer.h"
#include "../misuse.h"
#include "../painting/painter.h"
#include "../plottables/plottable-graph.h"
#include "../plottables/plottable.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPGrid
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPGrid
  \brief Responsible for drawing the grid of a QCPAxis.

  This class is tightly bound to QCPAxis. Every axis owns a grid instance and uses it to draw the
  grid lines, sub grid lines and zero-line. You can interact with the grid of an axis via \ref
  QCPAxis::grid. Normally, you don't need to create an instance of QCPGrid yourself.

  The axis and grid drawing was split into two classes to allow them to be placed on different
  layers (both QCPAxis and QCPGrid inherit from QCPLayerable). Thus it is possible to have the grid
  in the background and the axes in the foreground, and any plottables/items in between. This
  described situation is the default setup, see the QCPLayer documentation.
*/

/*! \fn void QCPGrid::subGridVisibleChanged(bool subGridVisible)

  This signal is emitted when \ref subGridVisible changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPGrid::antialiasedSubGridChanged(bool antialiasedSubGrid)

  This signal is emitted when \ref antialiasedSubGrid changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPGrid::antialiasedZeroLineChanged(bool antialiasedZeroLine)

  This signal is emitted when \ref antialiasedZeroLine changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPGrid::penChanged(const QPen& pen)

  This signal is emitted when \ref pen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPGrid::subGridPenChanged(const QPen& subGridPen)

  This signal is emitted when \ref subGridPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPGrid::zeroLinePenChanged(const QPen& zeroLinePen)

  This signal is emitted when \ref zeroLinePen changes, after the plot delivers its deferred
  signals.
*/

/*!
  Creates a QCPGrid instance and sets default values.

  You shouldn't instantiate grids on their own, since every QCPAxis brings its own QCPGrid.
*/
QCPGrid::QCPGrid(QCPAxis* parentAxis)
        : QCPLayerable(parentAxis->parentPlot(), QString(), parentAxis)
        , mSubGridVisible {}
        , mAntialiasedSubGrid {}
        , mAntialiasedZeroLine {}
        , mPen(QColor(200, 200, 200), 0, Qt::DotLine)
        , mSubGridPen(QColor(220, 220, 220), 0, Qt::DotLine)
        , mZeroLinePen(QColor(200, 200, 200), 0, Qt::SolidLine)
        , mParentAxis(parentAxis)
{
    // warning: this is called in QCPAxis constructor, so parentAxis members should not be
    // accessed/called
    setParent(parentAxis);
    setSubGridVisible(false);
    setAntialiased(false);
    setAntialiasedSubGrid(false);
    setAntialiasedZeroLine(false);
    takeTheme();
}

void QCPGrid::followTheme(const QCPTheme& theme)
{
    using enum qcp::detail::ThemedColor;
    mThemedColors.follow(*this, Pen, theme.grid(), &QCPGrid::pen, &QCPGrid::setPen);
    mThemedColors.follow(*this, SubGridPen, theme.subGrid(), &QCPGrid::subGridPen,
                         &QCPGrid::setSubGridPen);
    mThemedColors.follow(*this, ZeroLinePen, theme.grid(), &QCPGrid::zeroLinePen,
                         &QCPGrid::setZeroLinePen);
}

/*!
  Sets whether grid lines at sub tick marks are drawn.

  \see setSubGridPen
*/
void QCPGrid::setSubGridVisible(bool visible)
{
    if (visible == mSubGridVisible)
        return;
    mSubGridVisible = visible;
    if (auto* plot = mParentAxis ? mParentAxis->parentPlot().get() : nullptr)
        if (auto* grl = qcp::detail::Internals::gridRhiLayer(*plot))
            grl->markGeometryDirty();
    update();
    qcpEmit(this, mParentPlot, &QCPGrid::subGridVisibleChanged, subGridVisible());
}

/*!
  Sets whether sub grid lines are drawn antialiased.
*/
void QCPGrid::setAntialiasedSubGrid(bool enabled)
{
    if (enabled == mAntialiasedSubGrid)
        return;
    mAntialiasedSubGrid = enabled;
    update();
    qcpEmit(this, mParentPlot, &QCPGrid::antialiasedSubGridChanged, antialiasedSubGrid());
}

/*!
  Sets whether zero lines are drawn antialiased.
*/
void QCPGrid::setAntialiasedZeroLine(bool enabled)
{
    if (enabled == mAntialiasedZeroLine)
        return;
    mAntialiasedZeroLine = enabled;
    update();
    qcpEmit(this, mParentPlot, &QCPGrid::antialiasedZeroLineChanged, antialiasedZeroLine());
}

/*!
  Sets the pen with which (major) grid lines are drawn.
*/
void QCPGrid::setPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::Pen);
    if (pen == mPen)
        return;
    mPen = pen;
    if (auto* plot = mParentAxis ? mParentAxis->parentPlot().get() : nullptr)
        if (auto* grl = qcp::detail::Internals::gridRhiLayer(*plot))
            grl->markGeometryDirty();
    update();
    qcpEmit(this, mParentPlot, &QCPGrid::penChanged, mPen);
}

/*!
  Sets the pen with which sub grid lines are drawn.
*/
void QCPGrid::setSubGridPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SubGridPen);
    if (pen == mSubGridPen)
        return;
    mSubGridPen = pen;
    if (auto* plot = mParentAxis ? mParentAxis->parentPlot().get() : nullptr)
        if (auto* grl = qcp::detail::Internals::gridRhiLayer(*plot))
            grl->markGeometryDirty();
    update();
    qcpEmit(this, mParentPlot, &QCPGrid::subGridPenChanged, subGridPen());
}

/*!
  Sets the pen with which zero lines are drawn.

  Zero lines are lines at value coordinate 0 which may be drawn with a different pen than other grid
  lines. To disable zero lines and just draw normal grid lines at zero, set \a pen to Qt::NoPen.
*/
void QCPGrid::setZeroLinePen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::ZeroLinePen);
    if (pen == mZeroLinePen)
        return;
    mZeroLinePen = pen;
    if (auto* plot = mParentAxis ? mParentAxis->parentPlot().get() : nullptr)
        if (auto* grl = qcp::detail::Internals::gridRhiLayer(*plot))
            grl->markGeometryDirty();
    update();
    qcpEmit(this, mParentPlot, &QCPGrid::zeroLinePenChanged, zeroLinePen());
}

/*! \internal

  A convenience function to easily set the QPainter::Antialiased hint on the provided \a painter
  before drawing the major grid lines.

  This is the antialiasing state the painter passed to the \ref draw method is in by default.

  This function takes into account the local setting of the antialiasing flag as well as the
  overrides set with \ref QCustomPlot::setAntialiasedElements and \ref
  QCustomPlot::setNotAntialiasedElements.

  \see setAntialiased
*/
void QCPGrid::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    applyAntialiasingHint(painter, mAntialiased, QCP::aeGrid);
}

/*! \internal

  Draws grid lines and sub grid lines at the positions of (sub) ticks of the parent axis, spanning
  over the complete axis rect. Also draws the zero line, if appropriate (\ref setZeroLinePen).
*/
void QCPGrid::draw(QCPPainter* painter)
{
    if (!mParentAxis)
    {
        qDebug() << Q_FUNC_INFO << "invalid parent axis";
        return;
    }

    // The grid layer maps a tick from its own axis range, which a linked axis does not follow:
    // a linked axis' grid is painted here.
    if (QCustomPlot* plot = mParentAxis->parentPlot())
    {
        if (!painter->isExporting()
            && qcp::detail::Internals::gridLayerDraws(*plot, mParentAxis))
            return;
    }

    if (mParentAxis->subTicks() && mSubGridVisible)
        drawSubGridLines(painter);
    drawGridLines(painter);
}

/*! \internal

  Whether the zero line is drawn: the axis shows both sides of zero and the line has a pen.
*/
bool QCPGrid::showsZeroLine() const
{
    return mParentAxis && mZeroLinePen.style() != Qt::NoPen && mParentAxis->mRange.lower < 0
        && mParentAxis->mRange.upper > 0;
}

//! \internal Whether the zero line takes the place of the grid line at \a tick: they meet on screen.
bool QCPGrid::isUnderZeroLine(double tick) const
{
    return showsZeroLine()
        && qAbs(mParentAxis->coordToPixel(tick) - mParentAxis->coordToPixel(0)) < qcp::kSamePixel;
}

/*! \internal

  Draws the main grid lines and possibly a zero line with the specified painter.

  This is a helper function called by \ref draw.
*/
void QCPGrid::drawGridLines(QCPPainter* painter) const
{
    if (!mParentAxis)
    {
        qDebug() << Q_FUNC_INFO << "invalid parent axis";
        return;
    }

    const QCPAxisRect* ar = mParentAxis->axisRect();
    const bool horizontal = (mParentAxis->orientation() == Qt::Horizontal);
    auto gridLine = [&](double t) {
        return horizontal
            ? QLineF(t, ar->bottom(), t, ar->top())
            : QLineF(ar->left(), t, ar->right(), t);
    };

    if (showsZeroLine())
    {
        applyAntialiasingHint(painter, mAntialiasedZeroLine, QCP::aeZeroLine);
        painter->setPen(mZeroLinePen);
        painter->drawLine(gridLine(mParentAxis->coordToPixel(0)));
    }

    applyDefaultAntialiasingHint(painter);
    painter->setPen(mPen);
    for (const double tick : std::as_const(mParentAxis->mTickVector))
        if (!isUnderZeroLine(tick))
            painter->drawLine(gridLine(mParentAxis->coordToPixel(tick)));
}

/*! \internal

  Draws the sub grid lines with the specified painter.

  This is a helper function called by \ref draw.
*/
void QCPGrid::drawSubGridLines(QCPPainter* painter) const
{
    if (!mParentAxis)
    {
        qDebug() << Q_FUNC_INFO << "invalid parent axis";
        return;
    }

    const QCPAxisRect* ar = mParentAxis->axisRect();
    const bool horizontal = (mParentAxis->orientation() == Qt::Horizontal);

    applyAntialiasingHint(painter, mAntialiasedSubGrid, QCP::aeSubGrid);
    painter->setPen(mSubGridPen);
    for (double tickCoord : mParentAxis->mSubTickVector)
    {
        double t = mParentAxis->coordToPixel(tickCoord);
        painter->drawLine(horizontal
            ? QLineF(t, ar->bottom(), t, ar->top())
            : QLineF(ar->left(), t, ar->right(), t));
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPAxis
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPAxis
  \brief Manages a single axis inside a QCustomPlot.

  Usually doesn't need to be instantiated externally. Access %QCustomPlot's default four axes via
  QCustomPlot::xAxis (bottom), QCustomPlot::yAxis (left), QCustomPlot::xAxis2 (top) and
  QCustomPlot::yAxis2 (right).

  Axes are always part of an axis rect, see QCPAxisRect.
  \image html AxisNamesOverview.png
  <center>Naming convention of axis parts</center>
  \n

  \image html AxisRectSpacingOverview.png
  <center>Overview of the spacings and paddings that define the geometry of an axis. The dashed gray
  line on the left represents the QCustomPlot widget border.</center>

  Each axis holds an instance of QCPAxisTicker which is used to generate the tick coordinates and
  tick labels. You can access the currently installed \ref ticker or set a new one (possibly one of
  the specialized subclasses, or your own subclass) via \ref setTicker. For details, see the
  documentation of QCPAxisTicker.
*/

/* start of documentation of inline functions */

/*! \fn Qt::Orientation QCPAxis::orientation() const

  Returns the orientation of this axis. The axis orientation (horizontal or vertical) is deduced
  from the axis type (left, top, right or bottom).

  \see orientation(AxisType type), pixelOrientation
*/


/*! \fn static Qt::Orientation QCPAxis::orientation(AxisType type)

  Returns the orientation of the specified axis type

  \see orientation(), pixelOrientation
*/

/*! \fn int QCPAxis::pixelOrientation() const

  Returns which direction points towards higher coordinate values/keys, in pixel space.

  This method returns either 1 or -1. If it returns 1, then going in the positive direction along
  the orientation of the axis in pixels corresponds to going from lower to higher axis coordinates.
  On the other hand, if this method returns -1, going to smaller pixel values corresponds to going
  from lower to higher axis coordinates.

  For example, this is useful to easily shift axis coordinates by a certain amount given in pixels,
  without having to care about reversed or vertically aligned axes:

  \code
  double newKey =
  keyAxis->pixelToCoord(keyAxis->coordToPixel(oldKey)+10*keyAxis->pixelOrientation());
  \endcode

  \a newKey will then contain a key that is ten pixels towards higher keys, starting from \a oldKey.
*/

/*! \fn QSharedPointer<QCPAxisTicker> QCPAxis::ticker() const

  Returns a modifiable shared pointer to the currently installed axis ticker. The axis ticker is
  responsible for generating the tick positions and tick labels of this axis. You can access the
  \ref QCPAxisTicker with this method and modify basic properties such as the approximate tick count
  (\ref QCPAxisTicker::setTickCount).

  You can gain more control over the axis ticks by setting a different \ref QCPAxisTicker subclass,
  see the documentation there. A new axis ticker can be set with \ref setTicker.

  Since the ticker is stored in the axis as a shared pointer, multiple axes may share the same axis
  ticker simply by passing the same shared pointer to multiple axes.

  \see setTicker
*/

/* end of documentation of inline functions */
/* start of documentation of signals */

/*! \fn void QCPAxis::rangeChanged(const QCPRange &newRange)

  This signal is emitted when the range of this axis has changed. You can connect it to the \ref
  setRange slot of another axis to communicate the new range to the other axis, in order for it to
  be synchronized.

  You may also manipulate/correct the range with \ref setRange in a slot connected to this signal.
  This is useful if for example a maximum range span shall not be exceeded, or if the lower/upper
  range shouldn't go beyond certain values (see \ref QCPRange::bounded). For example, the following
  slot would limit the x axis to ranges between 0 and 10:
  \code
  customPlot->xAxis->setRange(newRange.bounded(0, 10))
  \endcode

  Such a slot sets a range, so it stops the axis following its data: call \ref
  QCPAxisBase::setAutoscale with true again when the correction is only meant to bound the fit.
*/

/*! \fn void QCPAxis::rangeChanged(const QCPRange &newRange, const QCPRange &oldRange)
  \overload

  Additionally to the new range, this signal also provides the previous range held by the axis as
  \a oldRange.
*/

/*! \fn void QCPAxis::scaleChanged(const QCPScale &scale);

  This signal is emitted when the scale changes, by calls to \ref setScale
*/

/*! \fn void QCPAxis::selectionChanged()

  This signal is emitted when the selection state of this axis has changed, either by user
  interaction or by a direct call to \ref setSelectedParts. The slot reads \ref selectedParts.
*/

/*! \fn void QCPAxis::labelChanged(const QString& label)

  This signal is emitted when \ref setLabel changes the label, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCPAxis::selectableChanged()

  This signal is emitted when the selectability changes, by calls to \ref setSelectableParts. The
  slot reads \ref selectableParts.
*/

/*! \fn void QCPAxis::ticksChanged(bool ticks)

  This signal is emitted when \ref ticks changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickLabelsChanged(bool tickLabels)

  This signal is emitted when \ref tickLabels changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickLabelPaddingChanged(QCP::PixelLength tickLabelPadding)

  This signal is emitted when \ref tickLabelPadding changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickLabelFontChanged(const QFont& tickLabelFont)

  This signal is emitted when \ref tickLabelFont changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickLabelColorChanged(const QColor& tickLabelColor)

  This signal is emitted when \ref tickLabelColor changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickLabelRotationChanged(QCP::Degrees tickLabelRotation)

  This signal is emitted when \ref tickLabelRotation changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickLabelSideChanged(QCPAxis::LabelSide tickLabelSide)

  This signal is emitted when \ref tickLabelSide changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::numberFormatChanged(const QCP::NumberFormat& numberFormat)

  This signal is emitted when \ref numberFormat changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::numberPrecisionChanged(int numberPrecision)

  This signal is emitted when \ref numberPrecision changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickLengthInChanged(QCP::PixelLength tickLengthIn)

  This signal is emitted when \ref tickLengthIn changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickLengthOutChanged(QCP::PixelLength tickLengthOut)

  This signal is emitted when \ref tickLengthOut changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::subTicksChanged(bool subTicks)

  This signal is emitted when \ref subTicks changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::subTickLengthInChanged(QCP::PixelLength subTickLengthIn)

  This signal is emitted when \ref subTickLengthIn changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::subTickLengthOutChanged(QCP::PixelLength subTickLengthOut)

  This signal is emitted when \ref subTickLengthOut changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::basePenChanged(const QPen& basePen)

  This signal is emitted when \ref basePen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::tickPenChanged(const QPen& tickPen)

  This signal is emitted when \ref tickPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::subTickPenChanged(const QPen& subTickPen)

  This signal is emitted when \ref subTickPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::labelFontChanged(const QFont& labelFont)

  This signal is emitted when \ref labelFont changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::labelColorChanged(const QColor& labelColor)

  This signal is emitted when \ref labelColor changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::labelPaddingChanged(QCP::PixelLength labelPadding)

  This signal is emitted when \ref labelPadding changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::paddingChanged(QCP::PixelLength padding)

  This signal is emitted when \ref padding changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::offsetChanged(QCP::PixelLength offset)

  This signal is emitted when \ref offset changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::selectedTickLabelFontChanged(const QFont& selectedTickLabelFont)

  This signal is emitted when \ref selectedTickLabelFont changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCPAxis::selectedLabelFontChanged(const QFont& selectedLabelFont)

  This signal is emitted when \ref selectedLabelFont changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::selectedTickLabelColorChanged(const QColor& selectedTickLabelColor)

  This signal is emitted when \ref selectedTickLabelColor changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCPAxis::selectedLabelColorChanged(const QColor& selectedLabelColor)

  This signal is emitted when \ref selectedLabelColor changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::selectedBasePenChanged(const QPen& selectedBasePen)

  This signal is emitted when \ref selectedBasePen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::selectedTickPenChanged(const QPen& selectedTickPen)

  This signal is emitted when \ref selectedTickPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::selectedSubTickPenChanged(const QPen& selectedSubTickPen)

  This signal is emitted when \ref selectedSubTickPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::lowerEndingChanged(const QCPLineEnding& lowerEnding)

  This signal is emitted when \ref lowerEnding changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxis::upperEndingChanged(const QCPLineEnding& upperEnding)

  This signal is emitted when \ref upperEnding changes, after the plot delivers its deferred
  signals.
*/

/* end of documentation of signals */

/*! \fn void QCPAxis::labelRendererChanged(const std::shared_ptr<QCPLabelRenderer>& labelRenderer)

  This signal is emitted when \ref labelRenderer changes, after the plot delivers its deferred
  signals.
*/

/*!
  Constructs an Axis instance of Type \a type for the axis rect \a parent.

  Usually it isn't necessary to instantiate axes directly, because you can let QCustomPlot create
  them for you with \ref QCPAxisRect::addAxis. If you want to use own QCPAxis-subclasses however,
  create them manually and then inject them also via \ref QCPAxisRect::addAxis.

  A \a parent whose destructor has started takes no new axis: the axis is built free-standing, is
  no child of anything, and the caller owns it.
*/
QCPAxis::QCPAxis(QCPAxisRect* parent, AxisType type)
        : QCPAxisBase(qcp::detail::liveOrNull(parent), orientation(type))
        ,
        // axis base:
        mAxisType(type)
        , mPadding(5)
        , mBasePen(QPen(Qt::black, 0, Qt::SolidLine, Qt::SquareCap))
        , mSelectedBasePen(QPen(Qt::blue, 2))
        ,
        // axis label:
        mLabel()
        , mLabelFont(mParentPlot ? mParentPlot->font() : QFont())
        , mSelectedLabelFont(QCP::boldFont(mLabelFont))
        , mLabelColor(Qt::black)
        , mSelectedLabelColor(Qt::blue)
        ,
        // tick labels:
        mTickLabels(true)
        , mTickLabelFont(mParentPlot ? mParentPlot->font() : QFont())
        , mSelectedTickLabelFont(QCP::boldFont(mTickLabelFont))
        , mTickLabelColor(Qt::black)
        , mSelectedTickLabelColor(Qt::blue)
        , mNumberPrecision(6)
        , mNumberFormatChar('g')
        , mNumberBeautifulPowers(true)
        ,
        // ticks and subticks:
        mTicks(true)
        , mSubTicks(true)
        , mTickPen(QPen(Qt::black, 0, Qt::SolidLine, Qt::SquareCap))
        , mSelectedTickPen(QPen(Qt::blue, 2))
        , mSubTickPen(QPen(Qt::black, 0, Qt::SolidLine, Qt::SquareCap))
        , mSelectedSubTickPen(QPen(Qt::blue, 2))
        ,
        // internal members:
        mGrid(new QCPGrid(this))
        , mAxisPainter(new QCPAxisPainterPrivate(parent->parentPlot()))
        , mCachedMarginValid(false)
        , mCachedMargin(0)
        , mDragging(false)
{
    // Built without a plot, the axis took no font: it reads the plot's when it gets one.
    mLabelFontFromPlot = mParentPlot == nullptr;
    mSelectedLabelFontFromPlot = mParentPlot == nullptr;
    mTickLabelFontFromPlot = mParentPlot == nullptr;
    mSelectedTickLabelFontFromPlot = mParentPlot == nullptr;
    mRange = QCPRange(0, 5);
    // A rect being destroyed deletes its children: an axis made on it stays free-standing.
    setParent(qcp::detail::liveOrNull(parent));
    mGrid->setVisible(false);
    setAntialiased(false);
    // The axis is on that layer already, but it goes back in front of the grid.
    if (mParentPlot && mParentPlot->mCurrentLayer)
        setLayer(mParentPlot->mCurrentLayer);

    if (type == atTop)
    {
        setTickLabelPadding(QCP::PixelLength { 3 });
        setLabelPadding(QCP::PixelLength { 6 });
    }
    else if (type == atRight)
    {
        setTickLabelPadding(QCP::PixelLength { 7 });
        setLabelPadding(QCP::PixelLength { 12 });
    }
    else if (type == atBottom)
    {
        setTickLabelPadding(QCP::PixelLength { 3 });
        setLabelPadding(QCP::PixelLength { 3 });
    }
    else if (type == atLeft)
    {
        setTickLabelPadding(QCP::PixelLength { 5 });
        setLabelPadding(QCP::PixelLength { 10 });
    }
    takeTheme();
}

void QCPAxis::followTheme(const QCPTheme& theme)
{
    qcp::detail::followAxisColors(*this, mThemedColors, theme.foreground(), theme.selection());
}

QCPAxis::~QCPAxis()
{
    beginTeardown(this);
    // The axis hands its offset to the next one as it leaves the rect, and a slot on that signal may
    // delete the plot, and this rect with it. Delivered at the end, the new offset waits until this
    // axis is gone, as it does when the rect's removeAxis does the deletion.
    const QCPEmissionScope scope;
    // The rect is the owner the axis leaves below, and a slot the detach runs may delete it: hold it
    // guarded from before the first slot, so the step below asks whether it is still there.
    const QPointer<QCPAxisRect> rect(axisRectRaw());
    // Before the parts the link's users would reach through: a detach refreshes and dirties them.
    detachLinks();
    forgetGonePlot();
    // Only the grid layer needs a live plot.
    if (mParentPlot)
        if (auto* grl = mParentPlot->gridRhiLayerIfExists())
            grl->unregisterAxis(this);
    // removeAxis() unlists before it deletes, so only an axis still on its rect leaves it here. A
    // rect whose plot went is still the owner unless a slot deleted it, and then it answers null.
    if (rect && rect->axesRaw().contains(this))
        QCP_CHECK(rect->unlistAxis(this), "the axis cannot leave the rect it belongs to");
    delete mAxisPainter;
    delete mGrid.get(); // here rather than in ~QObject, for a better defined deletion order
}

/*!
  Returns the \ref QCPGrid instance belonging to this axis. Access it to set details about the way
  the grid is displayed.

  It is never \c nullptr while the axis lives: if the grid was deleted, a new hidden one is made on
  the "grid" layer (the QMainWindow::statusBar() pattern). A grid asked of an axis whose destructor
  has started, or of one in a plot being destroyed, is not made: the handle is empty.
*/
QCPGridOps<QCPGrid> QCPAxis::grid() const
{
    if (!mGrid && !isBeingDestroyed() && !qcp::detail::goingAway(mParentPlot))
    {
        mGrid = new QCPGrid(const_cast<QCPAxis*>(this));
        mGrid->setVisible(false);
        if (mParentPlot)
            mGrid->setLayer(standardLayer(mParentPlot, QLatin1String("grid")));
    }
    return qcp::makeHandle<QCPGridOps<QCPGrid>>(mGrid);
}

qcp::HandleFor<QCPGrid> QCPAxis::gridIfExists() const
{
    return qcp::makeHandle<qcp::HandleFor<QCPGrid>>(mGrid);
}

/* No documentation as it is a property getter */
QCP::PixelLength QCPAxis::tickLabelPadding() const
{
    return QCP::PixelLength { double(mAxisPainter->tickLabelPadding) };
}

/* No documentation as it is a property getter */
QCP::Degrees QCPAxis::tickLabelRotation() const
{
    return QCP::Degrees { mAxisPainter->tickLabelRotation };
}

/* No documentation as it is a property getter */
QCPAxis::LabelSide QCPAxis::tickLabelSide() const
{
    return mAxisPainter->tickLabelSide;
}

/* No documentation as it is a property getter */
QCP::NumberFormat QCPAxis::numberFormat() const
{
    return QCP::NumberFormat { mNumberFormatChar.toLatin1(), mNumberBeautifulPowers,
                               mAxisPainter->numberMultiplyCross };
}

/* No documentation as it is a property getter */
QCP::PixelLength QCPAxis::tickLengthIn() const
{
    return QCP::PixelLength { double(mAxisPainter->tickLengthIn) };
}

/* No documentation as it is a property getter */
QCP::PixelLength QCPAxis::tickLengthOut() const
{
    return QCP::PixelLength { double(mAxisPainter->tickLengthOut) };
}

/* No documentation as it is a property getter */
QCP::PixelLength QCPAxis::subTickLengthIn() const
{
    return QCP::PixelLength { double(mAxisPainter->subTickLengthIn) };
}

/* No documentation as it is a property getter */
QCP::PixelLength QCPAxis::subTickLengthOut() const
{
    return QCP::PixelLength { double(mAxisPainter->subTickLengthOut) };
}

/* No documentation as it is a property getter */
QCP::PixelLength QCPAxis::labelPadding() const
{
    return QCP::PixelLength { double(mAxisPainter->labelPadding) };
}

/* No documentation as it is a property getter */
QCP::PixelLength QCPAxis::offset() const
{
    return QCP::PixelLength { double(mAxisPainter->offset) };
}

/*!
  Makes an arrow-shaped label on this axis at \a value, in the axis' own units. An empty \a text
  shows the value as the axis labels it: through its ticker (a date on a date axis), or in its
  number format. The plot owns the item, it is clipped to the axis rect and follows this axis; it
  hides while \a value is outside the range or cannot be placed on a logarithmic axis.

  \see QCPItemAxisTag
*/
QCPHandle<QCPItemAxisTag> QCPAxis::addTag(double value, const QString& text)
{
    using Handle = QCPHandle<QCPItemAxisTag>;
    if (!mParentPlot || qcp::detail::goingAway(this) || qcp::detail::goingAway(mParentPlot))
        return Handle { };
    QCPAxisRect* const rect = axisRectRaw();
    if (!rect || qcp::detail::goingAway(rect))
        return Handle { };
    auto item = std::make_unique<QCPItemAxisTag>();
    QCPItemAxisTag* const tag = item.get();
    tag->mValue = value;
    tag->mText = text;
    tag->bindToAxis(this, rect);
    if (!mParentPlot->adopt(tag, rect, nullptr))
        return Handle { };
    // It sits over the tick labels, outside the data rect: clip to the plot viewport instead.
    tag->setClipToAxisRect(false);
    item.release();
    return Handle(tag);
}

/* No documentation as it is a property getter */
QCPLineEnding QCPAxis::lowerEnding() const
{
    return mAxisPainter->lowerEnding;
}

/* No documentation as it is a property getter */
QCPLineEnding QCPAxis::upperEnding() const
{
    return mAxisPainter->upperEnding;
}

/*! \internal

  Maps \a pixel of this axis' rect onto the move target's rect, keeping the fraction of the axis
  the pixel is at. Two axes of the same orientation but of different lengths therefore move by the
  same fraction of the data.
*/
double QCPAxis::pixelOnMoveTarget(double pixel) const
{
    QCPAxis* target = doMoveTarget();
    const auto* rect = static_cast<const QCPAxisRect*>(mArea);
    const auto* targetRect = static_cast<const QCPAxisRect*>(target->mArea);
    if (target == this || !rect || !targetRect)
        return pixel;
    const bool vertical = orientation() == Qt::Vertical;
    const double length = vertical ? rect->height() : rect->width();
    const double fraction = length > 0.0
        ? (vertical ? rect->bottom() - pixel : pixel - rect->left()) / length
        : 0.0;
    return vertical ? targetRect->bottom() - fraction * targetRect->height()
                    : targetRect->left() + fraction * targetRect->width();
}

/*! \internal

  The pixel of \a value on a linked axis: the source's own position for inverse(value), taken as a
  fraction of the source's length and placed along this axis's length. A value the source draws
  200 pixels outside its rect therefore lands 200 * (ownLength / sourceLength) outside this one.

  An inverse function that unlinks or re-links this axis leaves the plain mapping of its range; one
  that deletes it or takes it out of its rect, NaN.
*/
double QCPAxis::linkedCoordToPixel(double value) const
{
    const auto* ownRect = static_cast<const QCPAxisRect*>(mArea);
    if (!mLink || !mLink->inverse || !ownRect)
        return qQNaN();
    const qcp::detail::LinkCall call(this, mLink);
    const double sourceValue = call.inverse(value);
    if (!call.runsThisLink())
        return call.axisAlive() && mArea ? plainCoordToPixel(value) : qQNaN();
    // Only cartesian axes link, so a link source always is one.
    const auto* source = static_cast<const QCPAxis*>(mLink->source.data());
    const auto* sourceRect = static_cast<const QCPAxisRect*>(source->mArea);
    if (!sourceRect)
        return qQNaN();
    const QRectF sourceArea = sourceRect->rect();
    const QRectF ownArea = ownRect->rect();
    const double sourcePixel = source->coordToPixel(sourceValue);
    if (mOrientation == Qt::Horizontal)
    {
        const double fraction = (sourcePixel - sourceArea.left()) / sourceArea.width();
        return ownArea.left() + fraction * ownArea.width();
    }
    const double fraction = (sourceArea.bottom() - sourcePixel) / sourceArea.height();
    return ownArea.bottom() - fraction * ownArea.height();
}

/*! \internal

  The inverse of linkedCoordToPixel: this axis's pixel as a fraction of its length, placed on the
  source, read back through the source's own mapping and forward(). A forward function that
  unlinks or re-links this axis leaves the plain mapping of its range; one that deletes it or takes
  it out of its rect, NaN.
*/
double QCPAxis::linkedPixelToCoord(double value) const
{
    const auto* ownRect = static_cast<const QCPAxisRect*>(mArea);
    if (!mLink || !mLink->forward || !ownRect)
        return qQNaN();
    // Only cartesian axes link, so a link source always is one.
    const auto* source = static_cast<const QCPAxis*>(mLink->source.data());
    const auto* sourceRect = static_cast<const QCPAxisRect*>(source->mArea);
    if (!sourceRect)
        return qQNaN();
    const QRectF sourceArea = sourceRect->rect();
    const QRectF ownArea = ownRect->rect();
    double sourcePixel;
    if (mOrientation == Qt::Horizontal)
    {
        const double fraction = (value - ownArea.left()) / ownArea.width();
        sourcePixel = sourceArea.left() + fraction * sourceArea.width();
    }
    else
    {
        const double fraction = (ownArea.bottom() - value) / ownArea.height();
        sourcePixel = sourceArea.bottom() - fraction * sourceArea.height();
    }
    const qcp::detail::LinkCall call(this, mLink);
    const double coord = call.forward(source->pixelToCoord(sourcePixel));
    if (!call.runsThisLink())
        return call.axisAlive() && mArea ? plainPixelToCoord(value) : qQNaN();
    return coord;
}

/*!
  Sets whether tick marks are displayed.

  Setting \a show to false hides the tick labels too, as in QCustomPlot. To keep the labels
  without the marks, use \ref setTickLengthIn and \ref setTickLengthOut with 0_px (and \ref
  setSubTickLengthIn with \ref setSubTickLengthOut) instead.
  To hide only the labels, see \ref setTickLabels.

  \see setSubTicks
*/
void QCPAxis::setTicks(bool show)
{
    if (mTicks != show)
    {
        mTicks = show;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::ticksChanged, ticks());
    }
}

/*!
  Sets whether tick labels are displayed. Tick labels are the numbers drawn next to tick marks.
*/
void QCPAxis::setTickLabels(bool show)
{
    if (mTickLabels != show)
    {
        mTickLabels = show;
        mCachedMarginValid = false;
        if (!mTickLabels)
            mTickVectorLabels.clear();
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::tickLabelsChanged, tickLabels());
    }
}

/*!
  Sets the distance between the axis base line (including any outward ticks) and the tick labels.
  \see setLabelPadding, setPadding
*/
void QCPAxis::setTickLabelPadding(QCP::PixelLength padding)
{
    const int pixels = int(std::lround(padding.px));
    if (mAxisPainter->tickLabelPadding != pixels)
    {
        mAxisPainter->tickLabelPadding = pixels;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::tickLabelPaddingChanged, tickLabelPadding());
    }
}

/*!
  Sets the font of the tick labels.

  \see setTickLabels, setTickLabelColor
*/
void QCPAxis::setTickLabelFont(const QFont& font)
{
    mTickLabelFontFromPlot = false; // an explicit font stays through a join
    if (font != mTickLabelFont)
    {
        mTickLabelFont = font;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::tickLabelFontChanged, tickLabelFont());
    }
}

/*!
  Sets the color of the tick labels.

  \see setTickLabels, setTickLabelFont
*/
void QCPAxis::setTickLabelColor(const QColor& color)
{
    mThemedColors.claim(qcp::detail::ThemedColor::TickLabel);
    if (color == mTickLabelColor)
        return;
    mTickLabelColor = color;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::tickLabelColorChanged, tickLabelColor());
}

/*!
  Sets the rotation of the tick labels. If \a degrees is zero, the labels are drawn normally. Else,
  the tick labels are drawn rotated by \a degrees clockwise. The specified angle is bound to values
  from -90 to 90 degrees.

  If \a degrees is exactly -90, 0 or 90, the tick labels are centered on the tick coordinate. For
  other angles, the label is drawn with an offset such that it seems to point toward or away from
  the tick mark.
*/
void QCPAxis::setTickLabelRotation(QCP::Degrees degrees)
{
    const double clamped = qBound(-90.0, degrees.degrees, 90.0);
    if (!qFuzzyIsNull(clamped - mAxisPainter->tickLabelRotation))
    {
        mAxisPainter->tickLabelRotation = clamped;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::tickLabelRotationChanged, tickLabelRotation());
    }
}

/*!
  Sets whether the tick labels (numbers) shall appear inside or outside the axis rect.

  The usual and default setting is \ref lsOutside. Very compact plots sometimes require tick labels
  to be inside the axis rect, to save space. If \a side is set to \ref lsInside, the tick labels
  appear on the inside are additionally clipped to the axis rect.
*/
void QCPAxis::setTickLabelSide(LabelSide side)
{
    if (side == mAxisPainter->tickLabelSide)
        return;
    mAxisPainter->tickLabelSide = side;
    mCachedMarginValid = false;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::tickLabelSideChanged, tickLabelSide());
}

/*!
  Sets the number format for the numbers in tick labels. In \a format, \c format.format is one of
  'e', 'E', 'f', 'g' or 'G', as for QString::number() and QLocale::toString(): 'e'/'E' scientific,
  'f' fixed, 'g'/'G' scientific or fixed, whichever is shorter. For 'e', 'E' and 'f',
  \ref setNumberPrecision is the number of digits after the decimal point; for 'g' and 'G' it is
  the maximum number of significant digits, with trailing zeroes omitted.

  If the format is 'e' or 'g' and \a format.beautiful is true, an exponential number such as
  "5.5e9" is formatted in a more natural way, i.e. "5.5 [multiplication sign] 10 [superscript] 9".
  With \a format.multiplyCross true the multiplication sign is a cross (as is usual in the USA),
  otherwise a centered dot. The inserted signs are the UTF-8 characters 215 (0xD7) for the cross
  and 183 (0xB7) for the dot.
*/
void QCPAxis::setNumberFormat(QCP::NumberFormat format)
{
    QCP_CHECK_OR_RETURN(QStringLiteral("eEfgG").contains(QLatin1Char(format.format)),
                        "number format must use e, E, f, g or G");
    const QLatin1Char formatChar(format.format);
    if (mNumberFormatChar == formatChar && mNumberBeautifulPowers == format.beautiful
        && mAxisPainter->numberMultiplyCross == format.multiplyCross)
        return;
    mCachedMarginValid = false;
    mNumberFormatChar = formatChar;
    mNumberBeautifulPowers = format.beautiful;
    mAxisPainter->numberMultiplyCross = format.multiplyCross;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::numberFormatChanged, numberFormat());
}

/*!
  Sets the precision of the tick label numbers. See QLocale::toString(double i, char f, int prec)
  for details. The effect of precisions are most notably for number Formats starting with 'e', see
  \ref setNumberFormat
*/
void QCPAxis::setNumberPrecision(int precision)
{
    if (mNumberPrecision != precision)
    {
        mNumberPrecision = precision;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::numberPrecisionChanged, numberPrecision());
    }
}

/*!
  Sets the length of the inward ticks in pixels. \a inside is the length the ticks will reach
  inside the plot.

  \see setTickLengthOut, setTickLength, setSubTickLength
*/
void QCPAxis::setTickLengthIn(QCP::PixelLength inside)
{
    const int pixels = int(std::lround(inside.px));
    if (mAxisPainter->tickLengthIn != pixels)
    {
        mAxisPainter->tickLengthIn = pixels;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::tickLengthInChanged, tickLengthIn());
    }
}

/*!
  Sets the length of the outward ticks in pixels. \a outside is the length the ticks will reach
  outside the plot. If \a outside is greater than zero, the tick labels and axis label will
  increase their distance to the axis accordingly, so they won't collide with the ticks.

  \see setTickLengthIn, setTickLength, setSubTickLength
*/
void QCPAxis::setTickLengthOut(QCP::PixelLength outside)
{
    const int pixels = int(std::lround(outside.px));
    if (mAxisPainter->tickLengthOut != pixels)
    {
        mAxisPainter->tickLengthOut = pixels;
        mCachedMarginValid = false; // only outside tick length can change margin
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::tickLengthOutChanged, tickLengthOut());
    }
}

/*!
  Sets whether sub tick marks are displayed.

  Sub ticks are only potentially visible if (major) ticks are also visible (see \ref setTicks)

  \see setTicks
*/
void QCPAxis::setSubTicks(bool show)
{
    if (mSubTicks != show)
    {
        mSubTicks = show;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::subTicksChanged, subTicks());
    }
}

/*!
  Sets the length of the inward subticks in pixels. \a inside is the length the subticks will reach
  inside the plot.

  \see setSubTickLengthOut, setSubTickLength, setTickLength
*/
void QCPAxis::setSubTickLengthIn(QCP::PixelLength inside)
{
    const int pixels = int(std::lround(inside.px));
    if (mAxisPainter->subTickLengthIn != pixels)
    {
        mAxisPainter->subTickLengthIn = pixels;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::subTickLengthInChanged, subTickLengthIn());
    }
}

/*!
  Sets the length of the outward subticks in pixels. \a outside is the length the subticks will
  reach outside the plot. If \a outside is greater than zero, the tick labels will increase their
  distance to the axis accordingly, so they won't collide with the ticks.

  \see setSubTickLengthIn, setSubTickLength, setTickLength
*/
void QCPAxis::setSubTickLengthOut(QCP::PixelLength outside)
{
    const int pixels = int(std::lround(outside.px));
    if (mAxisPainter->subTickLengthOut != pixels)
    {
        mAxisPainter->subTickLengthOut = pixels;
        mCachedMarginValid = false; // only outside tick length can change margin
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::subTickLengthOutChanged, subTickLengthOut());
    }
}

/*!
  Sets the pen, the axis base line is drawn with.

  \see setTickPen, setSubTickPen
*/
void QCPAxis::setBasePen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::BasePen);
    if (pen == mBasePen)
        return;
    mBasePen = pen;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::basePenChanged, basePen());
}

/*!
  Sets the pen, tick marks will be drawn with.

  \see setTickLengthIn, setTickLengthOut, setBasePen
*/
void QCPAxis::setTickPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::TickPen);
    if (pen == mTickPen)
        return;
    mTickPen = pen;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::tickPenChanged, tickPen());
}

/*!
  Sets the pen, subtick marks will be drawn with.

  \see setSubTickCount, setSubTickLengthIn, setSubTickLengthOut, setBasePen
*/
void QCPAxis::setSubTickPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SubTickPen);
    if (pen == mSubTickPen)
        return;
    mSubTickPen = pen;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::subTickPenChanged, subTickPen());
}

/*!
  Sets the font of the axis label.

  \see setLabelColor
*/
void QCPAxis::setLabelFont(const QFont& font)
{
    mLabelFontFromPlot = false; // an explicit font stays through a join
    if (mLabelFont != font)
    {
        mLabelFont = font;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::labelFontChanged, labelFont());
    }
}

/*!
  Sets the color of the axis label.

  \see setLabelFont
*/
void QCPAxis::setLabelColor(const QColor& color)
{
    mThemedColors.claim(qcp::detail::ThemedColor::Text);
    if (color == mLabelColor)
        return;
    mLabelColor = color;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::labelColorChanged, labelColor());
}

/*!
  Sets the colour \a color of the axis label, the tick labels and of the base, tick and sub-tick
  pens. Each pen keeps its width and style.

  \see setLabelColor, setTickLabelColor, setBasePen
*/
void QCPAxis::setColor(const QColor& color)
{
    using enum qcp::detail::ThemedColor;
    for (const auto written : { Text, TickLabel, BasePen, TickPen, SubTickPen })
        mThemedColors.claim(written);
    if (color == mLabelColor && color == mTickLabelColor && color == mBasePen.color()
        && color == mTickPen.color() && color == mSubTickPen.color())
        return;
    // Five properties move at once: their signals wait for the scope, so a slot that deletes the
    // axis runs after the last of them is queued.
    QCPEmissionScope scope;
    const auto moved = [&color](const QColor& old) { return old != color; };
    const bool label = moved(mLabelColor), tickLabel = moved(mTickLabelColor),
               base = moved(mBasePen.color()), tick = moved(mTickPen.color()),
               subTick = moved(mSubTickPen.color());
    mLabelColor = color;
    mTickLabelColor = color;
    for (QPen* pen : {&mBasePen, &mTickPen, &mSubTickPen})
        pen->setColor(color);
    markAppearanceDirty();
    if (label)
        qcpEmit(this, mParentPlot, &QCPAxis::labelColorChanged, mLabelColor);
    if (tickLabel)
        qcpEmit(this, mParentPlot, &QCPAxis::tickLabelColorChanged, mTickLabelColor);
    if (base)
        qcpEmit(this, mParentPlot, &QCPAxis::basePenChanged, mBasePen);
    if (tick)
        qcpEmit(this, mParentPlot, &QCPAxis::tickPenChanged, mTickPen);
    if (subTick)
        qcpEmit(this, mParentPlot, &QCPAxis::subTickPenChanged, mSubTickPen);
}

/*!
  Sets the text of the axis label that will be shown below/above or next to the axis, depending on
  its orientation. To disable axis labels, pass an empty string as \a str.
*/
void QCPAxis::setLabel(const QString& str)
{
    if (mLabel != str)
    {
        mLabel = str;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::labelChanged, mLabel);
    }
}

std::shared_ptr<QCPLabelRenderer> QCPAxis::labelRenderer() const
{
    return mLabelRenderer ? mLabelRenderer : QCPLabelRenderer::defaultRenderer();
}

void QCPAxis::setLabelRenderer(std::shared_ptr<QCPLabelRenderer> renderer)
{
    if (mLabelRenderer != renderer)
    {
        mLabelRenderer = std::move(renderer);
        mCachedMarginValid = false; // a different typesetter means a different size
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::labelRendererChanged, mLabelRenderer);
    }
}

/*!
  Sets the distance between the tick labels and the axis label.

  \see setTickLabelPadding, setPadding
*/
void QCPAxis::setLabelPadding(QCP::PixelLength padding)
{
    const int pixels = int(std::lround(padding.px));
    if (mAxisPainter->labelPadding != pixels)
    {
        mAxisPainter->labelPadding = pixels;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::labelPaddingChanged, labelPadding());
    }
}

/*!
  Sets the padding of the axis.

  When \ref QCPAxisRect::setAutoMargins is enabled, the padding is the additional outer most space,
  that is left blank.

  The axis padding has no meaning if \ref QCPAxisRect::setAutoMargins is disabled.

  \see setLabelPadding, setTickLabelPadding
*/
void QCPAxis::setPadding(QCP::PixelLength padding)
{
    const int pixels = int(std::lround(padding.px));
    if (mPadding != pixels)
    {
        mPadding = pixels;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::paddingChanged, QCP::PixelLength { double(mPadding) });
    }
}

/*!
  Sets the offset the axis has to its axis rect side.

  If an axis rect side has multiple axes and automatic margin calculation is enabled for that side,
  only the offset of the inner most axis has meaning (even if it is set to be invisible). The
  offset of the other, outer axes is controlled automatically, to place them at appropriate
  positions.
*/
void QCPAxis::setOffset(QCP::PixelLength offset)
{
    const int pixels = int(std::lround(offset.px));
    if (pixels == mAxisPainter->offset)
        return;
    const QCPEmissionScope scope;
    mAxisPainter->offset = pixels;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::offsetChanged, QCP::PixelLength { double(mAxisPainter->offset) });
}

/*!
  Sets the font that is used for tick labels when they are selected.

  \see setTickLabelFont, setSelectableParts, setSelectedParts, QCustomPlot::setInteractions
*/
void QCPAxis::setSelectedTickLabelFont(const QFont& font)
{
    mSelectedTickLabelFontFromPlot = false; // an explicit font stays through a join
    if (font != mSelectedTickLabelFont)
    {
        mSelectedTickLabelFont = font;
        // don't set mCachedMarginValid to false here because margin calculation is always done with
        // non-selected fonts
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::selectedTickLabelFontChanged, selectedTickLabelFont());
    }
}

/*!
  Sets the font that is used for the axis label when it is selected.

  \see setLabelFont, setSelectableParts, setSelectedParts, QCustomPlot::setInteractions
*/
void QCPAxis::setSelectedLabelFont(const QFont& font)
{
    mSelectedLabelFontFromPlot = false; // an explicit font stays through a join
    if (font == mSelectedLabelFont)
        return;
    mSelectedLabelFont = font;
    // don't set mCachedMarginValid to false here because margin calculation is always done with
    // non-selected fonts
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::selectedLabelFontChanged, selectedLabelFont());
}

/*!
  Sets the color that is used for tick labels when they are selected.

  \see setTickLabelColor, setSelectableParts, setSelectedParts, QCustomPlot::setInteractions
*/
void QCPAxis::setSelectedTickLabelColor(const QColor& color)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedTickLabel);
    if (color != mSelectedTickLabelColor)
    {
        mSelectedTickLabelColor = color;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::selectedTickLabelColorChanged,
                selectedTickLabelColor());
    }
}

/*!
  Sets the color that is used for the axis label when it is selected.

  \see setLabelColor, setSelectableParts, setSelectedParts, QCustomPlot::setInteractions
*/
void QCPAxis::setSelectedLabelColor(const QColor& color)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedText);
    if (color == mSelectedLabelColor)
        return;
    mSelectedLabelColor = color;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::selectedLabelColorChanged, selectedLabelColor());
}

/*!
  Sets the pen that is used to draw the axis base line when selected.

  \see setBasePen, setSelectableParts, setSelectedParts, QCustomPlot::setInteractions
*/
void QCPAxis::setSelectedBasePen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedBasePen);
    if (pen == mSelectedBasePen)
        return;
    mSelectedBasePen = pen;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::selectedBasePenChanged, selectedBasePen());
}

/*!
  Sets the pen that is used to draw the (major) ticks when selected.

  \see setTickPen, setSelectableParts, setSelectedParts, QCustomPlot::setInteractions
*/
void QCPAxis::setSelectedTickPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedTickPen);
    if (pen == mSelectedTickPen)
        return;
    mSelectedTickPen = pen;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::selectedTickPenChanged, selectedTickPen());
}

/*!
  Sets the pen that is used to draw the subticks when selected.

  \see setSubTickPen, setSelectableParts, setSelectedParts, QCustomPlot::setInteractions
*/
void QCPAxis::setSelectedSubTickPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedSubTickPen);
    if (pen == mSelectedSubTickPen)
        return;
    mSelectedSubTickPen = pen;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::selectedSubTickPenChanged, selectedSubTickPen());
}

/*!
  Sets the style for the lower axis ending. See the documentation of QCPLineEnding for available
  styles.

  For horizontal axes, this method refers to the left ending, for vertical axes the bottom ending.
  Note that this meaning does not change when the axis range is reversed with \ref
  setRangeReversed.

  \see setUpperEnding
*/
void QCPAxis::setLowerEnding(const QCPLineEnding& ending)
{
    const QCPLineEnding& current = mAxisPainter->lowerEnding;
    if (current.style() == ending.style() && current.width() == ending.width()
        && current.length() == ending.length() && current.inverted() == ending.inverted())
        return;
    mAxisPainter->lowerEnding = ending;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::lowerEndingChanged, lowerEnding());
}

/*!
  Sets the style for the upper axis ending. See the documentation of QCPLineEnding for available
  styles.

  For horizontal axes, this method refers to the right ending, for vertical axes the top ending.
  Note that this meaning does not change when the axis range is reversed with \ref
  setRangeReversed.

  \see setLowerEnding
*/
void QCPAxis::setUpperEnding(const QCPLineEnding& ending)
{
    const QCPLineEnding& current = mAxisPainter->upperEnding;
    if (current.style() == ending.style() && current.width() == ending.width()
        && current.length() == ending.length() && current.inverted() == ending.inverted())
        return;
    mAxisPainter->upperEnding = ending;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxis::upperEndingChanged, upperEnding());
}

QStringList QCPAxis::categories() const
{
    const auto categoryTicker = qSharedPointerDynamicCast<QCPAxisTickerCategory>(ticker());
    return categoryTicker ? categoryTicker->categories() : QStringList { };
}

void QCPAxis::setCategories(const QStringList& names)
{
    const auto slotsOf = [](qsizetype count) { return QCPRange(-0.5, double(count) - 0.5); };
    const qsizetype before = categories().size();
    const bool showedAll = before == 0 || range() == slotsOf(before);
    setTicker(QSharedPointer<QCPAxisTickerCategory>::create(names));
    if (!names.isEmpty() && showedAll)
        setRange(slotsOf(names.size()));
}

qsizetype QCPAxis::categoryIndex(const QString& name) const
{
    const auto categoryTicker = qSharedPointerDynamicCast<QCPAxisTickerCategory>(ticker());
    return categoryTicker ? categoryTicker->categoryIndex(name) : -1;
}

/*!
  Scales the range of this axis to have a certain scale \a ratio to \a otherAxis. The scaling will
  be done around the center of the current axis range.

  For example, if \a ratio is 1, this axis is the \a yAxis and \a otherAxis is \a xAxis, graphs
  plotted with those axes will appear in a 1:1 aspect ratio, independent of the aspect ratio the
  axis rect has.

  This is an operation that changes the range of this axis once, it doesn't fix the scale ratio
  indefinitely. Note that calling this function in the constructor of the QCustomPlot's parent
  won't have the desired effect, since the widget dimensions aren't defined yet, and a resizeEvent
  will follow.
*/
void QCPAxis::setScaleRatio(const QCPHandle<QCPAxis>& otherHandle, double ratio)
{
    const QCPAxis* const otherAxis
        = otherHandle.read("no other axis given", "the other axis handle is dead").live();
    if (!otherAxis)
        return;
    int otherPixelSize, ownPixelSize;

    if (otherAxis->orientation() == Qt::Horizontal)
        otherPixelSize = otherAxis->axisRect()->width();
    else
        otherPixelSize = otherAxis->axisRect()->height();

    if (orientation() == Qt::Horizontal)
        ownPixelSize = axisRect()->width();
    else
        ownPixelSize = axisRect()->height();

    double newRangeSize = ratio * otherAxis->range().size() * ownPixelSize / double(otherPixelSize);
    setRange(range().center(), newRangeSize, Qt::AlignCenter);
}

/*! \internal

  The data range of this axis' plottables in its dimension: their key or value ranges, the ranges a
  cartesian axis always fitted (see QCPAxisBase::rescale).
*/
bool QCPAxis::ownDataRange(bool onlyVisiblePlottables, QCP::SignDomain signDomain,
                           QCPRange& range, QVector<double>& sticky) const
{
    bool haveRange = false;
    for (QCPPlottable* plottable : plottablesRaw())
    {
        if (!plottable->realVisibility() && onlyVisiblePlottables)
            continue;
        const bool key = plottable->keyAxisBase().get() == this;
        const QCPDrawnSide side = key ? QCPDrawnSide::Key : QCPDrawnSide::Value;
        bool foundRange = false;
        const QCPRange found = key ? plottable->getKeyRange(foundRange, signDomain)
                                   : plottable->getValueRange(foundRange, signDomain);
        if (!foundRange)
            continue;
        if (haveRange)
            range.expand(found);
        else
            range = found;
        haveRange = true;
        sticky += plottable->stickyValues(side);
    }
    return haveRange;
}

/*!
  Transforms \a value, in pixel coordinates of the QCustomPlot widget, to axis coordinates.
*/
double QCPAxis::pixelToCoord(double value) const
{
    if (mLinked) [[unlikely]]
        return linkedPixelToCoord(value);
    return plainPixelToCoord(value);
}

/*! \internal

  pixelToCoord without a link: through this axis's own range and rect.
*/
double QCPAxis::plainPixelToCoord(double value) const
{
    const PixelSpan span = pixelSpan();
    return valueOfFraction((value - span.origin) / span.extent);
}

/*!
  Transforms \a value, in coordinates of the axis, to pixel coordinates of the QCustomPlot widget.
*/
double QCPAxis::coordToPixel(double value) const
{
    if (mLinked) [[unlikely]]
        return linkedCoordToPixel(value);
    return plainCoordToPixel(value);
}

/*! \internal

  coordToPixel without a link: through this axis's own range and rect.
*/
double QCPAxis::plainCoordToPixel(double value) const
{
    if (isOffLogScale(value))
        return offLogScalePixel();
    const PixelSpan span = pixelSpan();
    return span.origin + fractionOfValue(value) * span.extent;
}

/*!
  The pixel of the origin end of the axis, and the pixel step from there to the other end. The
  origin end is the range's lower end, or its upper end when the range is reversed. A horizontal
  axis runs right from its origin, a vertical one runs up from it.
*/
QCPAxis::PixelSpan QCPAxis::pixelSpan() const
{
    // Read straight from the base's area pointer: this runs per point, and the accessors cost more
    // than the arithmetic they feed.
    const QRect area = static_cast<const QCPAxisRect*>(mArea)->rect();
    const double origin = orientation() == Qt::Horizontal ? area.left() : area.bottom();
    const double extent = orientation() == Qt::Horizontal ? area.width() : -area.height();
    return {origin, extent};
}

//! How far \a value is from the origin end, as a fraction of the range.
double QCPAxis::fractionOfValue(double value) const
{
    if (mScaleKind == QCPScale::Kind::Linear)
        return (mRangeReversed ? mRange.upper - value : value - mRange.lower) / mRange.size();
    if (mScaleKind == QCPScale::Kind::Log)
        return (mRangeReversed ? qLn(mRange.upper / value) : qLn(value / mRange.lower))
            / qLn(mRange.upper / mRange.lower);
    const ScaledEnds& ends = scaledEnds();
    const double scaled = mScale.toScale(value);
    return (mRangeReversed ? ends.upper - scaled : scaled - ends.lower)
        / (ends.upper - ends.lower);
}

//! The value that lies \a fraction of the range from the origin end, the inverse of fractionOfValue.
double QCPAxis::valueOfFraction(double fraction) const
{
    const double sign = mRangeReversed ? -1.0 : 1.0;
    if (mScaleKind == QCPScale::Kind::Linear)
    {
        const double origin = mRangeReversed ? mRange.upper : mRange.lower;
        return origin + sign * (fraction * mRange.size());
    }
    if (mScaleKind == QCPScale::Kind::Log)
    {
        const double origin = mRangeReversed ? mRange.upper : mRange.lower;
        return qPow(mRange.upper / mRange.lower, sign * fraction) * origin;
    }
    const ScaledEnds& ends = scaledEnds();
    const double origin = mRangeReversed ? ends.upper : ends.lower;
    return mScale.fromScale(origin + sign * (fraction * (ends.upper - ends.lower)));
}

//! A log value on the far side of zero from its range has no place on the axis.
bool QCPAxis::isOffLogScale(double value) const
{
    return mScaleKind == QCPScale::Kind::Log
        && ((value >= 0.0 && mRange.upper < 0.0) || (value <= 0.0 && mRange.upper >= 0.0));
}

/*!
  The pixel of an off-scale log value: 200 px past the rect edge on the value's side. A negative
  range lies beyond its upper end, a positive range beyond its lower end, so zero is placed by the
  range, not by its own sign.
*/
double QCPAxis::offLogScalePixel() const
{
    const QRect area = static_cast<const QCPAxisRect*>(mArea)->rect();
    const bool horizontal = orientation() == Qt::Horizontal;
    const bool beyondUpper = mRange.upper < 0.0;
    const bool highPixels = beyondUpper != mRangeReversed; // right or top side of the rect
    const double edge = horizontal ? (highPixels ? area.right() : area.left())
                                   : (highPixels ? area.top() : area.bottom());
    const double outward = (horizontal ? 1.0 : -1.0) * (highPixels ? 1.0 : -1.0);
    return edge + 200.0 * outward;
}

/*!
  Returns the part of the axis that is hit by \a pos (in pixels). The return value of this function
  is independent of the user-selectable parts defined with \ref setSelectableParts. Further, this
  function does not change the current selection state of the axis.

  If the axis is not visible (\ref setVisible), this function always returns \ref spNone.

  \see setSelectedParts, setSelectableParts, QCustomPlot::setInteractions
*/
QCPAxis::SelectablePart QCPAxis::getPartAt(const QPointF& pos) const
{
    if (!mVisible)
        return spNone;

    if (mAxisPainter->axisSelectionBox().contains(pos.toPoint()))
        return spAxis;
    else if (mAxisPainter->tickLabelsSelectionBox().contains(pos.toPoint()))
        return spTickLabels;
    else if (mAxisPainter->labelSelectionBox().contains(pos.toPoint()))
        return spAxisLabel;
    else
        return spNone;
}

/*!
  Returns a list of all the graphs that have this axis as key or value axis.

  \see plottables, items
*/
QList<QCPGraphOps<QCPGraph>> QCPAxis::graphs() const
{
    QList<QCPGraphOps<QCPGraph>> result;
    if (!mParentPlot)
        return result;

    for (QCPGraph* graph : mParentPlot->mGraphs)
    {
        if (graph->system() && graph->system()->usesAxis(this))
            result.append(QCPGraphOps<QCPGraph>(graph));
    }
    return result;
}

/*!
  Returns a list of all the items that are associated with this axis. An item is considered
  associated with an axis if at least one of its positions measures itself in the axis' system, or
  uses the axis as its key or value axis through a projection.

  \see plottables, graphs
*/
QList<QCPItemOps<QCPItem>> QCPAxis::items() const
{
    QList<QCPItemOps<QCPItem>> result;
    if (!mParentPlot)
        return result;

    for (QCPItem* item : mParentPlot->mItems)
    {
        for (QCPItemPosition* position : item->positionsRaw())
        {
            // The system first, in any kind: a position on a user system measures itself in that
            // system's axis, and the projections stay for the 2.x pairs that have no frame.
            if ((position->systemRaw() && position->systemRaw()->usesAxis(this))
                || position->keyAxisRaw() == this || position->valueAxisRaw() == this)
            {
                result.append(QCPItemOps<QCPItem>(item));
                break;
            }
        }
    }
    return result;
}

/*!
  Transforms a margin side to the logically corresponding axis type. (QCP::msLeft to
  QCPAxis::atLeft, QCP::msRight to QCPAxis::atRight, etc.)
*/
QCPAxis::AxisType QCPAxis::marginSideToAxisType(QCP::MarginSide side)
{
    switch (side)
    {
        case QCP::msLeft:
            return atLeft;
        case QCP::msRight:
            return atRight;
        case QCP::msTop:
            return atTop;
        case QCP::msBottom:
            return atBottom;
        default:
            break;
    }
    qDebug() << Q_FUNC_INFO << "Invalid margin side passed:" << static_cast<int>(side);
    return atLeft;
}

/*!
  Returns the axis type that describes the opposite axis of an axis with the specified \a type.
*/
QCPAxis::AxisType QCPAxis::opposite(QCPAxis::AxisType type)
{
    switch (type)
    {
        case atLeft:
            return atRight;
        case atRight:
            return atLeft;
        case atBottom:
            return atTop;
        case atTop:
            return atBottom;
    }
    qDebug() << Q_FUNC_INFO << "invalid axis type";
    return atLeft;
}

/* inherits documentation from base class */
/* inherits documentation from base class */
/*! \internal

  This mouse event reimplementation provides the functionality to let the user drag individual axes
  exclusively, by startig the drag on top of the axis.

  For the axis to accept this event and perform the single axis drag, the parent \ref QCPAxisRect
  must be configured accordingly, i.e. it must allow range dragging in the orientation of this axis
  (\ref QCPAxisRect::setRangeDrag) and this axis must be a draggable axis (\ref
  QCPAxisRect::setRangeDragAxes)

  \seebaseclassmethod

  \note The dragging of possibly multiple axes at once by starting the drag anywhere in the axis
  rect is handled by the axis rect's mouse event, e.g. \ref QCPAxisRect::mousePressEvent.
*/
void QCPAxis::mousePressEvent(QMouseEvent* event, [[maybe_unused]] const QVariant& details)
{
    if (!mParentPlot->interactions().testFlag(QCP::iRangeDrag) || !mRangeDraggable
        || !axisRect()->rangeDrag().testFlag(orientation()))
    {
        event->ignore();
        return;
    }

    if (event->buttons() & Qt::LeftButton)
    {
        mDragging = true;
        // initialize antialiasing backup in case we start dragging:
        if (mParentPlot->noAntialiasingOnDrag())
        {
            mAADragBackup = mParentPlot->antialiasedElements();
            mNotAADragBackup = mParentPlot->notAntialiasedElements();
        }
        // Mouse range dragging interaction:
        if (mParentPlot->interactions().testFlag(QCP::iRangeDrag))
        {
            mDragTarget = doMoveTarget();
            mDragStartRange = mDragTarget ? mDragTarget->range() : mRange;
        }
    }
}

/*! \internal

  This mouse event reimplementation provides the functionality to let the user drag individual axes
  exclusively, by startig the drag on top of the axis.

  \seebaseclassmethod

  \note The dragging of possibly multiple axes at once by starting the drag anywhere in the axis
  rect is handled by the axis rect's mouse event, e.g. \ref QCPAxisRect::mousePressEvent.

  \see QCPAxis::mousePressEvent
*/
void QCPAxis::mouseMoveEvent(QMouseEvent* event, const QPointF& startPos)
{
    if (mDragging)
    {
        const double startPixel = orientation() == Qt::Horizontal ? startPos.x() : startPos.y();
        const double currentPixel
            = orientation() == Qt::Horizontal ? event->pos().x() : event->pos().y();
        const QPointer<QCPAxis> alive(this); // a rangeChanged slot may delete this axis
        // A linked axis moves its source, in the source's pixels: the link maps values, not
        // offsets.
        QCPAxis* target = mDragTarget ? mDragTarget.data() : this;
        const QPointer<QCPAxis> targetAlive(target);
        const double from = pixelOnMoveTarget(startPixel);
        const double to = pixelOnMoveTarget(currentPixel);
        if (target->mScaleKind == QCPScale::Kind::Linear)
        {
            const double diff = target->pixelToCoord(from) - target->pixelToCoord(to);
            qcp::detail::commitRange(*target,
                                     QCPRange(mDragStartRange.lower + diff,
                                              mDragStartRange.upper + diff),
                                     QCPAxisBase::RangeOrigin::Derived);
        }
        else if (target->mScaleKind == QCPScale::Kind::Log)
        {
            const double ratio = target->pixelToCoord(from) / target->pixelToCoord(to);
            qcp::detail::commitRange(*target,
                                     QCPRange(mDragStartRange.lower * ratio,
                                              mDragStartRange.upper * ratio),
                                     QCPAxisBase::RangeOrigin::Derived);
        }
        else // symlog: the pointer's travel is an offset in scale space
        {
            const QCPScale& scale = target->mScale;
            const double travelled = scale.toScale(target->pixelToCoord(from))
                - scale.toScale(target->pixelToCoord(to));
            qcp::detail::commitRange(*target, scale.shifted(mDragStartRange, travelled),
                                     QCPAxisBase::RangeOrigin::Derived);
        }
        if (!alive || !targetAlive || qcp::detail::goingAway(alive.data())
            || qcp::detail::goingAway(targetAlive.data()))
            return;

        if (mParentPlot->noAntialiasingOnDrag())
            mParentPlot->setNotAntialiasedElements(QCP::aeAll);
        mParentPlot->requestReplot();
    }
}

/*! \internal

  This mouse event reimplementation provides the functionality to let the user drag individual axes
  exclusively, by startig the drag on top of the axis.

  \seebaseclassmethod

  \note The dragging of possibly multiple axes at once by starting the drag anywhere in the axis
  rect is handled by the axis rect's mouse event, e.g. \ref QCPAxisRect::mousePressEvent.

  \see QCPAxis::mousePressEvent
*/
void QCPAxis::mouseReleaseEvent([[maybe_unused]] QMouseEvent* event,
                                [[maybe_unused]] const QPointF& startPos)
{
    mDragging = false;
    if (mParentPlot->noAntialiasingOnDrag())
    {
        mParentPlot->setAntialiasedElements(mAADragBackup);
        mParentPlot->setNotAntialiasedElements(mNotAADragBackup);
    }
}

/*! \internal

  This mouse event reimplementation provides the functionality to let the user zoom individual axes
  exclusively, by performing the wheel event on top of the axis.

  For the axis to accept this event and perform the single axis zoom, the parent \ref QCPAxisRect
  must be configured accordingly, i.e. it must allow range zooming in the orientation of this axis
  (\ref QCPAxisRect::setRangeZoom) and this axis must be a zoomable axis (\ref
  QCPAxisRect::setRangeZoomAxes)

  \seebaseclassmethod

  \note The zooming of possibly multiple axes at once by performing the wheel event anywhere in the
  axis rect is handled by the axis rect's mouse event, e.g. \ref QCPAxisRect::wheelEvent.
*/
void QCPAxis::wheelEvent(QWheelEvent* event)
{
    // Mouse range zooming interaction:
    if (!mParentPlot->interactions().testFlag(QCP::iRangeZoom) || !mRangeZoomable
        || !axisRect()->rangeZoom().testFlag(orientation()))
    {
        event->ignore();
        return;
    }


    const double delta = event->angleDelta().y();
    if (delta == 0) // no step asked for: a zoom that changes no range is no answer
        return;
    const QPointF pos = event->position();

    const double wheelSteps = delta / 120.0;
    const double factor = qPow(axisRect()->rangeZoomFactor(orientation()), wheelSteps);
    const QPointer<QCPAxis> alive(this); // a rangeChanged slot may delete this axis
    // A linked axis zooms its source, around the source value the cursor points at.
    QCPAxis* target = doMoveTarget();
    const QPointer<QCPAxis> targetAlive(target);
    qcp::detail::scaleRange(*target, factor,
                            target->pixelToCoord(
                                pixelOnMoveTarget(orientation() == Qt::Horizontal ? pos.x()
                                                                                   : pos.y())));
    // A zoom whose axis left the plot stops here: neither it nor the plot it named is left to replot.
    if (alive && targetAlive && !qcp::detail::goingAway(alive.data())
        && !qcp::detail::goingAway(targetAlive.data()))
        mParentPlot->requestReplot();
}

/*! \internal

  A convenience function to easily set the QPainter::Antialiased hint on the provided \a painter
  before drawing axis lines.

  This is the antialiasing state the painter passed to the \ref draw method is in by default.

  This function takes into account the local setting of the antialiasing flag as well as the
  overrides set with \ref QCustomPlot::setAntialiasedElements and \ref
  QCustomPlot::setNotAntialiasedElements.

  \seebaseclassmethod

  \see setAntialiased
*/
void QCPAxis::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    applyAntialiasingHint(painter, mAntialiased, QCP::aeAxes);
}

/*! \internal

  Draws the axis with the specified \a painter, using the internal QCPAxisPainterPrivate instance.

  \seebaseclassmethod
*/
void QCPAxis::draw(QCPPainter* painter)
{
    QVector<double>
        subTickPositions; // the final coordToPixel transformed vector passed to QCPAxisPainter
    QVector<double>
        tickPositions; // the final coordToPixel transformed vector passed to QCPAxisPainter
    QVector<QString> tickLabels; // the final vector passed to QCPAxisPainter
    tickPositions.reserve(mTickVector.size());
    tickLabels.reserve(mTickVector.size());
    subTickPositions.reserve(mSubTickVector.size());

    if (mTicks)
    {
        for (int i = 0; i < mTickVector.size(); ++i)
        {
            tickPositions.append(coordToPixel(mTickVector.at(i)));
            if (mTickLabels && i < mTickVectorLabels.size())
                tickLabels.append(mTickVectorLabels.at(i));
        }

        if (mSubTicks)
        {
            const int subTickCount = mSubTickVector.size();
            for (int i = 0; i < subTickCount; ++i)
                subTickPositions.append(coordToPixel(mSubTickVector.at(i)));
        }
    }

    // transfer all properties of this axis to QCPAxisPainterPrivate which it needs to draw the
    // axis. Note that some axis painter properties are already set by direct feed-through with
    // QCPAxis setters
    mAxisPainter->type = mAxisType;
    mAxisPainter->basePen = getBasePen();
    mAxisPainter->labelFont = getLabelFont();
    mAxisPainter->labelColor = getLabelColor();
    mAxisPainter->label = mLabel;
    // A layer drawn on its own has no layout before it: the margin is of the renderer before.
    if (const auto renderer = labelRenderer(); mAxisPainter->labelRenderer != renderer)
    {
        mCachedMarginValid = false;
        mAxisPainter->labelRenderer = renderer;
    }
    applyTickLabelFormat();
    mAxisPainter->tickPen = getTickPen();
    mAxisPainter->subTickPen = getSubTickPen();
    mAxisPainter->tickLabelFont = getTickLabelFont();
    mAxisPainter->tickLabelColor = getTickLabelColor();
    mAxisPainter->axisRect = axisRect()->rect();
    mAxisPainter->viewportRect = mParentPlot->viewport();
    mAxisPainter->reversedEndings = mRangeReversed;
    mAxisPainter->tickPositions = tickPositions;
    mAxisPainter->tickLabels = tickLabels;
    mAxisPainter->subTickPositions = subTickPositions;
    mAxisPainter->numberedTicks = mTicker && mTicker->numberedTicks();
    mAxisPainter->firstTickIndex
        = mAxisPainter->numberedTicks && !mTickVector.isEmpty() ? qRound64(mTickVector.first()) : 0;
    // A linked axis keeps its tick marks on the painter path: the grid layer would place them
    // from the axis' own range, which the link overrides.
    mAxisPainter->skipTickDrawing
        = mParentPlot && !painter->isExporting() && mParentPlot->gridLayerDraws(this);
    mAxisPainter->draw(painter);
}

/*! \internal

  The painter that measures and draws this axis reads the plot: a taken rect that joins another one
  brings its axes, and they must read the plot they are in now.
*/
void QCPAxis::parentPlotInitialized(QCustomPlot* parentPlot)
{
    if (mLabelFontFromPlot)
    {
        mLabelFont = parentPlot->font();
        mLabelFontFromPlot = false;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::labelFontChanged, labelFont());
    }
    if (mSelectedLabelFontFromPlot)
    {
        mSelectedLabelFont = QCP::boldFont(mLabelFont);
        mSelectedLabelFontFromPlot = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::selectedLabelFontChanged, selectedLabelFont());
    }
    if (mTickLabelFontFromPlot)
    {
        mTickLabelFont = parentPlot->font();
        mTickLabelFontFromPlot = false;
        mCachedMarginValid = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::tickLabelFontChanged, tickLabelFont());
    }
    if (mSelectedTickLabelFontFromPlot)
    {
        mSelectedTickLabelFont = QCP::boldFont(mTickLabelFont);
        mSelectedTickLabelFontFromPlot = false;
        markAppearanceDirty();
        qcpEmit(this, mParentPlot, &QCPAxis::selectedTickLabelFontChanged,
                selectedTickLabelFont());
    }
    QCPAxisBase::parentPlotInitialized(parentPlot);
    mAxisPainter->setParentPlot(parentPlot);
    if (mGrid && !mGrid->parentPlot())
        mGrid->initializeParentPlot(parentPlot);
}

/*! \internal

  Prepares the internal tick vector, sub tick vector and tick label vector. This is done by calling
  QCPAxisTicker::generate on the currently installed ticker.

  If a change in the label text/count is detected, the cached axis margin is invalidated to make
  sure the next margin calculation recalculates the label sizes and returns an up-to-date value.
*/
void QCPAxis::setupTickVectors()
{
    if (!mParentPlot)
        return;
    if ((!mTicks && !mTickLabels && !(mGrid && mGrid->visible())) || mRange.size() <= 0)
        return;

    QVector<QString> oldLabels = mTickVectorLabels;
    mTicker->generate(mRange, mParentPlot->locale(), mNumberFormatChar, mNumberPrecision,
                      mTickVector, mSubTicks ? &mSubTickVector : nullptr,
                      mTickLabels ? &mTickVectorLabels : nullptr);
    mCachedMarginValid
        &= mTickVectorLabels == oldLabels; // if labels have changed, margin might have changed, too
}

/*! \internal

  Returns the pen that is used to draw the axis base line. Depending on the selection state, this
  is either mSelectedBasePen or mBasePen.
*/
QPen QCPAxis::getBasePen() const
{
    return mSelectedParts.testFlag(spAxis) ? mSelectedBasePen : mBasePen;
}

/*! \internal

  Returns the pen that is used to draw the (major) ticks. Depending on the selection state, this
  is either mSelectedTickPen or mTickPen.
*/
QPen QCPAxis::getTickPen() const
{
    return mSelectedParts.testFlag(spAxis) ? mSelectedTickPen : mTickPen;
}

/*! \internal

  Returns the pen that is used to draw the subticks. Depending on the selection state, this
  is either mSelectedSubTickPen or mSubTickPen.
*/
QPen QCPAxis::getSubTickPen() const
{
    return mSelectedParts.testFlag(spAxis) ? mSelectedSubTickPen : mSubTickPen;
}

/*! \internal

  Returns the font that is used to draw the tick labels. Depending on the selection state, this
  is either mSelectedTickLabelFont or mTickLabelFont.
*/
QFont QCPAxis::getTickLabelFont() const
{
    return mSelectedParts.testFlag(spTickLabels) ? mSelectedTickLabelFont : mTickLabelFont;
}

/*! \internal

  Returns the font that is used to draw the axis label. Depending on the selection state, this
  is either mSelectedLabelFont or mLabelFont.
*/
QFont QCPAxis::getLabelFont() const
{
    return mSelectedParts.testFlag(spAxisLabel) ? mSelectedLabelFont : mLabelFont;
}

/*! \internal

  Returns the color that is used to draw the tick labels. Depending on the selection state, this
  is either mSelectedTickLabelColor or mTickLabelColor.
*/
QColor QCPAxis::getTickLabelColor() const
{
    return mSelectedParts.testFlag(spTickLabels) ? mSelectedTickLabelColor : mTickLabelColor;
}

/*! \internal

  Returns the color that is used to draw the axis label. Depending on the selection state, this
  is either mSelectedLabelColor or mLabelColor.
*/
QColor QCPAxis::getLabelColor() const
{
    return mSelectedParts.testFlag(spAxisLabel) ? mSelectedLabelColor : mLabelColor;
}

/*! \internal

  Returns the appropriate outward margin for this axis. It is needed if \ref
  QCPAxisRect::setAutoMargins is set to true on the parent axis rect. An axis with axis type \ref
  atLeft will return an appropriate left margin, \ref atBottom will return an appropriate bottom
  margin and so forth. For the calculation, this function goes through similar steps as \ref draw,
  so changing one function likely requires the modification of the other one as well.

  The margin consists of the outward tick length, tick label padding, tick label size, label
  padding, label size, and padding.

  The margin is cached internally, so repeated calls while leaving the axis range, fonts, etc.
  unchanged are very fast.
*/
int QCPAxis::calculateMargin()
{
    if (!mVisible) // if not visible, directly return 0, don't cache 0 because we can't react to
                   // setVisible in QCPAxis
        return 0;

    // An axis without a renderer of its own follows the default one, which can change.
    if (mCachedMarginValid && mAxisPainter->labelRenderer == labelRenderer())
        return mCachedMargin;

    // run through similar steps as QCPAxis::draw, and calculate margin needed to fit axis and its
    // labels
    int margin = 0;

    QVector<double>
        tickPositions; // the final coordToPixel transformed vector passed to QCPAxisPainter
    QVector<QString> tickLabels; // the final vector passed to QCPAxisPainter
    tickPositions.reserve(mTickVector.size());
    tickLabels.reserve(mTickVector.size());

    if (mTicks)
    {
        for (int i = 0; i < mTickVector.size(); ++i)
        {
            tickPositions.append(coordToPixel(mTickVector.at(i)));
            if (mTickLabels && i < mTickVectorLabels.size())
                tickLabels.append(mTickVectorLabels.at(i));
        }
    }
    // transfer all properties of this axis to QCPAxisPainterPrivate which it needs to calculate the
    // size. Note that some axis painter properties are already set by direct feed-through with
    // QCPAxis setters
    mAxisPainter->type = mAxisType;
    mAxisPainter->labelFont = getLabelFont();
    mAxisPainter->label = mLabel;
    mAxisPainter->labelRenderer = labelRenderer();
    mAxisPainter->tickLabelFont = mTickLabelFont;
    applyTickLabelFormat();
    mAxisPainter->axisRect = axisRect()->rect();
    mAxisPainter->viewportRect = mParentPlot->viewport();
    mAxisPainter->tickPositions = tickPositions;
    mAxisPainter->tickLabels = tickLabels;
    margin += mAxisPainter->size();
    margin += mPadding;

    mCachedMargin = margin;
    mCachedMarginValid = true;
    return margin;
}

/*! \internal

  Hands the axis painter what changes how a tick label reads. Both \ref calculateMargin and
  \ref draw call it, so the margin is measured for the text that gets drawn, even before the
  first draw.
*/
void QCPAxis::applyTickLabelFormat() const
{
    mAxisPainter->substituteExponent = mNumberBeautifulPowers;
    mAxisPainter->abbreviateDecimalPowers = !mScale.isLinear();
}

/*! \internal

  How far the tick labels reach away from the axis, as the margin counts them: 0 without outside labels.
*/
int QCPAxis::tickLabelExtent() const
{
    if (!mTicks || !mTickLabels || tickLabelSide() != lsOutside)
        return 0;
    mAxisPainter->type = mAxisType;
    mAxisPainter->tickLabelFont = mTickLabelFont;
    applyTickLabelFormat();
    const QSize largest = mAxisPainter->largestTickLabel(mTickVectorLabels);
    return orientation() == Qt::Vertical ? largest.width() : largest.height();
}

/* inherits documentation from base class */
////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPAxisPainterPrivate
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPAxisPainterPrivate

  \internal
  \brief (Private)

  This is a private class and not part of the public QCustomPlot interface.

  It is used by QCPAxis to do the low-level drawing of axis backbone, tick marks, tick labels and
  axis label. It also buffers the labels to reduce replot times. The parameters are configured by
  directly accessing the public member variables.
*/

/*!
  Constructs a QCPAxisPainterPrivate instance. Make sure to not create a new instance on every
  redraw, to utilize the caching mechanisms.
*/
QCPAxisPainterPrivate::QCPAxisPainterPrivate(QCustomPlot* parentPlot)
        : type(QCPAxis::atLeft)
        , basePen(QPen(Qt::black, 0, Qt::SolidLine, Qt::SquareCap))
        , lowerEnding(QCPLineEnding::esNone)
        , upperEnding(QCPLineEnding::esNone)
        , labelPadding(0)
        , tickLabelPadding(0)
        , tickLabelRotation(0)
        , tickLabelSide(QCPAxis::lsOutside)
        , substituteExponent(true)
        , numberMultiplyCross(false)
        , tickLengthIn(5)
        , tickLengthOut(0)
        , subTickLengthIn(2)
        , subTickLengthOut(0)
        , tickPen(QPen(Qt::black, 0, Qt::SolidLine, Qt::SquareCap))
        , subTickPen(QPen(Qt::black, 0, Qt::SolidLine, Qt::SquareCap))
        , offset(0)
        , abbreviateDecimalPowers(false)
        , reversedEndings(false)
        , mParentPlot(parentPlot)
        , mLabelCache(64) // cache at most 64 (tick) labels
{
}

QCPAxisPainterPrivate::~QCPAxisPainterPrivate() { }

/*! \internal

  Draws the axis with the specified \a painter.

  The selection boxes (mAxisSelectionBox, mTickLabelsSelectionBox, mLabelSelectionBox) are set
  here, too.
*/
void QCPAxisPainterPrivate::draw(QCPPainter* painter)
{
    invalidateLabelCacheIfStale();
    const QPoint origin = axisOrigin();
    int margin = 0;
    const QLineF baseLine = drawBaseline(painter, origin);
    if (!skipTickDrawing)
    {
        drawTicks(painter, origin, tickPositions, tickLengthIn, tickLengthOut, tickPen);
        drawTicks(painter, origin, subTickPositions, subTickLengthIn, subTickLengthOut,
                  subTickPen);
    }
    margin += qMax(0, qMax(tickLengthOut, subTickLengthOut));
    drawEndings(painter, baseLine);
    QSize tickLabelsSize(0, 0);
    margin = drawTickLabels(painter, margin, tickLabelsSize);
    const QSize labelSize = drawAxisLabel(painter, origin, margin);
    updateSelectionBoxes(origin, tickLabelsSize, labelSize);
}

/*! \internal

  Clears the label cache when the parameters it was built with have changed.
*/
void QCPAxisPainterPrivate::invalidateLabelCacheIfStale()
{
    QByteArray newHash = generateLabelParameterHash();
    if (newHash != mLabelParameterHash)
    {
        mLabelCache.clear();
        mLabelParameterHash = newHash;
    }
}

/*! \internal

  Returns the point the axis baseline starts from, on the axis rect edge plus the offset.
*/
QPoint QCPAxisPainterPrivate::axisOrigin() const
{
    switch (type)
    {
        case QCPAxis::atLeft:
            return axisRect.bottomLeft() + QPoint(-offset, 0);
        case QCPAxis::atRight:
            return axisRect.bottomRight() + QPoint(+offset, 0);
        case QCPAxis::atTop:
            return axisRect.topLeft() + QPoint(0, -offset);
        case QCPAxis::atBottom:
            return axisRect.bottomLeft() + QPoint(0, +offset);
    }
    return {};
}

/*! \internal

  Returns the offset the paint system needs for pixel exact matches. It affects the baselines and
  ticks of the top and right axes.
*/
QPointF QCPAxisPainterPrivate::paintCorrection() const
{
    switch (type)
    {
        case QCPAxis::atTop:
            return QPointF(0, -1);
        case QCPAxis::atRight:
            return QPointF(1, 0);
        default:
            return QPointF(0, 0);
    }
}

/*! \internal

  Draws the baseline from \a origin and returns it. The returned line is reversed when the
  endings are reversed.
*/
QLineF QCPAxisPainterPrivate::drawBaseline(QCPPainter* painter, const QPoint& origin)
{
    const QPointF start = QPointF(origin) + paintCorrection();
    const QPointF end = QCPAxis::orientation(type) == Qt::Horizontal
        ? start + QPointF(axisRect.width(), 0)
        : start + QPointF(0, -axisRect.height());
    QLineF baseLine(start, end);
    // reversed for the endings only; the line itself is the same either way
    if (reversedEndings)
        baseLine = QLineF(baseLine.p2(), baseLine.p1());
    painter->setPen(basePen);
    painter->drawLine(baseLine);
    return baseLine;
}

/*! \internal

  Draws one tick per position, from \a lengthIn inside the axis to \a lengthOut outside of it.
  Ticks and subticks share this body.
*/
void QCPAxisPainterPrivate::drawTicks(QCPPainter* painter, const QPoint& origin,
                                      const QVector<double>& positions, int lengthIn,
                                      int lengthOut, const QPen& pen)
{
    if (positions.isEmpty())
        return;
    painter->setPen(pen);
    const QPointF correction = paintCorrection();
    // "inward" is right for the left axis and left for the right axis
    const int tickDir = (type == QCPAxis::atBottom || type == QCPAxis::atRight) ? -1 : 1;
    const bool horizontal = QCPAxis::orientation(type) == Qt::Horizontal;
    for (double pos : positions)
    {
        const QLineF tick = horizontal
            ? QLineF(pos + correction.x(), origin.y() - lengthOut * tickDir + correction.y(),
                     pos + correction.x(), origin.y() + lengthIn * tickDir + correction.y())
            : QLineF(origin.x() - lengthOut * tickDir + correction.x(), pos + correction.y(),
                     origin.x() + lengthIn * tickDir + correction.x(), pos + correction.y());
        painter->drawLine(tick);
    }
}

/*! \internal

  Draws the arrow-like endings at both ends of \a baseLine.
*/
void QCPAxisPainterPrivate::drawEndings(QCPPainter* painter, const QLineF& baseLine)
{
    bool antialiasingBackup = painter->antialiasing();
    // endings are always antialiased, even when the base and the ticks themselves are not
    painter->setAntialiasing(true);
    painter->setBrush(QBrush(basePen.color()));
    QCPVector2D baseLineVector(baseLine.dx(), baseLine.dy());
    if (lowerEnding.style() != QCPLineEnding::esNone)
        lowerEnding.draw(painter,
                         QCPVector2D(baseLine.p1())
                             - baseLineVector.normalized() * lowerEnding.realLength()
                                 * (lowerEnding.inverted() ? -1 : 1),
                         -baseLineVector);
    if (upperEnding.style() != QCPLineEnding::esNone)
        upperEnding.draw(painter,
                         QCPVector2D(baseLine.p2())
                             + baseLineVector.normalized() * upperEnding.realLength()
                                 * (upperEnding.inverted() ? -1 : 1),
                         baseLineVector);
    painter->setAntialiasing(antialiasingBackup);
}

namespace
{
//! The first of the visible ticks, numbered from \a firstTickIndex, whose number is a multiple of
//! \a stride: a pan then keeps the labels it shows.
int firstOfStride(qint64 firstTickIndex, int stride)
{
    const int past = int(firstTickIndex % stride);
    return past > 0 ? stride - past : -past;
}

bool overlapsAtStride(const std::vector<QCPTickLabelSpan>& spans, int first, int stride)
{
    QCPTickLabelSpan previous;
    for (std::size_t i = std::size_t(first); i < spans.size(); i += std::size_t(stride))
    {
        if (!spans[i])
            continue;
        if (previous && spans[i]->first < previous->second && spans[i]->second > previous->first)
            return true;
        previous = spans[i];
    }
    return false;
}

//! The smallest stride whose labels do not overlap; one label is left when none does.
int labelStride(const std::vector<QCPTickLabelSpan>& spans, qint64 firstTickIndex)
{
    int stride = 1;
    while (stride < int(spans.size())
           && overlapsAtStride(spans, firstOfStride(firstTickIndex, stride), stride))
        ++stride;
    return stride;
}
}

std::vector<QCPTickLabelSpan> QCPAxisPainterPrivate::tickLabelSpans(int count)
{
    const bool horizontal = QCPAxis::orientation(type) == Qt::Horizontal;
    std::vector<QCPTickLabelSpan> spans(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        if (tickLabels.at(i).isEmpty())
            continue;
        const TickLabelData data = getTickLabelData(tickLabelFont, tickLabels.at(i));
        const QPointF offset = getTickLabelDrawOffset(data);
        const double from = tickPositions.at(i)
            + (horizontal ? offset.x() + data.rotatedTotalBounds.left()
                          : offset.y() + data.rotatedTotalBounds.top());
        const double length
            = horizontal ? data.rotatedTotalBounds.width() : data.rotatedTotalBounds.height();
        spans[std::size_t(i)] = std::pair { from, from + length };
    }
    return spans;
}

/*! \internal

  Draws the tick labels, starting at \a margin, and returns the margin grown by them.
  \a tickLabelsSize receives the size of the largest label.
*/
int QCPAxisPainterPrivate::drawTickLabels(QCPPainter* painter, int margin, QSize& tickLabelsSize)
{
    QRect oldClipRect;
    if (tickLabelSide == QCPAxis::lsInside)
    {
        oldClipRect = painter->clipRegion().boundingRect();
        painter->setClipRect(axisRect);
    }
    if (!tickLabels.isEmpty())
    {
        if (tickLabelSide == QCPAxis::lsOutside)
            margin += tickLabelPadding;
        painter->setFont(tickLabelFont);
        painter->setPen(QPen(tickLabelColor));
        const int maxLabelIndex = qMin(tickPositions.size(), tickLabels.size());
        int distanceToAxis = margin;
        if (tickLabelSide == QCPAxis::lsInside)
            distanceToAxis = -(qMax(tickLengthIn, subTickLengthIn) + tickLabelPadding);
        mLastTickLabelSpan.reset();
        const int stride = numberedTicks ? labelStride(tickLabelSpans(maxLabelIndex), firstTickIndex) : 1;
        for (int i = firstOfStride(firstTickIndex, stride); i < maxLabelIndex; i += stride)
            placeTickLabel(painter, tickPositions.at(i), distanceToAxis, tickLabels.at(i), &tickLabelsSize);
        if (tickLabelSide == QCPAxis::lsOutside)
            margin += (QCPAxis::orientation(type) == Qt::Horizontal) ? tickLabelsSize.height()
                                                                     : tickLabelsSize.width();
    }
    if (tickLabelSide == QCPAxis::lsInside)
        painter->setClipRect(oldClipRect);
    return margin;
}

/*! \internal

  Draws the axis label outside the tick labels, starting at \a margin. Returns the size of the
  label, or an empty size when the axis has no label.
*/
QSize QCPAxisPainterPrivate::drawAxisLabel(QCPPainter* painter, const QPoint& origin, int margin)
{
    if (label.isEmpty())
        return QSize(0, 0);
    const int labelMargin = margin + labelPadding;
    painter->setFont(labelFont);
    painter->setPen(QPen(labelColor));
    const QSize size = axisLabelSize();
    const int height = size.height();
    if (type == QCPAxis::atLeft)
    {
        QTransform oldTransform = painter->transform();
        painter->translate((origin.x() - labelMargin - height), origin.y());
        painter->rotate(-90);
        drawLabelInRect(painter, QRect(0, 0, axisRect.height(), height));
        painter->setTransform(oldTransform);
    }
    else if (type == QCPAxis::atRight)
    {
        QTransform oldTransform = painter->transform();
        painter->translate((origin.x() + labelMargin + height), origin.y() - axisRect.height());
        painter->rotate(90);
        drawLabelInRect(painter, QRect(0, 0, axisRect.height(), height));
        painter->setTransform(oldTransform);
    }
    else if (type == QCPAxis::atTop)
        drawLabelInRect(painter, QRect(origin.x(), origin.y() - labelMargin - height,
                                       axisRect.width(), height));
    else if (type == QCPAxis::atBottom)
        drawLabelInRect(painter, QRect(origin.x(), origin.y() + labelMargin, axisRect.width(),
                                       height));
    return size;
}

/*! \internal

  Sets the selection boxes (mAxisSelectionBox, mTickLabelsSelectionBox, mLabelSelectionBox) from
  the geometry drawn by \ref draw.
*/
void QCPAxisPainterPrivate::updateSelectionBoxes(const QPoint& origin,
                                                 const QSize& tickLabelsSize,
                                                 const QSize& labelSize)
{
    int selectionTolerance = 0;
    if (mParentPlot)
        selectionTolerance = mParentPlot->selectionTolerance().px;
    else
        qDebug() << Q_FUNC_INFO << "mParentPlot is null";
    int selAxisOutSize = qMax(qMax(tickLengthOut, subTickLengthOut), selectionTolerance);
    int selAxisInSize = selectionTolerance;
    int selTickLabelSize;
    int selTickLabelOffset;
    if (tickLabelSide == QCPAxis::lsOutside)
    {
        selTickLabelSize = (QCPAxis::orientation(type) == Qt::Horizontal ? tickLabelsSize.height()
                                                                         : tickLabelsSize.width());
        selTickLabelOffset = qMax(tickLengthOut, subTickLengthOut) + tickLabelPadding;
    }
    else
    {
        selTickLabelSize = -(QCPAxis::orientation(type) == Qt::Horizontal ? tickLabelsSize.height()
                                                                          : tickLabelsSize.width());
        selTickLabelOffset = -(qMax(tickLengthIn, subTickLengthIn) + tickLabelPadding);
    }
    int selLabelSize = labelSize.height();
    int selLabelOffset = qMax(tickLengthOut, subTickLengthOut)
        + (!tickLabels.isEmpty() && tickLabelSide == QCPAxis::lsOutside
               ? tickLabelPadding + selTickLabelSize
               : 0)
        + labelPadding;
    if (type == QCPAxis::atLeft)
    {
        mAxisSelectionBox.setCoords(origin.x() - selAxisOutSize, axisRect.top(),
                                    origin.x() + selAxisInSize, axisRect.bottom());
        mTickLabelsSelectionBox.setCoords(origin.x() - selTickLabelOffset - selTickLabelSize,
                                          axisRect.top(), origin.x() - selTickLabelOffset,
                                          axisRect.bottom());
        mLabelSelectionBox.setCoords(origin.x() - selLabelOffset - selLabelSize, axisRect.top(),
                                     origin.x() - selLabelOffset, axisRect.bottom());
    }
    else if (type == QCPAxis::atRight)
    {
        mAxisSelectionBox.setCoords(origin.x() - selAxisInSize, axisRect.top(),
                                    origin.x() + selAxisOutSize, axisRect.bottom());
        mTickLabelsSelectionBox.setCoords(origin.x() + selTickLabelOffset + selTickLabelSize,
                                          axisRect.top(), origin.x() + selTickLabelOffset,
                                          axisRect.bottom());
        mLabelSelectionBox.setCoords(origin.x() + selLabelOffset + selLabelSize, axisRect.top(),
                                     origin.x() + selLabelOffset, axisRect.bottom());
    }
    else if (type == QCPAxis::atTop)
    {
        mAxisSelectionBox.setCoords(axisRect.left(), origin.y() - selAxisOutSize, axisRect.right(),
                                    origin.y() + selAxisInSize);
        mTickLabelsSelectionBox.setCoords(axisRect.left(),
                                          origin.y() - selTickLabelOffset - selTickLabelSize,
                                          axisRect.right(), origin.y() - selTickLabelOffset);
        mLabelSelectionBox.setCoords(axisRect.left(), origin.y() - selLabelOffset - selLabelSize,
                                     axisRect.right(), origin.y() - selLabelOffset);
    }
    else if (type == QCPAxis::atBottom)
    {
        mAxisSelectionBox.setCoords(axisRect.left(), origin.y() - selAxisInSize, axisRect.right(),
                                    origin.y() + selAxisOutSize);
        mTickLabelsSelectionBox.setCoords(axisRect.left(),
                                          origin.y() + selTickLabelOffset + selTickLabelSize,
                                          axisRect.right(), origin.y() + selTickLabelOffset);
        mLabelSelectionBox.setCoords(axisRect.left(), origin.y() + selLabelOffset + selLabelSize,
                                     axisRect.right(), origin.y() + selLabelOffset);
    }
    mAxisSelectionBox = mAxisSelectionBox.normalized();
    mTickLabelsSelectionBox = mTickLabelsSelectionBox.normalized();
    mLabelSelectionBox = mLabelSelectionBox.normalized();
}

/*! \internal

  Returns the size ("margin" in QCPAxisRect context, so measured perpendicular to the axis backbone
  direction) needed to fit the axis.
*/
int QCPAxisPainterPrivate::size()
{
    int result = 0;

    // get length of tick marks pointing outwards:
    if (!tickPositions.isEmpty())
        result += qMax(0, qMax(tickLengthOut, subTickLengthOut));

    // calculate size of tick labels:
    if (tickLabelSide == QCPAxis::lsOutside)
    {
        if (!tickLabels.isEmpty())
        {
            const QSize tickLabelsSize = largestTickLabel(tickLabels);
            result += QCPAxis::orientation(type) == Qt::Horizontal ? tickLabelsSize.height()
                                                                   : tickLabelsSize.width();
            result += tickLabelPadding;
        }
    }

    // calculate size of axis label (only height needed, because left/right labels are rotated by 90
    // degrees):
    if (!label.isEmpty())
    {
        result += axisLabelSize().height() + labelPadding;
    }

    return result;
}

/*! \internal

  The box that holds any of \a labels, as they are drawn.
*/
QSize QCPAxisPainterPrivate::largestTickLabel(const QVector<QString>& labels)
{
    invalidateLabelCacheIfStale();
    QSize largest(0, 0);
    for (const QString& label : labels)
        getMaxTickLabelSize(tickLabelFont, label, &largest);
    return largest;
}

/*! \internal

  The axis label's size, measured again only when its text, font, colour or renderer changed.
*/
QSize QCPAxisPainterPrivate::axisLabelSize()
{
    const AxisLabelKey key {labelRenderer, label, labelFont, labelColor};
    if (!(mAxisLabel.key == key))
        mAxisLabel = {key, QCPLabelRenderer::measureWith(labelRenderer.get(), labelFont, label)};
    return mAxisLabel.size;
}

/*! \internal

  Draws the axis label centred in \a rect from a cached picture, rendered again only when the
  label, the rect size or the device pixel ratio changed. Exports (\ref QCPPainter::pmNoCaching)
  draw the text itself so they stay vector.
*/
void QCPAxisPainterPrivate::drawLabelInRect(QCPPainter* painter, const QRect& rect)
{
    constexpr int flags = Qt::TextDontClip | Qt::AlignCenter;
    // A label longer than its axis ran into the neighbouring plots' labels: shorten it
    // when its renderer can (math is kept whole).
    const QString text
        = QCPLabelRenderer::elideWith(labelRenderer.get(), labelFont, label, rect.width());
    if (painter->modes().testFlag(QCPPainter::pmNoCaching))
    {
        QCPLabelRenderer::drawWith(labelRenderer.get(), painter, rect, labelFont, labelColor, text,
                                   flags);
        return;
    }
    // TextDontClip: a label longer than a short axis overflows rect, so the picture covers both.
    const QSize box = rect.size().expandedTo(axisLabelSize() + QSize(4, 4));
    const QPoint inset((box.width() - rect.width()) / 2, (box.height() - rect.height()) / 2);
    const double dpr = mParentPlot->bufferDevicePixelRatio();
    if (mAxisLabel.pixmap.isNull() || mAxisLabel.box != box || mAxisLabel.dpr != dpr
        || mAxisLabel.drawn != text)
    {
        QPixmap pixmap(box * dpr);
        pixmap.setDevicePixelRatio(dpr);
        pixmap.fill(Qt::transparent);
        QCPPainter cachePainter(&pixmap);
        QCPLabelRenderer::drawWith(labelRenderer.get(), &cachePainter, QRect(inset, rect.size()),
                                   labelFont, labelColor, text, flags);
        cachePainter.end();
        mAxisLabel.pixmap = std::move(pixmap);
        mAxisLabel.drawn = text;
        mAxisLabel.box = box;
        mAxisLabel.dpr = dpr;
    }
    painter->drawPixmap(rect.topLeft() - inset, mAxisLabel.pixmap);
}

/*! \internal

  Clears the internal label cache. Upon the next \ref draw, all labels will be created new. This
  method is called automatically in \ref draw, if any parameters have changed that invalidate the
  cached labels, such as font, color, etc.
*/
void QCPAxisPainterPrivate::clearCache()
{
    mLabelCache.clear();
    mAxisLabel = {};
}

/*! \internal

  Returns a hash that allows uniquely identifying whether the label parameters have changed such
  that the cached labels must be refreshed (\ref clearCache). It is used in \ref draw. If the
  return value of this method hasn't changed since the last redraw, the respective label parameters
  haven't changed and cached labels may be used.
*/
QByteArray QCPAxisPainterPrivate::generateLabelParameterHash() const
{
    QByteArray result;
    result.append(QByteArray::number(mParentPlot->bufferDevicePixelRatio()));
    result.append(QByteArray::number(tickLabelRotation));
    result.append(QByteArray::number(int(tickLabelSide)));
    result.append(QByteArray::number(int(substituteExponent)));
    result.append(QByteArray::number(int(numberMultiplyCross)));
    result.append(QByteArray::number(int(abbreviateDecimalPowers)));
    result.append(tickLabelColor.name().toLatin1()
                  + QByteArray::number(tickLabelColor.alpha(), 16));
    result.append(tickLabelFont.toString().toLatin1());
    return result;
}

/*! \internal

  Draws a single tick label with the provided \a painter, utilizing the internal label cache to
  significantly speed up drawing of labels that were drawn in previous calls. The tick label is
  always bound to an axis, the distance to the axis is controllable via \a distanceToAxis in
  pixels. The pixel position in the axis direction is passed in the \a position parameter. Hence
  for the bottom axis, \a position would indicate the horizontal pixel position (not coordinate),
  at which the label should be drawn.

  In order to later draw the axis label in a place that doesn't overlap with the tick labels, the
  largest tick label size is needed. This is acquired by passing a \a tickLabelsSize to the \ref
  drawTickLabel calls during the process of drawing all tick labels of one axis. In every call, \a
  tickLabelsSize is expanded, if the drawn label exceeds the value \a tickLabelsSize currently
  holds.

  The label is drawn with the font and pen that are currently set on the \a painter. To draw
  superscripted powers, the font is temporarily made smaller by a fixed factor (see \ref
  getTickLabelData).
*/
void QCPAxisPainterPrivate::placeTickLabel(QCPPainter* painter, double position, int distanceToAxis,
                                           const QString& text, QSize* tickLabelsSize)
{
    // warning: if you change anything here, also adapt getMaxTickLabelSize() accordingly!
    if (text.isEmpty())
        return;
    QSize finalSize;
    QPointF labelAnchor;
    switch (type)
    {
        case QCPAxis::atLeft:
            labelAnchor = QPointF(axisRect.left() - distanceToAxis - offset, position);
            break;
        case QCPAxis::atRight:
            labelAnchor = QPointF(axisRect.right() + distanceToAxis + offset, position);
            break;
        case QCPAxis::atTop:
            labelAnchor = QPointF(position, axisRect.top() - distanceToAxis - offset);
            break;
        case QCPAxis::atBottom:
            labelAnchor = QPointF(position, axisRect.bottom() + distanceToAxis + offset);
            break;
    }
    if (mParentPlot->plottingHints().testFlag(QCP::phCacheLabels)
        && !painter->modes().testFlag(QCPPainter::pmNoCaching)) // label caching enabled
    {
        CachedLabel* cachedLabel = mLabelCache.take(text); // attempt to get label from cache
        if (!cachedLabel) // no cached label existed, create it
        {
            cachedLabel = new CachedLabel;
            TickLabelData labelData = getTickLabelData(painter->font(), text);
            cachedLabel->offset
                = getTickLabelDrawOffset(labelData) + labelData.rotatedTotalBounds.topLeft();
            // The buffer's ratio, not the widget's: they differ while a DPR change is pending
            // (and NeoQCP once forced the buffer to 1 on macOS), and a pixmap sized for one but
            // tagged with the other draws at the wrong size.
            const double dpr = mParentPlot->bufferDevicePixelRatio();
            cachedLabel->pixmap = QPixmap(labelData.rotatedTotalBounds.size() * dpr);
            cachedLabel->pixmap.setDevicePixelRatio(dpr);
            cachedLabel->pixmap.fill(Qt::transparent);
            QCPPainter cachePainter(&cachedLabel->pixmap);
            cachePainter.setPen(painter->pen());
            drawTickLabel(&cachePainter, -labelData.rotatedTotalBounds.topLeft().x(),
                          -labelData.rotatedTotalBounds.topLeft().y(), labelData);
        }
        // if label would be partly clipped by widget border on sides, don't draw it (only for
        // outside tick labels):
        bool labelClippedByBorder = false;
        if (tickLabelSide == QCPAxis::lsOutside)
        {
            if (QCPAxis::orientation(type) == Qt::Horizontal)
                labelClippedByBorder = labelAnchor.x() + cachedLabel->offset.x()
                            + cachedLabel->pixmap.width() / mParentPlot->bufferDevicePixelRatio()
                        > viewportRect.right()
                    || labelAnchor.x() + cachedLabel->offset.x() < viewportRect.left();
            else
                labelClippedByBorder = labelAnchor.y() + cachedLabel->offset.y()
                            + cachedLabel->pixmap.height() / mParentPlot->bufferDevicePixelRatio()
                        > viewportRect.bottom()
                    || labelAnchor.y() + cachedLabel->offset.y() < viewportRect.top();
        }
        const QPointF topLeft = labelAnchor + cachedLabel->offset;
        const QSizeF size = cachedLabel->pixmap.size() / mParentPlot->bufferDevicePixelRatio();
        const bool horizontal = QCPAxis::orientation(type) == Qt::Horizontal;
        if (!labelClippedByBorder
            && !overlapsLastTickLabel(horizontal ? topLeft.x() : topLeft.y(),
                                      horizontal ? topLeft.x() + size.width()
                                                 : topLeft.y() + size.height()))
        {
            painter->drawPixmap(snappedToDevicePixels(labelAnchor + cachedLabel->offset),
                                cachedLabel->pixmap);
            finalSize = cachedLabel->pixmap.size() / mParentPlot->bufferDevicePixelRatio();
        }
        mLabelCache.insert(
            text,
            cachedLabel); // return label to cache or insert for the first time if newly created
    }
    else // label caching disabled, draw text directly on surface:
    {
        TickLabelData labelData = getTickLabelData(painter->font(), text);
        QPointF finalPosition = labelAnchor + getTickLabelDrawOffset(labelData);
        // if label would be partly clipped by widget border on sides, don't draw it (only for
        // outside tick labels):
        bool labelClippedByBorder = false;
        if (tickLabelSide == QCPAxis::lsOutside)
        {
            if (QCPAxis::orientation(type) == Qt::Horizontal)
                labelClippedByBorder = finalPosition.x()
                            + (labelData.rotatedTotalBounds.width()
                               + labelData.rotatedTotalBounds.left())
                        > viewportRect.right()
                    || finalPosition.x() + labelData.rotatedTotalBounds.left()
                        < viewportRect.left();
            else
                labelClippedByBorder = finalPosition.y()
                            + (labelData.rotatedTotalBounds.height()
                               + labelData.rotatedTotalBounds.top())
                        > viewportRect.bottom()
                    || finalPosition.y() + labelData.rotatedTotalBounds.top() < viewportRect.top();
        }
        const QRectF bounds = QRectF(labelData.rotatedTotalBounds).translated(finalPosition);
        const bool horizontal = QCPAxis::orientation(type) == Qt::Horizontal;
        if (!labelClippedByBorder
            && !overlapsLastTickLabel(horizontal ? bounds.left() : bounds.top(),
                                      horizontal ? bounds.right() : bounds.bottom()))
        {
            drawTickLabel(painter, finalPosition.x(), finalPosition.y(), labelData);
            finalSize = labelData.rotatedTotalBounds.size();
        }
    }

    // expand passed tickLabelsSize if current tick label is larger:
    if (finalSize.width() > tickLabelsSize->width())
        tickLabelsSize->setWidth(finalSize.width());
    if (finalSize.height() > tickLabelsSize->height())
        tickLabelsSize->setHeight(finalSize.height());
}

/*! \internal

  Whether a tick label spanning [\a from, \a to] along the axis would touch the one drawn before
  it in this draw. If not, it becomes the last drawn label. With more ticks than labels fit (a
  narrow plot), every other label is skipped instead of drawn into its neighbour.
*/
bool QCPAxisPainterPrivate::overlapsLastTickLabel(double from, double to)
{
    // Strictly overlapping: a label's box holds a full line height, so stacked lane names (a
    // timeline) touch without their text running together.
    if (mLastTickLabelSpan && from < mLastTickLabelSpan->second && to > mLastTickLabelSpan->first)
        return true;
    mLastTickLabelSpan = std::make_pair(from, to);
    return false;
}

/*! \internal

  Points this painter at \a parentPlot: the pixel ratio, the plotting hints and the locale it reads
  are that plot's, and the labels it measured and cached for the old one go.
*/
void QCPAxisPainterPrivate::setParentPlot(QCustomPlot* parentPlot)
{
    if (mParentPlot == parentPlot)
        return;
    mParentPlot = parentPlot;
    clearCache();
}

/*! \internal

  \a point moved to the nearest device pixel. drawText hints glyphs onto the pixel grid; a cached
  label pixmap drawn at a fractional position is resampled instead, and its text blurs.
*/
QPointF QCPAxisPainterPrivate::snappedToDevicePixels(const QPointF& point) const
{
    const double dpr = mParentPlot->bufferDevicePixelRatio();
    return {std::round(point.x() * dpr) / dpr, std::round(point.y() * dpr) / dpr};
}

/*! \internal

  This is a \ref placeTickLabel helper function.

  Draws the tick label specified in \a labelData with \a painter at the pixel positions \a x and \a
  y. This function is used by \ref placeTickLabel to create new tick labels for the cache, or to
  directly draw the labels on the QCustomPlot surface when label caching is disabled, i.e. when
  QCP::phCacheLabels plotting hint is not set.
*/
void QCPAxisPainterPrivate::drawTickLabel(QCPPainter* painter, double x, double y,
                                          const TickLabelData& labelData) const
{
    // backup painter settings that we're about to change:
    QTransform oldTransform = painter->transform();
    QFont oldFont = painter->font();

    // transform painter to position/rotation:
    painter->translate(x, y);
    if (!qFuzzyIsNull(tickLabelRotation))
        painter->rotate(tickLabelRotation);

    // draw text:
    if (!labelData.expPart.isEmpty()) // indicator that beautiful powers must be used
    {
        painter->setFont(labelData.baseFont);
        painter->drawText(0, 0, 0, 0, Qt::TextDontClip, labelData.basePart);
        if (!labelData.suffixPart.isEmpty())
            painter->drawText(labelData.baseBounds.width() + 1 + labelData.expBounds.width(), 0, 0,
                              0, Qt::TextDontClip, labelData.suffixPart);
        painter->setFont(labelData.expFont);
        painter->drawText(labelData.baseBounds.width() + 1, 0, labelData.expBounds.width(),
                          labelData.expBounds.height(), Qt::TextDontClip, labelData.expPart);
    }
    else
    {
        painter->setFont(labelData.baseFont);
        painter->drawText(0, 0, labelData.totalBounds.width(), labelData.totalBounds.height(),
                          Qt::TextDontClip | Qt::AlignHCenter, labelData.basePart);
    }

    // reset painter settings to what it was before:
    painter->setTransform(oldTransform);
    painter->setFont(oldFont);
}

/*! \internal

  This is a \ref placeTickLabel helper function.

  Transforms the passed \a text and \a font to a tickLabelData structure that can then be further
  processed by \ref getTickLabelDrawOffset and \ref drawTickLabel. It splits the text into base and
  exponent if necessary (member substituteExponent) and calculates appropriate bounding boxes.
*/
QCPAxisPainterPrivate::TickLabelData
QCPAxisPainterPrivate::getTickLabelData(const QFont& font, const QString& text)
{
    TickLabelData result;

    // calculate text bounding rects and do string preparation for beautiful decimal powers:
    const qcp::NumberLabelParts parts = qcp::splitNumberLabel(
        text, mParentPlot->locale().exponential(), substituteExponent, abbreviateDecimalPowers,
        numberMultiplyCross);
    result.baseFont = font;
    if (result.baseFont.pointSizeF() > 0) // might return -1 if specified with setPixelSize, in that
                                          // case we can't do correction in next line
        result.baseFont.setPointSizeF(
            result.baseFont.pointSizeF()
            + 0.05); // QFontMetrics.boundingRect has a bug for exact point sizes that make the
                     // results oscillate due to internal rounding
    result.basePart = parts.basePart;
    result.expPart = parts.expPart;
    result.suffixPart = parts.suffixPart;
    if (parts.beautified)
    {
        // prepare smaller font for exponent:
        result.expFont = font;
        if (result.expFont.pointSize() > 0)
            result.expFont.setPointSize(int(result.expFont.pointSize() * 0.75));
        else
            result.expFont.setPixelSize(int(result.expFont.pixelSize() * 0.75));
        // calculate bounding rects of base part(s), exponent part and total one:
        result.baseBounds = fontMetricsFor(result.baseFont)
                                .boundingRect(0, 0, 0, 0, Qt::TextDontClip, result.basePart);
        result.expBounds = fontMetricsFor(result.expFont)
                               .boundingRect(0, 0, 0, 0, Qt::TextDontClip, result.expPart);
        if (!result.suffixPart.isEmpty())
            result.suffixBounds
                = fontMetricsFor(result.baseFont)
                      .boundingRect(0, 0, 0, 0, Qt::TextDontClip, result.suffixPart);
        result.totalBounds = result.baseBounds.adjusted(
            0, 0, result.expBounds.width() + result.suffixBounds.width() + 2,
            0); // +2 consists of the 1 pixel spacing between base and exponent (see drawTickLabel)
                // and an extra pixel to include AA
    }
    else // useBeautifulPowers == false
    {
        result.totalBounds
            = fontMetricsFor(result.baseFont)
                  .boundingRect(0, 0, 0, 0, Qt::TextDontClip | Qt::AlignHCenter, result.basePart);
    }
    result.totalBounds.moveTopLeft(
        QPoint(0, 0)); // want bounding box aligned top left at origin, independent of how it was
                       // created, to make further processing simpler

    // calculate possibly different bounding rect after rotation:
    result.rotatedTotalBounds = result.totalBounds;
    if (!qFuzzyIsNull(tickLabelRotation))
    {
        QTransform transform;
        transform.rotate(tickLabelRotation);
        result.rotatedTotalBounds = transform.mapRect(result.rotatedTotalBounds);
    }

    return result;
}

/*! \internal

  This is a \ref placeTickLabel helper function.

  Calculates the offset at which the top left corner of the specified tick label shall be drawn.
  The offset is relative to a point right next to the tick the label belongs to.

  This function is thus responsible for e.g. centering tick labels under ticks and positioning them
  appropriately when they are rotated.
*/
QPointF QCPAxisPainterPrivate::getTickLabelDrawOffset(const TickLabelData& labelData) const
{
    /*
      calculate label offset from base point at tick (non-trivial, for best visual appearance):
      short explanation for bottom axis: The anchor, i.e. the point in the label that is placed
      horizontally under the corresponding tick is always on the label side that is closer to the
      axis (e.g. the left side of the text when we're rotating clockwise). On that side, the height
      is halved and the resulting point is defined the anchor. This way, a 90 degree rotated text
      will be centered under the tick (i.e. displaced horizontally by half its height). At the same
      time, a 45 degree rotated text will "point toward" its tick, as is typical for rotated tick
      labels.
    */
    bool doRotation = !qFuzzyIsNull(tickLabelRotation);
    bool flip = qFuzzyCompare(
        qAbs(tickLabelRotation),
        90.0); // perfect +/-90 degree flip. Indicates vertical label centering on vertical axes.
    double radians = tickLabelRotation / 180.0 * M_PI;
    double x = 0;
    double y = 0;
    if ((type == QCPAxis::atLeft && tickLabelSide == QCPAxis::lsOutside)
        || (type == QCPAxis::atRight
            && tickLabelSide == QCPAxis::lsInside)) // Anchor at right side of tick label
    {
        if (doRotation)
        {
            if (tickLabelRotation > 0)
            {
                x = -qCos(radians) * labelData.totalBounds.width();
                y = flip ? -labelData.totalBounds.width() / 2.0
                         : -qSin(radians) * labelData.totalBounds.width()
                        - qCos(radians) * labelData.totalBounds.height() / 2.0;
            }
            else
            {
                x = -qCos(-radians) * labelData.totalBounds.width()
                    - qSin(-radians) * labelData.totalBounds.height();
                y = flip ? +labelData.totalBounds.width() / 2.0
                         : +qSin(-radians) * labelData.totalBounds.width()
                        - qCos(-radians) * labelData.totalBounds.height() / 2.0;
            }
        }
        else
        {
            x = -labelData.totalBounds.width();
            y = -labelData.totalBounds.height() / 2.0;
        }
    }
    else if ((type == QCPAxis::atRight && tickLabelSide == QCPAxis::lsOutside)
             || (type == QCPAxis::atLeft
                 && tickLabelSide == QCPAxis::lsInside)) // Anchor at left side of tick label
    {
        if (doRotation)
        {
            if (tickLabelRotation > 0)
            {
                x = +qSin(radians) * labelData.totalBounds.height();
                y = flip ? -labelData.totalBounds.width() / 2.0
                         : -qCos(radians) * labelData.totalBounds.height() / 2.0;
            }
            else
            {
                x = 0;
                y = flip ? +labelData.totalBounds.width() / 2.0
                         : -qCos(-radians) * labelData.totalBounds.height() / 2.0;
            }
        }
        else
        {
            x = 0;
            y = -labelData.totalBounds.height() / 2.0;
        }
    }
    else if ((type == QCPAxis::atTop && tickLabelSide == QCPAxis::lsOutside)
             || (type == QCPAxis::atBottom
                 && tickLabelSide == QCPAxis::lsInside)) // Anchor at bottom side of tick label
    {
        if (doRotation)
        {
            if (tickLabelRotation > 0)
            {
                x = -qCos(radians) * labelData.totalBounds.width()
                    + qSin(radians) * labelData.totalBounds.height() / 2.0;
                y = -qSin(radians) * labelData.totalBounds.width()
                    - qCos(radians) * labelData.totalBounds.height();
            }
            else
            {
                x = -qSin(-radians) * labelData.totalBounds.height() / 2.0;
                y = -qCos(-radians) * labelData.totalBounds.height();
            }
        }
        else
        {
            x = -labelData.totalBounds.width() / 2.0;
            y = -labelData.totalBounds.height();
        }
    }
    else if ((type == QCPAxis::atBottom && tickLabelSide == QCPAxis::lsOutside)
             || (type == QCPAxis::atTop
                 && tickLabelSide == QCPAxis::lsInside)) // Anchor at top side of tick label
    {
        if (doRotation)
        {
            if (tickLabelRotation > 0)
            {
                x = +qSin(radians) * labelData.totalBounds.height() / 2.0;
                y = 0;
            }
            else
            {
                x = -qCos(-radians) * labelData.totalBounds.width()
                    - qSin(-radians) * labelData.totalBounds.height() / 2.0;
                y = +qSin(-radians) * labelData.totalBounds.width();
            }
        }
        else
        {
            x = -labelData.totalBounds.width() / 2.0;
            y = 0;
        }
    }

    return { x, y };
}

/*! \internal

  Simulates the steps done by \ref placeTickLabel by calculating bounding boxes of the text label
  to be drawn, depending on number format etc. Since only the largest tick label is wanted for the
  margin calculation, the passed \a tickLabelsSize is only expanded, if it's currently set to a
  smaller width/height.
*/
void QCPAxisPainterPrivate::getMaxTickLabelSize(const QFont& font, const QString& text,
                                                QSize* tickLabelsSize)
{
    // note: this function must return the same tick label sizes as the placeTickLabel function.
    QSize finalSize;
    if (mParentPlot->plottingHints().testFlag(QCP::phCacheLabels)
        && mLabelCache.contains(text)) // label caching enabled and have cached label
    {
        const CachedLabel* cachedLabel = mLabelCache.object(text);
        finalSize = cachedLabel->pixmap.size() / mParentPlot->bufferDevicePixelRatio();
    }
    else // label caching disabled or no label with this text cached:
    {
        TickLabelData labelData = getTickLabelData(font, text);
        finalSize = labelData.rotatedTotalBounds.size();
    }

    // expand passed tickLabelsSize if current tick label is larger:
    if (finalSize.width() > tickLabelsSize->width())
        tickLabelsSize->setWidth(finalSize.width());
    if (finalSize.height() > tickLabelsSize->height())
        tickLabelsSize->setHeight(finalSize.height());
}

const QFontMetrics& QCPAxisPainterPrivate::fontMetricsFor(const QFont& font)
{
    if (font != mCachedMetricsFont)
    {
        mCachedMetricsFont = font;
        mCachedFontMetrics = QCP::paintedMetrics(font);
    }
    return mCachedFontMetrics;
}

/*!
  Returns the axis rect this axis is drawn in.
*/
QCPAxisRectOps<QCPAxisRect> QCPAxis::area() const
{
    return axisRect();
}

/*!
  Returns the axis rect this axis is drawn in.
*/
QCPAxisRectOps<QCPAxisRect> QCPAxis::axisRect() const
{
    // A cartesian axis is always drawn in a rect: that is the area it was built with.
    return QCPAxisRectOps<QCPAxisRect>(static_cast<QCPAxisRect*>(mArea));
}

QCPAxisRect* QCPAxis::axisRectRaw() const
{
    return static_cast<QCPAxisRect*>(mArea);
}

/*! \internal

  A scale change stales the cached margin and every item tree: an item's extent depends on the
  scale, as a non-positive coordinate has no pixel on a log axis.
*/
bool QCPAxis::scaleWillChange([[maybe_unused]] const QCPScale& scale)
{
    mCachedMarginValid = false;
    if (mParentPlot)
        for (int layerIndex = 0; layerIndex < mParentPlot->layerCount(); ++layerIndex)
            mParentPlot->layer(layerIndex)->invalidateItemIndex();
    return true;
}

/*! \internal

  Dirties every layer a change of look moves. A different font, tick length or label padding changes
  the axis margin, and the margin sets the rect every axis, grid and plottable in it is laid out in;
  QCPAxisRect::markAffectedLayersDirty() walks those, the items on the axis are what
  markLayersUsingAxisDirty() adds. No-op until the axis is in a rect.
*/
void QCPAxis::markAppearanceDirty()
{
    QCPAxisRect* rect = axisRectRaw();
    if (!rect)
        return;
    // A margin change moves every axis, grid and plottable of the rect: invalidate their buffers
    // instead of dirtying them, so a pending pan translation cannot show the old frame.
    rect->markAffectedLayersDirty(true);
    rect->markItemsUsingAxisDirty(this);
}

/*! \internal

  A cartesian axis links to another cartesian axis of the same orientation only: the two must be
  drawn along the same direction for the pixel mapping to make sense.
*/
bool QCPAxis::checkLinkSource(const QCPAxisBase* source) const
{
    const auto* axis = qobject_cast<const QCPAxis*>(source);
    QCP_CHECK_OR_RETURN(axis, "the linked axes must both be cartesian", false);
    QCP_CHECK_OR_RETURN(axis->orientation() == orientation(),
                        "the linked axes must have the same orientation", false);
    return true;
}

/*! \internal

  Every range setter ends here. A range change invalidates every layer that depends on this axis
  (its own, the grid, the plottables and items attached to it), and QCustomPlot::replot only
  repaints dirty buffers - so the layers are dirtied here, at the source, rather than by each
  caller (drag, wheel, pinch, setRange from axis synchronizers).
  QCustomPlot::ensureAtLeastOneBufferDirty() only covers the case where nothing else is dirty; any
  unrelated dirty buffer would otherwise leave the graph layer stale while axes and grid move.
*/
void QCPAxis::rangeDidChange(const QCPRange& oldRange)
{
    if (QCPAxisRect* rect = axisRectRaw())
    {
        rect->markAffectedLayersDirty();
        rect->markItemsUsingAxisDirty(this);
    }
    QCPAxisBase::rangeDidChange(oldRange);
}

/*!
  Returns the source this axis follows, or null when it is not linked.
*/
QCPAxisOps<QCPAxis> QCPAxis::linkSource() const
{
    return QCPAxisOps<QCPAxis>(doLinkSource());
}

/*!
  Returns the axis a range move of this one acts on: the link's source when linked.
*/
QCPAxisOps<QCPAxis> QCPAxis::moveTarget() const
{
    return QCPAxisOps<QCPAxis>(doMoveTarget());
}

/*! \internal
 */
QCPAxis* QCPAxis::doLinkSource() const
{
    return qobject_cast<QCPAxis*>(QCPAxisBase::doLinkSource());
}

/*! \internal
 */
QCPAxis* QCPAxis::doMoveTarget() const
{
    return qobject_cast<QCPAxis*>(QCPAxisBase::doMoveTarget());
}
