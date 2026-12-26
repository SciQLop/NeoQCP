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

#include "item.h"
#include "item-mouse-event.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <QScopedValueRollback>

#include "axis/axis.h"
#include "core.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "misuse.h"
#include "painting/draw-commands.h"
#include "painting/draw-context.h"
#include "painting/painter.h"

namespace
{
//! A position slot that is not ptPlotCoords, along one screen axis: \a horizontal picks the
//! viewport's and the axis rect's width/left, \a vertical their height/top. An \a anchor pixel,
//! given, replaces the viewport or rect origin, which is what 2.x's anchor arithmetic does. Empty
//! when the slot's type needs an axis rect and none is set.
std::optional<double> slotAlongScreenAxis(double coord, QCPItemPosition::PositionType type,
                                          bool horizontal, const QCustomPlot& plot,
                                          const QCPArea* area, const std::optional<double>& anchor)
{
    const double viewportLength = horizontal ? plot.viewport().width() : plot.viewport().height();
    const double viewportOrigin = horizontal ? plot.viewport().left() : plot.viewport().top();
    const QRect rect = area ? area->rect() : QRect();
    const double rectLength = horizontal ? rect.width() : rect.height();
    const double rectOrigin = horizontal ? rect.left() : rect.top();
    switch (type)
    {
        case QCPItemPosition::ptAbsolute:
            return coord + anchor.value_or(0.0);
        case QCPItemPosition::ptViewportRatio:
            return coord * viewportLength + anchor.value_or(viewportOrigin);
        case QCPItemPosition::ptAxisRectRatio:
            if (area)
                return coord * rectLength + anchor.value_or(rectOrigin);
            return std::nullopt;
        case QCPItemPosition::ptAxisRectAbsolute:
            if (area)
                return coord + anchor.value_or(rectOrigin);
            return std::nullopt;
        case QCPItemPosition::ptPlotCoords:
            break;
    }
    return std::nullopt;
}

//! Whether an axis, or the area it draws in, has started its destructor: such a pair is no system,
//! and a binding to it answers quietly.
bool axisIsGoingAway(const QCPAxis* axis)
{
    return qcp::detail::goingAwayWithArea(axis);
}

//! \a axis, unless it left the plot: a pending free keeps a removed axis' pointer alive, and nothing
//! maps through it any more.
[[nodiscard]] QCPAxis* liveAxis(QCPAxis* axis)
{
    return axis && !axisIsGoingAway(axis) ? axis : nullptr;
}

//! A plot-coordinate slot along one screen axis: the slot's own axis (the key for the X slot, the
//! value for the Y slot), or whichever of the two runs along that axis. Empty when neither does.
std::optional<double> plotSlotAlongScreenAxis(const QCPAxis* slotAxis, const QCPAxis* otherAxis,
                                              double coord, bool horizontal)
{
    const Qt::Orientation wanted = horizontal ? Qt::Horizontal : Qt::Vertical;
    if (slotAxis && slotAxis->orientation() == wanted)
        return slotAxis->coordToPixel(coord);
    if (otherAxis && otherAxis->orientation() == wanted)
        return otherAxis->coordToPixel(coord);
    return std::nullopt;
}

//! What a slot inversion reads from its position: the axes of the pair, and the area rect and the
//! viewport that the non-plot slot types measure in.
struct SlotFrame
{
    QCPAxis* keyAxis;
    QCPAxis* valueAxis;
    QRect area;
    QRect viewport;
};

//! The coordinates after one slot is inverted, and whether the slot could be placed.
struct SlotInversion
{
    QPointF coords;
    bool resolved;
};

//! The number of a slot that is not ptPlotCoords, along \a horizontal or the vertical screen axis:
//! the pixel less its anchor pixel, or less the origin of its viewport or area rect, in units of
//! that rect's length. Empty when the type needs an area rect and none is set.
std::optional<double> invertScreenSlot(QCPItemPosition::PositionType type, bool horizontal,
                                       double pixel, const QCPItemAnchor* anchor,
                                       const SlotFrame& frame)
{
    const bool needsArea = type == QCPItemPosition::ptAxisRectRatio
        || type == QCPItemPosition::ptAxisRectAbsolute;
    const QRect box = type == QCPItemPosition::ptViewportRatio ? frame.viewport : frame.area;
    if (needsArea && box.isEmpty())
        return std::nullopt;
    const double origin = anchor ? (horizontal ? anchor->pixelPosition().x()
                                               : anchor->pixelPosition().y())
        : type == QCPItemPosition::ptAbsolute ? 0.0
        : horizontal                          ? box.left()
                                              : box.top();
    const double offset = pixel - origin;
    switch (type)
    {
        case QCPItemPosition::ptAbsolute:
        case QCPItemPosition::ptAxisRectAbsolute:
            return offset;
        case QCPItemPosition::ptViewportRatio:
        case QCPItemPosition::ptAxisRectRatio:
            return offset / (horizontal ? box.width() : box.height());
        case QCPItemPosition::ptPlotCoords:
            break;
    }
    return std::nullopt;
}

//! A plot-coordinate slot, placed along \a horizontal or the vertical screen axis: the key axis when
//! it runs along that axis, else the value axis. The key's number is the X coordinate and the
//! value's the Y coordinate, whichever slot the pixel came from.
SlotInversion invertPlotSlot(bool horizontal, const QPointF& pixel, const QPointF& coords,
                             const SlotFrame& frame)
{
    const Qt::Orientation wanted = horizontal ? Qt::Horizontal : Qt::Vertical;
    const double along = horizontal ? pixel.x() : pixel.y();
    if (frame.keyAxis && frame.keyAxis->orientation() == wanted)
        return { QPointF(frame.keyAxis->pixelToCoord(along), coords.y()), true };
    if (frame.valueAxis && frame.valueAxis->orientation() == wanted)
        return { QPointF(coords.x(), frame.valueAxis->pixelToCoord(along)), true };
    return { coords, false };
}

//! Inverts one slot of a position. \a coords is the pair as the slot before it left it: a plot slot
//! can write the other coordinate, and a non-plot slot reads its own from there.
SlotInversion invertSlot(QCPItemPosition::PositionType type, bool horizontal, const QPointF& pixel,
                         const QPointF& coords, const QCPItemAnchor* anchor,
                         const SlotFrame& frame)
{
    if (type == QCPItemPosition::ptPlotCoords)
        return invertPlotSlot(horizontal, pixel, coords, frame);
    const std::optional<double> number = invertScreenSlot(
        type, horizontal, horizontal ? coords.x() : coords.y(), anchor, frame);
    if (!number)
        return { coords, false };
    return { horizontal ? QPointF(*number, coords.y()) : QPointF(coords.x(), *number), true };
}

//! coordToPixel can produce NaN (e.g. a log axis with a negative value), and NaN reaching
//! QTransform or QPainter trips Qt assertions. Every resolved pixel is clamped here, once, after
//! its offset: a slot that mapped nowhere lands at the origin on every path.
QPointF clampNaN(QPointF pixel)
{
    if (qIsNaN(pixel.x()))
        pixel.rx() = 0;
    if (qIsNaN(pixel.y()))
        pixel.ry() = 0;
    return pixel;
}

} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPItemAnchor
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPItemAnchor
  \brief An anchor of an item to which positions can be attached to.

  An item (QCPItem) may have one or more anchors. Unlike QCPItemPosition, an anchor doesn't
  control anything on its item, but provides a way to tie other items via their positions to the
  anchor.

  For example, a QCPItemRect is defined by its positions \a topLeft and \a bottomRight.
  Additionally it has various anchors like \a top, \a topRight or \a bottomLeft etc. So you can
  attach the \a start (which is a QCPItemPosition) of a QCPItemLine to one of the anchors by
  calling QCPItemPosition::setParentAnchor on \a start, passing the wanted anchor of the
  QCPItemRect. This way the start of the line will now always follow the respective anchor location
  on the rect item.

  Note that QCPItemPosition derives from QCPItemAnchor, so every position can also serve as an
  anchor to other positions.

  To learn how to provide anchors in your own item subclasses, see the subclassing section of the
  QCPItem documentation.
*/

/* start documentation of inline functions */

/*! \fn virtual QCPItemPosition *QCPItemAnchor::toQCPItemPosition()

  Returns \c nullptr if this instance is merely a QCPItemAnchor, and a valid pointer of type
  QCPItemPosition* if it actually is a QCPItemPosition (which is a subclass of QCPItemAnchor).

  This safe downcast functionality could also be achieved with a dynamic_cast. However, QCustomPlot
  avoids dynamic_cast to work with projects that don't have RTTI support enabled (e.g. -fno-rtti
  flag with gcc compiler).
*/

/* end documentation of inline functions */

/*!
  Creates a new QCPItemAnchor. You shouldn't create QCPItemAnchor instances directly, even if
  you want to make a new item subclass. Use \ref QCPItem::createAnchor instead, as
  explained in the subclassing section of the QCPItem documentation.
*/
QCPItemAnchor::QCPItemAnchor(QCPItem* parentItem, const QString& name,
                             std::function<QCP::Position()> where)
        : mName(name)
        , mParentPlot(parentItem->parentPlot())
        , mParentItem(parentItem)
        , mWhere(std::move(where))
{
}

QCPItemAnchor::~QCPItemAnchor()
{
    detachChildren(true);
}

/*! \internal

  Detaches every position that is anchored here, so a child never keeps a dangling parent. With
  \a keepPixelPosition the child stays where it is on screen; without it, it moves to pixel 0.
  Detaching is done by the item that owns the anchors, before it deletes any of them, because
  resolving the pixels a child keeps reads this item's positions.
*/
void QCPItemAnchor::detachChildren(bool keepPixelPosition)
{
    const QSet<QCPItemPosition*> childrenX = mChildrenX;
    for (QCPItemPosition* child : childrenX)
    {
        // This acts back on this anchor and the child removes itself from mChildrenX.
        if (child->parentAnchorXRaw() == this)
            child->setParentAnchorX(QCPItemAnchorOps(), keepPixelPosition);
    }
    const QSet<QCPItemPosition*> childrenY = mChildrenY;
    for (QCPItemPosition* child : childrenY)
    {
        // This acts back on this anchor and the child removes itself from mChildrenY.
        if (child->parentAnchorYRaw() == this)
            child->setParentAnchorY(QCPItemAnchorOps(), keepPixelPosition);
    }
}

/*!
  Returns the final absolute pixel position of the QCPItemAnchor on the QCustomPlot surface.

  The position comes from the function the item gave at creation, resolved through the same frame
  the item's own recording replays with: a data position lands where the item draws it. An anchor
  without a function, or without a parent item, reports the origin.
*/
QPointF QCPItemAnchor::pixelPosition() const
{
    resolvePixelPosition();
    return mLastPixel;
}

void QCPItemAnchor::resolvePixelPosition() const
{
    if (!mParentItem)
    {
        qDebug() << Q_FUNC_INFO << "no parent item set";
        mLastPixel = { };
        return;
    }
    if (qcp::detail::goingAway(mParentItem)) // the item is going away, and so are its virtuals
        return;
    const QCP::Position position = mWhere ? mWhere() : QCP::Position { QCP::Pixels { } };
    const QCP::Pixels pixels = mParentItem->mCore.pixelsOf(position, mParentItem->view());
    mLastPixel = QPointF(pixels.x, pixels.y);
}

/*! \internal

  Adds \a pos to the childX list of this anchor, which keeps track of which children use this
  anchor as parent anchor for the respective coordinate. This is necessary to notify the children
  prior to destruction of the anchor.

  Note that this function does not change the parent setting in \a pos.
*/
void QCPItemAnchor::addChildX(QCPItemPosition* pos)
{
    if (!mChildrenX.contains(pos))
        mChildrenX.insert(pos);
    else
        qDebug() << Q_FUNC_INFO << "provided pos is child already"
                 << reinterpret_cast<quintptr>(pos);
}

/*! \internal

  Removes \a pos from the childX list of this anchor.

  Note that this function does not change the parent setting in \a pos.
*/
void QCPItemAnchor::removeChildX(QCPItemPosition* pos)
{
    if (!mChildrenX.remove(pos))
        qDebug() << Q_FUNC_INFO << "provided pos isn't child" << reinterpret_cast<quintptr>(pos);
}

