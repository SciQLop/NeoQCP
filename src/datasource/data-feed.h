#pragma once
#include "../plottables/plottable-colormap.h"
#include "../plottables/plottable-graph.h"
#include "../plottables/plottable-histogram2d.h"
#include "rows-feed.h"

#include <cstddef>
#include <functional>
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
//! Queues an edit that adds \a rows, or removes some (0). It waits while a big graph has no room
//! for them, or no copy of its rows that can be edited (see waitForRoom()). \a edit runs once, when
//! the wait is over: it may move its rows away.
template <class Edit>
void postEdit(const QCPGraphFeed& feed, qsizetype rows, Edit edit, std::source_location where)
{
    post<QCPGraph>(
        feed,
        [rows, edit = std::move(edit)](QCPGraph& graph) mutable
        {
            if (!waitForRoom(graph, rows))
                edit(graph);
        },
        where);
}
} // namespace qcp::detail

/*!
  The data calls of a \ref QCPGraph, from any thread (see \ref QCPGraph::feed). Each does what the
  graph's own method does, later, on the plot's thread. Data the graph refuses is reported there
  too. Arrays are copied before the call returns, except those of viewData() and viewRowMajorData().
  When a big graph has no room for appended rows, or no copy of its rows that can be edited, the
  call waits while a worker makes one, and the calls behind it wait too.
*/
class QCP_LIB_DECL QCPGraphFeed : public QCPDataFeed
{
public:
    QCPGraphFeed() = default;

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void setData(K&& keys, V&& values, bool alreadySorted = false) const
    {
        postRows(qcp::toDoubles(std::forward<K>(keys)), qcp::toDoubles(std::forward<V>(values)),
                 alreadySorted, std::source_location::current());
    }
    template <QCPNumberRange K = qcp::Doubles, QCPColumns C>
    void setData(K&& keys, C&& columns, bool alreadySorted = false) const
    {
        if constexpr (qcp::detail::keepTheirType<K, C>)
            postRows(qcp::detail::owned(std::forward<K>(keys)),
                     qcp::detail::ownedColumns(std::move(columns)), alreadySorted,
                     std::source_location::current());
        else
            postRows(qcp::toDoubles(std::forward<K>(keys)),
                     qcp::detail::toColumnsOfDoubles(std::forward<C>(columns)), alreadySorted,
                     std::source_location::current());
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void addData(K&& keys, V&& values, bool alreadySorted = false) const
    {
        postMoreRows(qcp::toDoubles(std::forward<K>(keys)), qcp::toDoubles(std::forward<V>(values)),
                     alreadySorted, std::source_location::current());
    }
    template <QCPNumberRange K = qcp::Doubles, QCPColumns C>
    void addData(K&& keys, C&& columns, bool alreadySorted = false) const
    {
        postMoreRows(qcp::toDoubles(std::forward<K>(keys)),
                     qcp::detail::toColumnsOfDoubles(std::forward<C>(columns)), alreadySorted,
                     std::source_location::current());
    }
    void addData(double key, double value) const;
    void addData(double key, std::span<const double> values) const;
    void removeDataBefore(double key) const;
    void removeDataAfter(double key) const;
    void removeData(double fromKey, double toKey) const;

    //! The viewed arrays must stay still from this call on, until \a keeper is let go.
    template <qcp::detail::ViewableArray K, qcp::detail::ViewableArray V>
    void viewData(K&& keys, V&& values, qcp::Keeper keeper) const
    {
        postView(qcp::detail::viewOf(keys), qcp::detail::viewOf(values), std::move(keeper),
                 std::source_location::current());
    }
    template <qcp::detail::ViewableArray K, qcp::detail::ViewableColumns C>
    void viewData(K&& keys, C&& columns, qcp::Keeper keeper) const
    {
        postView(qcp::detail::viewOf(keys), qcp::detail::viewsOf(columns), std::move(keeper),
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

    void setDataSource(std::unique_ptr<QCPDataSource> source) const;
    void setDataSource(std::shared_ptr<QCPDataSource> source) const;

private:
    friend class QCPGraph;

    template <typename Keys, typename Values>
    void postRows(Keys keys, Values values, bool alreadySorted, std::source_location where) const
    {
        qcp::detail::post<QCPGraph>(
            *this,
            [keys = std::move(keys), values = std::move(values),
             alreadySorted](QCPGraph& graph) mutable
            { graph.setData(std::move(keys), std::move(values), alreadySorted); },
            where);
    }

    template <typename Values>
    void postMoreRows(std::vector<double> keys, Values values, bool alreadySorted,
                      std::source_location where) const
    {
        const qsizetype rows = std::ssize(keys);
        qcp::detail::postEdit(
            *this, rows,
            [keys = std::move(keys), values = std::move(values), alreadySorted](QCPGraph& graph)
            { graph.addData(keys, values, alreadySorted); }, where);
    }

    template <typename Keys, typename Values>
    void postView(Keys keys, Values values, qcp::Keeper keeper, std::source_location where) const
    {
        qcp::detail::post<QCPGraph>(
            *this,
            [keys, values = std::move(values), keeper = std::move(keeper)](QCPGraph& graph) mutable
            { graph.viewData(keys, std::move(values), std::move(keeper)); }, where);
    }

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
