#include "test-autoscale.h"
#include "internals.h"

#include "plottables/plottable-colormap.h"
#include "plottables/plottable-curve.h"
#include "plottables/plottable-histogram.h"
#include "plottables/plottable-histogram2d.h"
#include "polar/polar-area.h"
#include "polar/polargraph.h"
#include "polar/radialaxis.h"

#include <cmath>
#include <functional>
#include <limits>
#include <vector>

using qcp::detail::Internals;

namespace
{
void verifyRange(const QCPRange& range, double lower, double upper)
{
    const QString shown = QStringLiteral("range (%1, %2), expected (%3, %4)")
                              .arg(range.lower)
                              .arg(range.upper)
                              .arg(lower)
                              .arg(upper);
    QVERIFY2(std::abs(range.lower - lower) < 1e-9 && std::abs(range.upper - upper) < 1e-9,
             qPrintable(shown));
}

//! A plot the tests can replot: never shown, so the offscreen path fits and paints.
void prepare(QCustomPlot& plot)
{
    plot.resize(400, 300);
}

QCPGraph* graphOn(QCustomPlot& plot, double to)
{
    QCPGraph* graph = plot.addGraph();
    graph->setData(QVector<double> { 0.0, to }, QVector<double> { 0.0, to });
    return graph;
}

void wheelOn(QCustomPlot& plot, const QPoint& pos, int angleDelta = 120)
{
    QWheelEvent event(QPointF(pos), plot.mapToGlobal(pos), QPoint(), QPoint(0, angleDelta),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&plot, &event);
}

void sendMouse(QCustomPlot& plot, QEvent::Type type, const QPoint& pos, Qt::MouseButtons buttons)
{
    QMouseEvent e(type, pos, plot.mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(&plot, &e);
}

void dragOn(QCustomPlot& plot, const QPoint& from, const QPoint& to)
{
    sendMouse(plot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(plot, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(plot, QEvent::MouseButtonRelease, to, Qt::NoButton);
}
} // namespace

void TestAutoscale::dataAddedToAFreshPlotIsFitted()
{
    QCustomPlot plot;
    prepare(plot);
    QVERIFY(plot.xAxis->autoscale());
    QVERIFY(plot.yAxis->autoscale());

    graphOn(plot, 10.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), -0.5, 10.5);
    verifyRange(plot.yAxis->range(), -0.5, 10.5);
}

void TestAutoscale::aRangeSetBeforeTheDataIsKept()
{
    QCustomPlot plot;
    prepare(plot);
    plot.xAxis->setRange(0, 1);
    QVERIFY(!plot.xAxis->autoscale());

    graphOn(plot, 10.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), 0.0, 1.0);
    verifyRange(plot.yAxis->range(), -0.5, 10.5); // the axis nobody set still follows
}

void TestAutoscale::aUserZoomThenMoreDataKeepsTheRange()
{
    QCustomPlot plot;
    prepare(plot);
    QCPGraph* graph = graphOn(plot, 10.0);
    plot.replot();

    wheelOn(plot, plot.axisRect()->rect().center());
    const QCPRange zoomed = plot.xAxis->range();
    QVERIFY(zoomed != QCPRange(-0.5, 10.5));
    QVERIFY(!plot.xAxis->autoscale());

    graph->addData(20.0, 20.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), zoomed.lower, zoomed.upper);
}

void TestAutoscale::aUserDragThenMoreDataKeepsTheRange()
{
    QCustomPlot plot;
    prepare(plot);
    QCPGraph* graph = graphOn(plot, 10.0);
    plot.replot();
    const QPoint centre = plot.axisRect()->rect().center();

    dragOn(plot, centre, centre + QPoint(40, 0));
    const QCPRange panned = plot.xAxis->range();
    QVERIFY(panned != QCPRange(-0.5, 10.5));
    QVERIFY(!plot.xAxis->autoscale());

    graph->addData(20.0, 20.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), panned.lower, panned.upper);
}

