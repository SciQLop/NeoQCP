#include "test-qcpbars.h"
#include "../misuse-recorder.h"
#include "../wait-for-rhi.h"
#include "painting/line-extruder.h"
#include <QMainWindow>
#include <QtWidgets/qtestsupport_widgets.h>
#include <functional>

namespace
{
//! A bar chart that says how many times it recorded.
class CountingBars : public QCPBars
{
public:
    using QCPBars::QCPBars;

    int recordings() const { return mCore.recordingCount(); }
};

//! A bracket decorator with a look of its own: only its drawBracket can ink the selection.
class CustomBracket : public QCPSelectionDecoratorBracket
{
public:
    mutable int draws = 0;

    void drawBracket(QCPPainter* painter, int) const override
    {
        ++draws;
        painter->setPen(QPen(QColor(220, 0, 220), 3));
        painter->drawLine(QPointF(0, 0), QPointF(0, 40));
    }
};

//! A plot with a real QRhi under it, or none: only the GPU replay extrudes bar outlines.
QCustomPlot* shownPlot(QWidget& host)
{
    host.resize(400, 300);
    auto* plot = new QCustomPlot(&host);
    plot->setGeometry(0, 0, 400, 300);
    host.show();
    if (!QTest::qWaitForWindowExposed(&host))
        return nullptr;
    return waitForRhi(*plot) ? plot : nullptr;
}

QVector<double> flatValues(int count)
{
    return QVector<double>(count, 0.5);
}

QVector<double> spreadKeys(int count)
{
    QVector<double> keys;
    keys.reserve(count);
    for (int i = 0; i < count; ++i)
        keys << 10.0 * i / count;
    return keys;
}

//! The plot as the user sees it, without the grid lines a probe pixel could land on.
QImage frameOf(QCustomPlot* plot)
{
    plot->xAxis->grid()->setVisible(false);
    plot->yAxis->grid()->setVisible(false);
    plot->resize(300, 200);
    return plot->toPixmap(300, 200).toImage();
}

QColor pixelAt(const QImage& frame, QCustomPlot* plot, double key, double value)
{
    const double dpr = frame.devicePixelRatio();
    return frame.pixelColor(qRound(plot->xAxis->coordToPixel(key) * dpr),
                            qRound(plot->yAxis->coordToPixel(value) * dpr));
}

//! The left-most inked column inside \a plot's axis rect, on the row of \a value, in device pixels.
int barLeftEdge(const QImage& frame, QCustomPlot* plot, double value)
{
    const double dpr = frame.devicePixelRatio();
    const QRect rect = plot->axisRect()->rect();
    const int row = qRound(plot->yAxis->coordToPixel(value) * dpr);
    for (int x = qRound(rect.left() * dpr) + 4; x <= qRound(rect.right() * dpr) - 4; ++x)
        if (frame.pixelColor(x, row) != QColor(Qt::white))
            return x;
    return -1;
}

//! Pans the key axis by \a keys and reports by how much more than that the bar's left edge moved.
//! -1 when an edge was not found.
int leftEdgeShift(QCustomPlot* plot, const std::function<QImage()>& frame, double rowValue,
                  double keys)
{
    const QImage before = frame();
    const int left = barLeftEdge(before, plot, rowValue);
    const double moved
        = (plot->xAxis->coordToPixel(0) - plot->xAxis->coordToPixel(keys)) * before.devicePixelRatio();
    const QCPRange range = plot->xAxis->range();
    plot->xAxis->setRange(range.lower + keys, range.upper + keys);
    plot->replot();
    for (int i = 0; i < 100 && plot->isRepaintQueued(); ++i)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    const int movedLeft = barLeftEdge(frame(), plot, rowValue);
    if (left < 0 || movedLeft < 0)
        return -1;
    return qRound((movedLeft - left) - moved);
}

//! Two bars side by side in one group, both with a width in plot coordinates.
void groupedPair(QCustomPlot* plot, QCPBars*& first, QCPBars*& second)
{
    first = plot->add<QCPBars>().get();
    second = plot->add<QCPBars>().get();
    auto* group = new QCPBarsGroup(plot); // default: an absolute spacing in pixels
    group->append(QCPHandle<QCPBars>(first));
    group->append(QCPHandle<QCPBars>(second));
}

//! Two bars on one key range, the second stacked on the first.
void stackedPair(QCustomPlot* plot, QCPBars*& below, QCPBars*& above)
{
    below = plot->add<QCPBars>().get();
    above = plot->add<QCPBars>().get();
    above->moveAbove(QCPHandle<QCPBars>(below));
}

//! A bar on \a plot at keys {2, 3}, painted \a colour without an outline.
QCPBars* colouredBars(QCustomPlot* plot, const QColor& colour, double value = 1.0)
{
    auto* bars = plot->add<QCPBars>().get();
    bars->setWidth(0.6);
    bars->setPen(Qt::NoPen);
    bars->setBrush(colour);
    bars->setData(QVector<double> { 2, 3 }, QVector<double> { value, value });
    return bars;
}

//! The left-most pixel of \a colour inside \a plot's axis rect on the row of \a value.
int leftEdgeOf(const QImage& frame, QCustomPlot* plot, double value, const QColor& colour)
{
    const double dpr = frame.devicePixelRatio();
    const QRect rect = plot->axisRect()->rect();
    const int row = qRound(plot->yAxis->coordToPixel(value) * dpr);
    for (int x = qRound(rect.left() * dpr) + 4; x <= qRound(rect.right() * dpr) - 4; ++x)
        if (frame.pixelColor(x, row) == colour)
            return x;
    return -1;
}

//! The bottom-most pixel of \a colour down the column of \a key, in device pixels.
int lowestEdgeOf(const QImage& frame, QCustomPlot* plot, double key, const QColor& colour)
{
    const double dpr = frame.devicePixelRatio();
    const QRect rect = plot->axisRect()->rect();
    const int x = qRound(plot->xAxis->coordToPixel(key) * dpr);
    for (int y = qRound(rect.bottom() * dpr) - 4; y >= qRound(rect.top() * dpr) + 4; --y)
        if (frame.pixelColor(x, y) == colour)
            return y;
    return -1;
}
} // namespace

