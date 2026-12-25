#pragma once
#include "datasource.h" // for IndexableNumericRange concept
#include "algorithms.h"          // for qcp::algo::findBegin/findEnd, keyRange
#include <cmath>
#include <limits>

namespace qcp::algo2d {

template <IndexableNumericRange XC>
qsizetype findXBegin(const XC& x, double sortKey)
{
    return qcp::algo::findBegin(x, sortKey, true);
}

template <IndexableNumericRange XC>
qsizetype findXEnd(const XC& x, double sortKey)
{
    return qcp::algo::findEnd(x, sortKey, true);
}

template <IndexableNumericRange XC>
QCPRange xRange(const XC& x, bool& found, QCP::SignDomain sd = QCP::sdBoth)
{
    // x columns are sorted (2D source contract) — O(1)/O(log n) range
    return qcp::algo::keyRangeSorted(x, found, sd);
}

template <IndexableNumericRange YC>
QCPRange yRange(const YC& y, bool& found, QCP::SignDomain sd = QCP::sdBoth)
{
    return qcp::algo::keyRange(y, found, sd);
}

template <IndexableNumericRange ZC>
QCPRange zRange(const ZC& z, qsizetype ySize, bool& found, qsizetype xBegin = 0, qsizetype xEnd = -1)
{
    found = false;
    if (std::ranges::empty(z) || ySize <= 0)
        return {};

    qsizetype totalRows = std::ranges::size(z) / ySize;
    if (xEnd < 0)
        xEnd = totalRows;
    xBegin = std::max(qsizetype{0}, xBegin);
    xEnd = std::min(xEnd, totalRows);

    double minVal = std::numeric_limits<double>::max();
    double maxVal = std::numeric_limits<double>::lowest();

    for (qsizetype i = xBegin; i < xEnd; ++i)
    {
        for (qsizetype j = 0; j < ySize; ++j)
        {
            double v = static_cast<double>(z[i * ySize + j]);
            if (!std::isfinite(v))
                continue;
            if (v < minVal) minVal = v;
            if (v > maxVal) maxVal = v;
            found = true;
        }
    }

    return found ? QCPRange(minVal, maxVal) : QCPRange();
}

//! zRange() for values kept row by row: column i of row j is at j * columns + i.
inline QCPRange zRangeOfRows(const double* z, qsizetype columns, qsizetype rows, bool& found,
                             qsizetype xBegin = 0, qsizetype xEnd = -1)
{
    xBegin = std::max(qsizetype{0}, xBegin);
    xEnd = xEnd < 0 ? columns : std::min(xEnd, columns);
    double lowest = std::numeric_limits<double>::max();
    double highest = std::numeric_limits<double>::lowest();
    for (qsizetype j = 0; j < rows; ++j)
        for (qsizetype i = xBegin; i < xEnd; ++i)
        {
            const double value = z[j * columns + i];
            if (!std::isfinite(value))
                continue;
            lowest = std::min(lowest, value);
            highest = std::max(highest, value);
        }
    found = lowest <= highest;
    return found ? QCPRange(lowest, highest) : QCPRange();
}

} // namespace qcp::algo2d
