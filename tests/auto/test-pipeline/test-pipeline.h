#pragma once
#include <QtTest/QtTest>
#include <functional>

class QCustomPlot;
class QCPGraph;
class QCPHistogram2D;
class QCPPlottable;
class QCPRange;
class QCPScale;

class TestPipeline : public QObject
{
    Q_OBJECT
public:
    static QImage pictureOf(const QCPPlottable& plottable);

private slots:
    void init();
    void cleanup();

    // Scheduler tests
    void schedulerSubmitHeavy();
    void schedulerSubmitFast();
    void schedulerFastPriority();
    void schedulerOnSharedPoolWaitsForItsOwnJob();
    void schedulerOnSharedPoolDoesNotWaitForOthers();
    void everyPlotSharesOnePool();
    void idleThreadsExpire();
    void maxThreadsIsProcessWide();
    void maxThreadsBelowOneIsRefused();
    void removingAPlotWaitsOnlyForItsJobs();

    // Pipeline base tests
    void pipelinePassthrough();
    void pipelineTransformRuns();
    void theFirstJobReportsBusyThenIdleWhenItLands();
    void aBusySlotMayWaitForAnotherThreadUsingThePipeline();
    void theLatestResultIsNotBusyWhenItLands();
    void aDataChangeBumpedJustBeforeAResultLandsIsStillShown();
    void pipelineCoalescing();
    void pipelineViewportIndependentSkipsViewport();
    void pipelineViewportDependentRuns();
    void pipelineCachePreservedOnViewport();
    void pipelineCacheClearedOnDataChange();
    void pipelineInterimResult();
    void pipelineDestructionWhileRunning();
    void whatAJobReadIsFreedOnItsWorker();
    void noSnapshotIsLeftWhenAJobLands();

    // QCPGraph pipeline integration
    void multiGraphPipelinePassthrough();
    void aScaleChangeOnASmallGraphDoesNotReplotPerGraph();
    void keyBinningKeepsAFarKeyInItsEndBin();

    // QCPColorMap pipeline integration
    void colormapPipelineDefault();
    void colormapPipelineResample();
    void colormapFirstDataAfterManyPansWithNoSourceResamplesCorrectly();
    void colormapDescendingYAxisResamplesNonEmpty();
    void colormapDescendingYAxisLogScaleResamplesNonEmpty();

    // End-to-end
    void multiGraphDataFromExternalThread();
    void colormapDataFromExternalThread();
    void colormapResamplesAgainAfterResize();
    void anExportLeavesTheColourMapOnScreen_data();
    void anExportLeavesTheColourMapOnScreen();
    void aJobAfterAnExportIsForTheScreen();
    void colormapResamplesForTheLogScaleOfItsKeyAxis();
    void colormapResamplesForTheScaleOfANewKeyAxis();
    void colormapResamplesForTheScaleOfANewValueAxis();
    void colormapResamplesForTheRangeOfANewKeyAxis();
    void colormapResamplesForTheRangeOfANewValueAxis();
    void colormapResamplesWhenMovedToALogKeyAxis();
    void colormapResamplesWhenMovedToALogValueAxis();
    void colormapOnOneAxisForBothDirectionsListensOnce();