void TestAutoscale::aSharedColumnFitsEveryRow()
{
    QCustomPlot plot;
    prepare(plot);
    plot.setAxisRectGrid(2, 1, { .shareX = true });
    plot.axisRect(0, 0)->add<QCPGraph>(QVector<double> { 0.0, 1.0 },
                                       QVector<double> { 0.0, 1.0 });
    plot.axisRect(1, 0)->add<QCPGraph>(QVector<double> { 10.0, 20.0 },
                                       QVector<double> { 0.0, 1.0 });
    plot.replot();

    const QCPAxis* source = plot.axisRect(0, 0)->xAxis();
    const QCPAxis* follower = plot.axisRect(1, 0)->xAxis();
    verifyRange(source->range(), -1.0, 21.0);
    QCOMPARE(follower->range(), source->range());
    QVERIFY(source->autoscale());
}

void TestAutoscale::aBurstOfAddDataFitsOnce()
{
    QCustomPlot plot;
    prepare(plot);
    // A curve only queues a repaint per mutation, so the whole burst reaches one replot.
    QCPCurve* curve = plot.axisRect()->add<QCPCurve>();
    plot.replot();
    const int fits = Internals::fitCount(*plot.xAxis);

    for (int i = 0; i < 100; ++i)
        curve->addData(i, i);
    QCOMPARE(Internals::fitCount(*plot.xAxis), fits); // nothing fitted yet: the paint is queued

    plot.replot();

    QCOMPARE(Internals::fitCount(*plot.xAxis), fits + 1);
    verifyRange(plot.xAxis->range(), -4.95, 103.95);
}

void TestAutoscale::anEchoingSlotFreezesTheFit()
{
    QCustomPlot plot;
    prepare(plot);
    graphOn(plot, 10.0);
    // A slot that sets the range back is a range set like any other: the axis stops following.
    QObject::connect(plot.xAxis, &QCPAxisBase::rangeChanged, plot.xAxis,
                     [axis = plot.xAxis](const QCPRange& range) { axis->setRange(range); });
    plot.replot();
    verifyRange(plot.xAxis->range(), -0.5, 10.5);
    QVERIFY(!plot.xAxis->autoscale());

    graphOn(plot, 20.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), -0.5, 10.5);
}

void TestAutoscale::anEqualRangeStillFreezesTheFit()
{
    QCustomPlot plot;
    prepare(plot);
    // 0 to 5 is the range a new axis shows: naming it is still an answer, as set_xlim is in matplotlib.
    plot.xAxis->setRange(0, 5);
    QVERIFY(!plot.xAxis->autoscale());

    graphOn(plot, 10.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), 0, 5);
}

void TestAutoscale::aReplotWithoutADataChangeFitsNothing()
{
    QCustomPlot plot;
    prepare(plot);
    graphOn(plot, 10.0);
    plot.replot();
    QCOMPARE(Internals::fitCount(*plot.xAxis), 1);

    plot.replot();
    plot.replot();

    QCOMPARE(Internals::fitCount(*plot.xAxis), 1);
}

void TestAutoscale::aDataChangeAsksForOneFit()
{
    QCustomPlot plot;
    prepare(plot);
    QCPGraph* graph = graphOn(plot, 10.0);
    plot.replot();
    QCOMPARE(Internals::fitCount(*plot.xAxis), 1);

    graph->addData(20.0, 20.0); // a graph asks for its replot
    QTRY_COMPARE(Internals::fitCount(*plot.xAxis), 2);

    plot.replot();

    QCOMPARE(Internals::fitCount(*plot.xAxis), 2);
    verifyRange(plot.xAxis->range(), -1.0, 21.0);
}

void TestAutoscale::aFollowerSetStopsTheFit()
{
    QCustomPlot plot;
    prepare(plot);
    plot.axisRect()->setFrame();
    QCPGraph* graph = graphOn(plot, 10.0);
    plot.replot();

    plot.xAxis2->setRange(0, 1); // through the link, on the source's range

    QVERIFY(!plot.xAxis->autoscale());
    QVERIFY(!plot.xAxis2->autoscale());
    graph->addData(20.0, 20.0);
    plot.replot();
    verifyRange(plot.xAxis->range(), 0.0, 1.0);
}

void TestAutoscale::everyRangeSetterStopsTheFit()
{
    const QList<std::function<void(QCPAxis*)>> setters {
        [](QCPAxis* axis) { axis->moveRange(1.0); },
        [](QCPAxis* axis) { axis->setRangeLower(-2.0); },
        [](QCPAxis* axis) { axis->setRangeUpper(12.0); },
        [](QCPAxis* axis) { axis->scaleRange(2.0); },
    };
    for (const auto& set : setters)
    {
        QCustomPlot plot;
        prepare(plot);
        graphOn(plot, 10.0);
        plot.replot();
        QVERIFY(plot.xAxis->autoscale());

        set(plot.xAxis);

        QVERIFY(!plot.xAxis->autoscale());
    }
}

