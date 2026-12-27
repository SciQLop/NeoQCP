#include <QDir>
#include <QSignalSpy>
#include <QTest>
#include <QtDebug>
#include <QtTest/qtestspontaneevent.h>
#include <memory>
#include <thread>
#include <utility>
#include "test-qcustomplot.h"
#include "../misuse-recorder.h"
#include "../retire-helper.h"

namespace
{
QStringList gMessages;
void collectMessage(QtMsgType, const QMessageLogContext&, const QString& message)
{
    gMessages << message;
}
} // namespace

void TestQCustomPlot::init()
{
  mPlot = new QCustomPlot(0);
  mPlot->show();
  //QTest::qWait(150);
}

void TestQCustomPlot::cleanup()
{
  delete mPlot;
}

void TestQCustomPlot::anEmptyPlotReplotsQuietly()
{
    test_misuse::Scoped scoped;
    gMessages.clear();
    const QtMessageHandler previous = qInstallMessageHandler(collectMessage);

    QCustomPlot plot;
    plot.resize(640, 480);
    QCPGraph* graph = plot.axisRect()->add<QCPGraph>();
    graph->setData(QVector<double> { 0.0, 1.0, 2.0 }, QVector<double> { 0.0, 1.0, 0.0 });
    plot.replot();
    const QImage before = plot.toPixmap(QCPExportOptions { .size = QSize(640, 480) }).toImage();
    QVERIFY(!before.isNull());

    // A replot at an empty size draws nothing and says nothing.
    gMessages.clear(); // the offscreen platform's one-time QRhi notice is not the plot's business
    plot.resize(0, 0);
    plot.replot();
    QVERIFY2(gMessages.isEmpty(), qPrintable(gMessages.join(QLatin1Char('\n'))));

    // An export at an empty size refuses once, without a Qt warning.
    const bool saved = plot.savePng(QDir::tempPath() + "/neoqcp-empty-export.png");
    qInstallMessageHandler(previous);
    QVERIFY(!saved);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(gMessages.isEmpty(), qPrintable(gMessages.join(QLatin1Char('\n'))));
    QFile::remove(QDir::tempPath() + "/neoqcp-empty-export.png");

    // A real size again draws what it drew before.
    plot.resize(640, 480);
    plot.replot();
    const QImage after = plot.toPixmap(QCPExportOptions { .size = QSize(640, 480) }).toImage();
    QCOMPARE(after, before);
}

void TestQCustomPlot::interface_plottables()
{
  mPlot->setGeometry(50, 50, 500, 500);
  mPlot->axisRect()->setAutoMargins(QCP::msNone);
  mPlot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
  // set axes so plot coordinates equate pixel coordinates:
  mPlot->xAxis->setRange(mPlot->axisRect()->left(), mPlot->axisRect()->left()+mPlot->axisRect()->width());
  mPlot->yAxis->setRange(mPlot->axisRect()->top(), mPlot->axisRect()->top()+mPlot->axisRect()->height());
  mPlot->yAxis->setRangeReversed(true);
  
  QCPGraph *g1 = mPlot->add<QCPGraph>().get();
  QCPGraph *g2 = mPlot->add<QCPGraph>().get();
  g1->setData(QVector<double>() << 200 << 300, QVector<double>() << 100 << 120);
  g2->setData(QVector<double>() << 200 << 300, QVector<double>() << 106 << 126);

  QCPBars *b1 = mPlot->add<QCPBars>().get();
  b1->setWidth(50);
  b1->setData(QVector<double>() << 250, QVector<double>() << 150);

  // test selectivity of template parameter:
  QCOMPARE(mPlot->plottableAt<QCPGraph>(QPointF(250, 110), false, nullptr), g1);
  QCOMPARE(mPlot->plottableAt<QCPGraph>(QPointF(250, 113), false, nullptr), g2);
  QCOMPARE(mPlot->plottableAt<QCPGraph>(QPointF(250, 130), false, nullptr), static_cast<QCPGraph*>(nullptr));

  QCOMPARE(mPlot->plottableAt<QCPBars>(QPointF(250, 110), false, nullptr), b1);
  QCOMPARE(mPlot->plottableAt<QCPBars>(QPointF(250, 170), false, nullptr), static_cast<QCPBars*>(nullptr));

  // test returned datapoint:
  QCPDataPoint point;
  QCOMPARE(mPlot->plottableAt<QCPGraph>(QPointF(180, 100), false, &point), static_cast<QCPGraph*>(nullptr));
  QCOMPARE(point, (QCPDataPoint { -1, -1 }));
  QCOMPARE(mPlot->plottableAt<QCPGraph>(QPointF(200, 100), false, &point), g1);
  QCOMPARE(point, (QCPDataPoint { 0, 0 }));
  QCOMPARE(mPlot->plottableAt<QCPGraph>(QPointF(249, 110), false, &point), g1);
  QCOMPARE(point, (QCPDataPoint { 0, 0 }));
  QCOMPARE(mPlot->plottableAt<QCPGraph>(QPointF(251, 110), false, &point), g1);
  QCOMPARE(point, (QCPDataPoint { 1, 0 }));
  QCOMPARE(mPlot->plottableAt<QCPGraph>(QPointF(300, 120), false, &point), g1);
  QCOMPARE(point, (QCPDataPoint { 1, 0 }));

  /*
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  QApplication::processEvents();
  QTest::qWait(2000);
  */
}

void TestQCustomPlot::interface_items()
{
  mPlot->setGeometry(50, 50, 500, 500);
  mPlot->axisRect()->setAutoMargins(QCP::msNone);
  mPlot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
  // set axes so plot coordinates equate pixel coordinates:
  mPlot->xAxis->setRange(mPlot->axisRect()->left(), mPlot->axisRect()->left()+mPlot->axisRect()->width());
  mPlot->yAxis->setRange(mPlot->axisRect()->top(), mPlot->axisRect()->top()+mPlot->axisRect()->height());
  mPlot->yAxis->setRangeReversed(true);
  
  QCPItemLine *l1 = mPlot->add<QCPItemLine>();
  l1->start->set(QCP::Data { 200, 100 });
  l1->end->set(QCP::Data { 300, 120 });
  QCPItemLine *l2 = mPlot->add<QCPItemLine>();
  l2->start->set(QCP::Data { 200, 106 });
  l2->end->set(QCP::Data { 300, 126 });

  QCPItemTracer *t1 = mPlot->add<QCPItemTracer>();
  t1->position->set(QCP::Data { 250, 110 });
  t1->setStyle(QCPItemTracer::tsPlus);
  t1->setSize(QCP::PixelLength { 10 });

  // test selectivity of template parameter:
  QCOMPARE(mPlot->itemAt<QCPItemLine>(QPointF(250, 110), false), l1);
  QCOMPARE(mPlot->itemAt<QCPItemLine>(QPointF(250, 113), false), l2);
  QCOMPARE(mPlot->itemAt<QCPItemLine>(QPointF(250, 130), false), static_cast<QCPItemLine*>(nullptr));
  
  QCOMPARE(mPlot->itemAt<QCPItemTracer>(QPointF(250, 110), false), t1);
  QCOMPARE(mPlot->itemAt<QCPItemTracer>(QPointF(250, 130), false), static_cast<QCPItemTracer*>(nullptr));

  /*
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  QApplication::processEvents();
  QTest::qWait(2000);
  */
}

void TestQCustomPlot::rescaleAxes_GraphVisibility()
{
  mPlot->setGeometry(50, 50, 500, 500);
  // The margin has its own tests: these check which data a fit includes.
  mPlot->xAxis->setRescaleMargin(0);
  mPlot->yAxis->setRescaleMargin(0);
  
  QVERIFY(mPlot->addGraph());
  QVERIFY(mPlot->addGraph());
  mPlot->graph(0)->setData(QVector<double>()<<4<<5<<6, QVector<double>()<<-2<<-1<<0);
  mPlot->graph(1)->setData(QVector<double>()<<3<<5<<7, QVector<double>()<<-3<<-1<<1);
  mPlot->graph(1)->setVisible(false);
  
  // test rescaling with respect to all graphs, even invisible ones:
  mPlot->rescaleAxes({ .onlyVisible = false });
  QCOMPARE(mPlot->xAxis->range().lower, 3.0);
  QCOMPARE(mPlot->xAxis->range().upper, 7.0);
  QCOMPARE(mPlot->yAxis->range().lower, -3.0);
  QCOMPARE(mPlot->yAxis->range().upper, 1.0);
  
  // test rescaling with respect to all visible graphs:
  mPlot->rescaleAxes();
  QCOMPARE(mPlot->xAxis->range().lower, 4.0);
  QCOMPARE(mPlot->xAxis->range().upper, 6.0);
  QCOMPARE(mPlot->yAxis->range().lower, -2.0);
  QCOMPARE(mPlot->yAxis->range().upper, 0.0);
}

