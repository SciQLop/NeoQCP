#include "density-2d.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
constexpr double kReach = 5;        // widths of the Gaussian that count: less than 4e-6 of its height is beyond
constexpr int kBinsPerWidth = 6;    // of its narrowest section: points shared between bins smear it by that little
constexpr int kMaximumBins = 4096;

//! Places the same step apart.
struct Places
{
    double first = 0, step = 1;
    int count = 0;
    [[nodiscard]] double at(int i) const { return first + i * step; }
};

struct Covariance
{
    double xx = 0, xy = 0, yy = 0;
};

//! The grid of an axis, and how many bins fit between two of its places.
struct Axis
{
    Places grid, bins;
    int binsPerStep = 1;
};

Axis axisFor(const std::vector<double>& numbers, double width, double narrowest, int cells)
{
    const auto [lowest, highest] = std::ranges::minmax(numbers);
    Axis axis;
    axis.grid = { lowest - 3 * width, (highest - lowest + 6 * width) / (cells - 1), cells };
    axis.binsPerStep = std::clamp(int(std::ceil(axis.grid.step * kBinsPerWidth / narrowest)), 1,
                                  std::max(1, kMaximumBins / cells));
    axis.bins = { axis.grid.first, axis.grid.step / axis.binsPerStep, (cells - 1) * axis.binsPerStep + 1 };
    return axis;
}

//! Points in bins, one column of them for each place in x. Only [first, end) of a column holds any: of points
//! near a line, that is a small part.
struct Bins
{
    std::vector<double> counts;
    std::vector<int> first, end;
};

//! How many points each bin holds: a point counts for the four bins around it, by nearness.
Bins binned(const std::vector<double>& x, const std::vector<double>& y, const Places& keys, const Places& values)
{
    Bins bins { std::vector<double>(std::size_t(keys.count) * std::size_t(values.count)),
                std::vector<int>(std::size_t(keys.count), values.count), std::vector<int>(std::size_t(keys.count)) };
    for (std::size_t n = 0; n < x.size(); ++n)
    {
        const double u = (x[n] - keys.first) / keys.step, v = (y[n] - values.first) / values.step;
        const int i = std::min(int(u), keys.count - 2), j = std::min(int(v), values.count - 2);
        const double right = u - i, above = v - j;
        for (const std::size_t column : { std::size_t(i), std::size_t(i) + 1 })
        {
            bins.first[column] = std::min(bins.first[column], j);
            bins.end[column] = std::max(bins.end[column], j + 2);
        }
        double* corner = &bins.counts[std::size_t(i) * std::size_t(values.count) + std::size_t(j)];
        corner[0] += (1 - right) * (1 - above);
        corner[1] += (1 - right) * above;
        corner[values.count] += right * (1 - above);
        corner[values.count + 1] += right * above;
    }
    return bins;
}
} // namespace

qcp::stats::Density2D qcp::stats::density2D(const std::vector<double>& x, const std::vector<double>& y,
                                            std::optional<double> bandwidth, int cells)
{
    std::vector<double> keys, values;
    for (std::size_t i = 0; i < std::min(x.size(), y.size()); ++i)
        if (std::isfinite(x[i]) && std::isfinite(y[i]))
        {
            keys.push_back(x[i]);
            values.push_back(y[i]);
        }
    const double n = double(keys.size());
    if (keys.size() < 3)
        return { };

    double meanX = 0, meanY = 0;
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        meanX += keys[i] / n;
        meanY += values[i] / n;
    }
    Covariance c;
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        const double dx = keys[i] - meanX, dy = values[i] - meanY;
        c.xx += dx * dx / (n - 1);
        c.xy += dx * dy / (n - 1);
        c.yy += dy * dy / (n - 1);
    }
    const double factor = bandwidth.value_or(std::pow(n, -1.0 / 6));
    c = { c.xx * factor * factor, c.xy * factor * factor, c.yy * factor * factor };
    const double free = 1 - c.xy / c.xx * (c.xy / c.yy); // 0 on one line
    if (!(free > 1e-12) || !std::isfinite(c.xx) || !std::isfinite(c.yy))
        return { };

    // A Gaussian in x, times one in y whose middle moves with x: each column of the result adds up the columns of
    // bins near it, moved that far, and is smoothed in y once.
    const double widthX = std::sqrt(c.xx), widthY = std::sqrt(c.yy), narrow = std::sqrt(free);
    const Axis along = axisFor(keys, widthX, widthX * narrow, cells);
    const Axis up = axisFor(values, widthY, widthY * narrow, cells);
    const Bins points = binned(keys, values, along.bins, up.bins);
    // To share a point between two places spreads it by a sixth of a step squared, which the Gaussian leaves out.
    const auto without = [](double variance, const Places& bins)
    { return std::max(variance - bins.step * bins.step / 6, variance / 2); };
    const double xx = without(c.xx, along.bins), slope = c.xy / xx;
    const double yy = without(std::max(without(c.yy, up.bins) - c.xy * slope, c.yy * free / 2), up.bins);

    Density2D density;
    for (int i = 0; i < cells; ++i)
    {
        density.x.push_back(along.grid.at(i));
        density.y.push_back(up.grid.at(i));
    }
    density.z.reserve(std::size_t(cells) * std::size_t(cells));
    const int reachX = int(std::ceil(kReach * std::sqrt(xx) / along.bins.step));
    const int reachY = int(std::ceil(kReach * std::sqrt(yy) / up.bins.step));
    std::vector<double> heights;
    for (int dj = -reachY; dj <= reachY; ++dj)
        heights.push_back(std::exp(-std::pow(dj * up.bins.step, 2) / (2 * yy)) / (2 * std::numbers::pi * n * std::sqrt(xx * yy)));
    std::vector<double> column(std::size_t(up.bins.count));
    for (int i = 0; i < cells; ++i)
    {
        std::ranges::fill(column, 0.0);
        const int middle = i * along.binsPerStep;
        for (int di = std::max(-reachX, -middle); di <= std::min(reachX, along.bins.count - 1 - middle); ++di)
        {
            const double dx = di * along.bins.step;
            const double move = -slope * dx / up.bins.step, whole = std::floor(move), part = move - whole;
            const double near = std::exp(-dx * dx / (2 * xx)) * (1 - part), far = std::exp(-dx * dx / (2 * xx)) * part;
            const std::size_t from = std::size_t(middle + di);
            const double* bins = &points.counts[from * std::size_t(up.bins.count)];
            const int first = int(whole);
            const int end = std::min(points.end[from], up.bins.count - first - 1);
            for (int j = std::max(points.first[from], -first); j < end; ++j)
            {
                column[std::size_t(j + first)] += near * bins[j];
                column[std::size_t(j + first + 1)] += far * bins[j];
            }
        }
        for (int j = 0; j < cells; ++j)
        {
            const int place = j * up.binsPerStep;
            double sum = 0;
            for (int dj = std::max(-reachY, -place); dj <= std::min(reachY, up.bins.count - 1 - place); ++dj)
                sum += column[std::size_t(place + dj)] * heights[std::size_t(dj + reachY)];
            density.z.push_back(sum);
        }
    }
    return density;
}
