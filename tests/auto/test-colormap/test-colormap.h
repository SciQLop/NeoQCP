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
  void QCPColorMap2_selectTestHitSetsDetails();
  void QCPColorMap2_legendIconShowsTheGradient();
  void QCPHistogram2D_legendIconShowsTheGradient();
  void QCPColorMap2_selectTestMissReturnsNegativeOne();
  void QCPColorMap2_contourSettersScheduleReplot();
  void QCPColorMapRhiLayer_setImageSkipsRedundantUpload();
  void QCPColorMapRhiLayer_oversizedImageDoesNotAbort();
  void QCPColorMap2_hidesStaleQuadWhenPannedPastData();
  void QCPContourExtractor_joinedCellsKeepTheirPlaces();
  void QCPColorMapData_recalculateDataBoundsSkipsInfinite();
  void QCPColorMap2_contourMirrorsReversedAxis();
  void QCPColorMap2_contourExportDrawsFallback();
  void QCPColorMap2_contourLabelsDrawSpacedInsideThePlot();
  void QCPColorMap2_contourLabelsShowOnTheGpuFrame();
  void QCPColorMap2_contourLinesComeBackAfterAPanAwayAndBack();
  void QCPColorMap2_unchangedLabelsAreNotUploadedAgain();
  void QCPColorMap2_contourExportFollowsALogValueAxis();
  void QCPColorMap2_exportDrawsTheImageOnAReversedAxis();
  void QCPColorMap2_contourLabelsFollowAColourScaleToggle();
  void QCPColorMap2_contourDegenerateDataClearsLines();
  void QCPColorMap2_autoContourLevelsGeometricInLogScale();
  void QCPColorMap2_contourExportAfterRhiDraw();
  void QCPColorMap2_contourExportCachesFallback();
  void QCPColorMap2_contourGoesThroughTheSamples();
  void QCPColorMap2_contourInterpolatesInTheSpaceOfALogAxis();
  void QCPColorMap2_contourDoesNotCrossADataGap();
  void QCPColorMap2_contourLineHasThePenWidthOnScreen();
  void QCPColorMap2_contourIsInPlaceOnScreen_data();
  void QCPColorMap2_contourIsInPlaceOnScreen();
  void contourOfJoinedCellsWithHugeValues();
  void QCPColorMap2_contourDisappearsWithTheData();
  void QCPColorMap2_autoContourLevelsStayDuringAPan();
  void QCPColorMap2_eachContourLineHasOneLabel();
  void QCPColorMap2_contourLabelsStayOnTheDataDuringAPan();
  void QCPColorMap2_shortNoisyContoursHaveNoLabel();
  void QCPColorMap2_coloursFollowALogKeyAxis();
  void QCPColorMap2_coarseColumnsOnALogKeyAxisAreNotGaps();
  void QCPColorMap2_evenlySpacedColumnsFillALogKeyAxis();
  void QCPColorMap2_denseColumnsKeepTheirContoursOnALogKeyAxis();
  void QCPColorMap2_denseRowsKeepTheirContoursOnALogValueAxis();
  void QCPColorMap2_aRealGapOnALogKeyAxisStaysOpen();
  void QCPColorMap2_contoursLetGoOfTheOldData();
  void QCPColorMap2_oldContoursDoNotComeBack();
  void QCPHistogram2D_contourGoesThroughTheBinCentres();
  void QCPColorMapData_fillNonFiniteKeepsBoundsDegenerate();
  void QCPColorScale_rescaleDataRangeIncludesColorMap2();
  void QCPColorMap2_drawEmitsNoBusyChange();
  void QCPColorMap2_colourSlotDeletingTheMapIsSafe();
  void QCPHistogram2D_colourSlotDeletingTheMapIsSafe();
  void QCPColorMap_scaleTypeSlotDeletingTheMapIsSafe();
  void QCPColorScale_rangeSlotDeletingTheScaleIsSafe();
  void QCPColorMap2_forgetsADeletedColorScale();
  void QCPHistogram2D_forgetsADeletedColorScale();
  void QCPColorMap_forgetsADeletedColorScale();
  void QCPColorMap_colorScaleSlotDeletingTheMapIsSafe();

private:
  QCustomPlot *mPlot;
  QCPColorMap *mColorMap;
};





