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

#include "item-ellipse.h"

#include "../core.h"
#include "../painting/draw-commands.h"
#include "../painting/draw-context.h"

namespace
{
QCP::Pixels toPixels(const QPointF& point)
{
    return { point.x(), point.y() };
}

QCP::Pixels midpoint(const QPointF& first, const QPointF& second)
{
    return { (first.x() + second.x()) * 0.5, (first.y() + second.y()) * 0.5 };
}

//! A corner of the bounding box pulled onto the ellipse, where the rim anchors always sat.
QCP::Pixels rim(const QRectF& box, const QPointF& corner)
{
    const QPointF at = box.center() + (corner - box.center()) * (1.0 / qSqrt(2.0));
    return { at.x(), at.y() };
}
} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPItemEllipse
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPItemEllipse
  \brief An ellipse

  \image html QCPItemEllipse.png "Ellipse example. Blue dotted circles are anchors, solid blue discs
  are positions."

  It has two positions, \a topLeft and \a bottomRight, which define the rect the ellipse will be
  drawn in.
*/

/*! \fn void QCPItemEllipse::penChanged(const QPen& pen)

  This signal is emitted when \ref pen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemEllipse::selectedPenChanged(const QPen& selectedPen)

  This signal is emitted when \ref selectedPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemEllipse::brushChanged(const QBrush& brush)

  This signal is emitted when \ref brush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemEllipse::selectedBrushChanged(const QBrush& selectedBrush)

  This signal is emitted when \ref selectedBrush changes, after the plot delivers its deferred
  signals.
*/

/*!
  Creates an ellipse item and sets default values.

  The item is built without a plot: its positions and anchors have no area until it is placed with
  QCustomPlot::add<T>() or QCPAxisRect::add<T>().
*/
QCPItemEllipse::QCPItemEllipse()
        : QCPItem()
        , topLeft(createPosition(QLatin1String("topLeft")))
        , bottomRight(createPosition(QLatin1String("bottomRight")))
        , topLeftRim(createAnchor(QLatin1String("topLeftRim"), [this] {
            const QRectF box = anchorRect();
            return rim(box, box.topLeft());
        }))
        , top(createAnchor(QLatin1String("top"), [this] {
            const QRectF box = anchorRect();
            return midpoint(box.topLeft(), box.topRight());
        }))
        , topRightRim(createAnchor(QLatin1String("topRightRim"), [this] {
            const QRectF box = anchorRect();
            return rim(box, box.topRight());
        }))
        , right(createAnchor(QLatin1String("right"), [this] {
            const QRectF box = anchorRect();
            return midpoint(box.topRight(), box.bottomRight());
        }))
        , bottomRightRim(createAnchor(QLatin1String("bottomRightRim"), [this] {
            const QRectF box = anchorRect();
            return rim(box, box.bottomRight());
        }))
        , bottom(createAnchor(QLatin1String("bottom"), [this] {
            const QRectF box = anchorRect();
            return midpoint(box.bottomLeft(), box.bottomRight());
        }))
        , bottomLeftRim(createAnchor(QLatin1String("bottomLeftRim"), [this] {
            const QRectF box = anchorRect();
            return rim(box, box.bottomLeft());
        }))
        , left(createAnchor(QLatin1String("left"), [this] {
            const QRectF box = anchorRect();
            return midpoint(box.topLeft(), box.bottomLeft());
        }))
        , center(createAnchor(QLatin1String("center"),
                              [this] { return toPixels(anchorRect().center()); }))
{
    raw(topLeft)->set(QCP::Data { 0, 1 });
    raw(bottomRight)->set(QCP::Data { 1, 0 });

    mPen = QPen(Qt::black);
    mSelectedPen = QPen(Qt::blue, 2);
    setBrush(Qt::NoBrush);
    setSelectedBrush(Qt::NoBrush);
}

void QCPItemEllipse::followTheme(const QCPTheme& theme)
{
    qcp::detail::followItemPens(*this, mThemedColors, theme.foreground(), theme.selection());
}

QCPItemEllipse::~QCPItemEllipse() { }