/*! \internal

  Adds \a pos to the childY list of this anchor, which keeps track of which children use this
  anchor as parent anchor for the respective coordinate. This is necessary to notify the children
  prior to destruction of the anchor.

  Note that this function does not change the parent setting in \a pos.
*/
void QCPItemAnchor::addChildY(QCPItemPosition* pos)
{
    if (!mChildrenY.contains(pos))
        mChildrenY.insert(pos);
    else
        qDebug() << Q_FUNC_INFO << "provided pos is child already"
                 << reinterpret_cast<quintptr>(pos);
}

/*! \internal

  Removes \a pos from the childY list of this anchor.

  Note that this function does not change the parent setting in \a pos.
*/
void QCPItemAnchor::removeChildY(QCPItemPosition* pos)
{
    if (!mChildrenY.remove(pos))
        qDebug() << Q_FUNC_INFO << "provided pos isn't child" << reinterpret_cast<quintptr>(pos);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPItemPosition
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPItemPosition
  \brief Manages the position of an item.

  Every item has at least one public QCPItemPosition member pointer which provides ways to position
  the item on the QCustomPlot surface. Some items have multiple positions, for example QCPItemRect
  has two:
  \a topLeft and \a bottomRight.

  QCPItemPosition has a type (\ref PositionType) that can be set with \ref setType. This type
  defines how coordinates passed to \ref setCoords are to be interpreted, e.g. as absolute pixel
  coordinates, as plot coordinates of certain axes (\ref QCPItemPosition::setAxes), as fractions of
  the axis rect (\ref QCPItemPosition::setAxisRect), etc. For more advanced plots it is also
  possible to assign different types per X/Y coordinate of the position (see \ref setTypeX, \ref
  setTypeY). This way an item could be positioned for example at a fixed pixel distance from the
  top in the Y direction, while following a plot coordinate in the X direction.

  A QCPItemPosition may have a parent QCPItemAnchor, see \ref setParentAnchor. This way you can tie
  multiple items together. If the QCPItemPosition has a parent, its coordinates (\ref setCoords)
  are considered to be absolute pixels in the reference frame of the parent anchor, where (0, 0)
  means directly ontop of the parent anchor. For example, You could attach the \a start position of
  a QCPItemLine to the \a bottom anchor of a QCPItemText to make the starting point of the line
  always be centered under the text label, no matter where the text is moved to. For more advanced
  plots, it is possible to assign different parent anchors per X/Y coordinate of the position, see
  \ref setParentAnchorX, \ref setParentAnchorY. This way an item could follow another item in the X
  direction but stay at a fixed position in the Y direction. Or even follow item A in X, and item B
  in Y.

  Note that every QCPItemPosition inherits from QCPItemAnchor and thus can itself be used as parent
  anchor for other positions.

  To set the apparent pixel position on the QCustomPlot surface directly, use \ref setPixelPosition.
  This works no matter what type this QCPItemPosition is or what parent-child situation it is in, as
  \ref setPixelPosition transforms the coordinates appropriately, to make the position appear at the
  specified pixel values.
*/

/* start documentation of inline functions */

/*! \fn QCPItemPosition::PositionType *QCPItemPosition::type() const

  Returns the current position type.

  If different types were set for X and Y (\ref setTypeX, \ref setTypeY), this method returns the
  type of the X coordinate. In that case rather use \a typeX() and \a typeY().

  \see setType
*/

/*! \fn QCPItemAnchor *QCPItemPosition::parentAnchor() const

  Returns the current parent anchor.

  If different parent anchors were set for X and Y (\ref setParentAnchorX, \ref setParentAnchorY),
  this method returns the parent anchor of the Y coordinate. In that case rather use \a
  parentAnchorX() and \a parentAnchorY().

  \see setParentAnchor
*/

/* end documentation of inline functions */

/*!
  Creates a new QCPItemPosition. You shouldn't create QCPItemPosition instances directly, even if
  you want to make a new item subclass. Use \ref QCPItem::createPosition instead, as
  explained in the subclassing section of the QCPItem documentation.
*/
QCPItemPosition::QCPItemPosition(QCPItem* parentItem, const QString& name)
        : QCPItemAnchor(parentItem, name)
        , mPositionTypeX(ptAbsolute)
        , mPositionTypeY(ptAbsolute)
        , mKey(0)
        , mValue(0)
        , mParentAnchorX(nullptr)
        , mParentAnchorY(nullptr)
{
}

// setParentAnchor(QCPItemAnchorOps(), false) also turns a ptPlotCoords type into ptAbsolute, so only
// call it when an anchor is actually attached.
void QCPItemPosition::detachFromParent()
{
    if (mParentAnchorX || mParentAnchorY)
        setParentAnchor(QCPItemAnchorOps(), false);
}

QCPItemPosition::~QCPItemPosition()
{
    // unregister as parent at children:
    // Note: this is done in ~QCPItemAnchor again, but it's important QCPItemPosition does it
    // itself, because only then
    //       the setParentAnchor(0) call the correct QCPItemPosition::pixelPosition function instead
    //       of QCPItemAnchor::pixelPosition
    // Nothing reads these pixels after this item is gone: drop the child link without asking the
    // position to keep a pixel it cannot always represent (a frame may already be gone).
    for (QCPItemPosition* child : mChildrenX.values())
    {
        if (child->parentAnchorXRaw() == this)
            child->setParentAnchorX(QCPItemAnchorOps(), false); // the child leaves mChildrenX
    }
    for (QCPItemPosition* child : mChildrenY.values())
    {
        if (child->parentAnchorYRaw() == this)
            child->setParentAnchorY(QCPItemAnchorOps(), false); // the child leaves mChildrenY
    }
    // unregister as child in parent:
    if (mParentAnchorX)
        mParentAnchorX->removeChildX(this);
    if (mParentAnchorY)
        mParentAnchorY->removeChildY(this);
}

/* can't make this a header inline function, because QPointer breaks with forward declared types,
 * see QTBUG-29588 */
QCPAxisRectOps<QCPAxisRect> QCPItemPosition::axisRect() const
{
    return qcp::makeHandle<QCPAxisRectOps<QCPAxisRect>>(mAxisRect);
}

// A *Raw() answers liveness, like get(): a caller that needs the object it names, retired included,
// asks the handle for object() instead (see QCPHandle).

QCPAxisRect* QCPItemPosition::axisRectRaw() const
{
    return mAxisRect.get();
}

QCPCoordinateSystem* QCPItemPosition::systemRaw() const
{
    return mSystem.get();
}

QCPArea* QCPItemPosition::areaRaw() const
{
    return mArea.get();
}

//! Returns the system this position maps plot coordinates through, or null without one.
QCPHandle<QCPCoordinateSystem> QCPItemPosition::system() const
{
    return qcp::makeHandle<QCPHandle<QCPCoordinateSystem>>(mSystem);
}

//! Returns the area this position measures ratios and axis-rect pixels in.
QCPHandle<QCPArea> QCPItemPosition::area() const
{
    return qcp::makeHandle<QCPHandle<QCPArea>>(mArea);
}

void QCPItemPosition::setSystem(const QCPHandle<QCPCoordinateSystem>& system)
{
    const QCPEmissionScope scope;
    const auto read = system.read(nullptr, "the system handle is dead");
    if (read.refused())
        return;
    QCPCoordinateSystem* const frame = read.live();
    // The dying area a system belongs to is going away, and so is the item this position belongs
    // to: the position keeps the frame it has, quietly, rather than join one that is already
    // deleting what hangs on it. A detach, which names no frame, still goes through.
    if (qcp::detail::goingAwayWithArea(frame) || (frame && qcp::detail::goingAway(mParentItem)))
        return;
    if (frame)
    {
        QCP_CHECK_OR_RETURN(!mParentPlot || frame->areaRaw()->parentPlot() == mParentPlot,
                            "the system of an item position must belong to its plot");
    }
    const QCPHandle<QCPArea> previousArea = mArea;
    if (mParentItem)
        mParentItem->update();
    mSystem = frame;
    // The 2.x projection exists only on a cartesian frame: a system of the user's own maps through
    // its transform, and 2.x pixel code gets no axis to compute a rectangle with.
    const bool projections = frame && frame->kind() == QCPTransform::Kind::Cartesian;
    mKeyAxis = projections ? qobject_cast<QCPAxis*>(frame->keyAxisRaw()) : nullptr;
    mValueAxis = projections ? qobject_cast<QCPAxis*>(frame->valueAxisRaw()) : nullptr;
    // Binding a system always takes its area, even when the system is the same one: the area is a
    // fact of the frame, not a separate choice.
    if (frame)
        setArea(QCPHandle<QCPArea>(frame->areaRaw()));
    if (mParentItem)
    {
        mParentItem->noteFramesChanged();
        // The clip of an item that followed this position's area follows it to the new area; a clip
        // area chosen explicitly (another one) is kept.
        if (frame && previousArea && mParentItem->clipAreaRaw() == previousArea
            && mParentItem->clipAreaRaw() != mArea.get())
            mParentItem->setClipArea(mArea);
    }
}

bool QCPItemPosition::needsFrame() const
{
    const auto slot = [this](PositionType type)
    {
        if (type == ptPlotCoords)
            return !(liveKeyAxis() && liveValueAxis()) && mSystem;
        if (type == ptAxisRectRatio)
            return !mAxisRect && mArea && !mArea->ratioTransform().separable();
        return false;
    };
    return slot(mPositionTypeX) || slot(mPositionTypeY);
}

bool QCPItemPosition::isOfAnotherPlot(const QCPLayerable* part) const
{
    return part && mParentPlot && part->parentPlot() && part->parentPlot() != mParentPlot;
}

void QCPItemPosition::setArea(const QCPHandle<QCPArea>& area)
{
    const QCPEmissionScope scope;
    const auto read = area.read(nullptr, "the area handle is dead");
    if (read.refused())
        return;
    QCPArea* const resolved = read.live();
    // A dying item is going away: the position keeps the area it has, quietly.
    if (resolved && qcp::detail::goingAway(mParentItem))
        return;
    if (mArea.names(resolved))
        return;
    QCP_CHECK_OR_RETURN(!isOfAnotherPlot(resolved), "the area of an item position must belong to its plot");
    if (mParentItem)
        mParentItem->update();
    mArea = resolved;
    mAxisRect = qobject_cast<QCPAxisRect*>(resolved);
    if (mParentItem)
    {
        mParentItem->noteFramesChanged();
        mParentItem->followPositionsLayer();
    }
}

/*!
  Sets the type of the position. The type defines how the coordinates passed to \ref setCoords
  should be handled and how the QCPItemPosition should behave in the plot.

  The possible values for \a type can be separated in two main categories:

  \li The position is regarded as a point in plot coordinates. This corresponds to \ref ptPlotCoords
  and requires two axes that define the plot coordinate system. They can be specified with \ref
  setAxes. By default, the QCustomPlot's x- and yAxis are used.

  \li The position is fixed on the QCustomPlot surface, i.e. independent of axis ranges. This
  corresponds to all other types, i.e. \ref ptAbsolute, \ref ptViewportRatio and \ref
  ptAxisRectRatio. They differ only in the way the absolute position is described, see the
  documentation of \ref PositionType for details. For \ref ptAxisRectRatio, note that you can
  specify the axis rect with \ref setAxisRect. By default this is set to the main axis rect.

  Note that the position type \ref ptPlotCoords is only available (and sensible) when the position
  has no parent anchor (\ref setParentAnchor).

  If the type is changed, the apparent pixel position on the plot is preserved. This means
  the coordinates as retrieved with coords() and set with \ref setCoords may change in the process.

  This method sets the type for both X and Y directions. It is also possible to set different types
  for X and Y, see \ref setTypeX, \ref setTypeY.
*/
void QCPItemPosition::setType(QCPItemPosition::PositionType type)
{
    const QCPEmissionScope scope;
    // A framed position cannot retain through the per-slot setters: the first of the two calls sees
    // a mixed pair, and a mixed pair has no pixel under a frame that does not separate. Read the
    // pixel once, change both slots, place it once.
    const bool framed = needsFrame()
        || (mSystem && mSystem->kind() != QCPTransform::Kind::Cartesian) || (mArea && !mAxisRect);
    if (!framed)
    {
        setTypeX(type);
        setTypeY(type);
        return;
    }
    if (mPositionTypeX == type && mPositionTypeY == type)
        return;
    // An area the layout has not placed yet has no size to take a pixel from: the coordinates stay.
    const auto readsTheArea = [](PositionType of) { return of == ptAxisRectRatio || of == ptAxisRectAbsolute; };
    const bool retainPixelPosition = (mArea && !mArea->rect().isEmpty())
        || !(readsTheArea(type) || readsTheArea(mPositionTypeX) || readsTheArea(mPositionTypeY));
    const QPointF pixel = retainPixelPosition ? pixelPosition() : QPointF();
    if (mParentItem)
        mParentItem->update();
    mPositionTypeX = type;
    mPositionTypeY = type;
    if (retainPixelPosition)
        writePixelPosition(pixel);
    else
        setPixelOffset(QCP::PixelOffset { });
}

/*!
  This method sets the position type of the X coordinate to \a type.

  For a detailed description of what a position type is, see the documentation of \ref setType.

  \see setType, setTypeY
*/
void QCPItemPosition::setTypeX(QCPItemPosition::PositionType type)
{
    const QCPEmissionScope scope;
    if (mPositionTypeX != type)
    {
        if (mParentItem)
            mParentItem->update();
        // if switching from or to coordinate type that isn't valid (e.g. because axes or axis rect
        // were deleted), don't try to recover the pixelPosition() because it would output a qDebug
        // warning.
        bool retainPixelPosition = true;
        if ((mPositionTypeX == ptPlotCoords || type == ptPlotCoords) && !mSystem
            && (!liveKeyAxis() || !liveValueAxis()))
            retainPixelPosition = false;
        const bool areaReady = mArea && !mArea->rect().isEmpty();
        if ((mPositionTypeX == ptAxisRectRatio || type == ptAxisRectRatio
             || mPositionTypeX == ptAxisRectAbsolute || type == ptAxisRectAbsolute)
            && !areaReady)
            retainPixelPosition = false;
        // A non-separable ratio maps the two slots together: only a pair of plot coordinates or a
        // pair of ratios round-trips through it.
        if (mSystem && !mSystem->capabilities().testFlag(QCP::capRectangular)
            && !((type == ptPlotCoords && mPositionTypeY == ptPlotCoords)
                 || (type == ptAxisRectRatio && mPositionTypeY == ptAxisRectRatio)))
            retainPixelPosition = false;

        QPointF pixel;
        if (retainPixelPosition)
            pixel = pixelPosition();

        setPixelOffset(QCP::PixelOffset { }); // a type is not a QCP::DataOffset: the offset is gone
        mPositionTypeX = type;

        if (retainPixelPosition)
            writePixelPosition(pixel);
    }
}

/*!
  This method sets the position type of the Y coordinate to \a type.

  For a detailed description of what a position type is, see the documentation of \ref setType.

  \see setType, setTypeX
*/
void QCPItemPosition::setTypeY(QCPItemPosition::PositionType type)
{
    const QCPEmissionScope scope;
    if (mPositionTypeY != type)
    {
        if (mParentItem)
            mParentItem->update();
        // if switching from or to coordinate type that isn't valid (e.g. because axes or axis rect
        // were deleted), don't try to recover the pixelPosition() because it would output a qDebug
        // warning.
        bool retainPixelPosition = true;
        if ((mPositionTypeY == ptPlotCoords || type == ptPlotCoords) && !mSystem
            && (!liveKeyAxis() || !liveValueAxis()))
            retainPixelPosition = false;
        const bool areaReady = mArea && !mArea->rect().isEmpty();
        if ((mPositionTypeY == ptAxisRectRatio || type == ptAxisRectRatio
             || mPositionTypeY == ptAxisRectAbsolute || type == ptAxisRectAbsolute)
            && !areaReady)
            retainPixelPosition = false;
        // A non-separable ratio maps the two slots together: only a pair of plot coordinates or a
        // pair of ratios round-trips through it.
        if (mSystem && !mSystem->capabilities().testFlag(QCP::capRectangular)
            && !((type == ptPlotCoords && mPositionTypeX == ptPlotCoords)
                 || (type == ptAxisRectRatio && mPositionTypeX == ptAxisRectRatio)))
            retainPixelPosition = false;

        QPointF pixel;
        if (retainPixelPosition)
            pixel = pixelPosition();

        setPixelOffset(QCP::PixelOffset { }); // a type is not a QCP::DataOffset: the offset is gone
        mPositionTypeY = type;

        if (retainPixelPosition)
            writePixelPosition(pixel);
    }
}

bool QCPItemPosition::parentChainReachesThis(QCPItemAnchor* parent) const
{
    // Pixel dependency graph: a position's pixel comes from its parent anchors, a plain anchor's
    // from the positions of its item. Walking it here is what keeps pixelPosition() from recursing.
    // Both parents count after the first step: pixelPosition() asks a parent for its whole
    // position, so a cycle may switch axes on the way.
    std::vector<QCPItemAnchor*> pending { parent };
    std::vector<QCPItemAnchor*> visited;
    while (!pending.empty())
    {
        QCPItemAnchor* anchor = pending.back();
        pending.pop_back();
        if (!anchor)
            continue;
        if (anchor == this)
            return true;
        if (std::find(visited.cbegin(), visited.cend(), anchor) != visited.cend())
            continue;
        visited.push_back(anchor);
        if (QCPItemPosition* position = anchor->toQCPItemPosition())
        {
            pending.push_back(position->parentAnchorXRaw());
            pending.push_back(position->parentAnchorYRaw());
        }
        else if (QCPItem* item = anchor->mParentItem)
            for (QCPItemPosition* position : item->positionsRaw())
                pending.push_back(position);
    }
    return false;
}

/*!
  Sets the parent of this QCPItemPosition to \a parentAnchor. This means the position will now
  follow any position changes of the anchor. The local coordinate system of positions with a parent
  anchor always is absolute pixels, with (0, 0) being exactly on top of the parent anchor. (Hence
  the type shouldn't be set to \ref ptPlotCoords for positions with parent anchors.)

  if \a keepPixelPosition is true, the current pixel position of the QCPItemPosition is preserved
  during reparenting. If it's set to false, the coordinates are set to (0, 0), i.e. the position
  will be exactly on top of the parent anchor.

  To remove this QCPItemPosition from any parent anchor, set \a parentAnchor to \c {}.

  If the QCPItemPosition previously had no parent and the type is \ref ptPlotCoords, the type is
  set to \ref ptAbsolute, to keep the position in a valid state.

  This method sets the parent anchor for both X and Y directions. It is also possible to set
  different parents for X and Y, see \ref setParentAnchorX, \ref setParentAnchorY.
*/
void QCPItemPosition::setParentAnchor(const QCPItemAnchorOps& parentAnchor, bool keepPixelPosition)
{
    const QCPEmissionScope scope;
    // One check for both axes: a misused anchor is one mistake, not two.
    if (refusesParentAnchor(parentAnchor))
        return;
    setParentAnchorXUnchecked(parentAnchor.get(), keepPixelPosition);
    setParentAnchorYUnchecked(parentAnchor.get(), keepPixelPosition);
}

//! \internal The refusal every parent-anchor setter reports: a dead anchor handle, self, a cycle,
//! another plot.
bool QCPItemPosition::refusesParentAnchor(const QCPItemAnchorOps& anchor) const
{
    QCPItemAnchor* parentAnchor = anchor.get();
    if (!parentAnchor && anchor.isBoundToAnOwner())
    {
        // The owner is releasing its parts: the anchor goes with it, and a slot a held report runs
        // cannot know that. Quiet, not a refusal.
        if (!anchor.ownerIsGoingAway())
            qcp::reportMisuse(Q_FUNC_INFO, "a parent anchor that its item no longer hands out");
        return true;
    }
    // The anchor's item is going, and hands its anchors back: a child that joined now would keep
    // one past its owner's teardown. The handle form asks this too (QCPItemAnchorOps::ownerIsGoingAway).
    if (parentAnchor && qcp::detail::goingAway(parentAnchor->mParentItem))
        return true;
    if (parentAnchor == this)
    {
        qcp::reportMisuse(Q_FUNC_INFO, "an item position cannot follow itself");
        return true;
    }
    if (parentChainReachesThis(parentAnchor))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "an anchor cannot follow one of its own child anchors");
        return true;
    }
    if (!mayFollow(parentAnchor))
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "an anchor of another item is a parent anchor only on the same plot");
        return true;
    }
    return false;
}

