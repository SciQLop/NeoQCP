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

#include "colormap-data.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <utility>

#include "../misuse.h"
#include "../plottables/plottable-colormap.h"

namespace
{
//! Runs \a allocate; false when there was not enough memory.
template <typename Allocate>
bool tryAllocating(Allocate allocate)
{
#ifdef __EXCEPTIONS
    try
    {
        allocate();
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
#else
    allocate();
#endif
    return true;
}
} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPColorMapData
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPColorMapData
  \brief Holds the two-dimensional data of a QCPColorMap plottable.

  This class is a data storage for \ref QCPColorMap. It holds a two-dimensional array, which \ref
  QCPColorMap then displays as a 2D image in the plot, where the array values are represented by a
  color, depending on the value.

  The size of the array can be controlled via \ref setSize (or \ref setKeySize, \ref setValueSize).
  Which plot coordinates these cells correspond to can be configured with \ref setRange (or \ref
  setKeyRange, \ref setValueRange).

  The data cells can be accessed in two ways: They can be directly addressed by an integer index
  with \ref setCell. This is the fastest method. Alternatively, they can be addressed by their plot
  coordinate with \ref setData. plot coordinate to cell index transformations and vice versa are
  provided by the functions \ref coordToCell and \ref cellToCoord.

  A \ref QCPColorMapData also holds an on-demand two-dimensional array of alpha values which (if
  allocated) has the same size as the data map. It can be accessed via \ref setAlpha, \ref
  fillAlpha and \ref clearAlpha. The memory for the alpha map is only allocated if needed, i.e. on
  the first call of \ref setAlpha. \ref clearAlpha restores full opacity and frees the alpha map.

  Copies share their cells until one of them is edited, so a copy costs next to nothing. A copy
  belongs to no map: editing it repaints nothing.