void TestQCPBars::init()
{
  mPlot = new QCustomPlot(0);
  mBars = mPlot->add<QCPBars>().get();
}

void TestQCPBars::cleanup()
{
  delete mPlot;
}

void TestQCPBars::dataManipulation()
{
  QVERIFY(mBars->data()->isEmpty());
  
  QVector<double> x, y;
  x << -1 << 1 << -2 << 2;
  y <<  1 << 2 <<  0 << 3;
  
  mBars->setData(x, y);
  QCOMPARE(mBars->data()->size(), 4);
  // data should be sorted by x:
  QCOMPARE((mBars->data()->constBegin()+0)->value, 0.0);
  QCOMPARE((mBars->data()->constBegin()+1)->value, 1.0);
  QCOMPARE((mBars->data()->constBegin()+2)->value, 2.0);
  QCOMPARE((mBars->data()->constBegin()+3)->value, 3.0);
  QCOMPARE((mBars->data()->constBegin()+0)->key, -2.0);
  QCOMPARE((mBars->data()->constBegin()+1)->key, -1.0);
  QCOMPARE((mBars->data()->constBegin()+2)->key, 1.0);
  QCOMPARE((mBars->data()->constBegin()+3)->key, 2.0);
  // map key should be identical to data key:
  for (int i=0; i<4; ++i)
    QCOMPARE((mBars->data()->constBegin()+i)->key, (mBars->data()->constBegin()+i)->key);
  
  // data removal:
  mBars->data()->removeBefore(0);
  QCOMPARE(mBars->data()->size(), 2);
  QCOMPARE((mBars->data()->constBegin()+0)->key, 1.0);
  QCOMPARE((mBars->data()->constBegin()+1)->key, 2.0);
  
  mBars->setData(x, y);
  mBars->data()->removeAfter(0);
  QCOMPARE(mBars->data()->size(), 2);
  QCOMPARE((mBars->data()->constBegin()+0)->key, -2.0);
  QCOMPARE((mBars->data()->constBegin()+1)->key, -1.0);
  
  mBars->setData(x, y);
  mBars->data()->remove(-1.1, -0.9);
  QCOMPARE(mBars->data()->size(), 3);
  QCOMPARE((mBars->data()->constBegin()+0)->key, -2.0);
  QCOMPARE((mBars->data()->constBegin()+1)->key, 1.0);
  QCOMPARE((mBars->data()->constBegin()+2)->key, 2.0);
  
  mBars->setData(x, y);
  mBars->data()->remove(-2.1, -1.9);
  QCOMPARE(mBars->data()->size(), 3);
  QCOMPARE((mBars->data()->constBegin()+0)->key, -1.0);
  QCOMPARE((mBars->data()->constBegin()+1)->key, 1.0);
  QCOMPARE((mBars->data()->constBegin()+2)->key, 2.0);
  
  mBars->setData(x, y);
  mBars->data()->remove(1.9, 2.1);
  QCOMPARE(mBars->data()->size(), 3);
  QCOMPARE((mBars->data()->constBegin()+0)->key, -2.0);
  QCOMPARE((mBars->data()->constBegin()+1)->key, -1.0);
  QCOMPARE((mBars->data()->constBegin()+2)->key, 1.0);
  
  mBars->setData(x, y);
  mBars->data()->remove(-1.1, 1.1);
  QCOMPARE(mBars->data()->size(), 2);
  QCOMPARE((mBars->data()->constBegin()+0)->key, -2.0);
  QCOMPARE((mBars->data()->constBegin()+1)->key, 2.0);
  
  mBars->setData(x, y);
  mBars->data()->clear();
  QCOMPARE(mBars->data()->size(), 0);
  
  // add single data points:
  mBars->addData(5, 6);
  QCOMPARE(mBars->data()->size(), 1);
  mBars->addData(4, 5);
  QCOMPARE(mBars->data()->size(), 2);
  QCOMPARE((mBars->data()->constBegin()+0)->value, 5.0);
  QCOMPARE((mBars->data()->constBegin()+1)->value, 6.0);
  
  mBars->setData(x, y);
  mBars->addData(3, 4);
  QCOMPARE(mBars->data()->size(), 5);
  QCOMPARE((mBars->data()->constBegin()+0)->value, 0.0);
  QCOMPARE((mBars->data()->constBegin()+1)->value, 1.0);
  QCOMPARE((mBars->data()->constBegin()+2)->value, 2.0);
  QCOMPARE((mBars->data()->constBegin()+3)->value, 3.0);
  QCOMPARE((mBars->data()->constBegin()+4)->value, 4.0);
  
  mBars->setData(x, y);
  mBars->addData(QVector<double>() << 3 << 4 << 5, QVector<double>() << 4 << 5 << 6);
  QCOMPARE(mBars->data()->size(), 7);
  QCOMPARE((mBars->data()->constBegin()+0)->value, 0.0);
  QCOMPARE((mBars->data()->constBegin()+1)->value, 1.0);
  QCOMPARE((mBars->data()->constBegin()+2)->value, 2.0);
  QCOMPARE((mBars->data()->constBegin()+3)->value, 3.0);
  QCOMPARE((mBars->data()->constBegin()+4)->value, 4.0);
  QCOMPARE((mBars->data()->constBegin()+5)->value, 5.0);
  QCOMPARE((mBars->data()->constBegin()+6)->value, 6.0);
}

