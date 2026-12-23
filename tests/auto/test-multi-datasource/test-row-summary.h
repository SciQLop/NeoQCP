#pragma once
#include <QtTest/QtTest>

// The summary a big graph is drawn from, and the bins of a view made from it, against plain loops
// over the rows.
class TestRowSummary : public QObject
{
    Q_OBJECT
private slots:
    void slotSizeFollowsTheRowCount_data();
    void slotSizeFollowsTheRowCount();
    void summaryMatchesAPlainLoop_data();
    void summaryMatchesAPlainLoop();
    void floatRowsGiveTheSummaryOfDoubleOnes();
    void anUnchangedSourceKeepsItsSummary();

    void viewMatchesAPlainLoop_data();
    void viewMatchesAPlainLoop();
    void aViewReadsFewRawRows_data();
    void aViewReadsFewRawRows();
    void aColumnWithoutValuesBreaksItsOwnLine_data();
    void aColumnWithoutValuesBreaksItsOwnLine();
    void aLineReachesTheEdgesOfTheView_data();
    void aLineReachesTheEdgesOfTheView();
    void aRowOutsideTheViewLeavesTheThinningAlone_data();
    void aRowOutsideTheViewLeavesTheThinningAlone();
    void aViewWithoutRowsShowsTheRowsAroundIt_data();
    void aViewWithoutRowsShowsTheRowsAroundIt();
    void aSourceThatShrankIsNotReadPastItsEnd();
    void viewRowsAreCountedFromTheFirstPresentRow();
    void aBinCountsEverySlotInIt();
    void theFirstOfEqualRowsIsShown();
};
