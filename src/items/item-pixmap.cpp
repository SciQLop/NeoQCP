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

#include "item-pixmap.h"

#include "../core.h"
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
} // namespace
#include <atomic>
#include <cmath>

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPItemPixmap
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPItemPixmap
  \brief An arbitrary pixmap

  \image html QCPItemPixmap.png "Pixmap example. Blue dotted circles are anchors, solid blue discs
  are positions."

  It has two positions, \a topLeft and \a bottomRight, which define the rectangle the pixmap will
  be drawn in. Depending on the scale setting (\ref setScaled), the pixmap will be either scaled to
  fit the rectangle or be drawn aligned to the topLeft position.

  If scaling is enabled and \a topLeft is further to the bottom/right than \a bottomRight (as shown
  on the right side of the example image), the pixmap will be flipped in the respective
  orientations.
*/

/*! \fn void QCPItemPixmap::pixmapChanged(const QPixmap& pixmap)

  This signal is emitted when \ref pixmap changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemPixmap::scaledChanged(bool scaled)

  This signal is emitted when \ref scaled changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemPixmap::penChanged(const QPen& pen)

  This signal is emitted when \ref pen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemPixmap::selectedPenChanged(const QPen& selectedPen)

  This signal is emitted when \ref selectedPen changes, after the plot delivers its deferred
  signals.
*/

/*!
  Creates a rectangle item and sets default values.

  The item is built without a plot: its positions and anchors have no area until it is placed with
  QCustomPlot::add<T>() or QCPAxisRect::add<T>().
*/
QCPItemPixmap::QCPItemPixmap()
        : QCPItem()
        , topLeft(createPosition(QLatin1String("topLeft")))
        , bottomRight(createPosition(QLatin1String("bottomRight")))
        , top(createAnchor(QLatin1String("top"), [this] {
            const QRectF box = anchorRect();
            return midpoint(box.topLeft(), box.topRight());
        }))
        , topRight(createAnchor(QLatin1String("topRight"), [this] {
            const QRectF box = anchorRect();
            return toPixels(box.topRight());
        }))
        , right(createAnchor(QLatin1String("right"), [this] {
            const QRectF box = anchorRect();
            return midpoint(box.topRight(), box.bottomRight());
        }))
        , bottom(createAnchor(QLatin1String("bottom"), [this] {
            const QRectF box = anchorRect();
            return midpoint(box.bottomLeft(), box.bottomRight());
        }))
        , bottomLeft(createAnchor(QLatin1String("bottomLeft"), [this] {
            const QRectF box = anchorRect();
            return toPixels(box.bottomLeft());
        }))
        , left(createAnchor(QLatin1String("left"), [this] {
            const QRectF box = anchorRect();
            return midpoint(box.topLeft(), box.bottomLeft());
        }))
        , mScaled(false)
        , mScaledPixmapInvalidated(true)
        , mAspectRatioMode(Qt::KeepAspectRatio)
        , mTransformationMode(Qt::SmoothTransformation)
{
    raw(topLeft)->set(QCP::Data { 0, 1 });
    raw(bottomRight)->set(QCP::Data { 1, 0 });

    mPen = QPen(Qt::NoPen);
    mSelectedPen = QPen(Qt::blue);
}

void QCPItemPixmap::followTheme(const QCPTheme& theme)
{
    mThemedColors.follow(*this, qcp::detail::ThemedColor::SelectedPen, theme.selection(),
                         &QCPItemPixmap::selectedPen, &QCPItemPixmap::setSelectedPen);
}

QCPItemPixmap::~QCPItemPixmap() { }

/*!
  Sets the pixmap that will be displayed.
*/
void QCPItemPixmap::setPixmap(const QPixmap& pixmap)
{
    const QCPEmissionScope scope;
    if (pixmap.cacheKey() == mPixmap.cacheKey())
        return;
    update();
    mPixmap = pixmap;
    mScaledPixmapInvalidated = true;
    mImage = QImage(); // the converted picture is the old one
    if (mPixmap.isNull())
        qDebug() << Q_FUNC_INFO << "pixmap is null";
    qcpEmit(this, mParentPlot, &QCPItemPixmap::pixmapChanged, this->pixmap());
}

