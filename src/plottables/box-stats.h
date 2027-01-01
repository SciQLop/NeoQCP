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
    //! Half the height of the notch: the medians of two boxes differ when their notches do not overlap.
    double notch = 0;
    std::vector<double> outliers;
};

// NaN and infinities have no place in a box or a bin: they are dropped before any statistic.
inline std::vector<double> finiteValues(std::vector<double> samples)
{
    std::erase_if(samples, [](double value) { return !std::isfinite(value); });
    return samples;
}

// The quantile q of sorted samples, between the two ranks around q * (n - 1). A weighted sum, not
// a + t * (b - a): the difference of two extreme samples overflows to infinity, the weighted sum
// of two finite values stays finite.
inline double quantileOfSorted(const std::vector<double>& sorted, double q)
{
    const double rank = q * double(sorted.size() - 1);
    const std::size_t lower = std::size_t(std::floor(rank));
    const std::size_t upper = std::min(lower + 1, sorted.size() - 1);
    const double t = rank - double(lower);
    return (1.0 - t) * sorted[lower] + t * sorted[upper];
}

// Each sample is divided first: the sum of extreme samples overflows.
inline double meanOf(const std::vector<double>& samples)
{
    double mean = 0;
    for (const double sample : samples)
        mean += sample / double(samples.size());
    return mean;
}

// Empty when no sample is finite.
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
    stats.notch = 1.57 * iqr / std::sqrt(double(samples.size()));
    // The fences can be infinite with extreme samples; the fallbacks keep a broken fence from
    // reading past the samples.
    const auto first = std::ranges::find_if(samples, [lowFence](double v) { return v >= lowFence; });
    const auto descending = std::views::reverse(samples);
    const auto last = std::ranges::find_if(descending, [highFence](double v) { return v <= highFence; });
    stats.minimum = first != samples.end() ? *first : samples.front();
    stats.maximum = last != descending.end() ? *last : samples.back();
    std::ranges::copy_if(samples, std::back_inserter(stats.outliers),
                         [lowFence, highFence](double v) { return v < lowFence || v > highFence; });
    return stats;
}
} // namespace qcp::stats
