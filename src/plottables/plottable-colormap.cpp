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

#include "plottable-colormap.h"
#include <algorithm>
#include <cmath>
#include <utility>

#include "../axis/axis.h"
#include "../core.h"
#include "../misuse.h"
#include "../painting/draw-context.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPColorMap
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPColorMap
  \brief A plottable representing a two-dimensional color map in a plot.

  \image html QCPColorMap.png

  The data is stored in the class \ref QCPColorMapData, which can be accessed via the data()
  method.

  A color map has three dimensions to represent a data point: The \a key dimension, the \a value
  dimension and the \a data dimension. As with other plottables such as graphs, \a key and \a value
  correspond to two orthogonal axes on the QCustomPlot surface that you specify in the QCPColorMap
  constructor. The \a data dimension however is encoded as the color of the point at (\a key, \a
  value).

  Set the number of points (or \a cells) in the key/value dimension via \ref
  QCPColorMapData::setSize. The plot coordinate range over which these points will be displayed is
  specified via \ref QCPColorMapData::setRange. The first cell will be centered on the lower range
  boundary and the last cell will be centered on the upper range boundary. The data can be set by
  either accessing the cells directly with QCPColorMapData::setCell or by addressing the cells via
  their plot coordinates with \ref QCPColorMapData::setData. If possible, you should prefer
  setCell, since it doesn't need to do any coordinate transformation and thus performs a bit
  better.

  The cell with index (0, 0) is at the bottom left, if the color map uses normal (i.e. not reversed)
  key and value axes.

  To show the user which colors correspond to which \a data values, a \ref QCPColorScale is
  typically placed to the right of the axis rect. See the documentation there for details on how to
  add and use a color scale.

  \section qcpcolormap-appearance Changing the appearance

  Most important to the appearance is the color gradient, which can be specified via \ref
  setGradient. See the documentation of \ref QCPColorGradient for details on configuring a color
  gradient.

  The \a data range that is mapped to the colors of the gradient can be specified with \ref
  setDataRange. To make the data range encompass the whole data set minimum to maximum, call \ref
  rescaleDataRange. If your data may contain NaN values, use \ref QCPColorGradient::setNanHandling
  to define how they are displayed.

  \section qcpcolormap-transparency Transparency

  Transparency in color maps can be achieved by two mechanisms. On one hand, you can specify alpha
  values for color stops of the \ref QCPColorGradient, via the regular QColor interface. This will
  cause the color map data which gets mapped to colors around those color stops to appear with the
  accordingly interpolated transparency.

  On the other hand you can also directly apply an alpha value to each cell independent of its
  data, by using the alpha map feature of \ref QCPColorMapData. The relevant methods are \ref
  QCPColorMapData::setAlpha, QCPColorMapData::fillAlpha and \ref QCPColorMapData::clearAlpha().

  The two transparencies will be joined together in the plot and otherwise not interfere with each
  other. They are mixed in a multiplicative matter, so an alpha of e.g. 50% (128/255) in both modes
  simultaneously, will result in a total transparency of 25% (64/255).

  \section qcpcolormap-usage Usage

  Like all data representing objects in QCustomPlot, the QCPColorMap is a plottable
  (QCPPlottable). So the plottable-interface of QCustomPlot applies
  (QCustomPlot::plottable, QCustomPlot::removePlottable, etc.)

  Usually, you first create an instance:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcolormap-creation-1
  which registers it with the QCustomPlot instance of the passed axes. Note that this QCustomPlot
  instance takes ownership of the plottable, so do not delete it manually but use
  QCustomPlot::removePlottable() instead. The newly created plottable can be modified, e.g.:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcolormap-creation-2

  \note The QCPColorMap always displays the data at equal key/value intervals, even if the key or
  value axis is set to a logarithmic or symlog scaling. If you want to use QCPColorMap with log
  or symlog axes,
  you shouldn't use the \ref QCPColorMapData::setData method as it uses a linear transformation to
  determine the cell index. Rather directly access the cell index with \ref
  QCPColorMapData::setCell.
*/

/*! \fn void QCPColorMap::interpolateChanged(bool interpolate)

  This signal is emitted when \ref interpolate changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap::tightBoundaryChanged(bool tightBoundary)

  This signal is emitted when \ref tightBoundary changes, after the plot delivers its deferred
  signals.
*/

