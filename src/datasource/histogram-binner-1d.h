#pragma once
#include "multi-datasource.h"
#include "histogram-binner.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace qcp::algo {

struct Histogram1D
{
    std::vector<double> edges;                // bins + 1, increasing
    std::vector<std::vector<double>> heights; // one vector of `bins` per column
    std::vector<int> counted;                 // values counted per column (for normalization); 0 for pre-binned data, which makes normalize() a no-op
    QCPScale scale;                           // the scale the bins are even in
};

namespace detail {

inline bool binnable(double v, bool positiveOnly)
{
    return std::isfinite(v) && !(positiveOnly && v <= 0);
}

} // namespace detail

//! Finite values of every column (positive only when positiveOnly); nullopt when there are none.
inline std::optional<QCPRange> finiteValueBounds(const QCPMultiDataSource& src,
                                                 bool positiveOnly)
{
    std::optional<QCPRange> bounds;
    for (int c = 0; c < src.columnCount(); ++c)
        for (qsizetype i = 0; i < src.size(); ++i)
        {
            const double v = src.valueAt(c, i);
            if (!detail::binnable(v, positiveOnly))
                continue;
            if (bounds)
                bounds = QCPRange(std::min(bounds->lower, v), std::max(bounds->upper, v));
            else
                bounds = QCPRange(v, v);
        }
    return bounds;
}

//! bins + 1 edges, evenly spaced in scale space, the outer two exactly the range;
//! none when bins <= 0.
inline std::vector<double> binEdges(QCPRange range, int bins, const QCPScale& scale)
{
    if (bins <= 0)
        return {};
    const double lo = BinAxis::position(range.lower, scale);
    const double hi = BinAxis::position(range.upper, scale);
    const auto data = [&](double pos) {
        if (scale.isLog()) return std::pow(10.0, pos);
        return scale.isSymlog() ? scale.fromScale(pos) : pos;
    };
    std::vector<double> edges(bins + 1);
    for (int i = 0; i <= bins; ++i)
        edges[i] = data(lo + i * (hi - lo) / bins);
    // Exact outer edges: QCPHistogram compares them with its remembered range.
    edges.front() = range.lower;
    edges.back() = range.upper;
    return edges;
}

//! Counts finite values inside [range.lower, range.upper] of every column into shared bins.
//! Values outside the range are not counted. Log: non-positive values are skipped.
//! bins <= 0 gives an empty histogram.
inline Histogram1D bin1d(const QCPMultiDataSource& src, QCPRange range, int bins,
                         const QCPScale& scale)
{
    if (bins <= 0)
        return { {}, {}, {}, scale };
    const BinAxis axis = BinAxis::make(range, bins, scale);
    const int columns = src.columnCount();
    Histogram1D h { binEdges(range, bins, scale), std::vector(columns, std::vector<double>(bins, 0.0)),
                    std::vector<int>(columns, 0), scale };
    for (int c = 0; c < columns; ++c)
        for (qsizetype i = 0; i < src.size(); ++i)
        {
            const double v = src.valueAt(c, i);
            // The range check keeps BinAxis::index's clamp from piling outside values into edge bins.
            if (!detail::binnable(v, scale.isLog()) || v < range.lower || v > range.upper)
                continue;
            ++h.heights[c][axis.index(v)];
            ++h.counted[c];
        }
    return h;
}

//! Count: unchanged. Probability: count / N. Density: count / (N * width of that bin).
inline void normalize(Histogram1D& h, QCP::HistogramNormalization norm)
{
    if (norm == QCP::HistogramNormalization::Count)
        return;
    for (std::size_t c = 0; c < h.heights.size(); ++c)
    {
        if (h.counted[c] == 0)
            continue;
        for (std::size_t b = 0; b < h.heights[c].size(); ++b)
            h.heights[c][b] = normalized(h.heights[c][b], h.counted[c], h.edges[b + 1] - h.edges[b], norm);
    }
}

//! Auto-range policy: the current range if bounds fit inside it, else their union (edges only widen).
inline QCPRange widenedRange(std::optional<QCPRange> current, QCPRange bounds)
{
    if (!current)
        return bounds;
    return QCPRange(std::min(current->lower, bounds.lower), std::max(current->upper, bounds.upper));
}

} // namespace qcp::algo