void TestQCPBars::dataSharing()
{
  QCPBars *bars2 = mPlot->add<QCPBars>().get();
  
  QSharedPointer<QCPBarsDataContainer> data = bars2->data();
  mBars->setData(data); // now shares data with bars2
  
  QVector<double> x, y;
  x << -1 << 1 << -2 << 2;
  y <<  1 << 2 <<  0 << 3;
  bars2->setData(x, y);
  
  QCOMPARE(mBars->data()->size(), 4);
  QCOMPARE(bars2->data()->size(), 4);
  data->add(QCPBarsData(4, 5)); // modify from outside
  QCOMPARE(mBars->data()->size(), 5);
  QCOMPARE(bars2->data()->size(), 5);
  data.clear(); // clear external reference, internals should live on
  QVERIFY(!data);
  QCOMPARE(mBars->data()->size(), 5);
  QCOMPARE(bars2->data()->size(), 5);
  
  // decouple data again:
  mBars->setData(QSharedPointer<QCPBarsDataContainer>(new QCPBarsDataContainer));
  mBars->addData(1, 1);
  bars2->addData(4, 5);
  QCOMPARE(mBars->data()->size(), 1);
  QCOMPARE(bars2->data()->size(), 6);
}

void TestQCPBars::setDataTwiceRedrawsTheNewBars()
{
    // setData(keys, values) rewrites the container without marking the bar dirty itself: the
    // screen must still show the new heights after the next replot.
    mBars->setWidth(0.6);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
    mBars->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 0.5, 0.5, 0.5 });
    mPlot->replot();
    QCOMPARE(pixelAt(frameOf(mPlot), mPlot, 2.0, 2.0), QColor(Qt::white));

    mBars->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 3, 3, 3 });
    mPlot->replot();
    const QColor raised = pixelAt(frameOf(mPlot), mPlot, 2.0, 2.0);
    QVERIFY2(raised != QColor(Qt::white),
             qPrintable(QStringLiteral("the raised bar is still painted as %1").arg(raised.name())));
}

void TestQCPBars::addDataShowsTheNewBar()
{
    mBars->setWidth(0.6);
    mPlot->xAxis->setRange(0, 5);
    mPlot->yAxis->setRange(0, 4);
    mBars->setData(QVector<double> { 1, 2 }, QVector<double> { 1, 1 });
    mPlot->replot();
    QCOMPARE(pixelAt(frameOf(mPlot), mPlot, 4.0, 1.5), QColor(Qt::white));

    mBars->addData(4, 3);
    mPlot->replot();
    const QColor added = pixelAt(frameOf(mPlot), mPlot, 4.0, 1.5);
    QVERIFY2(added != QColor(Qt::white),
             qPrintable(QStringLiteral("the added bar is painted as %1").arg(added.name())));
}

void TestQCPBars::containerEditRedraws()
{
    // The container API is public: bars->data()->add() changes the data behind the recording.
    mBars->setWidth(0.6);
    mPlot->xAxis->setRange(0, 5);
    mPlot->yAxis->setRange(0, 4);
    mBars->setData(QVector<double> { 1 }, QVector<double> { 1 });
    mPlot->replot();
    QCOMPARE(pixelAt(frameOf(mPlot), mPlot, 3.0, 1.5), QColor(Qt::white));

    mBars->data()->add(QCPBarsData(3, 3));
    mPlot->replot();
    const QColor edited = pixelAt(frameOf(mPlot), mPlot, 3.0, 1.5);
    QVERIFY2(edited != QColor(Qt::white),
             qPrintable(QStringLiteral("the container edit is painted as %1").arg(edited.name())));
}

void TestQCPBars::groupedBarsFollowAPan()
{
    // A grouped bar's position is in pixels: a pan moves it, so the recording must be remade.
    QCPBars* first = nullptr;
    QCPBars* second = nullptr;
    groupedPair(mPlot, first, second);
    for (QCPBars* bars : { first, second })
    {
        bars->setWidth(0.6);
        bars->setData(QVector<double> { 2, 3 }, QVector<double> { 1, 1 });
    }
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot();
    QVERIFY2(barLeftEdge(frameOf(mPlot), mPlot, 0.5) > 0, "the grouped bar must be painted");

    const int shift = leftEdgeShift(mPlot, [this] { return frameOf(mPlot); }, 0.5, 1.0);
    QVERIFY2(qAbs(shift) <= 1,
             qPrintable(QStringLiteral("the grouped bar moved %1 px off the axis").arg(shift)));
}

void TestQCPBars::stackedBarsFollowAPan()
{
    // A stacked bar's own rect is in pixels too (stacking gap, outline): a pan moves it.
    QCPBars* below = nullptr;
    QCPBars* above = nullptr;
    stackedPair(mPlot, below, above);
    for (QCPBars* bars : { below, above })
    {
        bars->setWidth(0.6);
        bars->setData(QVector<double> { 2, 3 }, QVector<double> { 1, 1 });
    }
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot();
    QVERIFY2(barLeftEdge(frameOf(mPlot), mPlot, 1.5) > 0, "the stacked bar must be painted");

    const int shift = leftEdgeShift(mPlot, [this] { return frameOf(mPlot); }, 1.5, 1.0);
    QVERIFY2(qAbs(shift) <= 1,
             qPrintable(QStringLiteral("the stacked bar moved %1 px off the axis").arg(shift)));
}

