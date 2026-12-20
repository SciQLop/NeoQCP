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

#ifndef QCP_PLOTTABLE1D_H
#define QCP_PLOTTABLE1D_H

#include "core.h"
#include "datacontainer.h"
#include "global.h"
#include "misuse.h"
#include "painting/painter.h"
#include "plottable-draw-utils.h"
#include "plottable.h"

#include <algorithm>
#include <concepts>
#include <ranges>
#include <span>
#include <vector>

class QCPPlottableInterface1D
{
public:
    virtual ~QCPPlottableInterface1D() = default;
    // introduced pure virtual methods:
    [[nodiscard]] virtual qsizetype dataCount() const = 0;
    [[nodiscard]] virtual double dataMainKey(qsizetype index) const = 0;
    [[nodiscard]] virtual double dataSortKey(qsizetype index) const = 0;
    [[nodiscard]] virtual double dataMainValue(qsizetype index) const = 0;
    [[nodiscard]] virtual QCPRange dataValueRange(qsizetype index) const = 0;
    [[nodiscard]] virtual QPointF dataPixelPosition(qsizetype index) const = 0;
    [[nodiscard]] virtual bool sortKeyIsMainKey() const = 0;
    [[nodiscard]] virtual QCPDataSelection selectTestRect(const QRectF& rect, bool onlySelectable) const = 0;
    [[nodiscard]] virtual qsizetype findBegin(double sortKey, bool expandedRange = true) const = 0;
    [[nodiscard]] virtual qsizetype findEnd(double sortKey, bool expandedRange = true) const = 0;
};

template <class DataType, class Base = QCPPlottable>
class QCPPlottable1D
        : public Base,
          public QCPPlottableInterface1D // no QCP_LIB_DECL, template class ends up in header (cpp
                                         // included below)
{
    // No Q_OBJECT macro due to template class

public:
    explicit QCPPlottable1D(QCP::Capabilities required = QCP::capRectangular | QCP::capStraightKey);
    //! One data point per (key, value) pair, sorted by key: the constructor form of setData(), so
    //! that add<T>(keys, values) needs no setData() call. A user type inherits it with
    //! using QCPPlottable1D<D>::QCPPlottable1D;
    template <QCPNumberRange K, QCPNumbersOnly V>
        requires std::constructible_from<DataType, double, double>
    QCPPlottable1D(const K& keys, const V& values);
    virtual ~QCPPlottable1D() override;

    // virtual methods of 1d plottable interface:
    [[nodiscard]] virtual qsizetype dataCount() const override;
    [[nodiscard]] virtual double dataMainKey(qsizetype index) const override;
    [[nodiscard]] virtual double dataSortKey(qsizetype index) const override;
    [[nodiscard]] virtual double dataMainValue(qsizetype index) const override;
    [[nodiscard]] virtual QCPRange dataValueRange(qsizetype index) const override;
    [[nodiscard]] virtual QPointF dataPixelPosition(qsizetype index) const override;
    [[nodiscard]] virtual bool sortKeyIsMainKey() const override;
    [[nodiscard]] virtual QCPDataSelection selectTestRect(const QRectF& rect,
                                            bool onlySelectable) const override;
    [[nodiscard]] virtual qsizetype findBegin(double sortKey, bool expandedRange = true) const override;
    [[nodiscard]] virtual qsizetype findEnd(double sortKey, bool expandedRange = true) const override;

    //! The data container the recording was made from: a new pointer makes the recording stale.
    [[nodiscard]] const void* dataSourceIdentity() const override { return mDataContainer.get(); }

    //! The container's revision: a setter that only fills it still makes the recording stale.
    [[nodiscard]] quint64 dependencyRevision() const override { return mDataContainer->revision(); }


    /*!
      The datum at \a index, in key order. An index the container does not have asks its nearest
      datum, and one on a plottable holding no data at all answers a default one: a hit names an
      index the recording had, so neither happens on that path, and neither can read outside the
      container.
    */
    [[nodiscard]] const DataType& at(qsizetype index) const
    {
        static const DataType none { };
        if (mDataContainer->isEmpty())
            return none;
        // why: MSVC 19.52 /O2 miscompiles a reference-returning qBound here (wrong stack slot).
        const qsizetype last = static_cast<qsizetype>(mDataContainer->size()) - 1;
        const qsizetype clamped = index < 0 ? 0 : (index > last ? last : index);
        return *(mDataContainer->constBegin() + clamped);
    }

protected:
    //! The 1D interface raw (R52): the part is this plottable, which outlives every use of it.
    virtual QCPPlottableInterface1D* doInterface1D() override { return this; }

    // property members:
    QSharedPointer<QCPDataContainer<DataType>> mDataContainer;

    // helpers for subclasses:
    void getDataSegments(QList<QCPDataRange>& selectedSegments,
                         QList<QCPDataRange>& unselectedSegments) const;

    [[nodiscard]] const DataType* dataAt(qsizetype index) const
    {
        if (index >= 0 && index < static_cast<qsizetype>(mDataContainer->size()))
            return &*(mDataContainer->constBegin() + index);
        qDebug() << Q_FUNC_INFO << "Index out of bounds" << index;
        return nullptr;
    }

private:
    Q_DISABLE_COPY_MOVE(QCPPlottable1D)
};

