#include "test-hit-rule.h"
#include "qcustomplot.h"
#include <vector>

namespace
{
// A non-selectable label that records the press it takes, to show it still wins the press while
// the graph under it wins the selection.
class CountingText : public QCPItemText
{
public:
    using QCPItemText::QCPItemText;
    int presses = 0;

protected:
    void mousePressEvent(QCPMouseEvent* event) override
    {
        ++presses;
        event->accept();
    }
};

class TwoTriangles : public QCPItem
{
protected:
    void draw(QCPDrawContext& context) const override
    {
        context.triangles(std::make_shared<std::vector<QPointF>>(
                              std::vector<QPointF> { { 1, 1 }, { 3, 1 }, { 2, 3 }, { 6, 5 }, { 7, 9 }, { 8, 5 } }),
                          std::make_shared<std::vector<QRgb>>(std::vector<QRgb> { qRgb(200, 0, 0), qRgb(0, 0, 200) }));
    }
};

bool hitsContain(const QList<QCPHit>& hits, const QCPLayerable* layerable)
{
    for (const QCPHit& hit : hits)
        if (hit.layerable == layerable)
            return true;
    return false;
}

QCPGraph* addDiagonalMultiGraph(QCustomPlot* plot)
{
    auto* graph = plot->add<QCPGraph>().get();
    graph->setData(std::vector<double> { 0, 10 }, std::vector<std::vector<double>> { { 0, 10 } });
    return graph;
}
} // namespace

void TestHitRule::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
}

void TestHitRule::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

QPointF TestHitRule::pixelOf(double key, double value) const
{
    return { mPlot->xAxis->coordToPixel(key), mPlot->yAxis->coordToPixel(value) };
}

