#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestDataSource : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    // Algorithm tests
    void algoFindBegin();
    void algoFindEnd();
    void algoKeyRange();
    void algoValueRange();
    void algoValueRangeRestrictionMatchesBruteForce();
    void algoGapsIgnoreRepeatedKeys();
    void algoGapsFollowTheSymlogSpace();
    void algoGapsFollowTheLogSpace();

    // SoA data source tests
    void soaOwningVector();
    void soaViewSpan();
    void soaFindBeginEnd();
    void soaRangeQueries();
    void soaIntValues();
    void soaMismatchedLengthsDegradeToEmpty();
    void multiSoaGapThresholdZeroDisablesGaps();
    void everySourceBreaksItsLinesAlike();
    void thinnedLinesInDataKeepFourPointsPerPixel();
    void indicesFollowTheThinnedPoints();

    // Keeper tests
    void keeperNeedsAChoice();
    void keepHoldsEveryOwner();
    void nullOwnerIsRefused();
    void keepNeedsAtLeastOneOwner();
    void keepRefusesANullOwner();
    void ownsStorageKnowsTheOwningContainers();
    void borrowedSourceNeedsAKeeper();
    void owningSourceTakesNoKeeper();

    // one-column QCPGraph integration tests
    void multiGraphCreation();
    void multiGraphSetDataOwning();
    void multiGraphViewData();
    void viewedBufferLivesWhileTheGraphReadsIt();
    void multiGraphSharedSource();
    void multiGraphAxisRanges();
    void everyNumberTypeIsDrawn();
    void multiGraphLineStyles();
    void multiGraphScatterStyle();
    void multiGraphScatterSkip();
    void multiGraphLineStyleNoneWithScatter();

private:
    QCustomPlot* mPlot = nullptr;
};