/*!
  Sets the pen that will be used to draw the line of the ellipse

  \see setSelectedPen, setBrush
*/
void QCPItemEllipse::setPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::Pen);
    const QCPEmissionScope scope;
    if (pen == mPen)
        return;
    update();
    mPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemEllipse::penChanged, this->pen());
}

/*!
  Sets the pen that will be used to draw the line of the ellipse when selected

  \see setPen, setSelected
*/
void QCPItemEllipse::setSelectedPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedPen);
    const QCPEmissionScope scope;
    if (pen == mSelectedPen)
        return;
    update();
    mSelectedPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemEllipse::selectedPenChanged, selectedPen());
}

/*!
  Sets the brush that will be used to fill the ellipse. To disable filling, set \a brush to
  Qt::NoBrush.

  \see setSelectedBrush, setPen
*/
void QCPItemEllipse::setBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    if (brush == mBrush)
        return;
    update();
    mBrush = brush;
    qcpEmit(this, mParentPlot, &QCPItemEllipse::brushChanged, this->brush());
}

/*!
  Sets the brush that will be used to fill the ellipse when selected. To disable filling, set \a
  brush to Qt::NoBrush.

  \see setBrush
*/
void QCPItemEllipse::setSelectedBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    if (brush == mSelectedBrush)
        return;
    update();
    mSelectedBrush = brush;
    qcpEmit(this, mParentPlot, &QCPItemEllipse::selectedBrushChanged, selectedBrush());
}

/* inherits documentation from base class */
void QCPItemEllipse::draw(QCPDrawContext& context) const
{
    bool snapshot = false;
    const QCP::Position from = raw(topLeft)->asPosition(&snapshot);
    const QCP::Position to = raw(bottomRight)->asPosition(&snapshot);
    if (snapshot)
        context.recordEveryFrame();
    // Both corners move with the data: the recording is data, so a pan only shifts it.
    if (qcp::qcpMovesWithData(from) && qcp::qcpMovesWithData(to))
    {
        context.ellipse(from, to, mainPen(), mainBrush());
        return;
    }
    // A corner is pixels or anchored: where the ellipse is depends on the view.
    const QCPTransform& transform = context.transform();
    const auto pixelOf = [&](const QCP::Position& at, QCPItemPosition* position)
    {
        if (const auto* data = std::get_if<QCP::Data>(&at))
        {
            const QCP::Pixels pixels = transform.map(*data);
            return QCP::Pixels { pixels.x, pixels.y };
        }
        const QPointF pixels = position->pixelPosition();
        return QCP::Pixels { pixels.x(), pixels.y() };
    };
    context.ellipse(pixelOf(from, raw(topLeft)), pixelOf(to, raw(bottomRight)), mainPen(),
                    mainBrush());
}

/*! \internal

  The box the anchors sit on, with the corners its positions name.
*/
QRectF QCPItemEllipse::anchorRect() const
{
    return QRectF(raw(topLeft)->pixelPosition(), raw(bottomRight)->pixelPosition());
}

/*! \internal

  Returns the pen that should be used for drawing lines. Returns mPen when the item is not selected
  and mSelectedPen when it is.
*/
QPen QCPItemEllipse::mainPen() const
{
    return mSelected ? mSelectedPen : mPen;
}

/*! \internal

  Returns the brush that should be used for drawing fills of the item. Returns mBrush when the item
  is not selected and mSelectedBrush when it is.
*/
QBrush QCPItemEllipse::mainBrush() const
{
    return mSelected ? mSelectedBrush : mBrush;
}

/*! \internal

  Returns the item's extent from its positions, grown by the widest pen.

  The recording cannot answer this one: a position may be data on one axis and pixels on the other,
  and a recorded position is either wholly data or wholly pixels, so the recording would lose the
  data side and the layer's index would never keep the item.
*/
std::optional<QCPItemExtent> QCPItemEllipse::indexExtent() const
{
    const double pad = qMax(mPen.widthF(), mSelectedPen.widthF()) + 2.0;
    return positionsExtent(pad, positionsRaw());
}
