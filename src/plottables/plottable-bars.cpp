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

#include "plottable-bars.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../misuse.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../painting/draw-context.h"
#include "../painting/painter.h"
#include "../selectiondecorator-bracket.h"

#include <typeinfo>

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPBarsGroup
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPBarsGroup
  \brief Groups multiple QCPBars together so they appear side by side

  \image html QCPBarsGroup.png

  When showing multiple QCPBars in one plot which have bars at identical keys, it may be desirable
  to have them appearing next to each other at each key. This is what adding the respective QCPBars
  plottables to a QCPBarsGroup achieves. (An alternative approach is to stack them on top of each
  other, see \ref QCPBars::moveAbove.)

  \section qcpbarsgroup-usage Usage

  To add a QCPBars plottable to the group, create a new group and then add the respective bars
  intances:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpbarsgroup-creation
  Alternatively to appending to the group like shown above, you can also set the group on the
  QCPBars plottable via \ref QCPBars::setBarsGroup.

  The spacing between the bars can be configured via \ref setSpacingType and \ref setSpacing. The
  bars in this group appear in the plot in the order they were appended. To insert a bars plottable
  at a certain index position, or to reposition a bars plottable which is already in the group, use
  \ref insert.

  To remove specific bars from the group, use either \ref remove or call \ref
  QCPBars::setBarsGroup "QCPBars::setBarsGroup(0)" on the respective bars plottable.

  To clear the entire group, call \ref clear, or simply delete the group.

  \section qcpbarsgroup-example Example

  The image above is generated with the following code:
  \snippet documentation/doc-image-generator/mainwindow.cpp qcpbarsgroup-example
*/

/*! \fn void QCPBarsGroup::spacingTypeChanged(QCPBarsGroup::SpacingType spacingType)

  This signal is emitted when \ref spacingType changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPBarsGroup::spacingChanged(double spacing)

  This signal is emitted when \ref spacing changes, after the plot delivers its deferred
  signals.
*/

/* start of documentation of inline functions */

/*!
  Returns all bars currently in this group.

  \see bars(int index)
*/
QList<QCPBarsOps<QCPBars>> QCPBarsGroup::bars() const
{
    QList<QCPBarsOps<QCPBars>> result;
    result.reserve(mBars.size());
    for (QCPBars* bar : mBars)
        result.append(QCPBarsOps<QCPBars>(bar));
    return result;
}

/*! \fn int QCPBarsGroup::size() const

  Returns the number of QCPBars plottables that are part of this group.

*/

/*! \fn bool QCPBarsGroup::isEmpty() const

  Returns whether this bars group is empty.

  \see size
*/

/*! \fn bool QCPBarsGroup::contains(QCPBars *bars)

  Returns whether the specified \a bars plottable is part of this group.

*/

/* end of documentation of inline functions */

/*!
  Constructs a new bars group for the specified QCustomPlot instance.
*/
QCPBarsGroup::QCPBarsGroup(QCustomPlot* parentPlot)
        : QObject(parentPlot), mParentPlot(parentPlot), mSpacingKind(SpacingKind::Absolute), mSpacing(4)
{
}

QCPBarsGroup::~QCPBarsGroup()
{
    beginTeardown(this);
    clear();
}

/*! \internal

  Takes the group out of its plot without freeing it: it is marked retired first (a slot the clear
  runs must find it gone), it is unparented before that clear runs a slot (a slot that deletes the
  plot must not free the group as its child, mid-clear), and its members leave it.
*/
std::unique_ptr<QCPBarsGroup> QCPBarsGroup::takeGroup()
{
    qcp::detail::markRetired(*this);
    // Held before the take drops it: the plot announces the removal, as it does for every part.
    const QPointer<QCustomPlot> plot(mParentPlot);
    setParent(nullptr);
    mParentPlot = nullptr;
    clear();
    if (plot && !qcp::detail::goingAway(plot.data()))
        qcpEmit(plot.data(), plot.data(), &QCustomPlot::barsGroupRemoved, this);
    return std::unique_ptr<QCPBarsGroup>(this);
}

/*!
  Sets how the spacing between adjacent bars is interpreted. See \ref SpacingType.

  The actual spacing can then be specified with \ref setSpacing.

  \see setSpacing
*/
QCP::Length QCPBarsGroup::spacing() const
{
    switch (mSpacingKind)
    {
        case SpacingKind::Absolute:
            return QCP::PixelLength { mSpacing };
        case SpacingKind::AxisRectRatio:
            return QCP::RatioLength { mSpacing };
        case SpacingKind::PlotCoords:
            break;
    }
    return mSpacing;
}

void QCPBarsGroup::setSpacing(const QCP::Length& spacing)
{
    const QCPEmissionScope scope;
    if (spacing == this->spacing())
        return;
    for (QCPBars* bar : bars())
        bar->update();
    if (const auto* pixels = std::get_if<QCP::PixelLength>(&spacing.value()))
    {
        mSpacingKind = SpacingKind::Absolute;
        mSpacing = pixels->px;
    }
    else if (const auto* ratio = std::get_if<QCP::RatioLength>(&spacing.value()))
    {
        mSpacingKind = SpacingKind::AxisRectRatio;
        mSpacing = ratio->ratio;
    }
    else
    {
        mSpacingKind = SpacingKind::PlotCoords;
        mSpacing = std::get<double>(spacing.value());
    }
    bumpRevision();
    qcpEmit(this, mParentPlot, &QCPBarsGroup::spacingChanged, this->spacing());
}

QCPBarsGroupOps<QCPBarsGroup> QCPBars::barsGroup() const
{
    return QCPBarsGroupOps<QCPBarsGroup>(mBarsGroup);
}

QCPBarsOps<QCPBars> QCPBars::barBelow() const
{
    return QCPBarsOps<QCPBars>(mBarBelow.data());
}

QCPBarsOps<QCPBars> QCPBars::barAbove() const
{
    return QCPBarsOps<QCPBars>(mBarAbove.data());
}

/*!
  Returns the QCPBars instance with the specified \a index in this group. If no such QCPBars
  exists, returns \c nullptr.

  \see bars(), size
*/
QCPBarsOps<QCPBars> QCPBarsGroup::bars(int index) const
{
    if (index >= 0 && index < mBars.size())
    {
        return QCPBarsOps<QCPBars>(mBars.at(index));
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << index;
        return {};
    }
}

