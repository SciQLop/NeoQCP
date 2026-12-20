#pragma once
#include "datasource.h"
#include "algorithms.h"
#include "keeper.h"
#include "../Profiling.hpp"
#include <QtGlobal>
#include <memory>

template <IndexableNumericRange KeyContainer, IndexableNumericRange ValueContainer>
class QCPSoADataSource final : public QCPDataSource {
public:
    using K = std::ranges::range_value_t<KeyContainer>;
    using V = std::ranges::range_value_t<ValueContainer>;

    QCPSoADataSource(KeyContainer keys, ValueContainer values)
        requires qcp::OwnStorage<KeyContainer, ValueContainer>
        : mKeeper(qcp::unowned), mKeys(std::move(keys)), mValues(std::move(values))
    {
        dropMismatchedShapes();
    }

    QCPSoADataSource(KeyContainer keys, ValueContainer values, qcp::Keeper keeper)
        requires (!qcp::OwnStorage<KeyContainer, ValueContainer>)
        : mKeeper(std::move(keeper)), mKeys(std::move(keys)), mValues(std::move(values))
    {
        dropMismatchedShapes();
    }

    [[nodiscard]] const KeyContainer& keys() const { return mKeys; }
    [[nodiscard]] const ValueContainer& values() const { return mValues; }

    [[nodiscard]] qsizetype size() const override
    {
        return static_cast<qsizetype>(std::ranges::size(mKeys));
    }

    [[nodiscard]] double keyAt(qsizetype i) const override
    {
        Q_ASSERT(i >= 0 && i < size());
        return static_cast<double>(mKeys[i]);
    }

    [[nodiscard]] double valueAt(qsizetype i) const override
    {
        Q_ASSERT(i >= 0 && i < size());
        return static_cast<double>(mValues[i]);
    }

    [[nodiscard]] QCPRange keyRange(bool& foundRange, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        PROFILE_HERE_N("SoA::keyRange");
        return qcp::algo::keyRangeSorted(mKeys, foundRange, sd);
    }

    [[nodiscard]] QCPRange valueRange(bool& foundRange, QCP::SignDomain sd = QCP::sdBoth,
                        const QCPRange& inKeyRange = QCPRange()) const override
    {
        PROFILE_HERE_N("SoA::valueRange");
        return qcp::algo::valueRange(mKeys, mValues, foundRange, sd, inKeyRange);
    }

    [[nodiscard]] bool finiteKeyValueBounds(QCPRange& keyOut, QCPRange& valueOut,
                              bool keyPositiveOnly = false,
                              bool valuePositiveOnly = false) const override
    {
        PROFILE_HERE_N("SoA::finiteKeyValueBounds");
        const qsizetype n = static_cast<qsizetype>(std::ranges::size(mKeys));
        double kLo = std::numeric_limits<double>::infinity(), kHi = -kLo;
        double vLo = kLo, vHi = -kLo;
        bool any = false;
        for (qsizetype i = 0; i < n; ++i)
        {
            const double k = static_cast<double>(mKeys[i]);
            const double v = static_cast<double>(mValues[i]);
            if (!std::isfinite(k) || !std::isfinite(v))
                continue;
            if ((keyPositiveOnly && k <= 0) || (valuePositiveOnly && v <= 0))
                continue;
            kLo = std::min(kLo, k); kHi = std::max(kHi, k);
            vLo = std::min(vLo, v); vHi = std::max(vHi, v);
            any = true;
        }
        if (!any)
            return false;
        keyOut = QCPRange(kLo, kHi);
        valueOut = QCPRange(vLo, vHi);
        return true;
    }

    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const override
    {
        return qcp::algo::findBegin(mKeys, sortKey, expandedRange);
    }

    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const override
    {
        return qcp::algo::findEnd(mKeys, sortKey, expandedRange);
    }

private:
    void dropMismatchedShapes()
    {
        // Shape lies from callers must degrade to an empty source, not become
        // OOB reads (release) or aborts (debug) — this is a public entry point.
        if (std::ranges::size(mKeys) != std::ranges::size(mValues))
        {
            qWarning("QCPSoADataSource: keys/values length mismatch (%zu vs %zu) — dropping data",
                     static_cast<std::size_t>(std::ranges::size(mKeys)),
                     static_cast<std::size_t>(std::ranges::size(mValues)));
            mKeys = {};
            mValues = {};
        }
    }

    qcp::Keeper mKeeper;
    KeyContainer mKeys;
    ValueContainer mValues;
};
