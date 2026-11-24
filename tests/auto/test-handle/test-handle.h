#include "qcustomplot.h"
#include <QtTest/QtTest>

class TestHandle : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void handleTestsFalseAfterDelete();
    void handleOutlivesPlot();
    void aHandleConnectsLikeTheObject();
    void connectingADeadHandleWarns();
    void aHandleConvertsToItsPointer();
    void aDerivedHandleConvertsToABaseHandle();
    void handlesHashAndCompare();
    void aHandlePrintsToQDebug();
    void ifOnAHandleIsNotAmbiguous();
    void aRawPointerDoesNotMakeAHandleImplicitly();
    void aHandleTakesPartInTheAmbiguityMatrix();
    void pointerListHelper();
    void thePlotHandsOutHandles();
    void aDeletedDefaultAxisTestsFalse();
    void aDeletedLegendTestsFalse();
    void addGraphReturnsTheSameHandleAsAdd();
    void aConstructedGraphIsInTheGraphList();
    void theLayoutHandsOutHandles();
    void theAxesHandOutHandles();
    void theLegendHandsOutHandles();
    void theLayersHandOutHandles();
    void theSystemsAndPolarHandOutHandles();
    void theAxisFollowersAreHandles();
    void thePolarGraphsAreHandles();
    void libraryOnlyPlumbingIsNotPublic();
    void thePlottablesHandOutHandles();
    void theItemsHandOutHandles();
    void everyObjectPropertyReadsThroughQObjectProperty();
    void handleAsCast();
    void handleRemove();
    void removeThroughAConstHandle();
    void deadHandleReportsMisuse();
    void aChainedSetterOnADeadHandleReportsTheSetter();
    void aGetterWhoseTargetWasDeletedChainsIntoOneMisuse();
    void anAxisGetterAndItsBaseGetterAgree();
    void aRefusalInsideAChangeNamesTheSetter();
    void aGridOfADeadAxisHandleReportsItsSetter();
    void aRefusedLayerNamesTheOpsMethod();
    void aGridHandleChains();
    void itemHandlesChainTheBaseSetPen();
    void itemPositionsAndAnchorsArePartHandles();
    void aPartHandleOfADeletedItemReportsOnceAndChangesNothing();
    void theDataInterfaceIsAPartHandle();
    void theSelectionDecoratorIsAPartHandle();
    void aPartHandleOfADeletedPlottableReportsOnce();
    void theGraphDataSourcesArePartHandles();
    void theColourMapDataIsAPartHandle();
    void theColourMap2GridIsAPartHandle();
    void theHistogram2DSamplesAreAPartHandle();
    void theHistogram1DBinsAreAPartHandle();
    void partHandlesOfDeletedPlottablesReportOnce();

    void aPartHandleIsNotAPointer();
    void partHandlesHashAsTheirPart();
    void aCrossItemAnchorHandleKeepsTheAnchorsOwnItem();
    void aSelectionDecoratorHandleFollowsItsReplacement();
    void aColourMapDataHandleFollowsItsReplacement();
    void aGraphDataSourceHandleFollowsItsData();
    void aColourMap2SourceHandleFollowsItsData();
    void aHistogram2DSourceHandleFollowsItsData();
    void aHistogramBinsHandleFollowsTheNextPass();
    void aParentAnchorHandleThatIsDeadChangesNothing();
    void anEmptyAnchorHandleDetachesThePosition();
    void anEmptyPartHandleOnALiveOwnerHasItsOwnMessage();
    void aDrawnDataSourceHandleFollowsRebuiltBins();
    void anAnchorHandleOfADyingItemReportsMisuse();

    void removeAxisThroughHandle();
    void removeLayerThroughHandle();
    void removeAxisRectThroughHandle();
    void noRemoveOnWidgets();
    void removeLooseLayoutElement();
    void removeLastAxisRectThenAddIsRefused();

    void axisAddedOnThePlotStacksOnItsSide();
    void anAxisComesFromARect();
    void colorKeepsPenWidthAndStyle();
    void aNullAxisInARangeListIsRefused();
    void axesChainTheirSetters();
    void anInsetAlignmentTakesAHandle();
    void gettersChainTheirSetters();
    void everyGetterChainsItsOwnSetters();
    void aNewAxisPaintsOnTheFirstReplot();

    void thePlotOwnershipTakesHandles();
    void thePlottableWiringTakesHandles();
    void theAxisPlacementTakesHandles();
    void theAxisRectInteractionTakesHandles();
    void theAxisLinkTakesHandles();

    void aPlottableKeepsItsHooksHidden();
    void aRangeAxisListWithADeadEntryChangesNothing();
    void aHandleKeepsItsDeadStateThroughACast();
    void anEmptyHandleIsNotADeadOne();
    void aRemovedAxisLeavesTheRangeLists();
    void aDeletedAxisLeavesNoRangeAxis();
    void aGetterKeepsTheDeadStateOfItsTheme();
    void anAxisRatioNeedsALiveAxis();
    void aPositionTakesHandles();
    void anItemClipTakesHandles();
    void aTracerTakesAHandleGraph();
    void aDataLocatorTakesHandles();
    void anAlignmentGroupTakesHandles();
    void aBarsGroupTakesHandles();
    void aColorMappedTakesHandles();
    void anErrorBarsAndAGroupTakeHandles();
    void thePolarAxesTakeHandles();
};