void TestQCustomPlot::rescaleAxes_FlatGraph()
{
  // test rescaling if only one graph is in plot and it's flat:
  mPlot->xAxis->setRescaleMargin(0);
  mPlot->yAxis->setRescaleMargin(0);
  mPlot->xAxis->setRange(10, 11);
  mPlot->yAxis->setRange(10, 11);
  QVERIFY(mPlot->addGraph());
  mPlot->graph(0)->setData(QVector<double>()<<2<<2<<2, QVector<double>()<<0<<0<<0);
  mPlot->rescaleAxes();
  QCOMPARE(mPlot->xAxis->range().lower, 1.5);
  QCOMPARE(mPlot->xAxis->range().upper, 2.5);
  QCOMPARE(mPlot->yAxis->range().lower, -0.5);
  QCOMPARE(mPlot->yAxis->range().upper, 0.5);
  
  // test rescaling when there are multiple graphs with different values but first graph is flat:
  mPlot->xAxis->setRange(10, 11);
  mPlot->yAxis->setRange(10, 11);
  QVERIFY(mPlot->addGraph());
  mPlot->graph(1)->setData(QVector<double>()<<-1<<0<<1, QVector<double>()<<-0.1<<0<<0.1);
  mPlot->rescaleAxes();
  QCOMPARE(mPlot->xAxis->range().lower, -1.0);
  QCOMPARE(mPlot->xAxis->range().upper, 2.0);
  QCOMPARE(mPlot->yAxis->range().lower, -0.1);
  QCOMPARE(mPlot->yAxis->range().upper, 0.1);
}

void TestQCustomPlot::rescaleAxes_MultipleFlatGraphs()
{
  // test rescaling when there are multiple flat graphs:
  mPlot->xAxis->setRescaleMargin(0);
  mPlot->yAxis->setRescaleMargin(0);
  QVERIFY(mPlot->addGraph());
  QVERIFY(mPlot->addGraph());
  mPlot->graph(0)->setData(QVector<double>()<<1<<2<<3, QVector<double>()<<0<<0<<0);
  mPlot->graph(1)->setData(QVector<double>()<<-1<<0<<1, QVector<double>()<<2<<2<<2);

  mPlot->rescaleAxes();

  QCOMPARE(mPlot->xAxis->range().lower, -1.0);
  QCOMPARE(mPlot->xAxis->range().upper, 3.0);
  QCOMPARE(mPlot->yAxis->range().lower, 0.0);
  QCOMPARE(mPlot->yAxis->range().upper, 2.0);
}

void TestQCustomPlot::calculateMargin_staleTickVectors()
{
  // Bug: calculateMargin() and draw() iterate mTickVector and access
  // mTickVectorLabels[i] without bounds checking. The vectors can desync
  // when setTickLabels(false) clears labels, a replot regenerates ticks
  // (but skips labels since mTickLabels is false), then setTickLabels(true)
  // re-enables label access without regenerating them.
  // Without the bounds check, this crashes with QVector::at() out of bounds.
  mPlot->setGeometry(50, 50, 500, 500);
  mPlot->yAxis->setRange(1, 100);

  // Replot populates mTickVector and mTickVectorLabels in sync
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  // Disable tick labels — this clears mTickVectorLabels (axis.cpp line 852)
  mPlot->yAxis->setTickLabels(false);

  // Replot regenerates mTickVector via setupTickVectors(), but does NOT
  // regenerate mTickVectorLabels (nullptr passed to generate() since
  // mTickLabels is false). Now mTickVector has entries, mTickVectorLabels is empty.
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  // Re-enable tick labels WITHOUT a replot. mTickLabels is now true,
  // but mTickVectorLabels is still empty from the clear above.
  mPlot->yAxis->setTickLabels(true);

  // calculateMargin iterates mTickVector.size() and accesses mTickVectorLabels[i].
  // Without bounds check: crash. With bounds check: safe.
  // The right and top axes are hidden and take no margin; the tick labels below and the axis
  // offset on the left do, which is what a stale tick vector must not turn into an abort.
  QCOMPARE(mPlot->axisRect()->calculateAutoMargin(QCP::msRight), 0);
  QCOMPARE(mPlot->axisRect()->calculateAutoMargin(QCP::msTop), 0);
  QVERIFY(mPlot->axisRect()->calculateAutoMargin(QCP::msBottom) > 0);
  QVERIFY(mPlot->axisRect()->calculateAutoMargin(QCP::msLeft) > 0);

  // If we reach here without crashing, the bounds check works
}

void TestQCustomPlot::dateTimeTicker_extremeZoomOutNoCrash()
{
    // Reproducer: on extreme zoom-out, tickStep exceeds int range and
    // qRound() (Qt 6.10+) asserts in qCheckedFPConversionToInteger.
    mPlot->setGeometry(50, 50, 500, 500);
    auto ticker = QSharedPointer<QCPAxisTickerDateTime>::create();
    mPlot->xAxis->setTicker(ticker);
    // Range spanning ~6000 years in seconds — triggers huge tickStep values
    mPlot->xAxis->setRange(0, 2e11);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    // If we reach here without asserting, the guard works
}

// QCPSelectionRect cancels on Escape, but QCustomPlot::keyPressEvent never passed the key on, so
// a rubber band being dragged could not be cancelled.
void TestQCustomPlot::escapeCancelsTheSelectionRect()
{
  mPlot->resize(400, 300);
  mPlot->setSelectionRectMode(QCP::srmZoom);
  mPlot->replot();
  QSignalSpy canceled(mPlot->selectionRect(), &QCPSelectionRect::canceled);
  const QPoint start = mPlot->axisRect()->rect().center();
  QMouseEvent press(QEvent::MouseButtonPress, start, mPlot->mapToGlobal(start), Qt::LeftButton,
                    Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &press);
  QVERIFY(mPlot->selectionRect()->isActive());

  QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &escape);
  QCOMPARE(canceled.count(), 1);
  QVERIFY(!mPlot->selectionRect()->isActive());
}

namespace {
void sendMouse(QCustomPlot* plot, QEvent::Type type, QPoint pos, Qt::MouseButtons buttons,
               Qt::KeyboardModifiers mods = Qt::NoModifier)
{
  QMouseEvent e(type, pos, plot->mapToGlobal(pos), Qt::LeftButton, buttons, mods);
  QCoreApplication::sendEvent(plot, &e);
}

void clickAt(QCustomPlot* plot, QPoint pos)
{
  sendMouse(plot, QEvent::MouseButtonPress, pos, Qt::LeftButton);
  sendMouse(plot, QEvent::MouseButtonRelease, pos, Qt::NoButton);
}

void dragFromTo(QCustomPlot* plot, QPoint from, QPoint to)
{
  sendMouse(plot, QEvent::MouseButtonPress, from, Qt::LeftButton);
  sendMouse(plot, QEvent::MouseMove, to, Qt::LeftButton);
  sendMouse(plot, QEvent::MouseButtonRelease, to, Qt::NoButton);
}

//! A flat graph at value 5 over keys [2, 8], axes [0, 10], laid out.
QCPGraph* flatGraph(QCustomPlot* plot, double value = 5)
{
  auto* g = plot->add<QCPGraph>().get();
  g->setData(QVector<double>{ 2, 5, 8 }, QVector<double>{ value, value, value });
  return g;
}

void layOut(QCustomPlot* plot, QCP::Interactions interactions)
{
  plot->resize(400, 300);
  plot->xAxis->setRange(0, 10);
  plot->yAxis->setRange(0, 10);
  plot->setInteractions(interactions);
  plot->replot();
}

QPoint pixelOf(QCustomPlot* plot, double key, double value)
{
  return QPoint(qRound(plot->xAxis->coordToPixel(key)), qRound(plot->yAxis->coordToPixel(value)));
}
} // namespace

// 2.x gave the clicked point's index to plottableClick; the signal now names the row and component.
void TestQCustomPlot::plottableClickReportsTheGraphsDataIndex()
{
  layOut(mPlot, QCP::iSelectPlottables);
  auto* graph = flatGraph(mPlot);
  QCPHandle<QCPPlottable> clicked;
  QCPDataPoint point;
  connect(mPlot, &QCustomPlot::plottableClick, mPlot,
          [&](const QCPHandle<QCPPlottable>& plottable, QCPDataPoint at, QMouseEvent*) {
            clicked = plottable;
            point = at;
          });
  clickAt(mPlot, pixelOf(mPlot, 8, 5));
  QCOMPARE(clicked.get(), static_cast<QCPPlottable*>(graph));
  QCOMPARE(point, (QCPDataPoint { 2, 0 }));
}

