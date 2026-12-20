#pragma once
#include "multi-datasource.h"
#include "algorithms.h"
#include "keeper.h"
#include "../misuse.h"
#include <QtGlobal>
#include <cstddef>
#include <memory>
#include <span>

namespace qcp::detail {

// Lightweight non-owning view of a single column in a row-major 2D array.
// Satisfies IndexableNumericRange (random_access_range + arithmetic value_type).
// Uses index-based iteration to avoid out-of-bounds pointer arithmetic when
// the base pointer is offset into the middle of a buffer (e.g. values + column).
template <typename V>
class StridedColumnView {
public:
    StridedColumnView(const V* base, qsizetype count, qsizetype stride)
        : mBase(base), mCount(count), mStride(stride) { Q_ASSERT(stride > 0); }

    struct Iterator {
        using iterator_category = std::random_access_iterator_tag;
        using value_type = V;
        using difference_type = std::ptrdiff_t;
        using pointer = const V*;
        using reference = const V&;

        const V* base = nullptr;
        qsizetype index = 0;
        qsizetype stride = 0;

        const V& operator*() const
        {
            return base[static_cast<std::ptrdiff_t>(index) * stride];
        }
        Iterator& operator++() { ++index; return *this; }
        Iterator operator++(int) { auto t = *this; ++index; return t; }
        Iterator& operator--() { --index; return *this; }
        Iterator operator--(int) { auto t = *this; --index; return t; }
        Iterator& operator+=(difference_type n) { index += static_cast<qsizetype>(n); return *this; }
        Iterator& operator-=(difference_type n) { index -= static_cast<qsizetype>(n); return *this; }
        Iterator operator+(difference_type n) const
        {
            return {base, index + static_cast<qsizetype>(n), stride};
        }
        Iterator operator-(difference_type n) const
        {
            return {base, index - static_cast<qsizetype>(n), stride};
        }
        difference_type operator-(const Iterator& o) const
        {
            return static_cast<difference_type>(index - o.index);
        }
        const V& operator[](difference_type n) const
        {
            return base[static_cast<std::ptrdiff_t>(index + n) * stride];
        }
        auto operator<=>(const Iterator& o) const { return index <=> o.index; }
        bool operator==(const Iterator& o) const { return index == o.index; }
    };

    friend Iterator operator+(typename Iterator::difference_type n, const Iterator& it)
    { return it + n; }

    Iterator begin() const { return {mBase, 0, mStride}; }
    Iterator end() const { return {mBase, mCount, mStride}; }
    [[nodiscard]] qsizetype size() const { return mCount; }
    const V& operator[](qsizetype i) const
    {
        return mBase[static_cast<std::ptrdiff_t>(i) * mStride];
    }

private:
    const V* mBase;
    qsizetype mCount;
    qsizetype mStride;
};

} // namespace qcp::detail

// Non-owning multi-column data source for row-major (C-order) 2D arrays.
// Data layout: values[row * stride + col], where stride >= columnCount.
// Zero-copy: wraps the caller's buffer directly.
template <typename K, typename V>
class QCPRowMajorMultiDataSource final : public QCPMultiDataSource {
public:
    // keeper: holds the owner of keys/values for the lifetime of this view, so async
    // pipeline jobs (which hold a shared_ptr to this object) transitively prevent the
    // underlying memory from being freed.
    QCPRowMajorMultiDataSource(std::span<const K> keys,
                                const V* values,
                                qsizetype rows,
                                qsizetype columns,
                                qsizetype stride,
                                qcp::Keeper keeper)
        : mKeys(keys), mValues(values), mRows(rows), mColumns(0), mStride(stride),
          mKeeper(std::move(keeper))
    {
        if (rows < 0 || columns < 0 || stride < 0)
        {
            qcp::reportMisuse(Q_FUNC_INFO, "rows, columns and stride must not be negative");
            mKeys = {};
            mValues = nullptr;
            mRows = 0;
            mColumns = 0;
            mStride = 1;
            return;
        }
        const auto checkedColumns = qcp::checkedInt(columns, Q_FUNC_INFO);
        if (!checkedColumns)
        {
            mKeys = {};
            mValues = nullptr;
            mRows = 0;
            mColumns = 0;
            mStride = 1;
            return;
        }
        mColumns = *checkedColumns;
        // Shape lies from callers must degrade to an empty source, not become
        // OOB reads (release) or aborts (debug) — this is a public entry point.
        const bool valid = rows > 0 && stride > 0 && stride >= columns
            && static_cast<qsizetype>(keys.size()) == rows && values != nullptr;
        if (!valid)
        {
            // Genuinely empty input (rows == 0, no keys) stays silent; any
            // other combination is a shape lie worth a diagnostic.
            if (rows != 0 || !keys.empty())
                qWarning("QCPRowMajorMultiDataSource: invalid shape (rows=%lld, columns=%lld, "
                         "stride=%lld, keys=%zu, values=%p) — dropping data",
                         static_cast<long long>(rows), static_cast<long long>(columns),
                         static_cast<long long>(stride), keys.size(),
                         static_cast<const void*>(values));
            mKeys = {};
            mValues = nullptr;
            mRows = 0;
            mColumns = 0;
            mStride = 1;
        }
    }

