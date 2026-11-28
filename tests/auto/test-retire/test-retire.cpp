#include "test-retire.h"

#include "../misuse-recorder.h"
#include "../retire-helper.h"
#include "retire.h"

#include <QEventLoop>
#include <QPointer>
#include <QTimer>

namespace
{
//! Records that its destructor ran, whichever moment Qt chooses for it.
class RetirementRecorder : public QObject
{
public:
    ~RetirementRecorder() override { ++destructions; }

    static int destructions;
};

int RetirementRecorder::destructions = 0;

//! Retires another object into the same plot while its own destructor runs.
class RetireOnDestruction : public QObject
{
public:
    RetireOnDestruction(QCustomPlot* plot, std::unique_ptr<QObject> next)
        : mPlot(plot), mNext(std::move(next))
    {
    }

    ~RetireOnDestruction() override
    {
        if (mNext)
            qcp::detail::retire(std::move(mNext), mPlot);
    }

private:
    QCustomPlot* mPlot;
    std::unique_ptr<QObject> mNext;
};
} // namespace

void TestRetire::cleanup()
{
    runDeferredDeletes();
    RetirementRecorder::destructions = 0;
}

void TestRetire::aRetiredObjectLivesUntilTheDeferredDelete()
{
    auto object = std::make_unique<RetirementRecorder>();
    const QPointer<RetirementRecorder> alive(object.get());

    qcp::detail::retire(std::move(object), nullptr);

    QVERIFY(!alive.isNull());
    QCOMPARE(RetirementRecorder::destructions, 0);
    runDeferredDeletes();
    QVERIFY(alive.isNull());
    QCOMPARE(RetirementRecorder::destructions, 1);
}

void TestRetire::aRetiredHandleReadsGoingAway()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    std::unique_ptr<QCPGraph> taken = plot.take(graph);
    QVERIFY(taken != nullptr);

    test_misuse::Scoped misuse;
    qcp::detail::retire(std::move(taken), &plot);

    QVERIFY(graph.state() == qcp::HandleState::GoingAway);
    QVERIFY(graph.read(nullptr, nullptr).live() == nullptr);
    QVERIFY(test_misuse::calls.empty());
}

void TestRetire::aRetiredObjectEmitsNothing()
{
    auto* object = new QObject;
    const QPointer<QObject> alive(object);
    QSignalSpy nameChanges(object, &QObject::objectNameChanged);
    QSignalSpy destroyed(object, &QObject::destroyed);

    qcp::detail::retire(std::unique_ptr<QObject>(object), nullptr);
    object->setObjectName(QStringLiteral("x"));

    QCOMPARE(nameChanges.count(), 0);
    QCOMPARE(destroyed.count(), 0);
    runDeferredDeletes();
    QVERIFY(alive.isNull());
    QCOMPARE(destroyed.count(), 1);
}

void TestRetire::processEventsInsideAnOperationDoesNotFreeWhatItUses()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    const QPointer<QObject> alive(graph.object());
    bool aliveInsideTheOperation = false;

    QEventLoop loop;
    QTimer::singleShot(0, &loop, [&] {
        const QCPEmissionScope scope(&plot);
        std::unique_ptr<QCPGraph> taken = plot.take(graph);
        qcp::detail::retire(std::move(taken), &plot);
        QCoreApplication::processEvents();
        aliveInsideTheOperation = !alive.isNull();
        loop.quit();
    });
    loop.exec();

    QVERIFY(aliveInsideTheOperation);
    runDeferredDeletes();
    QVERIFY(alive.isNull());
}

void TestRetire::plotDestructionDeletesPendingRetiredObjects()
{
    auto* plot = new QCustomPlot;
    const QCPHandle<QCPGraph> graph = plot->addGraph();
    const QPointer<QObject> alive(graph.object());
    QSignalSpy destroyed(alive.data(), &QObject::destroyed);

    qcp::detail::retire(plot->take(graph), plot);
    QVERIFY(!alive.isNull());

    delete plot;

    QVERIFY(alive.isNull());
    QCOMPARE(destroyed.count(), 1);
}

void TestRetire::theRetiredListHoldsOnlyWhatIsStillPending()
{
    QCustomPlot plot;
    for (int i = 0; i < 100; ++i)
    {
        const QCPHandle<QCPGraph> graph = plot.addGraph();
        qcp::detail::retire(plot.take(graph), &plot);
        runDeferredDeletes();
    }

    const QCPHandle<QCPGraph> pending = plot.addGraph();
    qcp::detail::retire(plot.take(pending), &plot);
    QCOMPARE(plot.retiredObjectCount(), 1);
}

void TestRetire::aRetiredDestructorMayRetireAnotherObject()
{
    auto* plot = new QCustomPlot;
    auto second = std::make_unique<QObject>();
    const QPointer<QObject> secondAlive(second.get());
    QSignalSpy secondDestroyed(second.get(), &QObject::destroyed);
    auto first = std::make_unique<RetireOnDestruction>(plot, std::move(second));
    const QPointer<QObject> firstAlive(first.get());
    QSignalSpy firstDestroyed(first.get(), &QObject::destroyed);

    qcp::detail::retire(std::move(first), plot);
    delete plot;

    QVERIFY(firstAlive.isNull());
    QVERIFY(secondAlive.isNull());
    QCOMPARE(firstDestroyed.count(), 1);
    QCOMPARE(secondDestroyed.count(), 1);
}
