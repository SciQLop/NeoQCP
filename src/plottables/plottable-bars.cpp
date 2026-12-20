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
        : QObject(parentPlot), mParentPlot(parentPlot), mSpacingType(stAbsolute), mSpacing(4)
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
void QCPBarsGroup::setSpacingType(SpacingType spacingType)
{
    const QCPEmissionScope scope;
    if (mSpacingType == spacingType)
        return;
    for (QCPBars* bar : bars())
        bar->update();
    mSpacingType = spacingType;
    bumpRevision();
    qcpEmit(this, mParentPlot, &QCPBarsGroup::spacingTypeChanged, this->spacingType());
}

/*!
  Sets the spacing between adjacent bars. What the number passed as \a spacing actually means, is
  defined by the current \ref SpacingType, which can be set with \ref setSpacingType.

  \see setSpacingType
*/
void QCPBarsGroup::setSpacing(double spacing)
{
    const QCPEmissionScope scope;
    if (mSpacing == spacing)
        return;
    for (QCPBars* bar : bars())
        bar->update();
    mSpacing = spacing;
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
  stAxisRectRatio and \ref stPlotCoords. The \a keyCoord is only relevant for spacings given in
  \ref stPlotCoords on a logarithmic axis.
*/
double QCPBarsGroup::getPixelSpacing(const QCPBars* bars, double keyCoord)
{
    switch (mSpacingType)
    {
        case stAbsolute:
        {
            return mSpacing;
        }
        case stAxisRectRatio:
        {
            const QCPAxisRect* rect = QCPPlottable::axisRectOf(bars->keyAxisRaw());
            if (bars->keyAxisRaw()->orientation() == Qt::Horizontal)
                return rect->width() * mSpacing;
            else
                return rect->height() * mSpacing;
        }
        case stPlotCoords:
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

  The container for storing multiple data points is \ref QCPBarsDataContainer. It is a typedef for
  \ref QCPDataContainer with \ref QCPBarsData as the DataType template parameter. See the
  documentation there for an explanation regarding the data type's generic methods.

  \see QCPBarsDataContainer
*/

/* start documentation of inline functions */

/*! \fn double QCPBarsData::sortKey() const

  Returns the \a key member of this data point.

  For a general explanation of what this method is good for in the context of the data container,
  see the documentation of \ref QCPDataContainer.
*/

/*! \fn static QCPBarsData QCPBarsData::fromSortKey(double sortKey)

  Returns a data point with the specified \a sortKey. All other members are set to zero.

  For a general explanation of what this method is good for in the context of the data container,
  see the documentation of \ref QCPDataContainer.
*/

/*! \fn static static bool QCPBarsData::sortKeyIsMainKey()

  Since the member \a key is both the data point key coordinate and the data ordering parameter,
  this method returns true.

  For a general explanation of what this method is good for in the context of the data container,
  see the documentation of \ref QCPDataContainer.
*/

/*! \fn double QCPBarsData::mainKey() const

  Returns the \a key member of this data point.

  For a general explanation of what this method is good for in the context of the data container,
  see the documentation of \ref QCPDataContainer.
*/

/*! \fn double QCPBarsData::mainValue() const

  Returns the \a value member of this data point.

  For a general explanation of what this method is good for in the context of the data container,
  see the documentation of \ref QCPDataContainer.
*/

/*! \fn QCPRange QCPBarsData::valueRange() const

  Returns a QCPRange with both lower and upper boundary set to \a value of this data point.

  For a general explanation of what this method is good for in the context of the data container,
  see the documentation of \ref QCPDataContainer.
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

/*! \fn QSharedPointer<QCPBarsDataContainer> QCPBars::data() const

  Returns a shared pointer to the internal data storage of type \ref QCPBarsDataContainer. You may
  use it to directly manipulate the data, which may be more convenient and faster than using the
  regular \ref setData or \ref addData methods.
*/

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
        , mWidthType(wtPlotCoords)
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
    setBarsGroup(nullptr);
    if (mBarBelow || mBarAbove)
        connectBars(mBarBelow.data(), mBarAbove.data()); // take this bar out of any stacking
}

/*! \overload

  Replaces the current data container with the provided \a data container.

  Since a QSharedPointer is used, multiple QCPBars may share the same data container safely.
  Modifying the data in the container will then affect all bars that share the container. Sharing
  can be achieved by simply exchanging the data containers wrapped in shared pointers:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpbars-datasharing-1

  If you do not wish to share containers, but create a copy from an existing container, rather use
  the \ref QCPDataContainer<DataType>::set method on the bar's data container directly:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpbars-datasharing-2

  \see addData
*/
void QCPBars::setData(QSharedPointer<QCPBarsDataContainer> data)
{
    if (mDataContainer == data)
        return;
    update();
    mDataContainer = data;
    notifyGroupRevision();
}

/*! \overload

  Replaces the current data with the provided points in \a keys and \a values. The provided
  vectors should have equal length. Else, the number of added points will be the size of the
  smallest vector.

  If you can guarantee that the passed data points are sorted by \a keys in ascending order, you
  can set \a alreadySorted to true, to improve performance by saving a sorting run.

  \see addData
*/
void QCPBars::setData(const QVector<double>& keys, const QVector<double>& values,
                      bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values), "keys and values have different sizes");
    mDataContainer->clear();
    addData(keys, values, alreadySorted);
    notifyGroupRevision();
}