/*!
  This method sets the parent anchor of the X coordinate to \a parentAnchor.

  For a detailed description of what a parent anchor is, see the documentation of \ref
  setParentAnchor.

  \see setParentAnchor, setParentAnchorY
*/
void QCPItemPosition::setParentAnchorX(const QCPItemAnchorOps& parentAnchor, bool keepPixelPosition)
{
    if (refusesParentAnchor(parentAnchor))
        return;
    setParentAnchorXUnchecked(parentAnchor.get(), keepPixelPosition);
}

//! \internal The X half of \ref setParentAnchor, after the refusal check.
void QCPItemPosition::setParentAnchorXUnchecked(QCPItemAnchor* parentAnchor, bool keepPixelPosition)
{
    const QCPEmissionScope scope;
    // if previously no parent set and PosType is still ptPlotCoords, set to ptAbsolute:
    if (!mParentAnchorX && mPositionTypeX == ptPlotCoords)
        setTypeX(ptAbsolute);

    // save pixel position:
    QPointF pixelP;
    if (keepPixelPosition)
        pixelP = pixelPosition();
    if (mParentAnchorX == parentAnchor)
        return;
    // unregister at current parent anchor:
    if (mParentAnchorX)
        mParentAnchorX->removeChildX(this);
    // register at new parent anchor:
    if (parentAnchor)
    {
        parentAnchor->addChildX(this);
        // The pixel a child keeps if the parent goes away before any frame or hit test resolves the
        // anchor: resolve it now, while the parent can still answer.
        parentAnchor->resolvePixelPosition();
    }
    if (mParentItem)
        mParentItem->update();
    const bool wasAnchored = mParentAnchorX || mParentAnchorY;
    mParentAnchorX = parentAnchor;
    const bool anchored = mParentAnchorX || mParentAnchorY;
    if (mParentItem && anchored != wasAnchored)
        mParentItem->noteAnchoredPosition(anchored ? 1 : -1);
    // restore pixel position under new parent:
    if (keepPixelPosition)
        writePixelPosition(pixelP);
    else
        writeCoords(0, coords().y());
}

/*!
  This method sets the parent anchor of the Y coordinate to \a parentAnchor.

  For a detailed description of what a parent anchor is, see the documentation of \ref
  setParentAnchor.

  \see setParentAnchor, setParentAnchorX
*/
void QCPItemPosition::setParentAnchorY(const QCPItemAnchorOps& parentAnchor, bool keepPixelPosition)
{
    if (refusesParentAnchor(parentAnchor))
        return;
    setParentAnchorYUnchecked(parentAnchor.get(), keepPixelPosition);
}

//! \internal The Y half of \ref setParentAnchor, after the refusal check.
void QCPItemPosition::setParentAnchorYUnchecked(QCPItemAnchor* parentAnchor, bool keepPixelPosition)
{
    const QCPEmissionScope scope;
    // if previously no parent set and PosType is still ptPlotCoords, set to ptAbsolute:
    if (!mParentAnchorY && mPositionTypeY == ptPlotCoords)
        setTypeY(ptAbsolute);

    // save pixel position:
    QPointF pixelP;
    if (keepPixelPosition)
        pixelP = pixelPosition();
    if (mParentAnchorY == parentAnchor)
        return;
    // unregister at current parent anchor:
    if (mParentAnchorY)
        mParentAnchorY->removeChildY(this);
    // register at new parent anchor:
    if (parentAnchor)
    {
        parentAnchor->addChildY(this);
        // The pixel a child keeps if the parent goes away before any frame or hit test resolves the
        // anchor: resolve it now, while the parent can still answer.
        parentAnchor->resolvePixelPosition();
    }
    if (mParentItem)
        mParentItem->update();
    const bool wasAnchored = mParentAnchorX || mParentAnchorY;
    mParentAnchorY = parentAnchor;
    const bool anchored = mParentAnchorX || mParentAnchorY;
    if (mParentItem && anchored != wasAnchored)
        mParentItem->noteAnchoredPosition(anchored ? 1 : -1);
    // restore pixel position under new parent:
    if (keepPixelPosition)
        writePixelPosition(pixelP);
    else
        writeCoords(coords().x(), 0);
}