/*!
  Sets whether the pixmap will be scaled to fit the rectangle defined by the \a topLeft and \a
  bottomRight positions.

  The \ref scaled property writes through this function with the default modes: a binding or a
  QMetaProperty write on \c scaled resets \a aspectRatioMode and \a transformationMode.
  \ref scaledChanged fires only when \a scaled moves.
*/
void QCPItemPixmap::setScaled(bool scaled, Qt::AspectRatioMode aspectRatioMode,
                              Qt::TransformationMode transformationMode)
{
    const QCPEmissionScope scope;
    if (scaled == mScaled && aspectRatioMode == mAspectRatioMode
        && transformationMode == mTransformationMode)
        return;
    update();
    const bool moved = scaled != mScaled;
    mScaled = scaled;
    mAspectRatioMode = aspectRatioMode;
    mTransformationMode = transformationMode;
    mScaledPixmapInvalidated = true;
    // The two modes are off the surface (E-11): a change of them alone repaints with no signal.
    if (moved)
        qcpEmit(this, mParentPlot, &QCPItemPixmap::scaledChanged, mScaled);
}

/*!
  Sets the pen that will be used to draw a border around the pixmap.

  \see setSelectedPen, setBrush
*/
void QCPItemPixmap::setPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    if (pen == mPen)
        return;
    update();
    mPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemPixmap::penChanged, this->pen());
}

/*!
  Sets the pen that will be used to draw a border around the pixmap when selected

  \see setPen, setSelected
*/
void QCPItemPixmap::setSelectedPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedPen);
    const QCPEmissionScope scope;
    if (pen == mSelectedPen)
        return;
    update();
    mSelectedPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemPixmap::selectedPenChanged, selectedPen());
}

namespace
{
//! Test hook: the conversions since the process started (see imageConversionCount()).
std::atomic<quint64> gImageConversions { 0 };

// A pixmap larger than this could not be allocated anyway; past it, its int rect would overflow.
bool fitsInPixels(const QRectF& rect)
{
    constexpr double limit = 1 << 24;
    return QRectF(-limit, -limit, 2 * limit, 2 * limit).contains(rect);
}
}

quint64 QCPItemPixmap::imageConversionCount()
{
    return gImageConversions.load(std::memory_order_relaxed);
}

/* inherits documentation from base class */
void QCPItemPixmap::draw(QCPDrawContext& context) const
{
    bool flipHorz = false;
    bool flipVert = false;
    const QRectF finalRect = getFinalRect(&flipHorz, &flipVert);
    const double clipPad = mainPen().style() == Qt::NoPen ? 0 : qCeil(mainPen().widthF());
    const QRectF boundingRect = finalRect.adjusted(-clipPad, -clipPad, clipPad, clipPad);
    if (!boundingRect.intersects(context.clip()) || !fitsInPixels(finalRect))
        return;
    // The scale and the converted picture are cached beside the item, so a recording only converts
    // the pixmap when it is rescaled (or resized): a moved or restyled pixmap converts nothing.
    const_cast<QCPItemPixmap*>(this)->updateScaledPixmap(finalRect.toRect(), flipHorz, flipVert);
    if (mImage.isNull())
        return;
    // The rect the old painter path filled: its outer corners, so the pen frame lands where it did.
    const QCP::Pixels topLeft { finalRect.left(), finalRect.top() };
    const QCP::Pixels bottomRight { finalRect.left() + finalRect.width(),
                                    finalRect.top() + finalRect.height() };
    context.image(topLeft, bottomRight, mImage);
    if (mainPen().style() != Qt::NoPen)
        context.rect(topLeft, bottomRight, mainPen(), QBrush(Qt::NoBrush));
}

/*! \internal

  The rectangle the anchors sit on. The flipped state is restored on purpose: the anchors follow
  the corner the positions name, so a mirrored image keeps its anchors mirrored with it.
*/
QRectF QCPItemPixmap::anchorRect() const
{
    bool flipHorz = false;
    bool flipVert = false;
    QRectF rect = getFinalRect(&flipHorz, &flipVert);
    // we actually want denormal rects (negative width/height) here, so restore
    // the flipped state:
    if (flipHorz)
        rect.adjust(rect.width(), 0, -rect.width(), 0);
    if (flipVert)
        rect.adjust(0, rect.height(), 0, -rect.height());
    return rect;
}