// include implementation in header since it is a class template:
////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPPlottableInterface1D
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPPlottableInterface1D
  \brief Defines an abstract interface for one-dimensional plottables

  This class contains only pure virtual methods which define a common interface to the data
  of one-dimensional plottables.

  For example, it is implemented by the template class \ref QCPPlottable1D (the preferred
  base class for one-dimensional plottables). So if you use that template class as base class of
  your one-dimensional plottable, you won't have to care about implementing the 1d interface
  yourself.

  If your plottable doesn't derive from \ref QCPPlottable1D but still wants to provide a 1d
  interface (e.g. like \ref QCPErrorBars does), you should inherit from both \ref
  QCPPlottable and \ref QCPPlottableInterface1D and accordingly reimplement the pure
  virtual methods of the 1d interface, matching your data container. Also, reimplement \ref
  QCPPlottable::interface1D to return the \c this pointer.

  If you have a \ref QCPPlottable pointer, you can check whether it implements this
  interface by calling \ref QCPPlottable::interface1D and testing it for a non-zero return
  value. If it indeed implements this interface, you may use it to access the plottable's data
  without needing to know the exact type of the plottable or its data point type.
*/

/* start documentation of pure virtual functions */

/*! \fn virtual int QCPPlottableInterface1D::dataCount() const = 0;

  Returns the number of data points of the plottable.
*/

/*! \fn virtual QCPDataSelection QCPPlottableInterface1D::selectTestRect(const QRectF &rect, bool
  onlySelectable) const = 0;

  Returns a data selection containing all the data points of this plottable which are contained (or
  hit by) \a rect. This is used mainly in the selection rect interaction for data selection (\ref
  dataselection "data selection mechanism").

  If \a onlySelectable is true, an empty QCPDataSelection is returned if this plottable is not
  selectable (i.e. if \ref QCPPlottable::setSelectable is \ref QCP::stNone).

  \note \a rect must be a normalized rect (positive or zero width and height). This is especially
  important when using the rect of \ref QCPSelectionRect::accepted, which is not necessarily
  normalized. Use <tt>QRect::normalized()</tt> when passing a rect which might not be normalized.
*/

/*! \fn virtual double QCPPlottableInterface1D::dataMainKey(int index) const = 0

  Returns the main key of the data point at the given \a index.

  What the main key is, is defined by the plottable's data type. See the \ref
  qcpdatacontainer-datatype "QCPDataContainer DataType" documentation for details about this naming
  convention.
*/

/*! \fn virtual double QCPPlottableInterface1D::dataSortKey(int index) const = 0

  Returns the sort key of the data point at the given \a index.

  What the sort key is, is defined by the plottable's data type. See the \ref
  qcpdatacontainer-datatype "QCPDataContainer DataType" documentation for details about this naming
  convention.
*/