  This class also buffers the minimum and maximum values that are in the data set, to provide
  QCPColorMap::rescaleDataRange with the necessary information quickly. Setting a cell to a value
  that is greater than the current maximum increases this maximum to the new value. However,
  setting the cell that currently holds the maximum value to a smaller value doesn't decrease the
  maximum again, because finding the true new maximum would require going through the entire data
  array, which might be time consuming. The same holds for the data minimum. This functionality is
  given by \ref recalculateDataBounds, such that you can decide when it is sensible to find the
  true current minimum and maximum. The method QCPColorMap::rescaleDataRange offers a convenience
  parameter \a recalculateDataBounds which may be set to true to automatically call \ref
  recalculateDataBounds internally.
*/

/* start of documentation of inline functions */

/*! \fn bool QCPColorMapData::isEmpty() const

  Returns whether this instance carries no data. This is equivalent to having a size where at least
  one of the dimensions is 0 (see \ref setSize).
*/

/* end of documentation of inline functions */

/*!
  Constructs a new QCPColorMapData instance. The instance has \a keySize cells in the key direction
  and \a valueSize cells in the value direction. These cells will be displayed by the \ref
  QCPColorMap at the coordinates \a keyRange and \a valueRange.

  \see setSize, setKeySize, setValueSize, setRange, setKeyRange, setValueRange
*/
QCPColorMapData::QCPColorMapData(int keySize, int valueSize, const QCPRange& keyRange,
                                 const QCPRange& valueRange)
        : mKeyRange(keyRange), mValueRange(valueRange)
{
    setSize(keySize, valueSize);
}

/*!
  Constructs a grid of \a keySize by \a valueSize cells that holds \a cells, row by row: the cell
  (keyIndex, valueIndex) is <tt>cells[valueIndex * keySize + keyIndex]</tt>. The numbers are shared
  with \a cells, not copied. \a alpha holds the alpha of each in the same order, or nothing when all
  are opaque. Another number of them is a misuse, and gives an empty grid.
*/
QCPColorMapData::QCPColorMapData(int keySize, int valueSize, const QCPRange& keyRange,
                                 const QCPRange& valueRange, QVector<double> cells,
                                 QVector<unsigned char> alpha)
        : mKeyRange(keyRange), mValueRange(valueRange)
{
    QCP_CHECK_OR_RETURN(keySize >= 0 && valueSize >= 0
                            && cells.size() == qsizetype { keySize } * valueSize
                            && (alpha.isEmpty() || alpha.size() == cells.size()),
                        "the number of cells is not the key size times the value size", );
    mKeySize = keySize;
    mValueSize = valueSize;
    mCells = std::move(cells);
    mAlpha = std::move(alpha);
    recalculateDataBounds();
}

/*!
  Constructs a grid that shares the cells and the alpha map of \a other until one of the two is
  edited. It belongs to no map.
*/
QCPColorMapData::QCPColorMapData(const QCPColorMapData& other)
        : mKeySize(other.mKeySize)
        , mValueSize(other.mValueSize)
        , mKeyRange(other.mKeyRange)
        , mValueRange(other.mValueRange)
        , mCells(other.mCells)
        , mAlpha(other.mAlpha)
        , mDataBounds(other.mDataBounds)
{
}

/*!
  Takes the size, the ranges, the cells and the alpha map of \a other, sharing the last two until one
  of the two grids is edited. The map this grid belongs to stays the same, and shows the new cells.
*/
QCPColorMapData& QCPColorMapData::operator=(const QCPColorMapData& other)
{
    if (&other == this)
        return *this;
    mKeySize = other.mKeySize;
    mValueSize = other.mValueSize;
    mKeyRange = other.mKeyRange;
    mValueRange = other.mValueRange;
    mCells = other.mCells;
    mAlpha = other.mAlpha;
    mDataBounds = other.mDataBounds;
    dataChanged();
    return *this;
}

bool QCPColorMapData::hasCell(int keyIndex, int valueIndex) const
{
    return keyIndex >= 0 && keyIndex < mKeySize && valueIndex >= 0 && valueIndex < mValueSize;
}

qsizetype QCPColorMapData::indexOf(int keyIndex, int valueIndex) const
{
    return qsizetype { valueIndex } * mKeySize + keyIndex;
}

// Only finite values may widen the cached bounds: an infinity would poison automatic contour levels
// and the colours.
void QCPColorMapData::widenDataBounds(double z)
{
    if (!std::isfinite(z))
        return;
    if (z < mDataBounds.lower)
        mDataBounds.lower = z;
    if (z > mDataBounds.upper)
        mDataBounds.upper = z;
}

/* undocumented getter */
double QCPColorMapData::data(double key, double value) const
{
    int keyIndex = 0;
    int valueIndex = 0;
    coordToCell(key, value, &keyIndex, &valueIndex);
    return cell(keyIndex, valueIndex);
}

/* undocumented getter */
double QCPColorMapData::cell(int keyIndex, int valueIndex) const
{
    return hasCell(keyIndex, valueIndex) ? mCells.at(indexOf(keyIndex, valueIndex)) : 0;
}

/*!
  Returns the alpha map value of the cell with the indices \a keyIndex and \a valueIndex.

  If this color map data doesn't have an alpha map (because \ref setAlpha was never called after
  creation or after a call to \ref clearAlpha), returns 255, which corresponds to full opacity.

  \see setAlpha
*/
unsigned char QCPColorMapData::alpha(int keyIndex, int valueIndex) const
{
    if (mAlpha.isEmpty() || !hasCell(keyIndex, valueIndex))
        return 255;
    return mAlpha.at(indexOf(keyIndex, valueIndex));
}

/*!
  Resizes the data array to have \a keySize cells in the key dimension and \a valueSize cells in
  the value dimension.

  The current data is discarded and the map cells are set to 0, unless the map had already the
  requested size.

  Setting at least one of \a keySize or \a valueSize to zero frees the internal data array and \ref
  isEmpty returns true.

  \see setRange, setKeySize, setValueSize
*/
void QCPColorMapData::setSize(int keySize, int valueSize)
{
    QCP_CHECK(keySize >= 0 && valueSize >= 0, "a size must not be negative");
    keySize = std::max(keySize, 0);
    valueSize = std::max(valueSize, 0);
    if (keySize == mKeySize && valueSize == mValueSize)
        return;
    const bool hadAlpha = !mAlpha.isEmpty();
    const qsizetype count = qsizetype { keySize } * valueSize;
    // Grids get large fast: one that does not fit in memory leaves an empty map, not a dead program.
    if (tryAllocating([&] {
            mCells = QVector<double>(count); // zeros, made faster than by a fill
            mAlpha = hadAlpha ? QVector<unsigned char>(count, 255) : QVector<unsigned char>();
        }))
    {
        mKeySize = keySize;
        mValueSize = valueSize;
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "out of memory for data dimensions " << keySize << "*" << valueSize;
        mCells.clear();
        mAlpha.clear();
        mKeySize = 0;
        mValueSize = 0;
    }
    mDataBounds = QCPRange(0, 0);
    dataChanged();
}

/*!
  Resizes the data array to have \a keySize cells in the key dimension.

  The current data is discarded and the map cells are set to 0, unless the map had already the
  requested size.

  Setting \a keySize to zero frees the internal data array and \ref isEmpty returns true.

  \see setKeyRange, setSize, setValueSize
*/
void QCPColorMapData::setKeySize(int keySize)
{
    setSize(keySize, mValueSize);
}

/*!
  Resizes the data array to have \a valueSize cells in the value dimension.

  The current data is discarded and the map cells are set to 0, unless the map had already the
  requested size.

  Setting \a valueSize to zero frees the internal data array and \ref isEmpty returns true.

  \see setValueRange, setSize, setKeySize
*/
void QCPColorMapData::setValueSize(int valueSize)
{
    setSize(mKeySize, valueSize);
}

/*!
  Sets the coordinate ranges the data shall be distributed over. This defines the rectangular area
  covered by the color map in plot coordinates.

  The outer cells will be centered on the range boundaries given to this function. For example, if
  the key size (\ref setKeySize) is 3 and \a keyRange is set to <tt>QCPRange(2, 3)</tt> there will
  be cells centered on the key coordinates 2, 2.5 and 3.

  \see setSize
*/
void QCPColorMapData::setRange(const QCPRange& keyRange, const QCPRange& valueRange)
{
    setKeyRange(keyRange);
    setValueRange(valueRange);
}

/*!
  Sets the coordinate range the data shall be distributed over in the key dimension. Together with
  the value range, This defines the rectangular area covered by the color map in plot coordinates.

  The outer cells will be centered on the range boundaries given to this function. For example, if
  the key size (\ref setKeySize) is 3 and \a keyRange is set to <tt>QCPRange(2, 3)</tt> there will
  be cells centered on the key coordinates 2, 2.5 and 3.

  \see setRange, setValueRange, setSize
*/
void QCPColorMapData::setKeyRange(const QCPRange& keyRange)
{
    mKeyRange = keyRange;
    dataChanged();
}

/*!
  Sets the coordinate range the data shall be distributed over in the value dimension. Together with
  the key range, This defines the rectangular area covered by the color map in plot coordinates.

  The outer cells will be centered on the range boundaries given to this function. For example, if
  the value size (\ref setValueSize) is 3 and \a valueRange is set to <tt>QCPRange(2, 3)</tt> there
  will be cells centered on the value coordinates 2, 2.5 and 3.

  \see setRange, setKeyRange, setSize
*/
void QCPColorMapData::setValueRange(const QCPRange& valueRange)
{
    mValueRange = valueRange;
    dataChanged();
}

/*!
  Sets the data of the cell, which lies at the plot coordinates given by \a key and \a value, to \a
  z.

  \note The QCPColorMap always displays the data at equal key/value intervals, even if the key or
  value axis is set to a logarithmic or symlog scaling. If you want to use QCPColorMap with log
  or symlog axes,
  you shouldn't use the \ref QCPColorMapData::setData method as it uses a linear transformation to
  determine the cell index. Rather directly access the cell index with \ref
  QCPColorMapData::setCell.

  \see setCell, setRange
*/
void QCPColorMapData::setData(double key, double value, double z)
{
    int keyIndex = 0;
    int valueIndex = 0;
    coordToCell(key, value, &keyIndex, &valueIndex);
    if (hasCell(keyIndex, valueIndex))
        setCell(keyIndex, valueIndex, z);
}

/*!
  Sets the data of the cell with indices \a keyIndex and \a valueIndex to \a z. The indices
  enumerate the cells starting from zero, up to the map's size-1 in the respective dimension (see
  \ref setSize).

  In the standard plot configuration (horizontal key axis and vertical value axis, both not
  range-reversed), the cell with indices (0, 0) is in the bottom left corner and the cell with
  indices (keySize-1, valueSize-1) is in the top right corner of the color map.

  \see setData, setSize
*/
void QCPColorMapData::setCell(int keyIndex, int valueIndex, double z)
{
    if (!hasCell(keyIndex, valueIndex))
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << keyIndex << valueIndex;
        return;
    }
    mCells[indexOf(keyIndex, valueIndex)] = z;
    widenDataBounds(z);
    dataChanged();
}

