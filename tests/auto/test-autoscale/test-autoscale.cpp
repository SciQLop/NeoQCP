#include "test-autoscale.h"

#include <functional>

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
    const int fits = plot.xAxis->fitCount();

    for (int i = 0; i < 100; ++i)
        curve->addData(i, i);
    QCOMPARE(plot.xAxis->fitCount(), fits); // nothing fitted yet: the paint is queued

    plot.replot();

    QCOMPARE(plot.xAxis->fitCount(), fits + 1);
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
    QCOMPARE(plot.xAxis->fitCount(), 1);

    plot.replot();
    plot.replot();

    QCOMPARE(plot.xAxis->fitCount(), 1);
}

void TestAutoscale::aDataChangeAsksForOneFit()
{
    QCustomPlot plot;
    prepare(plot);
    QCPGraph* graph = graphOn(plot, 10.0);
    plot.replot();
    QCOMPARE(plot.xAxis->fitCount(), 1);

    graph->addData(20.0, 20.0); // a graph replots on its own, 2.x behaviour
    QCOMPARE(plot.xAxis->fitCount(), 2);

    plot.replot();

    QCOMPARE(plot.xAxis->fitCount(), 2);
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

    QVERIFY(!plot.toPixmap(200, 150).isNull());

    verifyRange(plot.xAxis->range(), -0.5, 10.5);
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

    // The fit a call asks for leaves the hidden one out as well: one rule, one default.
    plot.rescaleAxes();
    verifyRange(plot.yAxis->range(), -0.5, 10.5);
}
