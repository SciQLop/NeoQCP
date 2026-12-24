#pragma once
#include <QtTest/QtTest>

class QCustomPlot;
class QCPGraph;

class TestMultiGraph : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    // Data source wiring
    void creation();
    void setDataSourceShared();
    void setDataSourceUnique();
    void setDataConvenience();
    void viewDataConvenience();
    void addDataAppendsToAnOwnedSource();
    void addDataInsertsUnsortedKeysInOrder();
    void addDataOnAViewIsAMisuse();
    void addDataOnASharedSourceIsAMisuse();
    void addDataOnAWaterfallIsAMisuse();
    void addDataOnAFreshWaterfallIsAMisuse();
    void addDataWithAPendingSwapAppendsToTheStagedSource();
    void editedDataSourceIsThePendingOneWhileASwapWaits();
    void aBusyAppendGoesThroughTheDeferredSwap();
    void removeDataBeforeKeepsTheRest();
    void removeDataAfterKeepsTheRest();
    void removingAtANaNKeyIsAMisuse();
    void removeDataRangeKeepsTheRest();
    void removeOnAViewIsAMisuse();
    void aRollingWindowStaysBounded();
    void aBusyRemoveGoesThroughTheDeferredSwap();
    void removeWithAPendingSwapEditsTheStagedSource();
    void appendsWhileAJobRunsMakeRoomOnce();
    void frontRemovalsWhileAJobRunsMoveNoRow();
    void editsInTheMiddleWhileAJobRuns();
    void waitingJobsHoldNoRows_data();
    void waitingJobsHoldNoRows();
    void roomIsMadeAheadOnAWorker();
    void aSmallWindowAtTheEndOfABigBuffer();
    void aCopyLandsOnlyOnItsOwnRows_data();
    void aCopyLandsOnlyOnItsOwnRows();
    void oneRoomCopyAtATime();
    void aFeedThatWaitsForACopyTooSmallAsksAgain();
    void aFeedDoesNotWaitAgainAfterAFailedCopy();
    void aFailedCopyOfReplacedRowsIsNotHeldAgainstTheNewOnes();
    void theGraphFollowsItsRowsBeforeItMakesRoom();
    void aSlotActsBeforeTheRoomIsMade_data();
    void aSlotActsBeforeTheRoomIsMade();
    void aUsersSourceNeverMakesItsCopy();
    void appendsWhileAStagedJobRunsKeepTheDisplayedSource();
    void theJobOfARetiredGraphReadsItsSnapshot();
    void columnsAppendedToAnEmptySourceAreDrawn_data();
    void columnsAppendedToAnEmptySourceAreDrawn();
    void theOldBinsAreShownUntilTheJobLands_data();
    void theOldBinsAreShownUntilTheJobLands();
    void anExportWhileAJobRunsDrawsTheEditedRows();
    void theOldBinsTakeNoColourFromTheEditedRows();
    void anExportBeforeAnEditLeavesTheLineOnScreen_data();
    void anExportBeforeAnEditLeavesTheLineOnScreen();
    void anExportOfAnotherSizeKeepsTheBinsOnScreen();
    void anExportMakesItsBinsOnce_data();
    void anExportMakesItsBinsOnce();
    void aReplacedSourceTakesItsBinsAway();
    void aFillFollowsItsLinesOnScreenAndInAnExport_data();
    void aFillFollowsItsLinesOnScreenAndInAnExport();
    void rowsAtOneKeyAreDrawnRaw_data();
    void rowsAtOneKeyAreDrawnRaw();
    void theOldBinsSurviveAViewChange();
    void aStreamStartsNoJob();
    void aStreamOutsideAPlotStartsNoJob();
    void aSelectedRangeIsDrawnAtItsRowsInAStream();
    void anEmptyAppendIsNoEdit();
    void aGrowingGraphIsNeverBlank_data();
    void aGrowingGraphIsNeverBlank();
    void editsWhileAJobRuns_data();
    void editsWhileAJobRuns();
    void anotherKindOfEditWhileAJobRuns();
    void aBigBlockGoesToAJob_data();
    void aBigBlockGoesToAJob();
    void aBigBlockAloneWaitsForItsJob_data();
    void aBigBlockAloneWaitsForItsJob();
    void aBigBlockOnOneKeyIsDrawnRaw();
    void aJobWithoutASummaryGivesWayToNewerRows_data();
    void aJobWithoutASummaryGivesWayToNewerRows();
    void failingJobsAreTriedAgainForNewerRowsOnly();
    void failingJobsDoNotHoldUpTheSwap_data();
    void failingJobsDoNotHoldUpTheSwap();
    void aGraphDrawnRawStaysUntilItsJobLands_data();
    void aGraphDrawnRawStaysUntilItsJobLands();
    void aRawGraphThatEmptiesWaitsAgain();
    void anInsertKeepsTheRawRowsOnScreen_data();
    void anInsertKeepsTheRawRowsOnScreen();
    void anInsertBeforeTheFirstFrameDrawsNoRawRows();
    void rawRowsThatLeftAreNotDrawnAgain_data();
    void rawRowsThatLeftAreNotDrawnAgain();
    void anInsertThatIsReadAtOnceOutrunsAJob();
    void aChangedUserSourceIsNotSummarisedFromTheStagedRows();
    void aJobOfARemovedSourceLeavesNoSummary_data();
    void aJobOfARemovedSourceLeavesNoSummary();
    void aJobBehindTheSummaryTakesNoRowAway();
    void whatDropsTheCount_data();
    void whatDropsTheCount();
    void slotsTooLargeAreMadeAgain_data();
    void slotsTooLargeAreMadeAgain();
    void aFailedJobKeepsAnUpToDateSummary();
    void oldBinsAreForOtherEditsOnly();
    void aBandFollowsAStream();
    void aLogKeyAxisIsDrawnFromTheSummary();
    void aNegativeLogRangeIsThinned_data();
    void aNegativeLogRangeIsThinned();
    void rowsWithoutAKeyAreSkipped_data();
    void rowsWithoutAKeyAreSkipped();
    void aSelectedRangeIsDrawnAtItsKeys_data();
    void aSelectedRangeIsDrawnAtItsKeys();
    void aRemovalBelowTheThresholdDropsTheOldBins();
    void aRemovalOutsideAPlotDropsTheOldBins();
    void appendsWhileRealJobsRunKeepEveryRow();
    void aSwapStagedBeforeASystemSwitchShowsOnTheUserSystem();
    void theGapThresholdIsSetOnTheInstalledSource();
    void setDataWithAShortValueColumnIsAMisuse();
    void setDataWithANonFiniteKeyIsAMisuse();
    void addDataColumnCountMismatchIsAMisuse();
    void theSummarySeesTheAppend();
    void oneColumnSetDataTakesQVectors();
    void bracedListsSetOneColumn();
    void addDataSinglePointOnAMultiColumnGraphIsAMisuse();
    void addDataOnAUserSystemRedrawsWithoutPipeline();
    void theDataSpaceLineMeasuresItsGapsInTheFrameItDrawsIn();
    void aSourceStagedInDataSpaceGetsAPipelineJobAfterReturningToCartesian();
    void componentCountMatchesDataSource();
    void componentValueAt();
    void dataCountDelegate();
    void dataMainKeyDelegate();
    void dataMainValueColumn0();
    void findBeginEndDelegate();
    void keyRangeDelegate();
    void valueRangeUnion();

    // Selection
    void selectTestFindsClosestComponent();
    void selectTestReturnsComponentInDetails();
    void selectTestRectDoesNotMutateState();
    void selectTestRectPerComponent();
    void aSourceLargerThanIntMaxRefusesSelectionAndSelectTest();
    void selectEventSingleComponent();
    void selectEventRectSelection();
    void selectEventAdditive();
    void deselectEventClearsAll();
    void componentSelectionUpdatesBase();
    void anInLegendIndexPastTheEndIsIgnored();

    // Legend
    void addToLegendCreatesGroupItem();
    void removeFromLegendWorks();
    void legendSkipsComponentsOutOfTheLegend();
    void legendClickMapsRowsToInLegendComponents();
    void legendOneInLegendComponentHasNoExpander();
    void legendHeaderClickSelectsTheOnlyInLegendComponent();
    void legendSelectTestSurvivesNullMultiGraph();
    void legendExpandCollapse();
    void legendGroupSelectsAll();
    void legendHeaderDoesNotLeakClassNameWhenEmpty();
    void legendHeaderShowsNameWhileEmpty();
    void aOneComponentGraphRowShowsTheGraphName();
    void anEmptyGraphRowDrawsThePenLine();
    void anExplicitComponentNameWins();
    void legendCollapsedFitsExpanderMarker();
    void legendOneComponentHasNoExpander();
    void legendIconDrawsScatterMarkers();
    void legendIconDrawsTheLineOverTheSwatch();
    void legendCollapsedFitsBusyIndicator();

    // Fills
    void fillDefaultBrushIsTheOwnerColourAtQuarterAlpha();
    void fillToZeroColoursBelowTheCurveOnly();
    void hiddenEdgeLinesKeepTheirFill();
    void anAlmostTransparentFillStillPaints();
    void hidingAnEdgeRemovesTheFillAndShowingBringsItBack();
    void fillBreaksAtAKeyGap();
    void fillBreaksAtAKeyGapPastTheFirstRow();
    void fillOnALogAxisClampsAZeroBaseline();
    void bandEdgeAtZeroOnALogAxisReachesTheEdge();
    void fillsFollowTheViewOnTheGpu();
    void bandEdgeAtZeroOnALogAxisStaysPastTheEdgeUnderAGpuPan();
    void autoScaleIncludesHiddenLineBandEdges();
    void fillFollowsADownsampledLine();
    void settingAFillRepaintsTheLayer();
    void clearingAFillRepaintsTheLayer();
    void changingAFillBrushRepaintsTheLayerInTheNewBrush();
    void aFillWithoutItsComponentYetIsGray();
    void aRebuiltGpuFillIsNotDrawnTwice();
    void aFillOnAColumnOnlyTheStagedSourceHasIsNotDrawn();
    void denseFillRowsAreBinnedAboveFourPerPixel();
    void fillIsOneRibbonCommand();
    void fillBetweenComponentsIsOneRibbon();
    void aFillToAnotherGraphFillsTheBand();
    void aFillToAnotherGraphCropsAndInterpolates();
    void noOverlapNoBand();
    void aFillToAGraphOfAnotherSystemIsAMisuse();
    void aFillToAGraphOnAnotherValueAxis();
    void theBandFollowsTheOtherValueAxis();
    void aPartnerMovedToAnotherSystemDrawsNoBand();
    void aPartnerDataChangeRedrawsTheBand();
    void aPartnerOnAnotherLayerRedrawsTheBand();
    void theBandStaysOnTheGpuRibbon();
    void fillsDrawUnderErrorBarsUnderLines();
    void fillsDrawUnderLinesOnTheGpu();

    // Error bars
    void sparseErrorBarsAreDrawnAsBars();
    void denseErrorBarsBecomeABand();
    void errorBoundsBelowZeroOnALogAxisReachTheEdge();
    void errorBandBoundsBelowZeroOnALogAxisAreClampedLikeABaseline();
    void selectedErrorBarsUseTheSelectedPen();
    void dashedErrorBarsAreDrawn();
    void errorBarsAreDroppedWhenABoundColumnDisappears();
    void anEmptySourceKeepsFillsAndErrorBars();
    void anEmptySourceKeepsTheComponents();
    void anEmptyWiderSourceDoesNotGrowTheComponents();
    void aStagedEmptyWiderSourceDoesNotGrowTheComponents();
    void aFirstEmptySourceAcceptsItsColumns();
    void aNullSourceClearsTheComponents();
    void aNarrowerSourceDropsDecorationsSetDuringAnEmptyWindow();
    void keptComponentsStayEditableDuringAnEmptyWindow();
    void errorBarsRejectBadColumns();
    void capWidthChangeShowsOnTheNextFrame();
    void errorBarsAreDrawnOnTheGpuPath();
    void errorBarsHideTheirBoundsFromTheLegend();
    void errorBoundsSetBeforeDataStayOutOfTheLegend();
    void legendIconOfErrorBarsHasABarGlyph();
    void legendIconOfErrorBarsHasACapAtEachEnd();
    void legendIconOfErrorBarsUsesTheBarsPen();
    void legendIconHasOneSegmentPerComponent();
    void errorBarsAreOneCommand();
    void verticalKeyErrorBarsRunAlongTheValue();
    void clickSelectionRedrawsTheComponent();
    void adaptiveSamplingOffRecordsEveryRow();
    void logValueImpulsesFollowTheValueRange();
    void logKeyCentreStepSitsHalfwayOnScreen();
    void logKeyCentreStepFillSitsHalfwayOnScreen();
    void anEmptyViewDoesNotOutliveAZoomOut();
    void aZoomRecordsOnce();
    void aCrossingFillIsTwoLobesOnTheGpu();
    void legendIconMarkerTakesTheComponentPen();
    void denseErrorBarsAreABand();
    void legendIconShowsEachComponent();
    void settingErrorBarsRepaintsTheLayer();
    void clearingErrorBarsRepaintsTheLayer();
    void errorBarsOfDifferentColumnsCoexist();
    void replacingErrorBarsKeepsOnlyTheNewOnes();
    void clearedErrorBoundsComeBackToTheLegend();
    void replacedErrorBoundsComeBackToTheLegend();
    void aBoundTheUserHidFromTheLegendStaysHidden();
    void errorBoundsOfBarsDroppedByANarrowerSourceComeBackToTheLegend();
    void errorBoundOfZeroOnALogAxisStopsAtTheEdge();
    void errorBoundsInsideALogAxisAreNotClamped();
    void barsCrowdedAtAnEdgeOfTheViewForceABand();
    void barsOutsideTheViewDoNotForceABand();
    void aOneSidedErrorBandKeepsItsValueEdge();
    void errorBarsOnResampledDataAreABand();
    void denseErrorBandIsTranslucent();
    void hiddenComponentHidesItsErrorBars();
    void errorBarsOnAColumnOnlyTheStagedSourceHasAreNotDrawn();

    // Line cache
    void cacheExtendsBeyondVisibleRange();
    void lineCacheWindowFollowsTheKeyScale_data();
    void lineCacheWindowFollowsTheKeyScale();
    void lineCacheFollowsTheScaleOfANewKeyAxis();
    void lineCacheFollowsTheScaleOfANewValueAxis();
    void lineCacheIsRebuiltWhenMovedToALogKeyAxis();
    void lineCacheIsRebuiltWhenMovedToALogValueAxis();
    void theKeyAxisItLeftIsNoLongerListenedTo();
    void aNarrowerThenWiderStagedSourceKeepsTheCachedExtrusionsInRange();
    void aWiderStagedSourceKeepsTheCachedLinesInRange();
    void zoomedOutLinesAreThinnedToThePixelWidth_data();
    void zoomedOutLinesAreThinnedToThePixelWidth();

    // Recorded lines and markers
    void panningABigGraphDoesNotRecord();
    void panPastTheWindowRecordsFreshLines();
    void theSettleAfterAPanRecordsAgain();
    void logKeyAxisLinesMatchTheData();
    void logKeyAxisBigGraphIsThinned();
    void exportBeforeTheFirstResampleHasTheLines();
    void colouredLineIsOneCommandPerComponent();
    void waterfallDrawsItsOffsets();

    // Rendering
    void renderVerticalKeyAxisUsesHeight();
    void renderBasicDoesNotCrash();
    void renderWithSelection();
    void renderHiddenComponent();
    void renderEmptySource();
    void renderAllLineStyles();
    void renderZoomRepaintsWhenAnotherBufferIsDirty();
    void renderSetRangeRepaintsWhenAnotherBufferIsDirty();
    void componentVisibilityToggleForcesLayerRepaint();
    void componentIsReadOnly();
    void setComponentPenRedraws();
    void componentShownAfterARebuildIsDrawnAgain();

    // Line style is per component, like the marker
    void componentLineStyleOnlyChangesThatComponent();
    void componentLineStyleChangeIsDrawnOnTheGpu();
    void setLineStyleAppliesToEveryComponent();
    void newComponentsTakeTheGraphLineStyle();
    void plainReextrusionOnPenChangeNotPan();
    void aHugeStrokeThenASmallOneGivesTheScratchBack();
    void selectedStepLineKeepsItsSteps();
    void committedDataIsDrawnOnScreen();
    void panIsRedrawnFreshAfterTheDebounce();
    void panIsRedrawnFreshWhileAnotherLayerIsDirty();
    void resampledLinesFollowANewKeyAxis();

    void noSetterIsIgnored_data();
    void noSetterIsIgnored();
    void setPenAfterComponentColoursRepensEveryComponent();
    void setBrushAfterAComponentFillRefillsEveryComponent();
    void setPenBeforeDataColoursTheNewComponents();
    void setBrushBeforeDataFillsTheNewComponents();
    void setScatterStyleBeforeDataReachesTheNewComponents();

    // R1: selection as 2.x
    void setSelectionDrawsTheSelectedSegments();
    void theDecoratorPenIsUsed();
    void theBracketDecoratorDraws();
    void clearingTheSelectionClearsEveryComponent();
    void aPartialSelectionKeepsTheRestNormal();
    // R2: the legend row is a plottable's row
    void itemWithPlottableFindsAGraphRow();
    void aGraphRowCastsToAPlottableRow();
    // R3: the brush no longer colours a fill between two lines
    void setBrushKeepsAFillsConstantTarget();
    // R4: a negative log range closes toward zero
    void aNegativeLogRangeFillsToTheUpperBound();
    void aNegativeLogRangeImpulsesStartAtTheUpperBound();

    // 5c final review
    void aClickOnADefaultGraphSelectsTheWholeGraph();
    void anAdditiveClickOnAWholeSelectedGraphDeselectsIt();
    void anAdditiveClickOnASelectedRowDeselectsIt();
    void aRectSelectionHonoursStSingleData();
    void makingAGraphUnselectableClearsEveryComponent();
    void theDataAccessorsAnswerZeroOutsideTheData();
    void aBracketOnASelectionBeyondTheDataDoesNotReadPastIt();
    void manySelectedRangesMarkEachRow();
    void theTwoXPropertiesAnswer();
    void aGraphIsSelectableBeyondTheRectWhenAsked();
    void aFillBrushWithoutAFillDoesNotDirty();
    void removeDataWithAnEmptyIntervalRemovesNothing();
    void componentSetterOutOfRangeReportsOnce();
    void longComponentListsStopAtTheLastComponent();
    void setComponentPenToItsThemedPenSticks();

private:
    static std::shared_ptr<std::vector<qsizetype>> rowsOfLandedJobs(QCPGraph* graph);
    static QString staleness(const QCPGraph* graph);
    static double highestDrawn(const QCPGraph* graph);
    static double highestInANewFrame(QCPGraph* graph);
    static bool shownInRed(QCPGraph* graph, double key, double value);
    // The staged source stays staged, as while its pipeline prepares it: exports commit ready ones.
    static void stillPreparing(QCPGraph* mg);
    QCustomPlot* mPlot = nullptr;
};