void TestAutoscale::setScaleLeavesTheFit()
{
    QCustomPlot plot;
    prepare(plot);
    QCPGraph* graph = plot.addGraph();
    graph->setData(QVector<double> { 1.0, 10.0 }, QVector<double> { 1.0, 10.0 });
    plot.replot();

    plot.yAxis->setScale(QCPScale::log());

    QVERIFY(plot.yAxis->autoscale());
    graph->addData(100.0, 100.0);
    plot.replot();
    QVERIFY(plot.yAxis->range().upper >= 100.0);
    QVERIFY(plot.yAxis->autoscale());
}

void TestAutoscale::anExportFitsToo()
{
    QCustomPlot plot;
    prepare(plot);
    graphOn(plot, 10.0);

    QVERIFY(!plot.toPixmap(QCPExportOptions { .size = QSize(200, 150) }).isNull());

    verifyRange(plot.xAxis->range(), -0.5, 10.5);
}

void TestAutoscale::rescaleAxesFitsNowAndStopsTheFollow()
{
    QCustomPlot plot;
    prepare(plot);
    QCPGraph* graph = graphOn(plot, 10.0);

    plot.rescaleAxes();

    verifyRange(plot.xAxis->range(), -0.5, 10.5);
    QVERIFY(!plot.xAxis->autoscale());
    QVERIFY(!plot.yAxis->autoscale());

    // An explicit fit is an answer: later data leaves the range alone, whatever its margin.
    plot.xAxis->setAutoscale(true);
    plot.yAxis->setAutoscale(true);
    plot.rescaleAxes({ .margin = 0.1 });
    verifyRange(plot.xAxis->range(), -1.0, 11.0);

    graph->addData(20.0, 20.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), -1.0, 11.0);

    // The axis' own rescale is the same answer.
    plot.xAxis->setAutoscale(true);
    plot.xAxis->rescale();
    QVERIFY(!plot.xAxis->autoscale());
}

void TestAutoscale::aWindowedFitKeepsItsWindow()
{
    QCustomPlot plot;
    prepare(plot);
    QVector<double> keys(11), values(11);
    for (int i = 0; i <= 10; ++i)
        keys[i] = values[i] = i;
    QCPGraph* graph = plot.add<QCPGraph>().setData(keys, values).get();
    plot.replot();
    plot.xAxis->setRange(2, 3); // the window a detail view shows
    graph->rescaleValueAxis({ .inKeyRange = true }); // the values the window holds

    verifyRange(plot.yAxis->range(), 1.95, 3.05);
    QVERIFY(!plot.yAxis->autoscale());

    graph->addData(20.0, 20.0);
    plot.replot();

    verifyRange(plot.yAxis->range(), 1.95, 3.05);
}

void TestAutoscale::aClickThatJittersDoesNotPan()
{
    QCustomPlot plot;
    prepare(plot);
    QCPGraph* graph = graphOn(plot, 10.0);
    plot.replot();
    const QPoint centre = plot.axisRect()->rect().center();

    dragOn(plot, centre, centre + QPoint(2, 0)); // under the click threshold: a click

    verifyRange(plot.xAxis->range(), -0.5, 10.5);
    QVERIFY(plot.xAxis->autoscale());

    graph->addData(20.0, 20.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), -1.0, 21.0); // still following the data
}

void TestAutoscale::aRangeThroughTheLinkIsNotAnAnswer()
{
    QCustomPlot plot;
    prepare(plot);
    plot.axisRect()->setFrame();
    QVERIFY(plot.xAxis->autoscale());
    QVERIFY(plot.xAxis2->autoscale());

    QCPGraph* graph = graphOn(plot, 10.0);
    plot.replot();
    verifyRange(plot.xAxis2->range(), -0.5, 10.5);

    graph->addData(20.0, 20.0);
    plot.replot();

    verifyRange(plot.xAxis->range(), -1.0, 21.0);
    verifyRange(plot.xAxis2->range(), -1.0, 21.0);
    QVERIFY(plot.xAxis->autoscale());
    QVERIFY(plot.xAxis2->autoscale());
}