void TestHitRule::sendMouse(QEvent::Type type, const QPoint& pos, Qt::MouseButton button)
{
    const Qt::MouseButton buttons = type == QEvent::MouseButtonPress ? button : Qt::NoButton;
    QMouseEvent event(type, pos, mPlot->mapToGlobal(pos), button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(mPlot, &event);
}

void TestHitRule::wheelAt(QPointF pos)
{
    QWheelEvent event(pos, mPlot->mapToGlobal(pos), QPoint(), QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(mPlot, &event);
}

// The wheel used to take a graph anywhere in its axis rect: a point 150 px from the curve must
// miss it, a point on the curve must hit it.
void TestHitRule::wheelNeedsDistanceToo()
{
    auto* multi = addDiagonalMultiGraph(mPlot);
    mPlot->replot();

    const QPointF far = pixelOf(1, 9);
    QVERIFY(mPlot->axisRect()->rect().contains(far.toPoint()));
    QVERIFY(!hitsContain(mPlot->hitsAt(far, QCPHitAction::Press), multi));

    const QPointF onCurve = pixelOf(5, 5);
    QVERIFY(hitsContain(mPlot->hitsAt(onCurve, QCPHitAction::Press), multi));
}

void TestHitRule::pressAndSelectionAgreeWhenSelectable()
{
    auto* graph = addDiagonalMultiGraph(mPlot);
    mPlot->replot();

    const QPointF pos = pixelOf(5, 5);
    const QList<QCPHit> press = mPlot->hitsAt(pos, QCPHitAction::Press);
    const QList<QCPHit> select = mPlot->hitsAt(pos, QCPHitAction::Select);
    QVERIFY(!press.isEmpty());
    QVERIFY(!select.isEmpty());
    QCOMPARE(press.first().layerable, static_cast<QCPLayerable*>(graph));
    QCOMPARE(select.first().layerable, press.first().layerable);
}

void TestHitRule::nonSelectableLabelTakesPressGraphTakesSelection()
{
    mPlot->setInteraction(QCP::iSelectPlottables);
    auto* graph = addDiagonalMultiGraph(mPlot);
    auto text = mPlot->add<CountingText>();
    text->setText(QStringLiteral("label"));
    text->position->set(QCP::Data { 5, 5 });
    text->setSelectable(QCP::stNone);
    mPlot->replot();

    const QPointF pos = pixelOf(5, 5);
    QCOMPARE(mPlot->hitsAt(pos, QCPHitAction::Press).first().layerable,
             static_cast<QCPLayerable*>(text));
    QCOMPARE(mPlot->hitsAt(pos, QCPHitAction::Select).first().layerable,
             static_cast<QCPLayerable*>(graph));

    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, pos.toPoint());
    QVERIFY(graph->selected());
    QCOMPARE(text->presses, 1);
}

void TestHitRule::axisRectWheelZoomStillWins()
{
    mPlot->setInteraction(QCP::iRangeZoom);
    addDiagonalMultiGraph(mPlot);
    mPlot->replot();

    const QCPRange before = mPlot->xAxis->range();
    wheelAt(pixelOf(5, 5));
    QVERIFY2(mPlot->xAxis->range().size() < before.size(),
             qPrintable(QString::number(mPlot->xAxis->range().size())));
}

void TestHitRule::topmostWithinToleranceWins()
{
    auto lower = mPlot->add<QCPItemText>();
    lower->setText(QStringLiteral("hit"));
    lower->position->set(QCP::Data { 5, 5 });
    auto upper = mPlot->add<QCPItemText>();
    upper->setText(QStringLiteral("hit"));
    upper->position->set(QCP::Data { 5, 5 });
    mPlot->replot();

    const QPointF pos = pixelOf(5, 5);
    for (const QCPHitAction action : { QCPHitAction::Press, QCPHitAction::Select })
    {
        const QList<QCPHit> hits = mPlot->hitsAt(pos, action);
        QVERIFY(hits.size() >= 2);
        QCOMPARE(hits.first().layerable, static_cast<QCPLayerable*>(upper));
        QVERIFY(hitsContain(hits, lower));
    }
}

void TestHitRule::spanDragStillBeatsRangeDrag()
{
    mPlot->setInteraction(QCP::iRangeDrag);
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(3, 7));
    mPlot->replot();

    const QCPRange before = mPlot->xAxis->range();
    const QPoint from(qRound(mPlot->xAxis->coordToPixel(5)),
                      mPlot->axisRect()->rect().center().y());
    sendMouse(QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(QEvent::MouseMove, from + QPoint(40, 0), Qt::NoButton);
    sendMouse(QEvent::MouseButtonRelease, from + QPoint(40, 0), Qt::NoButton);

    QCOMPARE(mPlot->xAxis->range().lower, before.lower);
    QCOMPARE(mPlot->xAxis->range().upper, before.upper);
    QVERIFY(span->range().lower > 3.0);
    QVERIFY(span->range().upper > 7.0);
}

// A whisker reaches across its bar by a pixel width the data box cannot hold: the index must pad
// the error bars by it, or a click on a whisker tip is culled before the hit test runs.
void TestHitRule::aWhiskerTipIsHitThroughTheIndex()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(std::vector<double> { 5 }, std::vector<std::vector<double>> { { 5 } });
    graph->setLineStyle(QCPGraph::lsNone);
    auto* bars = mPlot->add<QCPErrorBars>().get();
    bars->setDataPlottable(QCPHandle<QCPPlottable>(graph));
    bars->setData(QVector<double> { 2 });
    bars->setWhiskerWidth(QCP::PixelLength { 40 });
    mPlot->setSelectionTolerance(QCP::PixelLength { 2 });
    mPlot->replot();

    const QPointF tip = pixelOf(5, 7) - QPointF(15, 0);
    QVERIFY(hitsContain(mPlot->hitsAt(tip, QCPHitAction::Select), bars));
}

void TestHitRule::aClickFindsATriangle()
{
    const auto item = mPlot->add<TwoTriangles>();
    mPlot->replot();
    QCOMPARE(item->selectTest(pixelOf(2, 2), false), 0.0);
    QCOMPARE(item->selectTest(pixelOf(7, 7), false), 0.0);
    QVERIFY(!mPlot->itemAt(pixelOf(4.5, 4)));
    QCOMPARE(mPlot->itemAt(pixelOf(7, 6)), item);
}