/*!
  Sets the alpha of the color map cell given by \a keyIndex and \a valueIndex to \a alpha. A value
  of 0 for \a alpha results in a fully transparent cell, and a value of 255 results in a fully
  opaque cell.

  If an alpha map doesn't exist yet for this color map data, it will be created here. If you wish
  to restore full opacity and free any allocated memory of the alpha map, call \ref clearAlpha.

  Note that the cell-wise alpha which can be configured here is independent of any alpha configured
  in the color map's gradient (\ref QCPColorGradient). If a cell is affected both by the cell-wise
  and gradient alpha, the alpha values will be blended accordingly during rendering of the color
  map.

  \see fillAlpha, clearAlpha
*/
void QCPColorMapData::setAlpha(int keyIndex, int valueIndex, unsigned char alpha)
{
    if (!hasCell(keyIndex, valueIndex))
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << keyIndex << valueIndex;
        return;
    }
    if (mAlpha.isEmpty() && !tryAllocating([&] { mAlpha.fill(255, mCells.size()); }))
        return;
    mAlpha[indexOf(keyIndex, valueIndex)] = alpha;
    dataChanged();
}

/*!
  Goes through the data and updates the buffered minimum and maximum data values.

  Calling this method is only advised if you are about to call \ref QCPColorMap::rescaleDataRange
  and can not guarantee that the cells holding the maximum or minimum data haven't been overwritten
  with a smaller or larger value respectively, since the buffered maximum/minimum values have been
  updated the last time. Why this is the case is explained in the class description (\ref
  QCPColorMapData).

  Note that the method \ref QCPColorMap::rescaleDataRange provides a parameter \a
  recalculateDataBounds for convenience. Setting this to true will call this method for you, before
  doing the rescale.
*/
void QCPColorMapData::recalculateDataBounds()
{
    double lowest = std::numeric_limits<double>::max();
    double highest = std::numeric_limits<double>::lowest();
    for (const double z : std::as_const(mCells))
    {
        if (!std::isfinite(z))
            continue;
        lowest = std::min(lowest, z);
        highest = std::max(highest, z);
    }
    if (!mCells.isEmpty())
        mDataBounds = lowest <= highest ? QCPRange(lowest, highest) : QCPRange(0, 0);
}

