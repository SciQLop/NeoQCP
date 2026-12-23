#pragma once
#include "../Profiling.hpp"
#include "multi-datasource.h"
#include "algorithms.h"
#include "graph-resampler.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

class QCPResampledMultiDataSource final : public QCPMultiDataSource {
public:
    explicit QCPResampledMultiDataSource(qcp::algo::MultiColumnBinResult bins)
        : mBins(std::move(bins)) {}

    [[nodiscard]] int columnCount() const override { return mBins.numColumns; }
    [[nodiscard]] qsizetype size() const override
    {
        return static_cast<qsizetype>(mBins.keys.size());
    }

    //! False when all there is are the rows around the view.
    [[nodiscard]] bool hasRowsInView() const { return mBins.inView().begin < mBins.inView().end; }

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
        const qcp::algo::IndexRange inView = mBins.inView();
        std::vector<qsizetype> bins;
        std::vector<QPointF> lines
            = qcp::algo::linesInData(mBins.keys,
                                     std::span<const double>(mBins.values.data() + column * s,
                                                             static_cast<std::size_t>(s)),
                                     begin, end, pixelsPerKey,
                                     sourceIndices ? &bins : nullptr, gapThreshold(),
                                     &gaps, keyScale,
                                     qcp::algo::IndexRange { std::max(begin, inView.begin),
                                                             std::min(end, inView.end) });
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

constexpr int kNoBin = -1;

// The bin of the keys of a view, asked for in rising order. A key in the same bin as the last one
// costs two comparisons, not a logarithm.
class RisingKeyBins
{
public:
    RisingKeyBins(const KeyBinning& binning, const QCPRange& keyRange)
        : mBinning(binning), mKeyRange(keyRange)
    {}

    //! kNoBin for a key out of the view, or NaN.
    [[nodiscard]] int operator()(double key)
    {
        if (holds(key))
            return mBin;
        mLower = mUpper = std::numeric_limits<double>::quiet_NaN();
        if (!mKeyRange.contains(key))
            return kNoBin;
        mBin = mBinning.index(key);
        mLower = mBinning.lowerKey(mBin);
        mUpper = mBinning.upperKey(mBin);
        return mBin;
    }

    //! Whether \a key is in the bin of the last key asked for.
    [[nodiscard]] bool holds(double key) const { return key >= mLower && key < mUpper; }

private:
    const KeyBinning& mBinning;
    QCPRange mKeyRange;
    int mBin = kNoBin;
    double mLower = std::numeric_limits<double>::quiet_NaN();
    double mUpper = mLower;
};

// What the bins of a view hold. Two more hold a single row each: the one before the view and the
// one after it, which the line needs when no row is near that edge.
class ViewBins
{
public:
    ViewBins(int columns, int viewBins)
        : mColumns(columns)
        , mViewBins(viewBins)
        , mExtremes(static_cast<std::size_t>(columns) * static_cast<std::size_t>(viewBins + 2))
        , mRatios(static_cast<std::size_t>(viewBins + 2), kNoRows)
    {}

    [[nodiscard]] int columnCount() const { return mColumns; }
    [[nodiscard]] int before() const { return mViewBins; }
    [[nodiscard]] int after() const { return mViewBins + 1; }

    [[nodiscard]] Extremes& extremes(int column, int bin)
    {
        return mExtremes[static_cast<std::size_t>(column) * static_cast<std::size_t>(mViewBins + 2)
                         + static_cast<std::size_t>(bin)];
    }

    //! Counts rows into \a bin, with the largest of their gap ratios.
    void addRatio(int bin, float ratio)
    {
        float& largest = mRatios[static_cast<std::size_t>(bin)];
        largest = std::max(largest, ratio);
    }

    [[nodiscard]] bool hasRows(int firstBin, int bins) const
    {
        const auto first = mRatios.begin() + firstBin;
        return std::any_of(first, first + bins, [](float ratio) { return ratio != kNoRows; });
    }

