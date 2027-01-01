#include <QtTest/QtTest>
#include "qcustomplot.h"

class TestColorMap : public QObject
{
  Q_OBJECT
private slots:
  void init();
  void cleanup();
  
  void QCPColorScale_rescaleDataRange();
  void QCPColorMapData_fillSetsExactValue();
  void QCPColorMapData_constructorZeroInitializes();
  void QCPColorMapData_fillIsSafeOnEmptyMap();
  void QCPColorMapData_cellToCoordHandlesSingleCellDimension();
  void QCPColorMap_selectTestHitSetsDetails();
  void QCPColorMap_legendIconShowsTheGradient();
  void QCPHistogram2D_legendIconShowsTheGradient();
  void QCPColorMap_selectTestMissReturnsNegativeOne();
  void QCPColorMap_contourSettersScheduleReplot();
  void QCPColorMap_hidesStaleQuadWhenPannedPastData();
  void QCPContourExtractor_joinedColumnsKeepTheirPlaces();
  void QCPColorMapData_recalculateDataBoundsSkipsInfinite();
  void QCPColorMap_contourMirrorsReversedAxis();
  void QCPColorMap_contourExportDrawsFallback();
  void QCPColorMap_contourLabelsDrawSpacedInsideThePlot();
  void QCPColorMap_contourLabelsShowOnTheGpuFrame();
  void QCPColorMap_contourLinesComeBackAfterAPanAwayAndBack();
  void QCPColorMap_unchangedLabelsAreNotUploadedAgain();
  void QCPColorMap_contourExportFollowsALogValueAxis();
  void QCPColorMap_anExportOfANewViewReportsItsLabels();
  void QCPColorMap_exportDrawsTheImageOnAReversedAxis();
  void QCPColorMap_contourLabelsFollowAColourScaleToggle();
  void QCPColorMap_contourDegenerateDataClearsLines();
  void QCPColorMap_autoContourLevelsGeometricInLogScale();
  void QCPColorMap_contourExportAfterRhiDraw();
  void QCPColorMap_contourExportCachesFallback();
  void QCPColorMapData_fillNonFiniteKeepsBoundsDegenerate();
  void QCPColorScale_rescaleDataRangeIncludesColorMap();
  void QCPColorMap_aChosenGradientSurvivesTheRectsScale();
  void QCPColorMap_drawEmitsNoBusyChange();
  void QCPColorMap_colourSlotDeletingTheMapIsSafe();
  void QCPColorMap_dataScaleSignalCarriesTheCurrentScale();
  void QCPHistogram2D_colourSlotDeletingTheMapIsSafe();
  void QCPColorMap_scaleTypeSlotDeletingTheMapIsSafe();
  void QCPColorScale_rangeSlotDeletingTheScaleIsSafe();
  void QCPColorScale_gradientSlotDeletingTheScaleIsSafe();
  void colourMapJoinsItsNewPlotsScaleWhenAdded();
  void colourMapHonoursAVerticalKeyAxis();
  void colourMapExportWaitsForNoJobOfItsSize();
  void anOlderJobDoesNotReplaceASynchronousResult();
  void colourMapExportWhileJobsRunDrawsTheLatestRange();
  void histogram2dHonoursAVerticalKeyAxis();
  void contourLabelsFollowAVerticalKeyAxis();
  void QCPColorMap_forgetsADeletedColorScale();
  void QCPHistogram2D_forgetsADeletedColorScale();
  void aColorMappedForgetsADeletedColorScale();
  void QCPColorMap_colorScaleSlotDeletingTheMapIsSafe();
  void QCPColorScale_rescaleSeesEveryUser();
  void QCPColorScale_aSetterOnOneUserReachesTheOthers();
  void QCPColorScale_attachingTakesTheScaleValues();
  void QCPColorScale_deletingTheScaleIsNoticed();
  void QCPColorScale_deletingAUserLeavesTheScaleList();
  void QCPColorMap_rescaleFitsAllTheData();
  void valuesThatCannotChangeAreSearchedOnce();
  void aRescaleSeesWhatWasWrittenIntoAViewedArray();
  void aScaleFitsTheVisibleMapsUnlessAsked();
  void QCPColorMap_rescaleSeesALoweredMaximum();
  void cellsAreOneImageWithWholeOuterCells();
  void colourMapIsOneImageCommand();
  void aPanDoesNotRecolour();
  void theImageReachesBeyondTheView_data();
  void theImageReachesBeyondTheView();
  void contoursAreDataPolylines();
  void contoursDrawOverTheImageOnTheGpu();
  void histogram2DExportBeforeTheFirstBinHasTheImage();
  void noColourMapLayerIsCreated();
  void verticalKeyAxisMapMatchesTheExport();
  void aTightBoundaryEndsAtTheCentresOfTheCells();
  void aSymlogKeyAxisGrowsTheCornersInScaleSpace();
  void exportMatchesTheOldCode();
  void theHotCellLandsInItsCornerOnEveryAxisLayout();
  void aColourMapFitLeavesNoMarginOnAnySide();
  void aColourMapFitLeavesTheMarginOnTheSideAGraphReaches();
  void theOuterCellsAreWhole_data();
  void theOuterCellsAreWhole();
  void aTightBoundaryEndsAtTheCentres_data();
  void aTightBoundaryEndsAtTheCentres();
  void aViewInsideAnOuterHalfCellShowsIt_data();
  void aViewInsideAnOuterHalfCellShowsIt();
  void aFitStaysOnTheCentres();
  void aClickOnAnOuterHalfCellHits();
  void driftingChannelsKeepTheirOuterRows();
  void rowsFromTheTopDownAreWholeToo();
  void tightBoundaryIsAProperty();
  void negativeLogAxesSpaceCellsGeometrically();
  void logColourScaleSpacesANegativeRangeAndKeepsCrossingLinear();
  void aMapThinnerThanAPixelIsStillDrawn();
  void smoothingChangesThePicture();
  void cellAlphaShowsTheBackground();
  void interpolateIsAProperty();

  // Cells and arrays in one class
  void cellsAndArraysGiveTheSamePicture_data();
  void cellsAndArraysGiveTheSamePicture();
  void aNewMapIsEmpty();
  void editedCellsShowInTheNextReplot();
  void editedCellsShowWithoutAScheduler();
  void anExportRightAfterAnEditShowsIt();
  void aThousandEditsStartOneJob();
  void rescaleRightAfterAnEditFitsIt();
  void rescaleRightAfterNewArraysFitsThem();
  void arraysReplaceCellsAndBack();
  void arraysDropEditsNotHandedOver();
  void aRangeWithoutCellsKeepsTheArrays();
  void anEmptyGridClearsTheMap();
  void aMapRemovedWithEditsPending();
  void aTakenMapKeepsItsEdits();
  void aHandOverAnnouncesItsDataOnce();
  void editsDuringAJobAreShownToo();
  void aKeyRangeBesideTheDataHasNoValueRange();
  void aLoneCellFitsItsWholeRange();
  void everyColourMapIsListedByItsScale();
  void arrayCellEdgesPlaceUnevenCells();
  void aMapGoesUnderTheLinesAddedBeforeIt();
  void aMapFollowsACurrentLayerTheUserChose();
  void theGridOfALaterAxisRectGoesUnderItsMap();

private:
  QCustomPlot *mPlot;
  QCPColorMap *mColorMap;
};





