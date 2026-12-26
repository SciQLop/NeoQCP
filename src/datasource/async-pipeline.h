#pragma once
#include <QObject>
#include <QMutex>
#include <QMutexLocker>
#include <QMetaObject>
#include <QThread>
#include <axis/range.h>
#include <axis/scale.h>
#include <functional>
#include <memory>
#include <algorithm>
#include <any>
#include <atomic>
#include <exception>
#include <optional>
#include <type_traits>
#include "pipeline-scheduler.h"

class QCPAxis;
class QCPAxisRect;
class QCPDataSource;

struct QCP_LIB_DECL ViewportParams {
    QCPRange keyRange;
    QCPRange valueRange;
    int plotWidthPx = 0;
    int plotHeightPx = 0;
    QCPScale keyScale = QCPScale();
    QCPScale valueScale = QCPScale();

    bool operator==(const ViewportParams&) const = default;
    [[nodiscard]] static ViewportParams fromAxes(const QCPAxis* keyAxis, const QCPAxis* valueAxis);
};

namespace qcp::detail
{
//! What a job reads of \a source: a snapshot when the source can give one, else the source itself.
//! Called when the job starts, on the thread that edits the source: a later edit never reaches the job.
template <typename In>
[[nodiscard]] std::shared_ptr<const In> sourceForJob(const std::shared_ptr<const In>& source)
{
    return source;
}
[[nodiscard]] QCP_LIB_DECL std::shared_ptr<const QCPDataSource>
sourceForJob(const std::shared_ptr<const QCPDataSource>& source);

//! Which rows of a stream a source holds: the number of the first one, and how many there are.
struct RowsHeld
{
    qint64 firstRowNumber = 0;
    qsizetype count = 0;

    bool operator==(const RowsHeld&) const = default;
};

//! The rows of a source that does not number them start at 0. None for other data. Pointers, not a
//! template: a template would take a class derived from QCPDataSource for itself.
[[nodiscard]] inline RowsHeld rowsHeldBy(const void*) { return {}; }
[[nodiscard]] QCP_LIB_DECL RowsHeld rowsHeldBy(const QCPDataSource* source);

QCP_LIB_DECL void warnOfFailedWork(const char* error);

//! Runs \a work; false, with one warning, when it throws.
template <typename Work>
[[nodiscard]] bool succeeds(Work&& work)
{
    try
    {
        work();
        return true;
    }
    catch (const std::exception& error)
    {
        warnOfFailedWork(error.what());
    }
    catch (...)
    {
        warnOfFailedWork("unknown error");
    }
    return false;
}
} // namespace qcp::detail

enum class TransformKind { ViewportIndependent, ViewportDependent };

class QCP_LIB_DECL QCPAsyncPipelineBase : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPAsyncPipelineBase)

public:
    explicit QCPAsyncPipelineBase(QCPPipelineScheduler* scheduler,
                                  QObject* parent = nullptr);
    ~QCPAsyncPipelineBase() override;

    [[nodiscard]] bool isBusy() const;

    //! The scheduler the jobs run on. With none, a job runs on the calling thread, in step with the
    //! caller: that is the explicit way to ask for a transform now, whatever its size (an export).
    //! A plottable outside a plot does not use that path, it waits (see deferJobs()).
    void setScheduler(QCPPipelineScheduler* scheduler);
    [[nodiscard]] QCPPipelineScheduler* scheduler() const
    {
        QMutexLocker lock(&mMutex);
        return mScheduler;
    }

    //! Keeps the jobs until a scheduler arrives: the state of a plottable built outside a plot, or
    //! taken from one. Nothing runs on the calling thread, so a data constructor never blocks it.
    void deferJobs();

    //! Stops what this pipeline still holds and turns anything that lands afterwards into a no-op:
    //! the jobs waiting for a scheduler or pending behind a running one are dropped, no new job is
    //! submitted, and deliverResult() returns before installing its result or emitting. A retired
    //! plottable's pipeline must not change data, emit finished/busyChanged or ask for a repaint.
    void retire();

    //! Whether a transform waits for a scheduler: the plottable is outside a plot.
    [[nodiscard]] bool waitsForScheduler() const;

    //! Runs \a work on the shared pool, whatever the scheduler and beside the jobs, then \a done on
    //! this pipeline's thread, also when \a work threw (one warning). A pipeline deleted meanwhile runs no \a done.
    void runOnPool(std::function<void()> work, std::function<void()> done);

    // Generation bumped by every data/viewport change; finished(gen) reports
    // the generation a delivered result belongs to.
    [[nodiscard]] uint64_t currentGeneration() const { return mGeneration.load(); }

    void onDataChanged();
    void onViewportChanged(const ViewportParams& vp);
    //! After a synchronous run (export): the results of the jobs already started are dropped
    //! when they land, so they cannot replace the newer synchronous result. Emits nothing, so
    //! it is safe inside a paint.
    //! - Viewport-independent transforms only. A pending viewport replay takes the latest
    //!   generation, so it would be dropped too, and nothing asks for that viewport again.
    //! - A dropped job still runs to the end. It still installs its cache, which is harmless
    //!   only for cache-less transforms such as bin2d.
    //! - isBusy() turns false at once. busyChanged(false) comes only when the dropped job lands.
    void supersedeEarlierJobs();

    // The viewport of the latest job requested, async or synchronous.
    [[nodiscard]] ViewportParams lastViewport() const
    {
        QMutexLocker lock(&mMutex);
        return mLastViewport;
    }

