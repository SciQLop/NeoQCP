#include "async-pipeline.h"
#include "growable-multi-datasource.h"
#include "pipeline-scheduler.h"
#include "../Profiling.hpp"
#include "../axis/axis.h"
#include <QPointer>
#include <utility>
#include "../layoutelements/layoutelement-axisrect.h"

ViewportParams ViewportParams::fromAxes(const QCPAxis* keyAxis, const QCPAxis* valueAxis)
{
    ViewportParams vp;
    vp.keyRange = keyAxis->range();
    vp.valueRange = valueAxis->range();
    QCPAxisRect* axisRect = keyAxis->axisRect();
    vp.plotWidthPx = axisRect ? axisRect->width() : 800;
    vp.plotHeightPx = axisRect ? axisRect->height() : 600;
    vp.keyScale = keyAxis->scale();
    vp.valueScale = valueAxis->scale();
    return vp;
}

std::shared_ptr<const QCPMultiDataSource>
qcp::detail::sourceForJob(const std::shared_ptr<const QCPMultiDataSource>& source)
{
    if (const auto* growable = dynamic_cast<const QCPGrowableMultiDataSource*>(source.get()))
        return growable->snapshot();
    return source;
}

// Travels with a submitted job and tells the pipeline when the job is destroyed without having
// started. That happens to a graph taken from its plot: the plot's scheduler drops its queue when
// it dies, and the graph would wait for that job forever. A job that started and threw is not
// restarted, it would throw again.
class QCPAsyncPipelineBase::DropNotice
{
public:
    DropNotice(QCPAsyncPipelineBase* pipeline, std::shared_ptr<DestroyGuard> guard,
               quint64 schedulerSerial)
        : mPipeline(pipeline), mGuard(std::move(guard)), mSchedulerSerial(schedulerSerial) {}
    Q_DISABLE_COPY_MOVE(DropNotice)

    ~DropNotice()
    {
        if (mStarted)
            return;
        QMutexLocker lock(&mGuard->mutex); // as a job does to deliver, see makeJob()
        if (!mGuard->destroyed)
            QMetaObject::invokeMethod(mPipeline, [pipeline = mPipeline, serial = mSchedulerSerial]
                                      { pipeline->restartDroppedJob(serial); },
                                      Qt::QueuedConnection);
    }

    void jobStarts() { mStarted = true; }

private:
    QCPAsyncPipelineBase* mPipeline;
    std::shared_ptr<DestroyGuard> mGuard;
    quint64 mSchedulerSerial; // of the scheduler the job was submitted to
    bool mStarted = false;
};

QCPAsyncPipelineBase::QCPAsyncPipelineBase(QCPPipelineScheduler* scheduler,
                                             QObject* parent)
    : QObject(parent)
    , mScheduler(scheduler)
    , mSchedulerSerial(scheduler ? scheduler->serial() : 0)
    , mDeferJobs(scheduler == nullptr)
    , mDestroyGuard(std::make_shared<DestroyGuard>())
{
}

QCPAsyncPipelineBase::~QCPAsyncPipelineBase()
{
    // Taken under the guard mutex so no job sits between its destroyed-check
    // and its invokeMethod on this object (see makeJob).
    QMutexLocker lock(&mDestroyGuard->mutex);
    mDestroyGuard->destroyed = true;
}

bool QCPAsyncPipelineBase::isBusy() const
{
    QMutexLocker lock(&mMutex);
    return mGeneration.load() > mDisplayedGeneration;
}

void QCPAsyncPipelineBase::emitBusyIfNeeded(QMutexLocker<QMutex>& lock)
{
    const bool shouldEmitBusy = !mWasBusy;
    if (shouldEmitBusy)
        mWasBusy = true;
    lock.unlock();
    // Last, and callers return at once: a slot may delete the owner and this pipeline. No plot to
    // deliver through, and a worker thread can reach this.
    if (shouldEmitBusy)
        Q_EMIT busyChanged(true);
}

