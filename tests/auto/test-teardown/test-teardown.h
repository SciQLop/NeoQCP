#ifndef NEOQCP_TEST_TEARDOWN_H
#define NEOQCP_TEST_TEARDOWN_H

#include <QtTest/QtTest>

#include <functional>

#include "qcustomplot.h"

//! The slot the table's per-signal connections run. A Q_OBJECT, so moc gives the QMetaMethod that
//! QObject::connect(sender, signal, receiver, method) needs to reach one signal at a time: Qt has
//! no functor form for a signal named by its QMetaMethod.
class TeardownRelay : public QObject
{
    Q_OBJECT

public:
    explicit TeardownRelay(QObject* parent = nullptr) : QObject(parent) { }

    std::function<void()> ask;
    //! How many signals the object under test emitted itself. A plain delete must leave it at 0:
    //! its destructor blocks its own signals first (see QCPTeardown).
    int ownSignals = 0;
    //! Set when the object is gone. A report the library holds past a removal arrives then, and a
    //! dead handle is by design (the review's M4): the slot asks nothing.
    const QPointer<QObject>* alive = nullptr;

public slots:

    //! A signal that reaches a slot while the object still exists: it asks for the removal again.
    //! destroyed() is not connected here: it runs from ~QObject, when the object's own parts are
    //! gone and a slot can only find a dead handle.
    void askAgain()
    {
        if (ask && alive && !alive->isNull())
            ask();
    }

    void sawOwnSignal() { ++ownSignals; }
};

// One row per concrete type the user can make: while its destruction runs, a slot asks the library
// to remove it again, through every public path. Nothing may be reported, and the owner must stay
// consistent. The table lives in test-teardown.cpp.
class TestTeardown : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void aRemovalAskedForWhileTheObjectDiesIsQuiet_data();
    void aRemovalAskedForWhileTheObjectDiesIsQuiet();

    void aDeletionWithoutAPlotLeavesItsOwnerClean_data();
    void aDeletionWithoutAPlotLeavesItsOwnerClean();

    void aDeletionWithoutAPlotReportsNothing_data();
    void aDeletionWithoutAPlotReportsNothing();

    void aDeletionAfterThePlotLetGoLeavesItsOwnerClean_data();
    void aDeletionAfterThePlotLetGoLeavesItsOwnerClean();

    void anAxisAddedToARectBeingDestroyedIsRefused();
    void aFrameAskedOfARectBeingDestroyedAddsNothing();
    void aRadialAxisAddedToAnAreaBeingDestroyedIsRefused();
    void anInsetAddedToARectBeingDestroyedIsRefused();
    void aPartAskedOfARectBeingDestroyedAddsNothing();
    void anItemPositionReboundToTheAxesOfARectBeingDestroyedIsQuiet();
    void anItemOfARemovedRectLeavesWithItAndIsFreedAfter();
    void aDyingDependentJoinsNoList();
    void aDyingPlottableJoinsNoGroup();
    void aPolarPartIsOnlyMadeByItsArea();
    void aLinkAskedOfADyingAxisIsQuiet();
    void anAnchorAskedOfADyingItemIsQuiet();
    void anAlignmentGroupGivenADyingMemberTakesNothing();
    void aColourScaleAskedOfADyingScaleSticksToNoPlottable();
    void anAxisMadeOnADyingRectIsNoChildOfIt();
    void aGridAskedOfADyingAxisIsNotMade();
    void aDyingObjectsOwnSignalsAreBlocked();
    void aBarsGroupBeingDestroyedTakesNoMembers();
    void aLayerBeingDestroyedTakesNoLayerable();
    void aPlottableGroupBeingDestroyedTakesNoMembers();
    void aBarsWhoseTeardownStartedIsNotTakenByItsGroup();
    void aDyingBarsIsNotStackedOnALiveOne();
    void aPositionAskedForTheAxesOfADyingAxisIsQuiet();
    void aPlottableAskedForTheSystemOfADyingRectKeepsTheOneItHad();
    void aPositionAskedForTheAreaOfADyingRectKeepsTheOneItHad();
    void anItemAskedForTheClipAreaOfADyingRectKeepsTheOneItHad();
    void anElementAddedToADyingLayoutWhereACellIsTakenIsQuiet();
    void anElementMovedIntoAPlotlessDyingLayoutIsQuiet();
    void aCallIntoAPlotBeingDestroyedIsQuiet();
    void anAlignmentGroupOfDyingMembersIsNotMade();

    void aMovedElementThatIsDyingIsNotTaken();
    void aPlottableAddedToARectWithADyingAxisIsQuiet();
    void aDyingPlottableKeepsItsAxesAndItsSystem();
    void aColourScaleAskedOfADyingPlottableIsNotTaken();
    void aDyingLayerableStaysOnItsLayer();
    void aDyingPlottableLeavesNoLegendRow();
    void aRadialAxisAskedWhileItIsDyingIsNotListed();
    void aRadialAxisAskedOfALiveAreaOfADyingPlotIsNotMade();
    void aParentAnchorOfADyingItemIsRefusedQuietly();
    void anAlignmentGroupGivenADyingPlotlessMemberIsQuiet();
    void aSlotThatDeletesThePolarAreaPlotLeavesItsOtherAxesNothingToAsk();

    void aSlotThatDeletesTheAxisRectLeavesNothingToUnlist();

    void aLayoutWhosePlotDiedDoesNotTidy();

    void aDyingPlottablesPartsAnswerWhileTheyAreAlive();
    void aDyingPlottableStillHandsOutItsLiveDecorator();
    void aFreedPartOfADyingPlottableIsEmpty();
    void aDyingPlottableAskedForALegendRowIsQuiet();
    void aDyingGraphAskedForANonRectSystemIsQuiet();
    void aDyingPolarGraphAskedForACartesianSystemIsQuiet();
    void aGroupGivenAPlotlessMemberTakesNone();
    void aLegendTakesNoRowForADyingPlottable();
    void aDyingItemTakesNoFrame();
    void aRectOfADyingPlotTakesNoPlottable();
    void aLayoutOfADyingPlotTakesNoElement();
    void aPlottableAskedForALegendRowWhileItsPlotDiesIsQuiet();
    void aDrawnGraphsPartsAreQuietWhileItsBaseDestructorRuns();
    void aPlottableAskedForItsRowWhileTheLegendDiesIsQuiet();
    void aGroupedPlottableLeavesItsGroupWhileTheLegendDiesQuietly();
    void aDetachAskedOfADyingPlottableIsAnswered();
    void aLegendTakesNoRowForADyingIntervals();
    void anAlignmentGroupOfALiveMemberOfADyingPlotIsNotMade();
    void aGraphsPartsAreQuietWhileItsPipelineDies();
    void aPlottableAddedWhileItsLegendDiesIsQuiet();
    void aChildOfALivePlotsLastLayerHearsItGo();
};

#endif // NEOQCP_TEST_TEARDOWN_H
