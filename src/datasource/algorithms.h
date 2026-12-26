#pragma once
#include "numeric-ranges.h"
#include "../axis/scale.h"
#include "../Profiling.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <QtGlobal>

namespace qcp::algo {

struct IndexRange
{
    qsizetype begin = 0;
    qsizetype end = 0;
};

struct GapVector {
    std::vector<uint8_t> data;
    bool hasAnyGap = false;

    explicit GapVector(qsizetype count = 0) : data(static_cast<std::size_t>(count), 0) {}
    uint8_t operator[](qsizetype i) const { return data[static_cast<std::size_t>(i)]; }
    void setGap(qsizetype i)
    {
        data[static_cast<std::size_t>(i)] = 1;
        hasAnyGap = true;
    }
    [[nodiscard]] qsizetype size() const { return static_cast<qsizetype>(data.size()); }
};

// Where a key lies along its axis, growing with the key on the negative half of a log axis too.
inline double shownPosition(const QCPScale& scale, double key)
{
    return scale.isLog() && key < 0.0 ? -scale.toScale(key) : scale.toScale(key);
}

// The gaps before the rows [begin, end); the step into the first of them starts outside, and is no
// gap here. The rows a step is compared with are those of all the keys: whether it is a gap does not
// depend on the rows asked for.
//
// A step is a gap only when it is wider than its neighbours both in key units and in the space the
// axis shows: a sampling even in one space is uneven in the other, so a step measured in key units
// alone calls every decade of a log sweep a hole, and one measured on the axis alone does so with the
// low end of an even sampling. A step from a key that has no place on the axis is measured in key units.
template <IndexableNumericRange KC>
GapVector detectKeyGaps(const KC& keys, qsizetype begin, qsizetype end,
                                 double threshold = kDefaultGapThreshold,
                                 const QCPScale& keyScale = QCPScale())
{
    GapVector gapBefore(end - begin);
    if (threshold <= 0) return gapBefore;

    const qsizetype rows = static_cast<qsizetype>(std::ranges::size(keys));
    const auto shown = [&](qsizetype i)
    { return shownPosition(keyScale, static_cast<double>(keys[i])); };
    const auto keyUnits = [&](qsizetype i) { return static_cast<double>(keys[i]); };
    constexpr double noReference = std::numeric_limits<double>::max();
    const auto stepInto = [&](const auto& measure, qsizetype row)
    { return measure(row) - measure(row - 1); };

    for (qsizetype row = begin + 1; row < end; ++row)
    {
        // The narrower of the neighbouring steps in each space. A repeated key (zero step) draws a
        // vertical edge and says nothing about the sampling, so it is no reference.
        const auto narrower = [&](const auto& measure)
        {
            double ref = noReference;
            if (row > 1 && stepInto(measure, row - 1) > 0.0)
                ref = std::min(ref, stepInto(measure, row - 1));
            if (row + 1 < rows && stepInto(measure, row + 1) > 0.0)
                ref = std::min(ref, stepInto(measure, row + 1));
            return ref;
        };
        const auto isLong = [&](const auto& measure)
        {
            const double reference = narrower(measure);
            return reference < noReference && stepInto(measure, row) > threshold * reference;
        };
        if (isLong(keyUnits)
            && (keyScale.isLinear() || !std::isfinite(stepInto(shown, row)) || isLong(shown)))
            gapBefore.setGap(row - begin);
    }
    return gapBefore;
}

// How many times wider a step from key to key is than the narrower of the steps beside it: the
// measure detectKeyGaps holds against its threshold. 0 for a step to or from a non-finite key, and
// when there is nothing to compare it to: a step of zero is no reference, nor is a NaN one, which
// stands for the step to a row that does not exist.
inline double stepRatio(double before, double step, double after)
{
    constexpr double noReference = std::numeric_limits<double>::max();
    double narrower = noReference;
    if (before > 0)
        narrower = std::min(narrower, before);
    if (after > 0)
        narrower = std::min(narrower, after);
    return step > 0 && step <= noReference && narrower < noReference ? step / narrower : 0.0;
}

// Goes from row to row and gives the stepRatio of the step into each, looking at its neighbours in
// the whole source. On a symlog axis it is the smaller of the ratios in key units and in the shown
// space (see detectKeyGaps). Every key is read, and mapped to that space, once.
template <typename Keys>
class StepRatioWalk
{
public:
    StepRatioWalk(const Keys& keys, qsizetype rows, qsizetype first, const QCPScale& gapSpace)
            : mKeys(keys), mRows(rows), mNextRow(first - 2), mGapSpace(gapSpace),
              mScaled(gapSpace.isSymlog())
    {
        for (int i = 0; i < 4; ++i)
            next();
    }