void TestQCustomPlot::plottableAtFillsTheDataPoint()
{
  layOut(mPlot, QCP::iSelectPlottables);
  auto* graph = flatGraph(mPlot);
  QCPDataPoint point;
  QCOMPARE(mPlot->plottableAt(pixelOf(mPlot, 8, 5), false, &point).get(),
           static_cast<QCPPlottable*>(graph));
  QCOMPARE(point, (QCPDataPoint { 2, 0 }));
  QVERIFY(!mPlot->plottableAt(QPointF(0, 0), false, &point));
  QCOMPARE(point, (QCPDataPoint { -1, -1 }));
}

void TestQCustomPlot::aDataPointPrintsAndCompares()
{
  const QCPDataPoint point { 3, 1 };
  QCOMPARE(point, (QCPDataPoint { 3, 1 }));
  QVERIFY(point != (QCPDataPoint { 3, 0 }));
  QString text;
  QDebug(&text) << point;
  QVERIFY2(text.contains("row=3"), qPrintable(text));
  QVERIFY2(text.contains("component=1"), qPrintable(text));
}

void TestQCustomPlot::aDefaultDataPointIsAMiss()
{
  const QCPDataPoint point;
  QCOMPARE(point, (QCPDataPoint { -1, -1 }));
  QCOMPARE(point.row, qsizetype(-1));
  QCOMPARE(point.component, -1);
}

void TestQCustomPlot::clickSignalsHandHandles()
{
  layOut(mPlot, QCP::iSelectPlottables);
  auto* graph = flatGraph(mPlot);
  auto item = mPlot->add<QCPItemLine>();
  item->start->setCoords(1, 1);
  item->end->setCoords(3, 3);
  QCPHandle<QCPPlottable> clickedPlottable;
  QCPDataPoint clickedPoint;
  QCPHandle<QCPItem> clickedItem;
  QCPHandle<QCPAxis> clickedAxis;
  connect(mPlot, &QCustomPlot::plottableClick, mPlot,
          [&](const QCPHandle<QCPPlottable>& p, QCPDataPoint at, QMouseEvent*) {
            clickedPlottable = p;
            clickedPoint = at;
          });
  connect(mPlot, &QCustomPlot::itemClick, mPlot,
          [&](const QCPHandle<QCPItem>& i, QMouseEvent*) { clickedItem = i; });
  connect(mPlot, &QCustomPlot::axisClick, mPlot,
          [&](const QCPHandle<QCPAxis>& a, QCPAxis::SelectablePart, QMouseEvent*) {
            clickedAxis = a;
          });
  clickAt(mPlot, pixelOf(mPlot, 5, 5));
  QCOMPARE(clickedPlottable.get(), static_cast<QCPPlottable*>(graph));
  QCOMPARE(clickedPoint, (QCPDataPoint { 1, 0 }));

  clickAt(mPlot, pixelOf(mPlot, 2, 2));
  QCOMPARE(clickedItem.get(), static_cast<QCPItem*>(item.get()));

  const QPoint onXAxis(qRound(mPlot->xAxis->coordToPixel(5.0)),
                       mPlot->axisRect()->bottom() + 4);
  clickAt(mPlot, onXAxis);
  QCOMPARE(clickedAxis.get(), static_cast<QCPAxis*>(mPlot->xAxis.get()));
}

// A slot deleting the plottable from its own selection signal: QCP must not touch it afterwards.
void TestQCustomPlot::clickSlotDeletingTheGraphIsSafe()
{
  layOut(mPlot, QCP::iSelectPlottables);
  auto* g = flatGraph(mPlot);
  connect(g, &QCPPlottable::selectionChanged, mPlot,
          [this, g] { mPlot->removePlottable(QCPHandle<QCPPlottable>(g));; });
  clickAt(mPlot, pixelOf(mPlot, 5, 5));
  QCOMPARE(mPlot->plottableCount(), 0);
}

void TestQCustomPlot::deselectSlotDeletingTheClickedGraphIsSafe()
{
  layOut(mPlot, QCP::iSelectPlottables);
  auto* selected = flatGraph(mPlot, 2);
  auto* clicked = flatGraph(mPlot, 8);
  selected->setSelection(QCPDataSelection(QCPDataRange(0, 3)));
  connect(selected, &QCPPlottable::selectionChanged, mPlot,
          [this, clicked] { mPlot->removePlottable(QCPHandle<QCPPlottable>(clicked));; });
  clickAt(mPlot, pixelOf(mPlot, 5, 8));
  QCOMPARE(mPlot->plottableCount(), 1);
  QVERIFY(!selected->selected());
}

void TestQCustomPlot::rectDeselectSlotDeletingACandidateIsSafe()
{
  layOut(mPlot, QCP::iSelectPlottables);
  mPlot->setSelectionRectMode(QCP::srmSelect);
  auto* selected = flatGraph(mPlot, 2);
  auto* candidate = flatGraph(mPlot, 8);
  selected->setSelection(QCPDataSelection(QCPDataRange(0, 3)));
  connect(selected, &QCPPlottable::selectionChanged, mPlot,
          [this, candidate] { mPlot->removePlottable(QCPHandle<QCPPlottable>(candidate));; });
  dragFromTo(mPlot, pixelOf(mPlot, 1, 9), pixelOf(mPlot, 9, 7));
  QCOMPARE(mPlot->plottableCount(), 1);
}

void TestQCustomPlot::clickSlotDeletingTheItemIsSafe()
{
  layOut(mPlot, QCP::iSelectItems);
  auto line = mPlot->add<QCPItemLine>();
  line->start->set(QCP::Data { 2, 5 });
  line->end->set(QCP::Data { 8, 5 });
  connect(line, &QCPItem::selectionChanged, mPlot,
          [this, line] { mPlot->removeItem(QCPHandle<QCPItem>(line));; });
  clickAt(mPlot, pixelOf(mPlot, 5, 5));
  QCOMPARE(mPlot->itemCount(), 0);
}

void TestQCustomPlot::deleteKeySlotDeletingEveryItemIsSafe()
{
  layOut(mPlot, QCP::iSelectItems);
  for (int i = 0; i < 3; ++i)
  {
    auto line = mPlot->add<QCPItemLine>();
    line->setSelected(true);
    connect(line, &QCPItem::deleteRequested, mPlot,
            [this] { QVERIFY(mPlot->clearItems() > 0); });
  }
  QKeyEvent del(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &del);
  QCOMPARE(mPlot->itemCount(), 0);
}

// A key is also the plot's own signal: the key of Left arrives, press and release, with the
// auto-repeat flag the event carried.
void TestQCustomPlot::keysReachASlot()
{
  layOut(mPlot, QCP::Interactions());
  QList<QPair<int, bool>> presses, releases; // key, auto repeat
  connect(mPlot, &QCustomPlot::keyPress, mPlot, [&presses](QKeyEvent* event)
          { presses << qMakePair(event->key(), event->isAutoRepeat()); });
  connect(mPlot, &QCustomPlot::keyRelease, mPlot, [&releases](QKeyEvent* event)
          { releases << qMakePair(event->key(), event->isAutoRepeat()); });
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &press);
  QKeyEvent repeat(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier, QString(), true, 2);
  QCoreApplication::sendEvent(mPlot, &repeat);
  QKeyEvent release(QEvent::KeyRelease, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &release);
  QCOMPARE(presses.size(), 2);
  QCOMPARE(presses.at(0), qMakePair(int(Qt::Key_Left), false));
  QCOMPARE(presses.at(1), qMakePair(int(Qt::Key_Left), true));
  QCOMPARE(releases.size(), 1);
  QCOMPARE(releases.at(0), qMakePair(int(Qt::Key_Left), false));
}

namespace
{
QStringList gKeyOrder;
void recordHook(QInputEvent*, bool afterDelivery) { gKeyOrder << (afterDelivery ? "hook after" : "hook before"); }
}

