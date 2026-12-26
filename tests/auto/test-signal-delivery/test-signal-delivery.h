#include "qcustomplot.h"
#include <QtTest/QtTest>

class TestSignalDelivery : public QObject
{
    Q_OBJECT
private slots:
    void nestedScopeDeliversAtOutermost();
    void deadSenderSkipped();
    void slotDeletesPlotDuringReplot_data();
    void slotDeletesPlotDuringReplot();
    void replotSignalsSeeConsistentPlot();
    void slotDeletesAxisDuringRescale();
    void removeLayerWhileIntervalsAddsLayer();

    void deletePlotFromBeforeReplotWithHandle_data();
    void deletePlotFromBeforeReplotWithHandle();
    void deletedChildSkipsQueuedEmission();

    void beforeReplotChangesShowInSameReplot();
    void anEditBeforeAReplotAsksForNoSecondOne();
    void afterLayoutSeesExportViewport();
    void deleteLayerWhoseChildSlotDeletesPlot();
    void deleteAxisRectWhoseSlotDeletesPlot();
    void slotDeletesPlotDuringExport_data();
    void slotDeletesPlotDuringExport();
    void deleteInsideOwnEventReportsMisuse();
    void replotFromReplotSignalIsIgnored_data();
    void replotFromReplotSignalIsIgnored();
    void pendingSignalsDieWithThePlot();
    void slotDeletesPlotOnClick();
    void aQueuedClickHandsAnEmptyHandleForADeletedGraph();
    void slotsRunBeforeEventReturns();
    void wheelIgnoredInSlotReachesParent();
    void nestedEventDeliversWhenItReturns();
    void replotSignalOfAWidgetEventRunsInsideIt_data();
    void replotSignalOfAWidgetEventRunsInsideIt();
    void wheelSlotIgnoringAndDeletingThePlotIsSafe();
    void releaseSlotIgnoringAndDeletingThePlotIsSafe();
    void nestedEventKeepsOuterEntriesQueued();
    void deleteLaterAndDeleteDeliverNoTeardownSignals();

    void qcpEmitHoldsUntilTheScopeCloses();
    void noPlotEmitsAtOnce();
    void deadSenderIsNotDelivered();
    void aSenderThatLeftItsPlotStillDelivers();
    void noReceiverEmitQueuesNothing();
    void aWorkerThreadFreesItsQueueWhenItEnds();
    void anEmitAfterTheGuardRanDelivers();

    void rangeSlotSeesTheNewScaleType();
    void slotReenteringTheSetterDeliversInOrder();
    void slotDeletingThePlotDropsTheRestOfTheChain();
    void teardownOpensNoDelivery();
    void aDestroyedPlotDeliversNothing();
    void plottableDestroyedSlotDeletingThePlotIsSafe();
    void itemDestroyedSlotDeletingThePlotIsSafe();
    void clearItemsWithDestroyedSlotDeletingThePlotIsSafe();
    void clearItemsDeliversNoLayerChanged_data();
    void clearItemsDeliversNoLayerChanged();
    void clearedAndRemovedItemsBothHearNoLayerChanged();
    void oneArgumentRangeSlotConnects();
    void slotReenteringAScopedSetterLeavesTheLastSignalCurrent();
    void linkedAxisLastRangeSignalIsItsRange();

    void colorMapGradientSlotDeletingThePlot();
    void spanDragSlotDeletingThePlot();
    void selectionRectSlotDeletingThePlot();
    void anActiveSelectionRectDeletedDirectlyRunsNoUserCode();
    void aDirectlyDeletedAxisReportsTheOffsetAfterItIsGone();
    void groupMembersSlotDeletingThePlot();
    void overlayMessageSlotDeletingThePlot();
    void overlayCollapseSlotDeletingThePlot();
    void plottableSelectionSlotDeletingThePlot();
};
