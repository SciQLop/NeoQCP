#pragma once
#include "../misuse.h"
#include "growable-datasource.h"
#include "keeper.h"
#include "datasource.h"
#include "soa-datasource.h"

#include <algorithm>
#include <concepts>
#include <memory>
#include <numeric>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace qcp::detail
{
//! An array of numbers that outlives the call it is handed to: a temporary container does not.
template <typename Range>
concept ViewableArray = std::ranges::contiguous_range<Range> && std::ranges::sized_range<Range>
    && std::ranges::borrowed_range<Range> && std::is_arithmetic_v<std::ranges::range_value_t<Range>>;

template <typename Range>
using ViewOf = std::span<const std::ranges::range_value_t<Range>>;

template <typename Range>
[[nodiscard]] ViewOf<Range> viewOf(const Range& numbers)
{
    return { std::ranges::data(numbers), std::ranges::size(numbers) };
}

//! Columns of numbers, each an array that outlives the call: one of a container of the caller's, or
//! a span.
template <typename Columns>
concept ViewableColumns
    = std::ranges::forward_range<Columns> && ViewableArray<std::ranges::range_reference_t<Columns>>
    && (std::ranges::borrowed_range<Columns> || ViewableArray<std::ranges::range_value_t<Columns>>);

template <ViewableColumns Columns>
[[nodiscard]] auto viewsOf(Columns&& columns)
{
    std::vector<ViewOf<std::ranges::range_value_t<Columns>>> views;
    for (const auto& column : columns)
        views.push_back(viewOf(column));
    return views;
}

//! Whether \a Arguments are \a columns arrays of one type of number, and then a keeper.
template <int columns, typename... Arguments>
[[nodiscard]] consteval bool areColumnsThenKeeper()
{
    if constexpr (sizeof...(Arguments) != columns + 1)
        return false;
    else
        return []<std::size_t... Column>(std::index_sequence<Column...>)
        {
            using All = std::tuple<Arguments...>;
            if constexpr ((ViewableArray<std::tuple_element_t<Column, All>> && ...))
                return std::convertible_to<std::tuple_element_t<columns, All>, Keeper>
                    && (std::same_as<std::ranges::range_value_t<std::tuple_element_t<Column, All>>,
                                     std::ranges::range_value_t<std::tuple_element_t<0, All>>>
                        && ...);
            else
                return false;
        }(std::make_index_sequence<columns> {});
}

[[nodiscard]] inline std::vector<std::span<const double>>
spansOf(const std::vector<std::vector<double>>& columns)
{
    return std::vector<std::span<const double>>(columns.begin(), columns.end());
}

/*!
  The rows a plottable shows: its own, which it may edit, or a source that somebody else keeps. The
  calls that change them say whether they did; a refusal is reported.
*/
class HeldRows
{
public:
    //! Never null: without rows it is an empty source.
    [[nodiscard]] const std::shared_ptr<QCPDataSource>& source() const { return mSource; }
    [[nodiscard]] qsizetype size() const { return mSource->size(); }
    //! Goes up with every change.
    [[nodiscard]] quint64 revision() const { return mRevision; }

    //! The rows as they are now: no edit made here changes them. Free.
    [[nodiscard]] std::shared_ptr<const QCPDataSource> lasting() const
    {
        if (mOwned)
            return mOwned->snapshot();
        return mSource;
    }

    bool own(std::vector<double> keys, std::vector<std::vector<double>> columns, bool alreadySorted)
    {
        const std::size_t rows = keys.size();
        QCP_CHECK_OR_RETURN(
            std::ranges::all_of(columns, [&](const auto& column) { return column.size() == rows; }),
            "the data columns have different sizes", false);
        auto source = std::make_shared<QCPGrowableDataSource>(std::move(keys), std::move(columns),
                                                                   alreadySorted);
        if (source->size() != static_cast<qsizetype>(rows))
            return false; // it reported a key that is not finite
        mOwned = source;
        mSource = std::move(source);
        ++mRevision;
        return true;
    }

    //! Shows \a source. Null gives empty rows that can be edited.
    void show(std::shared_ptr<QCPDataSource> source)
    {
        mOwned = source ? nullptr : std::make_shared<QCPGrowableDataSource>();
        mSource = source ? std::move(source) : mOwned;
        ++mRevision;
    }

    //! Runs \a change on rows that are ours. It says whether it changed them.
    template <typename Change>
    bool edit(Change&& change)
    {
        QCP_CHECK_OR_RETURN(mOwned, "these rows belong to somebody else: they can be replaced, not edited",
                            false);
        if (!change(*mOwned))
            return false;
        ++mRevision;
        return true;
    }

private:
    std::shared_ptr<QCPGrowableDataSource> mOwned = std::make_shared<QCPGrowableDataSource>();
    std::shared_ptr<QCPDataSource> mSource = mOwned;
    quint64 mRevision = 0;
};

/*!
  Rows that have no key: each is known by its place, as the samples of a histogram are. A source wants
  a key, so theirs counts the rows that ever came. Nobody reads it.
*/
class CountedRows : public HeldRows
{
public:
    bool setColumns(std::vector<std::vector<double>> columns)
    {
        std::vector<double> numbers(columns.empty() ? 0 : columns.front().size());
        std::ranges::copy(std::views::iota(std::size_t{0}, numbers.size()), numbers.begin());
        return own(std::move(numbers), std::move(columns), true);
    }

    bool addColumns(const std::vector<std::vector<double>>& columns)
    {
        const std::size_t added = columns.empty() ? 0 : columns.front().size();
        QCP_CHECK_OR_RETURN(
            std::ranges::all_of(columns, [&](const auto& column) { return column.size() == added; }),
            "the data columns have different sizes", false);
        if (added == 0)
            return false;
        std::vector<double> numbers(added);
        std::iota(numbers.begin(), numbers.end(), nextNumber());
        return edit([&](QCPGrowableDataSource& rows)
                    { return rows.append(numbers, spansOf(columns), true); });
    }

    bool addRow(std::span<const double> values)
    {
        const int columns = source()->columnCount();
        QCP_CHECK_OR_RETURN(columns == 0 || columns == static_cast<int>(values.size()),
                            "the row needs one value per column", false);
        return edit([&](QCPGrowableDataSource& rows) { return rows.append(nextNumber(), values); });
    }

    //! Removes the oldest \a count rows, or all there are.
    bool removeFirst(qsizetype count)
    {
        QCP_CHECK_OR_RETURN(count >= 0, "the number of rows to remove is negative", false);
        return edit(
            [&](QCPGrowableDataSource& rows)
            {
                const qsizetype removed = std::min(count, rows.size());
                return removed > 0 && rows.removeBefore(rows.keyAt(removed - 1) + 0.5);
            });
    }

    template <typename V>
    bool viewColumns(std::vector<std::span<const V>> columns, Keeper keeper)
    {
        const std::size_t rows = columns.empty() ? 0 : columns.front().size();
        QCP_CHECK_OR_RETURN(
            std::ranges::all_of(columns, [&](const auto& column) { return column.size() == rows; }),
            "the data columns have different sizes", false);
        using Numbers = std::ranges::iota_view<qsizetype, qsizetype>;
        show(std::make_shared<QCPSoADataSource<Numbers, std::span<const V>>>(
            Numbers(0, static_cast<qsizetype>(rows)), std::move(columns), std::move(keeper)));
        return true;
    }

private:
    [[nodiscard]] double nextNumber() const
    {
        return size() > 0 ? source()->keyAt(size() - 1) + 1 : 0;
    }
};
} // namespace qcp::detail
