#pragma once
#include "../Profiling.hpp"
#include "multi-datasource.h"
#include "algorithms.h"
#include "graph-resampler.h"
#include <algorithm>
#include <cmath>
#include <span>

class QCPResampledMultiDataSource final : public QCPMultiDataSource {
public:
    explicit QCPResampledMultiDataSource(qcp::algo::MultiColumnBinResult bins)
        : mBins(std::move(bins)) {}

    [[nodiscard]] int columnCount() const override { return mBins.numColumns; }
    [[nodiscard]] qsizetype size() const override
    {
        return static_cast<qsizetype>(mBins.keys.size());
    }

    [[nodiscard]] double keyAt(qsizetype i) const override { return mBins.keys[i]; }

    [[nodiscard]] double valueAt(int column, qsizetype i) const override
    {
        return mBins.values[column * mBins.stride() + i];
    }

    [[nodiscard]] QCPRange keyRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        return qcp::algo::keyRange(mBins.keys, found, sd);
    }

    [[nodiscard]] QCPRange valueRange(int column, bool& found, QCP::SignDomain sd = QCP::sdBoth,
                        const QCPRange& inKeyRange = QCPRange()) const override
    {
        found = false;
        if (column < 0 || column >= mBins.numColumns) return {};
        const qsizetype s = mBins.stride();
        const bool filterByKey = (inKeyRange.lower != 0 || inKeyRange.upper != 0);
        double lo = std::numeric_limits<double>::max();
        double hi = std::numeric_limits<double>::lowest();
        for (qsizetype i = 0; i < s; ++i)
        {
            if (filterByKey && !inKeyRange.contains(mBins.keys[i])) continue;
            double v = mBins.values[column * s + i];
            if (std::isnan(v)) continue;
            if (sd == QCP::sdPositive && v <= 0) continue;
            if (sd == QCP::sdNegative && v >= 0) continue;
            if (v < lo) lo = v;
            if (v > hi) hi = v;
            found = true;
        }
        return found ? QCPRange(lo, hi) : QCPRange();
    }

    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const override
    {
        return qcp::algo::findBegin(mBins.keys, sortKey, expandedRange);
    }

    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const override
    {
        return qcp::algo::findEnd(mBins.keys, sortKey, expandedRange);
    }

    // Keys and values of an L2 level are one min/max pair per bin. pixelsPerKey only decides
    // which bins survive (the window holds ~4 of them per pixel); the origin of a survivor is
    // kept, so a colour lookup still finds the data row it came from.
    [[nodiscard]] std::vector<QPointF> linesInData(int column, qsizetype begin, qsizetype end,
                                     double pixelsPerKey,
                                     std::vector<qsizetype>* sourceIndices = nullptr,
                                     const QCPScale& keyScale = QCPScale(),
                                     bool cacheGaps = true) const override
    {
        if (sourceIndices) sourceIndices->clear();
        if (column < 0 || column >= mBins.numColumns) return {};
        const qsizetype s = mBins.stride();
        const bool hasOrigin = !mBins.origin.empty();
        if (cacheGaps)
            ensureGapCache(begin, end);
        // Per-call gaps on the branch a worker may run beside.
        const auto localGaps
            = cacheGaps ? qcp::algo::GapVector()
                        : qcp::algo::gapsFromStepRatios(mBins.gapRatio, begin, end, gapThreshold());
        const qcp::algo::GapVector& gaps = cacheGaps ? mGapCache.gaps : localGaps;
        const auto originOf
            = [&](qsizetype bin)
        {
            return bin < 0 || !hasOrigin ? qsizetype{ -1 } : mBins.origin[column * s + bin];
        };
        // A bin that holds no finite sample is a hole, not a break: the unthinned line joins
        // its neighbours.
        if (pixelsPerKey <= 0.0)
        {
            const auto nanPt = QPointF(qQNaN(), qQNaN());
            std::vector<QPointF> lines;
            lines.reserve(std::size_t(end - begin));
            for (qsizetype i = begin; i < end; ++i)
            {
                if (gaps.hasAnyGap && gaps[i - begin])
                {
                    lines.push_back(nanPt);
                    if (sourceIndices)
                        sourceIndices->push_back(-1);
                }
                const double v = mBins.values[column * s + i];
                if (std::isnan(v))
                    continue;
                lines.emplace_back(mBins.keys[i], v);
                if (sourceIndices)
                    sourceIndices->push_back(originOf(i));
            }
            return lines;
        }
        std::vector<qsizetype> bins;
        std::vector<QPointF> lines
            = qcp::algo::linesInData(mBins.keys,
                                     std::span<const double>(mBins.values.data() + column * s,
                                                             static_cast<std::size_t>(s)),
                                     begin, end, pixelsPerKey,
                                     sourceIndices ? &bins : nullptr, gapThreshold(),
                                     &gaps, keyScale);
        if (sourceIndices)
            for (const qsizetype bin : bins)
                sourceIndices->push_back(originOf(bin));
        return lines;
    }

    // The ratios were measured in the space the bins were built in, so the key scale adds nothing
    // here: it is named to keep the interface, and unused on purpose.
    [[nodiscard]] qcp::algo::GapVector gapsBefore(qsizetype begin, qsizetype end, bool cacheGaps = true,
                                    const QCPScale& = QCPScale()) const override
    {
        if (!cacheGaps)
            return qcp::algo::gapsFromStepRatios(mBins.gapRatio, begin, end, gapThreshold());
        ensureGapCache(begin, end);
        return mGapCache.gaps;
    }

    [[nodiscard]] const double* rawKeyData() const override { return mBins.keys.data(); }
    [[nodiscard]] QCPRawColumn rawColumn(int column) const override
    {
        if (column < 0 || column >= mBins.numColumns) return {};
        return QCPRawColumn::of(mBins.values.data() + column * mBins.stride());
    }