/*!
  Frees the internal data memory.

  This is equivalent to calling \ref setSize "setSize(0, 0)".
*/
void QCPColorMapData::clear()
{
    setSize(0, 0);
}

/*!
  Frees the internal alpha map. The color map will have full opacity again.
*/
void QCPColorMapData::clearAlpha()
{
    if (mAlpha.isEmpty())
        return;
    mAlpha.clear();
    dataChanged();
}

/*!
  Sets all cells to the value \a z.
*/
void QCPColorMapData::fill(double z)
{
    mCells.fill(z);
    // The range recalculateDataBounds() gives when there is no finite value.
    mDataBounds = std::isfinite(z) ? QCPRange(z, z) : QCPRange(0, 0);
    dataChanged();
}

/*!
  Sets the opacity of all color map cells to \a alpha. A value of 0 for \a alpha results in a fully
  transparent color map, and a value of 255 results in a fully opaque color map.

  If you wish to restore opacity to 100% and free any used memory for the alpha map, rather use
  \ref clearAlpha.

  \see setAlpha
*/
void QCPColorMapData::fillAlpha(unsigned char alpha)
{
    if (isEmpty() || !tryAllocating([&] { mAlpha.fill(alpha, mCells.size()); }))
        return;
    dataChanged();
}

/*!
  Transforms plot coordinates given by \a key and \a value to cell indices of this QCPColorMapData
  instance. The resulting cell indices are returned via the output parameters \a keyIndex and \a
  valueIndex.

  The retrieved key/value cell indices can then be used for example with \ref setCell.

  If you are only interested in a key or value index, you may pass \c nullptr as \a valueIndex or
  \a keyIndex.

  \note The QCPColorMap always displays the data at equal key/value intervals, even if the key or
  value axis is set to a logarithmic or symlog scaling. If you want to use QCPColorMap with log
  or symlog axes,
  you shouldn't use the \ref QCPColorMapData::coordToCell method as it uses a linear transformation
  to determine the cell index.

  \see cellToCoord, QCPAxis::coordToPixel
*/
void QCPColorMapData::coordToCell(double key, double value, int* keyIndex, int* valueIndex) const
{
    if (keyIndex)
        *keyIndex = int(
            (key - mKeyRange.lower) / (mKeyRange.upper - mKeyRange.lower) * (mKeySize - 1) + 0.5);
    if (valueIndex)
        *valueIndex = int((value - mValueRange.lower) / (mValueRange.upper - mValueRange.lower)
                              * (mValueSize - 1)
                          + 0.5);
}

