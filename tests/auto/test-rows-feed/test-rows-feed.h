#pragma once
#include <QtTest/QtTest>

//! The worker-thread feeds of the row plottables, the error bars, the histogram and the intervals.
class TestRowsFeed : public QObject
{
    Q_OBJECT
private slots:
    void everyCallReachesThePlottable_data();
    void everyCallReachesThePlottable();
    void theArraysAreCopiedBeforeTheCallReturns();
    void aViewKeepsItsArraysThroughTheQueue();
    void aRemovedPlottableDisconnects_data();
    void aRemovedPlottableDisconnects();
    void aKeeperThatRunsTheEventLoopFeedsNoDyingPlottable();
    void refusedDataIsReportedOnThePlotThread();
    void aDefaultFeedReportsMisuse();
    void aUsersRowTypeHasAFeed();
    void invalidIntervalsThrowOnTheCallingThread();
    void addingARowWithAnIdAlreadyPresentReportsMisuseOnThePlotThread();
    void intervalDataCallsReachThePlottable();
};