/*! \fn virtual double QCPPlottableInterface1D::dataMainValue(int index) const = 0

  Returns the main value of the data point at the given \a index.

  What the main value is, is defined by the plottable's data type. See the \ref
  qcpdatacontainer-datatype "QCPDataContainer DataType" documentation for details about this naming
  convention.
*/

/*! \fn virtual QCPRange QCPPlottableInterface1D::dataValueRange(int index) const = 0

  Returns the value range of the data point at the given \a index.

  What the value range is, is defined by the plottable's data type. See the \ref
  qcpdatacontainer-datatype "QCPDataContainer DataType" documentation for details about this naming
  convention.
*/

/*! \fn virtual QPointF QCPPlottableInterface1D::dataPixelPosition(int index) const = 0

  Returns the pixel position on the widget surface at which the data point at the given \a index
  appears.

  Usually this corresponds to the point of \ref dataMainKey/\ref dataMainValue, in pixel
  coordinates. However, depending on the plottable, this might be a different apparent position
  than just a coord-to-pixel transform of those values. For example, \ref QCPBars apparent data
  values can be shifted depending on their stacking, bar grouping or configured base value.
*/

/*! \fn virtual bool QCPPlottableInterface1D::sortKeyIsMainKey() const = 0

  Returns whether the sort key (\ref dataSortKey) is identical to the main key (\ref dataMainKey).

  What the sort and main keys are, is defined by the plottable's data type. See the \ref
  qcpdatacontainer-datatype "QCPDataContainer DataType" documentation for details about this naming
  convention.
*/

/*! \fn virtual int QCPPlottableInterface1D::findBegin(double sortKey, bool expandedRange) const = 0

  Returns the index of the data point with a (sort-)key that is equal to, just below, or just above
  \a sortKey. If \a expandedRange is true, the data point just below \a sortKey will be considered,
  otherwise the one just above.

  This can be used in conjunction with \ref findEnd to iterate over data points within a given key
  range, including or excluding the bounding data points that are just beyond the specified range.

  If \a expandedRange is true but there are no data points below \a sortKey, 0 is returned.

  If the container is empty, returns 0 (in that case, \ref findEnd will also return 0, so a loop
  using these methods will not iterate over the index 0).

  \see findEnd, QCPDataContainer::findBegin
*/

/*! \fn virtual int QCPPlottableInterface1D::findEnd(double sortKey, bool expandedRange) const = 0

  Returns the index one after the data point with a (sort-)key that is equal to, just above, or
  just below \a sortKey. If \a expandedRange is true, the data point just above \a sortKey will be
  considered, otherwise the one just below.

  This can be used in conjunction with \ref findBegin to iterate over data points within a given
  key range, including the bounding data points that are just below and above the specified range.

  If \a expandedRange is true but there are no data points above \a sortKey, the index just above
  the highest data point is returned.

  If the container is empty, returns 0.

  \see findBegin, QCPDataContainer::findEnd
*/

/* end documentation of pure virtual functions */


////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPPlottable1D
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPPlottable1D
  \brief A template base class for plottables with one-dimensional data

  This template class derives from \ref QCPPlottable and from the abstract interface \ref
  QCPPlottableInterface1D. It serves as a base class for all one-dimensional data (i.e. data with
  one key dimension) held in a QCPDataContainer, such as \ref QCPCurve and \ref QCPBars.

  The template parameter \a DataType is the type of the data points of this plottable (e.g. \ref
  QCPCurveData or \ref QCPBarsData). The main purpose of this base class is to provide the member
  \a mDataContainer (a shared pointer to a \ref QCPDataContainer "QCPDataContainer<DataType>") and
  implement the according virtual methods of the \ref QCPPlottableInterface1D, such that most
  subclassed plottables don't need to worry about this anymore.

  Further, it provides a convenience method for retrieving selected/unselected data segments via
  \ref getDataSegments. This is useful when subclasses implement their \ref draw method and need to
  draw selected segments with a different pen/brush than unselected segments (also see \ref
  QCPSelectionDecorator).

  This class implements basic functionality of \ref QCPPlottableInterface1D::selectTestRect,
  assuming point-like data points, based on the 1D data interface, and hands the base the data
  source and revision its recording is keyed on. A point click is answered by the base, through the
  recording.