void QCPAsyncPipelineBase::setScheduler(QCPPipelineScheduler* scheduler)
{
    // The transform the plottable asked for while it was outside a plot: it starts now, on the pool
    // when there is one, on this thread when the caller explicitly runs without one.
    Job job;
    QCPPipelineScheduler::Priority priority = QCPPipelineScheduler::Heavy;
    {
        QMutexLocker lock(&mMutex);
        if (mRetired)
            return;
        mSchedulerSerial = scheduler ? scheduler->serial() : 0;
        if (mScheduler == scheduler && !mDeferJobs)
            return;
        mScheduler = scheduler;
        mDeferJobs = false;
        job = std::exchange(mDeferredJob, {});
        if (!job)
            return;
        priority = mDeferredPriority;
    }
    launch(scheduler, priority, std::move(job));
}

void QCPAsyncPipelineBase::deferJobs()
{
    QMutexLocker lock(&mMutex);
    mScheduler = nullptr;
    mDeferJobs = true;
}

void QCPAsyncPipelineBase::retire()
{
    QMutexLocker lock(&mMutex);
    mRetired = true;
    mDeferredJob = {};
    mPending = {};
    mPendingViewport = false;
    // No result is coming for the newest generation, so isBusy() must not wait for one.
    mDisplayedGeneration = mGeneration.load();
}

bool QCPAsyncPipelineBase::waitsForScheduler() const
{
    QMutexLocker lock(&mMutex);
    return bool(mDeferredJob);
}

void QCPAsyncPipelineBase::launch(QCPPipelineScheduler* scheduler,
                                  QCPPipelineScheduler::Priority priority, Job job)
{
    if (!scheduler)
    {
        job();
        return;
    }
    scheduler->submit(priority, [notice = std::make_shared<DropNotice>(this, mDestroyGuard, scheduler->serial()),
                                 run = std::move(job)] {
        notice->jobStarts();
        run();
    });
}

void QCPAsyncPipelineBase::runOnPool(std::function<void()> work, std::function<void()> done)
{
    QCPPipelineScheduler::sharedPool()->start(
        [this, guard = mDestroyGuard, work = std::move(work), done = std::move(done)]() mutable
        {
            try { work(); } catch (...) { } // as the scheduler does with a job
            QMutexLocker lock(&guard->mutex); // as a job does to deliver, see makeJob()
            if (!guard->destroyed)
                QMetaObject::invokeMethod(this, std::move(done), Qt::QueuedConnection);
        });
}

void QCPAsyncPipelineBase::restartDroppedJob(quint64 schedulerSerial)
{
    QMutexLocker lock(&mMutex);
    if (mRetired)
        return;
    // Only a dying scheduler drops a job that has not started. Still bound to it: the request
    // waits for the next setScheduler().
    if (schedulerSerial == mSchedulerSerial)
    {
        mScheduler = nullptr;
        mDeferJobs = true;
    }
    // The dropped job took the cache with it, and the newest request covers the ones waiting.
    mPending = {};
    mPendingViewport = false;
    const uint64_t latest = mGeneration.load();
    Job job = latest > mDisplayedGeneration ? makeJob(mLastViewport, std::any{}, latest) : Job{};
    if (!job)
    {
        mJobRunning = false;
        settleIdle(lock, latest);
        return;
    }
    lock.unlock();
    submit(QCPPipelineScheduler::Heavy, std::move(job));
}

// A busyChanged slot may delete the plottable that owns this pipeline, so the job is handed to
// the scheduler first and the signal comes last.
void QCPAsyncPipelineBase::submit(QCPPipelineScheduler::Priority priority, Job job)
{
    QCPPipelineScheduler* scheduler = nullptr;
    {
        QMutexLocker lock(&mMutex);
        if (mRetired)
            return;
        scheduler = mScheduler;
        if (!scheduler && mDeferJobs)
        {
            // Outside a plot (built, not placed yet, or taken): running the job here would make
            // a data constructor block the caller for a whole L1 pass over a large source.
            // mJobRunning stays true, and a change that comes meanwhile replaces this job (see
            // onDataChanged), so only the newest transform runs when the plottable joins a plot.
            mDeferredJob = std::move(job);
            mDeferredPriority = priority;
            return;
        }
    }
    launch(scheduler, priority, std::move(job));
}

