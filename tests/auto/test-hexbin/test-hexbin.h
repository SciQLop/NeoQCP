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

private:
    QCustomPlot* mPlot = nullptr;
    QCPHexbin* mHexbin = nullptr;
};