/* start documentation of inline functions */

/*! \fn QCPColorMapData *QCPColorMap::data() const

  Returns a pointer to the internal data storage of type \ref QCPColorMapData. Access this to
  modify data points (cells) and the color map key/value range.

  \see setData
*/

/* end documentation of inline functions */

/* start documentation of signals */

/*! \fn void QCPColorMap::dataRangeChanged(const QCPRange &newRange);

  This signal is emitted when the data range changes.

  \see setDataRange
*/

/*! \fn void QCPColorMap::dataScaleChanged(const QCPScale &scale);

  This signal is emitted when the data scale changes.

  \see setDataScale
*/

/*! \fn void QCPColorMap::gradientChanged(const QCPColorGradient &newGradient);

  This signal is emitted when the gradient changes.

  \see setGradient
*/

/* end documentation of signals */

namespace
{
//! The image is made this many times larger per axis, to stop a stretched small map jittering.
int oversamplingFactor(bool interpolate, int size)
{
    return interpolate ? 1 : int(1.0 + 100.0 / double(size));
}

//! The data range grown by half a cell, so the picture covers the outer half cells.
QCPRange rangeWithHalfACell(QCPAxis* axis, const QCPRange& range, int size)
{
    if (size <= 1)
        return range;
    if (axis->scale().isLog() && range.lower * range.upper > 0)
    {
        // A log axis spaces cells geometrically: half a cell is a ratio, not a distance.
        const double growth
            = std::exp(0.5 * std::abs(std::log(range.upper / range.lower)) / double(size - 1));
        return QCPRange(range.lower / growth, range.upper * growth);
    }
    if (axis->scale().isSymlog())
    {
        // Cells are even in the scale's own space: half a cell is half a scale step, not half a
        // data step that the band would squash.
        const QCPScale& scale = axis->scale();
        const double half
            = 0.5 * std::abs(scale.toScale(range.upper) - scale.toScale(range.lower))
            / double(size - 1);
        return QCPRange(scale.fromScale(scale.toScale(range.lower) - half),
                        scale.fromScale(scale.toScale(range.upper) + half));
    }
    const double half = 0.5 * range.size() / double(size - 1);
    return QCPRange(range.lower - half, range.upper + half);
}
} // namespace

/*!
  Constructs a color map with the specified \a keyAxis and \a valueAxis.

  The created QCPColorMap is automatically registered with the QCustomPlot instance inferred from
  \a keyAxis. This QCustomPlot instance takes ownership of the QCPColorMap, so do not delete it
  manually but use QCustomPlot::removePlottable() instead.
*/
QCPColorMap::QCPColorMap()
        : QCPColorMapped()
        , mMapData(new QCPColorMapData(10, 10, QCPRange(0, 5), QCPRange(0, 5)))
        , mInterpolate(true)
        , mTightBoundary(false)
        , mMapImageInvalidated(true)
{
    mMapData->mOwner = this;
}

QCPColorMap::QCPColorMap(std::unique_ptr<QCPColorMapData> data) : QCPColorMap()
{
    setData(std::move(data));
}

QCPColorMap::QCPColorMap(const QCPColorMapData& data) : QCPColorMap()
{
    setData(data);
}

QCPColorMap::~QCPColorMap()
{
    beginTeardown(this);
    // The data is the part this level hands out, and it is freed here: a handle built on the map
    // answers "none" from this point, the base class's report included.
    beginPartsFreed<QCPColorMap>();
    mMapData->mOwner = nullptr;
    delete mMapData;
    mMapData = nullptr; // a part handle may still be asked once the base class reports this map gone
}

/*!
  Replaces the current \ref data with the provided \a data.
*/
QCPColorMapDataOps QCPColorMap::data() const
{
    return QCPColorMapDataOps(const_cast<QCPColorMap*>(this),
                              [](const QCPColorMap& map) { return map.mMapData; });
}