/*!
  Sets the width of the bars.

  How the number passed as \a width is interpreted (e.g. screen pixels, plot coordinates,...),
  depends on the currently set width type, see \ref setWidthType and \ref WidthType.
*/
void QCPBars::setWidth(double width)
{
    const QCPEmissionScope scope;
    if (mWidth == width)
        return;
    update();
    mWidth = width;
    notifyGroupRevision();
    qcpEmit(this, mParentPlot, &QCPBars::widthChanged, this->width());
}

/*!
  Sets how the width of the bars is defined. See the documentation of \ref WidthType for an
  explanation of the possible values for \a widthType.

  The default value is \ref wtPlotCoords.

  \see setWidth
*/
void QCPBars::setWidthType(QCPBars::WidthType widthType)
{
    const QCPEmissionScope scope;
    if (mWidthType == widthType)
        return;
    update();
    mWidthType = widthType;
    notifyGroupRevision();
    qcpEmit(this, mParentPlot, &QCPBars::widthTypeChanged, this->widthType());
}

/*!
  Sets to which QCPBarsGroup this QCPBars instance belongs to. Alternatively, you can also use \ref
  QCPBarsGroup::append.

  To remove this QCPBars from any group, set \a barsGroup to \c nullptr.
*/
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
void QCPBars::setStackingGap(double pixels)
{
    const QCPEmissionScope scope;
    if (mStackingGap == pixels)
        return;
    update();
    mStackingGap = pixels;
    qcpEmit(this, mParentPlot, &QCPBars::stackingGapChanged, stackingGap());
}

/*! \overload

  Adds the provided points in \a keys and \a values to the current data. The provided vectors
  should have equal length. Else, the number of added points will be the size of the smallest
  vector.

  If you can guarantee that the passed data points are sorted by \a keys in ascending order, you
  can set \a alreadySorted to true, to improve performance by saving a sorting run.

  Alternatively, you can also access and modify the data directly via the \ref data method, which
  returns a pointer to the internal data container.
*/
void QCPBars::addData(const QVector<double>& keys, const QVector<double>& values,
                      bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values), "keys and values have different sizes");
    const int n = keys.size();
    QVector<QCPBarsData> tempData(n);
    QVector<QCPBarsData>::iterator it = tempData.begin();
    const QVector<QCPBarsData>::iterator itEnd = tempData.end();
    int i = 0;
    while (it != itEnd)
    {
        it->key = keys[i];
        it->value = values[i];
        ++it;
        ++i;
    }
    mDataContainer->add(
        tempData, alreadySorted); // don't modify tempData beyond this to prevent copy on write
    notifyGroupRevision();
}

