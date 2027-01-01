#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestIntervals : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void lanesAreAppendedInFirstSeenOrder();
    void bandsStackFromTheTopOfTheAxisRect();
    void hiddenLaneHasNoBand();
    void displayOrderReordersAndHides();
    void renameKeepsTheIndex();
    void renameToAUsedNameIsMisuse();
    void laneAtInvertsLaneBand();
    void lanesPlacementSplitsTheAxisRect();
    void busShapeHasAngledEnds();
    void mergedBarsWithTheSameLabelKeepIt();
    void fanTriangulatesAConvexPolygon();
    void labelsElideOrHide();
    void labelCentresInTheVisiblePart();
    void waveStyleCutsTheBarCorners();
    void waveStyleDrawsAnIdleBaseline();
    void waveStyleShadesEveryOtherLane();
    void laneIndicesNotifiesOnce();

    void invalidColumnsAreReported();
    void groupByLaneSortsEachLane();
    void visibleRowsIncludesLongBarsStartingBeforeRange();
    void pixelBarsAreAtLeastOnePixelWide();
    void overlappingSameCategoryBarsMerge();
    void quadIsTwoTriangles();
    void millionIntervalsScanQuickly();

    void setDataRejectsInvalidColumns();
    void emptyDataDrawsNothing();
    void barsAreDrawnOnTheirLanes();
    void keyRangeSpansAllIntervals();
    void categoryColorFallsBackBeyondTheTable();
    void barsRebuildOnlyWhenTheViewChanges();
    void stripPlacementIsTranslucent();

    void labelIsDrawnOnlyWhenItFits();
    void stripDrawsLaneNamesOnce();
    void barsAndLabelsShowOnTheGpu();
    void labelsFollowAPanOnTheGpu();
    void selectionOutlineShowsOnTheGpu();
    void mergedBarsGetNoLabel();
    void labelLayerFollowsThePlottablesLayer();

    void recordedIntervalsMatchTheirReferences_data();
    void recordedIntervalsMatchTheirReferences();
    void aPannedIntervalStaysCorrect();
    void labelsStayAboveTheBars();
    void labelsAndLaneNamesUseThePlotFont();
    void aDataChangeRedrawsTheLabels();
    void aTickLabelColourChangeReInksTheWaveBackdrop();

    void pixelOfIsEmptyWhenItCannotKnow();
    void hitTestOnEmptyPlottable();
    void hitTestFindsBodyAndEdges();
    void narrowBarResizesFromJustOutside();
    void instantEventHasOnlyBody();
    void hiddenLaneIsNotHit();
    void clickSelectsAndCtrlClickToggles();
    void clickOnEmptyLaneClearsSelection();
    void shiftDragSelectsRowsInTheRect();
    void selectTestRectFindsRows();

    void laneLayoutFromAdd();
    void intervalsTakeTheLayoutHandle();
    void deadLayoutHandleReportsOnce();

    void moveShiftsBothEdges();
    void resizeNeverCrossesTheOtherEdge();
    void laneDeltaClampsAtEdges();
    void laneDeltaSkipsHiddenLanes();
    void snapToStepAlignsTheEdge();
    void snapToEdgesLandsOnTheClosestCandidate();

    void dragBodyEmitsOnceOnReleaseAndLeavesDataAlone();
    void clickWithoutMovingEmitsNothing();
    void dragRightEdgeResizes();
    void verticalDragChangesLaneOnlyWhenAllowed();
    void selectedIntervalsMoveTogether();
    void dragOnEmptyLaneCreates();
    void notEditableIgnoresDrags();
    void snapToEdgesLandsExactly();
    void snapToTimesLandsExactly();
    void freeShiftRangeStaysInTheGap();
    void forbidStopsAMoveAtTheNeighbour();
    void forbidStopsAResizeAtTheNeighbour();
    void forbidStopsACreateAtTheNeighbour();
    void forbidKeepsTheLaneWhenTheTargetIsTaken();
    void forbidClampsASelectionByItsTightestBlock();
    void forbidClampsANudge();
    void drawModeAllowsOverlaps();
    void packSubRowsUsesTheFirstFreeRow();
    void laneRowsMakeALaneTaller();
    void stackPutsOverlapsInSubRows();
    void stackedLaneHasAnIdleLinePerRow();
    void legendListsTheUsedCategories();
    void legendItemHasARowPerCategory();
    void autoAddedLegendItemIsTheCategoryList();
    void usedCategoriesFollowTheOrderThenFirstSeen();
    void packByCategoryGivesEachCategoryItsRow();
    void aLargeCategoryCostsOneRow();
    void aNegativeCategoryIsRefused();
    void aLaneNamedTwiceInTheOrderIsRefused();
    void categoryStackKeepsRowsAcrossData();
    void categoryStackForbidsOnlyWithinACategory();
    void categoryStackNamesItsRows();
    void createdIntervalCarriesItsRowCategory();
    void snapToStepLandsOnMultiples();
    void setDataDuringDragCancelsGesture();
    void cursorFollowsThePart();
    void aSiblingsBarShowsNoCreateCursor();
    void shiftShowsTheRubberBandCursor();
    void theCursorFollowsShiftUnderAStillMouse();
    void shiftMidDragKeepsThePressCursor();
    void shiftAfterTheLeaveShowsNothing();

    void deleteKeyRequestsTheSelectedIds();
    void arrowsNudgeBySnapStepOrOnePixel();
    void upDownChangeLaneWhenAllowed();
    void escapeCancelsTheGesture();
    void keysAreNotConsumedWhenNotEditable();
    void keysFollowThePlottableToAnotherPlot();
    void aTakenPlottableTakesNoKeysFromThePlotItLeft();

    void setDataDropsSelectionOfVanishedIds();
    void setDataSelectionFollowsTheId();

    void addDataAppendsRowsAndKeepsSelection();
    void addDataRejectsInvalidColumns();
    void addDataWithoutIdsNumbersRows();
    void duplicateIdsAreInvalid();
    void addDataIdAlreadyPresentReportsMisuse();
    void addDataNumberingPastTheIdLimitReportsMisuse();
    void verticalLaneNamesHugTheTopEdge();
    void removeDataUsesTheRowStart();
    void removeDataWithNaNReportsMisuse();
    void clearDataEmptiesTheTimeline();
    void removingADraggedRowEndsTheDrag();
    void removingAnotherRowKeepsTheDragOnItsId();

    void verticalKeyAxisDrawsBarsUpAlongIt();
    void verticalKeyAxisDragsAndCreatesAlongIt();
    void verticalKeyAxisArrowKeysWorkAlongIt();
    void verticalKeyAxisLabelsRunAlongIt();

    void clickReachesABarUnderASiblingsEmptySpace();
    void plottableAtPrefersABarOverASiblingsEmptySpace();
    void pressOnASiblingsBarStartsNoCreate();

    void verticalOnlyCreateEmitsNothing();
    void dragBackToTheStartEmitsNothing();
    void nudgeClampedAtTheTopLaneEmitsNothing();

    void deleteReachesEveryEditableTimeline();
    void hiddenTimelineDoesNotConsumeKeys();

    void createWithStepSnapsBothEnds();

    void firstVisibleTimelineDrawsLaneNames();

    void clickSlotDeletingTheTimelineIsSafe();
    void shiftDragSlotDeletingTheTimelineIsSafe();
    void lanesChangedSlotDeletingTheTimelineInSetDataIsSafe();
    void lanesChangedSlotDeletingTheTimelineInSetStackModeIsSafe();
    void lanesChangedSlotDeletingARegroupedTimelineIsSafe();
    void nestedRepacksNotifyOnceAfterTheOuterCall();
    void reapplyingAnUnchangedLayoutSettingDoesNotNotify();
    void reapplyingTheCategoryOrderDoesNotRestack();
    void theLegendIconIsRecorded();
    void aPlainLegendRowForAnIntervalsPlottableLeaves();
    void theLegendIconKeepsTheAntialiasingSetting();

private:
    QCustomPlot* mPlot = nullptr;
};
