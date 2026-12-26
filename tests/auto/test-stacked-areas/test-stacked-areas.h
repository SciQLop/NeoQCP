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
    void clickSelectsTheRowUnderThePointer();
    void rectangleSelectsRowsByKey();
    void rangesCoverTheStack();
    void nanCountsAsNothing();
    void emptyDataHasNoRange();
    void oneRowHasItsStackRange();
    void logAxisRangeStaysPositive();
    void legendHasOneRowPerColumn();
    void replacingColumnsUpdatesTheLegend();
    void feedReplacesTheRows();
    void aPanKeepsTheRecording();
    void mismatchedColumnsAreRefusedAndChangeNothing();
    void valueAtReturnsTheColumnsOwnValue();

private:
    QCustomPlot* mPlot = nullptr;
    QCPStackedAreas* mStacked = nullptr;
};
