#pragma once
#include "datasource.h"
#include "multi-datasource.h"
#include "async-pipeline.h"
#include "row-summary.h"
#include "thread-naming.h"
#include "../Profiling.hpp"
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <utility>
#include <vector>

namespace qcp::algo {

// innerPool() is a single process-wide shared pool (not one instance per
// caller), so its size directly bounds total concurrent inner-parallel OS
// threads regardless of how many outer resample jobs are in flight at once
// -- callers just queue for the shared slots instead of each spawning their
// own. Scales with hardware (matches the outer pipeline scheduler's own
// default sizing in pipeline-scheduler.cpp) rather than a fixed ceiling, so
// worst case is ~outer_pool_size + inner_pool_size concurrent threads, not a
// product of the two.
inline int innerThreadCount()
{
#ifdef Q_OS_WASM
    // A wasm thread only starts once the main thread returns to the browser's event loop.
    // A job waiting for inner threads, while the main thread waits for that job
    // (~QCPPipelineScheduler's waitForDone), never wakes up: run the chunks serially.
    return 1;
#else
    return std::max(1, QThread::idealThreadCount() / 2);
#endif
}

inline QThreadPool& innerPool()
{
    static QThreadPool pool;
    [[maybe_unused]] static bool init = [&] {
        pool.setMaxThreadCount(innerThreadCount());
        pool.setExpiryTimeout(30000);
        return true;
    }();
    return pool;
}

// Waits for the tasks one parallel pass started on innerPool(). Each task holds the semaphore
// through a shared_ptr, so a task still inside release() never releases a semaphore the caller has
// already destroyed: the caller waits for exactly the tasks it started, however late they finish.
// The tasks work on what the caller owns, so it also waits when it leaves with an error of its own.
class QCPPoolJoin
{
public:
    QCPPoolJoin() = default;
    ~QCPPoolJoin() { waitForAll(); }
    Q_DISABLE_COPY_MOVE(QCPPoolJoin)

    template <typename F>
    void start(F&& task)
    {
        innerPool().start([task = std::forward<F>(task), shared = mShared]() mutable {
            try
            {
                task();
            }
            catch (...)
            {
                const std::lock_guard lock(shared->mutex);
                if (!shared->error)
                    shared->error = std::current_exception();
            }
            shared->done.release();
        });
        ++mStarted;
    }

    //! Throws the first error of a task, once all have ended.
    void wait()
    {
        waitForAll();
        if (mShared->error)
            std::rethrow_exception(std::exchange(mShared->error, nullptr));
    }

private:
    struct Shared
    {
        QSemaphore done;
        std::mutex mutex;
        std::exception_ptr error;
    };

    void waitForAll()
    {
        if (mStarted > 0)
            mShared->done.acquire(std::exchange(mStarted, 0));
    }

    std::shared_ptr<Shared> mShared = std::make_shared<Shared>();
    int mStarted = 0;
};

// Min/max bins hold (min, max) whatever order their samples came in. Drawn as a polyline, a
// falling stretch then goes up and down inside every bin and looks thicker than a rising one.
// This puts each pair in the direction the line travels; origin, if given, follows its values.
// simplify: the direction comes from the neighbouring bins, not from the samples' true order.
// It is exact on monotonic stretches; at a turning point the two orders differ inside one bin.
inline void orderPairsByTrend(std::span<double> values, std::span<qsizetype> origin = {})
{
    const qsizetype pairs = static_cast<qsizetype>(values.size() / 2);
    const auto level = [&](qsizetype p) { return 0.5 * (values[2 * p] + values[2 * p + 1]); };
    for (qsizetype p = 0; p < pairs; ++p)
    {
        const double here = level(p);
        const double before = p > 0 && std::isfinite(level(p - 1)) ? level(p - 1) : here;
        const double after = p + 1 < pairs && std::isfinite(level(p + 1)) ? level(p + 1) : here;
        if (before > after)
        {
            std::swap(values[2 * p], values[2 * p + 1]);
            if (!origin.empty())
                std::swap(origin[2 * p], origin[2 * p + 1]);
        }
    }
}

struct MultiColumnBinResult {
    std::vector<double> keys;    // 2 * numBins (shared across columns)
    std::vector<double> values;  // N * 2 * numBins, column-major
    std::vector<qsizetype> origin; // empty, or same layout as values: source index, -1 for an empty bin
    std::vector<float> gapRatio; // same layout as keys, see gapsFromStepRatios (0 on max entries)
    int numColumns = 0;
    bool rowBefore = false; // the first pair is a row before the view
    bool rowAfter = false; // the last pair is a row after it
    [[nodiscard]] qsizetype stride() const
    {
        return static_cast<qsizetype>(keys.size());
    }
    //! The entries without the rows outside the view.
    [[nodiscard]] IndexRange inView() const
    {
        return { rowBefore ? 2 : 0, stride() - (rowAfter ? 2 : 0) };
    }
};

inline MultiColumnBinResult orderColumnsByTrend(MultiColumnBinResult bins)
{
    const qsizetype s = bins.stride();
    for (int c = 0; c < bins.numColumns; ++c)
        orderPairsByTrend(
            std::span(bins.values).subspan(static_cast<std::size_t>(c) * static_cast<std::size_t>(s),
                                           static_cast<std::size_t>(s)),
            bins.origin.empty()
                ? std::span<qsizetype>{}
                : std::span(bins.origin)
                      .subspan(static_cast<std::size_t>(c) * static_cast<std::size_t>(s),
                               static_cast<std::size_t>(s)));
    return bins;
}

// The bins of a view, equal in the space the key axis shows: key units on a linear axis, decades on
// a log one, scale units on a symlog one. Positions in that space rise with the key, for the
// negative keys of a log axis too.
class KeyBinning
{
public:
    KeyBinning(const QCPRange& range, int numBins, const QCPScale& scale)
        : mScale(scale)
        , mLinear(scale.isLinear())
        , mSign(scale.isLog() && range.upper < 0 ? -1.0 : 1.0)
        , mBins(numBins)
        , mLo(position(range.lower))
        , mWidth((position(range.upper) - mLo) / numBins)
        , mInvWidth(1.0 / mWidth)
    {}

