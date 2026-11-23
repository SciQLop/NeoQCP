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
  void alignmentGroupOnTheLeft();
  void alignmentGroupShrinksWithAColorScale();
  void aTakenElementLeavesTheLayoutAndThePlot();
  void aTakenRectOutlivesThePlot();
  void aTakenRectGoesBackAndDraws();
  void aBadIndexIsMisuse();
  void aDeadHandleIsMisuse();
  void debugExpectationIgnoresSignatureSpelling();
  
  
private:
  QCustomPlot *mPlot;
};