void TestAutoscale::aFollowerTakesItsSourcesAnswer()
{
    QCustomPlot plot;
    prepare(plot);
    plot.axisRect()->setFrame();

    plot.xAxis->setRange(0, 1);
    QVERIFY(!plot.xAxis->autoscale());
    QVERIFY(!plot.xAxis2->autoscale());

    plot.xAxis2->setAutoscale(true);
    QVERIFY(plot.xAxis->autoscale());
    QVERIFY(plot.xAxis2->autoscale());
}

void TestAutoscale::setAutoscaleBackOnFitsTheNextReplot()
{
    QCustomPlot plot;
    prepare(plot);
    graphOn(plot, 10.0);
    plot.xAxis->setRange(0, 1);
    plot.replot();
    verifyRange(plot.xAxis->range(), 0.0, 1.0);

    plot.xAxis->setAutoscale(true);
    verifyRange(plot.xAxis->range(), 0.0, 1.0); // it fits at the next replot, not now

    plot.replot();
    verifyRange(plot.xAxis->range(), -0.5, 10.5);
}

void TestAutoscale::aHiddenPlottableDoesNotStretchTheAxis()
{
    QCustomPlot plot;
    prepare(plot);
    graphOn(plot, 10.0);
    QCPGraph* hidden = graphOn(plot, 100.0);
    hidden->setVisible(false);

    plot.replot();

    verifyRange(plot.yAxis->range(), -0.5, 10.5);

    // The fit a call asks for leaves the hidden one out as well: one rule, one default.
    plot.rescaleAxes();
    verifyRange(plot.yAxis->range(), -0.5, 10.5);
}

void TestAutoscale::hidingAPlottableDoesNotRefit()
{
    QCustomPlot plot;
    prepare(plot);
    QCPGraph* shown = graphOn(plot, 10.0);
    QCPGraph* other = graphOn(plot, 100.0);
    plot.replot();
    verifyRange(plot.yAxis->range(), -5.0, 105.0);

    // A visibility change is not a data change: the range the data set stands.
    other->setVisible(false);
    plot.replot();
    verifyRange(plot.yAxis->range(), -5.0, 105.0);
    QVERIFY(plot.yAxis->autoscale());

    // The next data change fits again, over the visible plottable alone.
    shown->addData(200.0, 200.0);
    plot.replot();
    verifyRange(plot.yAxis->range(), -10.0, 210.0);
}

void TestAutoscale::aColorMapRefitsOnNewData()
{
    QCustomPlot plot;
    prepare(plot);
    QCPColorMap* map = plot.add<QCPColorMap>().get();

    // A colour map fills its axes: the fit is its extent, no margin.
    QCPColorMapData small(QCP::GridSize { 4, 4 }, QCP::Extent { QCPRange(0, 4), QCPRange(0, 4) });
    map->setData(small);
    plot.replot();
    verifyRange(plot.xAxis->range(), 0.0, 4.0);

    QCPColorMapData large(QCP::GridSize { 4, 4 }, QCP::Extent { QCPRange(0, 40), QCPRange(0, 40) });
    map->setData(large);
    plot.replot();
    verifyRange(plot.xAxis->range(), 0.0, 40.0);
}

void TestAutoscale::anArrayMapRefitsOnNewData()
{
    QCustomPlot plot;
    prepare(plot);
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    const std::vector<double> small { 0, 1, 2, 3, 4 };
    const std::vector<double> large { 0, 10, 20, 30, 40 };
    const std::vector<double> values(25, 1.0);

    map->setData(small, small, values);
    plot.replot();
    verifyRange(plot.xAxis->range(), 0.0, 4.0);

    map->setData(large, large, values);
    plot.replot();
    verifyRange(plot.xAxis->range(), 0.0, 40.0);
}

void TestAutoscale::aHistogramRefitsOnNewData()
{
    QCustomPlot plot;
    prepare(plot);
    QCPHistogram* histogram = plot.add<QCPHistogram>().get();

    histogram->setBinned({ 0, 1, 2 }, { { 1, 2 } });
    plot.replot();
    verifyRange(plot.xAxis->range(), -0.1, 2.1);

    histogram->setBinned({ 0, 10, 20, 30 }, { { 1, 2, 3 } });
    plot.replot();
    verifyRange(plot.xAxis->range(), -1.5, 31.5);
}