void TestQCPBars::groupedBarsFollowAPanOnGpu()
{
    QWidget host;
    QCustomPlot* plot = shownPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    QCPBars* first = nullptr;
    QCPBars* second = nullptr;
    groupedPair(plot, first, second);
    for (QCPBars* bars : { first, second })
    {
        bars->setWidth(0.6);
        bars->setData(QVector<double> { 2, 3 }, QVector<double> { 1, 1 });
    }
    plot->xAxis->grid()->setVisible(false);
    plot->yAxis->grid()->setVisible(false);
    plot->xAxis->setRange(0, 4);
    plot->yAxis->setRange(0, 4);
    plot->replot();
    QTRY_VERIFY(!plot->isRepaintQueued());
    const QImage before = plot->grabFramebuffer();
    QVERIFY2(barLeftEdge(before, plot, 0.5) > 0, "the grouped bar must be painted");

    const int shift = leftEdgeShift(plot, [plot] { return plot->grabFramebuffer(); }, 0.5, 1.0);
    QVERIFY2(qAbs(shift) <= 1,
             qPrintable(QStringLiteral("the grouped bar moved %1 px off the axis").arg(shift)));
}

void TestQCPBars::stackedBarsFollowAPanOnGpu()
{
    QWidget host;
    QCustomPlot* plot = shownPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    QCPBars* below = nullptr;
    QCPBars* above = nullptr;
    stackedPair(plot, below, above);
    for (QCPBars* bars : { below, above })
    {
        bars->setWidth(0.6);
        bars->setData(QVector<double> { 2, 3 }, QVector<double> { 1, 1 });
    }
    plot->xAxis->grid()->setVisible(false);
    plot->yAxis->grid()->setVisible(false);
    plot->xAxis->setRange(0, 4);
    plot->yAxis->setRange(0, 4);
    plot->replot();
    QTRY_VERIFY(!plot->isRepaintQueued());
    const QImage before = plot->grabFramebuffer();
    QVERIFY2(barLeftEdge(before, plot, 1.5) > 0, "the stacked bar must be painted");

    const int shift = leftEdgeShift(plot, [plot] { return plot->grabFramebuffer(); }, 1.5, 1.0);
    QVERIFY2(qAbs(shift) <= 1,
             qPrintable(QStringLiteral("the stacked bar moved %1 px off the axis").arg(shift)));
}

void TestQCPBars::stackedBarFollowsTheBarBelow()
{
    // A stacked bar's base is the bar below it at record time: when that bar grows, the base moves.
    auto* below = colouredBars(mPlot, Qt::red, 1.0);
    auto* above = colouredBars(mPlot, Qt::green, 1.0);
    above->moveAbove(QCPHandle<QCPBars>(below));
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot();
    const int base = lowestEdgeOf(frameOf(mPlot), mPlot, 2.0, QColor(Qt::green));
    QVERIFY2(base > 0, "the upper bar must be painted");

    below->setData(QVector<double> { 2, 3 }, QVector<double> { 2, 2 }); // it grew under the upper bar
    mPlot->replot();
    const int raised = lowestEdgeOf(frameOf(mPlot), mPlot, 2.0, QColor(Qt::green));
    QVERIFY2(raised >= 0, "the upper bar must still be painted");
    QVERIFY2(raised < base - 1,
             qPrintable(QStringLiteral("the upper bar's base stayed at %1 px").arg(base)));
}

void TestQCPBars::moveAboveRestacks()
{
    // Moving a bar above its neighbour restacks both: the one that lost its base must redraw too.
    auto* first = colouredBars(mPlot, Qt::red, 3.0);
    auto* second = colouredBars(mPlot, Qt::green, 1.0);
    second->moveAbove(QCPHandle<QCPBars>(first));
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot();
    QCOMPARE(pixelAt(frameOf(mPlot), mPlot, 2.0, 3.5), QColor(Qt::green));

    first->moveAbove(QCPHandle<QCPBars>(second));
    mPlot->replot();
    QCOMPARE(pixelAt(frameOf(mPlot), mPlot, 2.0, 3.5), QColor(Qt::red));
}

void TestQCPBars::theChainOpRefusesADeadBar()
{
    // A handle is the safe way to name the bar below: a dead one is a misuse, not an unstack.
    auto plot = std::make_unique<QCustomPlot>();
    auto bottom = plot->add<QCPBars>().setData({ 1 }, { 1 });
    auto middle = plot->add<QCPBars>().setData({ 1 }, { 1 });
    auto top = plot->add<QCPBars>().setData({ 1 }, { 1 });
    middle.moveAbove(bottom);
    top.moveAbove(middle);
    QCOMPARE(top->barBelow(), middle.get());

    std::unique_ptr<QCPBars> doomed = plot->take(bottom);
    QVERIFY(doomed);
    doomed.reset();

    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    middle.moveAbove(bottom);
    qcp::setMisuseHandler(nullptr);

    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(QString::fromStdString(test_misuse::calls.front().what),
             QStringLiteral("the bar handle is dead"));
    QCOMPARE(top->barBelow(), middle.get());
}