/*! \overload
  Adds the provided data point as \a key and \a value to the current data.

  Alternatively, you can also access and modify the data directly via the \ref data method, which
  returns a pointer to the internal data container.
*/
void QCPBars::addData(double key, double value)
{
    mDataContainer->add(QCPBarsData(key, value));
    notifyGroupRevision();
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
    if ((onlySelectable && mSelectable == QCP::stNone) || mDataContainer->isEmpty())
        return result;
    if (!keyAxisRaw() || !valueAxisRaw())
        return result;

    QCPBarsDataContainer::const_iterator visibleBegin, visibleEnd;
    getVisibleDataBounds(visibleBegin, visibleEnd);

    for (QCPBarsDataContainer::const_iterator it = visibleBegin; it != visibleEnd; ++it)
    {
        if (rect.intersects(getBarRect(it->key, it->value)))
            result.addDataRange(QCPDataRange(int(it - mDataContainer->constBegin()),
                                             int(it - mDataContainer->constBegin() + 1)),
                                false);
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
    if (mDataContainer->isEmpty() || !keyAxisRaw() || !valueAxisRaw())
        return std::nullopt;
    // A bar is hit inside its rect and nowhere else: its rect is what the user sees, and the
    // selection tolerance does not grow it. The axis rect check is the adapter's.
    const QPointF pos(at.x, at.y);
    QCPBarsDataContainer::const_iterator visibleBegin, visibleEnd;
    getVisibleDataBounds(visibleBegin, visibleEnd);
    for (QCPBarsDataContainer::const_iterator it = visibleBegin; it != visibleEnd; ++it)
    {
        if (getBarRect(it->key, it->value).contains(pos))
        {
            if (details)
            {
                const int pointIndex = int(it - mDataContainer->constBegin());
                details->setValue(QCPDataSelection(QCPDataRange(pointIndex, pointIndex + 1)));
            }
            return mParentPlot->selectionTolerance() * 0.99;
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
    range = mDataContainer->keyRange(foundRange, inSignDomain);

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
    // Note: can't simply use mDataContainer->valueRange here because we need to
    // take into account bar base value and possible stacking of multiple bars
    QCPRange range;
    range.lower = mBaseValue;
    range.upper = mBaseValue;
    bool haveLower = true; // set to true, because baseValue should always be visible in bar charts
    bool haveUpper = true; // set to true, because baseValue should always be visible in bar charts
    QCPBarsDataContainer::const_iterator itBegin = mDataContainer->constBegin();
    QCPBarsDataContainer::const_iterator itEnd = mDataContainer->constEnd();
    if (inKeyRange != QCPRange())
    {
        itBegin = mDataContainer->findBegin(inKeyRange.lower, false);
        itEnd = mDataContainer->findEnd(inKeyRange.upper, false);
    }
    for (QCPBarsDataContainer::const_iterator it = itBegin; it != itEnd; ++it)
    {
        const double current = it->value + getStackedBaseValue(it->key, it->value >= 0);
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
    if (index >= 0 && index < static_cast<qsizetype>(mDataContainer->size()))
    {
        QCPAxis* keyAxis = keyAxisRaw();
        QCPAxis* valueAxis = valueAxisRaw();
        if (!keyAxis || !valueAxis)
        {
            return {};
        }

        const QCPDataContainer<QCPBarsData>::const_iterator it
            = mDataContainer->constBegin() + index;
        const double valuePixel
            = valueAxis->coordToPixel(getStackedBaseValue(it->key, it->value >= 0) + it->value);
        const double keyPixel = keyAxis->coordToPixel(it->key)
            + (mBarsGroup ? mBarsGroup->keyPixelOffset(this, it->key) : 0);
        if (keyAxis->orientation() == Qt::Horizontal)
            return { keyPixel, valuePixel };
        else
            return { valuePixel, keyPixel };
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "Index out of bounds" << index;
        return {};
    }
}

/* inherits documentation from base class */
void QCPBars::draw(QCPDrawContext& context) const
{
    if (!keyAxisRaw() || !valueAxisRaw())
        return;
    if (mDataContainer->isEmpty())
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

  Records \a segments of the data container in order, each bar with the pen and brush its segment
  draws with: the selection decorator's for a selected one.
*/
void QCPBars::recordSegments(QCPDrawContext& context, const QList<QCPDataRange>& segments,
                             bool selected) const
{
    const QPen pen = selected && mSelectionDecorator ? mSelectionDecorator->pen() : mPen;
    const QBrush brush = selected && mSelectionDecorator ? mSelectionDecorator->brush() : mBrush;
    for (const QCPDataRange& segment : segments)
    {
        auto it = mDataContainer->constBegin() + segment.begin();
        const auto end = it + segment.size();
        for (; it != end; ++it)
            recordBar(context, it->key, it->value, pen, brush);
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
    if (mWidthType != wtPlotCoords)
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

  called by \ref draw to determine which data (key) range is visible at the current key axis range
  setting, so only that needs to be processed. It also takes into account the bar width.

  \a begin returns an iterator to the lowest data point that needs to be taken into account when
  plotting. Note that in order to get a clean plot all the way to the edge of the axis rect, \a
  lower may still be just outside the visible range.

  \a end returns an iterator one higher than the highest visible data point. Same as before, \a end
  may also lie just outside of the visible range.

  if the plottable contains no data, both \a begin and \a end point to constEnd.
*/
void QCPBars::getVisibleDataBounds(QCPBarsDataContainer::const_iterator& begin,
                                   QCPBarsDataContainer::const_iterator& end) const
{
    if (!keyAxisRaw())
    {
        begin = mDataContainer->constEnd();
        end = mDataContainer->constEnd();
        return;
    }
    if (mDataContainer->isEmpty())
    {
        begin = mDataContainer->constEnd();
        end = mDataContainer->constEnd();
        return;
    }

    const QCPAxis* const keyAxis = keyAxisRaw();
    const QCPRange range = keyAxis->range();
    begin = mDataContainer->findBegin(range.lower);
    end = mDataContainer->findEnd(range.upper);
    // Progress along the key axis: pixels that grow with the key, whichever way the axis runs.
    const int sign = keyAxis->pixelOrientation();
    const bool horizontal = keyAxis->orientation() == Qt::Horizontal;
    // The edge of a bar that faces the visible range: the furthest one below the range, the
    // nearest one above it.
    const auto nearEdge = [&](const QRectF& bar, bool fromUpperBound)
    {
        const double first = sign * (horizontal ? bar.left() : bar.top());
        const double second = sign * (horizontal ? bar.right() : bar.bottom());
        return fromUpperBound ? qMin(first, second) : qMax(first, second);
    };
    const double lowerBound = sign * keyAxis->coordToPixel(range.lower);
    const double upperBound = sign * keyAxis->coordToPixel(range.upper);

    // walk down from the first data point inside the range, keeping every bar that still reaches
    // into it:
    QCPBarsDataContainer::const_iterator it = begin;
    while (it != mDataContainer->constBegin())
    {
        --it;
        if (nearEdge(getBarRect(it->key, it->value), false) < lowerBound)
            break;
        begin = it;
    }
    // walk up from one past the last data point inside the range, likewise:
    for (it = end; it != mDataContainer->constEnd(); ++it)
    {
        if (nearEdge(getBarRect(it->key, it->value), true) > upperBound)
            break;
        end = it + 1;
    }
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
    switch (mWidthType)
    {
        case wtAbsolute:
        {
            upper = mWidth * 0.5 * keyAxisRaw()->pixelOrientation();
            lower = -upper;
            break;
        }
        case wtAxisRectRatio:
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
        case wtPlotCoords:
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
        QCPBarsDataContainer::const_iterator it
            = mBarBelow.data()->mDataContainer->findBegin(key - epsilon);
        QCPBarsDataContainer::const_iterator itEnd
            = mBarBelow.data()->mDataContainer->findEnd(key + epsilon);
        while (it != itEnd)
        {
            if (it->key > key - epsilon && it->key < key + epsilon)
            {
                if ((positive && it->value > max) || (!positive && it->value < max))
                    max = it->value;
            }
            ++it;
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