void TestAutoscale::aHistogram2DRefitsOnNewData()
{
    QCustomPlot plot;
    prepare(plot);
    QCPHistogram2D* histogram = plot.add<QCPHistogram2D>().get();

    histogram->setData(std::vector<double> { 0, 1, 2, 3, 4 },
                       std::vector<double> { 0, 1, 2, 3, 4 });
    plot.replot();
    verifyRange(plot.xAxis->range(), 0.0, 4.0);

    histogram->setData(std::vector<double> { 0, 10, 20, 30, 40 },
                       std::vector<double> { 0, 10, 20, 30, 40 });
    plot.replot();
    verifyRange(plot.xAxis->range(), 0.0, 40.0);
}

void TestAutoscale::aSwappedSourceRefits()
{
    QCustomPlot plot;
    prepare(plot);
    QCPCurve* curve = plot.axisRect()->add<QCPCurve>().get();

    const auto filled = [](double to) {
        return std::make_shared<QCPGrowableDataSource>(
            std::vector<double> { 0, 1, 2 },
            std::vector<std::vector<double>> { { 0, to / 2, to }, { 0, to / 2, to } });
    };

    curve->setDataSource(filled(4.0));
    plot.replot();
    verifyRange(plot.xAxis->range(), -0.2, 4.2);

    curve->setDataSource(filled(40.0));
    plot.replot();
    verifyRange(plot.xAxis->range(), -2.0, 42.0);
}

void TestAutoscale::aPolarRescaleStopsTheFit()
{
    QCustomPlot plot;
    prepare(plot);
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    QCPPolarGraph* graph = area->add<QCPPolarGraph>().get();

    graph->setData(QVector<double> { 0, 90, 180 }, QVector<double> { 0, 1, 2 });
    plot.replot();
    QVERIFY(area->radialAxis()->autoscale());

    area->rescale(); // a fit asked from code is an answer, polar or not
    QVERIFY(!area->radialAxis()->autoscale());
    verifyRange(area->radialAxis()->range(), 0.0, 2.1); // the radial axis keeps zero in view

    graph->setData(QVector<double> { 0, 90, 180 }, QVector<double> { 0, 5, 10 });
    plot.replot();
    verifyRange(area->radialAxis()->range(), 0.0, 2.1); // and the answer stands
}

void TestAutoscale::aPolarRescaleSkipsHiddenGraphs()
{
    QCustomPlot plot;
    prepare(plot);
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    QCPPolarGraph* shown = area->add<QCPPolarGraph>().get();
    QCPPolarGraph* hidden = area->add<QCPPolarGraph>().get();

    shown->setData(QVector<double> { 0, 90 }, QVector<double> { 0, 1 });
    hidden->setData(QVector<double> { 0, 90 }, QVector<double> { 0, 10 });
    hidden->setVisible(false);
    area->radialAxis()->setAutoscale(false);

    area->rescale();
    verifyRange(area->radialAxis()->range(), 0.0, 1.05);
}

void TestAutoscale::aPolarRescaleFitsEveryGraphOfAnAxis()
{
    QCustomPlot plot;
    prepare(plot);
    const auto area = plot.polarArea();
    area->add<QCPPolarGraph>()->setData(QVector<double> { 0, 90 }, QVector<double> { 0, 10 });
    area->add<QCPPolarGraph>()->setData(QVector<double> { 0, 90 }, QVector<double> { 0, 1 });

    area->rescale();
    verifyRange(area->radialAxis()->range(), 0.0, 10.5);
}

void TestAutoscale::aPolarRescaleTakesItsMargin()
{
    QCustomPlot plot;
    prepare(plot);
    auto area = plot.polarArea();
    area->add<QCPPolarGraph>()->setData(QVector<double> { 0, 90 }, QVector<double> { 0, 10 });

    area.rescale({ .margin = 0.2 });
    verifyRange(area->radialAxis()->range(), 0.0, 12.0);
    QCOMPARE(area->radialAxis()->rescaleMargin(), 0.05);
}

