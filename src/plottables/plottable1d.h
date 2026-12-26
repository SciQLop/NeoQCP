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
#include "datasource/held-rows.h"
#include "datasource/rows.h"
#include "datasource/rows-feed.h"
#include "global.h"
#include "misuse.h"
#include "painting/painter.h"
#include "plottable-draw-utils.h"
#include "plottable.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <concepts>
#include <limits>
#include <memory>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

class QCP_LIB_DECL QCPPlottableInterface1D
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

#ifdef QCP_SHIBOKEN_GENERATOR // the Python generator loses every base behind a template: it sees Base itself
template <class DataType, class Base = QCPPlottable>
using QCPPlottable1D = Base;
#else
template <class DataType, class Base = QCPPlottable>
class QCPPlottable1D
        : public Base,
          public QCPPlottableInterface1D // no QCP_LIB_DECL, template class ends up in header (cpp
                                         // included below)
{
    // No Q_OBJECT macro due to template class
    static_assert(qcp::RowOfNumbers<DataType>,
                  "a row of QCPPlottable1D is a struct of doubles, the sort key first, with the functions "
                  "of qcp::RowOfNumbers: keep text, colours and other types beside the plottable, by row");

public:
    using Rows = qcp::Rows<DataType>;

    explicit QCPPlottable1D(QCP::Capabilities required = QCP::capRectangular | QCP::capStraightKey);
    //! One data point per (key, value) pair, sorted by key: the constructor form of setData(), so
    //! that add<T>(keys, values) needs no setData() call. A user type inherits it with
    //! using QCPPlottable1D<D>::QCPPlottable1D;
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPPlottable1D(const K& keys, const V& values)
        requires (qcp::valueColumnsOf<DataType> == 1);
    virtual ~QCPPlottable1D() override;

    // The rows. Each call shows at the next replot, which it queues, and sends dataCommitted(). A sort
    // key that is not finite is a misuse and changes nothing.
    //! Replaces the rows. They are sorted by their sort key unless \a alreadySorted.
    template <std::ranges::input_range R>
        requires std::same_as<std::ranges::range_value_t<R>, DataType>
    void setData(const R& rows, bool alreadySorted = false);
    //! Adds rows, each where its sort key belongs. Like the removals, it needs rows that this
    //! plottable owns: after viewData() or setDataSource() it is a misuse and changes nothing.
    template <std::ranges::input_range R>
        requires std::same_as<std::ranges::range_value_t<R>, DataType>
    void addData(const R& rows, bool alreadySorted = false);
    void addData(const DataType& row);
    //! Removes the rows whose sort key is below \a sortKey: a rolling window.
    void removeDataBefore(double sortKey);
    //! Removes the rows whose sort key is above \a sortKey.
    void removeDataAfter(double sortKey);
    //! Removes the rows whose sort key lies in [\a from, \a to], both bounds included: twice the same
    //! key removes the rows at that key.
    void removeData(double from, double to);
    //! Shows the caller's own arrays, without a copy: the sort keys, in order, then one array per other
    //! member of the row (all of one type), then the qcp::Keeper that owns them, as in
    //! <tt>curve->viewData(t, x, y, keeper)</tt>. They must stay still until the keeper is let go.
    template <typename Keys, typename... ColumnsThenKeeper>
        requires qcp::detail::ViewableArray<Keys>
                 && (qcp::detail::areColumnsThenKeeper<qcp::valueColumnsOf<DataType>, ColumnsThenKeeper...>())
    void viewData(Keys&& sortKeys, ColumnsThenKeeper&&... columnsThenKeeper);
    //! Shows the rows of \a source, which has one value column per member after the sort key. Null
    //! removes them all.
    void setDataSource(std::shared_ptr<QCPDataSource> source);

    /*!
      The row at \a index, in the order of the sort keys. An index outside asks its nearest row, and
      a plottable without rows answers a default one.
    */
    [[nodiscard]] DataType at(qsizetype index) const;
    //! All rows, to iterate over. They stay as they are now, whatever happens to the plottable; rows of
    //! viewData() or setDataSource() only as long as their owner leaves them alone.
    [[nodiscard]] Rows rows() const;
    //! What a worker thread sends rows through (see QCPRowsFeed). Called on the plot's thread. It is not
    //! connected when the plottable is already removed.
    [[nodiscard]] QCPRowsFeed<QCPPlottable1D> feed();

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

    //! The source the recording was made from: a new pointer makes the recording stale.
    [[nodiscard]] const void* dataSourceIdentity() const override { return mRows.source().get(); }

    //! Bumped by every data call: an edit in place makes the recording stale too.
    [[nodiscard]] quint64 dependencyRevision() const override { return mRows.revision(); }

protected:
    //! The 1D interface raw (R52): the part is this plottable, which outlives every use of it.
    virtual QCPPlottableInterface1D* doInterface1D() override { return this; }

    // helpers for subclasses:
    void getDataSegments(QList<QCPDataRange>& selectedSegments,
                         QList<QCPDataRange>& unselectedSegments) const;

    //! The rows as they are, for a read that ends before the next edit: cheaper than \ref rows().
    [[nodiscard]] Rows currentRows() const { return Rows(mRows.source()); }
    [[nodiscard]] bool hasRows() const { return mRows.size() > 0; }
    //! Whether there is a row at \a index; one that is not there is noted in the debug output.
    [[nodiscard]] bool holdsRow(qsizetype index) const
    {
        if (index >= 0 && index < mRows.size())
            return true;
        qDebug() << Q_FUNC_INFO << "Index out of bounds" << index;
        return false;
    }

    // What the setData() and addData() with named columns call. The columns are the members of the row
    // after the sort key, in order. False when the rows are refused, which is reported.
    bool setColumns(const QVector<double>& sortKeys, const std::vector<QVector<double>>& columns,
                    bool alreadySorted);
    bool setColumns(std::vector<double> sortKeys, std::vector<std::vector<double>> columns,
                    bool alreadySorted);
    bool addColumns(const QVector<double>& sortKeys, std::vector<QVector<double>> columns,
                    bool alreadySorted);
    bool addRow(const DataType& row);
    //! Runs after every change of the rows, before anybody is told.
    virtual void rowsChanged() { }
    //! Runs before rowsChanged() when rows went, for a subclass that keeps more than the rows: those
    //! whose sort key lies in [\a from, \a to], which is everything when the rows were replaced.
    virtual void rowsRemoved(double /*from*/, double /*to*/) { }
    using Base::beginTeardown;

private:
    Q_DISABLE_COPY_MOVE(QCPPlottable1D)

    using Growable = QCPGrowableDataSource;

    void announceNewRows();
    template <typename Edit>
    bool edit(Edit&& change);
    template <typename Removal>
    void remove(double from, double to, Removal&& removal);
    void announceRows();
    [[nodiscard]] static qcp::RowNumbers<DataType> numbersOf(const DataType& row);

    qcp::detail::HeldRows mRows;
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
  virtual methods of the 1d interface. Also, reimplement \ref
  QCPPlottable::interface1D to return the \c this pointer.

  If you have a \ref QCPPlottable pointer, you can check whether it implements this
  interface by calling \ref QCPPlottable::interface1D and testing it for a non-zero return
  value. If it indeed implements this interface, you may use it to access the plottable's data
  without needing to know the exact type of the plottable or its data point type.
*/

/* start documentation of pure virtual functions */

/*! \fn virtual qsizetype QCPPlottableInterface1D::dataCount() const = 0;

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

/*! \fn virtual double QCPPlottableInterface1D::dataMainKey(qsizetype index) const = 0

  Returns the main key of the data point at the given \a index.

  What the main key is, is defined by the plottable's data type. See \ref
  qcp::RowOfNumbers.
*/

/*! \fn virtual double QCPPlottableInterface1D::dataSortKey(qsizetype index) const = 0

  Returns the sort key of the data point at the given \a index.

  What the sort key is, is defined by the plottable's data type. See \ref
  qcp::RowOfNumbers.
*/

/*! \fn virtual double QCPPlottableInterface1D::dataMainValue(qsizetype index) const = 0

  Returns the main value of the data point at the given \a index.

  What the main value is, is defined by the plottable's data type. See \ref
  qcp::RowOfNumbers.
*/

/*! \fn virtual QCPRange QCPPlottableInterface1D::dataValueRange(qsizetype index) const = 0

  Returns the value range of the data point at the given \a index.

  What the value range is, is defined by the plottable's data type. See \ref
  qcp::RowOfNumbers.
*/

/*! \fn virtual QPointF QCPPlottableInterface1D::dataPixelPosition(qsizetype index) const = 0

  Returns the pixel position on the widget surface at which the data point at the given \a index
  appears.

  Usually this corresponds to the point of \ref dataMainKey/\ref dataMainValue, in pixel
  coordinates. However, depending on the plottable, this might be a different apparent position
  than just a coord-to-pixel transform of those values. For example, \ref QCPBars apparent data
  values can be shifted depending on their stacking, bar grouping or configured base value.
*/

/*! \fn virtual bool QCPPlottableInterface1D::sortKeyIsMainKey() const = 0

  Returns whether the sort key (\ref dataSortKey) is identical to the main key (\ref dataMainKey).

  What the sort and main keys are, is defined by the plottable's data type. See \ref
  qcp::RowOfNumbers.
*/

/*! \fn virtual qsizetype QCPPlottableInterface1D::findBegin(double sortKey, bool expandedRange) const = 0

  Returns the index of the data point with a (sort-)key that is equal to, just below, or just above
  \a sortKey. If \a expandedRange is true, the data point just below \a sortKey will be considered,
  otherwise the one just above.

  This can be used in conjunction with \ref findEnd to iterate over data points within a given key
  range, including or excluding the bounding data points that are just beyond the specified range.

  If \a expandedRange is true but there are no data points below \a sortKey, 0 is returned.

  If there are no data, returns 0 (in that case, \ref findEnd will also return 0, so a loop
  using these methods will not iterate over the index 0).

  \see findEnd
*/

/*! \fn virtual qsizetype QCPPlottableInterface1D::findEnd(double sortKey, bool expandedRange) const = 0

  Returns the index one after the data point with a (sort-)key that is equal to, just above, or
  just below \a sortKey. If \a expandedRange is true, the data point just above \a sortKey will be
  considered, otherwise the one just below.

  This can be used in conjunction with \ref findBegin to iterate over data points within a given
  key range, including the bounding data points that are just below and above the specified range.

  If \a expandedRange is true but there are no data points above \a sortKey, the index just above
  the highest data point is returned.

  If there are no data, returns 0.

  \see findBegin
*/

/* end documentation of pure virtual functions */


////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPPlottable1D
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPPlottable1D
  \brief A template base class for plottables with one-dimensional data

  This template class derives from \ref QCPPlottable and from the abstract interface \ref
  QCPPlottableInterface1D. It serves as a base class for all one-dimensional data (i.e. data with
  one key dimension), such as \ref QCPCurve and \ref QCPBars.

  The template parameter \a DataType is the type of the data points of this plottable (e.g. \ref
  QCPCurveData or \ref QCPBarsData): a struct of doubles, the sort key first (\ref
  qcp::RowOfNumbers). The base keeps one column of numbers per member, takes the user's data calls,
  and implements the according virtual methods of the \ref QCPPlottableInterface1D. A subclass reads
  its data as rows, with \ref currentRows while it draws and \ref at for a single one.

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
  Forwards \a required to the \ref QCPPlottable::QCPPlottable "QCPPlottable" constructor.
*/
template <class DataType, class Base>
QCPPlottable1D<DataType, Base>::QCPPlottable1D(QCP::Capabilities required)
        : Base(required)
{
}

/*!
  One \c DataType per (key, value) pair, sorted by key.

  A length mismatch is misuse: it is reported and there are no data, as setData() refuses it. This is
  the constructor form of setData(), for the plottables whose data type is a key and a value.
*/
template <class DataType, class Base>
template <QCPNumberRange K, QCPNumbersOnly V>
QCPPlottable1D<DataType, Base>::QCPPlottable1D(const K& keys, const V& values)
    requires (qcp::valueColumnsOf<DataType> == 1)
        : QCPPlottable1D()
{
    std::vector<double> sortKeys = qcp::toDoubles(keys);
    std::vector<double> column = qcp::toDoubles(values);
    QCP_CHECK_OR_RETURN(qcp::sameSize(sortKeys, column), "keys and values have different sizes");
    std::vector<std::vector<double>> columns;
    columns.push_back(std::move(column));
    setColumns(std::move(sortKeys), std::move(columns), false);
}

template <class DataType, class Base>
QCPPlottable1D<DataType, Base>::~QCPPlottable1D()
{
    beginTeardown(this);
    this->closeFeed(); // an event loop a slot opens below must not feed what is left of the plottable
}

template <class DataType, class Base>
QCPRowsFeed<QCPPlottable1D<DataType, Base>> QCPPlottable1D<DataType, Base>::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return { this->feedChannel(), this };
}