/*! \internal

  Creates the buffered scaled image (\a mScaledPixmap) to fit the specified \a finalRect. The
  parameters \a flipHorz and \a flipVert control whether the resulting image shall be flipped
  horizontally or vertically. (This is used when \a topLeft is further to the bottom/right than \a
  bottomRight.)

  This function only creates the scaled pixmap when the buffered pixmap has a different size than
  the expected result, so calling this function repeatedly, e.g. in the \ref draw function, does
  not cause expensive rescaling every time.

  If scaling is disabled, sets mScaledPixmap to a null QPixmap.
*/
void QCPItemPixmap::updateScaledPixmap(QRect finalRect, bool flipHorz, bool flipVert)
{
    if (mPixmap.isNull())
    {
        mImage = QImage();
        return;
    }

    bool rebuilt = false;
    if (mScaled)
    {
        double devicePixelRatio = mPixmap.devicePixelRatio();
        if (finalRect.isNull())
            finalRect = getFinalRect(&flipHorz, &flipVert).toRect();
        if (mScaledPixmapInvalidated || finalRect.size() != mScaledPixmap.size() / devicePixelRatio)
        {
            mScaledPixmap = mPixmap.scaled(finalRect.size() * devicePixelRatio, mAspectRatioMode,
                                           mTransformationMode);
            if (flipHorz || flipVert)
                mScaledPixmap
                    = QPixmap::fromImage(mScaledPixmap.toImage().flipped(
                        QCP::flipOrientations(flipHorz, flipVert)));
            mScaledPixmap.setDevicePixelRatio(devicePixelRatio);
            rebuilt = true;
        }
    }
    else if (!mScaledPixmap.isNull())
    {
        mScaledPixmap = QPixmap();
        rebuilt = true; // the picture the recording embeds is the original again
    }
    // The conversion is what a frame pays for, and the recording only needs the picture it already
    // holds: a move or a restyle re-records without converting the same pixmap again.
    if (rebuilt || mImage.isNull())
    {
        mImage = (mScaled ? mScaledPixmap : mPixmap).toImage();
        ++gImageConversions;
    }
    mScaledPixmapInvalidated = false;
}

/*! \internal

  Returns the final (tight) rect the pixmap is drawn in, depending on the current item positions
  and scaling settings.

  The output parameters \a flippedHorz and \a flippedVert return whether the pixmap should be drawn
  flipped horizontally or vertically in the returned rect. (The returned rect itself is always
  normalized, i.e. the top left corner of the rect is actually further to the top/left than the
  bottom right corner). This is the case when the item position \a topLeft is further to the
  bottom/right than \a bottomRight.

  If scaling is disabled, returns a rect with size of the original pixmap and the top left corner
  aligned with the item position \a topLeft. The position \a bottomRight is ignored.
*/
QRectF QCPItemPixmap::getFinalRect(bool* flippedHorz, bool* flippedVert) const
{
    // Whole pixels, like an integer rect, but in floating point: an item anchored far outside the
    // view is beyond int range (SciQLop#151).
    const auto rounded = [](const QPointF& p) { return QPointF(std::round(p.x()), std::round(p.y())); };
    QRectF result;
    bool flipHorz = false;
    bool flipVert = false;
    const QPointF p1 = rounded(raw(topLeft)->pixelPosition());
    const QPointF p2 = rounded(raw(bottomRight)->pixelPosition());
    if (p1 == p2)
        return { p1, QSizeF(0, 0) };
    if (mScaled)
    {
        QSizeF newSize(p2.x() - p1.x(), p2.y() - p1.y());
        QPointF topLeft = p1;
        if (newSize.width() < 0)
        {
            flipHorz = true;
            newSize.rwidth() *= -1;
            topLeft.setX(p2.x());
        }
        if (newSize.height() < 0)
        {
            flipVert = true;
            newSize.rheight() *= -1;
            topLeft.setY(p2.y());
        }
        QSizeF scaledSize = QSizeF(mPixmap.size()) / mPixmap.devicePixelRatio();
        scaledSize.scale(newSize * mPixmap.devicePixelRatio(), mAspectRatioMode);
        result = QRectF(topLeft, QSizeF(std::round(scaledSize.width()), std::round(scaledSize.height())));
    }
    else
    {
        result = QRectF(p1, QSizeF(mPixmap.size() / mPixmap.devicePixelRatio()));
    }
    if (flippedHorz)
        *flippedHorz = flipHorz;
    if (flippedVert)
        *flippedVert = flipVert;
    return result;
}

/*! \internal

  Returns the pen that should be used for drawing lines. Returns mPen when the item is not selected
  and mSelectedPen when it is.
*/
QPen QCPItemPixmap::mainPen() const
{
    return mSelected ? mSelectedPen : mPen;
}
