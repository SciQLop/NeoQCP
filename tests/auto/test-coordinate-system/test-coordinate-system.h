#include "qcustomplot.h"
#include <QtTest/QtTest>

// The coordinate systems an area keeps: one per axis pair, created on demand and owned by the area.
class TestCoordinateSystem : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void onePairOneSystem();
    void aPairMustBelongToTheArea();
    void cartesianTransformIsTheAxes();
    void polarSystemMapsLikeTheArea();
    void polarAreaRatioIsTheDisc();
    void aMixedPositionInAPolarAreaReportsOnce();
    void revisionBumpsOnAnyMappingChange();
    void systemRevisionsAreNeverShared();
    void theIconAsksTheSystem();
    void aPainterIconAsksTheSystemToo();
    void aNonCartesianPlottableRescalesQuietly();
    void aPolarPlottableIsClippedToItsDisc();
    void aDeliberateNullSystemStaysQuiet();
    void aLostSystemReportsOnce();
    void deletingAnAxisDeletesItsSystems();
    void aPlottableTakesASystem();
    void theAxisPairFollowsEveryFrame();
    void twoAddsOnOnePairShareTheSystem();
    void movingBetweenSystemsReRecords();
    void aPlottableOfADeletedSystemIsInert();
    void aDropSystemHookMayDeleteASibling();
    void crossPlotSystemIsRefused();
    void barsAreRefusedInAPolarSystem_data();
    void barsAreRefusedInAPolarSystem();
    void aRecordingPlottableWithNoNeedsJoinsPolar();
    void relationshipsAcrossAreasAreRefused();
    void dualValueAxesKeepTheirRelationships();
    void aMisusedPairIsRefused();
    void aChangedSlotMayDeleteTheAxis();
    void aMovedPlottableFollowsItsNewArea();
    void aTakenPlottableFollowsItsNewPlot();
    void aBracketDecorationNeedsAKeyAxis();
    void rescaleAxesVisitsEveryArea();
    void aRadialFitDoesNotGoBelowZero();
    void axisPlottablesKeepTheirOrder();
};