/*!
  Sets the coordinates of this QCPItemPosition. What the coordinates mean, is defined by the type
  (\ref setType, \ref setTypeX, \ref setTypeY).

  For example, if the type is \ref ptAbsolute, \a key and \a value mean the x and y pixel position
  on the QCustomPlot surface. In that case the origin (0, 0) is in the top left corner of the
  QCustomPlot viewport. If the type is \ref ptPlotCoords, \a key and \a value mean a point in the
  plot coordinate system defined by the axes set by \ref setAxes. By default those are the first
  bottom and left axes of the area the item is placed in. See the documentation of \ref setType for
  other available coordinate types and their meaning.

  If different types were configured for X and Y (\ref setTypeX, \ref setTypeY), \a key and \a
  value must also be provided in the different coordinate systems. Here, the X type refers to \a
  key, and the Y type refers to \a value.

  \see setPixelPosition
*/
/*! \internal

  Whether this position may hang from \a parentAnchor. Within one item, always. From another item,
  only when both are on the same plot: a link made before add() would cross plots once the two items
  are placed apart, and the walk that follows a move then reaches an item of another plot, whose
  report a slot gets while a third plot's operation is open. The one queue per thread does not make
  that safe; the shared plot is what does.
*/
bool QCPItemPosition::mayFollow(const QCPItemAnchor* parentAnchor) const
{
    if (!parentAnchor || !mParentItem || parentAnchor->mParentItem == mParentItem)
        return true;
    const QCustomPlot* plot = mParentItem->parentPlot().get();
    return plot && parentAnchor->mParentItem->parentPlot().get() == plot;
}

void QCPItemPosition::setPixelOffset(const QCP::PixelOffset& offset)
{
    const QCPEmissionScope scope;
    if (offset.dx == mPixelOffset.dx && offset.dy == mPixelOffset.dy)
        return;
    mPixelOffset = offset;
    if (mParentItem)
        mParentItem->update();
}

void QCPItemPosition::writeCoords(double key, double value)
{
    const QCPEmissionScope scope;
    setPixelOffset(QCP::PixelOffset { }); // the coordinates speak for the data point alone
    if (key == mKey && value == mValue)
        return;
    if (mParentItem)
        mParentItem->update();
    const QPointF before(mKey, mValue);
    mKey = key;
    mValue = value;
    if (mParentItem && mParentItem->mPositionsSignal)
        mParentItem->positionMoved(this, before); // last: a span signals its range from there
}

void QCPItemPosition::setCoords(double key, double value)
{
    writeCoords(key, value);
}

void QCPItemPosition::assignCoords(double key, double value)
{
    mKey = key;
    mValue = value;
}

// simplify: both ask goingAwayWithArea per call, which builds the area handle and walks one
// dynamic_cast; a position is asked once or twice per draw, which is cheap at the sizes a plot
// draws. A per-frame cache is the upgrade path if a profile ever shows it.
QCPAxis* QCPItemPosition::liveKeyAxis() const { return liveAxis(keyAxisRaw()); }
QCPAxis* QCPItemPosition::liveValueAxis() const { return liveAxis(valueAxisRaw()); }

/*!
  Returns the final absolute pixel position of the QCPItemPosition on the QCustomPlot surface. It
  includes all effects of type (\ref setType) and possible parent anchors (\ref setParentAnchor).

  \see setPixelPosition
*/
QPointF QCPItemPosition::pixelPosition() const
{
    if (!mParentPlot) // an item taken out of its plot has no pixels to be at
        return QPointF();
    return clampNaN(resolvePixel());
}

QPointF QCPItemPosition::resolvePixel() const
{
    // A data/ratio pair is a key and a value, as in a recording: one function resolves both paths,
    // and the switches below would cross the slots on a vertical key axis.
    const bool dataAndRatio = (mPositionTypeX == ptPlotCoords && mPositionTypeY == ptAxisRectRatio)
        || (mPositionTypeX == ptAxisRectRatio && mPositionTypeY == ptPlotCoords);
    QCPAxisRect* const rect = mAxisRect.get(); // not axisRectRaw(): see item.h
    // An axis that left the plot maps nothing any more: a pending free keeps its pointer alive, so
    // the pair is asked here, and the slots below see what a hard delete would have left them.
    const QCPAxis* const keyAxis = liveKeyAxis();
    const QCPAxis* const valueAxis = liveValueAxis();
    if (dataAndRatio && !mParentAnchorX && !mParentAnchorY && keyAxis && valueAxis && rect)
        return qcpResolvePosition(qcpMakeFrame(keyAxis, valueAxis, rect, rect->rect()),
                                  asPosition(), false); // a position may ask before it has landed

    // An anchored pair of plot coordinates on a frame that has no axis pair is an offset in that
    // frame's data space: the anchor pixel is read back, the offset added, and the result mapped.
    // This is what 2.x does on a linear cartesian frame, and the only reading left on a skewed one.
    if (mSystem && !keyAxis && !valueAxis && mParentAnchorX && mParentAnchorY
        && mPositionTypeX == ptPlotCoords && mPositionTypeY == ptPlotCoords)
    {
        const QPointF anchorPixel(mParentAnchorX->pixelPosition().x(),
                                  mParentAnchorY->pixelPosition().y());
        const QCP::Data anchorData = mSystem->transform().inverse(anchorPixel);
        const QCP::Pixels mapped
            = mSystem->transform().map(QCP::Data { anchorData.x + mKey, anchorData.y + mValue });
        return QPointF(mapped.x, mapped.y);
    }

    // A position that is not the plain cartesian pair resolves as a whole through its frame: the
    // system maps plot coordinates, the area maps axis ratios. A cartesian position keeps the 2.x
    // per-slot path below, unchanged.
    const bool frameResolved = !mParentAnchorX && !mParentAnchorY && needsFrame();
    if (frameResolved)
    {
        QCPDrawFrame frame;
        frame.transform
            = mSystem ? mSystem->transform() : QCPTransform(keyAxis, valueAxis);
        frame.ratio = mArea ? mArea->ratioTransform() : QCPRatioTransform();
        frame.clip = mArea ? QRectF(mArea->rect()) : QRectF();
        frame.viewport = mParentPlot ? QRectF(mParentPlot->viewport()) : QRectF();
        // A pixel read never reports: a type transition asks before the position has landed.
        return qcpResolvePosition(frame, asPosition(), false);
    }

    // A position with one plot-coordinate slot is a key and a value: the X slot holds the key, the
    // Y slot the value (milestone 3, round C). On a vertical key axis the key runs along screen y
    // and the value along screen x, so each slot's number takes the screen axis of its role: a plot
    // slot through its own axis, the other slot through its own type's formula. On a horizontal key
    // axis every slot stays on the screen axis it names.
    const bool xPlot = mPositionTypeX == ptPlotCoords;
    const bool yPlot = mPositionTypeY == ptPlotCoords;
    const bool keyVertical = keyAxis && keyAxis->orientation() == Qt::Vertical;
    const bool crossing = keyVertical && xPlot != yPlot
        && !(xPlot ? mParentAnchorX : mParentAnchorY) // an anchor on the plot slot keeps its axis
        && (xPlot || (valueAxis && valueAxis->orientation() == Qt::Horizontal));

    // A slot whose axes or area went away answers 0, quietly: a taken or inert item must not report
    // on a pixel read. Drawing reports the missing frame once.
    const auto resolved = [](const std::optional<double>& value) { return value ? *value : 0.0; };

    //! A slot that is not ptPlotCoords, on \a horizontal or the vertical screen axis.
    const auto otherSlot = [this, &resolved](double coord, PositionType type, bool horizontal,
                                             const QCPItemAnchor* anchor)
    {
        // An anchor on the other slot shifts it along that same screen axis.
        const std::optional<double> shift = anchor
            ? std::optional<double>(horizontal ? anchor->pixelPosition().x()
                                               : anchor->pixelPosition().y())
            : std::nullopt;
        return resolved(
            slotAlongScreenAxis(coord, type, horizontal, *mParentPlot, mArea.get(), shift));
    };

    //! A ptPlotCoords slot on \a horizontal or the vertical screen axis.
    const auto plotSlot = [&resolved](const QCPAxis* slotAxis, const QCPAxis* otherAxis,
                                      double coord, bool horizontal)
    { return resolved(plotSlotAlongScreenAxis(slotAxis, otherAxis, coord, horizontal)); };

    QPointF result;
    if (crossing && xPlot)
    {
        result.rx() = otherSlot(mValue, mPositionTypeY, true, mParentAnchorY);
        result.ry() = plotSlot(keyAxis, nullptr, mKey, false);
    }
    else if (crossing)
    {
        result.rx() = plotSlot(valueAxis, nullptr, mValue, true);
        result.ry() = otherSlot(mKey, mPositionTypeX, false, mParentAnchorX);
    }
    else
    {
        // Each plot slot maps through its own axis: the X slot (the key) on the screen axis the
        // key runs along, the Y slot (the value) on the value axis's. With a vertical key that
        // swaps the screen axes, the same crossing the one-plot-slot branch above resolves.
        if (xPlot)
            result.rx() = plotSlot(keyVertical ? valueAxis : keyAxis, nullptr,
                                   keyVertical ? mValue : mKey, true);
        else
            result.rx() = otherSlot(mKey, mPositionTypeX, true, mParentAnchorX);
        if (yPlot)
            result.ry() = plotSlot(keyVertical ? keyAxis : valueAxis, nullptr,
                                   keyVertical ? mKey : mValue, false);
        else
            result.ry() = otherSlot(mValue, mPositionTypeY, false, mParentAnchorY);
    }

    // The offset a QCP::DataOffset added rides on top of the data point the slots placed, whatever
    // the axes did to it.
    result += QPointF(mPixelOffset.dx, mPixelOffset.dy);
    return result;
}

/*!
  When \ref setType is \ref ptPlotCoords, this function may be used to specify the axes the
  coordinates set with \ref setCoords relate to. By default they are set to the initial xAxis and
  yAxis of the QCustomPlot.
*/
void QCPItemPosition::setAxes(const QCPHandle<QCPAxis>& keyAxis,
                              const QCPHandle<QCPAxis>& valueAxis)
{
    const QCPEmissionScope scope;
    const auto keyRead = keyAxis.read(nullptr, "the axis handle is dead");
    if (keyRead.refused())
        return;
    const auto valueRead = valueAxis.read(nullptr, "the axis handle is dead");
    if (valueRead.refused())
        return;
    QCPAxis* const key = keyRead.live();
    QCPAxis* const value = valueRead.live();
    // A dying axis, or the area it draws in, makes no system: a slot a teardown runs may still hand
    // a position the pair it had, and a dying axis is already unlisted, so binding to it answers
    // quietly instead of being told the pair is not one area's.
    // The item this position belongs to is the other end: a dying one takes no axis pair either.
    if (axisIsGoingAway(key) || axisIsGoingAway(value)
        || ((key || value) && qcp::detail::goingAway(mParentItem)))
        return;
    // Both null is not a no-op: it unbinds a system whose projections are already null (a polar
    // one), and the take path relies on it.
    if (key == keyAxisRaw() && value == valueAxisRaw() && (key || value))
        return;
    QCPCoordinateSystem* resolved = nullptr;
    if (key && value)
    {
        resolved = qcp::detail::systemOfAxes(key, value);
        QCP_CHECK_OR_RETURN(resolved,
                            "the axes of an item position must be the two axes of one area");
    }
    QCP_CHECK_OR_RETURN(!isOfAnotherPlot(key) && !isOfAnotherPlot(value),
                        "the axes of an item position must belong to its plot");
    if (mParentItem)
        mParentItem->update();
    const bool projections = resolved && resolved->kind() == QCPTransform::Kind::Cartesian;
    // A system of the user's own hands no 2.x axis: its positions resolve through the frame. The
    // one-axis form (a 2.x position with a single axis) keeps the axis it names.
    mKeyAxis = resolved ? (projections ? key : nullptr) : key;
    mValueAxis = resolved ? (projections ? value : nullptr) : value;
    mSystem = resolved;
    // A resolved pair names its area, as setSystem does: a position that came from a polar system
    // must measure in the rect of the new pair, not in the old disc.
    if (resolved)
    {
        mArea = resolved->area();
        mAxisRect = qobject_cast<QCPAxisRect*>(mArea.get());
    }
    if (mParentItem)
    {
        mParentItem->noteFramesChanged();
        mParentItem->followPositionsLayer();
    }
}