Q_SIGNALS:
    void finished(uint64_t generation);
    //! With data changed off the owner thread, a queued busyChanged(true) can land after
    //! busyChanged(false): slots re-read isBusy() instead of trusting the argument.
    void busyChanged(bool busy);

protected:
    //! A transform ready to run. It holds the rows it reads, so it is made only when it can start.
    using Job = std::function<void()>;

    //! What a job that cannot start yet will be made for.
    struct Request
    {
        ViewportParams viewport;
        uint64_t generation;
        QCPPipelineScheduler::Priority priority;
        bool newData; //!< the cache is of no use to it
    };

    //! Whether there is something to transform. Without it makeJob() has no job to give.
    [[nodiscard]] virtual bool hasInput() const { return true; }
    //! Called with input only.
    virtual Job makeJob(const ViewportParams& vp, std::any cache, uint64_t generation) = 0;
    virtual void applyResult(uint64_t generation, std::any result) = 0;
    void deliverResult(uint64_t generation, std::any cache, std::any result);

    QCPPipelineScheduler* mScheduler;
    TransformKind mKind = TransformKind::ViewportIndependent;
    //! Of the scheduler last given: it tells a dead one from a new one at the same address.
    quint64 mSchedulerSerial = 0;
    std::atomic<uint64_t> mGeneration{0};
    uint64_t mDisplayedGeneration = 0;
    uint64_t mDataGeneration = 0; // of the latest data change, under mMutex

    mutable QMutex mMutex;
    std::any mCache;
    std::optional<Request> mPendingData; // waits behind the running job
    // Whether the jobs wait for a scheduler instead of running in step with the caller.
    bool mDeferJobs;
    //! Set by retire(): no new job is submitted, and a result that lands is a no-op.
    bool mRetired = false;
    // Submitted while they wait: kept until one arrives (setScheduler).
    std::optional<Request> mDeferred;
    bool mPendingViewport = false; // waits behind the running job, and behind mPendingData
    bool mJobRunning = false;

    void dropPending();
    //! The request to serve when the running job lands.
    [[nodiscard]] std::optional<Request> takePending();
    //! Makes the job and launches it, or keeps the request until a scheduler arrives. Needs input.
    void submit(QMutexLocker<QMutex>& lock, const Request& request);
    [[nodiscard]] Job makeJobFor(const Request& request);
    //! Hands the job to the scheduler, or runs it here when there is none.
    void launch(QCPPipelineScheduler* scheduler, QCPPipelineScheduler::Priority priority, Job job);
    //! A scheduler died with the job still in its queue: the newest request starts again.
    void restartDroppedJob(quint64 schedulerSerial);
    [[nodiscard]] bool claimDisplayedGeneration(uint64_t generation);
    //! The new busy state if it differs from the last one emitted; call without the lock held.
    [[nodiscard]] std::optional<bool> claimBusyEdge();
    void emitBusyIfNeeded(QMutexLocker<QMutex>& lock);
    void startJob(QMutexLocker<QMutex>& lock, const Request& request);
    //! Starts a job, or replaces the request that waits for a scheduler: no job runs.
    void requestNow(QMutexLocker<QMutex>& lock, const Request& request);
    void settleIdle(QMutexLocker<QMutex>& lock, uint64_t gen);

    ViewportParams mLastViewport;
    bool mWasBusy = false;

    // Shared between the pipeline and its in-flight jobs. The destructor flips
    // `destroyed` under the mutex and jobs hold the mutex across their
    // check-and-invoke, so the pipeline cannot be deleted between a job's
    // destroyed-check and its QMetaObject::invokeMethod on `this`.
    struct DestroyGuard {
        QMutex mutex;
        bool destroyed = false;
    };
    std::shared_ptr<DestroyGuard> mDestroyGuard;
    class DropNotice;