void QCPAsyncPipelineBase::startJob(QMutexLocker<QMutex>& lock,
                                    QCPPipelineScheduler::Priority priority, Job job)
{
    mJobRunning = true;
    const bool becameBusy = !std::exchange(mWasBusy, true);
    lock.unlock();
    submit(priority, std::move(job));
    // Last, and callers return at once: a slot may delete the owner and this pipeline. No plot to
    // deliver through, and a worker thread can reach this.
    if (becameBusy)
        Q_EMIT busyChanged(true);
}

void QCPAsyncPipelineBase::onDataChanged()
{
    PROFILE_HERE_N("Pipeline::onDataChanged");
    // Bumped under the lock: a result landing in between would count this generation as shown.
    QMutexLocker lock(&mMutex);
    if (mRetired)
        return;
    uint64_t gen = ++mGeneration;
    mCache = std::any{};

    if (mJobRunning && mDeferredJob)
    {
        // Nothing runs yet: the job waits for a plot. The newest data replaces it, and anything
        // queued behind it, so arrival runs one transform, not one per change.
        mDeferredJob = makeJob(mLastViewport, std::any{}, gen);
        mDeferredPriority = QCPPipelineScheduler::Heavy;
        mPending = {};
        mPendingViewport = false;
        if (!mDeferredJob)
        {
            mJobRunning = false;
            settleIdle(lock, gen);
            return;
        }
    }
    else if (mJobRunning)
    {
        mPending = makeJob(mLastViewport, std::any{}, gen);
        mPendingViewport = false;
        mPendingPriority = QCPPipelineScheduler::Heavy;
    }
    else
    {
        auto job = makeJob(mLastViewport, std::any{}, gen);
        if (!job)
        {
            settleIdle(lock, gen);
            return;
        }
        startJob(lock, QCPPipelineScheduler::Heavy, std::move(job));
        return;
    }

    emitBusyIfNeeded(lock);
}

bool QCPAsyncPipelineBase::claimDisplayedGeneration(uint64_t generation)
{
    QMutexLocker lock(&mMutex);
    if (generation <= mDisplayedGeneration)
        return false;
    mDisplayedGeneration = generation;
    return true;
}

std::optional<bool> QCPAsyncPipelineBase::claimBusyEdge()
{
    QMutexLocker lock(&mMutex);
    const bool busy = mGeneration.load() > mDisplayedGeneration;
    if (busy == mWasBusy)
        return std::nullopt;
    mWasBusy = busy;
    return busy;
}

void QCPAsyncPipelineBase::supersedeEarlierJobs()
{
    QMutexLocker lock(&mMutex);
    mDisplayedGeneration = ++mGeneration;
}

void QCPAsyncPipelineBase::settleIdle(QMutexLocker<QMutex>& lock, uint64_t gen)
{
    // No job is running or pending for `gen` (there was nothing to build one
    // for, e.g. the source was cleared) — resync mDisplayedGeneration so
    // isBusy() doesn't stay stuck true forever waiting for a result that will
    // never arrive.
    mDisplayedGeneration = gen;
    const bool shouldEmitIdle = mWasBusy;
    mWasBusy = false;
    lock.unlock();
    // Last, and callers return at once: a slot may delete the owner and this pipeline. No plot to
    // deliver through, and a worker thread can reach this.
    if (shouldEmitIdle)
        Q_EMIT busyChanged(false);
}

