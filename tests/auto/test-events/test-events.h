#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPEvents;

class TestEvents : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void recordedTicksStandOnTheirLines();
    void clickSelectsTheEventRow();
    void rectangleSelectsRowsInTheRect();
    void rangesCoverTheTicks();
    void nanLineIsIgnored();
    void emptyDataHasNoRange();
    void oneEventHasItsTickRange();
    void logKeyAxisRangeStaysPositive();
    void legendHasARow();
    void feedReplacesRows();
    void setDataReplacesRows();
    void aPanKeepsTheRecording();
    void aZoomRecordsAgain();
    void manyEventsCostThePlotWidth();
    void selectedEventUsesTheSelectionDecorator();
    void selectedEventSharesItsPixelWithAnUnselectedOne();
    void mismatchedOffsetsAreRefusedAndAddNothing();
    void mismatchedDataIsRefusedAndChangesNothing();
    void aNegativeLogAxisDrawsItsEvents();

private:
    QCustomPlot* mPlot = nullptr;
    QCPEvents* mEvents = nullptr;
};
