#pragma once
#include "../teardown.h"

#include <QObject>
#include <QThreadPool>
#include <QMutex>
#include <QWaitCondition>
#include <QRunnable>
#include <functional>
#include <deque>

class QCPPipelineScheduler : public QObject, public QCPTeardown
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPipelineScheduler)

public:
    enum Priority { Fast, Heavy };
    Q_ENUM(Priority)

    explicit QCPPipelineScheduler(int maxThreads = 0, QObject* parent = nullptr);
    //! Runs jobs on \a pool, which other schedulers may share; it must outlive this one.
    explicit QCPPipelineScheduler(QThreadPool* pool, int maxThreads = 0, QObject* parent = nullptr);
    ~QCPPipelineScheduler() override;

    //! The pool every plot shares in the browser, its threads started at once (see the .cpp).
    [[nodiscard]] static QThreadPool* browserPool();

    void submit(Priority priority, std::function<void()> work);
    void setMaxThreads(int count);
    [[nodiscard]] int maxThreads() const;

private:
    void scheduleNext();
    void scheduleNextLocked();

    QThreadPool mOwnPool;
    QThreadPool* mPool;
    int mMaxThreads;
    QMutex mMutex;
    QWaitCondition mIdle;
    std::deque<std::function<void()>> mFastQueue;
    std::deque<std::function<void()>> mHeavyQueue;
    int mRunning = 0;
};
