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

    void updatesMatchAPlainLoop_data();
    void updatesMatchAPlainLoop();
    void mergesWhenThereAreTooManySlots_data();
    void mergesWhenThereAreTooManySlots();
    void aMergeAfterAnOddNumberOfSlotsLeft_data();
    void aMergeAfterAnOddNumberOfSlotsLeft();
    void aRemovalInsideTheFirstSlot_data();
    void aRemovalInsideTheFirstSlot();
    void anAppendRaisesTheRatioOfTheOldLastRow();
    void aGapRatioThatGoesDownAfterARemoval();
    void aWindowThatEmptiesAndFillsAgain();
    void rowsAddedAndRemovedSinceTheSummary();
    void oneRowAtATime();
    void aNaNSlotThatGetsAValue();
    void rowNumbersStayWhenRowsLeave();
    void aFrontRemovalMovesNoSlot();
    void aWindowAllocatesNothing();
    void anAddedEntryIsZero_data();
    void anAddedEntryIsZero();
    void aSlotArrayBehavesLikeAVector();
    void anUpdateMovesNoArray_data();
    void anUpdateMovesNoArray();
    void valuesToReadIsWhatAnUpdateReads_data();
    void valuesToReadIsWhatAnUpdateReads();
    void theValueRangeIsThatOfAllRows_data();
    void theValueRangeIsThatOfAllRows();
    void theValueRangeReadsFewRows();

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
