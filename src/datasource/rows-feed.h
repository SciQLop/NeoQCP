#pragma once
#include "../data-adapters.h"
#include "../global.h"
#include "../misuse.h"
#include "datasource.h"
#include "feed-channel.h"
#include "held-rows.h"
#include "keeper.h"
#include "multi-datasource.h"

#include <QVector>
#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <memory>
#include <ranges>
#include <source_location>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

class QCPPlottable;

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

template <class T>
inline constexpr bool isVectorOfColumns = false;
template <class Column>
inline constexpr bool isVectorOfColumns<std::vector<Column>> = IndexableNumericRange<Column>;

//! An argument of a data call as the queued call holds it: nothing in it belongs to the caller any more.
template <class Argument>
[[nodiscard]] auto taken(Argument&& argument)
{
    using Plain = std::remove_cvref_t<Argument>;
    if constexpr (IndexableNumericRange<Plain>)
        return owned(std::forward<Argument>(argument));
    else if constexpr (isVectorOfColumns<Plain>)
        return ownedColumns(Plain(std::forward<Argument>(argument)));
    else if constexpr (QCPColumns<Plain>)
        return toColumnsOfDoubles(argument);
    else if constexpr (QCPNumberRange<Plain>)
        return qcp::toDoubles(argument);
    else if constexpr (std::ranges::input_range<const Plain&>) // rows
        return std::vector<std::ranges::range_value_t<Plain>>(std::ranges::begin(std::as_const(argument)),
                                                              std::ranges::end(std::as_const(argument)));
    else
        return Plain(std::forward<Argument>(argument));
}

//! An argument of viewData() as the queued call holds it: the arrays stay the caller's.
template <class Argument>
[[nodiscard]] auto viewed(Argument&& argument)
{
    if constexpr (ViewableArray<Argument>)
        return viewOf(argument);
    else
        return std::remove_cvref_t<Argument>(std::forward<Argument>(argument));
}
} // namespace qcp::detail

/*!
  The data calls of a \a Plottable, from any thread: QCPBarsFeed, QCPCurveFeed, ... are names of it. The
  plottable's \c feed() makes one. Each call takes what the plottable's own call takes and does the same,
  later, on the plot's thread; data that is refused is reported there too. Arrays are copied before the
  call returns, except those of \ref viewData.
*/
template <class Plottable>
class QCPRowsFeed : public QCPDataFeed
{
public:
    QCPRowsFeed() = default;

    template <class... Arguments>
    void setData(Arguments&&... arguments) const
        requires requires(Plottable& plottable, Arguments&&... arguments) {
            plottable.setData(qcp::detail::taken(std::forward<Arguments>(arguments))...);
        }
    {
        queue([](Plottable& plottable, auto&&... held) { plottable.setData(std::move(held)...); },
              std::source_location::current(), qcp::detail::taken(std::forward<Arguments>(arguments))...);
    }

    template <class... Arguments>
    void addData(Arguments&&... arguments) const
        requires requires(Plottable& plottable, Arguments&&... arguments) {
            plottable.addData(qcp::detail::taken(std::forward<Arguments>(arguments))...);
        }
    {
        queue([](Plottable& plottable, auto&&... held) { plottable.addData(std::move(held)...); },
              std::source_location::current(), qcp::detail::taken(std::forward<Arguments>(arguments))...);
    }

    //! The viewed arrays must stay still from this call on, until the keeper is let go.
    template <class... Arguments>
    void viewData(Arguments&&... arguments) const
        requires requires(Plottable& plottable, Arguments&&... arguments) {
            plottable.viewData(std::forward<Arguments>(arguments)...);
        }
    {
        queue([](Plottable& plottable, auto&&... held) { plottable.viewData(std::move(held)...); },
              std::source_location::current(), qcp::detail::viewed(std::forward<Arguments>(arguments))...);
    }

    void setDataSource(std::shared_ptr<QCPMultiDataSource> source) const
        requires requires(Plottable& plottable) { plottable.setDataSource(source); }
    {
        queue([](Plottable& plottable, auto&& held) { plottable.setDataSource(std::move(held)); },
              std::source_location::current(), std::move(source));
    }

    void removeDataBefore(double sortKey) const
        requires requires(Plottable& plottable) { plottable.removeDataBefore(sortKey); }
    {
        queue([](Plottable& plottable, double key) { plottable.removeDataBefore(key); },
              std::source_location::current(), sortKey);
    }
    void removeDataAfter(double sortKey) const
        requires requires(Plottable& plottable) { plottable.removeDataAfter(sortKey); }
    {
        queue([](Plottable& plottable, double key) { plottable.removeDataAfter(key); },
              std::source_location::current(), sortKey);
    }
    void removeData(double from, double to) const
        requires requires(Plottable& plottable) { plottable.removeData(from, to); }
    {
        queue([](Plottable& plottable, double first, double last) { plottable.removeData(first, last); },
              std::source_location::current(), from, to);
    }
    //! The oldest rows, of a plottable whose rows have no key: error bars, a histogram.
    void removeFirst(qsizetype count) const
        requires requires(Plottable& plottable) { plottable.removeFirst(count); }
    {
        queue([](Plottable& plottable, qsizetype rows) { plottable.removeFirst(rows); },
              std::source_location::current(), count);
    }

    template <class... Arguments>
    void setOutliers(Arguments&&... arguments) const
        requires requires(Plottable& plottable, Arguments&&... arguments) {
            plottable.setOutliers(qcp::detail::taken(std::forward<Arguments>(arguments))...);
        }
    {
        queue([](Plottable& plottable, auto&&... held) { plottable.setOutliers(std::move(held)...); },
              std::source_location::current(), qcp::detail::taken(std::forward<Arguments>(arguments))...);
    }

private:
    friend Plottable;
    QCPRowsFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, Plottable* plottable)
            : QCPDataFeed(std::move(channel), plottable)
    {
    }

    template <class Call, class... Held>
    void queue(Call call, std::source_location where, Held... held) const
    {
        qcp::detail::post<Plottable>(
            *this,
            [call, all = std::tuple<Held...>(std::move(held)...)](Plottable& plottable) mutable
            {
                std::apply([&](auto&... each) { call(plottable, std::move(each)...); }, all);
            },
            where);
    }
};
