#include "test-autoscale.h"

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
    QCPGraph* graph = plot.addGraph();
    // A data mutation replots on its own (2.x behaviour), so the burst is added with the fit off:
    // what this counts is the fits one replot makes, however much data it brings.
    plot.xAxis->setAutoscale(false);
    for (int i = 0; i < 100; ++i)
        graph->addData(i, i);
    QSignalSpy spy(plot.xAxis, &QCPAxisBase::rangeChanged);

    plot.xAxis->setAutoscale(true);
    plot.replot();

    QCOMPARE(spy.count(), 1);
    verifyRange(plot.xAxis->range(), -4.95, 103.95);
}

void TestAutoscale::rescaleAxesFitsNowAndLeavesTheFlag()
{
    QCustomPlot plot;
    prepare(plot);
    graphOn(plot, 10.0);

    plot.rescaleAxes();

    verifyRange(plot.xAxis->range(), -0.5, 10.5);
    QVERIFY(plot.xAxis->autoscale());
    QVERIFY(plot.yAxis->autoscale());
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
}