/*!
  Removes all QCPBars plottables from this group.

  \see isEmpty
*/
void QCPBarsGroup::clear()
{
    // Every member's barsGroupChanged waits for the loop: a slot may delete a member or the group.
    const QCPEmissionScope scope;
    // Guarded: a slot may delete another member, or the plot, whose signals are then dropped.
    const QList<QPointer<QCPBars>> oldBars(mBars.cbegin(), mBars.cend());
    for (const QPointer<QCPBars>& bars : oldBars)
        if (bars)
            bars->setBarsGroup(nullptr); // removes itself from mBars via removeBars
}

/*!
  Adds the specified \a bars plottable to this group. Alternatively, you can also use \ref
  QCPBars::setBarsGroup on the \a bars instance.

  \see insert, remove
*/
void QCPBarsGroup::append(const QCPHandle<QCPBars>& bars)
{
    QCPBars* const target = bars.read("no bars given", "the bars handle is dead").live();
    if (!target)
        return;
    if (!mBars.contains(target))
        target->setBarsGroup(QCPHandle<QCPBarsGroup>(this));
    else
        qDebug() << Q_FUNC_INFO << "bars plottable is already in this bars group:"
                 << reinterpret_cast<quintptr>(target);
}

/*!
  Inserts the specified \a bars plottable into this group at the specified index position \a i.
  This gives you full control over the ordering of the bars.

  \a bars may already be part of this group. In that case, \a bars is just moved to the new index
  position.

  \see append, remove
*/
void QCPBarsGroup::insert(int i, const QCPHandle<QCPBars>& bars)
{
    QCPBars* const target = bars.read("no bars given", "the bars handle is dead").live();
    if (!target)
        return;

    // barsGroupChanged waits for the scope: its slot may delete the bars or this group.
    const QCPEmissionScope scope;
    // first append to bars list normally:
    if (!mBars.contains(target))
    {
        target->setBarsGroup(QCPHandle<QCPBarsGroup>(this));
        // It may refuse (another system): a bar that did not join has no index to move.
        if (target->barsGroupRaw() != this)
            return;
    }
    // then move to according position:
    mBars.move(mBars.indexOf(target), qBound(0, i, mBars.size() - 1));
    bumpRevision();
}

/*!
  Removes the specified \a bars plottable from this group.

  \see contains, clear
*/
void QCPBarsGroup::remove(const QCPHandle<QCPBars>& bars)
{
    QCPBars* const target = bars.read("no bars given", "the bars handle is dead").live();
    if (!target)
        return;
    if (mBars.contains(target))
        target->setBarsGroup(nullptr);
    else
        qDebug() << Q_FUNC_INFO << "bars plottable is not in this bars group:"
                 << reinterpret_cast<quintptr>(target);
}

/*! \internal

  Adds the specified \a bars to the internal mBars list of bars. This method does not change the
  barsGroup property on \a bars.

  \see unregisterBars
*/
void QCPBarsGroup::registerBars(QCPBars* bars)
{
    if (!mBars.contains(bars))
    {
        mBars.append(bars);
        bumpRevision();
    }
}

/*! \internal

  Removes the specified \a bars from the internal mBars list of bars. This method does not change
  the barsGroup property on \a bars.

  \see registerBars
*/
void QCPBarsGroup::unregisterBars(QCPBars* bars)
{
    mBars.removeOne(bars);
    bumpRevision();
}

/*! \internal

  Returns the pixel offset in the key dimension the specified \a bars plottable should have at the
  given key coordinate \a keyCoord. The offset is relative to the pixel position of the key
  coordinate \a keyCoord.
*/
double QCPBarsGroup::keyPixelOffset(const QCPBars* bars, double keyCoord)
{
    // find list of all base bars in case some mBars are stacked:
    QList<const QCPBars*> baseBars;
    for (const QCPBars* b : mBars)
    {
        while (b->barBelowRaw())
            b = b->barBelowRaw();
        if (!baseBars.contains(b))
            baseBars.append(b);
    }
    // find base bar this "bars" is stacked on:
    const QCPBars* thisBase = bars;
    while (thisBase->barBelowRaw())
        thisBase = thisBase->barBelowRaw();

    // determine key pixel offset of this base bars considering all other base bars in this
    // barsgroup:
    double result = 0;
    int index = baseBars.indexOf(thisBase);
    if (index >= 0)
    {
        if (baseBars.size() % 2 == 1
            && index == (baseBars.size() - 1) / 2) // is center bar (int division on purpose)
        {
            return result;
        }
        else
        {
            double lowerPixelWidth, upperPixelWidth;
            int startIndex;
            int dir = (index <= (baseBars.size() - 1) / 2)
                ? -1
                : 1; // if bar is to lower keys of center, dir is negative
            if (baseBars.size() % 2 == 0) // even number of bars
            {
                startIndex = baseBars.size() / 2 + (dir < 0 ? -1 : 0);
                result += getPixelSpacing(baseBars.at(startIndex), keyCoord)
                    * 0.5; // half of middle spacing
            }
            else // uneven number of bars
            {
                startIndex = (baseBars.size() - 1) / 2 + dir;
                baseBars.at((baseBars.size() - 1) / 2)
                    ->getPixelWidth(keyCoord, lowerPixelWidth, upperPixelWidth);
                result += qAbs(upperPixelWidth - lowerPixelWidth) * 0.5; // half of center bar
                result += getPixelSpacing(baseBars.at((baseBars.size() - 1) / 2),
                                          keyCoord); // center bar spacing
            }
            for (int i = startIndex; i != index;
                 i += dir) // add widths and spacings of bars in between center and our bars
            {
                baseBars.at(i)->getPixelWidth(keyCoord, lowerPixelWidth, upperPixelWidth);
                result += qAbs(upperPixelWidth - lowerPixelWidth);
                result += getPixelSpacing(baseBars.at(i), keyCoord);
            }
            // finally half of our bars width:
            baseBars.at(index)->getPixelWidth(keyCoord, lowerPixelWidth, upperPixelWidth);
            result += qAbs(upperPixelWidth - lowerPixelWidth) * 0.5;
            // correct sign of result depending on orientation and direction of key axis:
            result *= dir * thisBase->keyAxisRaw()->pixelOrientation();
        }
    }
    return result;
}

