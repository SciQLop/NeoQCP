#pragma once
#include "../plottables/plottable-colormap.h"
#include "../plottables/plottable-graph.h"
#include "../plottables/plottable-histogram2d.h"
#include "feed-channel.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <ranges>
#include <source_location>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace qcp::detail
{
//! The one way every feed method queues its call. \a where is the feed method the user called: it
//! names the misuse of a call the plottable refuses, reported on the plot's thread.
template <class Plottable, class Feed>
void post(const Feed& feed, std::function<void(Plottable&)> call, std::source_location where)
{
    postToPlottable(
        feed,
        [call = std::move(call)](QCPPlottable& plottable)
        { call(static_cast<Plottable&>(plottable)); },
        where);
}

//! Queues an append of \a rows, which waits while a big graph has no room for them (see waitForRoom()).
//! \a append runs once, when the wait is over: it may move its rows away.
template <class Append>
void postAppend(const QCPGraphFeed& feed, qsizetype rows, Append append, std::source_location where)
{
    post<QCPGraph>(
        feed,
        [rows, append = std::move(append)](QCPGraph& graph) mutable
        {
            if (!waitForRoom(graph, rows))
                append(graph);
        },
        where);
}

//! A QVector copy shares the buffer of the original, or borrows a raw one, and the caller may go on
//! writing there: \a numbers gets a buffer of its own, on the calling thread.
template <class T>
[[nodiscard]] QVector<T> owned(QVector<T> numbers)
{
    numbers.detach();
    return numbers;
}

//! \a range as a container a queued call can hold: moved or copied when it owns its numbers, read
//! into a vector when it only views them.
template <IndexableNumericRange Range>
[[nodiscard]] auto owned(Range&& range)
{
    using Container = std::remove_cvref_t<Range>;
    if constexpr (OwnStorage<Container>)
        return Container(std::forward<Range>(range));
    else
    {
        std::vector<std::ranges::range_value_t<Container>> copy;
        copy.reserve(static_cast<std::size_t>(std::ranges::distance(range)));
        std::ranges::copy(range, std::back_inserter(copy));
        return copy;
    }
}

template <class T>
[[nodiscard]] std::vector<QVector<T>> ownedColumns(std::vector<QVector<T>>&& columns)
{
    for (QVector<T>& column : columns)
        column = owned(std::move(column));
    return std::move(columns);
}

template <IndexableNumericRange Column>
[[nodiscard]] auto ownedColumns(std::vector<Column>&& columns)
{
    if constexpr (OwnStorage<Column>)
        return std::move(columns);
    else
    {
        std::vector<decltype(owned(std::declval<Column&>()))> copies;
        copies.reserve(columns.size());
        for (Column& column : columns)
            copies.push_back(owned(column));
        return copies;
    }
}
} // namespace qcp::detail

/*!
  What a worker thread holds to send data to a plottable: a small value, free to copy and to use from
  any thread. The plottable's \c feed() makes one, on the plot's thread.

  Each call is queued and runs on the plot's thread, in the order the calls were made. Once the
  plottable is removed or deleted, \ref connected is false and further calls are dropped quietly.
  A default-constructed feed names no plottable: calling it is a misuse.
*/
class QCP_LIB_DECL QCPDataFeed
{
public:
    QCPDataFeed() = default;

    //! Whether calls still reach the plottable. Another thread may remove it right after the answer.
    [[nodiscard]] bool connected() const;

protected:
    QCPDataFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPPlottable* plottable);

private:
    friend void qcp::detail::postToPlottable(const QCPDataFeed& feed,
                                             std::function<void(QCPPlottable&)> call,
                                             const std::source_location& where);

    std::shared_ptr<qcp::detail::FeedChannel> mChannel; // null: a plottable that was gone already
    QCPPlottable* mPlottable = nullptr; // only a call the channel runs may dereference it
};

