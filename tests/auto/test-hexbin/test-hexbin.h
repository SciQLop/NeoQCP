#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPHexbin;

class TestHexbin : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void binsFollowTheNearestCentre();
    void countsAddUpToTheFinitePoints();
    void thirdColumnGivesTheMean();
    void hexagonsAreRegularOnScreenAndFixedAfterPan();
    void logAxisHexagonsAreRegularInTheAxisSpace();
    void minimumCountHidesSmallBins();
    void theColoursFollowTheMinimumCount();
    void coloursFollowTheRectScale();
    void legendHasARow();
    void rangesSkipBadRows();
    void feedAndSetDataReplaceTheSamples();
    void mismatchedInputIsRefused();
    void invalidOptionsAreRefused();
    void columnsSpanTheDataWhateverTheRangesAtTheCall();
    void latticeIndexRefusesHugePixelOffsets();
    void sameColourBinsHaveNoPaleSeam();
    void seeThroughCellsHaveNoOutline();
    void aSlotMayDeleteTheHexbin();
    void hexagonsAreRegularInTheRectTheyAreFirstDrawnIn();
    void anExportFitsTheColoursBeforeItPaints();
    void aRangeSetBeforeTheBinsStays();
    void aHexbinMovedToARectWithoutASizeIsBinnedThere();
    void aLogScaleKeepsTheRequestedFit();
    void aFitAskedOutsideAPlotIsMade();
    void theColoursFitTheFinalBins();
    void newDataKeepTheHexagonsUntilTheNewOnesCome();
    void theThirdColumnReducesAsAsked_data();
    void theThirdColumnReducesAsAsked();

private:
    QCustomPlot* mPlot = nullptr;
    QCPHexbin* mHexbin = nullptr;
};
