#pragma once
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <exception>
#include <memory>
#include <mutex>
#include <utility>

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
    // Never deleted: nobody waits for a room copy, which may start its tasks while the program ends.
    static QThreadPool* const pool = [] {
        auto* made = new QThreadPool;
        made->setMaxThreadCount(innerThreadCount());
        made->setExpiryTimeout(30000);
        return made;
    }();
    return *pool;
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
        innerPool().start(joined(std::forward<F>(task)));
        ++mStarted;
    }

    //! False, and nothing starts, when no thread of the pool is free now.
    template <typename F>
    [[nodiscard]] bool tryStart(F&& task)
    {
        const bool isStarted = innerPool().tryStart(joined(std::forward<F>(task)));
        mStarted += isStarted ? 1 : 0;
        return isStarted;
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

    template <typename F>
    [[nodiscard]] auto joined(F&& task) const
    {
        return [task = std::forward<F>(task), shared = mShared]() mutable {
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
        };
    }

    void waitForAll()
    {
        if (mStarted > 0)
            mShared->done.acquire(std::exchange(mStarted, 0));
    }

    std::shared_ptr<Shared> mShared = std::make_shared<Shared>();
    int mStarted = 0;
};

//! Runs body(begin, end) on \a chunks parts of [0, count): one here, the others on innerPool().
template <typename Body>
void forEachChunk(int count, int chunks, const Body& body)
{
    const int perChunk = count / chunks;
    QCPPoolJoin join;
    for (int i = 0; i < chunks - 1; ++i)
        join.start([&body, begin = i * perChunk, end = (i + 1) * perChunk] { body(begin, end); });
    body((chunks - 1) * perChunk, count);
    join.wait();
}

} // namespace qcp::algo
