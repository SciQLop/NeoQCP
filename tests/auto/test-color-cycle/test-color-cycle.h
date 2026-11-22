#include "qcustomplot.h"
#include <QtTest/QtTest>

// The colour cycle a theme hands out: a plottable added to an area takes the next colour, and an
// explicit pen keeps its own.
class TestColorCycle : public QObject
{
    Q_OBJECT
private slots:
    void theCycleIsTab10ByDefault();
    void linesTakeTheRectsCycleInOrder();
    void aSecondRectStartsTheCycleAgain();
    void anExplicitPenKeepsItsColour();
    void removingALineLeavesTheOthersOnTheirColour();
    void aThemeChangeRecoloursTheCycle();
    void aWidthOptionKeepsTheCycleColour();
    void aWidthWinsOnAGivenPen();
    void aMultiColumnGraphTakesOneSlotPerColumn();
    void anEqualPenStillBecomesExplicit();
    void curvesTakeTheCycle();
    void aColourMapTakesNoSlot();
    void barsTakeTheirFillFromTheCycle();
    void aFillBetweenFillsInTheCycle();
    void aHistogramTakesOneSlotPerColumn();
    void aMovedPlottableTakesTheNewRectsNextIndex();
    void aWidthOutOfRangeIsReported();
    void aHistogramSourceTakesOneSlotPerColumn();
    void anExplicitFillKeepsItsColour();
    void anEqualBrushStillBecomesExplicit();
    void aPolarGraphTakesTheCycle();
    void aGraphReservesItsColumnsWhenTheSourceArrives();
    void aGraphKeepsItsWidthOnNewColumns();
};