/*! \internal

  Returns the spacing in pixels which is between this \a bars and the following one, both at the
  key coordinate \a keyCoord.

  \note Typically the returned value doesn't depend on \a bars or \a keyCoord. \a bars is only
  needed to get access to the key axis transformation and axis rect for the modes \ref
  SpacingKind::AxisRectRatio and \ref SpacingKind::PlotCoords. The \a keyCoord is only relevant for spacings given in
  \ref SpacingKind::PlotCoords on a logarithmic axis.
*/
double QCPBarsGroup::getPixelSpacing(const QCPBars* bars, double keyCoord)
{
    switch (mSpacingKind)
    {
        case SpacingKind::Absolute:
        {
            return mSpacing;
        }
        case SpacingKind::AxisRectRatio:
        {
            const QCPAxisRect* rect = QCPPlottable::axisRectOf(bars->keyAxisRaw());
            if (bars->keyAxisRaw()->orientation() == Qt::Horizontal)
                return rect->width() * mSpacing;
            else
                return rect->height() * mSpacing;
        }
        case SpacingKind::PlotCoords:
        {
            double keyPixel = bars->keyAxisRaw()->coordToPixel(keyCoord);
            return qAbs(bars->keyAxisRaw()->coordToPixel(keyCoord + mSpacing) - keyPixel);
        }
    }
    return 0;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPBarsData
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPBarsData
  \brief Holds the data of one single data point (one bar) for QCPBars.

  The stored data is:
  \li \a key: coordinate on the key axis of this bar (this is the \a mainKey and the \a sortKey)
  \li \a value: height coordinate on the value axis of this bar (this is the \a mainValue)

  \see qcp::RowOfNumbers
*/

/* start documentation of inline functions */

/*! \fn double QCPBarsData::sortKey() const

  Returns the \a key member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn static QCPBarsData QCPBarsData::fromSortKey(double sortKey)

  Returns a data point with the specified \a sortKey. All other members are set to zero.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn static static bool QCPBarsData::sortKeyIsMainKey()

  Since the member \a key is both the data point key coordinate and the data ordering parameter,
  this method returns true.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn double QCPBarsData::mainKey() const

  Returns the \a key member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn double QCPBarsData::mainValue() const

  Returns the \a value member of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/*! \fn QCPRange QCPBarsData::valueRange() const

  Returns a QCPRange with both lower and upper boundary set to \a value of this data point.

  See \ref qcp::RowOfNumbers for what a plottable reads through it.
*/

/* end documentation of inline functions */

/*!
  Constructs a bar data point with key and value set to zero.
*/
QCPBarsData::QCPBarsData() : key(0), value(0) { }

/*!
  Constructs a bar data point with the specified \a key and \a value.
*/
QCPBarsData::QCPBarsData(double key, double value) : key(key), value(value) { }

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPBars
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPBars
  \brief A plottable representing a bar chart in a plot.

  \image html QCPBars.png

  To plot data, assign it with the \ref setData or \ref addData functions.

  \section qcpbars-appearance Changing the appearance

  The appearance of the bars is determined by the pen and the brush (\ref setPen, \ref setBrush).
  The width of the individual bars can be controlled with \ref setWidthType and \ref setWidth.

  Bar charts are stackable. This means, two QCPBars plottables can be placed on top of each other
  (see \ref QCPBars::moveAbove). So when two bars are at the same key position, they will appear
  stacked.

  If you would like to group multiple QCPBars plottables together so they appear side by side as
  shown below, use QCPBarsGroup.

  \image html QCPBarsGroup.png

  \section qcpbars-usage Usage

  Like all data representing objects in QCustomPlot, the QCPBars is a plottable
  (QCPPlottable). So the plottable-interface of QCustomPlot applies
  (QCustomPlot::plottable, QCustomPlot::removePlottable, etc.)

  Usually, you first create an instance:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpbars-creation-1
  which registers it with the QCustomPlot instance of the passed axes. Note that this QCustomPlot
  instance takes ownership of the plottable, so do not delete it manually but use
  QCustomPlot::removePlottable() instead. The newly created plottable can be modified, e.g.:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpbars-creation-2
*/

/*! \fn void QCPBars::widthChanged(double width)

  This signal is emitted when \ref width changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPBars::widthTypeChanged(QCPBars::WidthType widthType)

  This signal is emitted when \ref widthType changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPBars::barsGroupChanged(QCPBarsGroup* barsGroup)

  This signal is emitted when \ref barsGroup changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPBars::baseValueChanged(double baseValue)

  This signal is emitted when \ref baseValue changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPBars::stackingGapChanged(double stackingGap)

  This signal is emitted when \ref stackingGap changes, after the plot delivers its deferred
  signals.
*/

/* start of documentation of inline functions */

/*! \fn QCPBars *QCPBars::barBelow() const
  Returns the bars plottable that is directly below this bars plottable.
  If there is no such plottable, returns \c nullptr.

  \see barAbove, moveBelow, moveAbove
*/

/*! \fn QCPBars *QCPBars::barAbove() const
  Returns the bars plottable that is directly above this bars plottable.
  If there is no such plottable, returns \c nullptr.

  \see barBelow, moveBelow, moveAbove
*/

/* end of documentation of inline functions */

/*!
  Constructs a bar chart which uses \a keyAxis as its key axis ("x") and \a valueAxis as its value
  axis ("y"). \a keyAxis and \a valueAxis must reside in the same QCustomPlot instance and not have
  the same orientation. If either of these restrictions is violated, a corresponding message is
  printed to the debug output (qDebug), the construction is not aborted, though.

  The created QCPBars is automatically registered with the QCustomPlot instance inferred from \a
  keyAxis. This QCustomPlot instance takes ownership of the QCPBars, so do not delete it manually
  but use QCustomPlot::removePlottable() instead.
*/
QCPBars::QCPBars()
        : QCPPlottable1D<QCPBarsData>()
        , mWidth(0.75)
        , mWidthKind(WidthKind::PlotCoords)
        , mBarsGroup(nullptr)
        , mBaseValue(0)
        , mStackingGap(1)
{
    // modify inherited properties from abstract plottable:
    mPen.setColor(Qt::blue); // replaced by the cycle colour when the bars join a rect
    mPen.setStyle(Qt::SolidLine);
    mBrush.setColor(QColor(0, 0, 0, 30)); // the cycle colours the fill, the 30 stays
    mBrush.setStyle(Qt::SolidPattern);
    mSelectionDecorator->setBrush(QBrush(QColor(160, 160, 255)));
}

QCPBars::~QCPBars()
{
    beginTeardown(this);
    closeFeed(); // an event loop a slot opens below must not feed a half-destroyed plottable
    setBarsGroup(nullptr);
    if (mBarBelow || mBarAbove)
        connectBars(mBarBelow.data(), mBarAbove.data()); // take this bar out of any stacking
}

QCPBarsFeed QCPBars::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return { feedChannel(), this };
}

