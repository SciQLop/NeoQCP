#pragma once

#include "../axis/scale.h"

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
    double yLower = 0, yUpper = 0;
    int ny = 0;
    QCPScale yScale;

    // Reusable scratch buffers for the accumulation loop. Reused across jobs
    // via assign() (always resets every element, whatever the previous size
    // or content) so back-to-back pan/zoom jobs at the same target size
    // don't reallocate on every call.
    std::vector<double> accum;
    std::vector<uint32_t> counts;
    std::vector<uint8_t> nonPositive; // log-z only: bin saw a z <= 0 sample
    std::vector<bool> gapBetween;
};

// Core resampling algorithm.
// Output grid is locked to the viewport (xRange/yRange) at pixel resolution
// (targetWidth x targetHeight). Returns a new QCPColorMapData*. Caller owns it.
// Returns nullptr if input is insufficient (no column, a single one of unknown width, zero target
// size, etc.).
// If cache is non-null and the Y parameters match, reuses the cached Y axis
// (avoids expensive pow10 recomputation on X-only pans).
//
// \a yScale and \a zScale place the rows and average the samples: a log scale averages log10(z)
// (geometric mean) so a log colour scale isn't skewed toward the bin's largest sample, with
// z <= 0 left out of the mean; any other scale averages in scale space.
//
// \a xScale places the columns the same way (linear by default): on a log or symlog key axis the
// grid's columns are equal spans of that axis' scale space, and so are their boundaries.
//
// The accumulation loop -- O(visible source cells), independent of target
// grid size -- is split across worker threads by target-bin range once the
// job is large enough to amortize dispatch cost; each thread's writes land
// in disjoint output slices, so no locking is needed. forceSerial is a
// test-only knob to get a single-threaded reference for correctness
// comparisons; production callers should leave it false.
// Columns (or rows) of the resampled grid: the visible source count, kept between one and four
// times the pixels it covers. Counted in qsizetype so a source wider than INT_MAX still fits.
[[nodiscard]] constexpr int resampleExtent(qsizetype visible, int pixels)
{
    return static_cast<int>(std::clamp<qsizetype>(visible, pixels, qsizetype{ pixels } * 4));
}

QCPColorMapData* resample(
    const QCPDataSource2D& src,
    qsizetype xBegin, qsizetype xEnd,
    const QCPRange& xRange, const QCPRange& yRange,
    int targetWidth, int targetHeight,
    const QCPScale& yScale,
    const QCPScale& zScale,
    double gapThreshold,
    ResampleCache* cache = nullptr,
    bool forceSerial = false,
    const QCPScale& xScale = QCPScale());

} // namespace qcp::algo2d