public:
    // Only safe to call from the pipeline's thread when no job is running
    // (e.g. inside a finished() signal handler after deliverResult completes).
    std::any& cache() { return mCache; }
};

class QCPDataSource;
class QCPDataSource2D;
class QCPColorMap;
class QCPColorMapData;
class QCPHistogram;
class QCPHistogram2D;

template<typename In, typename Out>
class QCPAsyncPipeline : public QCPAsyncPipelineBase
{
public:
    using TransformFn = std::function<
        std::shared_ptr<Out>(const In& source,
                             const ViewportParams& viewport,
                             std::any& cache)>;

    explicit QCPAsyncPipeline(QCPPipelineScheduler* scheduler,
                               QObject* parent = nullptr)
        : QCPAsyncPipelineBase(scheduler, parent) {}

    // GUI-thread-only (not safe to call concurrently from another thread).
    // Calling it again after setSource() is fine — e.g. to re-bake a captured
    // parameter (QCPColorMap::setGapThreshold does this) — since makeJob()
    // reads mTransform to build each job's closure, and that closure keeps
    // its own copy; jobs that have started are unaffected by a later call.
    void setTransform(TransformKind kind, TransformFn fn)
    {
        mKind = kind;
        mTransform = std::move(fn);
    }

    void setSource(std::shared_ptr<const In> source)
    {
        {
            QMutexLocker lock(&mMutex);
            mSource.swap(source); // the old one goes with the argument: to free a view can take Python's lock
            if (!mSource)
                mResult.reset();
        }
        if (mTransform)
            onDataChanged();
    }

    //! The same rows in another place: a job that runs, and what the ended ones gave, stay good. Later
    //! jobs read \a sameRows. A pipeline without a source stays without.
    void replaceSource(std::shared_ptr<const In> sameRows)
    {
        QMutexLocker lock(&mMutex);
        if (mSource)
            mSource.swap(sameRows); // the old one goes with the argument, after the lock
    }

    //! The viewport of the latest job that ended, or of a later synchronous run that worked:
    //! asking for it again gives nothing new. \ref result was made for it, unless that job gave
    //! none. A job for \ref lastViewport may still be running.
    [[nodiscard]] ViewportParams resultViewport() const
    {
        QMutexLocker lock(&mMutex);
        return mResultViewport;
    }

    // The pointer stays valid only until the next delivery: use it within the call, on the GUI thread.
    [[nodiscard]] const Out* result() const
    {
        if (!mTransform)
        {
            if constexpr (std::is_same_v<In, Out>)
            {
                QMutexLocker lock(&mMutex);
                return mSource.get();
            }
            else
                return nullptr;
        }
        QMutexLocker lock(&mMutex);
        return mResult.get();
    }

    [[nodiscard]] bool hasTransform() const { return !!mTransform; }

    // Run the transform synchronously (blocking) and hand the result over, without storing it: an
    // export of another size draws it, and the screen keeps its own. Null as for runSynchronously().
    [[nodiscard]] std::shared_ptr<Out> makeFor(const ViewportParams& vp)
    {
        QMutexLocker lock(&mMutex);
        if (!mSource || !mTransform) return nullptr;
        auto source = mSource;
        auto transform = mTransform;
        auto cache = std::move(mCache);
        lock.unlock();

        std::shared_ptr<Out> out;
        if (!qcp::detail::succeeds([&] { out = transform(*source, vp, cache); }))
            cache.reset();

        lock.relock();
        mCache = std::move(cache);
        return out;
    }