void QCPColorMap::setData(std::unique_ptr<QCPColorMapData> data)
{
    QCP_CHECK_OR_RETURN(data, "no data given", );
    if (mMapData == data.get())
    {
        data.release(); // it is already ours
        qDebug() << Q_FUNC_INFO << "The data pointer is already in (and owned by) this plottable"
                 << reinterpret_cast<quintptr>(mMapData);
        return;
    }
    update();
    mMapData->mOwner = nullptr;
    delete mMapData;
    mMapData = data.release();
    mMapData->mOwner = this;
    mMapImageInvalidated = true;
}

void QCPColorMap::setData(const QCPColorMapData& data)
{
    if (mMapData == &data)
        return; // copying the data onto itself changes nothing
    update();
    *mMapData = data;
    mMapData->mOwner = this;
    mMapImageInvalidated = true;
}

/*!
  Sets whether the color map image shall use bicubic interpolation when displaying the color map
  shrinked or expanded, and not at a 1:1 pixel-to-data scale.

  \image html QCPColorMap-interpolate.png "A 10*10 color map, with interpolation and without
  interpolation enabled"
*/
void QCPColorMap::setInterpolate(bool enabled)
{
    const QCPEmissionScope scope;
    if (enabled == mInterpolate)
        return;
    update();
    mInterpolate = enabled;
    mMapImageInvalidated = true; // because oversampling factors might need to change
    qcpEmit(this, mParentPlot, &QCPColorMap::interpolateChanged, interpolate());
}

/*!
  Sets whether the outer most data rows and columns are clipped to the specified key and value
  range (see \ref QCPColorMapData::setKeyRange, \ref QCPColorMapData::setValueRange).

  if \a enabled is set to false, the data points at the border of the color map are drawn with the
  same width and height as all other data points. Since the data points are represented by
  rectangles of one color centered on the data coordinate, this means that the shown color map
  extends by half a data point over the specified key/value range in each direction.

  \image html QCPColorMap-tightboundary.png "A color map, with tight boundary enabled and disabled"
*/
void QCPColorMap::setTightBoundary(bool enabled)
{
    const QCPEmissionScope scope;
    if (mTightBoundary == enabled)
        return;
    update();
    mTightBoundary = enabled;
    qcpEmit(this, mParentPlot, &QCPColorMap::tightBoundaryChanged, tightBoundary());
}

QCPRange QCPColorMap::colorDataBounds(bool& found) const
{
    found = true;
    return mMapData->dataBounds();
}

void QCPColorMap::colorMappingChanged()
{
    mMapImageInvalidated = true;
    update();
}

/*!
  Sets the data range (\ref setDataRange) to span the minimum and maximum values that occur in the
  current data set. This corresponds to the \ref rescaleKeyAxis or \ref rescaleValueAxis methods,
  only for the third data dimension of the color map.

  The minimum and maximum values of the data set are buffered in the internal QCPColorMapData
  instance (\ref data). As data is updated via its \ref QCPColorMapData::setCell or \ref
  QCPColorMapData::setData, the buffered minimum and maximum values are updated, too. For
  performance reasons, however, they are only updated in an expanding fashion. So the buffered
  maximum can only increase and the buffered minimum can only decrease. In consequence, changes to
  the data that actually lower the maximum of the data set (by overwriting the cell holding the
  current maximum with a smaller value), aren't recognized and the buffered maximum overestimates
  the true maximum of the data set. The same happens for the buffered minimum. To recalculate the
  true minimum and maximum by explicitly looking at each cell, the method
  QCPColorMapData::recalculateDataBounds can be used. For convenience, setting the parameter \a
  recalculateDataBounds calls this method before setting the data range to the buffered minimum and
  maximum.

  \see setDataRange
*/
void QCPColorMap::rescaleDataRange(bool recalculateDataBounds)
{
    if (recalculateDataBounds)
        mMapData->recalculateDataBounds();
    const QCPRange bounds = mMapData->dataBounds();
    if (QCPRange::validRange(bounds))
        setDataRange(bounds);
}

