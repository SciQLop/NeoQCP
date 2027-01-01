#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPViolin;

class TestViolin : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void rowsHoldTheSamplesSummary();
    void duplicateKeysKeepTheirOwnDensities();
    void rowWithoutSamplesDrawsNoDistribution();
    void binnedDensityMatchesTheDirectSum();
    void scottBandwidthUsesNMinusOneVariance();
    void recordedBodyHasDensityPoints();
    void marksFollowTheOptions();
    void bandwidthChangesTheDensity();
    void clickSelectsTheViolinRow();
    void rectangleSelectsRowsInTheRect();
    void rangesCoverTheViolins();
    void nanAndEmptySamplesAreSkipped();
    void emptyDataHasNoRange();
    void oneSampleHasItsPointRange();
    void logAxisRangeStaysPositive();
    void legendHasARow();
    void feedReplacesRows();
    void setDataAndAddDataReplaceAndAddRows();
    void aPanKeepsTheRecording();
    void mismatchedSamplesAreRefusedAndChangeNothing();
    void mismatchedShortcutKeysAreRefused();
    void invalidOptionsAreRefused();
    void namesUseTheCategoryAxis();
    void anOutlierIsInsideTheViolin();
    void addedRowsKeepTheOtherDensities();
    void removedKeysTakeTheirSamplesAlong();
    void rowsWithAndWithoutSamplesShareAKey();
    void aSlotMayDeleteTheViolinThatTakesData();
    void meanAndExtremaAreMarked();

private:
    QCustomPlot* mPlot = nullptr;
    QCPViolin* mViolin = nullptr;
};
