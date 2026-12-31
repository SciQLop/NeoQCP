#pragma once
#include "datasource.h"
#include "algorithms.h"
#include "keeper.h"
#include <QtGlobal>
#include <memory>
#include <utility>
#include <vector>

template <IndexableNumericRange KeyContainer, IndexableNumericRange ValueContainer>
class QCPSoADataSource final : public QCPDataSource {
public:
    using K = std::ranges::range_value_t<KeyContainer>;
    using V = std::ranges::range_value_t<ValueContainer>;

    QCPSoADataSource(KeyContainer keys, std::vector<ValueContainer> valueColumns)
        requires qcp::OwnStorage<KeyContainer, ValueContainer>
        : mKeeper(qcp::unowned), mKeys(std::move(keys)), mValues(std::move(valueColumns))
    {
        dropMismatchedColumns();
    }

    QCPSoADataSource(KeyContainer keys, std::vector<ValueContainer> valueColumns,
                          qcp::Keeper keeper)
        requires (!qcp::OwnStorage<KeyContainer, ValueContainer>)
        : mKeeper(std::move(keeper)), mKeys(std::move(keys)), mValues(std::move(valueColumns))
    {
        dropMismatchedColumns();
    }

    //! One value column.
    QCPSoADataSource(KeyContainer keys, ValueContainer values)
        requires qcp::OwnStorage<KeyContainer, ValueContainer>
        : QCPSoADataSource(std::move(keys), oneColumn(std::move(values)))
    {
    }

    QCPSoADataSource(KeyContainer keys, ValueContainer values, qcp::Keeper keeper)
        requires (!qcp::OwnStorage<KeyContainer, ValueContainer>)
        : QCPSoADataSource(std::move(keys), oneColumn(std::move(values)), std::move(keeper))
    {
    }

    [[nodiscard]] int columnCount() const override { return static_cast<int>(mValues.size()); }
    [[nodiscard]] qsizetype size() const override
    {
        return static_cast<qsizetype>(std::ranges::size(mKeys));
    }

    [[nodiscard]] double keyAt(qsizetype i) const override
    {
        Q_ASSERT(i >= 0 && i < size());
        return static_cast<double>(mKeys[i]);
    }

    [[nodiscard]] double valueAt(int column, qsizetype i) const override
    {
        Q_ASSERT(column >= 0 && column < columnCount());
        Q_ASSERT(i >= 0 && i < size());
        return static_cast<double>(mValues[column][i]);
    }

    [[nodiscard]] QCPRange keyRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        return qcp::algo::keyRangeSorted(mKeys, found, sd);
    }

    [[nodiscard]] QCPRange valueRange(int column, bool& found, QCP::SignDomain sd = QCP::sdBoth,
                        const QCPRange& inKeyRange = QCPRange()) const override
    {
        Q_ASSERT(column >= 0 && column < columnCount());
        return qcp::algo::valueRange(mKeys, mValues[column], found, sd, inKeyRange);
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
        Q_ASSERT(column >= 0 && column < columnCount());
        if (cacheGaps)
        {
            ensureGapCache(begin, end, keyScale);
            return qcp::algo::linesInData(mKeys, mValues[column], begin, end, pixelsPerKey,
                                          sourceIndices, gapThreshold(), &mGapCache.gaps, keyScale);
        }
        // Per-call gaps: the data-space read never writes the shared cache.
        const auto gaps = qcp::algo::detectKeyGaps(mKeys, begin, end, gapThreshold(), keyScale);
        return qcp::algo::linesInData(mKeys, mValues[column], begin, end, pixelsPerKey,
                                      sourceIndices, gapThreshold(), &gaps, keyScale);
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
        if constexpr (std::is_same_v<K, double> && ContiguousNumericRange<KeyContainer>)
            return std::ranges::data(mKeys);
        else
            return nullptr;
    }

    [[nodiscard]] QCPRawColumn rawColumn(int column) const override
    {
        if constexpr (ContiguousNumericRange<ValueContainer>)
        {
            if (column >= 0 && column < columnCount())
                return QCPRawColumn::of(std::ranges::data(mValues[column]));
        }
        return {};
    }

private:
    [[nodiscard]] static std::vector<ValueContainer> oneColumn(ValueContainer values)
    {
        std::vector<ValueContainer> columns;
        columns.push_back(std::move(values));
        return columns;
    }

    void dropMismatchedColumns()
    {
        // Shape lies from callers must degrade to an empty source, not become
        // OOB reads (release) or aborts (debug) — this is a public entry point.
        // The columns stay, without rows: column 0 is there to be asked.
        for (const auto& col : mValues)
        {
            if (std::cmp_not_equal(std::ranges::size(col), std::ranges::size(mKeys)))
            {
                qWarning("QCPSoADataSource: column length mismatch (%zu vs %zu keys) — dropping data",
                         static_cast<std::size_t>(std::ranges::size(col)),
                         static_cast<std::size_t>(std::ranges::size(mKeys)));
                mKeys = {};
                mValues.assign(mValues.size(), ValueContainer{});
                break;
            }
        }
    }

    void ensureGapCache(qsizetype begin, qsizetype end, const QCPScale& keyScale) const
    {
        mGapCache.update(mKeys, begin, end, gapThreshold(), keyScale);
    }

    qcp::Keeper mKeeper;
    KeyContainer mKeys;
    std::vector<ValueContainer> mValues;
    mutable qcp::algo::GapCache mGapCache;
};