    // Race condition reproducers
    void pipelineSourceReplacedDuringJob();
    void pipelineRapidFireDeliverResult();
    void pipelineNullSourceWhileJobRunningResyncsGeneration();
    void aTakenGraphResamplesAfterItsOldPlotDroppedTheJob_data();
    void aTakenGraphResamplesAfterItsOldPlotDroppedTheJob();
    void aJobThatThrowsIsNotRestarted();
    void aRequestBehindAJobThatThrowsStarts_data();
    void aRequestBehindAJobThatThrowsStarts();
    void aFailedJobKeepsNoResultOfOlderData();
    void aSynchronousRunThatThrowsGivesNoResult();
    void aJobThatThrowsMayOutliveItsPipeline();
    void aGraphWhoseJobThrowsDrawsItsRows_data();
    void aGraphWhoseJobThrowsDrawsItsRows();
    void aGraphWhoseColouredJobThrowsDrawsItsRows();
    void aMapWhoseJobThrowsKeepsItsImage();
    void binsOfAJobThatThrowsAreNotTheOldOnes_data();
    void binsOfAJobThatThrowsAreNotTheOldOnes();
    void aFailedJobIsNotAskedForAgain_data();
    void aFailedJobIsNotAskedForAgain();
    void aMapOutsideTheViewIsNotAskedForAgain();
    void theOldPictureGoesWithAFailedJob_data();
    void theOldPictureGoesWithAFailedJob();
    void newDataTakesOneFrame_data();
    void newDataTakesOneFrame();
    void thePictureGoesWithTheSource_data();
    void thePictureGoesWithTheSource();
    void anExportRightAfterNewDataDrawsIt_data();
    void anExportRightAfterNewDataDrawsIt();
    void aFailedSynchronousRunKeepsTheResultOnlyWhileAJobIsDue();
    void aRescaleAtEachBinningEndsWithAFailedJob();
    void aSummaryAfterAFailedJobIsUsed_data();
    void aSummaryAfterAFailedJobIsUsed();
    void workOnThePoolThatThrowsWarnsOnce();
    void aJobDroppedByItsDeadSchedulerWaitsForTheNext();
    void aNewSchedulerAtADeadOnesAddressGetsTheDroppedJob();
    void aJobReadsTheRowsItStartsWith_data();
    void aJobReadsTheRowsItStartsWith();
    void aWaterfallsJobReadsTheRowsItWasMadeFor();
    void pendingDataRunsBeforeAPendingViewport();
    void aDeferredRequestSettlesWhenTheTransformIsGone();
    void aViewRequestDiesWithTheInput_data();
    void aViewRequestDiesWithTheInput();
    void aJobReadsAUsersSourceItself();
    void workOnThePoolEndsOnThePipelinesThread();
    void workOnThePoolOfADeadPipelineEndsNowhere();
    void schedulerDtorDropsQueuedJobs();
    void colormapQueuedJobAfterDeleteDoesNotTouchFreedMemory();
    void colormapGapThresholdBeforeDataDoesNotStickBusy();
    void colormapSetNullSourceAfterDataDoesNotStickBusy();

    // Graph resampler
    void graphResamplerBinMinMax();
    void graphResamplerLevel1AndLevel2();
    void graphResamplerL2BinsRawPointsInsideBurst();
    void multiGraphL2FollowsFallingData();
    void orderPairsByTrendMovesOriginsWithValues();
    void graphResamplerCacheReuse();
    void graphResamplerNaNSkipped();
    void graphResamplerEmptyBinsAreLeftOut();
    void multiGraphLineCacheRebuiltOnQueuedZoomWithBigData();
    void multiGraphLargeToSmallDataFallback();
    void graphResamplerBinMinMaxKeyPositions();
    void graphResamplerZeroWidthView();
    void graphResamplerNonFiniteKeysSkipped();

    // Multi-column resampler
    void multiGraphBinMinMaxMulti();
    void multiGraphBinMinMaxMultiNaN();
    void multiGraphParallelSummaryMatchesSingleThreaded();
    void resampledMultiDataSourceInterface();
    void multiGraphL1AndL2();

    // QCPGraph pipeline integration
    void multiGraphSmallDataNoResampling();
    void multiGraphLargeDataL1L2();
    void multiGraphLineCacheRebuiltOnZoom();
    void multiGraphGapThresholdZeroDrawsIrregularSteps();
    void multiGraphGapThresholdReachesResampledSource();
    void multiGraphUniformDataNeverBreaksAtAnyZoom();
    void multiGraphNaNHoleBreaksTheResampledLine();
    void multiGraphNaNHoleInOneColumnBreaksThatLine();
    void sporadicNaNNeverBreaksTheResampledLine();
    void multiGraphPendingSourceCommitsAfterZoomTriggeredRefetch();
    void multiGraphMultipleRapidLegitimateSupersessionsCommitLast();
    void multiGraphThresholdScalesWithColumnCount();
    void multiGraphRapidSetDataSource();
    void multiGraphExportSynchronousFallback();
    void multiGraphLogScaleFallback();
    void multiGraphDataChangedInvalidatesL1();
    void multiGraphDataChangedRejectsAStaleL1();
    void multiGraphReplacedBySmallSourceRejectsAStaleL1();
    void multiGraphHiddenComponentsStillResampled();

    // L2 lazy rebuild (deferred to draw)
    void multiGraphL2RebuildDeferredToDraw();
    void multiGraphL2CoalescesMultipleViewportChanges();
    void multiGraphL2DirtyAfterL1Ready();