/*!
  When \ref setType is \ref ptAxisRectRatio or \ref ptAxisRectAbsolute, this function may be used
  to specify the axis rect the coordinates set with \ref setCoords relate to. By default this is
  set to the main axis rect of the QCustomPlot.
*/
void QCPItemPosition::setAxisRect(const QCPHandle<QCPAxisRect>& axisRect)
{
    const auto read = axisRect.read(nullptr, "the axis rect handle is dead");
    if (read.refused())
        return;
    setArea(QCPHandle<QCPAxisRect>(read.live()));
}

/*!
  Moves the position to \a pixelPosition, keeping its space and its type: coordinates are transformed
  appropriately to make the position finally appear at those pixel values. This works no matter
  what type (\ref setType) the position is or what parent-child situation it is in.

  For a typed write that chooses the space, use \ref set with \ref QCP::Pixels.

  \see pixelPosition, set
*/
void QCPItemPosition::setPixelPosition(const QCP::Pixels& pixelPosition)
{
    writePixelPosition(QPointF(pixelPosition.x, pixelPosition.y));
}

void QCPItemPosition::writePixelPosition(const QPointF& pixelPosition)
{
    const QCPEmissionScope scope;
    // A detached position has no viewport to invert into, and its pixel reads are (0, 0) by the
    // same rule: the write is inert until the item is placed (see pixelPosition()).
    if (!mParentPlot)
        return;
    setPixelOffset(QCP::PixelOffset { }); // the pixel the caller names includes any offset
    const QPointF current = this->pixelPosition();
    if (qFuzzyCompare(current.x() + 1.0, pixelPosition.x() + 1.0)
        && qFuzzyCompare(current.y() + 1.0, pixelPosition.y() + 1.0))
        return;
    if (mParentItem)
        mParentItem->update();
    // The inverse of the anchored frame above: the pixel read back, the anchor read back, and the
    // difference stored as the offset in data space.
    if (mSystem && !liveKeyAxis() && !liveValueAxis() && mParentAnchorX && mParentAnchorY
        && mPositionTypeX == ptPlotCoords && mPositionTypeY == ptPlotCoords)
    {
        const QPointF anchorPixel(mParentAnchorX->pixelPosition().x(),
                                  mParentAnchorY->pixelPosition().y());
        const QCP::Data data = mSystem->transform().inverse(pixelPosition);
        const QCP::Data anchorData = mSystem->transform().inverse(anchorPixel);
        writeCoords(data.x - anchorData.x, data.y - anchorData.y);
        return;
    }
    // One predicate decides: a position without the 2.x projections for its slots inverts as a
    // whole through its frame. A pair the frame cannot represent is one misuse report, and the
    // position is left alone - raw pixels are never written as coordinates.
    if (!mParentAnchorX && !mParentAnchorY && needsFrame())
    {
        if (mPositionTypeX == ptPlotCoords && mPositionTypeY == ptPlotCoords && mSystem)
        {
            const QCP::Data data = mSystem->transform().inverse(pixelPosition);
            writeCoords(data.x, data.y);
            return;
        }
        if (mPositionTypeX == ptAxisRectRatio && mPositionTypeY == ptAxisRectRatio && mArea)
        {
            const QCP::AxisRatio ratio = mArea->ratioTransform().inverse(pixelPosition);
            writeCoords(ratio.x, ratio.y);
            return;
        }
        if (mPositionTypeX == ptAxisRectAbsolute && mPositionTypeY == ptAxisRectAbsolute && mArea)
        {
            const QRect rect = mArea->rect();
            writeCoords(pixelPosition.x() - rect.left(), pixelPosition.y() - rect.top());
            return;
        }
        qcp::reportMisuse(Q_FUNC_INFO,
                          "the frame of an item position cannot represent this pair of types");
        return;
    }
    // A frame without the 2.x axis pair can place only the anchored pair above. Everything else
    // (a one-sided anchor while a child detaches, say) is inert: a pixel write is not reported.
    if (mSystem && !liveKeyAxis() && !liveValueAxis()
        && (mPositionTypeX == ptPlotCoords || mPositionTypeY == ptPlotCoords))
        return;
    const SlotFrame frame { liveKeyAxis(), liveValueAxis(), mArea ? mArea->rect() : QRect(),
                            mParentPlot->viewport() };
    const SlotInversion x
        = invertSlot(mPositionTypeX, true, pixelPosition, pixelPosition, mParentAnchorX, frame);
    const SlotInversion y
        = invertSlot(mPositionTypeY, false, pixelPosition, x.coords, mParentAnchorY, frame);
    if (!x.resolved || !y.resolved)
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "an item position cannot be placed: it needs its axes or its area");
        return; // the coordinates stay as they were
    }
    writeCoords(y.coords.x(), y.coords.y());
}

/*! \internal

  Writes the position in one of the typed spaces of coords.h. Each branch is an ordering of the 2.x
  setters, because leaving a parent anchor or a plot-coord type behind would silently combine with
  the new numbers. An AnchorOffset whose anchor refuses the link (a cycle) leaves the position
  untouched and says so: setParentAnchorX/Y report the refusal, and this says what was done with it.
*/
void QCPItemPosition::set(const QCP::Position& position)
{
    const QCPEmissionScope scope;
    if (const auto* data = std::get_if<QCP::Data>(&position))
    {
        detachFromParent();
        setType(ptPlotCoords);
        writeCoords(data->x, data->y);
    }
    else if (const auto* pixels = std::get_if<QCP::Pixels>(&position))
    {
        detachFromParent();
        setType(ptAbsolute);
        writeCoords(pixels->x, pixels->y);
    }
    else if (const auto* ratio = std::get_if<QCP::AxisRatio>(&position))
    {
        detachFromParent();
        setType(ptAxisRectRatio);
        writeCoords(ratio->x, ratio->y);
    }
    else if (const auto* viewport = std::get_if<QCP::ViewportRatio>(&position))
    {
        detachFromParent();
        setType(ptViewportRatio);
        writeCoords(viewport->x, viewport->y);
    }
    else if (const auto* anchored = std::get_if<QCP::AnchorOffset>(&position))
    {
        if (!anchored->anchor)
        {
            setType(ptAbsolute);
            detachFromParent();
            writeCoords(anchored->offset.dx, anchored->offset.dy);
            return;
        }
        // Attach first: a refused anchor (a cycle, this position, one whose item is gone) must
        // leave the position untouched. Then the offset is pixels, whatever the old type (a ratio
        // type would scale it by the rect).
        const QCPItemAnchorOps anchor(*anchored->anchor);
        setParentAnchor(anchor, false);
        if (!anchor || parentAnchor() != anchor)
        {
            qDebug() << Q_FUNC_INFO << "the anchor was refused, so the position is left as it was";
            return;
        }
        setType(ptAbsolute);
        writeCoords(anchored->offset.dx, anchored->offset.dy);
    }
    else if (const auto* offset = std::get_if<QCP::DataOffset>(&position))
    {
        // The slots hold a data point: the pixel offset rides beside them in mPixelOffset, so the
        // position follows the data on a pan and keeps the offset (the callout target).
        detachFromParent();
        setType(ptPlotCoords);
        writeCoords(offset->at.x, offset->at.y);
        setPixelOffset(offset->offset);
    }
    else if (const auto* offset = std::get_if<QCP::RatioOffset>(&position))
    {
        // The slots hold an axis-rect corner: the pixel offset rides beside them in mPixelOffset, so
        // the position follows the area and keeps the offset.
        detachFromParent();
        setType(ptAxisRectRatio);
        writeCoords(offset->at.x, offset->at.y);
        setPixelOffset(offset->offset);
    }
    else if (const auto* mixed = std::get_if<QCP::DataXRatioY>(&position))
    {
        detachFromParent();
        setTypeX(ptPlotCoords);
        setTypeY(ptAxisRectRatio);
        writeCoords(mixed->x, mixed->y);
    }
    else if (const auto* mixed = std::get_if<QCP::RatioXDataY>(&position))
    {
        detachFromParent();
        setTypeX(ptAxisRectRatio);
        setTypeY(ptPlotCoords);
        writeCoords(mixed->x, mixed->y);
    }
}

