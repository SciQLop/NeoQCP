#include <QtTest/QtTest>
#include "qcustomplot.h"

class TestQCPLegend : public QObject
{
  Q_OBJECT
private slots:
  void init();
  void cleanup();
  
  void autoAddPlottables();
  void addAndRemove();
  void itemTextColorRepaintsTheLegend();
  void groupRowFollowsComponentVisibility();
  void deselectSlotRemovingAnItemStillDeselectsTheOthers();
  void theDefaultLegendClearsBeforeItDies();
  void deselectSlotDeletingTheLegendIsSafe();
  void clickAwayDeletingTheLegendFromItsDeselectionIsSafe();
  void clickAwayDeletingTheLegendFromAnItemDeselectionIsSafe();
  void aClickOnTheLegendFrameHasNoItem();
  void aRowAddedAsAnElementBelongsToItsNewLegend();
  void aSlotDeletingTheLegendARowJoinsIsSafe();
  void aRowTakenOutOfItsLegendOutlivesIt();
  void aSelectedLegendRowTakeWhoseSlotDeletesThePlotIsSafe();
  void aPlotlessLegendTakeWhoseSlotDeletesTheLegendHandsTheRowOver();
  void aPlotlessLegendRemoveWhoseSlotDeletesTheLegendIsSafe();
  void aPlotlessLegendClearWhoseSlotDeletesTheLegendLeaksNothing();
  void removingAnItemSignalsTheStretchFactorsOnce();
  void aStretchSlotDeletingTheLegendOnRemovalIsSafe();
  void aRatioOnlyIconIsDrawn();
  void aPixelIconSitsInTheIconRect();
  void aTitleTakesRoomAboveTheItems();
  void anEmptyTitleTakesNoRoomAndKeepsItsElement();
  void aTitleElementIsTheOneTheTitleMade();
  void aTitleFollowsTheLegendLayerAndVisibility();
  void aTitleDefaultsToTheLegendFontAndColour();
  void aTitleKeepsTheStyleItWasGiven();
  void aPlotlessLegendPacksAgainAfterRemoveItemByIndex();
  void aPlotlessLegendPacksAgainAfterRemoveItemByHandle();
  void aPlotlessLegendEmptiesItsGridOnClearItems();
  void aTitleSetBeforeTheLegendHasAPlotIsKept();
  void aTitleSetWhileTheLegendIsOffItsPlotIsKept();
  void aTitleOnAnEmptyLegendSetsItsWidth();
  void aDeletedTitleIsMadeAgain();
  void aDeletedLegendTakesItsTitle();
  void aTitleAfterAnApplicationFontChangeStaysScaled();
  void aTitleSetOnAPlotlessLegendEmitsOnceAndOnlyOnce();
  void aTitleTravelsWithATakenLegend();
  void aHiddenLegendIsNotLaidOut();
  void aRearrangedRowStaysSelectedWithoutASignal();
  void theRowsMoveUpWhenOneLeaves();
  
private:
  QCustomPlot *mPlot;
};
