#pragma once
#include <algorithm>
#include <cmath>
#include <limits>

namespace qcp::algo2d {

//! Whether nothing was recorded between \a from and \a to: they are more than \a threshold times
//! further apart than the closer of the columns beside them. Places are in the space of the axis, and
//! a missing neighbour is NaN.
inline bool isGap(double before, double from, double to, double after, double threshold, bool isLog)
{
    constexpr double none = std::numeric_limits<double>::max();
    const auto isApart = [threshold](double a, double b, double c, double d)
    {
        const auto spacing = [](double lower, double upper)
        { return upper - lower == upper - lower ? upper - lower : none; };
        const double reference = std::min(spacing(a, b), spacing(c, d));
        return reference < none && c - b > threshold * reference;
    };
    if (threshold <= 0 || !isApart(before, from, to, after))
        return false;
    // Evenly spaced columns get closer and closer on a log axis. That is no gap: a gap shows in the
    // data and on the axis.
    const auto value = [](double place) { return std::pow(10.0, place); };
    return !isLog || isApart(value(before), value(from), value(to), value(after));
}

} // namespace qcp::algo2d