/*!
  Takes the current appearance of the color map and updates the legend icon, which is used to
  represent this color map in the legend (see \ref QCPLegend).

  The \a transformMode specifies whether the rescaling is done by a faster, low quality image
  scaling algorithm (Qt::FastTransformation) or by a slower, higher quality algorithm
  (Qt::SmoothTransformation).

  The current color map appearance is scaled down to \a thumbSize. Ideally, this should be equal to
  the size of the legend icon (see \ref QCPLegend::setIconSize). If it isn't exactly the configured
  legend icon size, the thumb will be rescaled during drawing of the legend item.

  \see setDataRange
*/
void QCPColorMap::updateLegendIcon(Qt::TransformationMode transformMode, const QSize& thumbSize)
{
    if (mMapImage.isNull() && !data()->isEmpty())
        updateMapImage(); // try to update map image if it's null (happens if no draw has happened
                          // yet)

    if (!mMapImage.isNull()) // might still be null, e.g. if data is empty, so check here again
    {
        mLegendIcon
            = QPixmap::fromImage(mMapImage).scaled(thumbSize, Qt::KeepAspectRatio, transformMode);
    }
}

/* inherits documentation from base class */
std::optional<double> QCPColorMap::hitTest(QCP::Pixels at, QVariant* details) const
{
    if (!keyAxisRaw() || !valueAxisRaw() || mMapData->isEmpty())
        return std::nullopt;
    double posKey = 0, posValue = 0;
    pixelsToCoords(QPointF(at.x, at.y), posKey, posValue);
    if (!mMapData->keyRange().contains(posKey) || !mMapData->valueRange().contains(posValue))
        return std::nullopt;
    if (details)
        details->setValue(QCPDataSelection(
            QCPDataRange(0, 1))); // the whole map, there is no per-cell selection yet
    return (mParentPlot ? mParentPlot->selectionTolerance() : 5.0) * 0.99;
}

/* inherits documentation from base class */
QCPRange QCPColorMap::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = true;
    QCPRange result = mMapData->keyRange();
    result.normalize();
    if (inSignDomain == QCP::sdPositive)
    {
        if (result.lower <= 0 && result.upper > 0)
            result.lower = result.upper * 1e-3;
        else if (result.lower <= 0 && result.upper <= 0)
            foundRange = false;
    }
    else if (inSignDomain == QCP::sdNegative)
    {
        if (result.upper >= 0 && result.lower < 0)
            result.upper = result.lower * 1e-3;
        else if (result.upper >= 0 && result.lower >= 0)
            foundRange = false;
    }
    return result;
}

/* inherits documentation from base class */
QCPRange QCPColorMap::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                    const QCPRange& inKeyRange) const
{
    if (inKeyRange != QCPRange())
    {
        if (mMapData->keyRange().upper < inKeyRange.lower
            || mMapData->keyRange().lower > inKeyRange.upper)
        {
            foundRange = false;
            return { };
        }
    }

    foundRange = true;
    QCPRange result = mMapData->valueRange();
    result.normalize();
    if (inSignDomain == QCP::sdPositive)
    {
        if (result.lower <= 0 && result.upper > 0)
            result.lower = result.upper * 1e-3;
        else if (result.lower <= 0 && result.upper <= 0)
            foundRange = false;
    }
    else if (inSignDomain == QCP::sdNegative)
    {
        if (result.upper >= 0 && result.lower < 0)
            result.upper = result.lower * 1e-3;
        else if (result.upper >= 0 && result.lower >= 0)
            foundRange = false;
    }
    return result;
}

