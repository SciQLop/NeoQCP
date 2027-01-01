#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPColorMap;

class TestContourLabels : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void labelsAreTextCommandsAndLineIsCut();
    void stylesGiveEachLevelItsPenAndText();
    void twoPiecesOfOneLevelEachGetALabel();
    void labelFormatChangesTheText();
    void labelsAreNeverUpsideDown();
    void invalidStylesAndFormatAreRefused();
    void refusedContourValuesNameTheSetter_data();
    void refusedContourValuesNameTheSetter();
    void zoomedViewKeepsALabelOnTheVisiblePart();
    void untouchedSegmentsKeepExactDataPoints();
    void colorMapOptionsCarryContours();
    void theColumnsFormCarriesContoursToo();
    void rectContourDrawsLinesWithoutColours();
    void rectContourTakesItsOptions_data();
    void rectContourTakesItsOptions();
    void colorMapsTakeTheirAxes();
    void contoursOnNegativeLogRanges();
    void shortSegmentsUnderALabelAreNotDrawn();
    void histogramLabelsAppearAfterAZoom();
    void everyRingWithRoomGetsALabel();
    void linesAreThoseOfMatplotlib_data();
    void linesAreThoseOfMatplotlib();
    void coarseCellsGiveStraightLinesNotStairs();
    void aClosedLineEndsOnItsFirstPoint();
    void aPanTracesNothingAgain();
    void aPanKeepsTheLabelsInTheirPlaces();
    void clearedDataClearsTheLines();
    void areasAreThoseOfMatplotlib();
    void roundLevelsAreThoseOfMatplotlib();
    void contourfFillsBetweenItsLevels();
    void flatValuesLieInAnArea();
    void aFillTracesAtOnceInItsOwnColours();
    void histogramLinesGoThroughTheBinCentres();
    void aReversedAxisTurnsTheLabels();
    void tracingRunsOffTheGuiThread();
    void moreCellsThanPixelsAreJoinedUntilAZoom();
    void aZoomBetweenTwoRowsKeepsTheLine();
    void noLineCrossesAGap();
    void joinedColumnsStopAtAGap();
    void automaticLevelsStayDuringAPan();
    void newCellsGiveNewLines();
    void anExportTracesWhatTheScreenHasNot();
    void contoursTurnedOffDrawNothing();
    void deletingTheMapWhileItTracesIsSafe();

private:
    QCPColorMap* mapWithData(const QVector<double>& x, const QVector<double>& y,
                             const QVector<double>& z);
    QCustomPlot* mPlot = nullptr;
};
