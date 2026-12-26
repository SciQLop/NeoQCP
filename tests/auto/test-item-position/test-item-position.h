#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestItemPosition : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void viewportRatioAndRatioOffsetRoundTrip();
    void axisRectAbsoluteIsOffsetByAxisRectOrigin();
    void axisRectAbsoluteFollowsAxisRectOnResize();
    void axisRectAbsoluteSetPixelPositionRoundTrips();
    void axisRectAbsoluteRespectsParentAnchor();
    void absoluteRemainsWidgetRelative();
    void textRotatedHitTest();
    void textAnchorParentDeletedKeepsPlace();
    void oneAxisAnchoredTextFollowsItsAnchor();
    void axisRectAbsoluteTextFollowsTheAxisRect();
    void parentDeletedBeforeAnyFrameKeepsPlace();
    void farOffscreenItemsDoNotOverflow_data();
    void farOffscreenItemsDoNotOverflow();
    void setRefusedAnchorIsReported();
    void aPositionConvertsToItsAnchor();
    void mixedPlotCoordinatePairsKeepTheKeyAndValueRole();
    void setPixelPositionWithAVerticalKeyRoundTrips();
    void nanCoordsGiveZeroPixel_data();
    void nanCoordsGiveZeroPixel();
    void positionMemberIsAHandle();
    void memberHandleReadsNoneAfterRemoval();
    void memberHandleReadsNoneRightAfterRemoval();
    void attachingToARemovedItemsAnchorReports();
    void anchorOffsetKeptPastRemovalIsRefused();
    void parentAnchorTakesAHandle();
    void deadPositionAsParentAnchorIsRefused();

    void aFunctionAnchorFollowsData();
    void aFunctionAnchorWithAPixelOffset();
    void anAnchorResolvedDuringAPaintKeepsTheOuterFrame();
    void anAnchorMadeBeforeThePlot();
    void aPositionlessItemOnASystemAreaMeasuresInItsSystem();
    void aPositionHangingFromAFunctionAnchorRepaintsWhenItMoves();
    void axesAndAreasOfAnotherPlotAreRefused();

private:
    QCustomPlot* mPlot = nullptr;
};
