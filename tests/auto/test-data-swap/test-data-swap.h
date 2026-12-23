#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestDataSwap : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void pendingCountsAsBusy();
    void requestsWithinWindowCommitOnce();
    void requestAfterWindowCommitsAgain();
    void swapWaitsForPanToSettle();
    void swapCapForcesCommitWhilePanning();

    void newDataIsSeenAtOnceByDefault();
    void rescaleAxesSeesNewDataAtOnce();
    void deferredSwapKeepsTheOldDataUntilCommit();
    void turningTheDeferredSwapOffAppliesThePendingData();
    void viewDataTwiceWhilePendingShowsTheLatest();
    void dataCommittedOncePerInstall();
    void dataCommittedAtTheSwap();
    void gettersReadTheDisplayedData();

    void multiGraphKeepsTranslationWhileDataPending();
    void multiGraphCommitsAfterWindow();
    void multiGraphFirstDataCommitsImmediately();
    void multiGraphLatestPendingWins();
    void multiGraphPendingWiderSourceDrawsSafely();
    void multiGraphSmallPendingIgnoresLateLargeJob();
    void multiGraphLateLargeJobDoesNotContaminateCommittedSmallSource();
    void anEditWhilePendingKeepsTheDisplayedGeometry();
    void streamingShowsEveryRow_data();
    void streamingShowsEveryRow();
    void aFeedOnAStagedSourceShowsEveryRow();
    void aStagedSourceBecomesReadyInAStream();
    void aReadyStagedSourceTakesAStream_data();
    void aReadyStagedSourceTakesAStream();
    void aStagedJobWithoutASummaryGivesWayToNewerRows();
    void aSlotOfAStagedEditMayDeleteTheGraph_data();
    void aSlotOfAStagedEditMayDeleteTheGraph();
    void anAppendWithNothingStagedStagesNothing();

    void noCommitNoReplot();
    void commitRemovingAPlottableStillCommitsTheOthers();


private:
    QCustomPlot* mPlot = nullptr;
};