*/

/* start documentation of inline functions */

/* end documentation of inline functions */

/*!
  Forwards \a required to the \ref QCPPlottable::QCPPlottable "QCPPlottable" constructor and
  allocates the \a mDataContainer.
*/
template <class DataType, class Base>
QCPPlottable1D<DataType, Base>::QCPPlottable1D(QCP::Capabilities required)
        : Base(required), mDataContainer(new QCPDataContainer<DataType>)
{
}

/*!
  Fills the data container with one \c DataType per (key, value) pair, sorted by key.

  The two ranges are read in step. A length mismatch is misuse: it is reported and the container
  stays empty, as setData() refuses it. This is the constructor form of setData(), for the
  plottables whose data type is made of a key and a value.
*/
template <class DataType, class Base>
template <QCPNumberRange K, QCPNumbersOnly V>
    requires std::constructible_from<DataType, double, double>
QCPPlottable1D<DataType, Base>::QCPPlottable1D(const K& keys, const V& values)
        : QCPPlottable1D()
{
    // Not const: a view such as std::views::filter iterates a non-const object only.
    auto keyRange = qcp::numbers(keys);
    auto valueRange = qcp::numbers(values);
    QVector<DataType> data;
    if constexpr (std::ranges::sized_range<decltype(keyRange)>
                  && std::ranges::sized_range<decltype(valueRange)>)
        data.reserve(static_cast<qsizetype>(std::min<std::size_t>(
            std::ranges::size(keyRange), std::ranges::size(valueRange))));
    auto key = std::ranges::begin(keyRange);
    auto value = std::ranges::begin(valueRange);
    const auto keyEnd = std::ranges::end(keyRange);
    const auto valueEnd = std::ranges::end(valueRange);
    for (; key != keyEnd && value != valueEnd; ++key, ++value)
        data.append(DataType(double(*key), double(*value)));
    QCP_CHECK_OR_RETURN(key == keyEnd && value == valueEnd, "keys and values have different sizes");
    mDataContainer->set(data, false);
}

template <class DataType, class Base>
QCPPlottable1D<DataType, Base>::~QCPPlottable1D()
{
}

/*!
  \copydoc QCPPlottableInterface1D::dataCount
*/
template <class DataType, class Base>
qsizetype QCPPlottable1D<DataType, Base>::dataCount() const
{
    return mDataContainer->size();
}

/*!
  \copydoc QCPPlottableInterface1D::dataMainKey
*/
template <class DataType, class Base>
double QCPPlottable1D<DataType, Base>::dataMainKey(qsizetype index) const
{
    if (auto* d = dataAt(index)) return d->mainKey();
    return 0;
}

/*!
  \copydoc QCPPlottableInterface1D::dataSortKey
*/
template <class DataType, class Base>
double QCPPlottable1D<DataType, Base>::dataSortKey(qsizetype index) const
{
    if (auto* d = dataAt(index)) return d->sortKey();
    return 0;
}

/*!
  \copydoc QCPPlottableInterface1D::dataMainValue
*/
template <class DataType, class Base>
double QCPPlottable1D<DataType, Base>::dataMainValue(qsizetype index) const
{
    if (auto* d = dataAt(index)) return d->mainValue();
    return 0;
}

/*!
  \copydoc QCPPlottableInterface1D::dataValueRange
*/
template <class DataType, class Base>
QCPRange QCPPlottable1D<DataType, Base>::dataValueRange(qsizetype index) const
{
    if (auto* d = dataAt(index)) return d->valueRange();
    return QCPRange(0, 0);
}

/*!
  \copydoc QCPPlottableInterface1D::dataPixelPosition
*/
template <class DataType, class Base>
QPointF QCPPlottable1D<DataType, Base>::dataPixelPosition(qsizetype index) const
{
    if (auto* d = dataAt(index)) return this->coordsToPixels(d->mainKey(), d->mainValue());
    return QPointF();
}

/*!
  \copydoc QCPPlottableInterface1D::sortKeyIsMainKey
*/
template <class DataType, class Base>
bool QCPPlottable1D<DataType, Base>::sortKeyIsMainKey() const
{
    return DataType::sortKeyIsMainKey();
}

