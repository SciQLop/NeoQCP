#include "qcustomplot.h"
#include <QtTest/QtTest>

// Whether an axis follows its data: the fit every replot makes until a range is asked for.
class TestAutoscale : public QObject
{
    Q_OBJECT
private slots:
    void dataAddedToAFreshPlotIsFitted();
    void aRangeSetBeforeTheDataIsKept();
    void aUserZoomThenMoreDataKeepsTheRange();
    void aUserDragThenMoreDataKeepsTheRange();
    void aSharedColumnFitsEveryRow();
    void aBurstOfAddDataFitsOnce();
    void aColorMapRefitsOnNewData();
    void anArrayMapRefitsOnNewData();
    void aHistogramRefitsOnNewData();
    void aHistogram2DRefitsOnNewData();
    void aSwappedSourceRefits();
    void aPolarRescaleStopsTheFit();
    void aPolarRescaleSkipsHiddenGraphs();
    void aPolarRescaleFitsEveryGraphOfAnAxis();
    void aPolarRescaleTakesItsMargin();
    void aFitTakesNoBareNumberOrBool();
    void aHandleFitsWithTheSameOptions();
    void anEchoingSlotFreezesTheFit();
    void anEqualRangeStillFreezesTheFit();
    void aReplotWithoutADataChangeFitsNothing();
    void aDataChangeAsksForOneFit();
    void aFollowerSetStopsTheFit();
    void everyRangeSetterStopsTheFit();
    void setScaleLeavesTheFit();
    void anExportFitsToo();
    void rescaleAxesFitsNowAndStopsTheFollow();
    void aWindowedFitKeepsItsWindow();
    void aClickThatJittersDoesNotPan();
    void aRangeThroughTheLinkIsNotAnAnswer();
    void aFollowerTakesItsSourcesAnswer();
    void setAutoscaleBackOnFitsTheNextReplot();
    void aHiddenPlottableDoesNotStretchTheAxis();
    void hidingAPlottableDoesNotRefit();
    void anInfiniteValueIsSkippedByTheFit();
};
