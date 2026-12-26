#pragma once
#include "algorithms.h"
#include "growable-datasource.h"
#include "datasource.h"
#include "slot-array.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace qcp::algo {

//! The lowest and the highest of the values added, and the rows they came from: the first of equal
//! ones. NaN values are left out.
struct Extremes
{
    double min = std::numeric_limits<double>::quiet_NaN();
    double max = std::numeric_limits<double>::quiet_NaN();
    qint64 minRow = -1;
    qint64 maxRow = -1;

    void add(double value, qint64 row)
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

//! What a big graph is drawn from: slots of slotSize consecutive rows, each with its edges, its
//! extremes and its widest gap. A slot knows nothing of the axis, so one summary serves a linear and
//! a log one, whatever the spacing of the rows.
//!
//! Rows are numbered from the first one the source ever had, and slot k holds the numbers from
//! k * slotSize on. So a slot, and the row numbers in it, stay the same when rows leave the front.
//! A row number is a qint64: a stream outgrows the qsizetype of a 32-bit target.
struct RowSummary
{
    //! One entry per slot; NaN and -1 where the slot has no value.
    struct Column
    {
        SlotArray<double> minima, maxima;
        SlotArray<qint64> minRows, maxRows; //!< row numbers; empty unless hasRowNumbers

        [[nodiscard]] Extremes at(std::size_t slot) const
        {
            const bool numbered = !minRows.empty();
            return { minima[slot], maxima[slot], numbered ? minRows[slot] : -1,
                     numbered ? maxRows[slot] : -1 };
        }

        void set(std::size_t slot, const Extremes& extremes)
        {
            minima[slot] = extremes.min;
            maxima[slot] = extremes.max;
            if (minRows.empty())
                return;
            minRows[slot] = extremes.minRow;
            maxRows[slot] = extremes.maxRow;
        }
    };

    qsizetype slotSize = 0;
    qint64 firstRow = 0; //!< the number of the first row
    qsizetype rowCount = 0;
    QCPScale gapSpace; //!< see gapSpaceOf()
    bool hasRowNumbers = false;

    //! The first and the last finite key of each slot, NaN when it has none. Rows without a finite
    //! key count for nothing else either.
    SlotArray<double> firstKeys, lastKeys;
    SlotArray<float> gapRatios; //!< the largest stepRatio of the rows of each slot
    std::vector<Column> columns;

    [[nodiscard]] qsizetype slotCount() const { return static_cast<qsizetype>(firstKeys.size()); }

