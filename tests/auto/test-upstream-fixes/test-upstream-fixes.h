#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

//! Bugs that QCustomPlot 2.1.2 fixed, and that NeoQCP still had.
class TestUpstreamFixes : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void removedPlottableLeavesEveryLegend();
    void itemsOfAnAxisRectWithAnItemOnNoAxis();
    void clickReachesWhatLiesBehindAnUnselectableKind();
    void clickOnASelectedLabelWithALargerFont();
    void hugeRangesOfTheTickers_data();
    void hugeRangesOfTheTickers();
    void hugeTimesAreWrittenInFull();
    void itemsFarOutsideTheView_data();
    void itemsFarOutsideTheView();
    void itemsAcrossTheWholeView_data();
    void itemsAcrossTheWholeView();
    void denseScattersOfEqualOrMissingValues();
    void denseScattersAreThinnedOutNextToMissingValues();
    void aMissingPointHasNoScatter();
    void scaledPixmapItemOfAHighDpiPixmap();
    void axisEndingHasTheBasePen();
    void shortCandlesAtTodaysDate();
    void candlesOfUnusableTimes();

private:
    QCustomPlot* mPlot = nullptr;
};