    // Run the transform synchronously (blocking) and store the result.
    // Use this during export (savePdf/toPixmap) where the event loop is not running, when the result
    // is right for the screen too.
    // Results of jobs started for older requests are dropped when they land (no finished()).
    // False when there is no new result: nothing to transform, or the transform gave none or threw.
    // The earlier result then stays, for the screen: when it is of older data, a job is on its way.
    [[nodiscard]] bool runSynchronously(const ViewportParams& vp)
    {
        QMutexLocker lock(&mMutex);
        if (!mSource || !mTransform) return false;
        mLastViewport = vp;
        lock.unlock();

        std::shared_ptr<Out> out = makeFor(vp);
        if (!out) return false;
        lock.relock();
        mResult = std::move(out);
        mResultViewport = vp;
        // Made from the latest source and request: a job started for an older request must not
        // replace it when it lands. A job of the latest request still may.
        const uint64_t latest = mGeneration.load();
        mResultGeneration = latest;
        if (latest > 0)
            mDisplayedGeneration = std::max(mDisplayedGeneration, latest - 1);
        return true;
    }

    void clearTransform()
    {
        mTransform = {};
        QMutexLocker lock(&mMutex);
        mResult.reset();
        mCache = {};
    }

protected:
    [[nodiscard]] bool hasInput() const override { return mSource && mTransform; }

    Job makeJob(const ViewportParams& vp, std::any cache, uint64_t generation) override
    {
        auto source = qcp::detail::sourceForJob(mSource);
        auto transform = mTransform;
        auto guard = mDestroyGuard;
        auto* self = this;

        return [source, read = qcp::detail::rowsHeldBy(source.get()), transform, vp,
                    cache = std::move(cache), generation, guard, self]() mutable {
            Delivery delivery { nullptr, vp };
            if (!qcp::detail::succeeds([&] { delivery.result = transform(*source, vp, cache); }))
                cache.reset(); // it may be half made
            source.reset(); // here: freeing its rows can take longer than the GUI thread has

            // Held across check + invoke: the destructor takes the same mutex
            // before flipping `destroyed`, so `self` cannot die in between.
            // Once invokeMethod has posted, Qt purges the pending metacall if
            // the receiver is deleted before delivery.
            QMutexLocker lock(&guard->mutex);
            if (guard->destroyed) return;

            QMetaObject::invokeMethod(self, [self, read, delivery = std::move(delivery),
                                              cache = std::move(cache), generation]() mutable {
                self->mRowsRead = read;
                self->deliverResult(generation, std::move(cache), std::any(std::move(delivery)));
            }, Qt::QueuedConnection);
        };
    }

    void applyResult(uint64_t generation, std::any result) override
    {
        auto* delivery = std::any_cast<Delivery>(&result);
        if (!delivery)
            return;
        QMutexLocker lock(&mMutex);
        mResultViewport = delivery->viewport;
        if (!mSource)
            return; // removed meanwhile
        if (delivery->result)
        {
            mResult = std::move(delivery->result);
            mResultGeneration = generation;
        }
        // Without a result for a new viewport the earlier one stays, without one for new data it goes.
        else if (mResultGeneration < mDataGeneration && mDataGeneration <= generation)
            mResult.reset();
    }

private:
    // Friends, to keep the two questions below out of the public API. The first three ask before an
    // export whether result() shows older data: an export must not draw it, while the screen keeps it
    // until the job lands. The graph asks what a job without a result has read: only for other rows is
    // it worth another try.
    friend class QCPColorMap;
    friend class QCPHistogram;
    friend class QCPHistogram2D;
    friend class QCPGraph;
    friend class QCPStreamlines;
    [[nodiscard]] bool resultIsOfOlderData() const
    {
        QMutexLocker lock(&mMutex);
        return mResultGeneration < mDataGeneration;
    }

    //! What the job that lands has read. For a finished() slot.
    [[nodiscard]] qcp::detail::RowsHeld rowsRead() const { return mRowsRead; }

    struct Delivery
    {
        std::shared_ptr<Out> result;
        ViewportParams viewport;
    };

    std::shared_ptr<const In> mSource;
    qcp::detail::RowsHeld mRowsRead;
    TransformFn mTransform;
    std::shared_ptr<Out> mResult;
    ViewportParams mResultViewport;
    uint64_t mResultGeneration = 0;
};

using QCPColormapPipeline = QCPAsyncPipeline<QCPDataSource2D, QCPColorMapData>;
using QCPHistogramPipeline = QCPAsyncPipeline<QCPDataSource, QCPColorMapData>;

using QCPGraphPipeline = QCPAsyncPipeline<QCPDataSource, QCPDataSource>;

namespace qcp::algo { struct Histogram1D; }
using QCPHistogram1DPipeline = QCPAsyncPipeline<QCPDataSource, qcp::algo::Histogram1D>;