/*! \overload

  Replaces the current data with the provided points in \a keys and \a values. Vectors
  of different lengths are refused.

  If you can guarantee that the passed data points are sorted by \a keys in ascending order, you
  can set \a alreadySorted to true, to improve performance by saving a sorting run.

  \see addData
*/
void QCPBars::setData(const QVector<double>& keys, const QVector<double>& values,
                      bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values), "keys and values have different sizes");
    setColumns(keys, { values }, alreadySorted);
}

/*!
  Sets the width of the bars.

  How the number passed as \a width is interpreted (e.g. screen pixels, plot coordinates,...),
  depends on the currently set width type, see \ref setWidthType and \ref WidthType.
*/
QCP::Length QCPBars::width() const
{
    switch (mWidthKind)
    {
        case WidthKind::Absolute:
            return QCP::PixelLength { mWidth };
        case WidthKind::AxisRectRatio:
            return QCP::RatioLength { mWidth };
        case WidthKind::PlotCoords:
            break;
    }
    return mWidth;
}

void QCPBars::setWidth(const QCP::Length& width)
{
    const QCPEmissionScope scope;
    if (width == this->width())
        return;
    update();
    if (const auto* pixels = std::get_if<QCP::PixelLength>(&width.value()))
    {
        mWidthKind = WidthKind::Absolute;
        mWidth = pixels->px;
    }
    else if (const auto* ratio = std::get_if<QCP::RatioLength>(&width.value()))
    {
        mWidthKind = WidthKind::AxisRectRatio;
        mWidth = ratio->ratio;
    }
    else
    {
        mWidthKind = WidthKind::PlotCoords;
        mWidth = std::get<double>(width.value());
    }
    notifyGroupRevision();
    qcpEmit(this, mParentPlot, &QCPBars::widthChanged, this->width());
}

void QCPBars::setBarsGroup(const QCPHandle<QCPBarsGroup>& barsGroup)
{
    const QCPEmissionScope scope;
    const auto read = barsGroup.read(nullptr, "the bars group handle is dead");
    if (read.refused())
        return;
    QCPBarsGroup* const target = read.live();
    // A dying bars leaves its group in its own destructor, while its legend row (if any) goes
    // later, in ~QCPPlottable, and a slot reached from that row still finds the bars alive. The join
    // would list a freed bars in the group, so it answers quietly instead of reporting. A null
    // target is the detach a destructor asks for and still runs.
    if (target && qcp::detail::goingAway(this))
        return;
    if (target == mBarsGroup)
        return;
    // A group centres its members in key pixels only: one area and one key axis is its frame, the
    // value axes may differ (side by side bars of two quantities, as 2.x allowed).
    if (target)
        for (QCPBars* member : target->bars())
            if (member != this
                && (member->area().object() != area().object()
                    || member->keyAxis().object() != keyAxis().object()))
            {
                qcp::reportMisuse(
                    Q_FUNC_INFO,
                    "a bars group needs all its bars in one area, on one key axis");
                return;
            }
    update();
    // deregister at old group:
    if (mBarsGroup)
        mBarsGroup->unregisterBars(this);
    mBarsGroup = target;
    // register at new group:
    if (mBarsGroup)
        mBarsGroup->registerBars(this);
    qcpEmit(this, mParentPlot, &QCPBars::barsGroupChanged, this->barsGroup());
}

/*!
  Sets the base value of this bars plottable.

  The base value defines where on the value coordinate the bars start. How far the bars extend from
  the base value is given by their individual value data. For example, if the base value is set to
  1, a bar with data value 2 will have its lowest point at value coordinate 1 and highest point at
  3.

  For stacked bars, only the base value of the bottom-most QCPBars has meaning.

  The default base value is 0.
*/
void QCPBars::setBaseValue(double baseValue)
{
    const QCPEmissionScope scope;
    if (mBaseValue == baseValue)
        return;
    update();
    mBaseValue = baseValue;
    qcpEmit(this, mParentPlot, &QCPBars::baseValueChanged, this->baseValue());
}

/*!
  If this bars plottable is stacked on top of another bars plottable (\ref moveAbove), this method
  allows specifying a distance in \a pixels, by which the drawn bar rectangles will be separated by
  the bars below it.
*/
void QCPBars::setStackingGap(QCP::PixelLength pixels)
{
    const QCPEmissionScope scope;
    if (mStackingGap == pixels.px)
        return;
    update();
    mStackingGap = pixels.px;
    qcpEmit(this, mParentPlot, &QCPBars::stackingGapChanged, stackingGap());
}

/*! \overload

  Adds the provided points in \a keys and \a values to the current data. Vectors of
  different lengths are refused.

  If you can guarantee that the passed data points are sorted by \a keys in ascending order, you
  can set \a alreadySorted to true, to improve performance by saving a sorting run.
*/
void QCPBars::addData(const QVector<double>& keys, const QVector<double>& values,
                      bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values), "keys and values have different sizes");
    addColumns(keys, { values }, alreadySorted);
}

/*! \overload
  Adds the provided data point as \a key and \a value to the current data.
*/
void QCPBars::addData(double key, double value)
{
    addRow(QCPBarsData(key, value));
}

