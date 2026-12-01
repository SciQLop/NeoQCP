#ifndef NEOQCP_TEST_RETIRE_H
#define NEOQCP_TEST_RETIRE_H

#include <QtTest/QtTest>

#include "qcustomplot.h"

// One rule: a plot takes an object out of its lists now and hands it to deleteLater. Until Qt runs
// the posted delete the object is still alive, it emits nothing, and a handle to it reads
// GoingAway instead of Gone.
class TestRetire : public QObject
{
    Q_OBJECT
private slots:
    void cleanup();

    void aRetiredObjectLivesUntilTheDeferredDelete();
    void aRetiredHandleReadsGoingAway();
    void aRetiredObjectEmitsNothing();
    void aRetiredObjectsQueuedSignalIsNotDelivered();
    void aJobLandingOnARetiredGraphDoesNothing();
    void aFluentSetterOnARetiredGraphIsQuiet();
    void aRemoveOfARetiredLayerIsQuiet();
    void processEventsInsideAnOperationDoesNotFreeWhatItUses();
    void plotDestructionDeletesPendingRetiredObjects();
    void theRetiredListHoldsOnlyWhatIsStillPending();
    void aRetiredDestructorMayRetireAnotherObject();

    void aGraphRemovedFromASlotIsGoneAtOnce();
    void aClickOnATargetRemovedOnPressIsNotEmitted();
    void aSecondRemoveIsQuiet();

    void aDrawOverrideRemovingTheTopLayerIsSafe();
    void aDrawOverrideRemovingALaterSiblingStillDrawsIt();
    void aLayoutHookRemovingAGraphIsReportedAndSafe();
    void aRemoveFromAnAfterLayoutSlotIsNotReported();
    void aDeleteInABeforeReplotSlotOfAReplotInsideAFlushedSlotIsReported();
    void nestedScopesOfTwoPlotsReportTheInnerPlotsGraph();
    void aPlainDeleteInsideAnOperationIsReported();
    void aPlainDeleteInADeferredSlotIsFine();
    void aPlainDeleteInPlainCodeIsFine();
    void aCascadeOfARetiredOwnerIsNotReported();
    void aCascadeOfARetiredOwnerIsNotReportedWithoutAnOuterScope();
    void aRemoveInsideADrawOverrideIsReportedAndSafe();
    void clearGraphsFromASlotFreesLater();
    void aRemoveFromAnUnscopedBusySlotWaitsForTheEventLoop();
    void aRemoveFromATimerSlotIsSafe();
    void aRemoveThatDeletesThePlotAtALegendRowIsSafe();
    void aRemoveThatDeletesThePlotAtAFirstLegendRowIsSafe();
    void aRemoveThatDeletesThePlotAtAnIntervalsLabelLayerIsSafe();
    void aFillStopsUsingARemovedGraphAtOnce();
    void aLegendRowLeavesWithItsRemovedSubjectAtOnce();
    void aZoomIndicatorForgetsARemovedInsetAtOnce();
    void anAxisRemovedFromASlotIsGoneAtOnce();
    void aLayerRemovedFromASlotIsGoneAtOnce();
    void aLegendRowRemovedFromASlotIsGoneAtOnce();
    void aLayoutClearFromASlotFreesAfterTheOperation();
    void aColourScaleOfAnotherPlotRemovedFromASlotIsSafe();
    void anAlignmentGroupMemberRemovedFromASlotIsSafe();
    void aRemoveThatDeletesAnotherLegendFromARowIsSafe();
    void aBarsGroupRemovalWhoseSlotDeletesThePlotIsSafe();
    void aPlottableGroupRemovalWhoseSlotDeletesThePlotIsSafe();
    void aRemovedLegendStopsBeingThePlotsLegendAtOnce();
    void aPlotlessLayoutRemovalWaitsForTheEventLoop();
    void aPlotlessBarsGroupRemovalWaitsForTheEventLoop();
    void anAxisRemovalWhoseSlotDeletesThePlotFreesTheAxisOnce();
    void aPlotDestroyedWithoutAnEventLoopFreesEverything();
    void aLayoutElementRemovedFromALayoutPassIsReportedAndSafe();
    void aLegendRowLeavesWithAGraphRemovedInADrawAtOnce();
    void aRectDeletedInsideADrawPassIsSafe();
    void aPlotDeletedAfterAPassRemovalFreesEverythingOnce();
    void aLayerReplottedAfterItsOwnDrawRemovedItIsSafe();
    void aPlainlyDeletedCellInALayoutPassIsSkippedAndReported();
    void aPlotDeletedInsideAHitTestPassIsReported();
    void aRectRemovalInsideAPassReportsOnce();
    void aRangeQueryRemovingAGraphIsTreatedTheSameOnScreenAndInAnExport();
    void aHitFromAPlainlyDeletedLayerIsDropped();
    void aRectWithDrawablesDeletedInsideADrawPassIsReportedOnce();
    void aRowForARemovedGraphIsRefusedQuietly();
    void removingAGraphSignalsPlottableRemovedOnce();
    void takingAnItemSignalsItemRemoved();
    void removingAnAxisSignalsAxisRemoved();
    void aLayoutRemoveSignalsElementRemoved();
    void clearGraphsSignalsEachGraph();
    void noRemovedSignalWhileThePlotDies();
    void removingASubLayoutSignalsOnceFromItsParent();
    void removingAnAxisRectSignalsItsPlottables();
    void removingAnAxisRectSignalsItsInsets();
    void takingAPlottableSignalsPlottableRemoved();
    void aLayoutTakeAnnouncesTheElement();
    void aLegendAnnouncesEachRowItRemoves();
    void aRewrapAndAMoveBetweenLayoutsStayQuiet();
    void anAreaInsetLayoutCannotBeRemovedOnItsOwn();
    void anAreaInsetLayoutIsLeftAloneOnceItsAreaIsRetired();
    void aQueuedSlotHearsAnItemRemovalWithoutRegistration();
    void everySignalPointerTypeResolvesByName();
    void aLooseDecorationLeavesThroughTheSharedStep();
    void aLooseSubLayoutIsRemovedWithoutReachingItsOwnSlots();
    void removingARadialAxisLeavesItsLayerAndGrab();
    void removingARadialAxisIsAnnounced();
    void removingALayerIsAnnounced();
    void removingAPlottableGroupIsAnnounced();
    void removingABarsGroupIsAnnounced();
};

#endif // NEOQCP_TEST_RETIRE_H
