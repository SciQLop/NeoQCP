#include "cell-span.h"
#include "datasource-2d.h"

namespace qcp::algo2d {

namespace {

double columnAt(const QCPDataSource2D& source, qsizetype i)
{
    return i < 0 || i >= source.xSize() ? kNoNeighbour : source.xAt(i);
}

CellSpan between(double edge, double other)
{
    return { std::min(edge, other), std::max(edge, other) };
}

CellSpan columnSpan(const QCPDataSource2D& source, qsizetype i, const CellLayout& layout)
{
    if (const auto given = givenColumnSpan(source, i))
        return *given;
    const CellAxis& axis = layout.keys;
    return cellSpan(axisSpace(axis.scale, axis.visible), axis.scale,
                    joinsNext(source, i - 1, layout.keys, layout.gapThreshold) ? source.xAt(i - 1) : kNoNeighbour,
                    source.xAt(i),
                    joinsNext(source, i, layout.keys, layout.gapThreshold) ? source.xAt(i + 1) : kNoNeighbour);
}

CellSpan rowSpan(const QCPDataSource2D& source, qsizetype column, qsizetype row,
                 const CellLayout& layout)
{
    if (const auto given = givenRowSpan(source, column, row))
        return *given;
    const CellAxis& axis = layout.values;
    return cellSpan(axisSpace(axis.scale, axis.visible), axis.scale,
                    row > 0 ? source.yAt(column, row - 1) : kNoNeighbour, source.yAt(column, row),
                    row + 1 < source.ySize() ? source.yAt(column, row + 1) : kNoNeighbour);
}

bool isLogHere(const CellAxis& axis)
{
    return axisSpace(axis.scale, axis.visible) == AxisSpace::Log;
}

QCP::SignDomain drawnSigns(const CellAxis& axis)
{
    if (!isLogHere(axis))
        return QCP::sdBoth;
    return axis.visible.upper < 0 ? QCP::sdNegative : QCP::sdPositive;
}

qsizetype firstDrawnColumn(const QCPDataSource2D& source, const CellAxis& axis)
{
    if (!isLogHere(axis))
        return 0;
    const bool positive = drawnSigns(axis) == QCP::sdPositive;
    qsizetype first = positive ? std::max(qsizetype { 0 }, source.findXBegin(0)) : 0;
    while (first < source.xSize()
           && !(positive ? source.xAt(first) > 0 : source.xAt(first) < 0))
        ++first;
    return first;
}

//! The rows of one column with the lowest and the highest centre, or -1 for a column without any.
struct OuterRows
{
    qsizetype lowest = -1, highest = -1;
};

template <typename YAt>
OuterRows outerRows(const YAt& yAt, qsizetype rows, QCP::SignDomain domain)
{
    OuterRows outer;
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -std::numeric_limits<double>::infinity();
    for (qsizetype j = 0; j < rows; ++j)
    {
        const double y = yAt(j);
        const bool wrongSide = (domain == QCP::sdPositive && y <= 0)
            || (domain == QCP::sdNegative && y >= 0);
        if (!std::isfinite(y) || wrongSide)
            continue;
        if (y < lowest)
        {
            lowest = y;
            outer.lowest = j;
        }
        if (y > highest)
        {
            highest = y;
            outer.highest = j;
        }
    }
    return outer;
}

bool contains(const CellSpan& span, double position)
{
    return span.overlaps(position, position);
}

//! The first index in [begin, end) whose span holds the position, else one within reach of it.
template <typename SpanAt>
std::optional<qsizetype> spanAt(const SpanAt& spanOf, qsizetype begin, qsizetype end, double position,
                                const QCPRange& reach)
{
    std::optional<qsizetype> near;
    for (qsizetype i = begin; i < end; ++i)
    {
        const CellSpan span = spanOf(i);
        if (contains(span, position))
            return i;
        if (!near && span.overlaps(reach.lower, reach.upper))
            near = i;
    }
    return near;
}

} // namespace

std::optional<CellSpan> givenColumnSpan(const QCPDataSource2D& source, qsizetype i)
{
    if (source.hasXEdges())
        return between(source.xEdge(i), source.xEdge(i + 1));
    if (const QCPRange lone = source.loneColumn(); source.xSize() == 1 && lone.size() > 0)
        return CellSpan { lone.lower, lone.upper };
    return std::nullopt;
}

std::optional<CellSpan> givenRowSpan(const QCPDataSource2D& source, qsizetype column, qsizetype row)
{
    if (source.hasYEdges())
        return between(source.yEdge(column, row), source.yEdge(column, row + 1));
    if (const QCPRange lone = source.loneRow(); source.ySize() == 1 && lone.size() > 0)
        return CellSpan { lone.lower, lone.upper };
    return std::nullopt;
}

bool joinsNext(const QCPDataSource2D& source, qsizetype i, const CellAxis& keys, double gapThreshold)
{
    if (i < 0 || i + 1 >= source.xSize())
        return false;
    if (source.hasXEdges())
        return true; // cells that share an edge
    const ColumnStep step { columnAt(source, i - 1), source.xAt(i), source.xAt(i + 1),
                            columnAt(source, i + 2) };
    return !isGap(step, axisSpace(keys.scale, keys.visible), keys.scale, gapThreshold);
}

std::optional<QCPRange> columnsExtent(const QCPDataSource2D& source, const CellLayout& layout)
{
    const qsizetype columns = source.xSize();
    if (columns > 0 && source.hasXEdges())
        return QCPRange(source.xEdge(0), source.xEdge(columns));
    if (columns == 1)
        return source.loneColumn().size() > 0 ? std::optional(source.loneColumn()) : std::nullopt;
    if (layout.tightBoundary)
    {
        bool found = false;
        const QCPRange centres = source.xRange(found, drawnSigns(layout.keys));
        return found ? std::optional(centres) : std::nullopt;
    }
    const qsizetype first = firstDrawnColumn(source, layout.keys);
    if (first >= columns)
        return std::nullopt;
    return QCPRange(columnSpan(source, first, layout).lower,
                    columnSpan(source, columns - 1, layout).upper);
}

std::optional<QCPRange> rowsExtent(const QCPDataSource2D& source, const CellLayout& layout)
{
    if (source.ySize() > 0 && source.hasYEdges() && !source.yIs2D())
        return QCPRange(source.yEdge(0, 0), source.yEdge(0, source.ySize()));
    if (source.ySize() == 1 && source.loneRow().size() > 0)
        return source.loneRow();
    if (layout.tightBoundary)
    {
        bool found = false;
        const QCPRange centres = source.yRange(found, drawnSigns(layout.values));
        return found ? std::optional(centres) : std::nullopt;
    }
    const qsizetype rows = source.ySize();
    const QCP::SignDomain signs = drawnSigns(layout.values);
    const qsizetype distinctColumns = source.yIs2D() ? source.xSize() : std::min(source.xSize(), qsizetype { 1 });
    double lower = std::numeric_limits<double>::infinity();
    double upper = -std::numeric_limits<double>::infinity();
    const auto widenByEveryColumn = [&](const auto& yAt)
    {
        for (qsizetype i = 0; i < distinctColumns; ++i)
        {
            const OuterRows outer
                = outerRows([&](qsizetype j) { return yAt(i, j); }, rows, signs);
            if (outer.lowest < 0)
                continue;
            lower = std::min(lower, rowSpan(source, i, outer.lowest, layout).lower);
            upper = std::max(upper, rowSpan(source, i, outer.highest, layout).upper);
        }
    };
    if (!visitRawColumn(source.rawY(), [&](auto y)
                        { widenByEveryColumn([&](qsizetype i, qsizetype j) { return y[i * rows + j]; }); }))
        widenByEveryColumn([&](qsizetype i, qsizetype j) { return source.yAt(i, j); });
    return lower <= upper ? std::optional(QCPRange(lower, upper)) : std::nullopt;
}

std::optional<CellIndex> cellAt(const QCPDataSource2D& source, const CellLayout& layout, double key,
                                double value, const QCPRange& nearKeys, const QCPRange& nearValues)
{
    const auto columns = columnsExtent(source, layout);
    const auto rows = rowsExtent(source, layout);
    if (!columns || !rows || !columns->contains(key) || !rows->contains(value))
        return std::nullopt;
    // A cell reaches no further than the centre beside its own.
    const auto column = spanAt([&](qsizetype i) { return columnSpan(source, i, layout); },
                               std::max(qsizetype { 0 }, source.findXBegin(key) - 1),
                               std::min(source.xSize(), source.findXEnd(key) + 1), key, nearKeys);
    if (!column)
        return std::nullopt;
    const auto row = spanAt([&](qsizetype j) { return rowSpan(source, *column, j, layout); }, 0,
                            source.ySize(), value, nearValues);
    if (!row)
        return std::nullopt;
    return CellIndex { *column, *row };
}

} // namespace qcp::algo2d