/*! \internal

  A bar's height may be summed onto the bar below it, and its position centred against its group's
  other members: both live in the system the bar is leaving, so it leaves them first, exactly as
  \ref moveBelow (nullptr) and \ref setBarsGroup (nullptr) do.
*/
void QCPBars::systemWillChange(QCPCoordinateSystem* next)
{
    // A bar keeps its stack and its group while it stays in its area, as 2.x did: a two-step axis
    // swap walks it through the systems of one area. Leaving the area (or losing its system) leaves
    // both, since a stack and a group are drawn in key and value pixels of one area.
    if (next && next->area().object() == area().object())
        return;
    moveBelow(nullptr);
    setBarsGroup(nullptr);
}

/*!
  Moves this bars plottable below \a bars. In other words, the bars of this plottable will appear
  below the bars of \a bars. The move target \a bars must use the same key and value axis as this
  plottable.

  Inserting into and removing from existing bar stacking is handled gracefully. If \a bars already
  has a bars object below itself, this bars object is inserted between the two. If this bars object
  is already between two other bars, the two other bars will be stacked on top of each other after
  the operation.

  To remove this bars plottable from any stacking, set \a bars to \c nullptr.

  \see moveBelow, barAbove, barBelow
*/
void QCPBars::moveBelow(const QCPHandle<QCPBars>& bars)
{
    const auto read = bars.read(nullptr, "the bar handle is dead");
    if (read.refused())
        return;
    moveRelativeTo(read.live(), false);
}

/*!
  Moves this bars plottable above \a bars. In other words, the bars of this plottable will appear
  above the bars of \a bars. The move target \a bars must use the same key and value axis as this
  plottable.

  Inserting into and removing from existing bar stacking is handled gracefully. If \a bars already
  has a bars object above itself, this bars object is inserted between the two. If this bars object
  is already between two other bars, the two other bars will be stacked on top of each other after
  the operation.

  To remove this bars plottable from any stacking, set \a bars to \c nullptr.

  \see moveBelow, barBelow, barAbove
*/
void QCPBars::moveAbove(const QCPHandle<QCPBars>& bars)
{
    const auto read = bars.read(nullptr, "the bar handle is dead");
    if (read.refused())
        return;
    moveRelativeTo(read.live(), true);
}

/*! \internal

  Puts this plottable \a above \a bars in the stacking, or below it: the two public moves differ in
  which side of \a bars this bar lands on, and in nothing else.
*/
void QCPBars::moveRelativeTo(QCPBars* bars, bool above)
{
    if (bars == this)
        return;
    // Stacking rewires both bars' neighbours, so it takes and is taken: a dying bar does neither.
    if (bars && qcp::detail::eitherDying(this, bars))
        return;
    // Stacking sums one bar's height onto another's: both must be drawn in the same frame.
    if (bars && bars->system().object() != system().object())
    {
        qcp::reportMisuse(Q_FUNC_INFO, "stacked bars need one coordinate system");
        return;
    }
    const bool inPlace = bars ? (above ? mBarBelow : mBarAbove) == bars
                              : !mBarBelow && !mBarAbove;
    if (inPlace)
        return;
    update(); // the restacking below changes what is drawn
    // A group centres its members from the base each one stands on, so restacking rewires bars of
    // groups other than this one: every group holding a bar that moves here re-records.
    QList<QCPBarsGroup*> groups;
    for (QCPBars* const bar : { this, bars, mBarBelow.data(), mBarAbove.data(),
                                bars ? bars->mBarBelow.data() : nullptr,
                                bars ? bars->mBarAbove.data() : nullptr })
        if (bar && bar->mBarsGroup && !groups.contains(bar->mBarsGroup))
            groups.append(bar->mBarsGroup);
    // remove from stacking:
    connectBars(mBarBelow.data(),
                mBarAbove.data()); // Note: also works if one (or both) of them is 0
    if (bars)
    {
        // insert this bar on the given side of \a bars, between it and whatever it was stacked on:
        if (QCPBars* const neighbour = above ? bars->mBarAbove.data() : bars->mBarBelow.data())
            connectBars(above ? this : neighbour, above ? neighbour : this);
        connectBars(above ? bars : this, above ? this : bars);
    }
    for (QCPBarsGroup* const group : groups)
        group->bumpRevision();
}

/*!
  \copydoc QCPPlottableInterface1D::selectTestRect
*/
QCPDataSelection QCPBars::selectTestRect(const QRectF& rect, bool onlySelectable) const
{
    QCPDataSelection result;
    if ((onlySelectable && mSelectable == QCP::stNone) || !hasRows())
        return result;
    if (!keyAxisRaw() || !valueAxisRaw())
        return result;

    const Rows rows = currentRows();
    const QCPDataRange visible = visibleRows(rows);
    for (qsizetype i = visible.begin(); i < visible.end(); ++i)
    {
        const QCPBarsData bar = rows[i];
        if (rect.intersects(getBarRect(bar.key, bar.value)))
            result.addDataRange(QCPDataRange(i, i + 1), false);
    }
    result.simplify();
    return result;
}

/*!
  Implements a selectTest specific to this plottable's point geometry.

  If \a details is not 0, it will be set to a \ref QCPDataSelection, describing the closest data
  point to \a pos.

  \seebaseclassmethod \ref QCPPlottable::selectTest
*/
std::optional<double> QCPBars::hitTest(QCP::Pixels at, QVariant* details) const
{
    if (!hasRows() || !keyAxisRaw() || !valueAxisRaw())
        return std::nullopt;
    // A bar is hit inside its rect and nowhere else: its rect is what the user sees, and the
    // selection tolerance does not grow it. The axis rect check is the adapter's.
    const QPointF pos(at.x, at.y);
    const Rows rows = currentRows();
    const QCPDataRange visible = visibleRows(rows);
    for (qsizetype i = visible.begin(); i < visible.end(); ++i)
    {
        const QCPBarsData bar = rows[i];
        if (getBarRect(bar.key, bar.value).contains(pos))
        {
            if (details)
                details->setValue(QCPDataSelection(QCPDataRange(i, i + 1)));
            return mParentPlot->selectionTolerance().px * 0.99;
        }
    }
    return std::nullopt;
}