// The bindings' hook sees each input event before and after its signals, so a binding can end the event's
// life once no slot can reach it. The previous hook comes back, so the hook is one the binding owns.
void TestQCustomPlot::keyEventHookRunsAroundTheKeySignals()
{
  layOut(mPlot, QCP::Interactions());
  gKeyOrder.clear();
  connect(mPlot, &QCustomPlot::keyPress, mPlot, [](QKeyEvent*) { gKeyOrder << "press"; });
  connect(mPlot, &QCustomPlot::keyRelease, mPlot, [](QKeyEvent*) { gKeyOrder << "release"; });
  const auto previous = setInputEventHandler(recordHook);
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &press);
  QKeyEvent release(QEvent::KeyRelease, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &release);
  QVERIFY(setInputEventHandler(previous) == recordHook);
  QCOMPARE(gKeyOrder, (QStringList{"hook before", "press", "hook after", "hook before", "release", "hook after"}));
}

// A slot that sends a second event, then the first one again, nests two scopes. The inner one for the second event
// puts the first back as the current event when it ends, so the first event's re-entry runs no hook of its own.
void TestQCustomPlot::aNestedInputEventLeavesTheOuterOneCurrent()
{
  layOut(mPlot, QCP::Interactions());
  gKeyOrder.clear();
  QKeyEvent outer(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
  QKeyEvent inner(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
  bool sending = false;
  connect(mPlot, &QCustomPlot::keyPress, mPlot, [&](QKeyEvent*) {
    gKeyOrder << "press";
    if (sending)
      return;
    sending = true;
    QCoreApplication::sendEvent(mPlot, &inner);
    QCoreApplication::sendEvent(mPlot, &outer);
    sending = false;
  });
  const auto previous = setInputEventHandler(recordHook);
  QCoreApplication::sendEvent(mPlot, &outer);
  QVERIFY(setInputEventHandler(previous) == recordHook);
  QCOMPARE(gKeyOrder, (QStringList{"hook before", "press", "hook before", "press", "hook after", "press", "hook after"}));
}

// The hook exists for wrappers a slot may keep. With no slot on any signal that hands out an input event, no wrapper
// can exist, so the hook is not called at all (the binding takes a lock per call). The plot's own connections
// (the selection rect's accepted signal) are no slot of a user. A slot on any such signal turns the hook on.
void TestQCustomPlot::theInputHookWaitsForASlotOnAnInputSignal()
{
  layOut(mPlot, QCP::Interactions());
  mPlot->setSelectionRectMode(QCP::srmZoom);
  gKeyOrder.clear();
  const auto previous = setInputEventHandler(recordHook);
  QKeyEvent first(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &first);
  QVERIFY(gKeyOrder.isEmpty());
  connect(mPlot, &QCustomPlot::plottableClick, mPlot, [](const QCPHandle<QCPPlottable>&, QCPDataPoint, QMouseEvent*) {});
  QKeyEvent second(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &second);
  QVERIFY(setInputEventHandler(previous) == recordHook);
  QCOMPARE(gKeyOrder, (QStringList{"hook before", "hook after"}));
}

void TestQCustomPlot::aSlotOnASignalOfTheSelectionRectOrATextElementTurnsTheInputHookOn()
{
  layOut(mPlot, QCP::Interactions());
  auto* title = new QCPTextElement(mPlot, "Title");
  connect(title, &QCPTextElement::clicked, mPlot, [](QMouseEvent*) {});
  gKeyOrder.clear();
  const auto previous = setInputEventHandler(recordHook);
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &press);
  QCOMPARE(gKeyOrder, (QStringList{"hook before", "hook after"}));

  QCustomPlot other;
  layOut(&other, QCP::Interactions());
  connect(other.selectionRect(), &QCPSelectionRect::started, &other, [](QMouseEvent*) {});
  gKeyOrder.clear();
  QCoreApplication::sendEvent(&other, &press);
  QVERIFY(setInputEventHandler(previous) == recordHook);
  QCOMPARE(gKeyOrder, (QStringList{"hook before", "hook after"}));
}

namespace
{
// The hook entries one key press records on \a plot.
QStringList hookEntriesOfAKeyPress(QCustomPlot* plot)
{
  gKeyOrder.clear();
  const auto previous = setInputEventHandler(recordHook);
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(plot, &press);
  if (setInputEventHandler(previous) != recordHook)
    gKeyOrder << "another hook was installed meanwhile";
  return std::exchange(gKeyOrder, {});
}
}

// An element made without a plot reports its connections when it joins one: its connectNotify had no plot to tell.
void TestQCustomPlot::aTextElementConnectedBeforeItJoinsThePlotTurnsTheInputHookOn()
{
  layOut(mPlot, QCP::Interactions());
  auto title = std::make_unique<QCPTextElement>(nullptr, QStringLiteral("Title"));
  connect(title.get(), &QCPTextElement::clicked, mPlot, [](QMouseEvent*) {});
  mPlot->plotLayout()->insertRow(0);
  QVERIFY(mPlot->plotLayout()->addElement(0, 0, std::move(title)));
  QCOMPARE(hookEntriesOfAKeyPress(mPlot), (QStringList{"hook before", "hook after"}));
}

// The rect's connections are reported to the rect's plot, so the plot only takes a rect made for it.
void TestQCustomPlot::aSelectionRectOfAnotherPlotOrOfNoneIsRefused()
{
  test_misuse::Scoped scoped;
  QCPSelectionRect* const own = mPlot->selectionRect();
  QCustomPlot other;
  mPlot->setSelectionRect(QCPHandle<QCPSelectionRect>(new QCPSelectionRect(&other)));
  auto* const plotless = new QCPSelectionRect(nullptr);
  mPlot->setSelectionRect(QCPHandle<QCPSelectionRect>(plotless));
  if (mPlot->selectionRect() != plotless) // refused: nobody owns it
    delete plotless;
  QCOMPARE(mPlot->selectionRect(), own);
  QCOMPARE(test_misuse::calls.size(), size_t(2));
}

// A slot of the event connects the first slot on an input signal: the signals after it in the same event reach
// that slot. The hook's before-call runs at the connection, so the wrappers made until then (an outer Python
// frame's) stay valid, and its after-call runs when the event ends.
void TestQCustomPlot::aSlotConnectedDuringAnEventGetsTheHookFromThenOn()
{
  layOut(mPlot, QCP::iSelectPlottables);
  flatGraph(mPlot);
  connect(mPlot, &QCustomPlot::selectionChangedByUser, mPlot, [this] {
    gKeyOrder << "connect";
    connect(mPlot, &QCustomPlot::plottableClick, mPlot, [](const QCPHandle<QCPPlottable>&, QCPDataPoint, QMouseEvent*) {});
  }, Qt::SingleShotConnection);
  gKeyOrder.clear();
  const auto previous = setInputEventHandler(recordHook);
  clickAt(mPlot, pixelOf(mPlot, 5, 5));
  QVERIFY(setInputEventHandler(previous) == recordHook);
  QCOMPARE(gKeyOrder, (QStringList{"connect", "hook before", "hook after"}));
}

// No input slot was connected before the plot died, so no wrapper of the event can exist: no hook.
void TestQCustomPlot::anEventWhoseSlotDeletesThePlotRunsNoHook()
{
  layOut(mPlot, QCP::iSelectPlottables);
  flatGraph(mPlot);
  connect(mPlot, &QCustomPlot::selectionChangedByUser, mPlot, [this] {
    delete mPlot;
    mPlot = nullptr;
  }, Qt::SingleShotConnection);
  gKeyOrder.clear();
  const auto previous = setInputEventHandler(recordHook);
  clickAt(mPlot, pixelOf(mPlot, 5, 5));
  QVERIFY(setInputEventHandler(previous) == recordHook);
  QVERIFY(!mPlot);
  QCOMPARE(gKeyOrder, QStringList());
}

// A slot connects the first input slot, then deletes the plot: the event's scope was hooked at the connection, so
// its after-call still runs.
void TestQCustomPlot::anEventWhoseSlotConnectsThenDeletesThePlotGetsBothHooks()
{
  layOut(mPlot, QCP::iSelectPlottables);
  flatGraph(mPlot);
  connect(mPlot, &QCustomPlot::selectionChangedByUser, mPlot, [this] {
    connect(mPlot, &QCustomPlot::mousePress, mPlot, [](QMouseEvent*) {});
    delete mPlot;
    mPlot = nullptr;
  }, Qt::SingleShotConnection);
  gKeyOrder.clear();
  const auto previous = setInputEventHandler(recordHook);
  clickAt(mPlot, pixelOf(mPlot, 5, 5));
  QVERIFY(setInputEventHandler(previous) == recordHook);
  QVERIFY(!mPlot);
  QCOMPARE(gKeyOrder, (QStringList{"hook before", "hook after"}));
}

// A legend group and an intervals plottable connect C++ slots to the plot's input signals. Those slots keep no
// event, so the hook stays off until a slot of a user connects.
void TestQCustomPlot::theLibrarysOwnInputConnectionsLeaveTheInputHookOff()
{
  layOut(mPlot, QCP::Interactions());
  QVERIFY(mPlot->addPlottableGroup(QStringLiteral("g")));
  QVERIFY(mPlot->axisRect()->add<QCPIntervals>());
  QCOMPARE(hookEntriesOfAKeyPress(mPlot), QStringList());
  connect(mPlot, &QCustomPlot::legendDoubleClick, mPlot, [](const QCPHandle<QCPLegend>&, const QCPHandle<QCPLegendItem>&, QMouseEvent*) {});
  QCOMPARE(hookEntriesOfAKeyPress(mPlot), (QStringList{"hook before", "hook after"}));
}

// connectNotify runs on the thread that connects: a slot connected from another thread turns the hook on too.
void TestQCustomPlot::aSlotConnectedFromAnotherThreadTurnsTheInputHookOn()
{
  layOut(mPlot, QCP::Interactions());
  QObject receiver;
  std::thread([this, &receiver] {
    QObject::connect(mPlot, &QCustomPlot::keyPress, &receiver, [](QKeyEvent*) {}, Qt::DirectConnection);
  }).join();
  QCOMPARE(hookEntriesOfAKeyPress(mPlot), (QStringList{"hook before", "hook after"}));
}

// Mouse and wheel events get the same hook, once per event, around every slot of the handler (the click signals
// of a release included).
void TestQCustomPlot::inputEventHookRunsAroundTheMouseAndWheelSignals()
{
  layOut(mPlot, QCP::Interactions());
  gKeyOrder.clear();
  connect(mPlot, &QCustomPlot::mousePress, mPlot, [](QMouseEvent*) { gKeyOrder << "press"; });
  connect(mPlot, &QCustomPlot::mouseRelease, mPlot, [](QMouseEvent*) { gKeyOrder << "release"; });
  connect(mPlot, &QCustomPlot::mouseWheel, mPlot, [](QWheelEvent*) { gKeyOrder << "wheel"; });
  const auto previous = setInputEventHandler(recordHook);
  const QPointF at(20, 20);
  QMouseEvent press(QEvent::MouseButtonPress, at, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &press);
  QMouseEvent release(QEvent::MouseButtonRelease, at, at, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &release);
  QWheelEvent wheel(at, at, QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
  QCoreApplication::sendEvent(mPlot, &wheel);
  QVERIFY(setInputEventHandler(previous) == recordHook);
  QCOMPARE(gKeyOrder, (QStringList{"hook before", "press", "hook after", "hook before", "release", "hook after",
                                   "hook before", "wheel", "hook after"}));
}

// A plot takes the keyboard without a click first, so its keys reach it in a window.
void TestQCustomPlot::theFocusPolicyIsStrong()
{
  QCOMPARE(mPlot->focusPolicy(), Qt::StrongFocus);
}

// A slot that accepts the key consumes it: no delete is requested on the selected items, and the
// event goes no further. The same key without the slot is the plot's own delete.
void TestQCustomPlot::anAcceptedKeyStopsTheDeleteRequest()
{
  layOut(mPlot, QCP::iSelectItems);
  auto line = mPlot->add<QCPItemLine>();
  line->setSelected(true);
  QSignalSpy spy(line.get(), &QCPItem::deleteRequested);
  bool consuming = true;
  connect(mPlot, &QCustomPlot::keyPress, mPlot, [&consuming](QKeyEvent* event)
          {
            if (consuming)
              event->accept();
          });
  QKeyEvent del(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &del);
  QCOMPARE(spy.count(), 0);
  QVERIFY(del.isAccepted());

  consuming = false;
  QKeyEvent again(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &again);
  QCOMPARE(spy.count(), 1);
  QVERIFY(!again.isAccepted()); // ignored: the plot leaves the keys to its parent
}

namespace {
class KeyCountingWidget : public QWidget
{
public:
  int presses = 0;

protected:
  void keyPressEvent(QKeyEvent* event) override
  {
    ++presses;
    QWidget::keyPressEvent(event);
  }
};
} // namespace

// The docs promise the plot leaves a key it does not take to its parent widget.
void TestQCustomPlot::anIgnoredKeyReachesTheParentWidget()
{
  KeyCountingWidget parent;
  auto* plot = new QCustomPlot(&parent);
  layOut(plot, QCP::Interactions());
  bool consuming = true;
  connect(plot, &QCustomPlot::keyPress, plot, [&consuming](QKeyEvent* event)
          {
            if (consuming)
              event->accept();
          });

  QKeyEvent taken(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier);
  QCoreApplication::sendEvent(plot, &taken);
  QCOMPARE(parent.presses, 0);

  consuming = false;
  QKeyEvent left(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier);
  QCoreApplication::sendEvent(plot, &left);
  QCOMPARE(parent.presses, 1);
  QVERIFY(!left.isAccepted());
}

namespace {
void startRubberBand(QCustomPlot* plot)
{
  layOut(plot, QCP::Interactions());
  plot->setSelectionRectMode(QCP::srmZoom);
  sendMouse(plot, QEvent::MouseButtonPress, pixelOf(plot, 2, 2), Qt::LeftButton);
}

void pressEscape(QCustomPlot* plot)
{
  QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
  QCoreApplication::sendEvent(plot, &escape);
}

template <typename Signal>
void replaceRectOn(QCustomPlot* plot, Signal signal)
{
  QObject::connect(plot->selectionRect(), signal, plot,
                   [plot] { plot->setSelectionRect(QCPHandle<QCPSelectionRect>(new QCPSelectionRect(plot))); },
                   Qt::SingleShotConnection);
}

template <typename Signal>
void deleteRectOn(QCustomPlot* plot, Signal signal)
{
  QObject::connect(plot->selectionRect(), signal, plot, [plot] { delete plot->selectionRect(); },
                   Qt::SingleShotConnection);
}
} // namespace

// QCustomPlot::setSelectionRect deletes the rect a slot replaces: the rect must not repaint
// through itself after its own signal.
void TestQCustomPlot::moveSlotReplacingTheSelectionRectIsSafe()
{
  startRubberBand(mPlot);
  QCPSelectionRect* old = mPlot->selectionRect();
  replaceRectOn(mPlot, &QCPSelectionRect::changed);
  sendMouse(mPlot, QEvent::MouseMove, pixelOf(mPlot, 8, 8), Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseMove, pixelOf(mPlot, 9, 9), Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseButtonRelease, pixelOf(mPlot, 9, 9), Qt::NoButton);
  QVERIFY(mPlot->selectionRect() != old);
  QVERIFY(!mPlot->selectionRect()->isActive());
}

// A click (no drag) cancels the band on release.
void TestQCustomPlot::cancelSlotReplacingTheSelectionRectIsSafe()
{
  startRubberBand(mPlot);
  QCPSelectionRect* old = mPlot->selectionRect();
  replaceRectOn(mPlot, &QCPSelectionRect::canceled);
  sendMouse(mPlot, QEvent::MouseButtonRelease, pixelOf(mPlot, 2, 2), Qt::NoButton);
  QVERIFY(mPlot->selectionRect() != old);
  QVERIFY(!mPlot->selectionRect()->isActive());
}

void TestQCustomPlot::escapeSlotReplacingTheSelectionRectIsSafe()
{
  startRubberBand(mPlot);
  QCPSelectionRect* old = mPlot->selectionRect();
  replaceRectOn(mPlot, &QCPSelectionRect::canceled);
  pressEscape(mPlot);
  QVERIFY(mPlot->selectionRect() != old);
  QVERIFY(!mPlot->selectionRect()->isActive());
}

// Deleting the rect outright leaves the plot without one, not with a dangling pointer.
void TestQCustomPlot::moveSlotDeletingTheSelectionRectIsSafe()
{
  startRubberBand(mPlot);
  deleteRectOn(mPlot, &QCPSelectionRect::changed);
  sendMouse(mPlot, QEvent::MouseMove, pixelOf(mPlot, 8, 8), Qt::LeftButton);
  QCOMPARE(mPlot->selectionRect(), nullptr);
  sendMouse(mPlot, QEvent::MouseMove, pixelOf(mPlot, 9, 9), Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseButtonRelease, pixelOf(mPlot, 9, 9), Qt::NoButton);
  pressEscape(mPlot);
}

void TestQCustomPlot::escapeSlotDeletingTheSelectionRectIsSafe()
{
  startRubberBand(mPlot);
  deleteRectOn(mPlot, &QCPSelectionRect::canceled);
  pressEscape(mPlot);
  QCOMPARE(mPlot->selectionRect(), nullptr);
}

// Replacing a rect mid-drag cancels it from its destructor; a canceled slot replacing it again
// must not delete it a second time.
void TestQCustomPlot::replacingADraggedSelectionRectFromItsCancelSlotIsSafe()
{
  startRubberBand(mPlot);
  auto* last = new QCPSelectionRect(mPlot);
  connect(mPlot->selectionRect(), &QCPSelectionRect::canceled, mPlot,
          [this, last] { mPlot->setSelectionRect(QCPHandle<QCPSelectionRect>(last)); }, Qt::SingleShotConnection);
  mPlot->setSelectionRect(QCPHandle<QCPSelectionRect>(new QCPSelectionRect(mPlot)));
  QCOMPARE(mPlot->selectionRect(), last);
}

// A rect being destroyed must not signal: a canceled slot would see it as the plot's current rect.
void TestQCustomPlot::deletingADraggedSelectionRectDoesNotSignal()
{
  startRubberBand(mPlot);
  int canceled = 0;
  connect(mPlot->selectionRect(), &QCPSelectionRect::canceled, mPlot, [&canceled] { ++canceled; });
  deleteRectOn(mPlot, &QCPSelectionRect::changed);
  sendMouse(mPlot, QEvent::MouseMove, pixelOf(mPlot, 8, 8), Qt::LeftButton);
  QCOMPARE(canceled, 0);
  QCOMPARE(mPlot->selectionRect(), nullptr);
  sendMouse(mPlot, QEvent::MouseButtonRelease, pixelOf(mPlot, 8, 8), Qt::NoButton);
}

// Before: the destructor's canceled slot installed a rect, which deleted the dying one again.
void TestQCustomPlot::cancelSlotInstallingARectWhileTheDraggedOneIsDeletedIsSafe()
{
  startRubberBand(mPlot);
  replaceRectOn(mPlot, &QCPSelectionRect::canceled);
  deleteRectOn(mPlot, &QCPSelectionRect::changed);
  sendMouse(mPlot, QEvent::MouseMove, pixelOf(mPlot, 8, 8), Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseButtonRelease, pixelOf(mPlot, 8, 8), Qt::NoButton);
  QCOMPARE(mPlot->selectionRect(), nullptr);
}

// Once: the rect was deleted (no zoom), or its accepted signal connected twice (two zooms).
void TestQCustomPlot::settingTheCurrentSelectionRectKeepsIt()
{
  layOut(mPlot, QCP::Interactions());
  mPlot->setSelectionRectMode(QCP::srmZoom);
  QCPSelectionRect* rect = mPlot->selectionRect();
  mPlot->setSelectionRect(QCPHandle<QCPSelectionRect>(rect));
  QCOMPARE(mPlot->selectionRect(), rect);
  QSignalSpy zooms(mPlot->xAxis, &QCPAxis::rangeChanged);
  dragFromTo(mPlot, pixelOf(mPlot, 2, 2), pixelOf(mPlot, 6, 6));
  QCOMPARE(zooms.count(), 1);
}

// Before: the nested setSelectionRect connected the reinstalled rect's accepted signal again.
void TestQCustomPlot::cancelSlotReinstallingThePreviousRectZoomsOnce()
{
  startRubberBand(mPlot);
  QCPSelectionRect* original = mPlot->selectionRect();
  connect(original, &QCPSelectionRect::canceled, mPlot,
          [this, original] { mPlot->setSelectionRect(QCPHandle<QCPSelectionRect>(original)); }, Qt::SingleShotConnection);
  mPlot->setSelectionRect(QCPHandle<QCPSelectionRect>(new QCPSelectionRect(mPlot)));
  QCOMPARE(mPlot->selectionRect(), original);
  sendMouse(mPlot, QEvent::MouseButtonRelease, pixelOf(mPlot, 2, 2), Qt::NoButton);
  QSignalSpy zooms(mPlot->xAxis, &QCPAxis::rangeChanged);
  dragFromTo(mPlot, pixelOf(mPlot, 2, 2), pixelOf(mPlot, 6, 6));
  QCOMPARE(zooms.count(), 1);
}

void TestQCustomPlot::cancelSlotDeletingThePlotWhileSettingARectIsSafe()
{
  startRubberBand(mPlot);
  connect(mPlot->selectionRect(), &QCPSelectionRect::canceled, this, [this] {
    delete mPlot;
    mPlot = nullptr;
  }, Qt::SingleShotConnection);
  mPlot->setSelectionRect(QCPHandle<QCPSelectionRect>(new QCPSelectionRect(mPlot)));
  QCOMPARE(mPlot, nullptr);
}

void TestQCustomPlot::cancelSlotDeletingThePlotWhileClearingTheRectModeIsSafe()
{
  startRubberBand(mPlot);
  connect(mPlot->selectionRect(), &QCPSelectionRect::canceled, this, [this] {
    delete mPlot;
    mPlot = nullptr;
  }, Qt::SingleShotConnection);
  mPlot->setSelectionRectMode(QCP::srmNone);
  QCOMPARE(mPlot, nullptr);
}

namespace {
// Closing a panel from a plot signal deletes the plot while its event handler is on the stack.
template <typename Sender, typename Signal>
void deletePlotOn(QCustomPlot*& plot, Sender* sender, Signal signal, bool* ran)
{
  QObject::connect(sender, signal, sender, [&plot, ran] {
    *ran = true;
    delete plot;
    plot = nullptr;
  }, Qt::SingleShotConnection);
}
} // namespace

void TestQCustomPlot::clickSelectionSlotDeletingThePlotIsSafe()
{
  layOut(mPlot, QCP::iSelectPlottables);
  flatGraph(mPlot);
  bool ran = false;
  deletePlotOn(mPlot, mPlot, &QCustomPlot::selectionChangedByUser, &ran);
  clickAt(mPlot, pixelOf(mPlot, 5, 5));
  QVERIFY(ran);
}

void TestQCustomPlot::rectSelectionSlotDeletingThePlotIsSafe()
{
  layOut(mPlot, QCP::iSelectPlottables);
  mPlot->setSelectionRectMode(QCP::srmSelect);
  flatGraph(mPlot);
  bool ran = false;
  deletePlotOn(mPlot, mPlot, &QCustomPlot::selectionChangedByUser, &ran);
  dragFromTo(mPlot, pixelOf(mPlot, 1, 9), pixelOf(mPlot, 9, 1));
  QVERIFY(ran);
}

void TestQCustomPlot::rectSelectionKeepsThePlotOrder()
{
  // 2.x collected the candidates in the plot's own order. Collecting them system by system would
  // hand the same plottables over grouped by system, i.e. the third one before the second.
  layOut(mPlot, QCP::iSelectPlottables | QCP::iMultiSelect);
  mPlot->setSelectionRectMode(QCP::srmSelect);
  QCPAxisRect* rect = mPlot->axisRect();
  QCPAxis* top = rect->addAxis(QCPAxis::atTop);
  QCPAxis* right = rect->addAxis(QCPAxis::atRight);
  top->setRange(0, 10);
  right->setRange(0, 10);

  const auto add = [this](QCPAxis* key, QCPAxis* value, double keyAt) {
    QCPGraph* graph = mPlot->addGraph(QCPHandle<QCPAxis>(key), QCPHandle<QCPAxis>(value));
    graph->setData(QVector<double>{ keyAt - 1, keyAt, keyAt + 1 }, QVector<double>{ 5, 5, 5 });
    graph->setSelectable(QCP::stWhole);
    return graph;
  };
  QCPGraph* first = add(mPlot->xAxis, mPlot->yAxis, 2);
  QCPGraph* second = add(top, right, 5); // another system, made between the other two
  QCPGraph* third = add(mPlot->xAxis, mPlot->yAxis, 8);
  QCOMPARE(rect->systems().size(), 2);
  mPlot->replot();

  QList<QCPPlottable*> selected;
  for (QCPGraph* graph : { first, second, third })
    connect(graph, &QCPPlottable::selectionChanged, this,
            [&selected, graph] { selected << graph; });

  // Half a unit past the outer points: a point on the rect's edge falls in or out with the pixel
  // rounding, which moves with the tick label font.
  dragFromTo(mPlot, pixelOf(mPlot, 0.5, 9), pixelOf(mPlot, 9.5, 1));

  QCOMPARE(selected, (QList<QCPPlottable*>{ first, second, third }));
}

void TestQCustomPlot::rectZoomSlotDeletingThePlotIsSafe()
{
  layOut(mPlot, QCP::Interactions());
  mPlot->setSelectionRectMode(QCP::srmZoom);
  bool ran = false;
  deletePlotOn(mPlot, mPlot->xAxis.get(), &QCPAxis::rangeChanged, &ran);
  dragFromTo(mPlot, pixelOf(mPlot, 2, 2), pixelOf(mPlot, 6, 6));
  QVERIFY(ran);
}

void TestQCustomPlot::releaseSlotDeletingThePlotIsSafe()
{
  layOut(mPlot, QCP::iSelectPlottables);
  bool ran = false;
  deletePlotOn(mPlot, mPlot, &QCustomPlot::mouseRelease, &ran);
  clickAt(mPlot, pixelOf(mPlot, 5, 5));
  QVERIFY(ran);
}

void TestQCustomPlot::wheelSlotDeletingThePlotIsSafe()
{
  layOut(mPlot, QCP::iRangeZoom);
  bool ran = false;
  deletePlotOn(mPlot, mPlot, &QCustomPlot::mouseWheel, &ran);
  const QPointF pos = pixelOf(mPlot, 5, 5);
  QWheelEvent event(pos, mPlot->mapToGlobal(pos), QPoint(), QPoint(0, 120), Qt::NoButton,
                    Qt::NoModifier, Qt::NoScrollPhase, false);
  // Spontaneous, like a real wheel: sendEvent() would take QApplication's non-propagating path.
  QSpontaneKeyEvent::setSpontaneous(&event);
  QCoreApplication::instance()->notify(mPlot, &event);
  QVERIFY(ran);
}

// Review focus 1: the slot of a key signal may delete the plot, from a press and from a release.
void TestQCustomPlot::aSlotDeletingThePlotOnKeyPress()
{
  layOut(mPlot, QCP::Interactions());
  bool ran = false;
  deletePlotOn(mPlot, mPlot, &QCustomPlot::keyPress, &ran);
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(mPlot, &press);
  QVERIFY(ran);
  QVERIFY(press.isAccepted()); // taken: Qt passes it to no widget that is gone

  QCustomPlot* plot = new QCustomPlot(nullptr);
  plot->show();
  bool released = false;
  deletePlotOn(plot, plot, &QCustomPlot::keyRelease, &released);
  QKeyEvent release(QEvent::KeyRelease, Qt::Key_Left, Qt::NoModifier);
  QCoreApplication::sendEvent(plot, &release);
  QVERIFY(released);
  QVERIFY(release.isAccepted());
}

// Through the window, as a real click: QWidgetWindow dispatches it and forwards the right button
// as a context-menu event.
void TestQCustomPlot::rightPressSlotDeletingThePlotIsSafe()
{
  QWidget panel;
  panel.resize(400, 300);
  mPlot->setParent(&panel);
  mPlot->setGeometry(0, 0, 400, 300);
  panel.show();
  QVERIFY(QTest::qWaitForWindowExposed(&panel));
  bool ran = false;
  deletePlotOn(mPlot, mPlot, &QCustomPlot::mousePress, &ran);
  QTest::mouseClick(panel.windowHandle(), Qt::RightButton, Qt::NoModifier, QPoint(200, 150));
  if (mPlot)
    mPlot->setParent(nullptr); // cleanup() deletes it, not the panel
  QVERIFY(ran);
}

void TestQCustomPlot::rightPressSlotDeletingATopLevelPlotIsSafe()
{
  QVERIFY(QTest::qWaitForWindowExposed(mPlot));
  bool ran = false;
  deletePlotOn(mPlot, mPlot, &QCustomPlot::mousePress, &ran);
  QTest::mouseClick(mPlot->windowHandle(), Qt::RightButton, Qt::NoModifier, QPoint(20, 20));
  QVERIFY(ran);
}

namespace {
// A slot of rangeChanged deletes the owner of the axis: nothing of that chain may reach it.
template <typename Axis>
void deleteOwnerOnRangeChange(Axis* axis, QObject* owner)
{
  QObject::connect(axis, &Axis::rangeChanged, owner, [owner] { delete owner; });
}

//! A polar area filling the widget, with radial axes spanning [0, 10], [0, 100] and [0, 1000].
QCPPolarArea* polarPlot(QCustomPlot* plot, QList<QCPPolarAxisRadial*>& radials)
{
  plot->plotLayout()->clear();
  auto* area = new QCPPolarArea(plot);
  QCP_CHECK(plot->plotLayout()->addElement(0, 0, std::unique_ptr<QCPLayoutElement>(area)),
            "the polar area cannot join the layout");
  radials = { area->radialAxis(), area->addRadialAxis(), area->addRadialAxis() };
  for (int i = 0; i < radials.size(); ++i)
    radials[i]->setRange(0, std::pow(10.0, i + 1));
  plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
  plot->resize(400, 400);
  plot->replot();
  return area;
}

//! A point straight above the centre, at the fraction of the radius, away from the radial axes.
QPoint polarPoint(QCPPolarArea* area, double fraction)
{
  return (area->center() - QPointF(0, fraction * area->radius())).toPoint();
}

void dragRadially(QCustomPlot* plot, QCPPolarArea* area)
{
  const QPoint from = polarPoint(area, 0.6), to = polarPoint(area, 0.3);
  sendMouse(plot, QEvent::MouseButtonPress, from, Qt::LeftButton);
  sendMouse(plot, QEvent::MouseMove, to, Qt::LeftButton);
  sendMouse(plot, QEvent::MouseButtonRelease, to, Qt::NoButton);
}

void wheelOnPolar(QCustomPlot* plot, QCPPolarArea* area)
{
  const QPointF pos = polarPoint(area, 0.5);
  QWheelEvent event(pos, plot->mapToGlobal(pos), QPoint(), QPoint(0, 120), Qt::NoButton,
                    Qt::NoModifier, Qt::NoScrollPhase, false);
  QCoreApplication::sendEvent(plot, &event);
}

template <typename Slot>
void onFirstRangeChange(QCPPolarAxisRadial* axis, QObject* context, Slot slot)
{
  QObject::connect(axis, &QCPPolarAxisRadial::rangeChanged, context,
                   slot, Qt::SingleShotConnection);
}
} // namespace

void TestQCustomPlot::angularRangeSlotDeletingTheAreaIsSafe()
{
  QList<QCPPolarAxisRadial*> radials;
  auto* area = polarPlot(mPlot, radials);
  const QPointer<QCPPolarArea> alive(area);
  QCPPolarAxisAngular* angular = area->angularAxis();
  deleteOwnerOnRangeChange(angular, area);
  angular->setRange(0, 180);
  QVERIFY(!alive);
}

void TestQCustomPlot::radialRangeSlotDeletingTheAreaIsSafe()
{
  for (bool viaScaleType : { false, true })
  {
    QList<QCPPolarAxisRadial*> radials;
    auto* area = polarPlot(mPlot, radials);
    QCPPolarAxisRadial* radial = area->radialAxis();
    radial->setRange(-1, 10);
    const QPointer<QCPPolarArea> alive(area);
    int scaleTypes = 0;
    connect(radial, &QCPPolarAxisRadial::scaleChanged, area, [&scaleTypes] { ++scaleTypes; });
    deleteOwnerOnRangeChange(radial, area);
    if (viaScaleType)
      radial->setScale(QCPScale::log()); // sanitises the range first
    else
      radial->setRange(2, 3);
    QVERIFY(!alive);
    QCOMPARE(scaleTypes, 0);
  }
}

// Before: the press-time baselines were index-parallel to the shrunken axis list.
void TestQCustomPlot::radialDragSlotRemovingARadialAxisKeepsTheOthersBaselines()
{
  QList<QCPPolarAxisRadial*> radials;
  auto* area = polarPlot(mPlot, radials);
  onFirstRangeChange(radials[0], area, [area, first = radials[0]] {
    area->removeRadialAxis(QCPHandle<QCPPolarAxisRadial>(first));
  });
  dragRadially(mPlot, area);
  QCOMPARE(area->radialAxisCount(), 2);
  QCOMPARE(radials[1]->range().size(), 100.0);
  QCOMPARE(radials[2]->range().size(), 1000.0);
  QVERIFY(radials[1]->range().lower != 0);
}

void TestQCustomPlot::radialDragSlotDeletingTheAreaIsSafe()
{
  QList<QCPPolarAxisRadial*> radials;
  QPointer<QCPPolarArea> area = polarPlot(mPlot, radials);
  onFirstRangeChange(radials[0], mPlot, [this, area] {
    mPlot->plotLayout()->remove(QCPHandle<QCPLayoutElement>(area.data()));
    QVERIFY(!area->layout());
  });
  dragRadially(mPlot, area);
  // The removal takes the area out of the layout at once; its free comes with the event loop.
  runDeferredDeletes();
  QVERIFY(!area);
}

// A polar area freed with deleteLater() inside its drag gives the plot its antialiasing back: it
// left no plot behind it to do that.
void TestQCustomPlot::aPolarAreaDeletedLaterMidDragRestoresAntialiasing()
{
  QList<QCPPolarAxisRadial*> radials;
  auto* area = polarPlot(mPlot, radials);
  mPlot->setAntialiasedElements(QCP::aePlottables);
  const auto on = mPlot->antialiasedElements(), off = mPlot->notAntialiasedElements();
  QPointer<QCPPolarArea> alive(area);
  onFirstRangeChange(radials[0], area, [raw = area] {
    raw->deleteLater();
    runDeferredDeletes(); // the free lands inside the drag
  });
  dragRadially(mPlot, area);
  QVERIFY(!alive);
  QCOMPARE(mPlot->antialiasedElements().toInt(), on.toInt());
  QCOMPARE(mPlot->notAntialiasedElements().toInt(), off.toInt());
}

// Before: removing an axis shifted the list under the loop, so the next axis was skipped.
void TestQCustomPlot::radialWheelSlotRemovingARadialAxisZoomsTheOthers()
{
  QList<QCPPolarAxisRadial*> radials;
  auto* area = polarPlot(mPlot, radials);
  onFirstRangeChange(radials[0], area, [area, first = radials[0]] {
    area->removeRadialAxis(QCPHandle<QCPPolarAxisRadial>(first));
  });
  wheelOnPolar(mPlot, area);
  QCOMPARE(area->radialAxisCount(), 2);
  QVERIFY(radials[1]->range().size() != 100.0);
  QVERIFY(radials[2]->range().size() != 1000.0);
}

void TestQCustomPlot::radialWheelSlotDeletingTheAreaIsSafe()
{
  QList<QCPPolarAxisRadial*> radials;
  QPointer<QCPPolarArea> area = polarPlot(mPlot, radials);
  onFirstRangeChange(radials[0], mPlot, [this, area] {
    mPlot->plotLayout()->remove(QCPHandle<QCPLayoutElement>(area.data()));
    QVERIFY(!area->layout());
  });
  wheelOnPolar(mPlot, area);
  // The removal takes the area out of the layout at once; its free comes with the event loop.
  runDeferredDeletes();
  QVERIFY(!area);
}

// Before: the radial loop copied the deleted angular axis's lists after its own range change.
void TestQCustomPlot::angularDragSlotDeletingTheAreaIsSafe()
{
  QList<QCPPolarAxisRadial*> radials;
  QPointer<QCPPolarArea> area = polarPlot(mPlot, radials);
  QCPPolarAxisAngular* angular = area->angularAxis();
  angular->setRangeDraggable(true);
  connect(angular, &QCPPolarAxisAngular::rangeChanged, mPlot,
          [this, area] {
              mPlot->plotLayout()->remove(QCPHandle<QCPLayoutElement>(area.data()));
              QVERIFY(!area->layout());
          },
          Qt::SingleShotConnection);
  const QPoint from = polarPoint(area, 0.6);
  const QPoint to = (area->center() + QPointF(0.6 * area->radius(), 0)).toPoint();
  sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseMove, to, Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseButtonRelease, to, Qt::NoButton);
  // The removal takes the area out of the layout at once; its free comes with the event loop.
  runDeferredDeletes();
  QVERIFY(!area);
}

void TestQCustomPlot::angularWheelSlotDeletingTheAreaIsSafe()
{
  QList<QCPPolarAxisRadial*> radials;
  QPointer<QCPPolarArea> area = polarPlot(mPlot, radials);
  QCPPolarAxisAngular* angular = area->angularAxis();
  angular->setRangeZoomable(true);
  connect(angular, &QCPPolarAxisAngular::rangeChanged, mPlot,
          [this, area] {
              mPlot->plotLayout()->remove(QCPHandle<QCPLayoutElement>(area.data()));
              QVERIFY(!area->layout());
          },
          Qt::SingleShotConnection);
  wheelOnPolar(mPlot, area);
  // The removal takes the area out of the layout at once; its free comes with the event loop.
  runDeferredDeletes();
  QVERIFY(!area);
}

// Before: only the axis's release handler restored it, so the plot stayed non-antialiased.
void TestQCustomPlot::radialDragSlotDeletingTheAreaRestoresAntialiasing()
{
  QList<QCPPolarAxisRadial*> radials;
  QPointer<QCPPolarArea> area = polarPlot(mPlot, radials);
  mPlot->setAntialiasedElements(QCP::aePlottables);
  const auto on = mPlot->antialiasedElements(), off = mPlot->notAntialiasedElements();
  int changes = 0; // the first move turns antialiasing off, the second deletes the area
  connect(radials[0], &QCPPolarAxisRadial::rangeChanged, mPlot,
          [this, area, &changes] {
            if (++changes == 2)
            {
              mPlot->plotLayout()->remove(QCPHandle<QCPLayoutElement>(area.data()));
              QVERIFY(!area->layout());
            }
          });
  const QPoint from = polarPoint(area, 0.6);
  sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseMove, polarPoint(area, 0.4), Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseMove, polarPoint(area, 0.3), Qt::LeftButton);
  sendMouse(mPlot, QEvent::MouseButtonRelease, from, Qt::NoButton);
  // The removal takes the area out of the layout at once; its free comes with the event loop.
  runDeferredDeletes();
  QVERIFY(!area);
  QCOMPARE(mPlot->antialiasedElements().toInt(), on.toInt());
  QCOMPARE(mPlot->notAntialiasedElements().toInt(), off.toInt());
}

