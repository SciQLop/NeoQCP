#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestMultiColumnSource : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void soaOwningVector();
    void soaViewSpan();
    void soaColumnCount();
    void soaKeyAccess();
    void soaValueAccess();
    void soaFindBeginEnd();
    void soaKeyRange();
    void soaValueRangePerColumn();
    void soaValueRangeWithKeyRestriction();
    void soaLinesInData();
    void soaThinnedLinesKeepAFewPoints();
    void soaEmpty();
    void soaMixedTypes();

    // NaN gap handling
    void linesInDataNanProducesNanNotZero();
    void adaptiveSamplingNanDoesNotPoisonMinMax();
    void adaptiveSamplingInteriorNaNNoSpuriousBreaks();

    // Key-space gap detection
    void linesInDataBreaksAtKeyGaps();
    void resampledLinesInDataBreaksAtKeyGaps();
    void adaptiveSamplingBreaksAtKeyGaps();
    void adaptiveSamplingFollowsFallingData();
    void adaptiveSamplingBreaksAtNaNRuns();
    void gapsBeforeMatchesTheLineBreaks();
    void gapsBeforeOffByZeroThreshold();
    void gapsBeforeRowMajor();
    void resampledGapsBeforeBreaksAtNaNBinsAndThresholdGaps();
    void gapsBeforeEqualsTheLineBreaksOfEverySource();
    void aGapDoesNotDependOnTheRowsAskedFor_data();
    void aGapDoesNotDependOnTheRowsAskedFor();

    // Row-major data source
    void rowMajorValueAt();
    void rowMajorWithPadding();
    void rowMajorLinesInData();
    void rowMajorExposesTypedRawColumns();
    void soaFloatExposesTypedRawColumn();
    void integerColumnHasNoRawColumn();

    // Shape validation (degrade to empty, never UB/abort)
    void soaMismatchedColumnDegradesToEmpty();
    void rowMajorInvalidShapeDegradesToEmpty();
    void rowMajorRefusesNegativeShape();
    void graphViewRowMajorDataRefusesNegativeShape();
    void sizesAreQsizetype();
    void aSourceLargerThanIntMax();

    // resampleL2Multi correctness
    void l2MultiBasicMinMax();
    void l2MultiNanSkipped();
    void l2MultiMultiColumnConsistency();
    void l2MultiSparseReturnNull();
    void l2MultiEmptyInput();
    void genericLinesInDataHonoursGapThreshold();
    void aSnapshotKeepsTheGapThreshold();
    void aSnapshotIsFree();
    void aSnapshotNeverChanges_data();
    void aSnapshotNeverChanges();
    void aTailCutThenAnAppendLeavesTheSnapshotAlone();
    void twoSnapshotsOfOneSource();
    void anAppendAfterARemovalOfAllRowsLeavesTheSnapshotAlone();
    void aRowOfTheSourceItselfIsInserted();
    void rowsOfTheSourceItselfAreAppended();
    void aFrontRemovalMovesNoRow();
    void editsReportWhatTheyDid();
    void setDataKeepsTheCallersVector();
    void gapsFollowEveryEdit();
    void equalKeysKeepTheirOrder();
    void blocksMergeLikeAPlainMerge_data();
    void blocksMergeLikeAPlainMerge();
    void aBlockWronglySaidToBeSortedLosesNoRow();
    void aRoomCopyTakesTheRowsAddedMeanwhile();
    void aRoomCopyOfOtherRowsIsRefused_data();
    void aRoomCopyOfOtherRowsIsRefused();
    void aRoomCopyOfAnotherSourceIsRefused();
    void aRoomCopyOfAnySourceHasItsRows_data();
    void aRoomCopyOfAnySourceHasItsRows();
    void aRoomCopyDoesNotWaitForAPoolThatIsBusy_data();
    void aRoomCopyDoesNotWaitForAPoolThatIsBusy();
    void aRoomCopyKeepsTheRowNumbersAndTheGapThreshold();
    void aRoomCopyOfUnsortedKeysFails_data();
    void aRoomCopyOfUnsortedKeysFails();
    void aRoomCopyFailsWithItsColumn_data();
    void aRoomCopyFailsWithItsColumn();
    void growableBlockAppendsDoNotMoveTheRowsEachTime();

    // L2 of bursty data
    void l2MultiBinsRawPointsInsideBurst();
    void l2MultiCountsBurstInLineCacheMargin();
    void l2MultiFewRawPointsReturnNull();

private:
    QCustomPlot* mPlot = nullptr;
};