/*!
  Implements a rect-selection algorithm assuming the data (accessed via the 1D data interface) is
  point-like. Most subclasses will want to reimplement this method again, to provide a more
  accurate hit test based on the true data visualization geometry.

  \seebaseclassmethod
*/
template <class DataType, class Base>
QCPDataSelection QCPPlottable1D<DataType, Base>::selectTestRect(const QRectF& rect,
                                                                  bool onlySelectable) const
{
    QCPDataSelection result;
    if ((onlySelectable && this->mSelectable == QCP::stNone) || mDataContainer->isEmpty())
        return result;
    if (!this->mSystem)
        return result;
    if (!this->keyAxisRaw() || !this->valueAxisRaw())
    {
        // A system of the user's own hands no key window, and its mapping may fold the key axis:
        // map the whole container once and keep the points whose pixel falls in the rect.
        // simplify: every call maps every point; J-6's box query is the upgrade that narrows the
        // candidates in data space.
        const auto begin = mDataContainer->constBegin();
        const int count = int(mDataContainer->constEnd() - begin);
        const std::size_t size = static_cast<std::size_t>(count);
        std::vector<QPointF> data(size);
        std::vector<QPointF> pixels(size);
        for (std::size_t i = 0; i < size; ++i)
            data[i] = QPointF(begin[int(i)].mainKey(), begin[int(i)].mainValue());
        this->mSystem->transform().map(std::span<const QPointF>(data), std::span<QPointF>(pixels));
        int segmentBegin = -1;
        for (int i = 0; i < count; ++i)
        {
            const bool inside = rect.contains(pixels[std::size_t(i)]);
            if (segmentBegin == -1 && inside)
                segmentBegin = i;
            else if (segmentBegin != -1 && !inside)
            {
                result.addDataRange(QCPDataRange(segmentBegin, i), false);
                segmentBegin = -1;
            }
        }
        if (segmentBegin != -1)
            result.addDataRange(QCPDataRange(segmentBegin, count), false);
        result.simplify();
        return result;
    }

    // convert rect given in pixels to ranges given in plot coordinates:
    double key1, value1, key2, value2;
    this->pixelsToCoords(rect.topLeft(), key1, value1);
    this->pixelsToCoords(rect.bottomRight(), key2, value2);
    QCPRange keyRange(
        key1,
        key2); // QCPRange normalizes internally so we don't have to care about whether key1 < key2
    QCPRange valueRange(value1, value2);
    auto begin = mDataContainer->constBegin();
    auto end = mDataContainer->constEnd();
    if (DataType::sortKeyIsMainKey()) // we can assume that data is sorted by main key, so can
                                      // reduce the searched key interval:
    {
        begin = mDataContainer->findBegin(keyRange.lower, false);
        end = mDataContainer->findEnd(keyRange.upper, false);
    }
    if (begin == end)
        return result;

    int currentSegmentBegin = -1;
    for (auto it = begin; it != end; ++it)
    {
        const bool inRect = valueRange.contains(it->mainValue())
                            && keyRange.contains(it->mainKey());
        const int idx = int(it - mDataContainer->constBegin());
        if (currentSegmentBegin == -1 && inRect)
            currentSegmentBegin = idx;
        else if (currentSegmentBegin != -1 && !inRect)
        {
            result.addDataRange(QCPDataRange(currentSegmentBegin, idx), false);
            currentSegmentBegin = -1;
        }
    }
    // process potential last segment:
    if (currentSegmentBegin != -1)
        result.addDataRange(
            QCPDataRange(currentSegmentBegin, int(end - mDataContainer->constBegin())), false);

    result.simplify();
    return result;
}

/*!
  \copydoc QCPPlottableInterface1D::findBegin
*/
template <class DataType, class Base>
qsizetype QCPPlottable1D<DataType, Base>::findBegin(double sortKey, bool expandedRange) const
{
    return static_cast<qsizetype>(
        mDataContainer->findBegin(sortKey, expandedRange) - mDataContainer->constBegin());
}

