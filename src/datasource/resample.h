#pragma once

#include "../global.h"
#include "../axis/scale.h"
#include "numeric-ranges.h"

#include <QtGlobal>
#include <algorithm>
#include <cstdint>
#include <vector>

class QCPDataSource2D;
class QCPColorMapData;
class QCPRange;

namespace qcp::algo2d {

struct ResampleCache
{
    std::vector<double> yAxis;
    std::vector<double> yEdges;
    double yLower = 0, yUpper = 0;
    int ny = 0;
    QCPScale yScale;

    // Reusable scratch buffers for the accumulation loop. Reused across jobs
    // via assign() (always resets every element, whatever the previous size
    // or content) so back-to-back pan/zoom jobs at the same target size
    // don't reallocate on every call.
    std::vector<double> accum;
    std::vector<uint32_t> counts;
    std::vector<uint8_t> nonPositive; // log-z only: bin saw a z <= 0 sample, of this alpha at most
    std::vector<double> weights; // cells with alpha only: the sum of the alphas
    std::vector<bool> gapBetween;
};

//! Columns (or rows) of the resampled grid: the visible source count, kept between one and four
//! times the pixels it covers. Counted in qsizetype so a source wider than INT_MAX still fits.
[[nodiscard]] constexpr int resampleExtent(qsizetype visible, int pixels)
{
    return static_cast<int>(std::clamp<qsizetype>(visible, pixels, qsizetype{ pixels } * 4));
}

struct ResampleOptions
{
    QCPScale xScale {}; //!< places the columns of the output: equal spans of this scale
    QCPScale yScale {}; //!< the same for the rows
    //! The space values are averaged in. A log scale gives the geometric mean, so that the largest
    //! sample of an output cell does not outweigh the others; z <= 0 has no part in it.
    QCPScale zScale {};
    double gapThreshold = qcp::algo::kDefaultGapThreshold;
    QCP::Interpolation interpolation = QCP::Interpolation::Nearest; //!< see smoothCells()
    bool forceSerial = false; //!< one thread, for tests that compare with the parallel result
};

// The columns [xBegin, xEnd) of a source on a grid of targetWidth x targetHeight cells whose outer
// centres are the ends of xRange and yRange. The caller owns the result. It is null when there is
// nothing to draw: no column, a single one of unknown width, an empty range or size.
//
// The accumulation loop is O(visible source cells), whatever the output size. A large job is split
// by output columns: each thread writes its own ones, so nothing needs a lock.
//
// A cache keeps the row positions and the buffers from one job to the next.
QCPColorMapData* resample(const QCPDataSource2D& src, qsizetype xBegin, qsizetype xEnd,
                          const QCPRange& xRange, const QCPRange& yRange, int targetWidth,
                          int targetHeight, const ResampleOptions& options = {},
                          ResampleCache* cache = nullptr);

} // namespace qcp::algo2d