/* inherits documentation from base class */
QCPRange QCPBars::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    /* Note: If this QCPBars uses absolute pixels as width (or is in a QCPBarsGroup with spacing in
    absolute pixels), using this method to adapt the key axis range to fit the bars into the
    currently visible axis range will not work perfectly. Because in the moment the axis range is
    changed to the new range, the fixed pixel widths/spacings will represent different coordinate
    spans than before, which in turn would require a different key range to perfectly fit, and so
    on. The only solution would be to iteratively approach the perfect fitting axis range, but the
    mismatch isn't large enough in most applications, to warrant this here. If a user does need a
    better fit, he should call the corresponding axis rescale multiple times in a row.
    */
    QCPRange range;
    range = currentRows().keyRange(foundRange, inSignDomain);

    // determine exact range of bars by including bar width and barsgroup offset:
    if (foundRange && keyAxisRaw())
    {
        // A bound's outer pixel edge back in coordinates, `upper` taking the far side of the bar.
        const auto outerEdge = [&](double bound, bool upper)
        {
            double lowerPixelWidth, upperPixelWidth;
            getPixelWidth(bound, lowerPixelWidth, upperPixelWidth);
            double keyPixel = keyAxisRaw()->coordToPixel(bound)
                + (upper ? upperPixelWidth : lowerPixelWidth);
            if (mBarsGroup)
                keyPixel += mBarsGroup->keyPixelOffset(this, bound);
            return keyAxisRaw()->pixelToCoord(keyPixel);
        };
        const double lower = outerEdge(range.lower, false);
        if (qIsFinite(lower) && lower < range.lower)
            range.lower = lower;
        const double upper = outerEdge(range.upper, true);
        if (qIsFinite(upper) && upper > range.upper)
            range.upper = upper;
    }
    return range;
}

/* inherits documentation from base class */
QCPRange QCPBars::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                const QCPRange& inKeyRange) const
{
    // Note: can't simply use Rows::valueRange here because we need to
    // take into account bar base value and possible stacking of multiple bars
    QCPRange range;
    range.lower = mBaseValue;
    range.upper = mBaseValue;
    bool haveLower = true; // set to true, because baseValue should always be visible in bar charts
    bool haveUpper = true; // set to true, because baseValue should always be visible in bar charts
    const Rows rows = currentRows();
    const bool restricted = inKeyRange != QCPRange();
    const auto begin = restricted ? rows.findBegin(inKeyRange.lower, false) : rows.begin();
    const auto end = restricted ? rows.findEnd(inKeyRange.upper, false) : rows.end();
    for (auto it = begin; it != end; ++it)
    {
        const QCPBarsData bar = *it;
        const double current = bar.value + getStackedBaseValue(bar.key, bar.value >= 0);
        if (qIsNaN(current))
            continue;
        if (inSignDomain == QCP::sdBoth || (inSignDomain == QCP::sdNegative && current < 0)
            || (inSignDomain == QCP::sdPositive && current > 0))
        {
            if (current < range.lower || !haveLower)
            {
                range.lower = current;
                haveLower = true;
            }
            if (current > range.upper || !haveUpper)
            {
                range.upper = current;
                haveUpper = true;
            }
        }
    }

    foundRange = true; // return true because bar charts always have the 0-line visible
    return range;
}

/* inherits documentation from base class */
QPointF QCPBars::dataPixelPosition(qsizetype index) const
{
    if (!holdsRow(index))
        return {};
    QCPAxis* keyAxis = keyAxisRaw();
    QCPAxis* valueAxis = valueAxisRaw();
    if (!keyAxis || !valueAxis)
        return {};

    const QCPBarsData bar = at(index);
    const double valuePixel
        = valueAxis->coordToPixel(getStackedBaseValue(bar.key, bar.value >= 0) + bar.value);
    const double keyPixel = keyAxis->coordToPixel(bar.key)
        + (mBarsGroup ? mBarsGroup->keyPixelOffset(this, bar.key) : 0);
    if (keyAxis->orientation() == Qt::Horizontal)
        return { keyPixel, valuePixel };
    return { valuePixel, keyPixel };
}

/* inherits documentation from base class */
void QCPBars::draw(QCPDrawContext& context) const
{
    if (!keyAxisRaw() || !valueAxisRaw())
        return;
    if (!hasRows())
        return;

    // Every bar is recorded, visible or not: the recording outlives the visible range, and a
    // selection change only adds the decorator's look to the bars it covers. Selected bars go last,
    // as they always did.
    QList<QCPDataRange> selectedSegments, unselectedSegments;
    getDataSegments(selectedSegments, unselectedSegments);
    recordSegments(context, unselectedSegments, false);
    recordSegments(context, selectedSegments, true);

    // Only a decorator subclass draws a decoration of its own: the base class's is empty, and
    // recording a painter callback for it would make every selection change a view change.
    if (mSelectionDecorator && !selection().isEmpty()
        && typeid(*mSelectionDecorator) != typeid(QCPSelectionDecorator))
    {
        // A bracket decorator's shapes are recorded after the bars, so the replay draws them over
        // the bars the GPU draws. A custom style stays on the painter callback, under them.
        // Only the built-in bracket can be recorded: a subclass may redraw its brackets, and its
        // overrides are what the user sees.
        const auto* bracket = dynamic_cast<const QCPSelectionDecoratorBracket*>(mSelectionDecorator);
        const bool builtInBracket
            = bracket && typeid(*bracket) == typeid(QCPSelectionDecoratorBracket);
        if (!builtInBracket || !bracket->recordDecoration(context, selection()))
        {
            context.painter(
                [this](QCPPainter& painter, const QCPTransform&)
                {
                    if (mSelectionDecorator)
                        mSelectionDecorator->drawDecoration(&painter, selection());
                });
        }
    }
}

/*! \internal

  Records \a segments of the data in order, each bar with the pen and brush its segment
  draws with: the selection decorator's for a selected one.
*/
void QCPBars::recordSegments(QCPDrawContext& context, const QList<QCPDataRange>& segments,
                             bool selected) const
{
    const QPen pen = selected && mSelectionDecorator ? mSelectionDecorator->pen() : mPen;
    const QBrush brush = selected && mSelectionDecorator ? mSelectionDecorator->brush() : mBrush;
    const Rows rows = currentRows();
    for (const QCPDataRange& segment : segments)
        for (qsizetype i = segment.begin(); i < segment.end(); ++i)
        {
            const QCPBarsData bar = rows[i];
            recordBar(context, bar.key, bar.value, pen, brush);
        }
}

