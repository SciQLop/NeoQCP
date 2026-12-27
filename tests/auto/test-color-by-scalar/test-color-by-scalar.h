#pragma once
#include <QtTest/QtTest>
#include <memory>
#include <vector>

class QCustomPlot;
class QCPDataSource;

class TestColorByScalar : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void setLineStyleInvalidatesLineCache();

    void linesInDataIndexedMatchesPlainAndMarksGaps();
    void thinnedLinesInDataValuesComeFromTheirIndex();
    void defaultIndexedImplementationMatchesSoA();
    void defaultIndexedImplementationHandlesAnEmptyWindow();
    void rowMajorIndexedMatchesSoA();

    void l1OriginPointsAtEachBinsExtremes();
    void l1WithoutOriginBuildsNone();
    void l1ParallelOriginEqualsSerial();
    void l2OriginComposesThroughL1AndCompacts();

    void stepIndexMapsFollowTheTransforms();

    void mapperBucketsLinearLogNaNAndGaps();
    void mapperGenerationBumpsOnEverySetter();
    void colorValuesOfTheWrongLengthAreRefused();
    void sameSizeDataRefreshKeepsColorValues();
    void inPlaceResizeAppliesTheColorSizeRule();
    void firstColoringRebuildsL1OnceWithOrigin();

    void deferredSetColorValuesUsesThePendingSourceSize();
    void turningTheDeferredSwapOffKeepsThePendingColours();
    void deferredCommitAppliesTheColorSizeRule();
    void deferredCommitJoinsTheRectScale();
    void toBucketClampsHugeAndInfinitePositions();
    void wrongLengthOnColouredGraphLeavesItUncoloured();
    void aNewerStagedSourceDropsTheStagedColours();
    void uncolourRoutesDiscardAPendingStash();
    void coloredLineRendersTheGradient();
    void coloredRunsMeetWithButtEndsOnExport();

    void coloredDashedLineRendersTheGradient();
    void coloredStepLineRendersTheGradient();
    void coloredImpulsesRenderTheGradient();
    void coloredImpulsesFollowThePanOffset();
    void plainImpulsesFollowThePanOffset();
    void nanScalarLeavesAGap();

    void exportAfterOnscreenPanUsesCurrentPixelsNotStaleOffset();

    void scatterEntriesKeepTheirOwnSizeAndMode();
    void coloredScatterStagesColoursPerMarker();
    void coloredMarkersTakeTheirPointsColour();

    void coloredLegendLineShowsTheGradient();

    void aColouredLineShowsItsRectScale();
    void aLineFollowsItsScale();
    void aColouredLineTakesSymlog();
    void rescaleSeesALine();
    void theBoundsAreOnTheSideOfZeroTheLogScaleShows();
    void aCurveFollowsItsScale();

    void coloredGraphDrawnFromL2KeepsIndicesConsistent();

    void multiGraphScatterColoursFollowTheirPointAcrossBreaks();
    void firstColouredCommitSlotDeletingTheGraphIsSafe();
    void colourValuesAreCompleteBeforeTheColourScaleSignal();
    void uncolouringIsCompleteBeforeTheColourScaleSignal();
    void colourSlotDeletingTheLineIsSafe();
    void aTakenColouredLineJoinsItsNewPlotsScale();
    void newDataKeepsAnUncolouredLinesChosenScale();
    void newColoursNeedNoJobWhenTheRowNumbersAreThere();
    void anExportHasTheColoursSetWhileTheSummaryIsLate();
    void newDataAfterUncolouringStopsTheOriginRequest();
    void aCurveGivenDataOfAnotherSizeDropsItsColours();
    void aCurveWithMoreRowsThanColoursHidesTheBar();
    // The scale choice (the rect's, the user's, none) survives every automatic path.
    void anOptOutBeforeColourValuesSticks();
    void anOptOutSurvivesUncolouring();
    void aColouredGraphsOptOutSurvivesAMove();
    void aCurvesUserScaleSurvivesAResize();

private:
    QCustomPlot* mPlot = nullptr;
    static std::shared_ptr<QCPDataSource> makeSource(
        std::vector<double> keys, std::vector<std::vector<double>> columns);
};
