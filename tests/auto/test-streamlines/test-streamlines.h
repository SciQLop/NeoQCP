#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPStreamlines;

class TestStreamlines : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void recordedLinesHaveArrowHeads();
    void arrowHeadsUsePixelOffsets();
    void densityAddsLines();
    void costDoesNotFollowTheGrid();
    void aPanReusesTheRecordingAndAZoomTurnsTheHeads();
    void clickSelectsTheField();
    void rangesCoverTheGrid();
    void emptyDataHasNoRange();
    void onePointGridHasItsPointRange();
    void scaledXKeepsTheLinesScaled();
    void linesIntegrateBothWaysFromTheSeed();
    void anOrbitCloses();
    void descendingGridsAreAccepted();
    void linesStopAtNaN();
    void logAxisRangeStaysPositive();
    void legendHasARow();
    void setDataReplacesTheField();
    void mismatchedGridsAreRefusedAndChangeNothing();
    void invalidDensityIsRefused();
    void headsPointAlongTheLineOnScreen();
    void theHeadSitsHalfwayOnScreenOnALogAxis();
    void recordingsShareTheLines();
    void noLineIsNearAnother();
    void aLineIsLongWhereTheFieldIsSmooth();
    void aWeakFieldHasTheSameLines();
    void aWorkerTracesTheLines();
    void aFieldTakenAwayWhileItIsTracedLeavesNoLines();
    void anExportHasTheLinesAtOnce();
    void readingTheLinesGivesThoseOfTheLastChange();

private:
    QCustomPlot* mPlot = nullptr;
    QCPStreamlines* mLines = nullptr;
};