/*! \internal

  Updates the internal map image buffer by going through the internal \ref QCPColorMapData and
  turning the data values into color pixels with \ref QCPColorGradient::colorize.

  This method is called by \ref QCPColorMap::draw if either the data has been modified or the map
  image has been invalidated for a different reason (e.g. a change of the data range with \ref
  setDataRange).

  If the map cell count is low, the image created will be oversampled in order to avoid a
  QPainter::drawImage bug which makes inner pixel boundaries jitter when stretch-drawing images
  without smooth transform enabled. Accordingly, oversampling isn't performed if \ref
  setInterpolate is true.
*/
void QCPColorMap::updateMapImage()
{
    QCPAxis* keyAxis = keyAxisRaw();
    if (!keyAxis)
        return;
    if (mMapData->isEmpty())
        return;

    ++mImageBuildCount;
    const QImage::Format format = QImage::Format_ARGB32_Premultiplied;
    const int keySize = mMapData->keySize();
    const int valueSize = mMapData->valueSize();
    int keyOversamplingFactor = mInterpolate
        ? 1
        : int(1.0 + 100.0 / double(keySize)); // make mMapImage have at least size 100, factor
                                              // becomes 1 if size > 200 or interpolation is on
    int valueOversamplingFactor = mInterpolate
        ? 1
        : int(1.0 + 100.0 / double(valueSize)); // make mMapImage have at least size 100, factor
                                                // becomes 1 if size > 200 or interpolation is on

    // resize mMapImage to correct dimensions including possible oversampling factors, according to
    // key/value axes orientation:
    if (keyAxis->orientation() == Qt::Horizontal
        && (mMapImage.width() != keySize * keyOversamplingFactor
            || mMapImage.height() != valueSize * valueOversamplingFactor))
        mMapImage = QImage(
            QSize(keySize * keyOversamplingFactor, valueSize * valueOversamplingFactor), format);
    else if (keyAxis->orientation() == Qt::Vertical
             && (mMapImage.width() != valueSize * valueOversamplingFactor
                 || mMapImage.height() != keySize * keyOversamplingFactor))
        mMapImage = QImage(
            QSize(valueSize * valueOversamplingFactor, keySize * keyOversamplingFactor), format);

    if (mMapImage.isNull())
    {
        qDebug() << Q_FUNC_INFO << "Couldn't create map image (possibly too large for memory)";
        mMapImage = QImage(QSize(10, 10), format);
        mMapImage.fill(Qt::black);
    }
    else
    {
        QImage* localMapImage
            = &mMapImage; // this is the image on which the colorization operates. Either the final
                          // mMapImage, or if we need oversampling, mUndersampledMapImage
        if (keyOversamplingFactor > 1 || valueOversamplingFactor > 1)
        {
            // resize undersampled map image to actual key/value cell sizes:
            if (keyAxis->orientation() == Qt::Horizontal
                && (mUndersampledMapImage.width() != keySize
                    || mUndersampledMapImage.height() != valueSize))
                mUndersampledMapImage = QImage(QSize(keySize, valueSize), format);
            else if (keyAxis->orientation() == Qt::Vertical
                     && (mUndersampledMapImage.width() != valueSize
                         || mUndersampledMapImage.height() != keySize))
                mUndersampledMapImage = QImage(QSize(valueSize, keySize), format);
            localMapImage
                = &mUndersampledMapImage; // make the colorization run on the undersampled image
        }
        else if (!mUndersampledMapImage.isNull())
            mUndersampledMapImage
                = QImage(); // don't need oversampling mechanism anymore (map size has changed) but
                            // mUndersampledMapImage still has nonzero size, free it

        const double* rawData = mMapData->rawData();
        const unsigned char* rawAlpha = mMapData->rawAlpha();
        if (keyAxis->orientation() == Qt::Horizontal)
        {
            const int lineCount = valueSize;
            const int rowCount = keySize;
            for (int line = 0; line < lineCount; ++line)
            {
                QRgb* pixels = reinterpret_cast<QRgb*>(localMapImage->scanLine(
                    lineCount - 1 - line)); // invert scanline index because QImage counts scanlines
                                            // from top, but our vertical index counts from bottom
                                            // (mathematical coordinate system)
                if (rawAlpha)
                    mGradient.colorize(rawData + line * rowCount, rawAlpha + line * rowCount,
                                       mDataRange, pixels, rowCount, 1,
                                       mDataScale);
                else
                    mGradient.colorize(rawData + line * rowCount, mDataRange, pixels, rowCount, 1,
                                       mDataScale);
            }
        }
        else // keyAxis->orientation() == Qt::Vertical
        {
            const int lineCount = keySize;
            const int rowCount = valueSize;
            for (int line = 0; line < lineCount; ++line)
            {
                QRgb* pixels = reinterpret_cast<QRgb*>(localMapImage->scanLine(
                    lineCount - 1 - line)); // invert scanline index because QImage counts scanlines
                                            // from top, but our vertical index counts from bottom
                                            // (mathematical coordinate system)
                if (rawAlpha)
                    mGradient.colorize(rawData + line, rawAlpha + line, mDataRange, pixels,
                                       rowCount, lineCount,
                                       mDataScale);
                else
                    mGradient.colorize(rawData + line, mDataRange, pixels, rowCount, lineCount,
                                       mDataScale);
            }
        }

        if (keyOversamplingFactor > 1 || valueOversamplingFactor > 1)
        {
            if (keyAxis->orientation() == Qt::Horizontal)
                mMapImage = mUndersampledMapImage.scaled(
                    keySize * keyOversamplingFactor, valueSize * valueOversamplingFactor,
                    Qt::IgnoreAspectRatio, Qt::FastTransformation);
            else
                mMapImage = mUndersampledMapImage.scaled(
                    valueSize * valueOversamplingFactor, keySize * keyOversamplingFactor,
                    Qt::IgnoreAspectRatio, Qt::FastTransformation);
        }
    }
    mMapData->mDataModified = false;
    mMapImageInvalidated = false;
}

