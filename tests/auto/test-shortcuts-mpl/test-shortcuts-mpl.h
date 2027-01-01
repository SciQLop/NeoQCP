#pragma once

#include <QtTest/QtTest>

#include "qcustomplot.h"

//! The matplotlib-named one-call shortcuts of an axis rect: each returns a live handle of its type
//! with its data and options in it, and refuses a foreign axis with one report. The statistics a
//! box plot draws are tested on their own.
class TestShortcutsMpl : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void barKeepsDataAndOptions();
    void scatterDrawsMarkersWithoutALine();
    void errorbarRunsBetweenValueAndErrorBounds();
    void errorbarDrawsTheLineThroughTheValues();
    void errorbarBoundsFormKeepsBoundsAsGiven();
    void aDeadAxisHandleIsRefusedWithOneReport();
    void errorbarWithMismatchedErrorsIsRefused();
    void histBinsItsSamples();
    void histTakesItsNormalizationAndRange();
    void histLeavesNaNOut();
    void histOfNoSamplesIsEmpty();
    void histOfIdenticalSamplesHasOneBin();
    void boxplotComputesQuartilesAndOutliers();
    void boxplotLeavesOutKeysWithoutFiniteSamples();
    void boxplotWithUnequalKeysAndSamplesIsRefused();
    void boxplotFromStatisticsKeepsThem();
    void curveKeepsItsParametricData();
    void candlestickKeepsStyleAndWidth();
    void foreignAxesAreRefusedWithOneReport();
    void boxStatsMatchMatplotlib();
    void boxStatsOfNoFiniteSampleIsNone();
    void boxStatsOfExtremeSamples();
    void candlestickWithoutOptionsDraws();
    void errorbarIsOneLegendEntryWithHiddenBounds();
    void axvlineIsAStraightLineThroughTheKey();
    void axhlineIsAStraightLineThroughTheValue();
    void axvspanIsAVerticalBandBetweenTwoKeys();
    void axhspanIsAHorizontalBandBetweenTwoValues();
    void rectJoinsItsCorners();
    void arrowPointsFromStartToEndWithASpikeHead();
    void tracerFollowsItsGraphAtAKey();
    void tracerRefusesAGraphThatIsNotOnThisRect();
    void tracerWithoutOptionsTakesTheItemDefaults();
    void tracerFollowsACurveAtItsT();
    void tracerRefusesATargetItCannotFollow();
    void movedVectorsAreMovedIntoTheShortcut_data();
    void movedVectorsAreMovedIntoTheShortcut();
    void copiedVectorsAreLeftAlone();
    void itemsKeepWhatTheirOptionsLeaveOut();
    void aTextTypesetsItsFormula();
    void boxplotNotchesMatchMatplotlib();
    void aNotchNeedsTheSamples();
    void barsFitWithTheirWidthBeforeTheFirstReplot();
    void newNotchesAreAnnounced();
    void notchesGoWithTheirBoxes();
    void stemsStandOnTheirBaseline();
    void aStemBaselineHoldsInTheFit();
    void aLogAxisStemStandsOnABaselineItShows();
    void kdeMatchesScipy_data();
    void kdeMatchesScipy();
    void kdeIsFilledOrLines();
    void kdeRefusesWhatHasNoDensity();

private:
    QCustomPlot* mPlot = nullptr;
};