    [[nodiscard]] double key() const { return mKey; }

    [[nodiscard]] double ratio() const
    {
        return mScaled ? std::min(mInKeys.ratio(), mShown.ratio()) : mInKeys.ratio();
    }

    void next()
    {
        const double nextKey = mNextRow >= 0 && mNextRow < mRows
            ? static_cast<double>(mKeys[mNextRow])
            : std::numeric_limits<double>::quiet_NaN();
        ++mNextRow;
        mKey = mInKeys.last;
        mInKeys.reach(nextKey);
        if (mScaled)
            mShown.reach(mGapSpace.toScale(nextKey));
    }

private:
    // The step into the present row, and those beside it.
    struct Steps
    {
        double last = std::numeric_limits<double>::quiet_NaN(); // the key after the present row
        double before = last;
        double step = last;
        double after = last;

        void reach(double key)
        {
            before = step;
            step = after;
            after = key - last;
            last = key;
        }
        [[nodiscard]] double ratio() const { return stepRatio(before, step, after); }
    };

    const Keys& mKeys;
    qsizetype mRows;
    qsizetype mNextRow; // the first one not read yet
    QCPScale mGapSpace;
    bool mScaled;
    double mKey = 0.0;
    Steps mInKeys;
    Steps mShown;
};

// Binned points say nothing about gaps through their keys: an empty bin is the binning, not a
// hole in the data. Each carries the stepRatio of the raw rows it came from instead, +inf
// where the rows were all NaN (a hole whatever the threshold).
inline GapVector gapsFromStepRatios(const std::vector<float>& ratios, qsizetype begin, qsizetype end,
                                    double threshold)
{
    GapVector gaps(end - begin);
    if (ratios.empty()) return gaps;
    for (qsizetype i = begin; i < end; ++i)
        if (std::isinf(ratios[static_cast<std::size_t>(i)])
            || (threshold > 0 && ratios[static_cast<std::size_t>(i)] > threshold))
            gaps.setGap(i - begin);
    return gaps;
}

// The gaps of keys[begin, end), recomputed only when the range, the threshold or the key space
// changes.
struct GapCache {
    qsizetype begin = -1;
    qsizetype end = -1;
    double threshold = -1;
    QCPScale keyScale;
    GapVector gaps;

    template <IndexableNumericRange KC>
    void update(const KC& keys, qsizetype newBegin, qsizetype newEnd, double newThreshold,
                const QCPScale& newKeyScale = QCPScale())
    {
        if (begin == newBegin && end == newEnd && threshold == newThreshold
            && keyScale == newKeyScale)
            return;
        begin = newBegin;
        end = newEnd;
        threshold = newThreshold;
        keyScale = newKeyScale;
        gaps = detectKeyGaps(keys, begin, end, threshold, keyScale);
    }

