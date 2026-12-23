#pragma once
#include "algorithms.h"
#include "growable-multi-datasource.h"
#include "multi-datasource.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace qcp::algo {

struct IndexRange
{
    qsizetype begin = 0;
    qsizetype end = 0;
};

//! What a big graph is drawn from: slots of slotSize consecutive rows, each with its edges, its
//! extremes and its widest gap. A slot knows nothing of the axis, so one summary serves a linear and
//! a log one, whatever the spacing of the rows.
//!
//! Rows are numbered from the first one the source ever had, and slot k holds the numbers from
//! k * slotSize on. So a slot, and the row numbers in it, stay the same when rows leave the front.
struct RowSummary
{
    //! One entry per slot; NaN and -1 where the slot has no value.
    struct Column
    {
        std::vector<double> minima, maxima;
        std::vector<qsizetype> minRows, maxRows; //!< row numbers; empty unless hasRowNumbers
    };

    qsizetype slotSize = 0;
    qsizetype firstRow = 0; //!< the number of the first row
    qsizetype rowCount = 0;
    QCPScale gapSpace; //!< see gapSpaceOf()
    bool hasRowNumbers = false;

    //! The first and the last finite key of each slot, NaN when it has none. Rows without a finite
    //! key count for nothing else either.
    std::vector<double> firstKeys, lastKeys;
    std::vector<float> gapRatios; //!< the largest stepRatio of the rows of each slot
    std::vector<Column> columns;

    [[nodiscard]] qsizetype slotCount() const { return static_cast<qsizetype>(firstKeys.size()); }

    //! The rows of a slot, as indices into the source.
    [[nodiscard]] IndexRange rowsOf(qsizetype slot) const
    {
        const qsizetype begin = (firstRow / slotSize + slot) * slotSize - firstRow;
        return { std::max<qsizetype>(begin, 0), std::min(begin + slotSize, rowCount) };
    }

    [[nodiscard]] bool hasKeys(qsizetype slot) const
    {
        return !std::isnan(firstKeys[static_cast<std::size_t>(slot)]);
    }

    //! Whether a row of the slot has a value in any column.
    [[nodiscard]] bool hasValue(qsizetype slot) const
    {
        return std::ranges::any_of(columns, [slot](const Column& column)
                                   { return !std::isnan(column.minima[static_cast<std::size_t>(slot)]); });
    }

    void resizeSlots(qsizetype count)
    {
        const auto size = static_cast<std::size_t>(count);
        firstKeys.resize(size);
        lastKeys.resize(size);
        gapRatios.resize(size);
        for (Column& column : columns)
        {
            column.minima.resize(size);
            column.maxima.resize(size);
            column.minRows.resize(hasRowNumbers ? size : 0);
            column.maxRows.resize(hasRowNumbers ? size : 0);
        }
    }
};

//! The lowest and the highest of the values added, and the rows they came from: the first of equal
//! ones. NaN values are left out.
struct Extremes
{
    double min = std::numeric_limits<double>::quiet_NaN();
    double max = std::numeric_limits<double>::quiet_NaN();
    qsizetype minRow = -1;
    qsizetype maxRow = -1;

    void add(double value, qsizetype row)
    {
        if (std::isnan(value))
            return;
        if (!(min <= value)) // the first value too: nothing compares to NaN
        {
            min = value;
            minRow = row;
        }
        if (!(max >= value))
        {
            max = value;
            maxRow = row;
        }
    }

    //! Adds the extremes of other rows; NaN when these have no value.
    void add(const Extremes& others)
    {
        if (others.min < min || std::isnan(min))
        {
            min = others.min;
            minRow = others.minRow;
        }
        if (others.max > max || std::isnan(max))
        {
            max = others.max;
            maxRow = others.maxRow;
        }
    }
};

//! A ratio as a slot or a bin keeps it. One too large for a float is still a gap, and a finite one:
//! infinity stands for a hole of NaN values (see gapsFromStepRatios).
inline float storedRatio(double ratio)
{
    return static_cast<float>(
        std::min(ratio, static_cast<double>(std::numeric_limits<float>::max())));
}

//! The space the gaps of a summary are measured in. A step is a gap in key units on a linear and on
//! a log axis; on a symlog one it must be a gap in the shown space too (see detectKeyGaps).
inline QCPScale gapSpaceOf(const QCPScale& keyScale)
{
    return keyScale.isSymlog() ? keyScale : QCPScale::linear();
}

inline qsizetype slotCountFor(qsizetype firstRow, qsizetype rows, qsizetype slotSize)
{
    return rows > 0 ? (firstRow + rows - 1) / slotSize - firstRow / slotSize + 1 : 0;
}

//! The most slots a summary has. More of them would make the bins of a view slower to fill.
constexpr qsizetype kMostSlots = 200'000;

//! The size of the slots of a new summary: the smallest power of two that gives few enough of them.
inline qsizetype slotSizeFor(qsizetype firstRow, qsizetype rows)
{
    constexpr qsizetype smallestSlot = 8;
    qsizetype size = smallestSlot;
    while (slotCountFor(firstRow, rows, size) > kMostSlots)
        size *= 2;
    return size;
}

//! The number of the first row of \a source. Only a source that is edited in place has lost rows.
inline qsizetype firstRowNumberOf(const QCPMultiDataSource& source)
{
    const auto* growable = dynamic_cast<const QCPGrowableMultiDataSource*>(&source);
    return growable ? growable->firstRowNumber() : 0;
}

