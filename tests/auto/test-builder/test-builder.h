#include <QtTest/QtTest>
#include "qcustomplot.h"

class TestBuilder : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void addGraphWithData();
    void addWithoutData();
    void handleIsTheHandle();
    void oneChainOneRepaint();
    void deadHandleSettersReportMisuse();
    void slotDeletesMidChain();
    void setAxesByRole();
    void setAxisRectAndLayerAreChecked();
    void addUserSubclass();
    void aSubclassWithoutQObjectIsFoundByItsType();
    void addRefusedDuringTeardown();
    void addRefusedWithoutAxisRect();
    void addPutsOneLegendRow();
    void withReachesAnySetter();
    void setterSlotDeletesInsideTheSetter();

    void addEveryPlottable_data();
    void addEveryPlottable();
    void addEveryItem_data();
    void addEveryItem();
    void addAxisToRect();
    void addOnAnArea();
    void addLayoutParts();
    void addToTakenCellIsRefused();
    void groupsOwnedByPlot();
    void groupHandlesSetAndAddMembers();
    void barsHandleGroupsAndStacks();
    void takeAndReAdd();
    void takeAndReAddItem();
    void takeColorMapLeavesScale();
    void takeBarsLeavesGroupAndStack();
    void takeDeadHandle();
    void takeForeignObject();
    void takeDuringTeardown();
    void addUserBuilt();
    void aPlotWithoutAnAxisRectRefusesAPlottable();
    void aTakenPlottableJoinsTheNextPlot();
    void tracerGraphIsClearedOnTake();
    void takenPointerDeletedIsClean();
    void addIntervalsWithBadColumnsLeavesThePlotUnchanged();
    void takeCutsAnchorsBothWays();
    void takeCutsOutboundAnchorLinks();
    void pixelPositionOfATakenItemIsNull();
    void addPlottableDuringTeardownIsRefused();
    void anItemWithoutAxisRectJoinsUnbound();
    void layoutCellsFarBeyondTheGridAreRefused();
    void takenPipelinePlottablesOutliveTheirPlot();
    void errorBarsTakeTheirPlottableByHandle();
    void tracerTakesItsGraphByHandle();
    void richTextHandleKeepsTheTextSetters();
    void multiGraphScatterColoursChangeTheDrawing();
    void addPolar();
    void takeAndAdoptAPolarGraph();
    void takePolarGraph();
    void addPolarGraphWithoutRadialAxisIsRefused();
    void deletedPolarGraphLeavesNoLegendRow();
    void takePolarGraphRefusals();
    void takenPolarGraphOutlivesItsPlot();
    void orphanedPolarGraphCanBeTaken();
    void takeGraphClearsTracers();
};