void TestQCPBars::aBarLeavingItsSystemLeavesItsStackAndGroup()
{
    mPlot->resize(400, 300);
    auto* rect2 = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPLayoutElement>(rect2)));
    auto* lower = mPlot->add<QCPBars>().get();
    auto* upper = mPlot->add<QCPBars>().get();
    lower->setData({ 1, 2, 3 }, { 1, 1, 1 });
    upper->setData({ 1, 2, 3 }, { 1, 1, 1 });
    lower->setBrush(QBrush(Qt::red));
    upper->setBrush(QBrush(Qt::blue));
    upper->moveAbove(QCPHandle<QCPBars>(lower));
    QCOMPARE(upper->barBelow(), lower);
    auto* group = new QCPBarsGroup(mPlot);
    lower->setBarsGroup(QCPHandle<QCPBarsGroup>(group));
    upper->setBarsGroup(QCPHandle<QCPBarsGroup>(group));
    QCOMPARE(group->bars().size(), 2);

    QCPAxis* otherKey = rect2->axis(QCPAxis::atBottom);
    QCPAxis* otherValue = rect2->axis(QCPAxis::atLeft);
    upper->setSystem(QCPHandle<QCPCoordinateSystem>(
        rect2->system(QCPHandle<QCPAxisBase>(otherKey), QCPHandle<QCPAxisBase>(otherValue))));

    // The stack and the group were the old system's: the bar left both, and the other kept its
    // place instead of holding a link into a frame it no longer shares.
    QCOMPARE(upper->barBelow(), nullptr);
    QCOMPARE(upper->barAbove(), nullptr);
    QCOMPARE(lower->barAbove(), nullptr);
    QCOMPARE(upper->barsGroup(), nullptr);
    QCOMPARE(qcp::pointers(group->bars()), QList<QCPBars*> { lower });
    QCOMPARE(qcp::pointers(rect2->plottables()), QList<QCPPlottable*> { upper });

    // Both are drawn, each in its own rect: a bar's body shows its own brush in either frame.
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QImage image = mPlot->toPixmap().toImage();
    const QPoint inFirst(qRound(mPlot->xAxis->coordToPixel(2)), qRound(mPlot->yAxis->coordToPixel(0.5)));
    const QPoint inSecond(qRound(otherKey->coordToPixel(2)), qRound(otherValue->coordToPixel(0.5)));
    QCOMPARE(image.pixelColor(inFirst), QColor(Qt::red));
    QCOMPARE(image.pixelColor(inSecond), QColor(Qt::blue));
}

void TestQCPBars::aBarKeepsItsStackAndGroupWithinItsArea()
{
    mPlot->resize(400, 300);
    QCPAxis* top = mPlot->axisRect()->addAxis(QCPAxis::atTop);
    QCPAxis* right = mPlot->axisRect()->addAxis(QCPAxis::atRight);
    auto* lower = mPlot->add<QCPBars>().get();
    auto* upper = mPlot->add<QCPBars>().get();
    lower->setData({ 1, 2, 3 }, { 1, 1, 1 });
    upper->setData({ 1, 2, 3 }, { 1, 1, 1 });
    upper->moveAbove(QCPHandle<QCPBars>(lower));
    auto* group = new QCPBarsGroup(mPlot);
    lower->setBarsGroup(QCPHandle<QCPBarsGroup>(group));
    upper->setBarsGroup(QCPHandle<QCPBarsGroup>(group));
    QCOMPARE(group->bars().size(), 2);

    // The 2.x axis swap: one axis at a time, both pairs inside this rect's area.
    for (QCPBars* bar : { lower, upper })
    {
        bar->setKeyAxis(QCPHandle<QCPAxis>(top));
        bar->setValueAxis(QCPHandle<QCPAxis>(right));
    }

    // A stack and a group are drawn in one area's pixels: crossing its systems keeps both.
    QCOMPARE(upper->barBelow(), lower);
    QCOMPARE(lower->barAbove(), upper);
    QCOMPARE(lower->barsGroup(), group);
    QCOMPARE(upper->barsGroup(), group);
    QCOMPARE(qcp::pointers(group->bars()), (QList<QCPBars*> { lower, upper }));
    QCOMPARE(upper->system(), mPlot->axisRect()->system(QCPHandle<QCPAxisBase>(top),
                                                       QCPHandle<QCPAxisBase>(right)));
}

void TestQCPBars::restackMovesTheGroupSiblingsToTheCentre()
{
    // A group centres its members from the base each one stands on: stacking one member on another
    // leaves the group with a single base, so the bar that bar was paired with moves to the centre.
    QCustomPlot restacked(0);
    QCustomPlot alone(0);
    for (QCustomPlot* plot : { &restacked, &alone })
    {
        plot->resize(300, 200); // the frame of the assertion: a resize would re-record everything
        plot->xAxis->setRange(0, 4);
        plot->yAxis->setRange(0, 4);
    }
    auto* group = new QCPBarsGroup(&restacked);
    QCPBars* const lower = colouredBars(&restacked, Qt::red);
    QCPBars* const upper = colouredBars(&restacked, Qt::blue);
    group->append(QCPHandle<QCPBars>(lower));
    group->append(QCPHandle<QCPBars>(upper));
    colouredBars(&alone, Qt::red);
    restacked.replot();
    alone.replot();
    const int sideBySide = leftEdgeOf(frameOf(&restacked), &restacked, 0.5, QColor(Qt::red));
    const int centred = leftEdgeOf(frameOf(&alone), &alone, 0.5, QColor(Qt::red));
    QVERIFY2(sideBySide < centred - 1,
             qPrintable(QStringLiteral("the two bars must first be side by side (red at %1, centre %2)")
                            .arg(sideBySide)
                            .arg(centred)));

    upper->moveAbove(QCPHandle<QCPBars>(lower));
    restacked.replot();
    const int moved = leftEdgeOf(frameOf(&restacked), &restacked, 0.5, QColor(Qt::red));
    QVERIFY2(moved == centred,
             qPrintable(QStringLiteral("the bar left on its own must move to the centre (at %1, "
                                       "centre %2)")
                            .arg(moved)
                            .arg(centred)));
}

void TestQCPBars::groupJoinShiftsTheOthers()
{
    // A bar joining a group re-centres the others: the plot that gained it must render like one
    // that had the member from the start.
    QCustomPlot joined(0);
    QCustomPlot reference(0);
    for (QCustomPlot* plot : { &joined, &reference })
    {
        plot->resize(300, 200); // the frame of the assertion: a resize would re-record everything
        plot->xAxis->setRange(0, 4);
        plot->yAxis->setRange(0, 4);
    }
    auto* group = new QCPBarsGroup(&joined);
    group->append(QCPHandle<QCPBars>(colouredBars(&joined, Qt::red)));
    group->append(QCPHandle<QCPBars>(colouredBars(&joined, Qt::green)));
    auto* referenceGroup = new QCPBarsGroup(&reference);
    referenceGroup->append(QCPHandle<QCPBars>(colouredBars(&reference, Qt::red)));
    referenceGroup->append(QCPHandle<QCPBars>(colouredBars(&reference, Qt::green)));
    referenceGroup->append(QCPHandle<QCPBars>(colouredBars(&reference, Qt::blue)));
    joined.replot(); // the two-bar group is on screen, and recorded
    reference.replot();

    // a third member re-centres red and green
    group->append(QCPHandle<QCPBars>(colouredBars(&joined, Qt::blue)));
    joined.replot();
    QCOMPARE(leftEdgeOf(frameOf(&joined), &joined, 0.5, QColor(Qt::red)),
             leftEdgeOf(frameOf(&reference), &reference, 0.5, QColor(Qt::red)));
}