    //! The rows of a slot, as indices into the source.
    [[nodiscard]] IndexRange rowsOf(qsizetype slot) const
    {
        const auto begin
            = static_cast<qsizetype>((firstRow / slotSize + slot) * slotSize - firstRow);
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

    //! Room for \a count slots in every array: adding slots within it moves none of them.
    void reserveSlots(qsizetype count)
    {
        forEachSlotArray([count](auto& entries)
                         { entries.reserve(static_cast<std::size_t>(count)); });
    }

    void eraseFrontSlots(qsizetype count)
    {
        forEachSlotArray([count](auto& entries)
                         { entries.eraseFront(static_cast<std::size_t>(count)); });
    }

    void moveSlot(std::size_t from, std::size_t to)
    {
        firstKeys[to] = firstKeys[from];
        lastKeys[to] = lastKeys[from];
        gapRatios[to] = gapRatios[from];
        for (Column& column : columns)
            column.set(to, column.at(from));
    }

    //! Adds the rows of the slot \a from, which follow those of the slot \a to.
    void addSlot(std::size_t from, std::size_t to)
    {
        if (std::isnan(firstKeys[to]))
            firstKeys[to] = firstKeys[from];
        if (!std::isnan(lastKeys[from]))
            lastKeys[to] = lastKeys[from];
        gapRatios[to] = std::max(gapRatios[to], gapRatios[from]);
        for (Column& column : columns)
        {
            Extremes extremes = column.at(to);
            extremes.add(column.at(from));
            column.set(to, extremes);
        }
    }

private:
    //! Every array with one entry per slot.
    template <typename F>
    void forEachSlotArray(const F& f)
    {
        f(firstKeys);
        f(lastKeys);
        f(gapRatios);
        for (Column& column : columns)
        {
            f(column.minima);
            f(column.maxima);
            if (!hasRowNumbers)
                continue;
            f(column.minRows);
            f(column.maxRows);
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

//! The space the gaps of a summary are measured in: key units, and on a symlog axis the shown space
//! too (see detectKeyGaps). A log axis does without the second one. Keys whose steps grow by the
//! threshold from one to the next run out of doubles long before a graph is large enough for a summary.
inline QCPScale gapSpaceOf(const QCPScale& keyScale)
{
    return keyScale.isSymlog() ? keyScale : QCPScale::linear();
}

inline qsizetype slotCountFor(qint64 firstRow, qsizetype rows, qsizetype slotSize)
{
    return rows > 0 ? static_cast<qsizetype>((firstRow + rows - 1) / slotSize
                                             - firstRow / slotSize + 1)
                    : 0;
}

//! The most slots a summary has. More of them would make the bins of a view slower to fill.
constexpr qsizetype kMostSlots = 200'000;

//! The size of the slots of a summary: the smallest power of two that gives few enough of them,
//! and that is not below \a atLeast, the size they have.
inline qsizetype slotSizeFor(qint64 firstRow, qsizetype rows, qsizetype atLeast = 0)
{
    constexpr qsizetype smallestSlot = 8;
    qsizetype size = std::max(atLeast, smallestSlot);
    while (slotCountFor(firstRow, rows, size) > kMostSlots)
        size *= 2;
    return size;
}

//! The number of the first row of \a source. Only a source that is edited in place has lost rows.
inline qint64 firstRowNumberOf(const QCPDataSource& source)
{
    const auto* growable = dynamic_cast<const QCPGrowableDataSource*>(&source);
    return growable ? growable->firstRowNumber() : qint64 { 0 };
}

namespace detail {

struct VirtualKeys
{
    const QCPDataSource& source;
    [[nodiscard]] double operator[](qsizetype row) const { return source.keyAt(row); }
};

struct VirtualValues
{
    const QCPDataSource& source;
    int column;
    [[nodiscard]] double operator[](qsizetype row) const { return source.valueAt(column, row); }
};

//! Calls f(values), where values(c)[row] is a value of column c. The arrays behind the columns are
//! read directly when the source offers them, all of one type.
template <typename F>
void visitValues(const QCPDataSource& source, F&& f)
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
void visitRows(const QCPDataSource& source, F&& f)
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
    column.set(static_cast<std::size_t>(slot), extremes);
}

} // namespace detail

//! Computes the slots in \a span from their rows. The arrays of \a summary must hold them already.
//! Other slots are neither read nor written: several threads can share the work.
inline void summarizeSlots(RowSummary& summary, const QCPDataSource& source, IndexRange span)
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
inline RowSummary unfilledSummary(const QCPDataSource& source, const QCPScale& keyScale,
                                  bool withRowNumbers)
{
    RowSummary summary;
    summary.firstRow = firstRowNumberOf(source);
    summary.rowCount = source.size();
    summary.slotSize = slotSizeFor(summary.firstRow, summary.rowCount);
    summary.gapSpace = gapSpaceOf(keyScale);
    summary.hasRowNumbers = withRowNumbers;
    summary.columns.resize(static_cast<std::size_t>(source.columnCount()));
    const qsizetype slotCount
        = slotCountFor(summary.firstRow, summary.rowCount, summary.slotSize);
    // Appends add slots on the GUI thread. The room for them is allocated here, where a job builds
    // the summary, and costs next to nothing until it is written. With the most slots, there is
    // room for a quarter as many again: a window then moves its slots to the front instead of
    // allocating.
    summary.reserveSlots(std::min(2 * slotCount, kMostSlots + kMostSlots / 4));
    summary.resizeSlots(slotCount);
    return summary;
}

namespace detail {

//! What bringing a summary up to date takes.
struct SummaryUpdate
{
    RowSummary shape; //!< the rows and the slot size afterwards; holds no slot
    IndexRange head, tail; //!< the slots to compute from their rows
    bool rowsStay = false; //!< whether any row the summary has is still there
};

inline SummaryUpdate planUpdate(const RowSummary& summary, const QCPDataSource& edited,
                                qsizetype removedFront, qsizetype added)
{
    const qsizetype rows = std::max<qsizetype>(summary.rowCount + added - removedFront, 0);
    const qsizetype kept = std::max<qsizetype>(rows - added, 0); // of the rows the summary has
    SummaryUpdate update;
    RowSummary& shape = update.shape;
    // A summary that was never filled has slots of no size, and no row to count from.
    shape.firstRow = summary.slotSize > 0 ? summary.firstRow + removedFront
                                          : firstRowNumberOf(edited);
    shape.rowCount = rows;
    shape.slotSize = slotSizeFor(shape.firstRow, rows, summary.slotSize);
    update.rowsStay = kept > 0;
    const auto slotOf = [&shape](qsizetype row)
    { return slotCountFor(shape.firstRow, row + 1, shape.slotSize) - 1; };
    // The first two rows left have lost rows their gap ratios looked at.
    if (removedFront > 0 && update.rowsStay)
        update.head = { 0, slotOf(std::min<qsizetype>(rows, 2) - 1) + 1 };
    // The ratio of the old last row looks at the first new one.
    if (added > 0 && rows > 0)
        update.tail = { std::max(slotOf(std::max<qsizetype>(kept - 1, 0)), update.head.end),
                        slotCountFor(shape.firstRow, rows, shape.slotSize) };
    return update;
}

//! Merges the slots into those of \a shape, a power of two times as long. They start at multiples
//! of their size in row numbers, so the first one may take fewer slots than the others.
inline void mergeSlots(RowSummary& summary, const RowSummary& shape)
{
    const qsizetype factor = shape.slotSize / summary.slotSize;
    if (factor == 1)
        return;
    const qint64 first = shape.firstRow / summary.slotSize;
    qsizetype last = -1;
    for (qsizetype slot = 0; slot < summary.slotCount(); ++slot)
    {
        const auto into = static_cast<qsizetype>((first + slot) / factor - first / factor);
        const auto from = static_cast<std::size_t>(slot);
        const auto to = static_cast<std::size_t>(into);
        if (into != last)
            summary.moveSlot(from, to);
        else
            summary.addSlot(from, to);
        last = into;
    }
}

//! Gives \a summary its slots after the update, with what they keep of the rows that stay.
inline void reshape(RowSummary& summary, const SummaryUpdate& update)
{
    const RowSummary& shape = update.shape;
    if (!update.rowsStay)
        summary.resizeSlots(0);
    else
    {
        summary.eraseFrontSlots(static_cast<qsizetype>(shape.firstRow / summary.slotSize
                                                       - summary.firstRow / summary.slotSize));
        mergeSlots(summary, shape);
    }
    summary.slotSize = shape.slotSize;
    summary.firstRow = shape.firstRow;
    summary.rowCount = shape.rowCount;
    summary.resizeSlots(slotCountFor(shape.firstRow, shape.rowCount, shape.slotSize));
}

inline qsizetype rowsIn(const RowSummary& shape, IndexRange span)
{
    return span.begin < span.end
        ? shape.rowsOf(span.end - 1).end - shape.rowsOf(span.begin).begin
        : 0;
}

} // namespace detail

//! Brings \a summary up to date with \a edited, the source as it is now. Since the summary was made,
//! \a added rows came at the end and then \a removedFront rows left the front, which may include
//! rows the summary never saw. The slots never get smaller. A summary that was never filled is built
//! in full: all the rows are then \a added, and none is removed. A summary that has rows keeps its
//! columns: \a edited must have as many. It may have more rows at the end than \a added says: the
//! summary is then the one of the rows before them.
inline void updateSummary(RowSummary& summary, const QCPDataSource& edited,
                          qsizetype removedFront, qsizetype added)
{
    Q_ASSERT(edited.size() >= summary.rowCount + added - removedFront);
    Q_ASSERT(summary.rowCount == 0
             || static_cast<int>(summary.columns.size()) == edited.columnCount());
    const detail::SummaryUpdate update
        = detail::planUpdate(summary, edited, removedFront, added);
    summary.columns.resize(static_cast<std::size_t>(edited.columnCount()));
    detail::reshape(summary, update);
    summarizeSlots(summary, edited, update.head);
    summarizeSlots(summary, edited, update.tail);
}

//! How many values updateSummary() would read: rows times columns. It leaves out the keys, and
//! counts the values of rows without a finite key, which are not read.
[[nodiscard]] inline qsizetype valuesToRead(const RowSummary& summary,
                                            const QCPDataSource& edited,
                                            qsizetype removedFront, qsizetype added)
{
    const detail::SummaryUpdate update
        = detail::planUpdate(summary, edited, removedFront, added);
    return (detail::rowsIn(update.shape, update.head) + detail::rowsIn(update.shape, update.tail))
        * edited.columnCount();
}

//! The range of a column, as valueRange() of \a source gives it. The rows of a slot are read only when its
//! extremes do not tell: it has values of both signs, or infinite ones.
[[nodiscard]] inline QCPRange valueRangeOf(const RowSummary& summary, const QCPDataSource& source, int column,
                                           bool& found, QCP::SignDomain domain = QCP::sdBoth)
{
    double lower = std::numeric_limits<double>::max(), upper = std::numeric_limits<double>::lowest();
    const auto counts = [domain](double value)
    {
        return std::isfinite(value) && !(domain == QCP::sdPositive && value <= 0)
            && !(domain == QCP::sdNegative && value >= 0);
    };
    const auto add = [&](double value)
    {
        lower = std::min(lower, value);
        upper = std::max(upper, value);
    };
    const RowSummary::Column& extremes = summary.columns[static_cast<std::size_t>(column)];
    detail::visitValues(source, [&](const auto& values)
    {
        const auto& rowsOfColumn = values(column);
        for (qsizetype slot = 0; slot < summary.slotCount(); ++slot)
        {
            const auto [least, most, leastRow, mostRow] = extremes.at(static_cast<std::size_t>(slot));
            const bool isInside = least >= lower && most <= upper;
            const bool isOutOfTheDomain = (domain == QCP::sdPositive && most <= 0)
                || (domain == QCP::sdNegative && least >= 0);
            if (std::isnan(least) || isInside || isOutOfTheDomain)
                continue;
            if (counts(least) && counts(most))
            {
                add(least);
                add(most);
                continue;
            }
            const IndexRange rows = summary.rowsOf(slot);
            for (qsizetype row = rows.begin; row < rows.end; ++row)
                if (const auto value = static_cast<double>(rowsOfColumn[row]); counts(value))
                    add(value);
        }
    });
    found = lower <= upper;
    return found ? QCPRange(lower, upper) : QCPRange();
}

} // namespace qcp::algo
