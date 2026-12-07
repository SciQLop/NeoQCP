#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

// The five-number summary a box plot draws, as matplotlib computes it: quartiles by linear
// interpolation (numpy's default), whiskers at the most extreme samples within 1.5 IQR of the box,
// and every sample beyond a whisker an outlier.
namespace qcp::stats
{
struct BoxStats
{
    double minimum = 0, lowerQuartile = 0, median = 0, upperQuartile = 0, maximum = 0;
    std::vector<double> outliers;
};

// NaN and infinities have no place in a box or a bin: they are dropped before any statistic.
inline std::vector<double> finiteValues(std::vector<double> samples)
{
    std::erase_if(samples, [](double value) { return !std::isfinite(value); });
    return samples;
}

// The quantile q of sorted samples, between the two ranks around q * (n - 1).
inline double quantileOfSorted(const std::vector<double>& sorted, double q)
{
    const double rank = q * double(sorted.size() - 1);
    const std::size_t lower = std::size_t(std::floor(rank));
    const std::size_t upper = std::min(lower + 1, sorted.size() - 1);
    return sorted[lower] + (rank - double(lower)) * (sorted[upper] - sorted[lower]);
}

// Empty when no sample is finite. The whiskers always exist: the largest sample is at least the
// upper quartile, which is at least the lower fence, and symmetrically for the smallest sample.
inline std::optional<BoxStats> boxStats(std::vector<double> samples)
{
    samples = finiteValues(std::move(samples));
    if (samples.empty())
        return std::nullopt;
    std::ranges::sort(samples);
    const double lowerQuartile = quantileOfSorted(samples, 0.25);
    const double upperQuartile = quantileOfSorted(samples, 0.75);
    const double iqr = upperQuartile - lowerQuartile;
    const double lowFence = lowerQuartile - 1.5 * iqr;
    const double highFence = upperQuartile + 1.5 * iqr;

    BoxStats stats;
    stats.lowerQuartile = lowerQuartile;
    stats.median = quantileOfSorted(samples, 0.5);
    stats.upperQuartile = upperQuartile;
    stats.minimum = *std::ranges::find_if(samples, [lowFence](double v) { return v >= lowFence; });
    stats.maximum = *std::ranges::find_if(std::views::reverse(samples),
                                          [highFence](double v) { return v <= highFence; });
    std::ranges::copy_if(samples, std::back_inserter(stats.outliers),
                         [lowFence, highFence](double v) { return v < lowFence || v > highFence; });
    return stats;
}
} // namespace qcp::stats