/*!
  Transforms cell indices given by \a keyIndex and \a valueIndex to cell indices of this
  QCPColorMapData instance. The resulting coordinates are returned via the output parameters \a key
  and \a value.

  If you are only interested in a key or value coordinate, you may pass \c nullptr as \a key or \a
  value.

  \note The QCPColorMap always displays the data at equal key/value intervals, even if the key or
  value axis is set to a logarithmic or symlog scaling. If you want to use QCPColorMap with log
  or symlog axes,
  you shouldn't use the \ref QCPColorMapData::cellToCoord method as it uses a linear transformation
  to determine the cell index.

  \see coordToCell, QCPAxis::pixelToCoord
*/
void QCPColorMapData::cellToCoord(int keyIndex, int valueIndex, double* key, double* value) const
{
    // A size-1 dimension has no spacing to divide by; its single cell spans
    // the whole range, so its coordinate is the range's midpoint rather
    // than the NaN that keyIndex/double(size-1) would otherwise produce.
    if (key)
        *key = mKeySize > 1 ? keyIndex / double(mKeySize - 1) * (mKeyRange.upper - mKeyRange.lower)
                + mKeyRange.lower
                            : (mKeyRange.lower + mKeyRange.upper) * 0.5;
    if (value)
        *value = mValueSize > 1
            ? valueIndex / double(mValueSize - 1) * (mValueRange.upper - mValueRange.lower)
                + mValueRange.lower
            : (mValueRange.lower + mValueRange.upper) * 0.5;
}

// The data has no layer of its own; the map that draws it is the only thing that can schedule
// the repaint, and its draw() re-renders the image as soon as mDataModified is set. Only the first
// change after a draw marks: while the flag is set a repaint is already pending (joining a layer,
// setData and this function all mark), so a cell-by-cell fill costs one mark, not one per cell.
void QCPColorMapData::dataChanged()
{
    if (mDataModified)
        return;
    mDataModified = true;
    if (mOwner)
        mOwner->update();
}