void QCPAsyncPipelineBase::onViewportChanged(const ViewportParams& vp)
{
    PROFILE_HERE_N("Pipeline::onViewportChanged");
    if (mKind == TransformKind::ViewportIndependent)
    {
        QMutexLocker lock(&mMutex);
        if (mRetired)
            return;
        mLastViewport = vp;
        return;
    }

    QMutexLocker lock(&mMutex);
    if (mRetired)
        return;
    uint64_t gen = ++mGeneration;
    mLastViewport = vp;

    if (mJobRunning && mDeferredJob)
    {
        // The waiting job has not started either: the newest viewport replaces it, with the cache
        // it left untouched.
        mDeferredJob = makeJob(vp, std::move(mCache), gen);
        mDeferredPriority = QCPPipelineScheduler::Fast;
        mPending = {};
        mPendingViewport = false;
        if (!mDeferredJob)
        {
            mJobRunning = false;
            settleIdle(lock, gen);
            return;
        }
    }
    else if (mJobRunning)
    {
        mPendingViewport = true;
        mPendingPriority = QCPPipelineScheduler::Fast;
    }
    else
    {
        auto cache = std::move(mCache);
        auto job = makeJob(vp, std::move(cache), gen);
        if (!job)
        {
            settleIdle(lock, gen);
            return;
        }
        startJob(lock, QCPPipelineScheduler::Fast, std::move(job));
        return;
    }

    emitBusyIfNeeded(lock);
}

void QCPAsyncPipelineBase::deliverResult(uint64_t generation, std::any cache, std::any result)
{
    PROFILE_HERE_N("Pipeline::deliverResult");
    // No destroyed-check needed: this only runs as a queued metacall on a live
    // object (Qt purges pending metacalls when the receiver is deleted).
    QMutexLocker lock(&mMutex);
    // The shared landing point of every pipeline: a retired owner's job changes nothing, emits
    // nothing and asks for no repaint (QCPTeardown::retireParts).
    if (mRetired)
        return;
    mCache = std::move(cache);

    bool idle = false;

    if (mPending || mPendingViewport)
    {
        auto priority = mPendingPriority;
        mRunningGeneration = mGeneration.load();

        Job job;
        if (mPending)
        {
            // Data change: pre-baked job (cache was cleared)
            job = std::exchange(mPending, {});
        }
        else
        {
            // Viewport change: create job now with the restored cache
            mPendingViewport = false;
            auto jobCache = std::move(mCache);
            job = makeJob(mLastViewport, std::move(jobCache), mRunningGeneration);
        }

        if (!job)
        {
            mJobRunning = false;
            mPendingViewport = false;
            idle = true;
            lock.unlock();
        }
        else
        {
            lock.unlock();
            submit(priority, std::move(job));
        }
    }
    else
    {
        mJobRunning = false;
        idle = true;
        lock.unlock();
    }

    if (claimDisplayedGeneration(generation))
    {
        applyResult(generation, std::move(result));
        // A finished() slot may delete the plottable, and this pipeline with it. No plot to deliver
        // through, and a worker thread can reach this.
        const QPointer<QCPAsyncPipelineBase> alive(this);
        Q_EMIT finished(generation);
        if (!alive)
            return;
    }

    if (idle)
    {
        // Nothing is running or pending: catch mDisplayedGeneration up to the
        // latest bumped generation. Without this, a data/viewport change that
        // built an empty pending job (e.g. source cleared while this job was
        // in flight) leaves its newer generation stranded — isBusy() would
        // report true forever since no further result will ever arrive for it.
        // A finished() receiver may have started a job meanwhile (QCPHistogram
        // re-bins a result narrower than its edges): that one is not stranded.
        QMutexLocker relock(&mMutex);
        const uint64_t latest = mGeneration.load();
        if (!mJobRunning && latest > mDisplayedGeneration)
            mDisplayedGeneration = latest;
    }

    const auto busyEdge = claimBusyEdge();
    // Last: a slot may delete the owner and this pipeline. No plot to deliver through.
    if (busyEdge)
        Q_EMIT busyChanged(*busyEdge);
}