// 3.0: a new plot pans on a drag and zooms on the wheel without a setInteractions() call.
void TestQCustomPlot::panAndZoomAreOnByDefault()
{
  QCOMPARE(mPlot->interactions(), QCP::Interactions(QCP::iRangeDrag | QCP::iRangeZoom));
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 10);
  mPlot->replot();

  const QPointF centre = QRectF(mPlot->axisRect()->rect()).center();
  auto wheelAt = [this](QPointF pos) {
    QWheelEvent wheel(pos, mPlot->mapToGlobal(pos), QPoint(), QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(mPlot, &wheel);
  };
  wheelAt(centre);
  QVERIFY2(mPlot->xAxis->range().size() < 10.0, "the wheel zooms");

  const QCPRange beforeDrag = mPlot->xAxis->range();
  dragFromTo(mPlot, centre.toPoint(), centre.toPoint() + QPoint(40, 0));
  QVERIFY2(mPlot->xAxis->range() != beforeDrag, "the drag pans");

  mPlot->setInteractions(QCP::iNone);
  const QCPRange still = mPlot->xAxis->range();
  wheelAt(centre);
  dragFromTo(mPlot, centre.toPoint(), centre.toPoint() + QPoint(40, 0));
  QCOMPARE(mPlot->xAxis->range(), still);
}

void TestQCustomPlot::polarAreaTakesTheUnusedRectsPlace()
{
  const test_misuse::Scoped misuse;
  QCustomPlot plot;
  const auto area = plot.polarArea();
  QVERIFY(area);
  QCOMPARE(plot.axisRectCount(), 0);
  QVERIFY(plot.polarArea() == area);
  const auto second = plot.polarArea(1, 0);
  QVERIFY(second && second != area);
  QCOMPARE(plot.areas().size(), 2);

  QCustomPlot used;
  used.axisRect()->line(std::vector<double> { 1, 2 }, std::vector<double> { 1, 2 });
  QVERIFY(test_misuse::calls.empty());
  QVERIFY(!used.polarArea());
  QCOMPARE(test_misuse::calls.size(), std::size_t(1));
  QCOMPARE(used.plottableCount(), 1);

  QCustomPlot nested;
  const auto inset = nested.axisRect()->addInset({ 0.2, 0.2 }, { 0.8, 0.8 });
  inset->line(std::vector<double> { 1, 2 }, std::vector<double> { 1, 2 });
  QVERIFY(!nested.polarArea());
  QCOMPARE(test_misuse::calls.size(), std::size_t(2));
  QCOMPARE(nested.plottableCount(), 1);
}