/*!
  The data calls of a \ref QCPGraph, from any thread (see \ref QCPGraph::feed). Each does what the
  graph's own method does, later, on the plot's thread. Data the graph refuses is reported there too.
  When a big graph has no room for appended rows, addData() waits while a worker copies the rows to a
  larger block of memory, and the calls behind it wait too.
  setData() copies borrowed ranges (spans, views) before it returns, so it also takes borrowed
  columns of other types than double, which QCPGraph::setData() does not compile.
*/
class QCP_LIB_DECL QCPGraphFeed : public QCPDataFeed
{
public:
    QCPGraphFeed() = default;

    // The ranges are read before the call returns; a container handed over as an rvalue is moved.
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    void setData(KC&& keys, std::vector<VC>&& valueColumns, bool alreadySorted = false) const
    {
        qcp::detail::post<QCPGraph>(
            *this,
            [keys = qcp::detail::owned(std::forward<KC>(keys)),
             columns = qcp::detail::ownedColumns(std::move(valueColumns)),
             alreadySorted](QCPGraph& graph) mutable
            { graph.setData(std::move(keys), std::move(columns), alreadySorted); },
            std::source_location::current());
    }
    template <QCPNumberRange K, QCPColumns C>
    void setData(const K& keys, const C& columns, bool alreadySorted = false) const
    {
        setData(qcp::toDoubles(keys), qcp::detail::toColumnsOfDoubles(columns), alreadySorted);
    }
    template <QCPNumberRange K, QCPNumbersOnly V>
    void setData(const K& keys, const V& values, bool alreadySorted = false) const
    {
        setData(qcp::toDoubles(keys), qcp::toDoubles(values), alreadySorted);
    }
    void setData(const QVector<double>& keys, const QVector<double>& values,
                 bool alreadySorted = false) const;
    void setData(std::vector<double> keys, std::vector<double> values,
                 bool alreadySorted = false) const;
    void setData(std::initializer_list<double> keys, std::initializer_list<double> values,
                 bool alreadySorted = false) const;

    void addData(const QVector<double>& keys, const QVector<double>& values,
                 bool alreadySorted = false) const;
    void addData(double key, double value) const;
    void addData(const QVector<double>& keys, std::vector<QVector<double>> columns,
                 bool alreadySorted = false) const;
    //! \a values is copied before the call returns.
    void addData(double key, std::span<const double> values) const;
    void removeDataBefore(double key) const;
    void removeDataAfter(double key) const;
    void removeData(double fromKey, double toKey) const;

    //! The viewed buffer must stay still from this call on, until \a keeper is let go.
    template <typename K, typename V>
    void viewData(std::span<const K> keys, std::vector<std::span<const V>> valueColumns,
                  qcp::Keeper keeper) const
    {
        qcp::detail::post<QCPGraph>(
            *this,
            [keys, columns = std::move(valueColumns), keeper = std::move(keeper)](
                QCPGraph& graph) mutable
            { graph.viewData(keys, std::move(columns), std::move(keeper)); },
            std::source_location::current());
    }
    template <typename K, typename V>
    void viewRowMajorData(std::span<const K> keys, const V* values, qsizetype columns,
                          qsizetype stride, qcp::Keeper keeper) const
    {
        qcp::detail::post<QCPGraph>(
            *this,
            [keys, values, columns, stride, keeper = std::move(keeper)](QCPGraph& graph) mutable
            { graph.viewRowMajorData(keys, values, columns, stride, std::move(keeper)); },
            std::source_location::current());
    }

    void setDataSource(std::unique_ptr<QCPMultiDataSource> source) const;
    void setDataSource(std::shared_ptr<QCPMultiDataSource> source) const;

private:
    friend class QCPGraph;
    QCPGraphFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPGraph* graph);
};

/*!
  The data calls of a \ref QCPHistogram2D, from any thread (see \ref QCPHistogram2D::feed). Each
  does what the histogram's own method does, later, on the plot's thread. setData() also takes
  borrowed ranges (spans, views): it copies them before it returns.
*/
class QCP_LIB_DECL QCPHistogram2DFeed : public QCPDataFeed
{
public:
    QCPHistogram2DFeed() = default;