/* inherits documentation from base class */
void QCPColorMap::draw(QCPDrawContext& context) const
{
    if (!keyAxisRaw() || !valueAxisRaw())
        return;
    if (mMapData->isEmpty())
        return;
    if (mMapData->mDataModified || mMapImageInvalidated)
        const_cast<QCPColorMap*>(this)->updateMapImage();
    if (mMapImage.isNull())
        return;

    const bool keyIsVertical = keyAxisRaw()->orientation() == Qt::Vertical;
    const QCPRange keyRange = mTightBoundary
        ? mMapData->keyRange()
        : rangeWithHalfACell(keyAxisRaw(), mMapData->keyRange(), mMapData->keySize());
    const QCPRange valueRange = mTightBoundary
        ? mMapData->valueRange()
        : rangeWithHalfACell(valueAxisRaw(), mMapData->valueRange(), mMapData->valueSize());

    QRectF source; // empty means the whole image
    if (mTightBoundary)
    {
        const int keyFactor = oversamplingFactor(mInterpolate, mMapData->keySize());
        const int valueFactor = oversamplingFactor(mInterpolate, mMapData->valueSize());
        const bool keyGrown = mMapData->keySize() > 1;
        const bool valueGrown = mMapData->valueSize() > 1;
        const double keyLength = keyGrown
            ? double((mMapData->keySize() - 1) * keyFactor)
            : double(keyIsVertical ? mMapImage.height() : mMapImage.width());
        const double valueLength = valueGrown
            ? double((mMapData->valueSize() - 1) * valueFactor)
            : double(keyIsVertical ? mMapImage.width() : mMapImage.height());
        const double keyStart = keyGrown ? 0.5 * keyFactor : 0.0;
        const double valueStart = valueGrown ? 0.5 * valueFactor : 0.0;
        if (keyIsVertical)
            source = QRectF(valueStart, keyStart, valueLength, keyLength);
        else
            source = QRectF(keyStart, valueStart, keyLength, valueLength);
    }

    // The top-left texel is the cell at the key lower, value upper corner of the range.
    const QCP::Data leftTop = keyIsVertical ? QCP::Data { keyRange.upper, valueRange.lower }
                                            : QCP::Data { keyRange.lower, valueRange.upper };
    const QCP::Data rightBottom = keyIsVertical ? QCP::Data { keyRange.lower, valueRange.upper }
                                                : QCP::Data { keyRange.upper, valueRange.lower };
    context.image(leftTop, rightBottom, mMapImage, source, mInterpolate);
}

/* inherits documentation from base class */
void QCPColorMap::drawLegendIcon(QCPDrawContext& icon) const
{
    QCPAxis* key = keyAxisRaw();
    QCPAxis* value = valueAxisRaw();
    if (!key || !value || mLegendIcon.isNull())
        return;
    const bool mirrorX = (key->orientation() == Qt::Horizontal ? key : value)->rangeReversed();
    const bool mirrorY = (value->orientation() == Qt::Vertical ? value : key)->rangeReversed();
    const QCP::Data leftTop { mirrorX ? 1.0 : 0.0, mirrorY ? 0.0 : 1.0 };
    const QCP::Data rightBottom { mirrorX ? 0.0 : 1.0, mirrorY ? 1.0 : 0.0 };
    icon.image(leftTop, rightBottom, mLegendIcon.toImage());
}