template <class DataType, class Base>
qcp::RowNumbers<DataType> QCPPlottable1D<DataType, Base>::numbersOf(const DataType& row)
{
    static const bool sortKeyIsFirst
        = std::bit_cast<qcp::RowNumbers<DataType>>(DataType::fromSortKey(1.0))[0] == 1.0;
    QCP_CHECK(sortKeyIsFirst, "the sort key must be the first member of the row type");
    return std::bit_cast<qcp::RowNumbers<DataType>>(row);
}

template <class DataType, class Base>
void QCPPlottable1D<DataType, Base>::announceNewRows()
{
    constexpr double infinity = std::numeric_limits<double>::infinity();
    rowsRemoved(-infinity, infinity);
    announceRows();
}

template <class DataType, class Base>
void QCPPlottable1D<DataType, Base>::announceRows()
{
    const QCPEmissionScope scope;
    rowsChanged();
    this->update();
    this->emitDataCommitted();
}

template <class DataType, class Base>
template <typename Edit>
bool QCPPlottable1D<DataType, Base>::edit(Edit&& change)
{
    if (!mRows.edit(change))
        return false;
    announceRows();
    return true;
}

template <class DataType, class Base>
template <typename Removal>
void QCPPlottable1D<DataType, Base>::remove(double from, double to, Removal&& removal)
{
    edit(
        [&](Growable& rows)
        {
            if (!removal(rows))
                return false;
            rowsRemoved(from, to);
            return true;
        });
}