/*! \internal

  Reads the position back in the space it was written in. The variant models data, pixels, an
  axis-rect fraction, a viewport fraction, an anchor offset, a data point with a pixel offset on it,
  an axis-rect corner with a pixel offset on it, and the two half-data, half-ratio spaces; every
  other 2.x combination (ptAxisRectAbsolute, an anchor on one axis only, an anchored data or ratio
  type) comes back as the pixels the position has now, and \a snapshot says so: those pixels are
  this frame's, and nothing in a recording that holds them moves them.
*/
QCP::Position QCPItemPosition::asPosition(bool* snapshot) const
{
    if (snapshot)
        *snapshot = false;
    const bool anchored = mParentAnchorX != nullptr || mParentAnchorY != nullptr;
    if (mPositionTypeX == ptAbsolute && mPositionTypeY == ptAbsolute
        && mParentAnchorX == mParentAnchorY)
    {
        if (anchored)
            return QCP::AnchorOffset { std::make_shared<const QCP::AnchorHandle>(anchorHandle(mParentAnchorX)),
                                       QCP::PixelOffset { mKey, mValue } };
        return QCP::Pixels { mKey, mValue };
    }
    if (!anchored)
    {
        if (mPositionTypeX == ptPlotCoords && mPositionTypeY == ptPlotCoords)
        {
            if (mPixelOffset.dx != 0 || mPixelOffset.dy != 0)
                return QCP::DataOffset { QCP::Data { mKey, mValue }, mPixelOffset };
            return QCP::Data { mKey, mValue };
        }
        if (mPositionTypeX == ptAxisRectRatio && mPositionTypeY == ptAxisRectRatio)
        {
            if (mPixelOffset.dx != 0 || mPixelOffset.dy != 0)
                return QCP::RatioOffset { QCP::AxisRatio { mKey, mValue }, mPixelOffset };
            return QCP::AxisRatio { mKey, mValue };
        }
        if (mPositionTypeX == ptViewportRatio && mPositionTypeY == ptViewportRatio)
            return QCP::ViewportRatio { mKey, mValue };
        if (mPositionTypeX == ptPlotCoords && mPositionTypeY == ptAxisRectRatio)
            return QCP::DataXRatioY { mKey, mValue };
        if (mPositionTypeX == ptAxisRectRatio && mPositionTypeY == ptPlotCoords)
            return QCP::RatioXDataY { mKey, mValue };
    }
    if (snapshot)
        *snapshot = true;
    const QPointF pixels = pixelPosition();
    return QCP::Pixels { pixels.x(), pixels.y() };
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPItem
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPItem
  \brief The abstract base class for all items in a plot.

  In QCustomPlot, items are supplemental graphical elements that are neither plottables
  (QCPPlottable) nor axes (QCPAxis). While plottables are always tied to two axes and thus
  plot coordinates, items can also be placed in absolute coordinates independent of any axes. Each
  specific item has at least one QCPItemPosition member which controls the positioning. Some items
  are defined by more than one coordinate and thus have two or more QCPItemPosition members (For
  example, QCPItemRect has \a topLeft and \a bottomRight).

  This abstract base class defines a very basic interface like visibility and clipping. Since this
  class is abstract, it can't be instantiated. Use one of the subclasses or create a subclass
  yourself to create new items.

  Items default to the "annotations" layer, above the data, whatever the current layer is (see
  \ref QCPLayerable::setLayer to move one elsewhere).

  The built-in items are:
  <table>
  <tr><td>QCPItemLine</td><td>A line defined by a start and an end point. May have different ending
  styles on each side (e.g. arrows).</td></tr> <tr><td>QCPItemStraightLine</td><td>A straight line
  defined by a start and a direction point. Unlike QCPItemLine, the straight line is infinitely long
  and has no endings.</td></tr> <tr><td>QCPItemCurve</td><td>A curve defined by start, end and two
  intermediate control points. May have different ending styles on each side (e.g.
  arrows).</td></tr> <tr><td>QCPItemRect</td><td>A rectangle</td></tr>
  <tr><td>QCPItemEllipse</td><td>An ellipse</td></tr>
  <tr><td>QCPItemPixmap</td><td>An arbitrary pixmap</td></tr>
  <tr><td>QCPItemText</td><td>A text label</td></tr>
  <tr><td>QCPItemBracket</td><td>A bracket which may be used to reference/highlight certain parts in
  the plot.</td></tr> <tr><td>QCPItemTracer</td><td>An item that can be attached to a QCPGraph and
  sticks to its data points, given a key coordinate.</td></tr>
  </table>

  \section items-clipping Clipping

  Items are by default clipped to the main axis rect (they are only visible inside the axis rect).
  To make an item visible outside that axis rect, disable clipping via \ref setClipToAxisRect
  "setClipToAxisRect(false)".

  On the other hand if you want the item to be clipped to a different axis rect, specify it via
  \ref setClipAxisRect. This clipAxisRect property of an item is only used for clipping behaviour,
  and in principle is independent of the coordinate axes the item might be tied to via its position
  members (\ref QCPItemPosition::setAxes). However, it is common that the axis rect for clipping
  also contains the axes used for the item positions.

  \section items-using Using items

  First you instantiate the item you want to use and add it to the plot:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpitemline-creation-1
  by default, the positions of the item are bound to the first bottom and left axes of the area it
  was added to. So we can just set the plot coordinates where the line should start/end:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpitemline-creation-2
  If we don't want the line to be positioned in plot coordinates but a different coordinate system,
  e.g. absolute pixel positions on the QCustomPlot surface, we need to change the position type like
  this:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpitemline-creation-3
  Then we can set the coordinates, this time in pixels:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpitemline-creation-4
  and make the line visible on the entire QCustomPlot, by disabling clipping to the axis rect:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpitemline-creation-5

  For more advanced plots, it is even possible to set different types and parent anchors per X/Y
  coordinate of an item position, using for example \ref QCPItemPosition::setTypeX or \ref
  QCPItemPosition::setParentAnchorX. For details, see the documentation of \ref QCPItemPosition.

  \section items-subclassing Creating own items

  To create an own item, you implement a subclass of QCPItem. These are the pure
  virtual functions, you must implement:
  \li \ref selectTest
  \li \ref draw

  See the documentation of those functions for what they need to do.

  \subsection items-positioning Allowing the item to be positioned

  As mentioned, item positions are represented by QCPItemPosition members. Let's assume the new item
  shall have only one point as its position (as opposed to two like a rect or multiple like a
  polygon). You then add a public member of type QCPItemPosition like so:

  \code QCPItemPosition * const myPosition;\endcode

  the const makes sure the pointer itself can't be modified from the user of your new item (the
  QCPItemPosition instance it points to, can be modified, of course). The initialization of this
  pointer is made easy with the \ref createPosition function. Just assign the return value of this
  function to each QCPItemPosition in the constructor of your item. \ref createPosition takes a
  string which is the name of the position, typically this is identical to the variable name. For
  example, the constructor of QCPItemExample could look like this:

  \code
  QCPItemExample::QCPItemExample() :
    QCPItem(),
    myPosition(createPosition("myPosition"))
  {
    // other constructor code
  }
  \endcode

  \subsection items-drawing The draw function

  To give your item a visual representation, reimplement the \ref draw function and use the passed
  QCPPainter to draw the item. You can retrieve the item position in pixel coordinates from the
  position member(s) via \ref QCPItemPosition::pixelPosition.

  To optimize performance you should calculate a bounding rect first (don't forget to take the pen
  width into account), check whether it intersects the \ref clipRect, and only draw the item at all
  if this is the case.

  \subsection items-selection The selectTest function

  Your implementation of the \ref selectTest function may use the helpers \ref
  QCPVector2D::distanceSquaredToLine and \ref rectDistance. With these, the implementation of the
  selection test becomes significantly simpler for most items. See the documentation of \ref
  selectTest for what the function parameters mean and what the function should return.

  \subsection anchors Providing anchors

  Providing anchors (QCPItemAnchor) starts off like adding a position. First you create a public
  member, e.g.

  \code QCPItemAnchor * const bottom;\endcode

  and create it in the constructor with the \ref createAnchor function, giving it a name and a
  function that says where the anchor sits, in whatever terms your item knows it (a data position
  for a point of the data, a position plus a pixel offset for the corner of a box you draw around
  it, a ratio of the item's area). The anchor resolves that function through the frame your
  recording replays with, so it lands where the item draws, and it can read members you only set
  later because nothing calls it until someone asks for its pixel position.

  In essence the QCPItemAnchor is merely an intermediary that itself asks your item's anchor
  function for the pixel position when anything attached to the anchor needs to know the
  coordinates.
*/

/*! \fn void QCPItem::clipToAxisRectChanged(bool clipToAxisRect)

  This signal is emitted when \ref clipToAxisRect changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItem::clipAxisRectChanged(QCPAxisRect* clipAxisRect)

  This signal is emitted when \ref clipAxisRect changes, after the plot delivers its deferred
  signals.
*/

/* start of documentation of inline functions */

/*! \fn QList<QCPItemPositionOps> QCPItem::positions() const

  Returns all positions of the item in a list, as handles of the item.

  \see anchors, position
*/

/*! \fn QList<QCPItemAnchorOps> QCPItem::anchors() const

  Returns all anchors of the item in a list. Note that since a position (QCPItemPosition) is always
  also an anchor, the list will also contain the positions of this item.

  \see positions, anchor
*/

/* end of documentation of inline functions */
/* start documentation of pure virtual functions */

/*! \fn void QCPItem::draw(QCPPainter *painter)
  \internal

  Draws this item with the provided \a painter.

  The cliprect of the provided painter is set to the rect returned by \ref clipRect before this
  function is called. The clipRect depends on the clipping settings defined by \ref
  setClipToAxisRect and \ref setClipAxisRect.
*/

/* end documentation of pure virtual functions */
/* start documentation of signals */

/*! \fn void QCPItem::selectionChanged()
  This signal is emitted when the selection state of this item has changed, either by user
  interaction or by a direct call to \ref setSelected. The slot reads \ref selected.
*/

/*! \fn void QCPItem::selectableChanged()
  This signal is emitted when the selectability of this item has changed. The slot reads
  \ref selectable.
*/

/* end documentation of signals */

/*! \fn void QCPItem::clipAreaChanged(QCPArea* clipArea)

  This signal is emitted when \ref clipArea changes, after the plot delivers its deferred
  signals.
*/

/*!
  Base class constructor which initializes base class members. An item is built without a plot: its
  positions and anchors belong to it alone until QCustomPlot::add<T>() or QCPAxisRect::add<T>()
  places it and binds them to the area it lands in.
*/
QCPItem::QCPItem()
        : QCPLayerable(nullptr), mClipToAxisRect(true), mSelectable(true), mSelected(false)
{
    // An item is clipped to the area it lands in (adopt()); a caller that wants it to draw over the
    // axis margins turns the flag off, before or after placing it, and keeps that choice.
}

QCPItem::~QCPItem()
{
    // Before any of them goes away: resolving the pixels a child keeps reads our positions, which
    // only these anchor functions can still do - the item's own virtuals are gone by now. From here
    // a part handle on the item answers nothing, while the item's other state still reads normally.
    beginTeardown(this);
    beginPartsFreed<QCPItem>();
    // The followers' reports (and a span's range) are held while the anchors let go. A removal
    // through the library holds them past the delete; a plain delete gets them as this scope
    // closes, the destructor's last statement, so a slot that deletes the plot, another follower or
    // this item again finds nothing of this item's state to trip on.
    leavePlot();
    const QCPEmissionScope deliverOnceReleased;
    releaseAnchors();
}

/*! \internal

  Takes the dying item out of everything its plot keeps: the item list and the layer. The QObject
  parent is already gone - beginTeardown() cleared it as the destructor's first line, so a slot that
  deletes the plot cannot free this item a second time. From then on the item answers to no plot.
*/
void QCPItem::leavePlot()
{
    if (mRegisteredPlot)
        mRegisteredPlot->itemDestroyed(this);
    mRegisteredPlot.clear();
    leaveLayerSilently();
    mParentPlot = nullptr;
}

/*! \internal

  Detaches every position that follows one of this item's anchors, then deletes the anchors and the
  positions. Every position is also an anchor, so mAnchors owns them all.
*/
void QCPItem::releaseAnchors()
{
    for (QCPItemAnchor* anchor : std::as_const(mAnchors))
        anchor->detachChildren(true);
    mPositions.clear();
    qDeleteAll(std::exchange(mAnchors, { }));
}

/* can't make this a header inline function, because QPointer breaks with forward declared types,
 * see QTBUG-29588 */
void QCPItem::noteFramesChanged()
{
    if (QCPLayer* itemLayer = layer())
        itemLayer->invalidateItemFrames();
}

/*! \internal

  The item draws on the data layer of the inset its first position that names an area measures in,
  above the inset's opaque background, and on the plot's default layers when it leaves one.
*/
void QCPItem::followPositionsLayer()
{
    if (!mParentPlot)
        return;
    for (QCPItemPosition* position : mPositions)
        if (QCPArea* area = position->areaRaw())
        {
            mParentPlot->followAreaLayer(this, area);
            return;
        }
    mParentPlot->followAreaLayer(this, nullptr);
}

QCPAxisRectOps<QCPAxisRect> QCPItem::clipAxisRect() const
{
    return QCPAxisRectOps<QCPAxisRect>(clipAxisRectRaw());
}

QCPAxisRect* QCPItem::clipAxisRectRaw() const
{
    return qobject_cast<QCPAxisRect*>(mClipArea.get());
}

QCPArea* QCPItem::clipAreaRaw() const
{
    return mClipArea.get();
}

//! Returns the area this item is clipped to, or null when it clips to nothing but the viewport.
QCPHandle<QCPArea> QCPItem::clipArea() const
{
    return qcp::makeHandle<QCPHandle<QCPArea>>(mClipArea);
}

/*!
  Replays the recording into \a painter. Every item records: what an item draws, it records in
  draw(QCPDrawContext&), and this is the one place the recording reaches a painter.
*/
void QCPItem::draw(QCPPainter* painter)
{
    mCore.paint(*this, *painter, view());
}

//! What the core reads from this item this frame.
QCPDrawnView QCPItem::view() const
{
    return qcpDrawnViewOf(*this, clipRect());
}

namespace
{
QCP::Pixels mousePixels(const QMouseEvent* event)
{
    const QPoint position = event->pos();
    return QCP::Pixels { double(position.x()), double(position.y()) };
}

void copyAccepted(QMouseEvent* event, const QCPMouseEvent& mouse)
{
    if (mouse.isAccepted())
        event->accept();
    else
        event->ignore();
}
} // namespace

/*! \internal

  Offers a press to the item through QCPMouseEvent, and keeps what the drag needs: the position of
  this event and the part the press hit. An item that accepts the press gets every move and the
  release, wherever the mouse goes; one that ignores it leaves the press to whoever is under it.
*/
void QCPItem::mousePressEvent(QMouseEvent* event, const QVariant& details)
{
    const QPointer<QCPItem> alive(this);
    const QCP::Pixels pixels = mousePixels(event);
    mMouseLastPixels = pixels;
    mMousePressPart = qcpHitPart(details);
    mMousePressDetails = details;
    QCPMouseEvent mouse(this, event, pixels, pixels, mMousePressPart, details);
    mousePressEvent(&mouse);
    if (!alive)
        return; // the handler deleted the item, and the drag with it
    copyAccepted(event, mouse);
}

/*! \internal

  A move of a drag the item accepted. The part is the press's: what the mouse passes over during a
  drag changes nothing. \a startPos is the plot's press position, kept for the 2.x signature.

  lastPixels() is the previous event of the drag (the press for the first move), not the press: a
  handler that moves something must anchor it to the pixels it saw at the press, so that several
  moves land on the whole offset and not on the last step.
*/
void QCPItem::mouseMoveEvent(QMouseEvent* event, [[maybe_unused]] const QPointF& startPos)
{
    const QPointer<QCPItem> alive(this);
    const QCP::Pixels pixels = mousePixels(event);
    QCPMouseEvent mouse(this, event, pixels, mMouseLastPixels, mMousePressPart, mMousePressDetails);
    mouseMoveEvent(&mouse);
    if (!alive)
        return;
    mMouseLastPixels = pixels;
    copyAccepted(event, mouse);
}

/*! \internal

  The end of a drag, sent wherever the mouse is. The press state is cleared afterwards: the next
  press names a new part.
*/
void QCPItem::mouseReleaseEvent(QMouseEvent* event, [[maybe_unused]] const QPointF& startPos)
{
    const QPointer<QCPItem> alive(this);
    const QCP::Pixels pixels = mousePixels(event);
    QCPMouseEvent mouse(this, event, pixels, mMouseLastPixels, mMousePressPart, mMousePressDetails);
    mouseReleaseEvent(&mouse);
    if (!alive)
        return;
    mMouseLastPixels = pixels;
    mMousePressPart = -1;
    mMousePressDetails.clear();
    copyAccepted(event, mouse);
}

/*! \internal

  A double click, offered as a press would be. An item that accepts it becomes the drag's grabber,
  so it records the press state as the press handler does: the moves that follow keep the part the
  double click hit and step from this position.
*/
void QCPItem::mouseDoubleClickEvent(QMouseEvent* event, const QVariant& details)
{
    const QPointer<QCPItem> alive(this);
    const QCP::Pixels pixels = mousePixels(event);
    mMouseLastPixels = pixels;
    mMousePressPart = qcpHitPart(details);
    mMousePressDetails = details;
    QCPMouseEvent mouse(this, event, pixels, pixels, mMousePressPart, details);
    mouseDoubleClickEvent(&mouse);
    if (!alive)
        return;
    copyAccepted(event, mouse);
}

//! The default mouse handlers: an item that does not want the event ignores it.
void QCPItem::mousePressEvent(QCPMouseEvent* event)
{
    event->ignore();
}

void QCPItem::mouseMoveEvent(QCPMouseEvent* event)
{
    event->ignore();
}

void QCPItem::mouseReleaseEvent(QCPMouseEvent* event)
{
    event->ignore();
}

void QCPItem::mouseDoubleClickEvent(QCPMouseEvent* event)
{
    event->ignore();
}

//! What the recording occupies in data coordinates.
std::optional<QCPDataBox> QCPItem::drawnDataRange() const
{
    return mCore.dataRange(*this, view());
}

//! The pixel distance from \a at to the recording, or none when it missed.
std::optional<double> QCPItem::hitTest(QCP::Pixels at, QVariant* details) const
{
    return mCore.hitTest(*this, at, details, view());
}

/*!
  The items this one hangs from, through its positions' parent anchors: their content generation and
  everything they in turn depend on, hashed in order. The anchor chain is acyclic (setParentAnchor
  refuses one that closes a loop), so this walk terminates; a self anchor is skipped all the same.
*/
quint64 QCPItem::dependencyRevision() const
{
    // Most items hang from nothing: no walk, no hash, in the answer every frame asks of every item.
    if (!mAnchoredPositions)
        return 0;
    quint64 revision = 0;
    for (const QCPItemPosition* position : mPositions)
        for (const QCPItemAnchor* anchor :
             { position->parentAnchorXRaw(), position->parentAnchorYRaw() })
        {
            const QCPItem* parent = anchor ? anchor->mParentItem : nullptr;
            if (!parent || qcp::detail::goingAway(parent) || parent == this)
                continue;
            revision = qHashMulti(revision, quint64(parent->mCore.generation()),
                                  parent->dependencyRevision());
        }
    return revision;
}

//! The click path: the distance to the recording, or -1 when the click misses it.
double QCPItem::selectTest(const QPointF& pos, bool onlySelectable, QVariant* details) const
{
    // Hit and paint agree on the clip: a click outside the shape the item is clipped to cannot hit
    // what is not drawn there.
    if (mClipToAxisRect && mClipArea)
    {
        const bool inside = mClipArea->clipsToPath() ? mClipArea->clipPath().contains(pos)
                                                     : QRectF(mClipArea->rect()).contains(pos);
        if (!inside)
            return -1.0;
    }
    return mCore.selectTest(*this, pos, onlySelectable, details, view());
}

/*!
  \internal
  The recording's box, for the layer's spatial index. An item that does not record keeps the
  positions-based answer of its subclass; this default is none.
*/
std::optional<QCPItemExtent> QCPItem::indexExtent() const
{
    // A subclass that draws through positions overrides this; one that records gets the index box
    // of its recording. An item that records nothing answers none, exactly as the default did.
    return mCore.dataExtent(*this, view());
}

/*!
  The data box this item's recording covers, in the axes it measures in.

  Left is the lower key and top the lower value, with a positive width and height whatever the
  axes' directions. The answer is empty when the recording holds no data position: an item drawn
  in pixels or ratios alone has no data box, and neither has one that has not recorded.
*/
QRectF QCPItem::dataRect() const
{
    const std::optional<QCPDataBox> data = mCore.dataRange(*this, view(), false);
    if (!data)
        return { };
    const QCPDataBox& box = *data;
    if (!std::isfinite(box.keyLower) || !std::isfinite(box.keyUpper)
        || !std::isfinite(box.valueLower) || !std::isfinite(box.valueUpper))
        return { };
    const QPointF corner(std::min(box.keyLower, box.keyUpper),
                         std::min(box.valueLower, box.valueUpper));
    const QPointF opposite(std::max(box.keyLower, box.keyUpper),
                           std::max(box.valueLower, box.valueUpper));
    return QRectF(corner, opposite);
}

/*!
  Sets whether the item shall be clipped to an axis rect or whether it shall be visible on the
  entire QCustomPlot. The axis rect can be set with \ref setClipAxisRect.

  \see setClipAxisRect
*/
void QCPItem::setClipToAxisRect(bool clip)
{
    const QCPEmissionScope scope;
    if (mClipToAxisRect == clip)
        return;
    update();
    mClipToAxisRect = clip;
    if (mClipToAxisRect)
        setParentLayerable(mClipArea.get());
    qcpEmit(this, mParentPlot, &QCPItem::clipToAxisRectChanged, clipToAxisRect());
}

/*!
  Sets the clip axis rect. It defines the rect that will be used to clip the item when \ref
  setClipToAxisRect is set to true.

  \see setClipToAxisRect
*/
void QCPItem::setClipAxisRect(const QCPHandle<QCPAxisRect>& rect)
{
    setClipArea(rect); // emits clipAxisRectChanged when the rect moves
}

void QCPItem::setClipAxisRectRaw(QCPAxisRect* rect)
{
    setClipAxisRect(QCPHandle<QCPAxisRect>(rect));
}

void QCPItem::setClipAreaRaw(QCPArea* area)
{
    setClipArea(QCPHandle<QCPArea>(area));
}

void QCPItem::setClipArea(const QCPHandle<QCPArea>& area)
{
    const auto read = area.read(nullptr, "the clip area handle is dead");
    if (read.refused())
        return;
    QCPArea* const resolved = read.live();
    // A dying item is going away: the item keeps the clip it has, quietly.
    if (resolved && qcp::detail::goingAway(this))
        return;
    if (mClipArea.names(resolved))
        return;
    // Two signals: a slot of the first may delete the item.
    const QCPEmissionScope scope;
    const QCPAxisRect* rectBefore = clipAxisRectRaw();
    update();
    mClipArea = resolved;
    if (mClipToAxisRect)
        setParentLayerable(mClipArea.get());
    noteFramesChanged();
    // clipAxisRect is the clip area when that is an axis rect.
    qcpEmit(this, mParentPlot, &QCPItem::clipAreaChanged, mClipArea.get());
    if (clipAxisRectRaw() != rectBefore)
        qcpEmit(this, mParentPlot, &QCPItem::clipAxisRectChanged, clipAxisRectRaw());
}

/*!
  Sets whether the user can (de-)select this item by clicking on the QCustomPlot surface.
  (When \ref QCustomPlot::setInteractions contains QCustomPlot::iSelectItems.)

  However, even when \a selectable was set to \ref QCP::stNone, it is possible to set the selection
  manually, by calling \ref setSelected.

  An item is either wholly selectable or not at all, so any other \ref QCP::SelectionType is
  refused through the misuse channel.

  \see QCustomPlot::setInteractions, setSelected
*/
void QCPItem::setSelectable(QCP::SelectionType selectable)
{
    const QCPEmissionScope scope;
    QCP_CHECK_OR_RETURN(selectable == QCP::stNone || selectable == QCP::stWhole,
                        "an item is either stNone or stWhole selectable");
    const bool selectableWhole = selectable == QCP::stWhole;
    if (mSelectable != selectableWhole)
    {
        mSelectable = selectableWhole;
        qcpEmit(this, mParentPlot, &QCPItem::selectableChanged);
    }
}

/*!
  Sets whether this item is selected or not. When selected, it might use a different visual
  appearance (e.g. pen and brush), this depends on the specific item though.

  The entire selection mechanism for items is handled automatically when \ref
  QCustomPlot::setInteractions contains QCustomPlot::iSelectItems. You only need to call this
  function when you wish to change the selection state manually.

  This function can change the selection state even when \ref setSelectable was set to false.

  emits the \ref selectionChanged signal when \a selected is different from the previous selection
  state.

  \see setSelectable, selectTest
*/
void QCPItem::setSelected(bool selected)
{
    const QCPEmissionScope scope;
    if (mSelected == selected)
        return;
    update();
    mSelected = selected;
    qcpEmit(this, mParentPlot, &QCPItem::selectionChanged);
}

/*!
  Returns the QCPItemPosition with the specified \a name. If this item doesn't have a position by
  that name, returns an empty handle whose owner is still this item.

  This function provides an alternative way to access item positions. Normally, you access
  positions direcly by their member pointers (which typically have the same variable name as \a
  name).

  \see positions, anchor
*/
QCPItemPositionOps QCPItem::position(const QString& name) const
{
    for (QCPItemPosition* position : mPositions)
        if (position->name() == name)
            return QCPItemPositionOps(const_cast<QCPItem*>(this), position);
    qDebug() << Q_FUNC_INFO << "position with name not found:" << name;
    return QCPItemPositionOps(const_cast<QCPItem*>(this), static_cast<QCPItemPosition*>(nullptr));
}

/*!
  Returns the QCPItemAnchor with the specified \a name. If this item doesn't have an anchor by
  that name, returns an empty handle whose owner is still this item.

  This function provides an alternative way to access item anchors. Normally, you access
  anchors direcly by their member pointers (which typically have the same variable name as \a
  name).

  \see anchors, position
*/
QCPItemAnchorOps QCPItem::anchor(const QString& name) const
{
    for (QCPItemAnchor* anchor : mAnchors)
        if (anchor->name() == name)
            return QCPItemAnchorOps(const_cast<QCPItem*>(this), anchor);
    qDebug() << Q_FUNC_INFO << "anchor with name not found:" << name;
    return QCPItemAnchorOps(const_cast<QCPItem*>(this), static_cast<QCPItemAnchor*>(nullptr));
}

QCPItemPositionOps QCPItem::firstPosition() const
{
    return QCPItemPositionOps(const_cast<QCPItem*>(this), mPositions.value(0));
}

QList<QCPItemPositionOps> QCPItem::positions() const
{
    QList<QCPItemPositionOps> result;
    result.reserve(mPositions.size());
    for (QCPItemPosition* position : mPositions)
        result.append(QCPItemPositionOps(const_cast<QCPItem*>(this), position));
    return result;
}

QList<QCPItemAnchorOps> QCPItem::anchors() const
{
    QList<QCPItemAnchorOps> result;
    result.reserve(mAnchors.size());
    for (QCPItemAnchor* anchor : mAnchors)
        result.append(QCPItemAnchorOps(const_cast<QCPItem*>(this), anchor));
    return result;
}

QCPItemAnchorOps QCPItemPosition::parentAnchor() const
{
    return parentAnchorX();
}

QCPItemAnchorOps QCPItemPosition::parentAnchorX() const
{
    return anchorHandle(parentAnchorXRaw());
}

QCPItemAnchorOps QCPItemPosition::parentAnchorY() const
{
    return anchorHandle(parentAnchorYRaw());
}

QCPItemAnchorOps QCPItemPosition::anchorHandle(QCPItemAnchor* anchor) const
{
    return anchor ? QCPItemAnchorOps(anchor->mParentItem, anchor) : QCPItemAnchorOps();
}

QCPAxisRectOps<QCPAxisRect> QCPItemPositionOps::axisRect() const
{
    return this->read(QCPAxisRectOps<QCPAxisRect>(),
                      [](const QCPItemPosition& position) { return position.axisRect(); });
}

QCPItemAnchorOps QCPItemPositionOps::parentAnchorX() const
{
    return this->read(QCPItemAnchorOps(),
                      [](const QCPItemPosition& position) { return position.parentAnchorX(); });
}

QCPItemAnchorOps QCPItemPositionOps::parentAnchorY() const
{
    return this->read(QCPItemAnchorOps(),
                      [](const QCPItemPosition& position) { return position.parentAnchorY(); });
}

/*!
  Returns whether this item has an anchor with the specified \a name.

  Note that you can check for positions with this function, too. This is because every position is
  also an anchor (QCPItemPosition inherits from QCPItemAnchor).

  \see anchor, position
*/
bool QCPItem::hasAnchor(const QString& name) const
{
    for (QCPItemAnchor* anchor : mAnchors)
    {
        if (anchor->name() == name)
            return true;
    }
    return false;
}

/*! \internal

  Returns the rect the visual representation of this item is clipped to. This depends on the
  current setting of \ref setClipToAxisRect as well as the axis rect set with \ref setClipAxisRect.

  If the item is not clipped to an axis rect, QCustomPlot's viewport rect is returned.

  \see draw
*/
QRect QCPItem::clipRect() const
{
    // A clip area that left the plot clips nothing: its rect is no window any more, and what it
    // held draws as an unclipped item did before the area was freed.
    if (mClipToAxisRect && mClipArea)
        return mClipArea.get()->rect();
    if (!mParentPlot) // built but not placed: there is no viewport yet
        return { };
    return mParentPlot->viewport();
}

/*! \internal

  A convenience function to easily set the QPainter::Antialiased hint on the provided \a painter
  before drawing item lines.

  This is the antialiasing state the painter passed to the \ref draw method is in by default.

  This function takes into account the local setting of the antialiasing flag as well as the
  overrides set with \ref QCustomPlot::setAntialiasedElements and \ref
  QCustomPlot::setNotAntialiasedElements.

  \see setAntialiased
*/
void QCPItem::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    applyAntialiasingHint(painter, mAntialiased, QCP::aeItems);
}