    // Histogram binner
    void bin2dBasicCounts();
    void bin2dNaNSkipped();
    void bin2dEmptyInput();
    void bin2dSingleBin();
    void bin2dUnsortedKeyRange();
    void bin2dNaNAtKeyEndpoint();
    void bin2dAllNaNNoGrid();
    void bin2dLogKeyBinning();
    void bin2dLogDropsNonPositive();
    void bin2dLogAllNonPositiveNoGrid();

    // QCPHistogram2D
    void histogram2dKeyRangeUnsorted();
    void histogram2dValueRangeRestrictedUnsortedKeys();
    void histogram2dSelectTestReflectsNewData();
    void histogram2dRefusesASourceOfTwoColumns();
    void histogram2dPipelineBins();
    void histogram2dRebinsForTheScaleOfANewKeyAxis();
    void histogram2dRebinsForTheScaleOfANewValueAxis();
    void histogram2dRebinsForANewKeyAxisScaleWithoutADraw();
    void histogram2dRebinsForANewValueAxisScaleWithoutADraw();
    void histogram2dIgnoresTheScaleOfTheKeyAxisItLeft();
    void histogram2dIgnoresTheScaleOfTheValueAxisItLeft();
    void histogram2dNewBinsAreRepaintedWhenTheyLand();
    void histogram2dRebinForANewScaleEmitsNothingDuringPaint();
    void histogram2dExportRightAfterAScaleChangeShowsTheNewBins();
    void histogram2dExportRightAfterANewAxisShowsItsScale();
    void histogram2dQueuedRebinIsDroppedAfterAnExportRebinned();
    void histogram2dExportResultIsNotReplacedByAnOlderJob();
    void histogram2dExportAnnouncesDataOnce();
    void histogram2dWithNothingFiniteBinsOnce();
    void histogram2dDataWithNothingFiniteClearsTheOldCells();
    void histogram2dColumnNormalizedSumsEachKeyColumnToOne();
    void histogram2dColumnNormalizedDoesNotRebin();
    void histogram2dRenderSmokeTest();
    void histogram2dBinsFollowALogKeyAxis();
    void histogram2dBinCountsDefaultAndSettable();
    void histogram2dSaysReady();
    void dataCommittedNotForAPan();
    void bothHistogramsShareTheNormalization();
    void histogram2dAxisScaleTogglesRebinning();
    void histogram2dLogValueAxisFromTheStartIsNotStale();
    void histogram2dStaleScaleIsReboundAgainAfterAQueuedRebin();
    void histogram2dExportDrawsTheNewBins();
    void histogram2dAdoptsTheRangeOfANewColorScale();
    void histogram2dContoursFollowTheCounts();
    void histogram2dContoursFollowTheNormalizedCounts();
    void histogram2dContourLabelsFollowAColourScaleToggle();
    void histogram2dContoursMapALogKeyGeometrically();
    void reversedKeyAxisKeepsContourLabelsWithTheirLines();
    void zoomRebuildsTheContourLabelTile();
    void zoomKeepsTheContourRecordingWithoutLabels();
    void histogram2dChangingTheGradientRequestsARepaint();
    void histogram2dChangingTheDataRangeRequestsARepaint();
    void histogram2dChangingTheDataScaleTypeRequestsARepaint();
    void histogram2dChangingTheNormalizationRequestsARepaint();

    // Layer-level GPU translation
    void stallPixelOffsetMultiGraphBusy();
    void stallPixelOffsetIdleIsZero();
    void visibilityToggleForcesLayerRepaint();
    void layerPixelOffsetFromBusyChild();
    void layerPixelOffsetZeroWhenNoAsyncChildren();
    void layerTranslationClippedToAxisRect();
    void bufferedMainLayerRendersSameAsLogical();
    void existingMultiGraphTranslationUnaffected();
    void hiddenElementDoesNotBlockTranslation();
    void visibleElementStillBlocksTranslation();
    void colormapQuadFollowsPanWhileTranslating();
    void plottableOffsetsRefreshedAtRenderTime();
    void pannedReuseKeepsBarsUnderTheirKeys();

    // GPU translation offset
    void viewportOffsetLinearHorizontal();
    void viewportOffsetLinearVertical();
    void viewportOffsetLogScale();
    void viewportOffsetNoChange();

    // Line caching
    void multiGraphLineCacheRebuiltOnLargePan();
    void multiGraphLineCacheSurvives75PercentPan();
    void multiGraphSmallDataLineCacheRebuiltOnZoom();
    void multiGraphLineCacheRebuiltOnSmallZoom();
    void multiGraphLineCacheInvalidatedOnDataChange();
    void multiGraphLineCacheReusedOnSmallPan();

