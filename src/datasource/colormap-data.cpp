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

//! The cell of \a size on \a range whose centre is nearest to \a coord, in double: past the ends too.
double nearestCell(double coord, const QCPRange& range, int size)
{
    return std::floor((coord - range.lower) / (range.upper - range.lower) * (size - 1) + 0.5);
}

//! False for a NaN too.
bool fitsInt(double value)
{
    return qAbs(value) <= (std::numeric_limits<int>::max)();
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
  Constructs a new QCPColorMapData instance. The instance has \a size.key cells in the key direction
  and \a size.value cells in the value direction. These cells will be displayed by the \ref
  QCPColorMap at the coordinates \a range.key and \a range.value.

  \see setSize, setKeySize, setValueSize, setRange, setKeyRange, setValueRange
*/
QCPColorMapData::QCPColorMapData(QCP::GridSize size, const QCP::Extent& range)
        : mKeyRange(range.key), mValueRange(range.value)
{
    setSize(size);
}

/*!
  Constructs a grid of \a keySize by \a valueSize cells that holds \a cells, row by row: the cell
  (keyIndex, valueIndex) is <tt>cells[valueIndex * keySize + keyIndex]</tt>. The numbers are
  copied, unless \a cells is moved in. \a alpha holds the alpha of each in the same order, or nothing
  when all are opaque. Another number of them is a misuse, and gives an empty grid.
*/
QCPColorMapData::QCPColorMapData(QCP::GridSize size, const QCP::Extent& range,
                                 QVector<double> cells, QVector<unsigned char> alpha)
        : mKeyRange(range.key), mValueRange(range.value)
{
    QCP_CHECK_OR_RETURN(size.key >= 0 && size.value >= 0
                            && cells.size() == qsizetype { size.key } * size.value
                            && (alpha.isEmpty() || alpha.size() == cells.size()),
                        "the number of cells is not the key size times the value size", );
    mKeySize = size.key;
    mValueSize = size.value;
    mCells = std::move(cells);
    mAlpha = std::move(alpha);
    // The caller may keep a pointer to the numbers and go on writing while a job reads them.
    mCells.detach();
    mAlpha.detach();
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
double QCPColorMapData::data(QCP::Data at) const
{
    return cell(coordToCell(at));
}

/* undocumented getter */
double QCPColorMapData::cell(QCP::CellIndex cell) const
{
    return hasCell(cell.key, cell.value) ? mCells.at(indexOf(cell.key, cell.value)) : 0;
}

/*!
  Returns the alpha map value of the cell with the indices \a keyIndex and \a valueIndex.

  If this color map data doesn't have an alpha map (because \ref setAlpha was never called after
  creation or after a call to \ref clearAlpha), returns 255, which corresponds to full opacity.

  \see setAlpha
*/
unsigned char QCPColorMapData::alpha(QCP::CellIndex cell) const
{
    if (mAlpha.isEmpty() || !hasCell(cell.key, cell.value))
        return 255;
    return mAlpha.at(indexOf(cell.key, cell.value));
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
void QCPColorMapData::setSize(QCP::GridSize size)
{
    QCP_CHECK(size.key >= 0 && size.value >= 0, "a size must not be negative");
    int keySize = std::max(size.key, 0);
    int valueSize = std::max(size.value, 0);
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
    setSize(QCP::GridSize { keySize, mValueSize });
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
    setSize(QCP::GridSize { mKeySize, valueSize });
}

/*!
  Sets the coordinate ranges the data shall be distributed over. This defines the rectangular area
  covered by the color map in plot coordinates.

  The outer cells will be centered on the range boundaries given to this function. For example, if
  the key size (\ref setKeySize) is 3 and \a keyRange is set to <tt>QCPRange(2, 3)</tt> there will
  be cells centered on the key coordinates 2, 2.5 and 3.

  \see setSize
*/
void QCPColorMapData::setRange(const QCP::Extent& range)
{
    setKeyRange(range.key);
    setValueRange(range.value);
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
void QCPColorMapData::setData(QCP::Data at, double z)
{
    const QCP::CellIndex cellIndex = coordToCell(at);
    if (hasCell(cellIndex.key, cellIndex.value))
        setCell(cellIndex, z);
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
void QCPColorMapData::setCell(QCP::CellIndex cell, double z)
{
    if (!hasCell(cell.key, cell.value))
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << cell.key << cell.value;
        return;
    }
    mCells[indexOf(cell.key, cell.value)] = z;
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
void QCPColorMapData::setAlpha(QCP::CellIndex cell, unsigned char alpha)
{
    if (!hasCell(cell.key, cell.value))
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << cell.key << cell.value;
        return;
    }
    if (mAlpha.isEmpty() && !tryAllocating([&] { mAlpha.fill(255, mCells.size()); }))
        return;
    mAlpha[indexOf(cell.key, cell.value)] = alpha;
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
    setSize(QCP::GridSize { 0, 0 });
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
  Transforms plot coordinates given by \a at to cell indices of this QCPColorMapData instance.
  The retrieved key/value cell indices can then be used for example with \ref setCell.

  A coordinate outside the range gives the index of a cell that is not there: a negative one, or one
  past the last. A coordinate without a place (not a number, infinite, or on an empty range) gives
  {-1, -1}.

  \note The QCPColorMap always displays the data at equal key/value intervals, even if the key or
  value axis is set to a logarithmic or symlog scaling. If you want to use QCPColorMap with log
  or symlog axes,
  you shouldn't use the \ref QCPColorMapData::coordToCell method as it uses a linear transformation
  to determine the cell index.

  \see cellToCoord, QCPAxis::coordToPixel
*/
QCP::CellIndex QCPColorMapData::coordToCell(QCP::Data at) const
{
    const double key = nearestCell(at.x, mKeyRange, mKeySize);
    const double value = nearestCell(at.y, mValueRange, mValueSize);
    if (!fitsInt(key) || !fitsInt(value))
        return QCP::CellIndex { -1, -1 };
    return QCP::CellIndex { int(key), int(value) };
}

/*!
  Transforms a cell index to coordinates in this QCPColorMapData instance.

  \note The QCPColorMap always displays the data at equal key/value intervals, even if the key or
  value axis is set to a logarithmic or symlog scaling. If you want to use QCPColorMap with log
  or symlog axes,
  you shouldn't use the \ref QCPColorMapData::cellToCoord method as it uses a linear transformation
  to determine the cell index.

  \see coordToCell, QCPAxis::pixelToCoord
*/
QCP::Data QCPColorMapData::cellToCoord(QCP::CellIndex cell) const
{
    // A size-1 dimension has no spacing to divide by; its single cell spans
    // the whole range, so its coordinate is the range's midpoint rather
    // than the NaN that keyIndex/double(size-1) would otherwise produce.
    const double key = mKeySize > 1
        ? cell.key / double(mKeySize - 1) * (mKeyRange.upper - mKeyRange.lower) + mKeyRange.lower
        : (mKeyRange.lower + mKeyRange.upper) * 0.5;
    const double value = mValueSize > 1
        ? cell.value / double(mValueSize - 1) * (mValueRange.upper - mValueRange.lower)
            + mValueRange.lower
        : (mValueRange.lower + mValueRange.upper) * 0.5;
    return QCP::Data { key, value };
}

// Only the first change since the map took the cells asks for a repaint: while the flag is set one is
// already pending, so a cell-by-cell fill costs one request, not one per cell.
void QCPColorMapData::dataChanged()
{
    if (mDataModified)
        return;
    mDataModified = true;
    if (mOwner)
        mOwner->update();
}

