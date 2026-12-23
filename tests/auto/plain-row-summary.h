#pragma once
#include "axis/scale.h"
#include "datasource/row-summary.h"
#include <QString>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

//! The summary of rows as a plain loop makes it, to compare the ones of the library with.
namespace plain_summary
{
inline constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
inline constexpr double kInf = std::numeric_limits<double>::infinity();
using qcp::algo::RowSummary;
using Doubles = std::vector<double>;

struct Rows
{
    Doubles keys;
    std::vector<Doubles> columns;

    [[nodiscard]] qsizetype size() const { return qsizetype(keys.size()); }
};

inline bool same(double a, double b)
{
    return a == b || (std::isnan(a) && std::isnan(b));
}

// How many times wider the step into row i is than the narrower of the steps beside it.
inline double plainRatioIn(const Doubles& keys, qsizetype i, const std::function<double(double)>& shown)
{
    const auto step = [&](qsizetype to)
    {
        return to < 1 || to >= qsizetype(keys.size())
            ? kNaN
            : shown(keys[std::size_t(to)]) - shown(keys[std::size_t(to - 1)]);
    };
    double narrowest = kInf;
    for (const double beside : { step(i - 1), step(i + 1) })
        if (beside > 0)
            narrowest = std::min(narrowest, beside);
    return step(i) > 0 && step(i) < kInf && narrowest < kInf ? step(i) / narrowest : 0.0;
}

inline double plainRatio(const Doubles& keys, qsizetype i, const QCPScale& scale)
{
    const double inKeys = plainRatioIn(keys, i, [](double key) { return key; });
    if (!scale.isSymlog())
        return inKeys;
    return std::min(inKeys, plainRatioIn(keys, i, [&](double key) { return scale.toScale(key); }));
}

struct PlainSlot
{
    double firstKey = kNaN, lastKey = kNaN;
    float ratio = 0.f;
    struct Column
    {
        double min = kNaN, max = kNaN;
        qsizetype minRow = -1, maxRow = -1;
    };
    std::vector<Column> columns;
};

inline std::vector<PlainSlot> plainSlots(const Rows& rows, qsizetype firstRowNumber, qsizetype slotSize,
                                         const QCPScale& scale)
{
    std::vector<PlainSlot> slotsOfRows;
    qsizetype slotNumber = -1;
    for (qsizetype i = 0; i < rows.size(); ++i)
    {
        const qsizetype number = firstRowNumber + i;
        if (number / slotSize != slotNumber)
        {
            slotNumber = number / slotSize;
            slotsOfRows.push_back({ .columns = std::vector<PlainSlot::Column>(rows.columns.size()) });
        }
        PlainSlot& slot = slotsOfRows.back();
        const double key = rows.keys[std::size_t(i)];
        if (!std::isfinite(key))
            continue;
        if (std::isnan(slot.firstKey))
            slot.firstKey = key;
        slot.lastKey = key;
        slot.ratio = std::max(slot.ratio, float(plainRatio(rows.keys, i, scale)));
        for (std::size_t c = 0; c < rows.columns.size(); ++c)
        {
            const double value = rows.columns[c][std::size_t(i)];
            PlainSlot::Column& column = slot.columns[c];
            if (std::isnan(value))
                continue;
            if (column.minRow < 0 || value < column.min)
                column.min = value, column.minRow = number;
            if (column.maxRow < 0 || value > column.max)
                column.max = value, column.maxRow = number;
        }
    }
    return slotsOfRows;
}

// The first field that differs, or an empty string.
inline QString difference(const RowSummary& got, const std::vector<PlainSlot>& want)
{
    if (got.slotCount() != qsizetype(want.size()))
        return QString("%1 slots, not %2").arg(got.slotCount()).arg(want.size());
    for (std::size_t s = 0; s < want.size(); ++s)
    {
        const auto differs = [&](const char* field, double is, double shouldBe)
        {
            return QString("slot %1, %2: %3, not %4").arg(s).arg(field).arg(is, 0, 'g', 17)
                .arg(shouldBe, 0, 'g', 17);
        };
        const PlainSlot& slot = want[s];
        if (!same(got.firstKeys[s], slot.firstKey))
            return differs("first key", got.firstKeys[s], slot.firstKey);
        if (!same(got.lastKeys[s], slot.lastKey))
            return differs("last key", got.lastKeys[s], slot.lastKey);
        if (got.gapRatios[s] != slot.ratio)
            return differs("gap ratio", got.gapRatios[s], slot.ratio);
        const bool hasValue = std::ranges::any_of(
            slot.columns, [](const PlainSlot::Column& column) { return column.minRow >= 0; });
        if (got.hasValue(qsizetype(s)) != hasValue)
            return differs("has a value", !hasValue, hasValue);
        for (std::size_t c = 0; c < slot.columns.size(); ++c)
        {
            const RowSummary::Column& column = got.columns[c];
            if (!same(column.minima[s], slot.columns[c].min))
                return differs("minimum", column.minima[s], slot.columns[c].min);
            if (!same(column.maxima[s], slot.columns[c].max))
                return differs("maximum", column.maxima[s], slot.columns[c].max);
            if (!got.hasRowNumbers)
                continue;
            if (column.minRows[s] != slot.columns[c].minRow)
                return differs("row of the minimum", double(column.minRows[s]),
                               double(slot.columns[c].minRow));
            if (column.maxRows[s] != slot.columns[c].maxRow)
                return differs("row of the maximum", double(column.maxRows[s]),
                               double(slot.columns[c].maxRow));
        }
    }
    return { };
}

// The first field in which an updated summary differs from a plain loop over the rows it now has,
// in slots of its own size; an empty string when there is none.
inline QString staleness(const RowSummary& got, const Rows& now, qsizetype firstRowNumber,
                         const QCPScale& scale = QCPScale())
{
    if (got.rowCount != now.size() || got.firstRow != firstRowNumber)
        return QString("%1 rows from number %2, not %3 from %4")
            .arg(got.rowCount).arg(got.firstRow).arg(now.size()).arg(firstRowNumber);
    if (got.slotCount() > qcp::algo::kMostSlots)
        return QString("%1 slots").arg(got.slotCount());
    return difference(got, plainSlots(now, firstRowNumber, got.slotSize, scale));
}
} // namespace plain_summary