    //! Width of a bin in the shown space, not positive or NaN when the axis cannot show the range.
    [[nodiscard]] double width() const { return mWidth; }
    [[nodiscard]] int binCount() const { return mBins; }

    //! Where the axis shows \a key, NaN for one a log axis cannot show.
    [[nodiscard]] double position(double key) const
    {
        if (mLinear) // toScale() is a call, one too many per row
            return key;
        if (mScale.isLog())
            return mSign * key > 0 ? mSign * mScale.toScale(key)
                                   : std::numeric_limits<double>::quiet_NaN();
        return mScale.toScale(key);
    }

    // Bin index of a key or a position, clamped into [0, binCount).
    [[nodiscard]] int index(double key) const { return indexAt(position(key)); }
    [[nodiscard]] int indexAt(double position) const { return clampBin((position - mLo) * mInvWidth); }
    // The edges and the centre of a bin, in key units.
    [[nodiscard]] double lowerKey(int bin) const { return keyAt(mLo + bin * mWidth); }
    [[nodiscard]] double centreKey(int bin) const { return keyAt(mLo + (bin + 0.5) * mWidth); }
    [[nodiscard]] double upperKey(int bin) const { return lowerKey(bin + 1); }

private:
    //! \a bin into [0, binCount), clamped before the cast: a key billions of bins away would
    //! overflow the integer one, and a key too far out to compare lands in the last bin.
    [[nodiscard]] int clampBin(double bin) const
    {
        if (!(bin >= 0.0)) // the comparison keeps NaN out too
            return 0;
        if (bin >= double(mBins - 1))
            return mBins - 1;
        return int(bin);
    }
    [[nodiscard]] double keyAt(double position) const
    {
        return mLinear ? position : mSign * mScale.fromScale(mSign * position);
    }

    QCPScale mScale;
    bool mLinear;
    double mSign;
    int mBins;
    double mLo;
    double mWidth;
    double mInvWidth;
};

constexpr int kResampleThreshold = 100'000;
constexpr int kLevel2PixelMultiplier = 4;

// The gap ratio of a drawn L2 bin, from the bins dropped just before it for having no value: their
// largest raw step ratio, or +inf when they held NaN rows over at least a pixel. A narrower NaN run
// cannot be seen, and is skipped as the raw envelope skips it (linesInData).
class DroppedBins {
public:
    void drop(float ratio, bool nanRows)
    {
        ++mCount;
        mNaN = mNaN || nanRows;
        mRatio = std::max(mRatio, ratio);
    }