/*! \internal

  A convenience function which returns the selectTest value for a specified \a rect and a specified
  click position \a pos. \a filledRect defines whether a click inside the rect should also be
  considered a hit or whether only the rect border is sensitive to hits.

  This function may be used to help with the implementation of the \ref selectTest function for
  specific items.

  For example, if your item consists of four rects, call this function four times, once for each
  rect, in your \ref selectTest reimplementation. Finally, return the minimum (non -1) of all four
  returned values.
*/
double QCPItem::rectDistance(const QRectF& rect, const QPointF& pos, bool filledRect) const
{
    double result = -1;

    // distance to border:
    const QList<QLineF> lines = QList<QLineF>()
        << QLineF(rect.topLeft(), rect.topRight()) << QLineF(rect.bottomLeft(), rect.bottomRight())
        << QLineF(rect.topLeft(), rect.bottomLeft()) << QLineF(rect.topRight(), rect.bottomRight());
    const QCPVector2D posVec(pos);
    double minDistSqr = (std::numeric_limits<double>::max)();
    for (const QLineF& line : lines)
    {
        double distSqr = posVec.distanceSquaredToLine(line.p1(), line.p2());
        if (distSqr < minDistSqr)
            minDistSqr = distSqr;
    }
    result = qSqrt(minDistSqr);

    // filled rect, allow click inside to count as hit. An item outside a plot has no selection
    // tolerance to grow the shape by.
    const double tolerance = mParentPlot ? mParentPlot->selectionTolerance().px : 0.0;
    if (filledRect && result > tolerance * 0.99)
    {
        if (rect.contains(pos))
            result = tolerance * 0.99;
    }
    return result;
}