/*! \internal

  Records one bar: a rect between two positions when those can express its geometry, and the pixel
  rect getBarRect gives otherwise. A bar that is not a number draws nothing and is not recorded: it
  would only widen the box the hit test rejects points with.
*/
void QCPBars::recordBar(QCPDrawContext& context, double key, double value, const QPen& pen,
                        const QBrush& brush) const
{
    const double base = getStackedBaseValue(key, value >= 0);
    if (!qIsFinite(key) || !qIsFinite(value) || !qIsFinite(base))
        return;
    if (!hasPixelGeometry())
    {
        const double half = mWidth * 0.5;
        context.rect(QCP::Data { key - half, base }, QCP::Data { key + half, base + value }, pen,
                     brush);
        return;
    }
    const QRectF bar = getBarRect(key, value);
    context.noteTransformDependency(); // the geometry is in pixels: only a pan keeps this recording good
    context.rect(QCP::Pixels { bar.left(), bar.top() }, QCP::Pixels { bar.right(), bar.bottom() },
                 pen, brush);
}

/*! \internal

  Whether this bar's geometry can be expressed as two positions. A width, a group spacing or a
  stacking gap given in pixels cannot, and such a bar reads the transform, so its recording is
  remade on a zoom. A group spacing in plot coordinates is a coordinate offset on a linear axis,
  and only there: on a log axis the same pixel offset is not a coordinate offset.
*/
bool QCPBars::hasPixelGeometry() const
{
    if (mWidthKind != WidthKind::PlotCoords)
        return true;
    // A group's centring and a bar's stack are pixel arithmetic whatever their units, and a bar on
    // a log axis cannot turn a pixel offset back into a coordinate one: both read the transform.
    return mBarsGroup != nullptr || mBarBelow != nullptr;
}

quint64 QCPBars::dependencyRevision() const
{
    const quint64 own = QCPPlottable1D<QCPBarsData>::dependencyRevision();
    // simplify: every bar of a stack walks the whole stack below it, and a check round asks each of
    // them (stallOffset per plottable, then ensureRecording per paint), so the round costs
    // O(depth^2) - 20k virtual calls for a 200-bar stack, twice a pan frame. A per-frame cache is
    // not enough on its own: a change deep in the stack bumps only that bar's generation, which no
    // key cached above it can see, so a cached key would hide a stale recording. The upgrade is a
    // revision counter shared by the members of one stack and bumped by any of them changing, which
    // a cached key is validated against: O(1) per bar per frame, and only a null check for a bar
    // that is not stacked.
    // The base is read at record time: its own key carries the whole stack below it. The inputs are
    // hashed in order, not summed: a sum lets two changes cancel (a stack that changes under a
    // group that changes back).
    return qHashMulti(own, mBarBelow ? mBarBelow->mCore.generation() : 0,
                      mBarBelow ? mBarBelow->dependencyRevision() : 0,
                      mBarsGroup ? mBarsGroup->revision() : 0);
}

void QCPBars::notifyGroupRevision()
{
    if (mBarsGroup)
        mBarsGroup->bumpRevision();
}

/* inherits documentation from base class */
void QCPBars::drawLegendIcon(QCPDrawContext& icon) const
{
    // The icon names positions in the icon rect, so it needs no data of its own: the bar covers
    // the middle 67% of the rect, as it always did.
    icon.rect(QCP::AxisRatio { 0.165, 0.165 }, QCP::AxisRatio { 0.835, 0.835 }, mPen, mBrush);
}

/*!  \internal

  The rows whose bars reach into the visible key range. The first and the last may lie just outside,
  so that the bars run to the edge of the axis rect. Empty without a key axis.
*/
QCPDataRange QCPBars::visibleRows(const Rows& rows) const
{
    if (!keyAxisRaw() || rows.isEmpty())
        return {};

    const QCPAxis* const keyAxis = keyAxisRaw();
    const QCPRange range = keyAxis->range();
    qsizetype begin = rows.findBegin(range.lower).index();
    qsizetype end = rows.findEnd(range.upper).index();
    // Progress along the key axis: pixels that grow with the key, whichever way the axis runs.
    const int sign = keyAxis->pixelOrientation();
    const bool horizontal = keyAxis->orientation() == Qt::Horizontal;
    // The edge of a bar that faces the visible range: the furthest one below the range, the
    // nearest one above it.
    const auto nearEdge = [&](qsizetype row, bool fromUpperBound)
    {
        const QCPBarsData data = rows[row];
        const QRectF bar = getBarRect(data.key, data.value);
        const double first = sign * (horizontal ? bar.left() : bar.top());
        const double second = sign * (horizontal ? bar.right() : bar.bottom());
        return fromUpperBound ? qMin(first, second) : qMax(first, second);
    };
    const double lowerBound = sign * keyAxis->coordToPixel(range.lower);
    const double upperBound = sign * keyAxis->coordToPixel(range.upper);

    // walk down from the first data point inside the range, keeping every bar that still reaches
    // into it:
    while (begin > 0 && !(nearEdge(begin - 1, false) < lowerBound))
        --begin;
    // walk up from one past the last data point inside the range, likewise:
    while (end < rows.size() && !(nearEdge(end, true) > upperBound))
        ++end;
    return { begin, end };
}