    [[nodiscard]] int columnCount() const override { return mColumns; }
    [[nodiscard]] qsizetype size() const override { return mRows; }

    [[nodiscard]] double keyAt(qsizetype i) const override
    {
        Q_ASSERT(i >= 0 && i < mRows);
        return static_cast<double>(mKeys[i]);
    }

    [[nodiscard]] double valueAt(int column, qsizetype i) const override
    {
        Q_ASSERT(column >= 0 && column < mColumns);
        Q_ASSERT(i >= 0 && i < mRows);
        return static_cast<double>(mValues[i * mStride + column]);
    }

    [[nodiscard]] QCPRange keyRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        return qcp::algo::keyRangeSorted(mKeys, found, sd);
    }

    [[nodiscard]] QCPRange valueRange(int column, bool& found, QCP::SignDomain sd = QCP::sdBoth,
                        const QCPRange& inKeyRange = QCPRange()) const override
    {
        Q_ASSERT(column >= 0 && column < mColumns);
        qcp::detail::StridedColumnView<V> colView(mValues + column, mRows, mStride);
        return qcp::algo::valueRange(mKeys, colView, found, sd, inKeyRange);
    }

    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const override
    {
        return qcp::algo::findBegin(mKeys, sortKey, expandedRange);
    }

    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const override
    {
        return qcp::algo::findEnd(mKeys, sortKey, expandedRange);
    }

    [[nodiscard]] std::vector<QPointF> linesInData(int column, qsizetype begin, qsizetype end,
                                     double pixelsPerKey,
                                     std::vector<qsizetype>* sourceIndices = nullptr,
                                     const QCPScale& keyScale = QCPScale(),
                                     bool cacheGaps = true) const override
    {
        Q_ASSERT(column >= 0 && column < mColumns);
        qcp::detail::StridedColumnView<V> colView(mValues + column, mRows, mStride);
        if (cacheGaps)
        {
            ensureGapCache(begin, end, keyScale);
            return qcp::algo::linesInData(mKeys, colView, begin, end, pixelsPerKey, sourceIndices,
                                          gapThreshold(), &mGapCache.gaps, keyScale);
        }
        // Per-call gaps: the data-space read never writes the shared cache.
        const auto gaps = qcp::algo::detectKeyGaps(mKeys, begin, end, gapThreshold(), keyScale);
        return qcp::algo::linesInData(mKeys, colView, begin, end, pixelsPerKey, sourceIndices,
                                      gapThreshold(), &gaps, keyScale);
    }

    [[nodiscard]] qcp::algo::GapVector gapsBefore(qsizetype begin, qsizetype end, bool cacheGaps = true,
                                    const QCPScale& keyScale = QCPScale()) const override
    {
        if (!cacheGaps)
            return qcp::algo::detectKeyGaps(mKeys, begin, end, gapThreshold(), keyScale);
        ensureGapCache(begin, end, keyScale);
        return mGapCache.gaps;
    }

    [[nodiscard]] const double* rawKeyData() const override
    {
        if constexpr (std::is_same_v<K, double>)
            return mKeys.data();
        else
            return nullptr;
    }

    [[nodiscard]] QCPRawColumn rawColumn(int column) const override
    {
        if (column < 0 || column >= mColumns)
            return {};
        return QCPRawColumn::of(mValues + column, static_cast<std::ptrdiff_t>(mStride));
    }

private:
    void ensureGapCache(qsizetype begin, qsizetype end, const QCPScale& keyScale) const
    {
        mGapCache.update(mKeys, begin, end, gapThreshold(), keyScale);
    }

    std::span<const K> mKeys;
    const V* mValues;
    qsizetype mRows;
    int mColumns;
    qsizetype mStride;
    qcp::Keeper mKeeper;
    mutable qcp::algo::GapCache mGapCache;
};
