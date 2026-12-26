#pragma once
#include "inner-pool.h"
#include "row-summary.h"
#include "thread-naming.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

namespace qcp::algo {

//! The pixels a view of many rows has one marker each for. They are counted from the origin of the
//! scales, so a pan or new rows keep the marker of each.
struct MarkerCells
{
    QCPScale keyScale;
    double pixelsPerKey = 0.0; //!< per unit of the scale's space, as pixelsPerValue
    QCPRange keys;
    QCPScale valueScale;
    double pixelsPerValue = 0.0;
    QCPRange values; //!< the rows outside get no marker
};

//! Up to this many rows get a marker each, whatever pixel they share.
constexpr qsizetype kMostMarkersAsTheyAre = 50'000;

//! The first row from \a from on that has a marker when \a skip rows go without one after each. The
//! count goes on when rows leave the front of \a source.
inline qsizetype firstMarkedRow(const QCPDataSource& source, qsizetype from, int skip)
{
    const qint64 step = qint64(skip) + 1;
    const qint64 number = firstRowNumberOf(source) + from;
    return from + qsizetype((step - number % step) % step);
}

namespace detail {

class PixelOf
{
public:
    PixelOf(const QCPScale& scale, double pixelsPerUnit, bool negative = false)
        : mScale(scale)
        , mLinear(scale.isLinear())
        , mSign(!scale.isLog() ? 0.0 : negative ? -1.0 : 1.0)
        , mPixelsPerUnit(pixelsPerUnit)
    {}

    //! NaN for what a log axis cannot show.
    [[nodiscard]] double operator()(double coord) const
    {
        if (mLinear) // toScale() is a call, one too many per row
            return std::floor(coord * mPixelsPerUnit);
        if (mSign != 0.0 && !(mSign * coord > 0.0))
            return std::numeric_limits<double>::quiet_NaN();
        return std::floor(mScale.toScale(coord) * mPixelsPerUnit);
    }

private:
    QCPScale mScale;
    bool mLinear;
    double mSign;
    double mPixelsPerUnit;
};

//! The last row of each cell, which would be drawn over the others, in ascending order.
template <typename Keys, typename Values>
std::vector<qsizetype> lastRowOfEachCell(const Keys& keys, const Values& values,
                                         const std::vector<IndexRange>& ranges,
                                         const MarkerCells& cells, qsizetype step, qint64 firstNumber)
{
    const PixelOf keyPixel(cells.keyScale, cells.pixelsPerKey, cells.keys.upper < 0);
    const PixelOf valuePixel(cells.valueScale, cells.pixelsPerValue, cells.values.upper < 0);
    const auto [lowest, highest]
        = std::minmax({ valuePixel(cells.values.lower), valuePixel(cells.values.upper) });
    // The keys rise: a cell is taken when the last row that fell on its value pixel had its key pixel.
    std::vector<double> takenAt(static_cast<std::size_t>(highest - lowest) + 1,
                                std::numeric_limits<double>::quiet_NaN());
    std::vector<qsizetype> rows;
    for (auto range = ranges.rbegin(); range != ranges.rend(); ++range)
    {
        const qsizetype last = range->end - 1;
        for (qsizetype row = last - qsizetype((firstNumber + last) % step); row >= range->begin; row -= step)
        {
            const double at = valuePixel(static_cast<double>(values[row]));
            if (!(at >= lowest && at <= highest))
                continue;
            double& taken = takenAt[static_cast<std::size_t>(at - lowest)];
            const double key = keyPixel(static_cast<double>(keys[row]));
            if (key == taken || !std::isfinite(key))
                continue;
            taken = key;
            rows.push_back(row);
        }
    }
    std::ranges::reverse(rows);
    return rows;
}

//! The rows \a begin to \a end of all those of \a ranges, one after the other.
inline std::vector<IndexRange> partOf(const std::vector<IndexRange>& ranges, qsizetype begin, qsizetype end)
{
    std::vector<IndexRange> part;
    qsizetype before = 0;
    for (const IndexRange& range : ranges)
    {
        const IndexRange kept { range.begin + std::clamp<qsizetype>(begin - before, 0, range.end - range.begin),
                                range.begin + std::clamp<qsizetype>(end - before, 0, range.end - range.begin) };
        if (kept.begin < kept.end)
            part.push_back(kept);
        before += range.end - range.begin;
    }
    return part;
}

inline qsizetype rowsIn(const std::vector<IndexRange>& ranges)
{
    qsizetype rows = 0;
    for (const IndexRange& range : ranges)
        rows += range.end - range.begin;
    return rows;
}

} // namespace detail

//! The rows of \a ranges (ascending, disjoint) that get a marker, ascending: one per cell, or all of
//! them without \a cells, but for those \a skip leaves out. Many rows are shared out between threads;
//! two of them may both mark a cell where their shares meet.
inline std::vector<qsizetype> rowsToMark(const QCPDataSource& source, int column,
                                         const std::vector<IndexRange>& ranges, int skip,
                                         const std::optional<MarkerCells>& cells)
{
    const qsizetype step = qsizetype(skip) + 1;
    std::vector<qsizetype> marked;
    if (!cells)
    {
        for (const IndexRange& range : ranges)
            for (qsizetype row = firstMarkedRow(source, range.begin, skip); row < range.end; row += step)
                marked.push_back(row);
        return marked;
    }
    const qsizetype rows = detail::rowsIn(ranges);
    const qsizetype chunks = rows < 1'000'000 ? 1 : innerThreadCount();
    std::vector<std::vector<qsizetype>> markedBy(static_cast<std::size_t>(chunks));
    const auto markChunk = [&](qsizetype i) {
        const auto part = detail::partOf(ranges, rows * i / chunks, rows * (i + 1) / chunks);
        detail::visitRows(source, [&](const auto& keys, const auto& values) {
            markedBy[static_cast<std::size_t>(i)] = detail::lastRowOfEachCell(
                keys, values(column), part, *cells, step, firstRowNumberOf(source));
        });
    };
    QCPPoolJoin join;
    for (qsizetype i = 1; i < chunks; ++i)
        join.start([&markChunk, i] {
            nameThisPoolThreadOnce("binWorker");
            markChunk(i);
        });
    markChunk(0);
    join.wait();
    for (const std::vector<qsizetype>& part : markedBy)
        marked.insert(marked.end(), part.begin(), part.end());
    return marked;
}

} // namespace qcp::algo