template <class DataType, class Base>
bool QCPPlottable1D<DataType, Base>::setColumns(std::vector<double> sortKeys,
                                                std::vector<std::vector<double>> columns,
                                                bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(columns.size() == std::size_t(qcp::valueColumnsOf<DataType>),
                        "the rows need one array for each number of the row type", false);
    if (!mRows.own(std::move(sortKeys), std::move(columns), alreadySorted))
        return false;
    announceNewRows();
    return true;
}

template <class DataType, class Base>
bool QCPPlottable1D<DataType, Base>::setColumns(const QVector<double>& sortKeys,
                                                const std::vector<QVector<double>>& columns,
                                                bool alreadySorted)
{
    return setColumns(std::vector<double>(sortKeys.begin(), sortKeys.end()),
                      qcp::detail::copiesOf(columns), alreadySorted);
}

template <class DataType, class Base>
bool QCPPlottable1D<DataType, Base>::addColumns(const QVector<double>& sortKeys,
                                                std::vector<QVector<double>> columns,
                                                bool alreadySorted)
{
    return edit([&](Growable& rows)
                { return rows.append(sortKeys, std::move(columns), alreadySorted); });
}

template <class DataType, class Base>
bool QCPPlottable1D<DataType, Base>::addRow(const DataType& row)
{
    const auto numbers = numbersOf(row);
    return edit([&](Growable& rows) { return rows.append(numbers[0], std::span(numbers).subspan(1)); });
}

