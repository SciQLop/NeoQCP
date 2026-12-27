#include <QtTest/QtTest>
#include "qcustomplot.h"

class TestQCPLayout : public QObject
{
  Q_OBJECT
private slots:
  void init();
  void cleanup();
  
  void layoutGridElementManagement();
  void layoutGridInsertion();
  void layoutGridLayout();
  void aGridCellCoversItsWholeSpan();
  void aGridSpanOverlapIsMisuse();
  void aGridSpanFollowsInsertedRowsAndColumns();
  void aGridSimplifyKeepsCoveredRows();
  void aGridFreeCellSkipsCoveredCells();
  void aGridFillOrderReplacesSpansAndWrapKeepsCells();
  void aGridFillOrderKeepsSizesAndStretchFactors();
  void aGridFixedSizesWinOverElements();
  void aGridTakeAndRemoveFreeTheirSpan();
  void aGridSpanOfAnotherLayoutIsMisuse();
  void anInsetEndsOnTheLastPixelOfItsBorder();
  void alignmentGroupOnTheLeft();
  void alignmentGroupShrinksWithAColorScale();
  void aTakenElementLeavesTheLayoutAndThePlot();
  void aTakenRectOutlivesThePlot();
  void aTakenRectGoesBackAndDraws();
  void aBadIndexIsMisuse();
  void anElementOfAnotherLayoutIsMisuse();
  void aDeadHandleIsMisuse();
  void aTakenDefaultRectEmptiesThePlotsAxisShorthands();
  void aTakenRectKeepsItsTitleAndColourScale();
  void aTakenAxisDoesNotClick();
  void aTakenInsetComesBackWithItsOwnLayers();
  void aTakenInsetKeepsItsInnerInsetAbove();
  void aTakenRectKeepsItsInsetStackInAnotherPlot();
  void aTakenRectKeepsTheBarOfItsColorScale();
  void aTakenColorScaleKeepsItsBar();
  void aTakenRectJoinsAnotherPlot();
  void aPlotlessGridCollapsesOnClear();
  void aRectWithAnInsetJoinsAPlotlessGrid();
  void anInsetWhoseLayerNamesAreTakenFallsBackToThePlotLayers();
  void aLegendTakesNothingButItsRows();
  void anInsetMoveWhoseSlotDeletesThePlotIsSafe();
  void aSlotThatDeletesDuringALayoutHandOverIsSafe();
  void aSlotThatDeletesDuringALayoutHandOverIsSafe_data();
  void aPlottedElementIsRefusedByAPlotlessLayout();
  void aPlottedElementIsRefusedByAPlotlessLayout_data();
  void aTakenSubLayoutTakesItsElementsOutOfThePlot();
  void aRearrangedElementIsToldOfItsNewPlace();
  void aDoorRunFromAFlushedSlotHoldsItsOwnEmissions();
  void aPlotScopeInsideAPlotlessScopeDoesNotFlushEarly();
  
  
private:
  QCustomPlot *mPlot;
};
