#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestLegendPlacement : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void theLegendGoesWhereItCoversLeast();
    void aLineThatOnlyPassesCounts();
    void aGapInALineCoversNothing();
    void theLegendStaysWhenNoPlaceIsBetter();
    void barsAndBinsCount();
    void aDragMovesTheLegendAndKeepsItInside();
    void aFixedLegendDoesNotMove();
    void bestAgainAfterADrag();
    void aClickHidesAndShowsAPlottable();
    void aClickOnALineRowHidesThatLine();
    void aClickOnAGroupRowHidesTheGroup();
    void aDragIsNotAClick();
    void clicksHideNothingUnlessAsked();
    void aRectsLegendTakesItsRows();
    void aRemovedPlottableLeavesTheRectsLegend();
    void aPlottableThatChangesRectTakesItsRowAlong();
    void aGroupRowFollowsItsFirstMember();
    void aRemovedRectGivesTheNextRowsToThePlot();
    void aPlotWithoutALegendDoesNotTakeTheRects();

private:
    QCustomPlot* mPlot = nullptr;
};
