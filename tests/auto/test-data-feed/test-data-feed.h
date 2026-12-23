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
    void aLongQueueLetsTimersRun_data();
    void aLongQueueLetsTimersRun();
    void aSlowCallEndsTheTurn();
    void closingWhileAWorkerPushes();

    void aWorkerSetsAndAppends();
    void aStreamOfABigGraphStartsNoJob();
    void everyGraphFeedMethodReachesTheGraph_data();
    void everyGraphFeedMethodReachesTheGraph();
    void setDataCopiesARangeOnTheCallingThread();
    void aQueuedQVectorIsNotTheWorkersBuffer_data();
    void aQueuedQVectorIsNotTheWorkersBuffer();
    void setDataMovesAnRvalueContainer();
    void aViewKeepsItsBufferThroughTheQueue();
    void removalDeletionAndPlotDeletionDisconnect_data();
    void removalDeletionAndPlotDeletionDisconnect();
    void aRemovedGraphGivesAClosedFeed_data();
    void aRemovedGraphGivesAClosedFeed();
    void aTakenGraphKeepsItsFeed();
    void aSlotRemovingTheGraphStopsTheDrain_data();
    void aSlotRemovingTheGraphStopsTheDrain();
    void aGraphLeavingInANestedLoopStopsTheDrain_data();
    void aGraphLeavingInANestedLoopStopsTheDrain();
    void refusedDataIsReportedOnThePlotThread();
    void aCallRunInANestedLoopIsNamedItself();
    void aDefaultFeedReportsMisuse();
    void aBurstRepaintsOnce();
    void aDirectAppendStillRepaintsAtOnce();
    void aSlotsOwnEditDuringAFeedCallReachesTheScreen();
    void aWaterfallTakesAFeed();
    void aGraphRemovedWhileItIsFed();

    void aWorkerFeedsAHistogram();
    void everyHistogramFeedMethodReachesIt_data();
    void everyHistogramFeedMethodReachesIt();
    void aHistogramFeedCopiesARangeOnTheCallingThread();
    void aQVectorQueuedForAHistogramIsNotTheWorkersBuffer_data();
    void aQVectorQueuedForAHistogramIsNotTheWorkersBuffer();
    void aHistogramFeedMovesAnRvalueContainer();
    void aHistogramViewKeepsItsBufferThroughTheQueue_data();
    void aHistogramViewKeepsItsBufferThroughTheQueue();
    void aRemovedHistogramDisconnects_data();
    void aRemovedHistogramDisconnects();
    void aDeletedHistogramClosesItsFeedBeforeItsData();
    void aBurstOnAHistogramRepaintsAFewTimes();
    void aBusySlotMayMakeTheHistogramLeave_data();
    void aBusySlotMayMakeTheHistogramLeave();
    void aTakenHistogramKeepsItsFeed();
    void aRefusedHistogramViewIsNamedAfterTheFeed();
    void aHistogramFeedIsTakenOnThePlotThread();
};
