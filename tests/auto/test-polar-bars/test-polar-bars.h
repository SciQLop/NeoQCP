#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPPolarArea;
class QCPPolarBars;

class TestPolarBars : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void recordedWedgesAreDataPolygons();
    void fullTurnBarIsARing();
    void negativeValuesUseTheBase();
    void outOfRangeBarIsCutAtTheDisc();
    void clickSelectsTheWedgeNotItsBox();
    void rectangleSelectsRowsInTheRect();
    void rangesSkipBadRows();
    void oneBarHasItsGeometryRange();
    void logRadialRangeStaysPositive();
    void aBarPartlyInTheKeyRangeCounts();
    void aBarAcrossTheStartOfTheTurnCounts();
    void legendHasARow();
    void feedReplacesRows();
    void setDataReplacesRows();
    void aRotationKeepsTheRecording();
    void mismatchedDataIsRefusedAndChangesNothing();
    void mismatchedShortcutIsRefused();
    void invalidOptionsAreRefused();
    void ringOutlineDrawsNoSeam();
    void theAngularRangeSaysWhatAFullRingIs();

private:
    QCustomPlot* mPlot = nullptr;
    QCPPolarArea* mArea = nullptr;
    QCPPolarBars* mBars = nullptr;
};