namespace detail {

struct VirtualKeys
{
    const QCPMultiDataSource& source;
    [[nodiscard]] double operator[](qsizetype row) const { return source.keyAt(row); }
};

struct VirtualValues
{
    const QCPMultiDataSource& source;
    int column;
    [[nodiscard]] double operator[](qsizetype row) const { return source.valueAt(column, row); }
};

//! Calls f(values), where values(c)[row] is a value of column c. The arrays behind the columns are
//! read directly when the source offers them, all of one type.
template <typename F>
void visitValues(const QCPMultiDataSource& source, F&& f)
{
    std::vector<QCPRawColumn> columns;
    for (int c = 0; c < source.columnCount(); ++c)
        columns.push_back(source.rawColumn(c));
    const bool oneRawType = std::ranges::all_of(
        columns, [&](const QCPRawColumn& column) { return column && column.type == columns[0].type; });
    const bool ranRaw = oneRawType && !columns.empty() && visitRawColumn(columns[0], [&](auto first) {
        std::vector<decltype(first)> raw;
        for (const QCPRawColumn& column : columns)
            raw.push_back({ static_cast<decltype(first.data)>(column.data), column.stride });
        f([&raw](int c) { return raw[static_cast<std::size_t>(c)]; });
    });
    if (!ranRaw)
        f([&source](int c) { return VirtualValues { source, c }; });
}

//! Calls f(keys, values): keys[row] is a key, and values as in visitValues().
template <typename F>
void visitRows(const QCPMultiDataSource& source, F&& f)
{
    visitValues(source, [&](const auto& values) {
        if (const double* keys = source.rawKeyData())
            f(keys, values);
        else
            f(VirtualKeys { source }, values);
    });
}

//! Sets the edges and the gap ratio of \a slot from the rows \a walk goes through. Whether every
//! one of them has a finite key.
template <typename Walk>
bool summarizeKeys(RowSummary& summary, qsizetype slot, Walk& walk)
{
    const auto rows = summary.rowsOf(slot);
    double firstKey = std::numeric_limits<double>::quiet_NaN();
    double lastKey = firstKey;
    double ratio = 0.0;
    qsizetype finite = 0;
    for (qsizetype row = rows.begin; row < rows.end; ++row, walk.next())
    {
        const double key = walk.key();
        if (!std::isfinite(key))
            continue;
        if (finite++ == 0)
            firstKey = key;
        lastKey = key;
        ratio = std::max(ratio, walk.ratio());
    }
    const auto at = static_cast<std::size_t>(slot);
    summary.firstKeys[at] = firstKey;
    summary.lastKeys[at] = lastKey;
    summary.gapRatios[at] = storedRatio(ratio);
    return finite == rows.end - rows.begin;
}

template <typename Values, typename Counts>
void summarizeValues(RowSummary& summary, RowSummary::Column& column, qsizetype slot,
                     const Values& values, const Counts& counts)
{
    const auto rows = summary.rowsOf(slot);
    Extremes extremes;
    for (qsizetype row = rows.begin; row < rows.end; ++row)
        if (counts(row))
            extremes.add(values[row], summary.firstRow + row);
    const auto at = static_cast<std::size_t>(slot);
    column.minima[at] = extremes.min;
    column.maxima[at] = extremes.max;
    if (summary.hasRowNumbers)
    {
        column.minRows[at] = extremes.minRow;
        column.maxRows[at] = extremes.maxRow;
    }
}

} // namespace detail

//! Computes the slots in \a span from their rows. The arrays of \a summary must hold them already.
//! Other slots are neither read nor written: several threads can share the work.
inline void summarizeSlots(RowSummary& summary, const QCPMultiDataSource& source, IndexRange span)
{
    if (span.begin >= span.end)
        return;
    detail::visitRows(source, [&](const auto& keys, const auto& values) {
        StepRatioWalk walk(keys, summary.rowCount, summary.rowsOf(span.begin).begin,
                           summary.gapSpace);
        for (qsizetype slot = span.begin; slot < span.end; ++slot)
        {
            const bool everyRowCounts = detail::summarizeKeys(summary, slot, walk);
            for (int c = 0; c < static_cast<int>(summary.columns.size()); ++c)
            {
                RowSummary::Column& column = summary.columns[static_cast<std::size_t>(c)];
                if (everyRowCounts)
                    detail::summarizeValues(summary, column, slot, values(c),
                                            [](qsizetype) { return true; });
                else
                    detail::summarizeValues(summary, column, slot, values(c), [&](qsizetype row) {
                        return std::isfinite(static_cast<double>(keys[row]));
                    });
            }
        }
    });
}

//! A summary of \a source with its slots made but not computed: see summarizeSlots().
inline RowSummary unfilledSummary(const QCPMultiDataSource& source, const QCPScale& keyScale,
                                  bool withRowNumbers)
{
    RowSummary summary;
    summary.firstRow = firstRowNumberOf(source);
    summary.rowCount = source.size();
    summary.slotSize = slotSizeFor(summary.firstRow, summary.rowCount);
    summary.gapSpace = gapSpaceOf(keyScale);
    summary.hasRowNumbers = withRowNumbers;
    summary.columns.resize(static_cast<std::size_t>(source.columnCount()));
    summary.resizeSlots(slotCountFor(summary.firstRow, summary.rowCount, summary.slotSize));
    return summary;
}

} // namespace qcp::algo