void TestQCPBars::groupedBarsOnALogAxis()
{
    // A group spacing in plot coordinates is a coordinate offset on a linear axis only: switching
    // the axis to logarithmic must re-record the bars on their new pixels.
    QCustomPlot changed(0);
    QCustomPlot reference(0);
    for (QCustomPlot* plot : { &changed, &reference })
    {
        plot->resize(300, 200); // the frame of the assertion: a resize would re-record everything
        plot->xAxis->setRange(0.5, 200);
        plot->yAxis->setRange(0, 4);
    }
    auto* group = new QCPBarsGroup(&changed);
    group->setSpacingType(QCPBarsGroup::stPlotCoords);
    group->setSpacing(0.1);
    group->append(QCPHandle<QCPBars>(colouredBars(&changed, Qt::red)));
    group->append(QCPHandle<QCPBars>(colouredBars(&changed, Qt::green)));
    auto* referenceGroup = new QCPBarsGroup(&reference);
    referenceGroup->setSpacingType(QCPBarsGroup::stPlotCoords);
    referenceGroup->setSpacing(0.1);
    referenceGroup->append(QCPHandle<QCPBars>(colouredBars(&reference, Qt::red)));
    referenceGroup->append(QCPHandle<QCPBars>(colouredBars(&reference, Qt::green)));
    changed.replot(); // first frame on a linear key axis
    reference.xAxis->setScale(QCPScale::log());
    reference.replot();

    changed.xAxis->setScale(QCPScale::log()); // the axis the reference always had
    changed.replot();
    QCOMPARE(leftEdgeOf(frameOf(&changed), &changed, 0.5, QColor(Qt::red)),
             leftEdgeOf(frameOf(&reference), &reference, 0.5, QColor(Qt::red)));
}

void TestQCPBars::plotWidthBarsNeverReRecord()
{
    // A width in plot coordinates is a data position: a pan and a zoom both reuse the recording.
    auto* bars = mPlot->add<CountingBars>().get();
    bars->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 1, 2, 3 });
    mPlot->resize(300, 200);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot();
    const int recorded = bars->recordings();
    QVERIFY2(recorded > 0, "the first frame must record");

    mPlot->xAxis->setRange(1, 5); // a pan
    mPlot->replot();
    QCOMPARE(bars->recordings(), recorded);

    mPlot->xAxis->setRange(0.5, 1.5); // a zoom: a new scale, and still no new recording
    mPlot->replot();
    QCOMPARE(bars->recordings(), recorded);
}

void TestQCPBars::pixelWidthBarsReRecordOnEveryPan()
{
    // A width in pixels is baked out of the transform: any new transform remakes the recording,
    // a pan included (the pixels it baked all moved).
    auto* bars = mPlot->add<CountingBars>().get();
    bars->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 1, 2, 3 });
    bars->setWidth(8);
    bars->setWidthType(QCPBars::wtAbsolute);
    mPlot->resize(300, 200);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot();
    const int recorded = bars->recordings();
    QVERIFY2(recorded > 0, "the first frame must record");

    mPlot->xAxis->setRange(1, 5); // a pan: same width, but every baked pixel moved
    mPlot->replot();
    QCOMPARE(bars->recordings(), recorded + 1);

    mPlot->xAxis->setRange(0.5, 1.5); // a zoom: a new scale as well
    mPlot->replot();
    QCOMPARE(bars->recordings(), recorded + 2);
}

void TestQCPBars::barsSelectionReRecordsAndUsesTheDecorator()
{
    auto* bars = mPlot->add<CountingBars>().get();
    bars->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 2, 2, 2 });
    bars->setWidth(0.6);
    bars->setPen(Qt::NoPen); // fill only, so the pixel read is the brush
    // The probes sit on ticks: a dotted grid line's dash phase there differs by platform.
    mPlot->xAxis->grid()->setVisible(false);
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->resize(300, 200);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot();
    const int recorded = bars->recordings();

    const auto pixelOfBar = [this](double key)
    {
        const QImage image = mPlot->toPixmap(300, 200).toImage();
        const double dpr = image.devicePixelRatio();
        return image.pixelColor(qRound(mPlot->xAxis->coordToPixel(key) * dpr),
                                qRound(mPlot->yAxis->coordToPixel(1) * dpr));
    };
    const QColor selected = bars->selectionDecorator()->brush().color();
    const QColor unselected = pixelOfBar(2);
    QVERIFY2(unselected != selected, "the bar is already drawn selected");

    bars->setSelectable(QCP::stSingleData); // otherwise the whole plottable is one selection
    bars->setSelection(QCPDataSelection(QCPDataRange(1, 2)));
    mPlot->replot();
    QCOMPARE(bars->recordings(), recorded + 1); // once, for the new look
    QCOMPARE(pixelOfBar(2), selected);          // the selected bar wears the decorator's brush
    QCOMPARE(pixelOfBar(1), unselected);        // its neighbour did not change
}

