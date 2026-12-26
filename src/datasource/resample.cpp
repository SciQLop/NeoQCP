#include "resample.h"
#include "cell-span.h"
#include "smooth-cells.h"
#include "datasource-2d.h"
#include "Profiling.hpp"
#include "graph-resampler.h" // for inner-pool.h; with that one alone, GCC 16 makes the loops here 5 to 15 % slower
#include <axis/range.h>
#include <datasource/colormap-data.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>
#include <QThread>

namespace qcp::algo2d {

namespace {

std::vector<double> generateRange(double start, double end, int n, const QCPScale& scale)
{
    std::vector<double> range(n);
    if (n <= 1)
    {
        if (n == 1)
            range[0] = start;
        return range;
    }
    // Log10 rather than QCPScale::toScale: a log axis keeps the exact arithmetic it has always
    // had, or its reference pictures move.
    const bool logRange = (start > 0 && end > 0) || (start < 0 && end < 0);
    if (scale.isLog() && logRange)
    {
        const double sign = start < 0 ? -1.0 : 1.0;
        const double logStart = std::log10(std::abs(start));
        const double step = (std::log10(std::abs(end)) - logStart) / (n - 1);
        for (int i = 0; i < n; ++i)
            range[i] = sign * std::pow(10.0, logStart + i * step);
    }
    else if (scale.isSymlog())
    {
        const double scaleStart = scale.toScale(start);
        const double step = (scale.toScale(end) - scaleStart) / (n - 1);
        for (int i = 0; i < n; ++i)
            range[i] = scale.fromScale(scaleStart + i * step);
    }
    else
    {
        double step = (end - start) / (n - 1);
        for (int i = 0; i < n; ++i)
            range[i] = start + i * step;
    }
    return range;
}

// Column boundaries halfway between two columns *on screen*: arithmetic on a linear axis,
// geometric on a log one, the scale-space midpoint on any other. The linear branch is the one it
// has always been, to the operation.
std::vector<double> generateBinEdges(const std::vector<double>& centers, const QCPScale& scale)
{
    int n = static_cast<int>(centers.size());
    std::vector<double> edges(n + 1);
    if (n == 0) return edges;
    const bool allPositive = centers.front() > 0 && centers.back() > 0;
    const bool allNegative = centers.front() < 0 && centers.back() < 0;
    const bool log = scale.isLog() && (allPositive || allNegative);
    const double logSign = allNegative ? -1.0 : 1.0;
    const auto magnitude = [](double value) { return std::abs(value); };
    const bool symlog = !log && scale.isSymlog();
    if (n == 1)
    {
        if (log)
        {
            const double near = magnitude(centers[0]) / std::sqrt(10.0);
            const double far = magnitude(centers[0]) * std::sqrt(10.0);
            edges[0] = allNegative ? -far : near;
            edges[1] = allNegative ? -near : far;
        }
        else if (symlog)
        {
            const double pos = scale.toScale(centers[0]);
            edges[0] = scale.fromScale(pos - 0.5);
            edges[1] = scale.fromScale(pos + 0.5);
        }
        else
        {
            edges[0] = centers[0] - 0.5;
            edges[1] = centers[0] + 0.5;
        }
        return edges;
    }
    if (log)
    {
        edges[0] = logSign
            * (magnitude(centers[0]) / std::sqrt(magnitude(centers[1]) / magnitude(centers[0])));
        for (int i = 1; i < n; ++i)
            edges[i] = logSign * std::sqrt(magnitude(centers[i - 1]) * magnitude(centers[i]));
        edges[n] = logSign
            * (magnitude(centers[n - 1])
               * std::sqrt(magnitude(centers[n - 1]) / magnitude(centers[n - 2])));
        return edges;
    }
    if (symlog)
    {
        const auto mid = [&](double a, double b)
        { return scale.fromScale((scale.toScale(a) + scale.toScale(b)) * 0.5); };
        const double lo = scale.toScale(centers[0]);
        const double loStep = scale.toScale(centers[1]) - lo;
        edges[0] = scale.fromScale(lo - loStep * 0.5);
        for (int i = 1; i < n; ++i)
            edges[i] = mid(centers[i - 1], centers[i]);
        const double hi = scale.toScale(centers[n - 1]);
        const double hiStep = hi - scale.toScale(centers[n - 2]);
        edges[n] = scale.fromScale(hi + hiStep * 0.5);
        return edges;
    }
    edges[0] = centers[0] - (centers[1] - centers[0]) * 0.5;
    for (int i = 1; i < n; ++i)
        edges[i] = (centers[i - 1] + centers[i]) * 0.5;
    edges[n] = centers[n - 1] + (centers[n - 1] - centers[n - 2]) * 0.5;
    return edges;
}

// How a column's samples are accumulated. Each space is a template argument rather than a runtime
// flag: a call the compiler cannot see into (toScale, fromScale) must not sit in the per-sample
// code of the linear and log paths, where it costs ~20 % on a wide resample.
enum class ValueSpace { Linear, Log10, Scale };

template <ValueSpace Space>
double sampleValue(const QCPScale& scale, double v)
{
    if constexpr (Space == ValueSpace::Log10) return std::log10(v);
    else if constexpr (Space == ValueSpace::Scale) return scale.toScale(v);
    else return v;
}

template <ValueSpace Space>
double valueFromMean(const QCPScale& scale, double v)
{
    if constexpr (Space == ValueSpace::Log10) return std::pow(10.0, v);
    else if constexpr (Space == ValueSpace::Scale) return scale.fromScale(v);
    else return v;
}

template <typename F>
void dispatchValueSpace(ValueSpace space, F&& f)
{
    switch (space)
    {
    case ValueSpace::Log10: f(std::integral_constant<ValueSpace, ValueSpace::Log10> {}); break;
    case ValueSpace::Scale: f(std::integral_constant<ValueSpace, ValueSpace::Scale> {}); break;
    default: f(std::integral_constant<ValueSpace, ValueSpace::Linear> {}); break;
    }
}

qsizetype lowerBoundRaw(const double* x, qsizetype begin, qsizetype end, double value)
{
    qsizetype lo = begin, hi = end;
    while (lo < hi)
    {
        qsizetype mid = lo + (hi - lo) / 2;
        if (x[mid] < value)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

qsizetype lowerBoundVirtual(const QCPDataSource2D& src, qsizetype begin, qsizetype end,
                            double value)
{
    qsizetype lo = begin, hi = end;
    while (lo < hi)
    {
        qsizetype mid = lo + (hi - lo) / 2;
        if (src.xAt(mid) < value)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

struct BinRange { int lo, hi; };

//! A cell reaching less than this part of a bin's width into it is not in it: borders that are the
//! same come out a rounding error apart.
constexpr double kSliver = 1e-3;

//! The bins a cell covers, both ends included.
BinRange binsOf(const CellSpan& cell, const std::vector<double>& edges)
{
    const int last = static_cast<int>(edges.size()) - 2;
    const auto binHolding = [&](double value)
    {
        const auto above = std::upper_bound(edges.begin(), edges.end(), value);
        return std::clamp(static_cast<int>(above - edges.begin()) - 1, 0, last);
    };
    const auto width = [&](int bin) { return edges[bin + 1] - edges[bin]; };
    int lo = binHolding(cell.lower);
    if (lo < last && edges[lo + 1] - cell.lower < kSliver * width(lo))
        ++lo;
    int hi = binHolding(cell.upper);
    if (hi > 0 && cell.upper - edges[hi] < kSliver * width(hi))
        --hi;
    return { lo, std::max(lo, hi) };
}

// Accessors that use raw arrays when available, virtual calls otherwise.
template <typename YValues, typename ZValues>
struct RawAccessor
{
    const double* x;
    YValues y;
    ZValues z;
    qsizetype ys;
    bool yIs2D;

    double xAt(qsizetype i) const { return x[i]; }
    double yAt(qsizetype i, qsizetype j) const
    {
        return yIs2D ? y[static_cast<std::ptrdiff_t>(i) * static_cast<std::ptrdiff_t>(ys) + j]
                     : y[j];
    }
    double zAt(qsizetype i, qsizetype j) const
    {
        return z[static_cast<std::ptrdiff_t>(i) * static_cast<std::ptrdiff_t>(ys) + j];
    }

    qsizetype lowerBound(qsizetype begin, qsizetype end, double value) const
    {
        return lowerBoundRaw(x, begin, end, value);
    }
};

//! z kept row by row, as a grid of cells has it.
template <typename YValues>
struct RowsAccessor
{
    const double* x;
    YValues y;
    const double* z;
    qsizetype columns;

    double xAt(qsizetype i) const { return x[i]; }
    double yAt(qsizetype, qsizetype j) const { return y[j]; }
    double zAt(qsizetype i, qsizetype j) const { return z[j * columns + i]; }

    qsizetype lowerBound(qsizetype begin, qsizetype end, double value) const
    {
        return lowerBoundRaw(x, begin, end, value);
    }
};

struct VirtualAccessor
{
    const QCPDataSource2D& src;
    qsizetype ys;
    bool yIs2D;

    double xAt(qsizetype i) const { return src.xAt(i); }
    double yAt(qsizetype i, qsizetype j) const { return src.yAt(i, j); }
    double zAt(qsizetype i, qsizetype j) const { return src.zAt(i, j); }

    qsizetype lowerBound(qsizetype begin, qsizetype end, double value) const
    {
        return lowerBoundVirtual(src, begin, end, value);
    }
};

// Processes target bins [xbBegin, xbEnd) only, writing into the shared
// accum/counts buffers (sized nx*ny) at indices xb*ny+yb for xb in that
// range. Disjoint target-bin ranges write disjoint index ranges, so this is
// safe to call from multiple threads concurrently with no locking, as long
// as each thread owns a non-overlapping [xbBegin, xbEnd) partition -- each
// worker seeds its own local srcCursor and yBinRanges rather than sharing
// the sequential-scan state the single-chunk case relies on.
//
// \a alpha is read only by the instance for cells that have one, in the order of rawZRows().
template <ValueSpace Space, bool WithAlpha, typename Accessor>
void resampleRange(
    const Accessor& acc,
    int xbBegin, int xbEnd,
    qsizetype xBegin, qsizetype xEnd, qsizetype ctxBegin, qsizetype ctxCount,
    const std::vector<double>& xEdges, const std::vector<bool>& gapBetween,
    const std::vector<double>& yEdges, const QCPRange& yRange,
    int ny, qsizetype ys,
    const QCPScale& xScale, const QCPScale& yScale, AxisSpace xSpace, AxisSpace ySpace, bool variableY,
    const QCPScale& zScale, const QCPDataSource2D& source, bool columnsAreGiven, bool rowsAreGiven,
    const unsigned char* alpha, qsizetype alphaColumns,
    double* accum, uint32_t* counts, uint8_t* nonPositive, double* weights)
{
    auto computeYBinRanges = [&](qsizetype col, std::vector<BinRange>& ranges) {
        for (qsizetype yj = 0; yj < ys; ++yj)
        {
            const CellSpan row = rowsAreGiven
                ? *givenRowSpan(source, col, yj)
                : cellSpan(ySpace, yScale, yj > 0 ? acc.yAt(col, yj - 1) : kNoNeighbour,
                           acc.yAt(col, yj), yj < ys - 1 ? acc.yAt(col, yj + 1) : kNoNeighbour);
            ranges[yj]
                = row.overlaps(yRange.lower, yRange.upper) ? binsOf(row, yEdges) : BinRange { 0, -1 };
        }
    };

    std::vector<BinRange> yBinRanges(ys);
    if (!variableY)
        computeYBinRanges(xBegin, yBinRanges);

    // Seed this chunk's own cursor: for the first chunk this is xBegin (same
    // as the single-threaded scan); for any other chunk, a binary search at
    // the chunk's first bin edge.
    qsizetype srcCursor
        = (xbBegin == 0) ? xBegin : acc.lowerBound(xBegin, xEnd, xEdges[xbBegin]);

    for (int xb = xbBegin; xb < xbEnd; ++xb)
    {
        double binLo = xEdges[xb];
        double binHi = xEdges[xb + 1];

        const qsizetype keyBegin = acc.lowerBound(srcCursor, xEnd, binLo);
        qsizetype colBegin = keyBegin;
        if (colBegin > xBegin) --colBegin;

        qsizetype colEnd = acc.lowerBound(colBegin, xEnd, binHi);
        if (colEnd < xEnd) ++colEnd;
        // A bin with no sample of its own (a grid coarser than the pixels) is filled by the
        // column whose span covers its centre, so a sparse key axis still paints its own band.
        // keyBegin already is the first key at or past binLo, so this is a comparison, not a search.
        const bool binHasKeys = keyBegin < xEnd && acc.xAt(keyBegin) < binHi;
        const double binCenter = (binLo + binHi) * 0.5;

        for (qsizetype xi = colBegin; xi < colEnd; ++xi)
        {
            qsizetype ci = xi - ctxBegin;
            double xVal = acc.xAt(xi);

            bool gapLeft = (ci > 0) && gapBetween[ci - 1];
            bool gapRight = (ci < ctxCount - 1) && gapBetween[ci];

            const CellSpan column = columnsAreGiven
                ? *givenColumnSpan(source, xi)
                : cellSpan(xSpace, xScale, ci > 0 && !gapLeft ? acc.xAt(xi - 1) : kNoNeighbour, xVal,
                           ci < ctxCount - 1 && !gapRight ? acc.xAt(xi + 1) : kNoNeighbour);
            const auto [fillLo, fillHi] = column;
            if (!column.overlaps(binLo, binHi))
                continue;

            const auto [xBinLo, xBinHi] = binsOf(column, xEdges);

            // A sample contributes to the bin that holds its key; with no sample in the bin, the
            // one whose span covers the bin's centre does. Where a bin holds samples, exactly
            // those contribute, as they always have.
            const bool keyInBin = xb >= xBinLo && xb <= xBinHi;
            if (!keyInBin && (binHasKeys || !(fillLo <= binCenter && binCenter <= fillHi)))
                continue;

            if (variableY)
                computeYBinRanges(xi, yBinRanges);

            int obBase = xb * ny;

            for (int yj = 0; yj < ys; ++yj)
            {
                double yVal = acc.yAt(xi, yj);
                if (std::isnan(yVal))
                    continue;
                double zVal = acc.zAt(xi, yj);
                if (std::isnan(zVal))
                    continue;

                int yLo = yBinRanges[yj].lo;
                int yHi = yBinRanges[yj].hi;
                unsigned char cellAlpha = 1;
                if constexpr (WithAlpha)
                    cellAlpha = alpha[yj * alphaColumns + xi];

                if constexpr (Space == ValueSpace::Log10)
                {
                    if (zVal <= 0)
                    {
                        for (int yb = yLo; yb <= yHi; ++yb)
                            nonPositive[obBase + yb] = std::max(nonPositive[obBase + yb], cellAlpha);
                        continue;
                    }
                }
                double sample = sampleValue<Space>(zScale, zVal);
                if constexpr (WithAlpha)
                    sample *= cellAlpha;
                for (int yb = yLo; yb <= yHi; ++yb)
                {
                    int idx = obBase + yb;
                    accum[idx] += sample;
                    counts[idx] += 1;
                    if constexpr (WithAlpha)
                        weights[idx] += cellAlpha;
                }
            }
        }

        srcCursor = colBegin;
    }
}

template <typename Accessor>
void resampleImpl(
    const Accessor& acc,
    qsizetype xBegin, qsizetype xEnd, qsizetype ctxBegin, qsizetype ctxEnd,
    const std::vector<double>& xAxis, const std::vector<double>& yAxis,
    const std::vector<double>& xEdges, const std::vector<double>& yEdges, const QCPRange& yRange,
    int nx, int ny, qsizetype ys,
    bool variableY, const ResampleOptions& options,
    const QCPDataSource2D& source, bool columnsAreGiven, bool rowsAreGiven,
    const unsigned char* alpha, qsizetype alphaColumns,
    double* outData, unsigned char* outAlpha,
    ResampleCache* cache)
{
    const QCPScale& xScale = options.xScale;
    const QCPScale& yScale = options.yScale;
    const QCPScale& zScale = options.zScale;
    const double gapThreshold = options.gapThreshold;
    const qsizetype ctxCount = ctxEnd - ctxBegin;
    // The same condition generateRange() grids with: a range on one side of zero follows its
    // scale, one crossing zero stays linear.
    const AxisSpace xSpace = axisSpace(xScale, QCPRange(xAxis.front(), xAxis.back()));
    const AxisSpace ySpace = axisSpace(yScale, yRange);

    std::vector<bool> localGapBetween;
    std::vector<bool>& gapBetween = cache ? cache->gapBetween : localGapBetween;
    gapBetween.assign(ctxCount, false);

    // Gap detection
    if (gapThreshold > 0 && ctxCount > 2)
    {
        for (qsizetype i = 0; i < ctxCount - 1; ++i)
        {
            const qsizetype column = ctxBegin + i;
            const ColumnStep step { i > 0 ? acc.xAt(column - 1) : kNoNeighbour, acc.xAt(column),
                                    acc.xAt(column + 1),
                                    i + 2 < ctxCount ? acc.xAt(column + 2) : kNoNeighbour };
            gapBetween[i] = isGap(step, xSpace, xScale, gapThreshold);
        }
    }

    // Accumulation buffers
    int total = nx * ny;
    std::vector<double> localAccum;
    std::vector<uint32_t> localCounts;
    std::vector<double>& accum = cache ? cache->accum : localAccum;
    std::vector<uint32_t>& counts = cache ? cache->counts : localCounts;
    accum.assign(total, 0.0);
    counts.assign(total, 0);
    std::vector<uint8_t> localNonPositive;
    std::vector<uint8_t>& nonPositive = cache ? cache->nonPositive : localNonPositive;
    const ValueSpace zSpace = zScale.isLog() ? ValueSpace::Log10
        : (zScale.isSymlog() ? ValueSpace::Scale : ValueSpace::Linear);
    nonPositive.assign(zSpace == ValueSpace::Log10 ? total : 0, 0);
    std::vector<double> localWeights;
    std::vector<double>& weights = cache ? cache->weights : localWeights;
    weights.assign(alpha ? total : 0, 0.0);

    auto worker = [&](int xbBegin, int xbEnd) {
        dispatchValueSpace(zSpace, [&](auto space)
        {
            const auto run = [&](auto withAlpha)
            {
                resampleRange<decltype(space)::value, decltype(withAlpha)::value>(
                    acc, xbBegin, xbEnd, xBegin, xEnd, ctxBegin, ctxCount, xEdges, gapBetween,
                    yEdges, yRange, ny, ys, xScale, yScale, xSpace, ySpace, variableY, zScale,
                    source, columnsAreGiven, rowsAreGiven, alpha, alphaColumns, accum.data(), counts.data(),
                    nonPositive.data(), weights.data());
            };
            if (alpha)
                run(std::true_type {});
            else
                run(std::false_type {});
        });
    };

    // Parallelize by target-bin range: each thread's writes land in disjoint
    // xb*ny+yb slices, so no synchronization is needed beyond waiting for all
    // chunks to finish. Only worth it once there's enough work to amortize
    // the thread dispatch cost (cost is ~O(visible source cells) regardless
    // of target size, so gate on that, not on nx).
    long long cellBudget
        = static_cast<long long>(xEnd - xBegin) * static_cast<long long>(ys);
    int threadCount = options.forceSerial ? 1 : qcp::algo::innerThreadCount();
    threadCount = std::min(threadCount, nx);
    if (threadCount <= 1 || cellBudget < 1'000'000)
        worker(0, nx);
    else
        qcp::algo::forEachChunk(nx, threadCount, worker);

    // Write directly to output array (layout: valueIndex * keySize + keyIndex).
    // O(nx*ny) -- independent of source size, so gate on the output grid
    // itself rather than cellBudget; parallelizable the same way since each
    // thread owns a disjoint range of source columns i (and therefore of
    // dstIdx = j*nx+i, since i doesn't repeat across chunks).
    // A log bin holding only z <= 0 keeps 0 so it still draws the lowest colour.
    auto writeOutput = [&](int iBegin, int iEnd) {
        dispatchValueSpace(zSpace, [&](auto space)
        {
            constexpr ValueSpace S = decltype(space)::value;
            for (int i = iBegin; i < iEnd; ++i)
            {
                for (int j = 0; j < ny; ++j)
                {
                    const int srcIdx = i * ny + j;
                    double value = std::nan("");
                    // The total weight: how many samples, or the sum of their alphas.
                    const double weight = outAlpha ? weights[srcIdx] : counts[srcIdx];
                    if (weight > 0)
                        value = valueFromMean<S>(zScale, accum[srcIdx] / weight);
                    else if constexpr (S == ValueSpace::Log10)
                        if (nonPositive[srcIdx]) value = 0.0;
                    outData[j * nx + i] = value;
                    if (outAlpha)
                        outAlpha[j * nx + i] = weight > 0
                            ? static_cast<unsigned char>(std::lround(weight / counts[srcIdx]))
                            : (nonPositive.empty() ? 0 : nonPositive[srcIdx]);
                }
            }
        });
    };
    if (threadCount <= 1 || static_cast<long long>(nx) * ny < 1'000'000)
        writeOutput(0, nx);
    else
        qcp::algo::forEachChunk(nx, threadCount, writeOutput);
}

} // anonymous namespace

QCPColorMapData* resample(const QCPDataSource2D& src, qsizetype xBegin, qsizetype xEnd,
                          const QCPRange& xRange, const QCPRange& yRange, int targetWidth,
                          int targetHeight, const ResampleOptions& options, ResampleCache* cache)
{
    PROFILE_HERE_N("resample");
    const QCPScale& xScale = options.xScale;
    const QCPScale& yScale = options.yScale;
    const qsizetype srcCount = xEnd - xBegin;
    if (srcCount < 1 || targetWidth < 1 || targetHeight < 1)
        return nullptr;
    const bool columnsAreGiven = givenColumnSpan(src, 0).has_value();
    const bool rowsAreGiven = src.ySize() > 0 && givenRowSpan(src, 0, 0);
    if (src.xSize() == 1 && !columnsAreGiven)
        return nullptr;
    if (xRange.lower >= xRange.upper || yRange.lower >= yRange.upper)
        return nullptr;

    int nx = targetWidth;
    int ny = targetHeight;

    auto xAxis = generateRange(xRange.lower, xRange.upper, nx, xScale);

    // Reuse cached Y axis when Y parameters haven't changed (avoids pow10 on X-only pans)
    std::vector<double> yAxis, yEdges;
    if (cache && cache->ny == ny && cache->yScale == yScale
        && cache->yLower == yRange.lower && cache->yUpper == yRange.upper)
    {
        yAxis = cache->yAxis;
        yEdges = cache->yEdges;
    }
    else
    {
        yAxis = generateRange(yRange.lower, yRange.upper, ny, yScale);
        yEdges = generateBinEdges(yAxis, yScale);
        if (cache)
        {
            cache->yAxis = yAxis;
            cache->yEdges = yEdges;
            cache->yLower = yRange.lower;
            cache->yUpper = yRange.upper;
            cache->ny = ny;
            cache->yScale = yScale;
        }
    }

    const qsizetype ys = src.ySize();
    bool variableY = src.yIs2D();

    QVector<double> cells(qsizetype{nx} * ny, Qt::Uninitialized);
    const unsigned char* alpha = src.rawAlphaRows();
    QVector<unsigned char> cellAlphas(alpha ? cells.size() : 0, Qt::Uninitialized);
    unsigned char* outAlpha = alpha ? cellAlphas.data() : nullptr;

    // Two columns on each side: the neighbour, and the step beyond it, which tells whether a gap
    // lies between.
    const qsizetype ctxBegin = std::max(qsizetype{0}, xBegin - 2);
    const qsizetype ctxEnd = std::min(src.xSize(), xEnd + 2);

    auto xEdges = generateBinEdges(xAxis, xScale);

    auto run = [&](const auto& acc) {
        resampleImpl(acc, xBegin, xEnd, ctxBegin, ctxEnd,
                     xAxis, yAxis, xEdges, yEdges, yRange, nx, ny, ys,
                     variableY, options, src, columnsAreGiven, rowsAreGiven, alpha, src.xSize(),
                     cells.data(), outAlpha, cache);
    };
    // Edges keep no centres: computed once here, they are read as fast as any other.
    std::vector<double> xCentres, yCentres;
    if (src.hasXEdges())
        for (qsizetype i = 0; i < src.xSize(); ++i)
            xCentres.push_back(src.xAt(i));
    if (src.hasYEdges() && !variableY)
        for (qsizetype j = 0; j < ys; ++j)
            yCentres.push_back(src.yAt(0, j));
    bool ranRaw = false;
    if (const double* rawX = xCentres.empty() ? src.rawX() : xCentres.data())
        ranRaw = visitRawColumn(yCentres.empty() ? src.rawY() : QCPRawColumn::of(yCentres.data()), [&](auto y) {
                     if (const double* rows = src.rawZRows(); rows && !variableY)
                     {
                         run(RowsAccessor<decltype(y)>{rawX, y, rows, src.xSize()});
                         ranRaw = true;
                         return;
                     }
                     ranRaw = visitRawColumn(src.rawZ(), [&](auto z) {
                         run(RawAccessor<decltype(y), decltype(z)>{rawX, y, z, ys, variableY});
                     });
                 }) && ranRaw;
    if (!ranRaw)
        run(VirtualAccessor{src, ys, variableY});
    if (options.interpolate)
        smoothCells(src, xBegin, xEnd, { xAxis, xEdges }, { yAxis, yEdges },
                    options, cells.data(), outAlpha);

    return new QCPColorMapData(QCP::GridSize { nx, ny },
                               QCP::Extent { QCPRange(xAxis.front(), xAxis.back()),
                                             QCPRange(yAxis.front(), yAxis.back()) },
                               std::move(cells), std::move(cellAlphas));
}

} // namespace qcp::algo2d
