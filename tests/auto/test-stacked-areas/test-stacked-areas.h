#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPStackedAreas;

class TestStackedAreas : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void recordedAreasCarryColumnColours();
    void oneFillPerRunOfEqualLook();
    void upperEdgePenIsDrawnOnlyWhenSet();
    void denseRowsAreReducedPerPixelColumn();
    void clickSelectsTheRowUnderThePointer();
    void rectangleSelectsRowsByKey();
    void rangesCoverTheStack();
    void nanCountsAsNothing();
    void emptyDataHasNoRange();
    void oneRowHasItsStackRange();
    void logAxisRangeStaysPositive();
    void legendHasOneRowPerColumn();
    void replacingColumnsUpdatesTheLegend();
    void anotherLegendFollowsTheColumns();
    void feedReplacesTheRows();
    void aPanKeepsTheRecording();
    void mismatchedColumnsAreRefusedAndChangeNothing();
    void valueAtReturnsTheColumnsOwnValue();
    void aPanKeepsTheDenseRecording();
    void aNewWindowPutsTheSameRowsTogether();
    void areasWithoutDataKeepTheirLegendRow();
    void aClickFollowsTheEdgeOnALogAxis();
    void pixelColumnsAreOnePixelOnEveryLogBase();

private:
    QCustomPlot* mPlot = nullptr;
    QCPStackedAreas* mStacked = nullptr;
};