template <class DataType, class Base>
template <std::ranges::input_range R>
    requires std::same_as<std::ranges::range_value_t<R>, DataType>
void QCPPlottable1D<DataType, Base>::setData(const R& rows, bool alreadySorted)
{
    std::vector<double> sortKeys;
    std::vector<std::vector<double>> columns(qcp::valueColumnsOf<DataType>);
    for (const DataType& row : rows)
    {
        const auto numbers = numbersOf(row);
        sortKeys.push_back(numbers[0]);
        for (std::size_t c = 0; c < columns.size(); ++c)
            columns[c].push_back(numbers[c + 1]);
    }
    setColumns(std::move(sortKeys), std::move(columns), alreadySorted);
}

template <class DataType, class Base>
template <std::ranges::input_range R>
    requires std::same_as<std::ranges::range_value_t<R>, DataType>
void QCPPlottable1D<DataType, Base>::addData(const R& rows, bool alreadySorted)
{
    QVector<double> sortKeys;
    std::vector<QVector<double>> columns(qcp::valueColumnsOf<DataType>);
    for (const DataType& row : rows)
    {
        const auto numbers = numbersOf(row);
        sortKeys.append(numbers[0]);
        for (std::size_t c = 0; c < columns.size(); ++c)
            columns[c].append(numbers[c + 1]);
    }
    addColumns(sortKeys, std::move(columns), alreadySorted);
}

template <class DataType, class Base>
void QCPPlottable1D<DataType, Base>::addData(const DataType& row)
{
    addRow(row);
}

