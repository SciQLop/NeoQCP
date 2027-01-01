#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

//! Wind barbs, pies, resetView(), tight exports, broken axes, cubic interpolation and the crosshair.
class TestExtras : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void aBarbHasTheShapeOfMatplotlibs_data();
    void aBarbHasTheShapeOfMatplotlibs();
    void barbsPointWhereTheWindComesFrom();
    void calmIsACircle();
    void aBarbLengthIsRefused();
    void aPieHasTheSharesOfItsValues();
    void aLabelGoesWithItsWedge();
    void aWedgeMovesOutward();
    void aFullRingDoesNotMove();
    void badPiesAreRefused();
    void theViewGoesBackToBeforeTheMouse();
    void aRangeTheProgramSetsIsTheNewHome();
    void theViewFollowsTheDataAgain();
    void aFollowerGoesHomeWithItsSource();
    void aLinkedAxisForgetsItsHome();
    void aPlotDeletedByItsTightExport();
    void aTightPictureHasNoEmptyBorder();
    void tightVectorFilesAreAsSmall();
    void theClipboardHoldsThePicture();
    void aBrokenAxisShowsItsRanges();
    void theGridAfterABrokenAxisIsWhole();
    void badBrokenAxesAreRefused();
    void aCubicPassesThroughTheCentres();
    void aCubicIsExactOnAParabola();
    void aCubicDoesNotReachAcrossAGap();
    void theTwoInterpolationPropertiesAgree();
    void theCrosshairFollowsTheMouse();
    void theCrosshairSnapsToItsGraph();
    void theCrosshairSurvivesItsGraph();
    void theCrosshairWritesACellsValue();

private:
    QCustomPlot* mPlot = nullptr;
};