private:
    void ensureGapCache(qsizetype begin, qsizetype end) const
    {
        mGapCache.updateFromRatios(mBins.gapRatio, begin, end, gapThreshold());
    }

    qcp::algo::MultiColumnBinResult mBins;
    mutable qcp::algo::GapCache mGapCache;
};

namespace qcp::algo {

namespace detail {

template <bool WithOrigin>
inline std::shared_ptr<QCPResampledMultiDataSource> resampleL2MultiImpl(
    const GraphResamplerCache& l1Cache,
    const ViewportParams& vp,
    qsizetype l1Begin, qsizetype l1End)
{
    const int l2Bins = l2BinCount(vp);
    const auto& l1 = l1Cache.level1;
    int N = l1.numColumns;
    const qsizetype l1Stride = l1.stride();

    MultiColumnBinResult l2;
    l2.numColumns = N;

    const KeyBinning binning(vp.keyRange, l2Bins, vp.keyScale);
    const qsizetype l2Stride = static_cast<qsizetype>(l2Bins) * 2;

    l2.values.resize(static_cast<std::size_t>(N) * static_cast<std::size_t>(l2Stride));
    [[maybe_unused]] std::vector<qsizetype> minRow, maxRow;
    if constexpr (WithOrigin)
    {
        minRow.assign(static_cast<std::size_t>(N) * l2Bins, -1);
        maxRow.assign(static_cast<std::size_t>(N) * l2Bins, -1);
    }

    constexpr double posInf = std::numeric_limits<double>::infinity();
    constexpr double negInf = -std::numeric_limits<double>::infinity();
    for (int c = 0; c < N; ++c)
    {
        double* col = l2.values.data() + c * l2Stride;
        for (int b = 0; b < l2Bins; ++b)
        {
            col[b * 2 + 0] = posInf;   // min slot
            col[b * 2 + 1] = negInf;   // max slot
        }
    }

    // Bitset to track which bins received data — avoids scanning all bins during compaction
    std::vector<bool> binHasData(l2Bins, false);
    std::vector<float> binRatio(l2Bins, 0.f);
    std::vector<bool> binNaNRows(l2Bins, false);
    const bool withGaps = !l1.gapRatio.empty();

    // Single pass over L1 points: compute bin index once, scatter into all columns
    qsizetype l1Count = l1End - l1Begin;
    for (qsizetype i = 0; i < l1Count; ++i)
    {
        double k = l1.keys[l1Begin + i];
        int bin = binning.indexWithReciprocal(k);
        int slot = bin * 2;

        bool anyValid = false;
        const qsizetype row = l1Begin + i;
        for (int c = 0; c < N; ++c)
        {
            double v = l1.values[c * l1Stride + row];
            if (v != v) continue;  // NaN

            double* colOut = l2.values.data() + c * l2Stride;
            if (v < colOut[slot])     { colOut[slot] = v;     if constexpr (WithOrigin) minRow[c * l2Bins + bin] = row; }
            if (v > colOut[slot + 1]) { colOut[slot + 1] = v; if constexpr (WithOrigin) maxRow[c * l2Bins + bin] = row; }
            anyValid = true;
        }
        if (anyValid)
            binHasData[bin] = true;
        if (withGaps && std::isinf(l1.gapRatio[row]))
            binNaNRows[bin] = true;
        else if (withGaps)
            binRatio[bin] = std::max(binRatio[bin], l1.gapRatio[row]);
    }

    if constexpr (WithOrigin)
        l2.origin.resize(static_cast<std::size_t>(N) * static_cast<std::size_t>(l2Stride));

    // Compact: emit only populated bins, guided by the bitset
    qsizetype outSize = 0;
    constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
    // Allocate keys now — we know at most l2Stride entries
    l2.keys.resize(l2Stride);
    l2.gapRatio.resize(l2Stride);
    DroppedBins dropped;
    for (int b = 0; b < l2Bins; ++b)
    {
        if (!binHasData[b])
        {
            dropped.drop(binRatio[b], binNaNRows[b]);
            continue;
        }
        l2.gapRatio[outSize] = dropped.keep(binRatio[b]);
        l2.gapRatio[outSize + 1] = 0.f;

        int srcSlot = b * 2;
        l2.keys[outSize] = binning.centreKey(b);
        l2.keys[outSize + 1] = binning.upperKey(b);
        for (int c = 0; c < N; ++c)
        {
            double* colOut = l2.values.data() + c * l2Stride;
            double mn = colOut[srcSlot];
            double mx = colOut[srcSlot + 1];
            // Convert remaining sentinels to NaN for columns with no data in this bin
            colOut[outSize] = (mn == posInf) ? NaN : mn;
            colOut[outSize + 1] = (mx == negInf) ? NaN : mx;
            if constexpr (WithOrigin)
            {
                const qsizetype mnRow = minRow[c * l2Bins + b], mxRow = maxRow[c * l2Bins + b];
                qsizetype* orgOut = l2.origin.data() + c * l2Stride;
                orgOut[outSize]     = mnRow < 0 ? -1 : l1.origin[c * l1Stride + mnRow];
                orgOut[outSize + 1] = mxRow < 0 ? -1 : l1.origin[c * l1Stride + mxRow];
            }
        }
        outSize += 2;
    }

    l2.keys.resize(static_cast<std::size_t>(outSize));
    l2.gapRatio.resize(static_cast<std::size_t>(outSize));
    // Compact column data: shift each column's data to final stride.
    for (int c = 1; c < N; ++c)
        for (qsizetype i = 0; i < outSize; ++i)
        {
            l2.values[c * outSize + i] = l2.values[c * l2Stride + i];
            if constexpr (WithOrigin) l2.origin[c * outSize + i] = l2.origin[c * l2Stride + i];
        }
    l2.values.resize(static_cast<std::size_t>(N) * static_cast<std::size_t>(outSize));
    if constexpr (WithOrigin)
        l2.origin.resize(static_cast<std::size_t>(N) * static_cast<std::size_t>(outSize));

    return std::make_shared<QCPResampledMultiDataSource>(orderColumnsByTrend(std::move(l2)));
}

// The gap ratio of each kept bin pair, given the bins dropped just before it (see DroppedBins).
inline std::vector<float> keptGapRatios(const std::vector<float>& ratios,
                                        const std::vector<qsizetype>& kept)
{
    std::vector<float> out(kept.size() * 2, 0.f);
    DroppedBins dropped;
    qsizetype next = 0;
    for (qsizetype j = 0; j < static_cast<qsizetype>(kept.size()); ++j)
    {
        for (; next < kept[static_cast<std::size_t>(j)]; next += 2)
            dropped.drop(ratios[static_cast<std::size_t>(next)],
                         std::isinf(ratios[static_cast<std::size_t>(next)]));
        out[static_cast<std::size_t>(j) * 2]
            = dropped.keep(ratios[static_cast<std::size_t>(next)]);
        next += 2;
    }
    return out;
}

// Keeps the bins some column has data in; keys, values, origin and gap ratios stay aligned.
inline MultiColumnBinResult dropEmptyBins(const MultiColumnBinResult& in)
{
    const qsizetype s = in.stride();
    const int N = in.numColumns;
    auto populated = [&](qsizetype slot) {
        for (int c = 0; c < N; ++c)
            if (!std::isnan(in.values[c * s + slot])
                || !std::isnan(in.values[c * s + slot + 1]))
                return true;
        return false;
    };
    std::vector<qsizetype> kept;
    for (qsizetype slot = 0; slot < s; slot += 2)
        if (populated(slot))
            kept.push_back(slot);

    MultiColumnBinResult out;
    out.numColumns = N;
    const qsizetype k = static_cast<qsizetype>(kept.size()) * 2;
    out.keys.resize(static_cast<std::size_t>(k));
    if (!in.gapRatio.empty())
        out.gapRatio = keptGapRatios(in.gapRatio, kept);
    out.values.resize(static_cast<std::size_t>(N) * static_cast<std::size_t>(k));
    if (!in.origin.empty())
        out.origin.resize(static_cast<std::size_t>(N) * static_cast<std::size_t>(k));
    for (qsizetype j = 0; j < k; ++j)
    {
        const qsizetype from = kept[static_cast<std::size_t>(j / 2)] + j % 2;
        out.keys[j] = in.keys[from];
        for (int c = 0; c < N; ++c)
        {
            out.values[c * k + j] = in.values[c * s + from];
            if (!in.origin.empty())
                out.origin[c * k + j] = in.origin[c * s + from];
        }
    }
    return out;
}

inline std::shared_ptr<QCPResampledMultiDataSource> binRawViewport(
    const QCPMultiDataSource& raw, const ViewportParams& vp, bool withOrigin)
{
    const auto rows = rawRowsInView(raw, vp.keyRange);
    return std::make_shared<QCPResampledMultiDataSource>(orderColumnsByTrend(dropEmptyBins(
        binMinMaxMultiParallel(raw, rows.begin, rows.end, vp.keyRange, l2BinCount(vp), withOrigin,
                               vp.keyScale))));
}

} // namespace detail

// Returns nullptr when the raw rows are few enough to draw directly, and an empty source (not
// nullptr, which would make the graph draw raw rows) when nothing is in view.
// simplify: when L1 is too coarse for the view, the raw rows in view are binned here on the GUI
// thread, O(rows in plotWidthPx L1 bins). Upgrade path: build that L2 in the async pipeline.
inline std::shared_ptr<QCPResampledMultiDataSource> resampleL2Multi(
    const GraphResamplerCache& l1Cache,
    const ViewportParams& vp,
    const QCPMultiDataSource& raw)
{
    PROFILE_HERE_N("resampleL2Multi");
    const auto& l1 = l1Cache.level1;
    if (vp.keyScale.isLog() || l1.keys.empty() || l1.numColumns == 0 || fewEnoughToDrawRaw(raw, vp))
        return nullptr;

    const bool withOrigin = !l1.origin.empty();
    const auto [l1Begin, l1End] = l1ViewportBounds(l1.keys, l1.stride(), vp.keyRange);
    if (!l1ResolvesViewport(l1End - l1Begin, vp))
        return detail::binRawViewport(raw, vp, withOrigin);
    return withOrigin ? detail::resampleL2MultiImpl<true>(l1Cache, vp, l1Begin, l1End)
                      : detail::resampleL2MultiImpl<false>(l1Cache, vp, l1Begin, l1End);
}

} // namespace qcp::algo