template <class DataType, class Base>
void QCPPlottable1D<DataType, Base>::removeDataBefore(double sortKey)
{
    QCP_CHECK_OR_RETURN(!std::isnan(sortKey), "a NaN key bounds no rows: nothing to remove");
    constexpr double infinity = std::numeric_limits<double>::infinity();
    remove(-infinity, std::nextafter(sortKey, -infinity),
           [&](Growable& rows) { return rows.removeBefore(sortKey); });
}

template <class DataType, class Base>
void QCPPlottable1D<DataType, Base>::removeDataAfter(double sortKey)
{
    QCP_CHECK_OR_RETURN(!std::isnan(sortKey), "a NaN key bounds no rows: nothing to remove");
    constexpr double infinity = std::numeric_limits<double>::infinity();
    remove(std::nextafter(sortKey, infinity), infinity,
           [&](Growable& rows) { return rows.removeAfter(sortKey); });
}

template <class DataType, class Base>
void QCPPlottable1D<DataType, Base>::removeData(double from, double to)
{
    QCP_CHECK_OR_RETURN(!std::isnan(from) && !std::isnan(to),
                        "a NaN key bounds no rows: nothing to remove");
    remove(from, to, [&](Growable& rows) { return rows.removeBetween(from, to); });
}

template <class DataType, class Base>
template <typename Keys, typename... ColumnsThenKeeper>
    requires qcp::detail::ViewableArray<Keys>
             && (qcp::detail::areColumnsThenKeeper<qcp::valueColumnsOf<DataType>, ColumnsThenKeeper...>())
void QCPPlottable1D<DataType, Base>::viewData(Keys&& sortKeys, ColumnsThenKeeper&&... columnsThenKeeper)
{
    const auto keys = qcp::detail::viewOf(sortKeys);
    const auto arguments = std::forward_as_tuple(columnsThenKeeper...);
    auto columns = [&]<std::size_t... Column>(std::index_sequence<Column...>)
    {
        return std::vector { qcp::detail::viewOf(std::get<Column>(arguments))... };
    }(std::make_index_sequence<sizeof...(ColumnsThenKeeper) - 1> {});
    QCP_CHECK_OR_RETURN(std::ranges::all_of(columns, [&](const auto& column)
                                            { return column.size() == keys.size(); }),
                        "the sort keys and a column have different sizes");
    using Source = QCPSoADataSource<std::remove_const_t<decltype(keys)>,
                                         typename decltype(columns)::value_type>;
    setDataSource(std::make_shared<Source>(
        keys, std::move(columns), qcp::Keeper(std::get<sizeof...(ColumnsThenKeeper) - 1>(arguments))));
}

template <class DataType, class Base>
void QCPPlottable1D<DataType, Base>::setDataSource(std::shared_ptr<QCPDataSource> source)
{
    QCP_CHECK_OR_RETURN(!source || source->columnCount() == qcp::valueColumnsOf<DataType>,
                        "the source needs one value column per member of the row after the sort key");
    mRows.show(std::move(source));
    announceNewRows();
}

template <class DataType, class Base>
DataType QCPPlottable1D<DataType, Base>::at(qsizetype index) const
{
    const qsizetype count = mRows.size();
    if (count == 0)
        return DataType {};
    const qsizetype i = std::clamp(index, qsizetype{0}, count - 1);
    qcp::RowNumbers<DataType> numbers;
    numbers[0] = mRows.source()->keyAt(i);
    for (int c = 0; c < qcp::valueColumnsOf<DataType>; ++c)
        numbers[static_cast<std::size_t>(c) + 1] = mRows.source()->valueAt(c, i);
    return std::bit_cast<DataType>(numbers);
}

template <class DataType, class Base>
typename QCPPlottable1D<DataType, Base>::Rows QCPPlottable1D<DataType, Base>::rows() const
{
    return Rows(mRows.lasting());
}

/*!
  \copydoc QCPPlottableInterface1D::dataCount
*/
template <class DataType, class Base>
qsizetype QCPPlottable1D<DataType, Base>::dataCount() const
{
    return mRows.size();
}

/*!
  \copydoc QCPPlottableInterface1D::dataMainKey
*/
template <class DataType, class Base>
double QCPPlottable1D<DataType, Base>::dataMainKey(qsizetype index) const
{
    return holdsRow(index) ? at(index).mainKey() : 0;
}