/*!
  \copydoc QCPPlottableInterface1D::findEnd
*/
template <class DataType, class Base>
qsizetype QCPPlottable1D<DataType, Base>::findEnd(double sortKey, bool expandedRange) const
{
    return static_cast<qsizetype>(
        mDataContainer->findEnd(sortKey, expandedRange) - mDataContainer->constBegin());
}

/*!
  Splits all data into selected and unselected segments and outputs them via \a selectedSegments
  and \a unselectedSegments, respectively.

  This is useful when subclasses implement their \ref draw method and need to draw selected
  segments with a different pen/brush than unselected segments (also see \ref
  QCPSelectionDecorator).

  \see setSelection
*/
template <class DataType, class Base>
void QCPPlottable1D<DataType, Base>::getDataSegments(
    QList<QCPDataRange>& selectedSegments, QList<QCPDataRange>& unselectedSegments) const
{
    selectedSegments.clear();
    unselectedSegments.clear();
    const auto count = qcp::checkedInt(dataCount(), Q_FUNC_INFO);
    if (!count)
        return;
    if (this->mSelectable == QCP::stWhole) // stWhole selection type draws the entire plottable with
                                     // selected style if this->mSelection isn't empty
    {
        if (this->selected())
            selectedSegments << QCPDataRange(0, *count);
        else
            unselectedSegments << QCPDataRange(0, *count);
    }
    else
    {
        QCPDataSelection sel(this->selection());
        sel.simplify();
        selectedSegments = sel.dataRanges();
        unselectedSegments = sel.inverse(QCPDataRange(0, *count)).dataRanges();
    }
}


/*!
  The handle of a plottable's 1D data interface. The interface has no setters; its reads answer a
  default once the plottable is gone: -1 for an index or a count, 0 for a key, an empty range or
  position, false for sortKeyIsMainKey.
*/
class QCPPlottableInterface1DOps : public QCPPartHandle<QCPPlottable, QCPPlottableInterface1D>
{
public:
    using Base = QCPPartHandle<QCPPlottable, QCPPlottableInterface1D>;
    using Base::Base;

    [[nodiscard]] qsizetype dataCount() const
    {
        return this->read(qsizetype{ -1 }, [](const QCPPlottableInterface1D& i) { return i.dataCount(); });
    }
    [[nodiscard]] double dataMainKey(qsizetype index) const
    {
        return this->read(0.0, [&](const QCPPlottableInterface1D& i) { return i.dataMainKey(index); });
    }
    [[nodiscard]] double dataSortKey(qsizetype index) const
    {
        return this->read(0.0, [&](const QCPPlottableInterface1D& i) { return i.dataSortKey(index); });
    }
    [[nodiscard]] double dataMainValue(qsizetype index) const
    {
        return this->read(0.0,
                          [&](const QCPPlottableInterface1D& i) { return i.dataMainValue(index); });
    }
    [[nodiscard]] QCPRange dataValueRange(qsizetype index) const
    {
        return this->read(QCPRange(),
                          [&](const QCPPlottableInterface1D& i) { return i.dataValueRange(index); });
    }
    [[nodiscard]] QPointF dataPixelPosition(qsizetype index) const
    {
        return this->read(QPointF(), [&](const QCPPlottableInterface1D& i)
                          { return i.dataPixelPosition(index); });
    }
    [[nodiscard]] bool sortKeyIsMainKey() const
    {
        return this->read(false, [](const QCPPlottableInterface1D& i) { return i.sortKeyIsMainKey(); });
    }
    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect, bool onlySelectable) const
    {
        return this->read(QCPDataSelection(), [&](const QCPPlottableInterface1D& i)
                          { return i.selectTestRect(rect, onlySelectable); });
    }
    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const
    {
        return this->read(qsizetype{ -1 }, [&](const QCPPlottableInterface1D& i)
                          { return i.findBegin(sortKey, expandedRange); });
    }
    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const
    {
        return this->read(qsizetype{ -1 }, [&](const QCPPlottableInterface1D& i)
                          { return i.findEnd(sortKey, expandedRange); });
    }
};

#endif // QCP_PLOTTABLE1D_H