/*! \internal

  Returns the rect in pixel coordinates of a single bar with the specified \a key and \a value. The
  rect is shifted according to the bar stacking (see \ref moveAbove) and base value (see \ref
  setBaseValue), and to have non-overlapping border lines with the bars stacked below.
*/
QRectF QCPBars::getBarRect(double key, double value) const
{
    QCPAxis* keyAxis = keyAxisRaw();
    QCPAxis* valueAxis = valueAxisRaw();
    if (!keyAxis || !valueAxis)
    {
        return {};
    }

    double lowerPixelWidth, upperPixelWidth;
    getPixelWidth(key, lowerPixelWidth, upperPixelWidth);
    double base = getStackedBaseValue(key, value >= 0);
    double basePixel = valueAxis->coordToPixel(base);
    double valuePixel = valueAxis->coordToPixel(base + value);
    double keyPixel = keyAxis->coordToPixel(key);
    if (mBarsGroup)
        keyPixel += mBarsGroup->keyPixelOffset(this, key);
    double bottomOffset
        = (mBarBelow && mPen != Qt::NoPen ? 1 : 0) * (mPen.isCosmetic() ? 1 : mPen.widthF());
    bottomOffset += mBarBelow ? mStackingGap : 0;
    bottomOffset *= (value < 0 ? -1 : 1) * valueAxis->pixelOrientation();
    if (qAbs(valuePixel - basePixel) <= qAbs(bottomOffset))
        bottomOffset = valuePixel - basePixel;
    if (keyAxis->orientation() == Qt::Horizontal)
    {
        return QRectF(QPointF(keyPixel + lowerPixelWidth, valuePixel),
                      QPointF(keyPixel + upperPixelWidth, basePixel + bottomOffset))
            .normalized();
    }
    else
    {
        return QRectF(QPointF(basePixel + bottomOffset, keyPixel + lowerPixelWidth),
                      QPointF(valuePixel, keyPixel + upperPixelWidth))
            .normalized();
    }
}

/*! \internal

  This function is used to determine the width of the bar at coordinate \a key, according to the
  specified width (\ref setWidth) and width type (\ref setWidthType).

  The output parameters \a lower and \a upper return the number of pixels the bar extends to lower
  and higher keys, relative to the \a key coordinate (so with a non-reversed horizontal axis, \a
  lower is negative and \a upper positive).
*/
void QCPBars::getPixelWidth(double key, double& lower, double& upper) const
{
    lower = 0;
    upper = 0;
    switch (mWidthKind)
    {
        case WidthKind::Absolute:
        {
            upper = mWidth * 0.5 * keyAxisRaw()->pixelOrientation();
            lower = -upper;
            break;
        }
        case WidthKind::AxisRectRatio:
        {
            if (keyAxisRaw() && axisRectOf(keyAxisRaw()))
            {
                if (keyAxisRaw()->orientation() == Qt::Horizontal)
                    upper = axisRectOf(keyAxisRaw())->width() * mWidth * 0.5
                        * keyAxisRaw()->pixelOrientation();
                else
                    upper = axisRectOf(keyAxisRaw())->height() * mWidth * 0.5
                        * keyAxisRaw()->pixelOrientation();
                lower = -upper;
            }
            break;
        }
        case WidthKind::PlotCoords:
        {
            if (keyAxisRaw())
            {
                double keyPixel = keyAxisRaw()->coordToPixel(key);
                upper = keyAxisRaw()->coordToPixel(key + mWidth * 0.5) - keyPixel;
                lower = keyAxisRaw()->coordToPixel(key - mWidth * 0.5) - keyPixel;
                // no need to qSwap(lower, higher) when range reversed, because higher/lower are
                // gained by coordinate transform which includes range direction
            }
            break;
        }
    }
}

/*! \internal

  This function is called to find at which value to start drawing the base of a bar at \a key, when
  it is stacked on top of another QCPBars (e.g. with \ref moveAbove).

  positive and negative bars are separated per stack (positive are stacked above baseValue upwards,
  negative are stacked below baseValue downwards). This can be indicated with \a positive. So if the
  bar for which we need the base value is negative, set \a positive to false.
*/
double QCPBars::getStackedBaseValue(double key, bool positive) const
{
    if (mBarBelow)
    {
        double max = 0; // don't initialize with mBaseValue here because only base value of
                        // bottom-most bar has meaning in a bar stack
        // find bars of mBarBelow that are approximately at key and find largest one:
        double epsilon = qAbs(key)
            * (sizeof(key) == 4
                   ? 1e-6
                   : 1e-14); // should be safe even when changed to use float at some point
        if (key == 0)
            epsilon = (sizeof(key) == 4 ? 1e-6 : 1e-14);
        const QCPBars& below = *mBarBelow;
        const qsizetype end = below.findEnd(key + epsilon);
        for (qsizetype i = below.findBegin(key - epsilon); i < end; ++i)
        {
            const QCPBarsData bar = below.at(i);
            if (bar.key > key - epsilon && bar.key < key + epsilon
                && ((positive && bar.value > max) || (!positive && bar.value < max)))
                max = bar.value;
        }
        // recurse down the bar-stack to find the total height:
        return max + mBarBelow.data()->getStackedBaseValue(key, positive);
    }
    else
        return mBaseValue;
}

/*! \internal

  Connects \a below and \a above to each other via their mBarAbove/mBarBelow properties. The bar(s)
  currently above lower and below upper will become disconnected to lower/upper.

  If lower is zero, upper will be disconnected at the bottom.
  If upper is zero, lower will be disconnected at the top.
*/
void QCPBars::connectBars(QCPBars* lower, QCPBars* upper)
{
    if (!lower && !upper)
        return;

    if (!lower) // disconnect upper at bottom
    {
        // disconnect old bar below upper:
        if (upper->mBarBelow && upper->mBarBelow.data()->mBarAbove.data() == upper)
            upper->mBarBelow.data()->mBarAbove = nullptr;
        upper->mBarBelow = nullptr;
    }
    else if (!upper) // disconnect lower at top
    {
        // disconnect old bar above lower:
        if (lower->mBarAbove && lower->mBarAbove.data()->mBarBelow.data() == lower)
            lower->mBarAbove.data()->mBarBelow = nullptr;
        lower->mBarAbove = nullptr;
    }
    else // connect lower and upper
    {
        // disconnect old bar above lower:
        if (lower->mBarAbove && lower->mBarAbove.data()->mBarBelow.data() == lower)
            lower->mBarAbove.data()->mBarBelow = nullptr;
        // disconnect old bar below upper:
        if (upper->mBarBelow && upper->mBarBelow.data()->mBarAbove.data() == upper)
            upper->mBarBelow.data()->mBarAbove = nullptr;
        lower->mBarAbove = upper;
        upper->mBarBelow = lower;
    }
}