    [[nodiscard]] float keep(float ratio)
    {
        const float out = mNaN && mCount >= kLevel2PixelMultiplier
            ? std::numeric_limits<float>::infinity()
            : std::max(mRatio, ratio);
        *this = {};
        return out;
    }

private:
    float mRatio = 0.f;
    int mCount = 0;
    bool mNaN = false;
};

// The keys a graph's line cache covers: one view width on each side, so a GPU-translated pan
// does not expose uncovered edges before the lines are rebuilt. On a log axis a width is a
// ratio, so [1, 10] covers [0.1, 100], and [-10, -1] covers [-100, -0.1].
inline QCPRange lineCacheKeyRange(const QCPRange& view, bool logScale)
{
    if (logScale && view.lower > 0)
    {
        const double ratio = view.upper / view.lower;
        return {view.lower / ratio, view.upper * ratio};
    }
    if (logScale && view.upper < 0)
    {
        const double ratio = view.lower / view.upper;
        return {view.lower * ratio, view.upper / ratio};
    }
    return {view.lower - view.size(), view.upper + view.size()};
}

// The same window, written in the key axis' scale space: a span in scale units is a width on a
// linear axis, a ratio on a log one, and the band plus both log halves on a symlog one.
inline QCPRange lineCacheKeyRange(const QCPRange& view, const QCPScale& scale)
{
    if (!scale.isSymlog())
        return lineCacheKeyRange(view, scale.isLog());
    const double lower = scale.toScale(view.lower);
    const double span = scale.toScale(view.upper) - lower;
    return {scale.fromScale(lower - span), scale.fromScale(scale.toScale(view.upper) + span)};
}

inline int l2BinCount(const ViewportParams& vp)
{
    const int bins = vp.plotWidthPx * kLevel2PixelMultiplier;
    return bins > 0 ? bins : 3200;
}

// Counts the raw rows the line cache would hold.
template <typename Source>
inline bool fewEnoughToDrawRaw(const Source& raw, const ViewportParams& vp)
{
    // The window is widened by its own span so a pan is served from the same bins. On a symlog
    // axis that widening leaves the data entirely (fromScale of minus a span is enormous): both
    // searches then answer the source's first and past-the-end rows, which is the whole source.
    const QCPRange scan = lineCacheKeyRange(vp.keyRange, vp.keyScale);
    return raw.findEnd(scan.upper) - raw.findBegin(scan.lower)
        <= static_cast<qsizetype>(l2BinCount(vp));
}

// The summary of all rows. Many rows are shared out between threads, in whole slots.
inline RowSummary summarize(const QCPMultiDataSource& src, const QCPScale& keyScale,
                            bool withRowNumbers)
{
    PROFILE_HERE_N("summarize");
    RowSummary summary = unfilledSummary(src, keyScale, withRowNumbers);
    const qsizetype slotCount = summary.slotCount();
    const qsizetype chunks = summary.rowCount < 1'000'000
        ? 1
        : std::min<qsizetype>(innerThreadCount(), slotCount);
    const auto chunk = [&](qsizetype i) {
        return IndexRange { slotCount * i / chunks, slotCount * (i + 1) / chunks };
    };
    QCPPoolJoin join;
    for (qsizetype i = 1; i < chunks; ++i)
        join.start([&summary, &src, slotsOfChunk = chunk(i)] {
            nameThisPoolThreadOnce("binWorker");
            summarizeSlots(summary, src, slotsOfChunk);
        });
    summarizeSlots(summary, src, chunk(0));
    join.wait();
    return summary;
}

// Whether \a summary is the one summarize() would make again. The rows between the first and the
// last are taken to be the same.
inline bool isSummaryOf(const RowSummary& summary, const QCPMultiDataSource& src,
                        const QCPRange& keyRange, const QCPScale& keyScale, bool withRowNumbers)
{
    return summary.rowCount == src.size()
        && summary.firstRow == firstRowNumberOf(src)
        && static_cast<int>(summary.columns.size()) == src.columnCount()
        && summary.firstKeys.front() == keyRange.lower && summary.lastKeys.back() == keyRange.upper
        && summary.gapSpace == gapSpaceOf(keyScale)
        && (!withRowNumbers || summary.hasRowNumbers);
}

// L1 build for multi-column sources — heavy, meant for async pipeline.
// Stores the RowSummary in the std::any; returns nullptr (L2 is done synchronously).
inline std::shared_ptr<QCPMultiDataSource> buildL1Cache(
    const QCPMultiDataSource& src,
    const ViewportParams& vp,
    std::any& cache, bool withOrigin = false)
{
    PROFILE_HERE_N("buildL1Cache");
    if (src.size() == 0 || src.columnCount() == 0)
        return nullptr;

    bool foundRange = false;
    const QCPRange keyRange = src.keyRange(foundRange);
    if (!foundRange || keyRange.size() <= 0)
        return nullptr;

    // The request itself is not stored in the summary: takeSummary moves the summary out of the
    // pipeline slot after every build, so a flag stored there would be lost. The graph owns that
    // state instead; this check only keeps a summary without row numbers from being reused when
    // they are wanted.
    const auto* summary = std::any_cast<RowSummary>(&cache);
    if (!summary || !isSummaryOf(*summary, src, keyRange, vp.keyScale, withOrigin))
        cache = summarize(src, vp.keyScale, withOrigin);
    return nullptr;
}

} // namespace qcp::algo
