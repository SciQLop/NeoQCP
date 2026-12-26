#include <QtTest/QtTest>
#include "qcustomplot.h"

class TestQCustomPlot : public QObject
{
  Q_OBJECT
private slots:
  void init();
  void cleanup();

  void anEmptyPlotReplotsQuietly();

  void interface_plottables();
  void interface_items();
  void rescaleAxes_GraphVisibility();
  void rescaleAxes_FlatGraph();
  void rescaleAxes_MultipleFlatGraphs();
  void calculateMargin_staleTickVectors();
  void dateTimeTicker_extremeZoomOutNoCrash();
  void escapeCancelsTheSelectionRect();
  void plottableClickReportsTheGraphsDataIndex();
  void plottableAtFillsTheDataPoint();
  void aDataPointPrintsAndCompares();
  void aDefaultDataPointIsAMiss();
  void clickSignalsHandHandles();
  void clickSlotDeletingTheGraphIsSafe();
  void deselectSlotDeletingTheClickedGraphIsSafe();
  void rectDeselectSlotDeletingACandidateIsSafe();
  void clickSlotDeletingTheItemIsSafe();
  void deleteKeySlotDeletingEveryItemIsSafe();
  void keysReachASlot();
  void keyEventHookRunsAroundTheKeySignals();
  void aNestedInputEventLeavesTheOuterOneCurrent();
  void theInputHookWaitsForASlotOnAnInputSignal();
  void aSlotOnASignalOfTheSelectionRectOrATextElementTurnsTheInputHookOn();
  void aTextElementConnectedBeforeItJoinsThePlotTurnsTheInputHookOn();
  void aSelectionRectOfAnotherPlotOrOfNoneIsRefused();
  void aSlotConnectedDuringAnEventGetsTheHookFromThenOn();
  void anEventWhoseSlotDeletesThePlotRunsNoHook();
  void anEventWhoseSlotConnectsThenDeletesThePlotGetsBothHooks();
  void theLibrarysOwnInputConnectionsLeaveTheInputHookOff();
  void aSlotConnectedFromAnotherThreadTurnsTheInputHookOn();
  void inputEventHookRunsAroundTheMouseAndWheelSignals();
  void theFocusPolicyIsStrong();
  void anAcceptedKeyStopsTheDeleteRequest();
  void anIgnoredKeyReachesTheParentWidget();
  void aSlotDeletingThePlotOnKeyPress();
  void moveSlotReplacingTheSelectionRectIsSafe();
  void cancelSlotReplacingTheSelectionRectIsSafe();
  void escapeSlotReplacingTheSelectionRectIsSafe();
  void moveSlotDeletingTheSelectionRectIsSafe();
  void escapeSlotDeletingTheSelectionRectIsSafe();
  void replacingADraggedSelectionRectFromItsCancelSlotIsSafe();
  void deletingADraggedSelectionRectDoesNotSignal();
  void cancelSlotInstallingARectWhileTheDraggedOneIsDeletedIsSafe();
  void settingTheCurrentSelectionRectKeepsIt();
  void cancelSlotReinstallingThePreviousRectZoomsOnce();
  void cancelSlotDeletingThePlotWhileSettingARectIsSafe();
  void cancelSlotDeletingThePlotWhileClearingTheRectModeIsSafe();
  void clickSelectionSlotDeletingThePlotIsSafe();
  void rectSelectionSlotDeletingThePlotIsSafe();
  void rectSelectionKeepsThePlotOrder();
  void rectZoomSlotDeletingThePlotIsSafe();
  void releaseSlotDeletingThePlotIsSafe();
  void wheelSlotDeletingThePlotIsSafe();
  void rightPressSlotDeletingThePlotIsSafe();
  void rightPressSlotDeletingATopLevelPlotIsSafe();
  void angularRangeSlotDeletingTheAreaIsSafe();
  void radialRangeSlotDeletingTheAreaIsSafe();
  void radialDragSlotRemovingARadialAxisKeepsTheOthersBaselines();
  void radialDragSlotDeletingTheAreaIsSafe();
  void aPolarAreaDeletedLaterMidDragRestoresAntialiasing();
  void radialWheelSlotRemovingARadialAxisZoomsTheOthers();
  void radialWheelSlotDeletingTheAreaIsSafe();
  void angularDragSlotDeletingTheAreaIsSafe();
  void angularWheelSlotDeletingTheAreaIsSafe();
  void radialDragSlotDeletingTheAreaRestoresAntialiasing();
  void panAndZoomAreOnByDefault();
  void polarAreaTakesTheUnusedRectsPlace();

private:
  QCustomPlot *mPlot;
};