    //! The bins with a value in some column, in the order of their keys, one (min, max) pair each.
    //! \a keysOf gives the two keys of a bin.
    template <typename KeysOf>
    [[nodiscard]] MultiColumnBinResult kept(bool withOrigin, const KeysOf& keysOf)
    {
        MultiColumnBinResult out;
        out.numColumns = mColumns;
        const std::vector<int> bins = keepFilled(out.gapRatio);
        out.rowBefore = !bins.empty() && bins.front() == before();
        out.rowAfter = !bins.empty() && bins.back() == after();
        out.keys.resize(2 * bins.size());
        for (std::size_t pair = 0; pair < bins.size(); ++pair)
            std::tie(out.keys[2 * pair], out.keys[2 * pair + 1]) = keysOf(bins[pair]);
        out.values.resize(static_cast<std::size_t>(mColumns) * out.keys.size());
        out.origin.resize(withOrigin ? out.values.size() : 0);
        std::size_t at = 0;
        for (int c = 0; c < mColumns; ++c)
            for (const int bin : bins)
            {
                const Extremes& found = extremes(c, bin);
                out.values[at] = found.min;
                out.values[at + 1] = found.max;
                if (withOrigin)
                {
                    // The bins hold indices of present rows, not row numbers.
                    out.origin[at] = static_cast<qsizetype>(found.minRow);
                    out.origin[at + 1] = static_cast<qsizetype>(found.maxRow);
                }
                at += 2;
            }
        return out;
    }

private:
    static constexpr float kNoRows = -1.f;

    [[nodiscard]] bool hasValue(int bin)
    {
        for (int c = 0; c < mColumns; ++c)
            if (!std::isnan(extremes(c, bin).min))
                return true;
        return false;
    }

    // One column NaN while others have data stays NaN in the bin's values. A thinned line breaks
    // there when the hole is wider than a pixel. A view with too few bins to thin breaks on each NaN,
    // and with adaptive sampling off the line bridges them all.
    [[nodiscard]] std::vector<int> keepFilled(std::vector<float>& gapRatios)
    {
        std::vector<int> kept;
        kept.reserve(mRatios.size());
        gapRatios.reserve(2 * mRatios.size());
        DroppedBins dropped;
        const auto visit = [&](int bin) {
            const float ratio = mRatios[static_cast<std::size_t>(bin)];
            if (!hasValue(bin))
            {
                dropped.drop(ratio, ratio != kNoRows);
                return;
            }
            kept.push_back(bin);
            gapRatios.push_back(dropped.keep(ratio));
            gapRatios.push_back(0.f);
        };
        visit(before());
        for (int bin = 0; bin < mViewBins; ++bin)
            visit(bin);
        visit(after());
        return kept;
    }

