#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPBubbles;

class TestBubbles : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void recordedDiscsGoBigToSmall();
    void recordedColoursFollowTheValues();
    void areaGrowsWithSize();
    void sizeRangeCanBeFixed();
    void clickSelectsTheSmallBubbleOnTop();
    void rectangleSelectsRowsInTheRect();
    void rangesCoverTheDrawableBubbles();
    void nanSizeIsIgnored();
    void emptyDataHasNoRange();
    void oneBubbleHasItsPointRange();
    void logAxisRangeStaysPositive();
    void legendSizeRowsFollowTheMapping();
    void legendSizeRowsAreReplaced();
    void anotherLegendRowsFollowTheMapping();
    void legendRowsFollowAddedRows();
    void bubbleReachingIntoTheViewFromOutside();
    void feedReplacesRows();
    void setDataReplacesRows();
    void aPanKeepsTheRecording();
    void mismatchedDataIsRefusedAndChangesNothing();
    void mismatchedShortcutColumnsAreRefused();
    void invalidSizeRangeIsRefused();
    void bubblesOnAPolarArea();
    void bubbleBesideALogViewIsDrawn();
    void onlyColouredBubblesShowAColourBar();
    void bubblesWithoutColoursFollowTheSharedScale();
    void legendDiscsAreWhole();

private:
    QCustomPlot* mPlot = nullptr;
    QCPBubbles* mBubbles = nullptr;
};