void TestQCPBars::bracketDecorationOverTheBars()
{
    // The bracket decorator marks the ends of a selection: it must stay visible over the bar it
    // marks, which is drawn by the GPU on screen.
    QWidget host;
    QCustomPlot* plot = shownPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    auto* bars = plot->add<QCPBars>().get();
    bars->setData(QVector<double> { 1 }, QVector<double> { 2 });
    bars->setWidth(0.6);
    bars->setPen(Qt::NoPen);
    bars->setBrush(Qt::blue);
    plot->xAxis->setRange(0, 2);
    plot->yAxis->setRange(0, 4);

    auto bracket = std::make_unique<QCPSelectionDecoratorBracket>();
    bracket->setBracketStyle(QCPSelectionDecoratorBracket::bsSquareBracket);
    bracket->setBracketPen(QPen(Qt::green, 3));
    bracket->setBrush(Qt::blue); // the selected bar's fill, under the brackets
    bracket->setBracketWidth(10);
    bracket->setBracketHeight(40);
    bars->setSelectionDecorator(std::move(bracket));
    bars->setSelectable(QCP::stSingleData);
    bars->setSelection(QCPDataSelection(QCPDataRange(0, 1)));

    plot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(10);
    const QImage frame = plot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    // The brackets sit on the bar's top pixel and are 40 pixels tall: the vertical stroke runs
    // through the bar, six pixels under its top edge.
    const QColor over
        = frame.pixelColor(qRound(plot->xAxis->coordToPixel(1) * dpr),
                           qRound((plot->yAxis->coordToPixel(2) + 6) * dpr));
    QVERIFY2(over.green() > 150 && over.red() < 120 && over.blue() < 120,
             qPrintable(QStringLiteral("the bar covers its bracket: %1").arg(over.name())));
}

// A bracket decorator subclass may redraw the brackets: the recording must not take the built-in
// outline for it.
void TestQCPBars::bracketSubclassKeepsItsDrawBracket()
{
    QWidget host;
    QCustomPlot* plot = shownPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    auto* bars = plot->add<QCPBars>().get();
    bars->setData(QVector<double> { 1 }, QVector<double> { 2 });
    bars->setWidth(0.6);
    bars->setPen(Qt::NoPen);
    bars->setBrush(QColor(40, 40, 200));
    plot->xAxis->setRange(0, 2);
    plot->yAxis->setRange(0, 4);

    auto bracket = std::make_unique<CustomBracket>();
    bracket->setBracketStyle(QCPSelectionDecoratorBracket::bsSquareBracket);
    bracket->setBracketPen(QPen(Qt::green, 3));
    bracket->setBracketWidth(10);
    bracket->setBracketHeight(40);
    CustomBracket* drawn = bracket.get();
    bars->setSelectionDecorator(std::move(bracket));
    bars->setSelectable(QCP::stSingleData);
    bars->setSelection(QCPDataSelection(QCPDataRange(0, 1)));

    plot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(10);
    const QImage frame = plot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    QVERIFY2(drawn->draws > 0, "the subclass never drew its bracket");
    const QColor over
        = frame.pixelColor(qRound(plot->xAxis->coordToPixel(1) * dpr),
                           qRound((plot->yAxis->coordToPixel(2) + 6) * dpr));
    QVERIFY2(over.red() > 150 && over.blue() > 150 && over.green() < 120,
             qPrintable(QStringLiteral("the built-in bracket is drawn over the subclass's: %1")
                            .arg(over.name())));
}

void TestQCPBars::barsPanDoesNotReRecord()
{
    // 10 000 bars, all positions in plot coordinates: a pan reuses both the recording and the
    // triangles extruded for its outlines (Review Focus 2).
    QWidget host;
    QCustomPlot* plot = shownPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    auto* bars = plot->add<CountingBars>().get();
    bars->setData(spreadKeys(10000), flatValues(10000));
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 1);
    plot->replot();
    QTRY_VERIFY(!plot->isRepaintQueued());
    QCoreApplication::processEvents();
    const int recorded = bars->recordings();
    const quint64 extruded = QCPLineExtruder::extruderCallCount();
    QVERIFY2(recorded > 0, "the first frame must record");
    QVERIFY2(extruded > 0, "the first frame must extrude the bar outlines");

    plot->xAxis->setRange(0.002, 10.002); // a pan: same span, shifted
    plot->replot();
    QTRY_VERIFY(!plot->isRepaintQueued());
    QCoreApplication::processEvents();
    QCOMPARE(bars->recordings(), recorded);
    QCOMPARE(QCPLineExtruder::extruderCallCount(), extruded);
}

void TestQCPBars::barsOnTheKeyBoundEdgeAreHit_data()
{
    QTest::addColumn<bool>("horizontalKey");
    QTest::addColumn<bool>("reversed");
    QTest::addColumn<bool>("upperEnd");
    for (const bool horizontal : { true, false })
        for (const bool reversed : { false, true })
            for (const bool upper : { false, true })
            {
                const QByteArray name
                    = QStringLiteral("%1 key axis, %2, %3 bound")
                          .arg(QString::fromLatin1(horizontal ? "horizontal" : "vertical"),
                               QString::fromLatin1(reversed ? "reversed" : "forward"),
                               QString::fromLatin1(upper ? "upper" : "lower"))
                          .toLatin1();
                QTest::newRow(name.constData()) << horizontal << reversed << upper;
            }
}

