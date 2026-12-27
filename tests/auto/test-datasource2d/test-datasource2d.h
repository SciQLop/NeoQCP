#pragma once
#include <QObject>

class QCustomPlot;

class TestDataSource2D : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    // Algorithm tests
    void algo2dFindXBegin();
    void algo2dFindXEnd();
    void algo2dXRange();
    void algo2dYRange();
    void algo2dZRange();

    // SoA 2D data source tests
    void soa2dUniformY();
    void soa2dVariableY();
    void soa2dSpanView();
    void soa2dMixedTypes();
    void soa2dFloatExposesTypedRawYZ();
    void resampleFloatMatchesDouble();
    void soa2dRangeQueries();
    void soa2dInvalidShapesDegradeToEmpty();

    // Resample algorithm tests
    void resampleUniformGrid();
    void resampleVariableY();
    void resampleGapDetection();
    void resampleGapDetectionViewportIndependent();
    void resampleGapBoundaryDataPreserved();
    void resampleLogY();
    void resampleEmptyBins();
    void resampleGapDetectedWhenZoomedIn();
    void resampleGapDetectedWithTwoVisibleColumns();

    // Bug fix regression tests
    void resampleParallelMatchesSerial();
    void resampleParallelMatchesSerialVariableY();
    void parallelResampleMatchesSerial();
    void resampleReusedCacheScratchBuffersDontLeakBetweenJobs();
    void resampleLogYNoBinGaps();
    void dataBoundsSkipsNaN();
    void resampleZoomedOutNotBlack();
    void resampleLogYResolutionNotCoarse();
    void resampleVariableYPerColumn();
    void resampleLogZAveragesInLogSpace();
    void resampleLogZIgnoresNonPositive();
    void colormapLogZResamplesInLogSpace();
    void colormapNanHandling();
    void colormapDataScaleTypeSync();

    // QCPColorMap integration tests
    void colormapCreation();
    void colormapSetDataOwning();
    void colormapViewData();
    void viewDataRefusesNegativeSizes();
    void resampleExtentClampsSourcesWiderThanIntMax();
    void viewedBufferLivesWhileTheColorMapReadsIt();
    void viewedBufferLivesWhileTheHistogramReadsIt();
    void colormapRender();
    void colormapAxisRescale();
    void colormapColorScaleSync();
    void colormapExportToPixmap();
    void colormapExportToPdf();
    void colorMapRowsOnASymlogAxis();
    void colormapKeyAxisFollowsTheScale();
    void resampleLogAxisEndsAreFullWidth();
    void resampleSymlogColumnBesideZeroIsFullWidth();
    void unevenCellsMeetHalfway_data();
    void unevenCellsMeetHalfway();
    void resampleLogKeyAxisSpacesANegativeRangeGeometrically();
    void resampleSkipsANonPositiveColumnOnALogKeyAxis();
    void resampleLogValueAxisFallsBackOnANonPositiveRange();

    // Cells as a source
    void aGridSourceAnswersLikeArrays();
    void aGridResamplesLikeArrays_data();
    void aGridResamplesLikeArrays();
    void anEditLeavesAGridSourceAlone();
    void oneColumnFillsItsRange_data();
    void oneColumnFillsItsRange();
    void oneRowFillsItsRange_data();
    void oneRowFillsItsRange();
    void oneColumnOfArraysHasNoWidth();
    void arrayGridsTakeCellEdges();
    void aSingleCentreAlongAnAxisIsAcceptedWithAWarning();
    void anAmbiguousArrayShapeIsMisuse();

    // How far a cell reaches
    void rowsOutsideTheViewStayOut();
    void aMissingChannelLeavesItsNeighbourInPlace();
    void aGapBesideTheViewIsStillAGap();
    void columnsEvenOnTheAxisOrInTheDataHaveNoGap_data();
    void columnsEvenOnTheAxisOrInTheDataHaveNoGap();

    // Smoothing and alpha
    void aPlaneIsSmoothedToItself_data();
    void aPlaneIsSmoothedToItself();
    void smoothingStopsAtGapsAndHoles();
    void smoothingHoldsTheOuterValues();
    void smoothingAveragesDenseCells();
    void aMeanCellHidesNoGapTheSharpPictureShows_data();
    void aMeanCellHidesNoGapTheSharpPictureShows();
    void aCellWithoutAPlaceIsInNoMean();
    void smoothingFollowsDriftingRows();
    void smoothingIsTheSameOnManyThreads();
    void alphaIsAveragedAndWeighsTheCells();
    void smoothingBlendsAlpha();
    void noAlphaNoAlphaPlane();
    void aGridOnItsOwnCentresIsCopied();

private:
    QCustomPlot* mPlot = nullptr;
};