    //! The ranges are read before the call returns; a container handed over as an rvalue is moved.
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    void setData(KC&& keys, VC&& values) const
    {
        qcp::detail::post<QCPHistogram2D>(
            *this,
            [keys = qcp::detail::owned(std::forward<KC>(keys)),
             values = qcp::detail::owned(std::forward<VC>(values))](
                QCPHistogram2D& histogram) mutable
            { histogram.setData(std::move(keys), std::move(values)); },
            std::source_location::current());
    }

    //! The viewed buffers must stay still from this call on, until \a keeper is let go.
    template <typename K, typename V>
    void viewData(const K* keys, const V* values, qsizetype count, qcp::Keeper keeper) const
    {
        qcp::detail::post<QCPHistogram2D>(
            *this,
            [keys, values, count, keeper = std::move(keeper)](QCPHistogram2D& histogram) mutable
            { histogram.viewData(keys, values, count, std::move(keeper)); },
            std::source_location::current());
    }
    template <typename K, typename V>
    void viewData(std::span<const K> keys, std::span<const V> values, qcp::Keeper keeper) const
    {
        qcp::detail::post<QCPHistogram2D>(
            *this,
            [keys, values, keeper = std::move(keeper)](QCPHistogram2D& histogram) mutable
            { histogram.viewData(keys, values, std::move(keeper)); },
            std::source_location::current());
    }

    void setDataSource(std::shared_ptr<QCPDataSource> source) const;
    void setDataSource(std::unique_ptr<QCPDataSource> source) const;

private:
    friend class QCPHistogram2D;
    QCPHistogram2DFeed(std::shared_ptr<qcp::detail::FeedChannel> channel,
                       QCPHistogram2D* histogram);
};

/*!
  The data calls of a \ref QCPColorMap, from any thread (see \ref QCPColorMap::feed). Each does what
  the map's own method does, later, on the plot's thread. setData() also takes borrowed ranges (spans,
  views): it copies them before it returns.

  To fill a grid cell by cell, a worker makes its own \ref QCPColorMapData and sends it. That copies no
  number: the worker's grid takes a buffer of its own when it is edited next.
*/
class QCP_LIB_DECL QCPColorMapFeed : public QCPDataFeed
{
public:
    QCPColorMapFeed() = default;

    //! The ranges are read before the call returns; a container handed over as an rvalue is moved.
    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    void setData(XC&& x, YC&& y, ZC&& z) const
    {
        qcp::detail::post<QCPColorMap>(
            *this,
            [x = qcp::detail::owned(std::forward<XC>(x)), y = qcp::detail::owned(std::forward<YC>(y)),
             z = qcp::detail::owned(std::forward<ZC>(z))](QCPColorMap& map) mutable
            { map.setData(std::move(x), std::move(y), std::move(z)); },
            std::source_location::current());
    }
    void setData(const QCPColorMapData& cells) const;

    //! The viewed buffers must stay still from this call on, until \a keeper is let go.
    template <typename X, typename Y, typename Z>
    void viewData(const X* x, qsizetype nx, const Y* y, qsizetype ny, const Z* z, qsizetype nz,
                  qcp::Keeper keeper) const
    {
        qcp::detail::post<QCPColorMap>(
            *this,
            [=, keeper = std::move(keeper)](QCPColorMap& map) mutable
            { map.viewData(x, nx, y, ny, z, nz, std::move(keeper)); },
            std::source_location::current());
    }
    template <typename X, typename Y, typename Z>
    void viewData(std::span<const X> x, std::span<const Y> y, std::span<const Z> z,
                  qcp::Keeper keeper) const
    {
        qcp::detail::post<QCPColorMap>(
            *this,
            [x, y, z, keeper = std::move(keeper)](QCPColorMap& map) mutable
            { map.viewData(x, y, z, std::move(keeper)); },
            std::source_location::current());
    }

    void setDataSource(std::shared_ptr<QCPDataSource2D> source) const;
    void setDataSource(std::unique_ptr<QCPDataSource2D> source) const;

private:
    friend class QCPColorMap;
    QCPColorMapFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPColorMap* map);
};
