#pragma once
#include "../teardown.h"

#include <QObject>
#include <QThreadPool>
#include <QMutex>
#include <QWaitCondition>
#include <QRunnable>
#include <atomic>
#include <functional>
#include <deque>

class QCP_LIB_DECL QCPPipelineScheduler : public QObject, public QCPTeardown
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPipelineScheduler)

public:
    enum class Priority { Fast, Heavy };
    Q_ENUM(Priority)

    explicit QCPPipelineScheduler(QObject* parent = nullptr);
    //! Runs jobs on \a pool, which other schedulers may share; it must outlive this one.
    explicit QCPPipelineScheduler(QThreadPool* pool, QObject* parent = nullptr);
    ~QCPPipelineScheduler() override;

    //! The process-wide pool every scheduler shares; built on first use and never deleted.
    [[nodiscard]] static QThreadPool* sharedPool();
    //! The pool every plot shares in the browser, its threads started at once (see the .cpp).
    [[nodiscard]] static QThreadPool* browserPool();

    void submit(Priority priority, std::function<void()> work);

    //! A number no other scheduler of this process gets. A new scheduler may take a dead one's
    //! address, never its number.
    [[nodiscard]] quint64 serial() const { return mSerial; }

private:
    void scheduleNext();
    void scheduleNextLocked();

    static inline std::atomic<quint64> sLastSerial { 0 };
    const quint64 mSerial = ++sLastSerial;
    QThreadPool* mPool;
    QMutex mMutex;
    QWaitCondition mIdle;
    std::deque<std::function<void()>> mFastQueue;
    std::deque<std::function<void()>> mHeavyQueue;
    int mRunning = 0;
};