    void updateFromRatios(const std::vector<float>& ratios, qsizetype newBegin, qsizetype newEnd,
                          double newThreshold)
    {
        if (begin == newBegin && end == newEnd && threshold == newThreshold)
            return;
        begin = newBegin;
        end = newEnd;
        threshold = newThreshold;
        gaps = gapsFromStepRatios(ratios, begin, end, threshold);
    }
};

// std::ranges searches, not the classic ones: a view's iterator need not be a classic iterator
// (GCC 14's views::iota over 64-bit integers is not one, and std::upper_bound refuses it).
inline constexpr auto asDouble = [](const auto& key) { return static_cast<double>(key); };

template <IndexableNumericRange KC>
qsizetype findBegin(const KC& keys, double sortKey, bool expandedRange = true)
{
    const qsizetype sz = static_cast<qsizetype>(std::ranges::size(keys));
    if (sz == 0) return 0;

    auto it = std::ranges::lower_bound(keys, sortKey, {}, asDouble);
    qsizetype idx = static_cast<qsizetype>(it - std::ranges::begin(keys));
    if (expandedRange && idx > 0)
        --idx;
    return idx;
}

template <IndexableNumericRange KC>
qsizetype findEnd(const KC& keys, double sortKey, bool expandedRange = true)
{
    const qsizetype sz = static_cast<qsizetype>(std::ranges::size(keys));
    if (sz == 0) return 0;

    auto it = std::ranges::upper_bound(keys, sortKey, {}, asDouble);
    qsizetype idx = static_cast<qsizetype>(it - std::ranges::begin(keys));
    if (expandedRange && idx < sz)
        ++idx;
    return idx;
}

template <IndexableNumericRange KC>
QCPRange keyRange(const KC& keys, bool& foundRange, QCP::SignDomain sd = QCP::sdBoth)
{
    foundRange = false;
    const qsizetype sz = static_cast<qsizetype>(std::ranges::size(keys));
    if (sz == 0) return {};

    double lower = std::numeric_limits<double>::max();
    double upper = std::numeric_limits<double>::lowest();
    for (qsizetype i = 0; i < sz; ++i)
    {
        double k = static_cast<double>(keys[i]);
        if (sd == QCP::sdPositive && k <= 0) continue;
        if (sd == QCP::sdNegative && k >= 0) continue;
        if (k < lower) lower = k;
        if (k > upper) upper = k;
        foundRange = true;
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

// O(1) key range for sorted data (sdBoth), O(log n) for sign-domain filtering.
template <IndexableNumericRange KC>
QCPRange keyRangeSorted(const KC& keys, bool& foundRange, QCP::SignDomain sd = QCP::sdBoth)
{
    foundRange = false;
    const qsizetype sz = static_cast<qsizetype>(std::ranges::size(keys));
    if (sz == 0) return {};

    if (sd == QCP::sdBoth)
    {
        foundRange = true;
        return QCPRange(static_cast<double>(keys[0]),
                        static_cast<double>(keys[sz - 1]));
    }

    // For sdPositive/sdNegative, binary search for the boundary
    if (sd == QCP::sdPositive)
    {
        auto it = std::ranges::upper_bound(keys, 0.0, {}, asDouble);
        if (it == std::ranges::end(keys)) return {};
        foundRange = true;
        return QCPRange(static_cast<double>(*it),
                        static_cast<double>(keys[sz - 1]));
    }
    else // sdNegative
    {
        auto it = std::ranges::lower_bound(keys, 0.0, {}, asDouble);
        if (it == std::ranges::begin(keys)) return {};
        --it;
        foundRange = true;
        return QCPRange(static_cast<double>(keys[0]),
                        static_cast<double>(*it));
    }
}

template <IndexableNumericRange KC, IndexableNumericRange VC>
QCPRange valueRange(const KC& keys, const VC& values, bool& foundRange,
                    QCP::SignDomain sd = QCP::sdBoth,
                    const QCPRange& inKeyRange = QCPRange())
{
    foundRange = false;
    const qsizetype sz = static_cast<qsizetype>(std::ranges::size(values));
    if (sz == 0) return {};

    const bool hasKeyRestriction = inKeyRange.lower != inKeyRange.upper
                                    || inKeyRange.lower != 0.0;

    // Keys are sorted (data source contract): restrict the scan to the visible
    // window via binary search instead of testing every key. Callers with
    // unsorted keys (histogram scatter) must not pass a key restriction here.
    qsizetype i0 = 0;
    qsizetype i1 = sz;
    if (hasKeyRestriction)
    {
        i0 = findBegin(keys, inKeyRange.lower, false);
        i1 = findEnd(keys, inKeyRange.upper, false);
    }

    double lower = std::numeric_limits<double>::max();
    double upper = std::numeric_limits<double>::lowest();
    for (qsizetype i = i0; i < i1; ++i)
    {
        double v = static_cast<double>(values[i]);
        // A fit must not stretch to a non-finite value, the way it must not stretch to a NaN.
        if (!std::isfinite(v)) continue;
        if (sd == QCP::sdPositive && v <= 0) continue;
        if (sd == QCP::sdNegative && v >= 0) continue;
        if (v < lower) lower = v;
        if (v > upper) upper = v;
        foundRange = true;
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

namespace detail {

// Shared point-sampling loop: one point per sample, a NaN marker for every key gap and
// every NaN value. mapPoint(k, v) maps a sample into the output space (pixels or data).
template <typename Out, typename Idx, IndexableNumericRange KC, IndexableNumericRange VC,
          typename MapPoint>
void linePointsInto(const KC& keys, const VC& values, qsizetype begin, qsizetype end,
                    double gapThreshold, const GapVector* precomputedGaps,
                    const QCPScale& keyScale, Out& result, Idx* indices,
                    const MapPoint& mapPoint)
{
    using V = std::ranges::range_value_t<VC>;
    Q_ASSERT(begin >= 0 && end <= static_cast<qsizetype>(std::ranges::size(keys)));
    Q_ASSERT(begin >= 0 && end <= static_cast<qsizetype>(std::ranges::size(values)));
    result.clear();
    if (indices) indices->clear();
    const qsizetype count = end - begin;
    if (count <= 0) return;

    GapVector computedGaps;
    if (!precomputedGaps)
        computedGaps = detectKeyGaps(keys, begin, end, gapThreshold, keyScale);
    const auto& gaps = precomputedGaps ? *precomputedGaps : computedGaps;

    result.reserve(static_cast<std::size_t>(count + count / 10));
    if (indices) indices->reserve(static_cast<std::size_t>(count + count / 10));

    const auto nanPt = QPointF(qQNaN(), qQNaN());
    for (qsizetype i = begin; i < end; ++i)
    {
        qsizetype ri = i - begin;
        if (gaps.hasAnyGap && gaps[ri])
        {
            result.push_back(nanPt);
            if (indices) indices->push_back(-1);
        }

        double v = static_cast<double>(values[i]);
        if constexpr (!std::is_integral_v<V>)
        {
            if (std::isnan(v))
            {
                result.push_back(nanPt);
                if (indices) indices->push_back(-1);
                continue;
            }
        }

        result.push_back(mapPoint(static_cast<double>(keys[i]), v));
        if (indices) indices->push_back(i);
    }
}

// Sample -> data point.
struct DataPointMap
{
    QPointF operator()(double k, double v) const { return QPointF(k, v); }
};

// Bucket grid of the data-space envelope: buckets of a fixed key width.
struct KeyBucketGrid
{
    double anchor;
    double width;

    [[nodiscard]] double startFor(double k) const { return anchor + std::floor((k - anchor) / width) * width; }
    [[nodiscard]] double epsilonFor(double) const { return width; }
};

// The same buckets on a log key axis, where a bucket must hold an equal span of log10(key):
// equal key widths would thin a decade into one pixel and keep a thousand at the low end.
// \a width and \a anchor are in decades, the keys it returns are in key units. Negative keys rise
// towards zero, so their place is the negated logarithm of their magnitude: \a sign is -1 there.
struct LogKeyBucketGrid
{
    double anchor;
    double width;
    double sign = 1.0;

    [[nodiscard]] static double placeOf(double k, double sign)
    {
        return sign * std::log10(sign * k);
    }
    [[nodiscard]] double startFor(double k) const
    {
        if (!(sign * k > 0)) return k;
        const double place = anchor + std::floor((placeOf(k, sign) - anchor) / width) * width;
        return sign * std::pow(10.0, sign * place);
    }
    [[nodiscard]] double epsilonFor(double start) const
    {
        return sign * start > 0 ? start * (std::pow(10.0, sign * width) - 1.0) : width;
    }
};

// The same buckets on a scale axis: equal widths in key units would thin the linear band of a
// symlog axis into one pixel. \a anchor and \a width are in scale units, the keys it returns are
// in key units.
struct ScaleBucketGrid
{
    QCPScale scale;
    double anchor;
    double width;

    [[nodiscard]] double startFor(double k) const
    {
        const double pos = scale.toScale(k);
        return scale.fromScale(anchor + std::floor((pos - anchor) / width) * width);
    }
    [[nodiscard]] double epsilonFor(double start) const
    {
        return scale.fromScale(scale.toScale(start) + width) - start;
    }
};

// The min/max envelope: one bucket per grid cell, up to four points per bucket (first, min,
// max, last) so peaks survive when many samples land on one pixel.
template <typename Out, typename Idx, IndexableNumericRange KC, IndexableNumericRange VC,
          typename Grid, typename MapPoint>
void envelopeInto(const KC& keys, const VC& values, qsizetype begin, qsizetype end,
                  qsizetype reserveHint, double gapThreshold, const GapVector* precomputedGaps,
                  const QCPScale& keyScale, Out& result, Idx* indices, const Grid& grid,
                  const MapPoint& mapPoint)
{
    PROFILE_HERE_N("envelopeInto");
    GapVector computedGaps;
    if (!precomputedGaps)
        computedGaps = detectKeyGaps(keys, begin, end, gapThreshold, keyScale);
    const auto& gaps = precomputedGaps ? *precomputedGaps : computedGaps;
    const auto nanPt = QPointF(qQNaN(), qQNaN());

    result.clear();
    if (indices) indices->clear();
    result.reserve(static_cast<std::size_t>(reserveHint));
    if (indices) indices->reserve(static_cast<std::size_t>(reserveHint));

    auto emitPoint = [&](const QPointF& p, qsizetype index) {
        result.push_back(p);
        if (indices) indices->push_back(index);
    };

    auto flushInterval = [&](qsizetype intervalFirst, qsizetype intervalLast,
                             qsizetype intervalCount, double intervalStartKey,
                             double lastEndKey, double minVal, double maxVal, qsizetype minIdx,
                             qsizetype maxIdx, double epsilon, double nextKey) {
        if (intervalCount >= 2)
        {
            double firstVal = static_cast<double>(values[intervalFirst]);
            if (lastEndKey < intervalStartKey - epsilon)
                emitPoint(mapPoint(intervalStartKey + epsilon * 0.2, firstVal), intervalFirst);
            // In time order: min first on a falling line would zigzag inside every pixel.
            const bool maxFirst = maxIdx < minIdx;
            emitPoint(mapPoint(intervalStartKey + epsilon * 0.25, maxFirst ? maxVal : minVal),
                      maxFirst ? maxIdx : minIdx);
            emitPoint(mapPoint(intervalStartKey + epsilon * 0.75, maxFirst ? minVal : maxVal),
                      maxFirst ? minIdx : maxIdx);
            if (nextKey > intervalStartKey + epsilon * 2)
                emitPoint(mapPoint(intervalStartKey + epsilon * 0.8,
                                   static_cast<double>(values[intervalLast])), intervalLast);
        }
        else
        {
            emitPoint(mapPoint(static_cast<double>(keys[intervalFirst]),
                               static_cast<double>(values[intervalFirst])), intervalFirst);
        }
    };

    qsizetype i = begin;
    using V = std::ranges::range_value_t<VC>;
    if constexpr (!std::is_integral_v<V>)
    {
        while (i < end && std::isnan(static_cast<double>(values[i])))
            ++i;
    }
    if (i >= end) return;

    double minValue = static_cast<double>(values[i]);
    double maxValue = minValue;
    qsizetype minIndex = i;
    qsizetype maxIndex = i;
    qsizetype currentIntervalFirst = i;
    qsizetype currentIntervalLast = i;

    double currentIntervalStartKey = grid.startFor(static_cast<double>(keys[i]));
    double lastIntervalEndKey = currentIntervalStartKey;
    double keyEpsilon = grid.epsilonFor(currentIntervalStartKey);
    double nextBoundary = currentIntervalStartKey + keyEpsilon;

    qsizetype intervalDataCount = 1;
    ++i;

    const uint8_t* gapData = gaps.data.data();
    const bool hasAnyGap = gaps.hasAnyGap;

    auto startInterval = [&](qsizetype index, double k, double v, double endOfPrevious) {
        lastIntervalEndKey = endOfPrevious;
        minValue = v;
        maxValue = v;
        minIndex = index;
        maxIndex = index;
        currentIntervalFirst = index;
        currentIntervalLast = index;
        currentIntervalStartKey = grid.startFor(k);
        keyEpsilon = grid.epsilonFor(currentIntervalStartKey);
        nextBoundary = currentIntervalStartKey + keyEpsilon;
        intervalDataCount = 1;
    };
    auto flushCurrent = [&](double nextKey) {
        flushInterval(currentIntervalFirst, currentIntervalLast, intervalDataCount,
                      currentIntervalStartKey, lastIntervalEndKey, minValue, maxValue, minIndex,
                      maxIndex, keyEpsilon, nextKey);
    };

    // NaN means "no sample". A run of NaN wider than a pixel is a hole you can see,
    // so it breaks the line like a key gap; skipping it bridged the hole whenever
    // zoomed out. Narrower runs (e.g. every other sample NaN) are skipped, so the
    // line still shows at this zoom.
    bool inNaNRun = false;
    while (i < end)
    {
        double v = static_cast<double>(values[i]);
        double k = static_cast<double>(keys[i]);
        if constexpr (!std::is_integral_v<V>)
        {
            if (std::isnan(v))
            {
                inNaNRun = true;
                ++i;
                continue;
            }
        }
        const bool visibleNaNHole = inNaNRun
            && qAbs(k - static_cast<double>(keys[currentIntervalLast])) > keyEpsilon;
        inNaNRun = false;

        if (visibleNaNHole || (hasAnyGap && gapData[static_cast<std::size_t>(i - begin)]))
        {
            flushCurrent(k);
            emitPoint(nanPt, -1);
            startInterval(i, k, v, currentIntervalStartKey);
            ++i;
            continue;
        }

        if (k < nextBoundary)
        {
            if (v < minValue) { minValue = v; minIndex = i; }
            if (v > maxValue) { maxValue = v; maxIndex = i; }
            ++intervalDataCount;
            currentIntervalLast = i;
        }
        else
        {
            flushCurrent(k);
            startInterval(i, k, v, static_cast<double>(keys[i - 1]));
        }
        ++i;
    }
    flushCurrent(currentIntervalStartKey + keyEpsilon * 3);
}

} // namespace detail

namespace detail {

// The key pixels a run of rows spans, and how its keys are placed on the axis.
struct KeySpan
{
    double firstKey;
    double sign; // of the keys, on a log axis
    bool decades; // else a log axis cannot place both ends
    double pixels;
    qsizetype rows;

    // A NaN end key makes the span NaN: the envelope's reserve size would overflow, draw raw.
    [[nodiscard]] bool thins() const
    {
        return std::isfinite(pixels) && static_cast<double>(rows) >= 2 * pixels + 2;
    }
    [[nodiscard]] bool thinsLike(const KeySpan& other) const
    {
        return thins() == other.thins() && (!thins() || decades == other.decades);
    }
};

[[nodiscard]] inline KeySpan keySpanOf(double firstKey, double lastKey, qsizetype rows,
                                       double pixelsPerKey, const QCPScale& keyScale)
{
    const double sign = lastKey < 0 ? -1.0 : 1.0;
    const bool decades = keyScale.isLog() && sign * firstKey > 0 && sign * lastKey > 0;
    // Log10 rather than QCPScale::toScale: a log axis must keep the exact decade arithmetic it
    // has always had (toScale computes log/ln(base), one ulp off, which moves log pictures).
    const double scaleSpan = keyScale.isSymlog()
        ? qAbs(keyScale.toScale(lastKey) - keyScale.toScale(firstKey))
        : qAbs(lastKey - firstKey);
    const double pixels = pixelsPerKey * (decades ? qAbs(std::log10(sign * lastKey) - std::log10(sign * firstKey))
                                                  : scaleSpan);
    return { firstKey, sign, decades, pixels, rows };
}

// Data-space counterpart: the same envelope, one bucket per 1 / pixelsPerKey key units, per
// 1 / pixelsPerKey decades when the key axis is logarithmic, or per 1 / pixelsPerKey scale units
// when it is not linear. The points are written straight into the vector that goes back to the
// caller. The rows of \a thinned decide whether to thin, and where the buckets start: one row far
// outside the view would else make the line look too sparse to thin.
template <bool WithIndices, IndexableNumericRange KC, IndexableNumericRange VC>
std::vector<QPointF> linesInDataImpl(const KC& keys, const VC& values, qsizetype begin,
                                     qsizetype end, double pixelsPerKey, double gapThreshold,
                                     const GapVector* precomputedGaps,
                                     [[maybe_unused]] std::vector<qsizetype>* sourceIndices,
                                     const QCPScale& keyScale, IndexRange thinned)
{
    Q_ASSERT(begin >= 0 && end <= static_cast<qsizetype>(std::ranges::size(keys)));
    Q_ASSERT(begin >= 0 && end <= static_cast<qsizetype>(std::ranges::size(values)));
    std::vector<QPointF> pts;
    std::vector<qsizetype> indices;
    std::vector<qsizetype>* idx = nullptr;
    if constexpr (WithIndices)
    {
        sourceIndices->clear();
        idx = &indices;
    }

    if (end <= begin) return pts;
    const qsizetype dataCount = thinned.end - thinned.begin;
    if (dataCount <= 0)
        thinned = { begin, end }; // only rows outside the view: too few to thin

    const KeySpan span = keySpanOf(static_cast<double>(keys[thinned.begin]),
                                   static_cast<double>(keys[thinned.end - 1]), dataCount,
                                   pixelsPerKey, keyScale);
    if (pixelsPerKey <= 0 || !span.thins())
    {
        linePointsInto(keys, values, begin, end, gapThreshold, precomputedGaps, keyScale, pts,
                       idx, DataPointMap {});
    }
    else
    {
        const qsizetype reserveHint = static_cast<qsizetype>(2 * span.pixels + 2) + 4;
        if (span.decades)
            envelopeInto(keys, values, begin, end, reserveHint, gapThreshold, precomputedGaps,
                         keyScale, pts, idx,
                         LogKeyBucketGrid { LogKeyBucketGrid::placeOf(span.firstKey, span.sign),
                                            1.0 / pixelsPerKey, span.sign },
                         DataPointMap {});
        else if (keyScale.isSymlog())
            envelopeInto(keys, values, begin, end, reserveHint, gapThreshold, precomputedGaps,
                         keyScale, pts, idx,
                         ScaleBucketGrid { keyScale, keyScale.toScale(span.firstKey),
                                           1.0 / pixelsPerKey },
                         DataPointMap {});
        else
            envelopeInto(keys, values, begin, end, reserveHint, gapThreshold, precomputedGaps,
                         keyScale, pts, idx, KeyBucketGrid { span.firstKey, 1.0 / pixelsPerKey },
                         DataPointMap {});
    }

    if constexpr (WithIndices) *sourceIndices = std::move(indices);
    return pts;
}

} // namespace detail

// Data-space line points in (key, value) units, NaN-separated where a key gap or a visible
// NaN hole breaks the line. pixelsPerKey <= 0 keeps every
// point; otherwise the line is thinned to the min/max envelope, one bucket per key pixel: per
// pixel of key when \a keyScale is linear, per pixel of log10(key) when it is logarithmic
// (pixelsPerKey then counts pixels per decade), per pixel of scale space otherwise. \a thinned are
// the rows that decide whether to thin, all of them by default.
template <IndexableNumericRange KC, IndexableNumericRange VC>
std::vector<QPointF> linesInData(const KC& keys, const VC& values, qsizetype begin, qsizetype end,
                                 double pixelsPerKey, std::vector<qsizetype>* sourceIndices = nullptr,
                                 double gapThreshold = kDefaultGapThreshold,
                                 const GapVector* precomputedGaps = nullptr,
                                 const QCPScale& keyScale = QCPScale(),
                                 std::optional<IndexRange> thinned = std::nullopt)
{
    const IndexRange deciding = thinned.value_or(IndexRange { begin, end });
    if (!sourceIndices)
        return detail::linesInDataImpl<false>(keys, values, begin, end, pixelsPerKey, gapThreshold,
                                             precomputedGaps, nullptr, keyScale, deciding);
    return detail::linesInDataImpl<true>(keys, values, begin, end, pixelsPerKey, gapThreshold,
                                         precomputedGaps, sourceIndices, keyScale, deciding);
}

} // namespace qcp::algo
