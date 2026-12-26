#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPPolarArea;
class QCPPolarColorMap;

class TestPolarColorMap : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void shortcutBuildsOneSource();
    void pixelsFollowTheirCells();
    void theColourBarTakesItsRoomOnce();
    void nanCellIsTransparent();
    void anglesWrapAndTheTurnHasNoGap();
    void logDataScaleMapsColours();
    void minMaxFollowTheSource();
    void exportDrawsAtItsOwnResolution();
    void colourScaleJoinsRescalesAndHides();
    void mismatchedGridIsRefused();
    void feedReplacesTheSource();
    void exportAtScaleTwoUsesDevicePixels();
    void oldImageFollowsTheMovedDisc();
    void perAngleRadiiColourTheirCells();
    void logRadialAxisBordersAreGeometric();
    void shortcutSortsDescendingAnglesAndRadii();
    void onlyThisPlottableGetsItsFirstFrame();
    void hitTestNeedsADrawnCellInsideDisc();
    void aMapOfPartOfTheTurnShowsEveryCell();
    void newDataIsAnnouncedOnceItIsThere();
    void theAxesAreAboveTheMap();
    void theMapReachesTheRimAllAround();

private:
    QCustomPlot* mPlot = nullptr;
    QCPPolarArea* mArea = nullptr;
    QCPPolarColorMap* mMap = nullptr;
};
