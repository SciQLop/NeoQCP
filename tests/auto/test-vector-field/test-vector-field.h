#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPVectorField;

class TestVectorField : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void recordedArrowsFollowTheScaleAndAngle();
    void pivotsMoveTheArrow();
    void zeroVectorDrawsADotAndNanDrawsNothing();
    void defaultScaleFitsTheLongestArrowToThePointSpacing();
    void defaultScaleUsesThePointBoxOnEachAxisScale();
    void arrowsInOneRowAreAsLongAsTheirSpacing();
    void arrowsAtOnePlaceHaveALength();
    void defaultScaleIsTheSameAcrossAPan();
    void arrowsFollowVerticalAndReversedAxes();
    void colorsFollowTheLength();
    void keyArrowIsTheLegendRowAndIcon();
    void keyArrowIconFollowsTheScale();
    void arrowReachesIntoTheViewFromOutside();
    void clickSelectsTheArrowRow();
    void rectangleSelectsRowsInTheRect();
    void rangesCoverTheDrawableArrows();
    void emptyDataHasNoRange();
    void oneArrowHasItsPointRange();
    void logAxisRangeStaysPositive();
    void feedReplacesRows();
    void setDataReplacesRows();
    void aPanKeepsTheRecording();
    void aZoomRecordsAgain();
    void mismatchedDataIsRefusedAndChangesNothing();
    void mismatchedShortcutColumnsAreRefused();
    void invalidOptionsAreRefused();
    void settersHavePropertiesAndNotify();
    void aZoomOfEitherAxisFitsTheArrowsAgain();
    void arrowsKeepTheirLengthOverALogPan();
    void aNegativeLogAxisPlacesItsArrows();
    void aPolarAreaRefusesTheField();
    void theLegendFollowsTheKeyArrow();

private:
    QCustomPlot* mPlot = nullptr;
    QCPVectorField* mField = nullptr;
};