/*!
  \copydoc QCPPlottableInterface1D::dataSortKey
*/
template <class DataType, class Base>
double QCPPlottable1D<DataType, Base>::dataSortKey(qsizetype index) const
{
    return holdsRow(index) ? at(index).sortKey() : 0;
}

/*!
  \copydoc QCPPlottableInterface1D::dataMainValue
*/
template <class DataType, class Base>
double QCPPlottable1D<DataType, Base>::dataMainValue(qsizetype index) const
{
    return holdsRow(index) ? at(index).mainValue() : 0;
}

/*!
  \copydoc QCPPlottableInterface1D::dataValueRange
*/
template <class DataType, class Base>
QCPRange QCPPlottable1D<DataType, Base>::dataValueRange(qsizetype index) const
{
    return holdsRow(index) ? at(index).valueRange() : QCPRange(0, 0);
}

/*!
  \copydoc QCPPlottableInterface1D::dataPixelPosition
*/
template <class DataType, class Base>
QPointF QCPPlottable1D<DataType, Base>::dataPixelPosition(qsizetype index) const
{
    if (!holdsRow(index))
        return QPointF();
    const DataType row = at(index);
    return this->coordsToPixels(row.mainKey(), row.mainValue());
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
    if ((onlySelectable && this->mSelectable == QCP::stNone) || !hasRows())
        return result;
    if (!this->mSystem)
        return result;
    if (!this->keyAxisRaw() || !this->valueAxisRaw())
    {
        // A system of the user's own hands no key window, and its mapping may fold the key axis:
        // map the whole container once and keep the points whose pixel falls in the rect.
        // simplify: every call maps every point; J-6's box query is the upgrade that narrows the
        // candidates in data space.
        const Rows rows = currentRows();
        const auto begin = rows.begin();
        const qsizetype count = rows.size();
        const std::size_t size = static_cast<std::size_t>(count);
        std::vector<QPointF> data(size);
        std::vector<QPointF> pixels(size);
        for (std::size_t i = 0; i < size; ++i)
            data[i] = QPointF(begin[qsizetype(i)].mainKey(), begin[qsizetype(i)].mainValue());
        this->mSystem->transform().map(std::span<const QPointF>(data), std::span<QPointF>(pixels));
        qsizetype segmentBegin = -1;
        for (qsizetype i = 0; i < count; ++i)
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
    const Rows rows = currentRows();
    auto begin = rows.begin();
    auto end = rows.end();
    if (DataType::sortKeyIsMainKey()) // we can assume that data is sorted by main key, so can
                                      // reduce the searched key interval:
    {
        begin = rows.findBegin(keyRange.lower, false);
        end = rows.findEnd(keyRange.upper, false);
    }
    if (begin == end)
        return result;

    qsizetype currentSegmentBegin = -1;
    for (auto it = begin; it != end; ++it)
    {
        const DataType row = *it;
        const bool inRect = valueRange.contains(row.mainValue()) && keyRange.contains(row.mainKey());
        const qsizetype idx = it.index();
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
            QCPDataRange(currentSegmentBegin, end.index()), false);

    result.simplify();
    return result;
}

/*!
  \copydoc QCPPlottableInterface1D::findBegin
*/
template <class DataType, class Base>
qsizetype QCPPlottable1D<DataType, Base>::findBegin(double sortKey, bool expandedRange) const
{
    return mRows.source()->findBegin(sortKey, expandedRange);
}

/*!
  \copydoc QCPPlottableInterface1D::findEnd
*/
template <class DataType, class Base>
qsizetype QCPPlottable1D<DataType, Base>::findEnd(double sortKey, bool expandedRange) const
{
    return mRows.source()->findEnd(sortKey, expandedRange);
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
    const qsizetype count = dataCount();
    if (count == 0)
        return;
    if (this->mSelectable == QCP::stWhole) // stWhole selection type draws the entire plottable with
                                     // selected style if this->mSelection isn't empty
    {
        if (this->selected())
            selectedSegments << QCPDataRange(0, count);
        else
            unselectedSegments << QCPDataRange(0, count);
    }
    else
    {
        QCPDataSelection sel(this->selection());
        sel.simplify();
        selectedSegments = sel.dataRanges();
        unselectedSegments = sel.inverse(QCPDataRange(0, count)).dataRanges();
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
#endif // QCP_SHIBOKEN_GENERATOR

#endif // QCP_PLOTTABLE1D_H