// The visible window keeps a bar whose near edge lands exactly on the key bound, and drops the one
// a pixel further out. Both are only a pixel apart, so this pins which side of the edge is inside.
void TestQCPBars::barsOnTheKeyBoundEdgeAreHit()
{
    QFETCH(bool, horizontalKey);
    QFETCH(bool, reversed);
    QFETCH(bool, upperEnd);

    mPlot->resize(300, 200);
    QCPAxis* keyAxis = horizontalKey ? mPlot->xAxis : mPlot->yAxis;
    QCPAxis* valueAxis = horizontalKey ? mPlot->yAxis : mPlot->xAxis;
    keyAxis->setRange(0, 10);
    keyAxis->setRangeReversed(reversed);
    valueAxis->setRange(0, 1);
    // A click may reach outside the axis rect here, so only the bars' visible window decides.
    mPlot->setInteractions(QCP::iSelectPlottablesBeyondAxisRect);
    mPlot->replot();

    // A bar one key unit wide has its edges half a unit either side of its key, so a key half a
    // unit past the bound lands its near edge on the bound pixel exactly.
    const double keysPerPixel = keyAxis->range().size()
        / (horizontalKey ? mPlot->axisRect()->width() : mPlot->axisRect()->height());
    const double bound = upperEnd ? keyAxis->range().upper : keyAxis->range().lower;
    const double outward = upperEnd ? 1.0 : -1.0;
    const double onEdge = bound + outward * 0.5;
    const double onePixelOut = onEdge + outward * keysPerPixel;

    auto* bars = keyAxis->axisRect()
                     ->add<QCPBars>(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis))
                     .get();
    bars->setWidth(1.0);
    bars->setData(QVector<double> { 5.0, onEdge, onePixelOut },
                  QVector<double> { 1.0, 1.0, 1.0 });

    const auto pixelOfKey = [&](double key)
    {
        const double keyPixel = keyAxis->coordToPixel(key);
        const double valuePixel = valueAxis->coordToPixel(0.5);
        return horizontalKey ? QCP::Pixels { keyPixel, valuePixel }
                             : QCP::Pixels { valuePixel, keyPixel };
    };
    const auto keyOfSelected = [&](const QCPDataSelection& selection)
    { return (bars->data()->constBegin() + selection.dataRange().begin())->key; };
    //! The key of the bar a click at \a key lands on, or NaN when the click hits no bar.
    const auto keyClicked = [&](double key)
    {
        QVariant details;
        const QCP::Pixels at = pixelOfKey(key);
        if (bars->selectTest(QPointF(at.x, at.y), false, &details) < 0)
            return qQNaN();
        return keyOfSelected(details.value<QCPDataSelection>());
    };

    // The bar one pixel out overlaps the one on the bound with a single pixel to spare: that sliver
    // is the only place a click can tell the two apart.
    const double sliver = onePixelOut + outward * (0.5 - keysPerPixel * 0.5);

    QCOMPARE(keyClicked(5.0), 5.0);
    QVERIFY2(keyClicked(onEdge) == onEdge, "a bar whose near edge lands on the bound is hit");
    QVERIFY2(qIsNaN(keyClicked(sliver)), "a bar one pixel outside the bound is not hit");

    const auto rectAround = [](QCP::Pixels at) { return QRectF(at.x - 3, at.y - 3, 6, 6); };
    const QCPDataSelection overBound = bars->selectTestRect(rectAround(pixelOfKey(onEdge)), false);
    QCOMPARE(overBound.dataPointCount(), 1);
    QCOMPARE(keyOfSelected(overBound), onEdge);
    const QCPDataSelection overSliver = bars->selectTestRect(rectAround(pixelOfKey(sliver)), false);
    QCOMPARE(overSliver.dataPointCount(), 1);
    QCOMPARE(keyOfSelected(overSliver), onEdge); // the bar one pixel out is not reported
}

// A click on a bar selects that bar, as 2.x did: the recording hit test must name the data point,
// not the whole series.
void TestQCPBars::aClickSelectsTheBarUnderTheCursor()
{
    // selectEvent is what the plot calls on a click, and it is protected: reach it through a subclass.
    class ClickableBars : public QCPBars
    {
    public:
        using QCPBars::QCPBars;
        void click(const QVariant& details)
        {
            bool changed = false;
            selectEvent(nullptr, false, details, &changed);
        }
    };
    auto* bars = mPlot->add<ClickableBars>().get();
    QVector<double> keys;
    QVector<double> values;
    for (int i = 0; i < 8; ++i)
    {
        keys << double(i);
        values << 1.0;
    }
    bars->setData(keys, values);
    bars->setWidth(0.8);
    bars->setSelectable(QCP::stSingleData);
    mPlot->xAxis->setRange(-0.5, 7.5);
    mPlot->yAxis->setRange(0, 2);
    mPlot->replot();

    const QPointF onTheFourthBar(mPlot->xAxis->coordToPixel(3.0),
                                 mPlot->yAxis->coordToPixel(0.5));
    QVariant details;
    QVERIFY2(bars->selectTest(onTheFourthBar, true, &details) >= 0, "the click missed the bar");
    bars->click(details);
    QCOMPARE(bars->selection().dataRangeCount(), 1);
    QCOMPARE(bars->selection().dataRange(0), QCPDataRange(3, 4));
}

void TestQCPBars::aBarFitKeepsTheBaselineOnTheAxis()
{
  // Bars start on the axis, as in matplotlib: the fit leaves the margin above the tallest bar and
  // none below the baseline.
  mBars->setData({1.0, 2.0, 3.0}, {2.0, 5.0, 10.0});

  mPlot->yAxis->rescale();

  QCOMPARE(mPlot->yAxis->range().lower, 0.0);
  QCOMPARE(mPlot->yAxis->range().upper, 10.5);
}

void TestQCPBars::aNegativeBarFitKeepsZeroOnTheAxis()
{
  // A negative bar chart hangs from the baseline: no margin above zero, the margin below the
  // lowest bar.
  mBars->setData({1.0, 2.0, 3.0}, {-2.0, -5.0, -10.0});

  mPlot->yAxis->rescale();

  QCOMPARE(mPlot->yAxis->range().upper, 0.0);
  QCOMPARE(mPlot->yAxis->range().lower, -10.5);
}
