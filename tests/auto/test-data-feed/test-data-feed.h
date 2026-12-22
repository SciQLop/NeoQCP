#pragma once
#include <QtTest/QtTest>

class TestDataFeed : public QObject
{
    Q_OBJECT
private slots:
    void callsRunInOrderOnTheGuiThread();
    void nothingRunsBeforeTheEventLoopTurns();
    void aClosedChannelDropsEverything();
    void closingFromInsideADrain_data();
    void closingFromInsideADrain();
    void payloadsDieOutsideTheLock();
    void smallCallsAreNotCopiedUnderTheLock();
    void anEmptyCallIsDropped();
    void aNestedLoopKeepsTheOrder();
    void callsPushedAfterANestedLoopWaitForTheNextTurn();
    void aNestedLoopRunsTheCallsAlreadyQueued();
    void aBusyWorkerDoesNotStarveTheEventLoop();
    void closingWhileAWorkerPushes();
};