namespace
{
template <class T>
concept FitsByNameOnly = requires(T& target) {
    target.rescale();
    target.rescale({ .margin = 0.1 });
    target.rescale({ .onlyVisible = false });
} && !requires(T& target) { target.rescale(0.1); } && !requires(T& target) { target.rescale(true); }
    && !requires(T& target) { target.rescale({ 0.1 }); };

template <class T>
concept FitsItsPlotByNameOnly = requires(T& target) {
    target.rescaleAxes();
    target.rescaleAxes({ .margin = 0.1 });
} && !requires(T& target) { target.rescaleAxes(0.1); } && !requires(T& target) { target.rescaleAxes(true); }
    && !requires(T& target) { target.rescaleAxes({ 0.1 }); };

template <class T>
concept FitsItsAxesByNameOnly = requires(T& target) {
    target.rescaleAxes({ .onlyEnlarge = true });
    target.rescaleKeyAxis({ .onlyEnlarge = true });
    target.rescaleValueAxis({ .onlyEnlarge = true, .inKeyRange = true });
} && !requires(T& target) { target.rescaleAxes(true); } && !requires(T& target) { target.rescaleKeyAxis(true); }
    && !requires(T& target) { target.rescaleValueAxis(true); }
    && !requires(T& target) { target.rescaleValueAxis(false, true); };

template <class T>
concept FitsItsColorsByNameOnly = requires(T& target) { target.rescaleDataRange(); }
    && !requires(T& target) { target.rescaleDataRange(true); };
}

void TestAutoscale::aFitTakesNoBareNumberOrBool()
{
    static_assert(FitsByNameOnly<QCPAxis> && FitsByNameOnly<qcp::HandleFor<QCPAxis>>);
    static_assert(FitsByNameOnly<QCPPolarAxisRadial>);
    static_assert(FitsByNameOnly<QCPPolarArea> && FitsByNameOnly<qcp::HandleFor<QCPPolarArea>>);
    static_assert(FitsItsPlotByNameOnly<QCustomPlot>);
    static_assert(FitsItsAxesByNameOnly<QCPGraph> && FitsItsAxesByNameOnly<qcp::HandleFor<QCPGraph>>);
    static_assert(FitsItsAxesByNameOnly<QCPPolarGraph>
                  && FitsItsAxesByNameOnly<qcp::HandleFor<QCPPolarGraph>>);
    static_assert(FitsItsColorsByNameOnly<QCPColorMap>
                  && FitsItsColorsByNameOnly<qcp::HandleFor<QCPColorMap>>);
    static_assert(FitsItsColorsByNameOnly<QCPColorScale>
                  && FitsItsColorsByNameOnly<qcp::HandleFor<QCPColorScale>>);
}

void TestAutoscale::aHandleFitsWithTheSameOptions()
{
    QCustomPlot plot;
    prepare(plot);
    const std::vector<double> numbers { 0, 1, 2, 10 };
    auto graph = plot.axisRect()->line(numbers, numbers);

    plot.axisRect()->xAxis().rescale({ .margin = 0.1 }).setLabel("x");
    verifyRange(plot.xAxis->range(), -1.0, 11.0);

    plot.xAxis->setRange(0, 2);
    graph.rescaleValueAxis({ .inKeyRange = true }).setName("in view");
    verifyRange(plot.yAxis->range(), -0.1, 2.1);

    plot.xAxis->setRange(-20, 2);
    graph.rescaleKeyAxis({ .onlyEnlarge = true });
    QVERIFY(plot.xAxis->range().lower <= -20.0);
    QVERIFY(plot.xAxis->range().upper >= 10.0);

    graph.rescaleAxes();
    verifyRange(plot.xAxis->range(), -0.5, 10.5);
}

void TestAutoscale::anInfiniteValueIsSkippedByTheFit()
{
    // y = sign / (x - 5) on x = 0..10: x = 5 is +inf (or -inf), the rest is finite -1..1. One
    // point is NaN as well, as the fit already skips it.
    const auto fit = [](double sign)
    {
        QCustomPlot plot;
        prepare(plot);
        QCPGraph* graph = plot.addGraph();
        std::vector<double> keys, values;
        for (int x = 0; x <= 10; ++x)
        {
            keys.push_back(double(x));
            values.push_back(sign / (x - 5));
        }
        keys.push_back(7.0);
        values.push_back(std::numeric_limits<double>::quiet_NaN());
        graph->setData(keys, values);
        plot.replot();

        const QCPRange y = plot.yAxis->range();
        QVERIFY2(std::isfinite(y.lower) && std::isfinite(y.upper),
                 "the fit took an infinite bound: the non-finite value must be skipped, as NaN is");
        QVERIFY2(y.lower <= -1.0 && y.upper >= 1.0, "the finite values are out of view");
    };
    fit(1.0);
    fit(-1.0);
}
