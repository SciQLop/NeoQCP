#pragma once
#include "../axis/range.h"
#include "../selection.h"
#include "multi-datasource.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <memory>
#include <type_traits>
#include <utility>

namespace qcp
{
namespace detail
{
template <std::size_t>
using aDouble = double;

//! Whether \a D{...} takes one double per eight bytes of it: a float or an int among the members
//! would need a narrowing, which braces refuse.
template <class D, std::size_t... Member>
[[nodiscard]] constexpr bool madeOfDoubles(std::index_sequence<Member...>)
{
    return requires(aDouble<Member>... numbers) { D { numbers... }; };
}
} // namespace detail

/*!
  A row of a one-dimensional plottable: a struct of doubles, the sort key first, that a source holds
  as one column per member. <tt>D{key, value, ...}</tt> makes one, with a number per member. Its
  functions say what the plottable reads from it:

  \li \c sortKey(): the number the rows are sorted by. \c fromSortKey() gives a row that has it.
  \li \c mainKey(), \c mainValue(): where the row is on the key and the value axis.
  \li \c sortKeyIsMainKey(): whether the rows are sorted along the key axis.
  \li \c valueRange(): what the row covers on the value axis.
*/
template <class D>
concept RowOfNumbers = std::is_trivially_copyable_v<D> && std::default_initializable<D> && sizeof(D) >= 2 * sizeof(double)
    && sizeof(D) % sizeof(double) == 0
    && detail::madeOfDoubles<D>(std::make_index_sequence<sizeof(D) / sizeof(double)> {})
    && requires(const D& row) {
           { row.sortKey() } -> std::convertible_to<double>;
           { row.mainKey() } -> std::convertible_to<double>;
           { row.mainValue() } -> std::convertible_to<double>;
           { row.valueRange() } -> std::convertible_to<QCPRange>;
           { D::fromSortKey(0.0) } -> std::same_as<D>;
           { D::sortKeyIsMainKey() } -> std::same_as<bool>;
       };

//! How many value columns a source of such rows has: one per member after the sort key.
template <RowOfNumbers D>
inline constexpr int valueColumnsOf = static_cast<int>(sizeof(D) / sizeof(double)) - 1;

template <RowOfNumbers D>
using RowNumbers = std::array<double, valueColumnsOf<D> + 1>;

/*!
  The rows of a source, read as \a D. A row is a value, built when it is asked for.

  Reading is good until the next edit of the source. QCPPlottable1D::rows() gives rows that no edit
  changes.
*/
template <RowOfNumbers D>
class Rows
{
    struct Column
    {
        const double* doubles = nullptr;
        const float* floats = nullptr;
        std::ptrdiff_t stride = 1;
    };

public:
    class const_iterator
    {
        struct Arrow
        {
            D row;
            const D* operator->() const { return &row; }
        };

    public:
        using iterator_concept = std::random_access_iterator_tag;
        using iterator_category = std::input_iterator_tag;
        using value_type = D;
        using difference_type = std::ptrdiff_t;
        using pointer = Arrow;
        using reference = D;

        const_iterator() = default;
        const_iterator(const Rows* rows, qsizetype index) : mRows(rows), mIndex(index) { }

        //! The row's number in the source.
        [[nodiscard]] qsizetype index() const { return mIndex; }

        D operator*() const { return (*mRows)[mIndex]; }
        Arrow operator->() const { return { (*mRows)[mIndex] }; }
        D operator[](difference_type n) const { return (*mRows)[mIndex + n]; }

        const_iterator& operator++() { ++mIndex; return *this; }
        const_iterator& operator--() { --mIndex; return *this; }
        const_iterator operator++(int) { return { mRows, mIndex++ }; }
        const_iterator operator--(int) { return { mRows, mIndex-- }; }
        const_iterator& operator+=(difference_type n) { mIndex += n; return *this; }
        const_iterator& operator-=(difference_type n) { mIndex -= n; return *this; }
        friend const_iterator operator+(const_iterator it, difference_type n) { return it += n; }
        friend const_iterator operator+(difference_type n, const_iterator it) { return it += n; }
        friend const_iterator operator-(const_iterator it, difference_type n) { return it -= n; }
        friend difference_type operator-(const const_iterator& a, const const_iterator& b)
        {
            return a.mIndex - b.mIndex;
        }
        friend bool operator==(const const_iterator& a, const const_iterator& b)
        {
            return a.mIndex == b.mIndex;
        }
        friend auto operator<=>(const const_iterator& a, const const_iterator& b)
        {
            return a.mIndex <=> b.mIndex;
        }

    private:
        const Rows* mRows = nullptr;
        qsizetype mIndex = 0;
    };

    Rows() = default;
    explicit Rows(std::shared_ptr<const QCPMultiDataSource> source)
            : mSource(std::move(source)), mSize(mSource ? mSource->size() : 0)
    {
        if (mSize == 0) // an empty source may have no columns yet
            return;
        mColumns[0].doubles = mSource->rawKeyData();
        for (int c = 0; c < valueColumnsOf<D>; ++c)
            mColumns[std::size_t(c) + 1] = columnOf(mSource->rawColumn(c));
    }

    [[nodiscard]] qsizetype size() const { return mSize; }
    [[nodiscard]] bool isEmpty() const { return mSize == 0; }

    [[nodiscard]] D operator[](qsizetype i) const
    {
        RowNumbers<D> numbers;
        for (std::size_t c = 0; c < numbers.size(); ++c)
            numbers[c] = number(c, i);
        return std::bit_cast<D>(numbers);
    }