    // End-to-end fast pan
    void multiGraphFastPanNeverBlank();

    // GPU translation fast path
    void multiGraphTranslationResetsOnFreshData();
    void densePanIsRedrawnFreshBesideASmallGraph();
    void colormapNewDataShowsWhileAnotherLayerIsDirty();
    void multiGraphSetterRedrawsWhileAnotherLayerIsDirty();
    void logValueAxisPanTranslates();
    void logKeyAxisPanStaysCovered();
    void additiveShiftOnLogAxisIsNotATranslation();
    void lineCacheCoversADecadeEachSideOnLogKeys();
    void multiGraphTranslationOffsetWhenBusy();
    void colormapTranslationOffsetWhenBusy();
    void colormapResultSurvivesNullViewport();
    void histogram2dTranslationOffsetWhenBusy();
    void translatedGeometryClippedToAxisRect();
    void multipleMultiGraphsIndependentOffsets();
    void multiGraphDataChangedReplotSlotDeletingTheGraphIsSafe();

    // Scale-space data pipeline
    void symlogThinningIsEvenInScaleSpace();
    void l2OnSymlog();
    void contourLevelsOnSymlog();
    void graphBinsASymlogKeyAxisInScaleSpace();
    void aGraphRebinsWhenTheKeyScaleChanges();
    void aGraphFollowsANewKeyAxisScale();
    void aLogToLinearScaleChangeKeepsTheL1Bins();
    void aGraphRejectsAnOldScaleBinLandingLate();
    void aGraphRestartsAnL1BuildWhenItsAxisMoves();
    void graphThinningFollowsTheScaleWindow();
    void stepCentreOnASymlogAxis();
    void stepCentreOnANegativeLogAxis();
    void aPanDrawsTheNewPartOnceItSettles_data();
    void aPanDrawsTheNewPartOnceItSettles();
    void aResizeWithANewRangeDrawsTheWholeView_data();
    void aResizeWithANewRangeDrawsTheWholeView();
    void aFreshFrameNeedsNoSettle_data();
    void aFreshFrameNeedsNoSettle();
    void aGraphHiddenDuringAPanIsRightWhenShown();
    void aGraphOnlyMeasuredBeforeAPanIsRightWhenShown();
    void anExportDoesNotSettleAPanOnTheScreen();
    void theBinsFitTheSizeTheyAreDrawnAt_data();
    void theBinsFitTheSizeTheyAreDrawnAt();
    void anExportOfAnotherSizeAsksForNoFrame();
    void aBandBetweenLinesOfAHiddenLayerSettles_data();
    void aBandBetweenLinesOfAHiddenLayerSettles();
    void aBandIsDrawnForThePresentRange_data();
    void aBandIsDrawnForThePresentRange();
    void aBandOfARemovedLineIsEmptyAfterAPan();
    void anExportBeforeTheSummaryMakesOne();
    void anExportOfEditedRowsLeavesTheScreenAlone_data();
    void anExportOfEditedRowsLeavesTheScreenAlone();
    void anExportRightAfterColouringIsColoured();
    void aBandInAnExportFollowsTheNewBins();
    void anExportDrawsTheShownRowsNotTheStagedOnes();
    void aLineCrossesAViewWithoutRows();
    void aLoneRowBesideAHoleLeavesTheRawRowsThinned_data();
    void aLoneRowBesideAHoleLeavesTheRawRowsThinned();
    void theSourcesOwnLinesAreAskedInEveryView_data();
    void theSourcesOwnLinesAreAskedInEveryView();
    void aGapStaysAGapWhereverTheWindowEnds_data();
    void aGapStaysAGapWhereverTheWindowEnds();
    void aFarRowStaysApartForASourceThatSeesOnlyTheRowsAskedFor_data();
    void aFarRowStaysApartForASourceThatSeesOnlyTheRowsAskedFor();
    void theRowsOutsideJoinTheThinnedLine_data();
    void theRowsOutsideJoinTheThinnedLine();
    void fillThinningOnSymlog();
    void histogramsRebinOnASymlogScaleChange();

private:
    // 1 000 000 rows, even on \a scale over \a data, drawn on \a view; no timer is left running.
    QCPGraph* drawnMillionRows(const QCPScale& scale, const QCPRange& data, const QCPRange& view);
    bool repaintFollows(QCPHistogram2D* hist, const std::function<void()>& change);
    QCustomPlot* mPlot = nullptr;
};
