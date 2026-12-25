#pragma once
#include "algorithms.h" // for stepRatio()
#include "../axis/range.h"
#include "../axis/scale.h"
#include "../global.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

class QCPDataSource2D;

namespace qcp::algo2d {

//! The space in which a cell's borders lie halfway between two centres.
enum class AxisSpace { Linear, Log, Scale };

//! An axis with a log scale places cells linearly where it shows no positive coordinate.
[[nodiscard]] inline AxisSpace axisSpace(const QCPScale& scale, double lowestVisible)
{
    if (scale.isLog())
        return lowestVisible > 0 ? AxisSpace::Log : AxisSpace::Linear;
    return scale.isSymlog() ? AxisSpace::Scale : AxisSpace::Linear;
}

struct CellSpan
{
    double lower, upper;
    //! False for a cell that is not drawn, which has NaN for both ends.
    [[nodiscard]] bool overlaps(double from, double to) const { return upper >= from && lower <= to; }
};

constexpr double kNoNeighbour = std::numeric_limits<double>::quiet_NaN();

//! What the cell centred on \a value covers between its neighbours, of which one may be missing: the
//! known half is then mirrored. Without any neighbour it covers its centre alone. The neighbours may
//! come in descending order. On a log axis a centre at or below zero is not drawn.
[[nodiscard]] inline CellSpan cellSpan(AxisSpace space, const QCPScale& scale, double previous,
                                       double value, double next)
{
    if (space == AxisSpace::Log)
    {
        if (!(value > 0.0))
            return { kNoNeighbour, kNoNeighbour };
        const bool hasBelow = previous > 0.0;
        const bool hasAbove = next > 0.0;
        double below = hasBelow ? std::sqrt(previous * value) : 0.0;
        double above = hasAbove ? std::sqrt(value * next) : 0.0;
        if (!hasBelow) below = hasAbove ? value * value / above : value;
        if (!hasAbove) above = hasBelow ? value * value / below : value;
        return { std::min(below, above), std::max(below, above) };
    }
    const bool hasBelow = std::isfinite(previous);
    const bool hasAbove = std::isfinite(next);
    if (!hasBelow && !hasAbove)
        return { value, value };
    if (space == AxisSpace::Scale)
    {
        const double at = scale.toScale(value);
        double below = hasBelow ? (scale.toScale(previous) + at) * 0.5 : 0.0;
        double above = hasAbove ? (at + scale.toScale(next)) * 0.5 : 0.0;
        if (!hasBelow) below = 2.0 * at - above;
        if (!hasAbove) above = 2.0 * at - below;
        return { scale.fromScale(std::min(below, above)), scale.fromScale(std::max(below, above)) };
    }
    const double below = hasBelow ? std::abs(value - previous) : std::numeric_limits<double>::infinity();
    const double above = hasAbove ? std::abs(next - value) : std::numeric_limits<double>::infinity();
    const double half = std::min(below, above) * 0.5;
    return { value - half, value + half };
}

//! Two neighbouring columns, with those before and after them where there are any.
struct ColumnStep
{
    double before, from, to, after;
};

//! Whether nothing was recorded between two columns. As for a graph, the step between them is much
//! longer than the shorter of the steps beside it, both in the data and on the axis.
[[nodiscard]] inline bool isGap(const ColumnStep& step, AxisSpace space, const QCPScale& scale,
                                double threshold)
{
    const auto isLongIn = [&](const auto& position)
    {
        const double from = position(step.from), to = position(step.to);
        return qcp::algo::stepRatio(from - position(step.before), to - from,
                                    position(step.after) - to) > threshold;
    };
    const auto shown = [&](double key) { return qcp::algo::shownPosition(scale, key); };
    return threshold > 0 && isLongIn([](double key) { return key; })
        && (space == AxisSpace::Linear || isLongIn(shown));
}

//! How the cells of a source are laid on one of the two axes.
struct CellAxis
{
    QCPScale scale;
    QCPRange visible;
};

struct CellLayout
{
    CellAxis keys, values;
    double gapThreshold = 0;
    bool tightBoundary = false; //!< The outer cells end at their centres.
};

//! Whether column \a i and the next one exist with no gap between them.
[[nodiscard]] bool joinsNext(const QCPDataSource2D& source, qsizetype i, const CellAxis& keys,
                             double gapThreshold);

//! What the columns cover together, or nothing when none is drawn.
[[nodiscard]] std::optional<QCPRange> columnsExtent(const QCPDataSource2D& source, const CellLayout& layout);
//! What the rows cover together, in all columns.
[[nodiscard]] std::optional<QCPRange> rowsExtent(const QCPDataSource2D& source, const CellLayout& layout);

struct CellIndex
{
    qsizetype column, row;
};
//! The cell drawn at a position, or else one drawn within \a nearKeys and \a nearValues: a column
//! between two gaps has no width of its own.
[[nodiscard]] std::optional<CellIndex> cellAt(const QCPDataSource2D& source, const CellLayout& layout,
                                              double key, double value, const QCPRange& nearKeys,
                                              const QCPRange& nearValues);

} // namespace qcp::algo2d
