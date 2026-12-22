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
#include <optional>
#include <type_traits>
#include "pipeline-scheduler.h"

class QCPAxis;
class QCPAxisRect;

struct ViewportParams {
    QCPRange keyRange;
    QCPRange valueRange;
    int plotWidthPx = 0;
    int plotHeightPx = 0;
    QCPScale keyScale = QCPScale();
    QCPScale valueScale = QCPScale();

    bool operator==(const ViewportParams&) const = default;
    [[nodiscard]] static ViewportParams fromAxes(const QCPAxis* keyAxis, const QCPAxis* valueAxis);
};

enum class TransformKind { ViewportIndependent, ViewportDependent };

class QCPAsyncPipelineBase : public QObject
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
    //! A transform ready to run, with the source it reads.
    struct Job
    {
        std::function<void()> run;
        const void* source = nullptr;

        explicit operator bool() const { return bool(run); }
    };

    virtual Job makeJob(const ViewportParams& vp, std::any cache, uint64_t generation) = 0;
    virtual void applyResult(uint64_t generation, std::any result) = 0;
    void deliverResult(uint64_t generation, std::any cache, std::any result);

    QCPPipelineScheduler* mScheduler;
    TransformKind mKind = TransformKind::ViewportIndependent;
    //! Of the scheduler last given: it tells a dead one from a new one at the same address.
    quint64 mSchedulerSerial = 0;
    std::atomic<uint64_t> mGeneration{0};
    uint64_t mDisplayedGeneration = 0;

    mutable QMutex mMutex;
    std::any mCache;
    Job mPending;  // pre-baked job for data changes
    // Whether the jobs wait for a scheduler instead of running in step with the caller.
    bool mDeferJobs;
    //! Set by retire(): no new job is submitted, and a result that lands is a no-op.
    bool mRetired = false;
    // Submitted while they wait: kept until one arrives (setScheduler).
    Job mDeferredJob;
    QCPPipelineScheduler::Priority mDeferredPriority = QCPPipelineScheduler::Heavy;
    bool mPendingViewport = false;   // deferred viewport job: created at dispatch with restored cache
    QCPPipelineScheduler::Priority mPendingPriority = QCPPipelineScheduler::Heavy;
    uint64_t mRunningGeneration = 0;
    bool mJobRunning = false;
    //! The source of the job handed to the scheduler, from just before it may start until its
    //! result lands. At most one job is out at a time. Only compared, never read through.
    const void* mReadSource = nullptr;

    [[nodiscard]] bool isReadingSource(const void* source) const;
    void submit(QCPPipelineScheduler::Priority priority, Job job);
    //! Hands the job to the scheduler, or runs it here when there is none.
    void launch(QCPPipelineScheduler* scheduler, QCPPipelineScheduler::Priority priority, Job job);
    //! A scheduler died with the job still in its queue: the newest request starts again.
    void restartDroppedJob(quint64 schedulerSerial);
    [[nodiscard]] bool claimDisplayedGeneration(uint64_t generation);
    //! The new busy state if it differs from the last one emitted; call without the lock held.
    [[nodiscard]] std::optional<bool> claimBusyEdge();
    void emitBusyIfNeeded(QMutexLocker<QMutex>& lock);
    void startJob(QMutexLocker<QMutex>& lock, QCPPipelineScheduler::Priority priority, Job job);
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
class QCPColorMapData;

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
    // parameter (QCPColorMap2::setGapThreshold does this) — since makeJob()
    // reads mTransform to build each job's closure, and that closure keeps
    // its own copy; already-dispatched jobs are unaffected by a later call.
    void setTransform(TransformKind kind, TransformFn fn)
    {
        mKind = kind;
        mTransform = std::move(fn);
    }

    void setSource(std::shared_ptr<const In> source)
    {
        {
            QMutexLocker lock(&mMutex);
            mSource = std::move(source);
        }
        if (mTransform)
            onDataChanged();
    }

    //! Whether a job that has started, or can start at any moment on another thread, reads \a source:
    //! its rows must not be edited. A job that waits behind the running one, or for a scheduler,
    //! starts on this pipeline's thread, so it does not count. Not the same as isBusy(): a job whose
    //! result nobody wants any more (see retire()) still reads.
    [[nodiscard]] bool isReading(const In* source) const { return isReadingSource(source); }

    //! The viewport \ref result was made for. The latest job asked for (\ref lastViewport) may
    //! still be running: until it lands, the result is the one of an earlier viewport.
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

    // Run the transform synchronously (blocking) and store the result.
    // Use this during export (savePdf/toPixmap) where the event loop is not running.
    // Results of jobs started for older requests are dropped when they land (no finished()).
    [[nodiscard]] bool runSynchronously(const ViewportParams& vp)
    {
        QMutexLocker lock(&mMutex);
        if (!mSource || !mTransform) return false;
        auto source = mSource;
        auto transform = mTransform;
        auto cache = std::move(mCache);
        mLastViewport = vp;
        lock.unlock();

        auto out = transform(*source, vp, cache);

        lock.relock();
        mCache = std::move(cache);
        lock.unlock();

        if (!out) return false;
        lock.relock();
        mResult = std::move(out);
        mResultViewport = vp;
        // Made from the latest source and request: a job started for an older request must not
        // replace it when it lands. A job of the latest request still may: it is the one made
        // for the screen, when this run was for an export of another size.
        const uint64_t latest = mGeneration.load();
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
    Job makeJob(const ViewportParams& vp, std::any cache, uint64_t generation) override
    {
        if (!mSource || !mTransform) return {};

        auto source = mSource; // shared_ptr copy — keeps source alive for the job
        auto transform = mTransform;
        auto guard = mDestroyGuard;
        auto* self = this;

        auto run = [source, transform, vp, cache = std::move(cache),
                    generation, guard, self]() mutable {
            auto result = transform(*source, vp, cache);

            // Held across check + invoke: the destructor takes the same mutex
            // before flipping `destroyed`, so `self` cannot die in between.
            // Once invokeMethod has posted, Qt purges the pending metacall if
            // the receiver is deleted before delivery.
            QMutexLocker lock(&guard->mutex);
            if (guard->destroyed) return;

            QMetaObject::invokeMethod(self, [self, result = std::move(result),
                                              cache = std::move(cache), generation, vp]() mutable {
                self->deliverResult(generation, std::move(cache),
                                    std::any(Delivery {std::move(result), vp}));
            }, Qt::QueuedConnection);
        };
        return {std::move(run), mSource.get()};
    }

    void applyResult(uint64_t, std::any result) override
    {
        if (auto* delivery = std::any_cast<Delivery>(&result))
            if (delivery->result)
            {
                QMutexLocker lock(&mMutex);
                mResult = std::move(delivery->result);
                mResultViewport = delivery->viewport;
            }
    }

private:
    struct Delivery
    {
        std::shared_ptr<Out> result;
        ViewportParams viewport;
    };

    std::shared_ptr<const In> mSource;
    TransformFn mTransform;
    std::shared_ptr<Out> mResult;
    ViewportParams mResultViewport;
};

using QCPColormapPipeline = QCPAsyncPipeline<QCPDataSource2D, QCPColorMapData>;
using QCPHistogramPipeline = QCPAsyncPipeline<QCPDataSource, QCPColorMapData>;

class QCPMultiDataSource;
using QCPGraphPipeline = QCPAsyncPipeline<QCPMultiDataSource, QCPMultiDataSource>;

namespace qcp::algo { struct Histogram1D; }
using QCPHistogram1DPipeline = QCPAsyncPipeline<QCPMultiDataSource, qcp::algo::Histogram1D>;