/*!
  Asks for this item to be recorded and drawn again. Call it after changing what draw() reads.
*/
void QCPItem::update()
{
    // A position may follow an anchor of its own item (a line's end pinned to its start), so the
    // follower walk below can come straight back here. Returning at once while marking stops that
    // recursion, and any longer marking cycle with it.
    if (mMarking)
        return;
    // A new content generation, unless a setter is called from inside draw() (a misuse the core
    // reports): that recording is being made, and marking it now would never settle.
    if (!mCore.newGeneration())
        return;
    // No changed() is delivered while this runs: a follower's update() emits one, and a slot that
    // deletes this item would leave the walk reading anchors that went with it. The scope delivers
    // every emission once the rollback has run and the walk is over; a slot may still delete the
    // item or the plot there, and the queue drops what it can no longer deliver.
    const QCPEmissionScope scope;
    {
        QScopedValueRollback<bool> marking(mMarking, true);
        QCPLayerable::update();
        // The index is in data coordinates and survives range changes, but not a moved item: the
        // item leaves the tree and is tested one by one until the layer rebuilds it.
        if (mLayer)
            mLayer->noteItemExtentChanged(this);
        markFollowersDirty();
    }
    // Last and once: an item being torn down has nothing left to report to.
    if (!isBeingDestroyed())
        qcpEmit(this, mParentPlot, &QCPItem::changed);
}

void QCPItem::markFollowersDirty()
{
    // A position that follows one of this item's anchors moves with it, whatever layer it is on.
    // A follower may belong to this very item: update() returns at once when it is already
    // marking, which is what ends the walk.
    // A follower's own update() emits changed(), but update() holds that emission to the end of its
    // scope, so no slot runs while this walk reads the anchors.
    for (const QCPItemAnchor* anchor : std::as_const(mAnchors))
    {
        for (QCPItemPosition* follower : anchor->mChildrenX)
            follower->mParentItem->update();
        for (QCPItemPosition* follower : anchor->mChildrenY)
            if (!anchor->mChildrenX.contains(follower))
                follower->mParentItem->update();
    }
}

std::optional<QCPItemExtent>
QCPItem::positionsExtent(double pixelPad, const QList<QCPItemPosition*>& positions) const
{
    if (positions.isEmpty())
        return std::nullopt;
    // The frame is the one of the position that maps plot coordinates through a system; every such
    // position must agree, because every bounded side of the box is measured in that frame.
    QCPCoordinateSystem* system = nullptr;
    bool sawPlot = false;
    for (const QCPItemPosition* position : positions)
    {
        const bool mapsPlots
            = (position->typeX() == QCPItemPosition::ptPlotCoords && !position->parentAnchorXRaw())
            || (position->typeY() == QCPItemPosition::ptPlotCoords
                && !position->parentAnchorYRaw());
        if (!mapsPlots)
            continue;
        if (sawPlot && position->systemRaw() != system)
            return std::nullopt;
        system = position->systemRaw();
        sawPlot = true;
    }
    QCPAxis* keyAxis = nullptr;
    QCPAxis* valueAxis = nullptr;
    if (system)
    {
        // Only a cartesian system's box can be culled by an axis-pair query: an item on another
        // frame is always a candidate until the index learns system-side boxes (4j).
        if (system->kind() != QCPTransform::Kind::Cartesian)
            return std::nullopt;
        keyAxis = qobject_cast<QCPAxis*>(system->keyAxisRaw());
        valueAxis = qobject_cast<QCPAxis*>(system->valueAxisRaw());
    }
    else
    {
        // A6's one-axis position has no system: keep indexing it through the axes it does have.
        keyAxis = positions.first()->keyAxisRaw();
        valueAxis = positions.first()->valueAxisRaw();
    }
    if (!keyAxis || !valueAxis)
        return std::nullopt;
    for (const QCPItemPosition* position : positions)
        if (position->keyAxisRaw() != keyAxis || position->valueAxisRaw() != valueAxis)
            return std::nullopt;
    const double infinity = std::numeric_limits<double>::infinity();
    QCPDataBox box { infinity, -infinity, infinity, -infinity };
    std::size_t keyPositions = 0;
    std::size_t valuePositions = 0;
    for (const QCPItemPosition* position : positions)
    {
        // A coordinate counts only as a plain plot coordinate: an anchored position follows another
        // anchor, a ratio or pixel position is not a data value. One such position makes that side
        // infinite — its pixels are then unrelated to the axis range, so a box built from the
        // others would cull the item while it is still drawn.
        if (position->typeX() == QCPItemPosition::ptPlotCoords && !position->parentAnchorXRaw())
        {
            box.keyLower = std::min(box.keyLower, position->key());
            box.keyUpper = std::max(box.keyUpper, position->key());
            ++keyPositions;
        }
        if (position->typeY() == QCPItemPosition::ptPlotCoords && !position->parentAnchorYRaw())
        {
            box.valueLower = std::min(box.valueLower, position->value());
            box.valueUpper = std::max(box.valueUpper, position->value());
            ++valuePositions;
        }
    }
    bool keyBounded = keyPositions == std::size_t(positions.size());
    bool valueBounded = valuePositions == std::size_t(positions.size());
    // A logarithmic axis has no pixel for a coordinate at or below zero, yet draw() still runs:
    // such an item is left unindexed instead of being culled by a box the axis cannot map.
    if (keyBounded && keyAxis->scale().isLog() && !(box.keyLower > 0))
        keyBounded = false;
    if (valueBounded && valueAxis->scale().isLog() && !(box.valueLower > 0))
        valueBounded = false;
    if (!keyBounded && !valueBounded)
        return std::nullopt;
    if (!keyBounded)
    {
        box.keyLower = -infinity;
        box.keyUpper = infinity;
    }
    if (!valueBounded)
    {
        box.valueLower = -infinity;
        box.valueUpper = infinity;
    }
    // A pixel offset rides on its data point: the item is drawn that far from where the point maps,
    // so the pad has to reach it, or the index drops an item that is still on screen and loses its
    // clicks with it.
    for (const QCPItemPosition* position : positions)
        pixelPad = std::max(
            pixelPad,
            std::max(std::abs(position->mPixelOffset.dx), std::abs(position->mPixelOffset.dy)));
    return QCPItemExtent { keyAxis, valueAxis, box, pixelPad, system };
}

/*! \internal

  Creates a QCPItemPosition, registers it with this item and returns a pointer to it. The specified
  \a name must be a unique string that is usually identical to the variable name of the position
  member (This is needed to provide the name-based \ref position access to positions).

  Don't delete positions created by this function manually, as the item will take care of it.

  Use this function in the constructor (initialization list) of the specific item subclass to
  create each position member. Don't create QCPItemPositions with \b new yourself, because they
  won't be registered with the item properly.

  \see createAnchor
*/
QCPItemPositionOps QCPItem::createPosition(const QString& name)
{
    if (hasAnchor(name))
        qDebug() << Q_FUNC_INFO << "anchor/position with name exists already:" << name;
    QCPItemPosition* newPosition = new QCPItemPosition(this, name);
    mPositions.append(newPosition);
    mAnchors.append(newPosition); // every position is also an anchor
    newPosition->set(QCP::Data { 0, 0 });
    return QCPItemPositionOps(this, newPosition);
}

/*! \internal

  Creates a QCPItemAnchor, registers it with this item and returns a pointer to it. The specified
  \a name must be a unique string that is usually identical to the variable name of the anchor
  member (This is needed to provide the name based \ref anchor access to anchors).

  \a where says where the anchor sits, in whatever terms the item knows it: a data position, a
  pixel position, a ratio of the item's area, or a position plus an offset. The anchor resolves it
  through the same frame the item's recording replays with, so it lands where the item draws.
  Since it is a function, it may read members the item sets later, and it is only called when
  someone asks for the anchor's pixel position.

  Don't delete anchors created by this function manually, as the item will take care of it.

  Use this function in the constructor (initialization list) of the specific item subclass to
  create each anchor member, even before the item has a plot. Don't create QCPItemAnchors with
  \b new yourself, because then they won't be registered with the item properly.

  \see createPosition
*/
QCPItemAnchorOps QCPItem::createAnchor(const QString& name, std::function<QCP::Position()> where)
{
    if (hasAnchor(name))
        qDebug() << Q_FUNC_INFO << "anchor/position with name exists already:" << name;
    QCPItemAnchor* newAnchor = new QCPItemAnchor(this, name, std::move(where));
    mAnchors.append(newAnchor);
    return QCPItemAnchorOps(this, newAnchor);
}

/* inherits documentation from base class */
void QCPItem::selectEvent([[maybe_unused]] QMouseEvent* event, bool additive,
                          [[maybe_unused]] const QVariant& details, bool* selectionStateChanged)
{
    if (mSelectable)
    {
        bool selBefore = mSelected;
        const QPointer<QCPItem> alive(this);
        setSelected(additive ? !mSelected : true);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelected != selBefore;
    }
}

/* inherits documentation from base class */
void QCPItem::deselectEvent(bool* selectionStateChanged)
{
    if (mSelectable)
    {
        bool selBefore = mSelected;
        const QPointer<QCPItem> alive(this);
        setSelected(false);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelected != selBefore;
    }
}

/* inherits documentation from base class */
QCP::Interaction QCPItem::selectionCategory() const
{
    return QCP::iSelectItems;
}
