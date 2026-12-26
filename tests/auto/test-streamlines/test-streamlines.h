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
    void densityAddsLines();
    void costDoesNotFollowTheGrid();
    void panAndZoomReuseTheRecording();
    void clickSelectsTheField();
    void rangesCoverTheGrid();
    void emptyDataHasNoRange();
    void onePointGridHasItsPointRange();
    void logAxisRangeStaysPositive();
    void legendHasARow();
    void setDataReplacesTheField();
    void mismatchedGridsAreRefusedAndChangeNothing();
    void invalidDensityIsRefused();

private:
    QCustomPlot* mPlot = nullptr;
    QCPStreamlines* mLines = nullptr;
};