    int mColumns;
    int mViewBins;
    std::vector<Extremes> mExtremes; // column by column
    std::vector<float> mRatios; // the largest gap ratio of the rows of each bin
};

//! The slots with a row in \a keyRange, and maybe slots without any key among them. A slot without
//! a key counts as standing where the one before it ends, so that the search finds sorted keys.
inline IndexRange slotsInView(const RowSummary& summary, const QCPRange& keyRange)
{
    const auto lastOf = [](const std::vector<double>& keys, qsizetype slot) {
        while (slot >= 0 && std::isnan(keys[static_cast<std::size_t>(slot)]))
            --slot;
        return slot < 0 ? -std::numeric_limits<double>::infinity()
                        : keys[static_cast<std::size_t>(slot)];
    };
    const auto all = std::views::iota(qsizetype{0}, summary.slotCount());
    const auto first = std::ranges::partition_point(
        all, [&](qsizetype slot) { return lastOf(summary.lastKeys, slot) < keyRange.lower; });
    const auto last = std::ranges::partition_point(
        all, [&](qsizetype slot) { return lastOf(summary.firstKeys, slot) <= keyRange.upper; });
    return { static_cast<qsizetype>(first - all.begin()),
             static_cast<qsizetype>(last - all.begin()) };
}

//! The bin a slot goes to whole, the one that holds its middle; kNoBin when it is wider than a
//! pixel, or partly on keys the axis cannot show.
inline int binOfSlot(const KeyBinning& binning, RisingKeyBins& binOf, double firstKey,
                     double lastKey)
{
    if (const int bin = binOf(firstKey); binOf.holds(firstKey) && binOf.holds(lastKey))
        return bin;
    const double first = binning.position(firstKey);
    const double last = binning.position(lastKey);
    return last - first <= kLevel2PixelMultiplier * binning.width()
        ? binning.indexAt(0.5 * (first + last))
        : kNoBin;
}

//! The first slot of \a span, and those after it that end in the bin \a binOf holds, the one its
//! first key is in. So a slot that ends in another bin stays alone.
inline IndexRange slotsOfBin(const RowSummary& summary, IndexRange span, const RisingKeyBins& binOf)
{
    qsizetype end = span.begin + 1;
    while (end < span.end && binOf.holds(summary.lastKeys[static_cast<std::size_t>(end)]))
        ++end;
    return { span.begin, end };
}

//! Adds slots that go whole to \a bin.
inline void addSlots(ViewBins& bins, int bin, const RowSummary& summary, IndexRange span)
{
    const auto first = static_cast<std::size_t>(span.begin);
    const auto end = static_cast<std::size_t>(span.end);
    bins.addRatio(bin, *std::max_element(summary.gapRatios.begin() + span.begin,
                                         summary.gapRatios.begin() + span.end));
    for (int c = 0; c < bins.columnCount(); ++c)
    {
        const RowSummary::Column& column = summary.columns[static_cast<std::size_t>(c)];
        const auto rowOf = [&](const std::vector<qint64>& rowNumbers, std::size_t slot) {
            return summary.hasRowNumbers ? rowNumbers[slot] - summary.firstRow : -1;
        };
        Extremes extremes = bins.extremes(c, bin);
        for (std::size_t slot = first; slot < end; ++slot)
            extremes.add({ column.minima[slot], column.maxima[slot], rowOf(column.minRows, slot),
                           rowOf(column.maxRows, slot) });
        bins.extremes(c, bin) = extremes;
    }
}

//! Adds the values of rows that all go to \a bin.
template <typename Values>
void addValues(ViewBins& bins, int bin, IndexRange rows, const Values& values)
{
    for (int c = 0; c < bins.columnCount(); ++c)
    {
        const auto column = values(c);
        Extremes extremes = bins.extremes(c, bin);
        for (qsizetype row = rows.begin; row < rows.end; ++row)
            extremes.add(column[row], row);
        bins.extremes(c, bin) = extremes;
    }
}

//! Adds the rows of \a rows that are in the view, each with the gap ratio it has among all the rows
//! of the source. Rows of one bin follow each other, and are added together.
template <typename Keys, typename Values>
void addRows(ViewBins& bins, const RowSummary& summary, IndexRange rows, const Keys& keys,
             const Values& values, RisingKeyBins& binOf)
{
    StepRatioWalk walk(keys, summary.rowCount, rows.begin, summary.gapSpace);
    for (qsizetype row = rows.begin; row < rows.end;)
    {
        const int bin = binOf(walk.key());
        const qsizetype firstOfBin = row;
        double ratio = 0.0;
        do
        {
            ratio = std::max(ratio, walk.ratio());
            walk.next();
            ++row;
        } while (row < rows.end && binOf.holds(walk.key()));
        if (bin == kNoBin)
            continue;
        bins.addRatio(bin, storedRatio(ratio));
        addValues(bins, bin, { firstOfBin, row }, values);
    }
}

//! The last row before \a key; \a slot is the first one that reaches it. -1 when there is none.
template <typename Keys>
qsizetype lastRowBefore(const RowSummary& summary, const Keys& keys, qsizetype slot, double key)
{
    for (; slot >= 0; --slot)
        if (summary.firstKeys[static_cast<std::size_t>(slot)] < key)
        {
            const IndexRange rows = summary.rowsOf(slot);
            for (qsizetype row = rows.end - 1; row >= rows.begin; --row)
                if (keys[row] < key)
                    return row;
        }
    return -1;
}

//! The first row after \a key; \a slot is the last one that starts before it. -1 when there is none.
template <typename Keys>
qsizetype firstRowAfter(const RowSummary& summary, const Keys& keys, qsizetype slot, double key)
{
    for (; slot < summary.slotCount(); ++slot)
        if (summary.lastKeys[static_cast<std::size_t>(slot)] > key)
        {
            const IndexRange rows = summary.rowsOf(slot);
            for (qsizetype row = rows.begin; row < rows.end; ++row)
                if (keys[row] > key)
                    return row;
        }
    return -1;
}

//! The nearest row before the view and the nearest one after it, for an edge without a row within a
//! pixel: the line comes from there, also across a view without any row. A log axis has such an edge
//! at its low end, where the rows of an even sampling are many pixels apart. Returns the keys of the
//! two rows, 0 for none.
template <typename Keys, typename Values>
std::pair<double, double> addRowsAround(ViewBins& bins, const RowSummary& summary,
                                        const KeyBinning& binning, const QCPRange& keyRange,
                                        IndexRange span, const Keys& keys, const Values& values)
{
    const int all = binning.binCount();
    const int pixel = std::min(kLevel2PixelMultiplier, all);
    const auto add = [&](int bin, qsizetype row) {
        if (row < 0 || !std::isfinite(binning.position(keys[row])))
            return 0.0;
        const StepRatioWalk walk(keys, summary.rowCount, row, summary.gapSpace);
        bins.addRatio(bin, storedRatio(walk.ratio()));
        addValues(bins, bin, { row, row + 1 }, values);
        return static_cast<double>(keys[row]);
    };
    std::pair<double, double> added { 0.0, 0.0 };
    const qsizetype lastSlot = summary.slotCount() - 1; // the view may lie past either end
    if (!bins.hasRows(0, pixel))
        added.first = add(bins.before(), lastRowBefore(summary, keys, std::min(span.begin, lastSlot),
                                                       keyRange.lower));
    if (!bins.hasRows(all - pixel, pixel))
        added.second = add(bins.after(), firstRowAfter(summary, keys, std::max<qsizetype>(span.end - 1, 0),
                                                       keyRange.upper));
    return added;
}

inline MultiColumnBinResult binView(const RowSummary& summary, const KeyBinning& binning,
                                    const QCPRange& keyRange, const QCPMultiDataSource& raw)
{
    ViewBins bins(static_cast<int>(summary.columns.size()), binning.binCount());
    std::pair<double, double> keysAround;
    visitRows(raw, [&](const auto& keys, const auto& values) {
        RisingKeyBins binOf(binning, keyRange);
        const IndexRange span = slotsInView(summary, keyRange);
        for (qsizetype slot = span.begin; slot < span.end;)
        {
            const auto at = static_cast<std::size_t>(slot);
            const int bin = summary.hasKeys(slot)
                ? binOfSlot(binning, binOf, summary.firstKeys[at], summary.lastKeys[at])
                : kNoBin;
            const IndexRange together = bin != kNoBin
                ? slotsOfBin(summary, { slot, span.end }, binOf)
                : IndexRange { slot, slot + 1 };
            if (bin != kNoBin)
                addSlots(bins, bin, summary, together);
            else if (summary.hasKeys(slot))
                addRows(bins, summary, summary.rowsOf(slot), keys, values, binOf);
            slot = together.end;
        }
        keysAround = addRowsAround(bins, summary, binning, keyRange, span, keys, values);
    });
    return bins.kept(summary.hasRowNumbers, [&](int bin) {
        if (bin == bins.before())
            return std::pair(keysAround.first, keysAround.first);
        if (bin == bins.after())
            return std::pair(keysAround.second, keysAround.second);
        return std::pair(binning.centreKey(bin), binning.upperKey(bin));
    });
}

} // namespace detail

// The four bins per pixel a view is drawn from, and the nearest rows outside it when an edge has none.
// nullptr when the raw rows are few enough to draw directly, or the axis cannot show the view, or the
// source lost rows since the summary was made: its owner has not said so yet.
//
// A slot narrower than a pixel goes whole to one bin, a wider one is read row by row. There are at
// most about as many wider slots as pixels, so a view reads few raw rows, whatever their spacing.
inline std::shared_ptr<QCPResampledMultiDataSource> resampleL2Multi(
    const RowSummary& summary,
    const ViewportParams& vp,
    const QCPMultiDataSource& raw)
{
    PROFILE_HERE_N("resampleL2Multi");
    if (summary.slotCount() == 0 || summary.columns.empty() || raw.size() < summary.rowCount
        || fewEnoughToDrawRaw(raw, vp))
        return nullptr;
    const KeyBinning binning(vp.keyRange, l2BinCount(vp), vp.keyScale);
    if (!(binning.width() > 0))
        return nullptr;
    return std::make_shared<QCPResampledMultiDataSource>(
        orderColumnsByTrend(detail::binView(summary, binning, vp.keyRange, raw)));
}

} // namespace qcp::algo