    // An iterator points into the rows it came from: a temporary gives none.
    [[nodiscard]] const_iterator begin() const& { return { this, 0 }; }
    [[nodiscard]] const_iterator end() const& { return { this, mSize }; }
    [[nodiscard]] const_iterator begin() const&& = delete;
    [[nodiscard]] const_iterator end() const&& = delete;

    //! The first row whose sort key is not below \a sortKey, or with \a expandedRange the one before it.
    [[nodiscard]] const_iterator findBegin(double sortKey, bool expandedRange = true) const&
    {
        return { this, mSource ? mSource->findBegin(sortKey, expandedRange) : 0 };
    }
    //! Behind the last row whose sort key is not above \a sortKey, or with \a expandedRange one further.
    [[nodiscard]] const_iterator findEnd(double sortKey, bool expandedRange = true) const&
    {
        return { this, mSource ? mSource->findEnd(sortKey, expandedRange) : 0 };
    }
    [[nodiscard]] const_iterator findBegin(double, bool = true) const&& = delete;
    [[nodiscard]] const_iterator findEnd(double, bool = true) const&& = delete;

    //! Narrows \a begin and \a end to the rows of \a range.
    void limitIteratorsToDataRange(const_iterator& begin, const_iterator& end,
                                   const QCPDataRange& range) const&
    {
        const auto row = [this](qsizetype i) { return std::clamp(i, qsizetype{0}, mSize); };
        const QCPDataRange within
            = QCPDataRange(int(begin.index()), int(end.index())).bounded(range.bounded(QCPDataRange(0, int(mSize))));
        begin = { this, row(within.begin()) };
        end = { this, row(within.end()) };
    }

    //! The span of the finite main keys, in \a domain. A row whose main value is NaN does not count.
    [[nodiscard]] QCPRange keyRange(bool& found, QCP::SignDomain domain = QCP::sdBoth) const
    {
        Bounds bounds;
        const auto take = [&](const D& row)
        {
            const double key = row.mainKey();
            if (std::isnan(row.mainValue()) || !std::isfinite(key) || !isIn(domain, key))
                return false;
            bounds.lower(key);
            bounds.upper(key);
            return true;
        };
        if (domain == QCP::sdBoth && D::sortKeyIsMainKey())
        {
            // Sorted: the first and the last row that count.
            qsizetype first = 0;
            while (first < mSize && !take((*this)[first]))
                ++first;
            for (qsizetype last = mSize; last > first && !take((*this)[last - 1]);)
                --last;
        }
        else
            for (qsizetype i = 0; i < mSize; ++i)
                take((*this)[i]);
        return bounds.range(found);
    }

    //! The span of the values, in \a domain, of the rows whose main key is in \a inKeyRange (all of
    //! them when it is default constructed) and that \a counts accepts.
    template <typename Counts = decltype([](const D&) { return true; })>
    [[nodiscard]] QCPRange valueRange(bool& found, QCP::SignDomain domain = QCP::sdBoth,
                                      const QCPRange& inKeyRange = QCPRange(),
                                      const Counts& counts = Counts()) const
    {
        const bool restricted = inKeyRange != QCPRange();
        const bool sorted = restricted && D::sortKeyIsMainKey() && mSource;
        const qsizetype begin = sorted ? mSource->findBegin(inKeyRange.lower, false) : 0;
        const qsizetype end = sorted ? mSource->findEnd(inKeyRange.upper, false) : mSize;
        Bounds bounds;
        for (qsizetype i = begin; i < end; ++i)
        {
            const D row = (*this)[i];
            if (restricted && !inKeyRange.contains(row.mainKey())) // a NaN key is nowhere
                continue;
            if (!counts(row))
                continue;
            const QCPRange values = row.valueRange();
            if (std::isfinite(values.lower) && isIn(domain, values.lower))
                bounds.lower(values.lower);
            if (std::isfinite(values.upper) && isIn(domain, values.upper))
                bounds.upper(values.upper);
        }
        return bounds.range(found);
    }

private:
    struct Bounds
    {
        QCPRange span;
        bool hasLower = false, hasUpper = false;

        void lower(double value)
        {
            if (!hasLower || value < span.lower)
                span.lower = value;
            hasLower = true;
        }
        void upper(double value)
        {
            if (!hasUpper || value > span.upper)
                span.upper = value;
            hasUpper = true;
        }
        [[nodiscard]] QCPRange range(bool& found) const
        {
            found = hasLower && hasUpper;
            return span;
        }
    };

    [[nodiscard]] static bool isIn(QCP::SignDomain domain, double value)
    {
        return domain == QCP::sdBoth || (domain == QCP::sdNegative ? value < 0 : value > 0);
    }

    [[nodiscard]] static Column columnOf(const QCPRawColumn& raw)
    {
        if (raw.type == QCPRawColumn::Type::Double)
            return { static_cast<const double*>(raw.data), nullptr, raw.stride };
        if (raw.type == QCPRawColumn::Type::Float)
            return { nullptr, static_cast<const float*>(raw.data), raw.stride };
        return {};
    }

    [[nodiscard]] double number(std::size_t column, qsizetype i) const
    {
        const Column& c = mColumns[column];
        if (c.doubles)
            return c.doubles[i * c.stride];
        if (c.floats)
            return static_cast<double>(c.floats[i * c.stride]);
        return column == 0 ? mSource->keyAt(i) : mSource->valueAt(static_cast<int>(column) - 1, i);
    }

    std::shared_ptr<const QCPMultiDataSource> mSource;
    std::array<Column, valueColumnsOf<D> + 1> mColumns {};
    qsizetype mSize = 0;
};
} // namespace qcp
