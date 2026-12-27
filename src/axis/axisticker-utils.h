#pragma once

#include <QtGlobal>

namespace qcp {

/// Small epsilon added to mTickCount when computing tick steps, to prevent
/// jitter that would arise from exact integer rounding (e.g. a range exactly
/// divisible by the tick count).
inline constexpr double kTickCountEpsilon = 1e-10;

/// More ticks than any axis can show: a ticker that would make more makes none.
inline constexpr double kMaxTicks = 10'000;

/// Two grid lines closer than this many pixels are one line.
inline constexpr double kSamePixel = 0.01;

/// Returns the hand-chosen sub-tick count for minute/hour tick intervals
/// (5 min through 24 h). Returns -1 if tickStep doesn't match any known interval.
[[nodiscard]] inline int minuteHourSubTickCount(double tickStep)
{
    // Guard: tickStep must fit in int for qRound (Qt 6.10+ asserts this).
    // The largest case is 86400 (24h), so anything beyond that can't match.
    if (tickStep < 0 || tickStep > 100000)
        return -1;
    switch (qRound(tickStep))
    {
        case 5 * 60:    return 4;
        case 10 * 60:   return 1;
        case 15 * 60:   return 2;
        case 30 * 60:   return 1;
        case 60 * 60:   return 3;
        case 3600 * 2:  return 3;
        case 3600 * 3:  return 2;
        case 3600 * 6:  return 1;
        case 3600 * 12: return 3;
        case 3600 * 24: return 3;
        default:        return -1;
    }
}

} // namespace qcp
