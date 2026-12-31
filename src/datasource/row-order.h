#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <utility>
#include <vector>

namespace qcp::detail
{
//! Whether every column has one value per key, and the keys are finite: rows that a sort can order.
template <typename Keys, typename Column>
[[nodiscard]] bool areRows(const Keys& keys, const std::vector<Column>& columns)
{
    return std::ranges::all_of(keys, [](auto key) { return std::isfinite(static_cast<double>(key)); })
        && std::ranges::all_of(columns, [&](const Column& column)
                               { return std::cmp_equal(std::ranges::size(column), std::ranges::size(keys)); });
}

//! Sorts rows by their key, in the containers they are in. Rows of one key stay in the order they came.
template <typename Keys, typename Column>
void sortRows(Keys& keys, std::vector<Column>& columns)
{
    if (std::ranges::is_sorted(keys))
        return;
    // The keys lie beside their row numbers: looked up through the numbers, they sort slower.
    struct KeyedRow
    {
        std::ranges::range_value_t<Keys> key;
        std::size_t row;
    };
    std::vector<KeyedRow> order;
    order.reserve(static_cast<std::size_t>(std::ranges::size(keys)));
    for (const auto key : keys)
        order.push_back({ key, order.size() });
    std::sort(order.begin(), order.end(),
              [](const KeyedRow& a, const KeyedRow& b)
              { return a.key < b.key || (a.key == b.key && a.row < b.row); });
    std::ranges::transform(order, std::ranges::begin(keys), &KeyedRow::key);
    for (Column& column : columns)
    {
        const Column unsorted = column;
        std::ranges::transform(order, std::ranges::begin(column), [&](const KeyedRow& from)
                               { return std::ranges::begin(unsorted)[static_cast<std::ptrdiff_t>(from.row)]; });
    }
}
} // namespace qcp::detail
