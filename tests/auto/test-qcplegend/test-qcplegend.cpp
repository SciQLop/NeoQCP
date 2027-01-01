#include "test-qcplegend.h"

#include "../retire-helper.h"

namespace {
using namespace QCP::Literals;

//! An icon that names positions in the icon rect only: no data position, so nothing to fit.
class RatioIconPlottable : public QCPPlottable
{
public:
    using QCPPlottable::drawLegendIcon;
    void draw(QCPDrawContext&) const override { }
    void drawLegendIcon(QCPDrawContext& icon) const override
    {
        icon.line(QCP::AxisRatio { 0.5, 1.0 }, QCP::AxisRatio { 0.5, 0.0 }, pen());
    }
};

//! An icon whose only position is a pixel radius around a ratio centre.
class PixelIconPlottable : public QCPPlottable
{
public:
    using QCPPlottable::drawLegendIcon;
    void draw(QCPDrawContext&) const override { }
    void drawLegendIcon(QCPDrawContext& icon) const override
    {
        icon.circle(QCP::AxisRatio { 0.5, 0.5 }, 3_px, pen(), brush());
    }
};

bool isRed(const QColor& colour) { return colour.red() > 150 && colour.green() < 100 && colour.blue() < 100; }

//! The icon rect of the legend's only row, in the plot's pixels.
QRect iconRectOf(QCustomPlot& plot)
{
    auto* item = qobject_cast<QCPPlottableLegendItem*>(plot.legend->item(0));
    return item ? QRect(item->rect().topLeft(), plot.legend->iconSize()) : QRect();
}

int redInColumn(const QImage& frame, const QRect& rect, int x)
{
    int count = 0;
    for (int y = rect.top(); y <= rect.bottom(); ++y)
        if (rect.contains(x, y) && isRed(frame.pixelColor(x, y)))
            ++count;
    return count;
}
} // namespace

void TestQCPLegend::init()
{
  mPlot = new QCustomPlot(0);
  mPlot->legend->setVisible(true);
  mPlot->show();
  //QTest::qWait(150);
}


void TestQCPLegend::cleanup()
{
  delete mPlot;
}

void TestQCPLegend::autoAddPlottables()
{
  // legend items shouldn't be added if auto-add is off:
  QCOMPARE(mPlot->legend->itemCount(), 0);
  mPlot->setAutoAddPlottableToLegend(false);
  QVERIFY(mPlot->addGraph());
  QCOMPARE(mPlot->legend->itemCount(), 0);
  QVERIFY(mPlot->add<QCPBars>().get());
  QCOMPARE(mPlot->legend->itemCount(), 0);
  
  // legend items should be added if auto-add is on:
  mPlot->setAutoAddPlottableToLegend(true);
  QVERIFY(mPlot->addGraph());
  QCOMPARE(mPlot->legend->itemCount(), 1);
  QVERIFY(mPlot->addGraph());
  QCOMPARE(mPlot->legend->itemCount(), 2);
  QVERIFY(mPlot->add<QCPBars>().get());
  QCOMPARE(mPlot->legend->itemCount(), 3);
}

void TestQCPLegend::addAndRemove()
{
  mPlot->setAutoAddPlottableToLegend(false);
  
  QCPGraph *g1 = mPlot->add<QCPGraph>().get();
  QCPGraph *g2 = mPlot->add<QCPGraph>().get();
  QCPBars *b1 = mPlot->add<QCPBars>().get();
  QCOMPARE(mPlot->legend->itemCount(), 0);
  
  g1->addToLegend();
  QCOMPARE(mPlot->legend->itemCount(), 1);
  QVERIFY(mPlot->legend->addItem(std::make_unique<QCPPlottableLegendItem>(mPlot->legend, g2))); // explicit way of adding to legend
  QCOMPARE(mPlot->legend->itemCount(), 2);
  b1->addToLegend();
  QCOMPARE(mPlot->legend->itemCount(), 3);
  
  g1->removeFromLegend();
  QCOMPARE(mPlot->legend->itemCount(), 2);
  
  mPlot->legend->clearItems();
  QCOMPARE(mPlot->legend->itemCount(), 0);
}





void TestQCPLegend::itemTextColorRepaintsTheLegend()
{
  // Dimming an entry (a hidden graph) only changes its text colour. The legend lives on a
  // layer of its own, so the setter must dirty it or the entry keeps its old colour until
  // something else repaints the legend.
  auto *graph = mPlot->add<QCPGraph>().get();
  graph->setName("dimmed");
  graph->addToLegend();
  QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph)));
  mPlot->replot();

  const auto buffer = mPlot->layer("legend")->mPaintBuffer.toStrongRef();
  QVERIFY(buffer);
  QVERIFY(!buffer->contentDirty());

  QCPLegendItem *item = mPlot->legend->item(0);
  QVERIFY(item);
  item->setTextColor(Qt::red);
  QVERIFY2(buffer->contentDirty(), "a new text colour must repaint the legend");

  mPlot->replot();
  QVERIFY(!buffer->contentDirty());
  item->setTextColor(Qt::red);
  QVERIFY2(!buffer->contentDirty(), "an unchanged colour must not repaint it");
}

void TestQCPLegend::groupRowFollowsComponentVisibility()
{
  auto *mg = mPlot->add<QCPGraph>().get();
  mg->setData(std::vector<double>{1.0, 2.0, 3.0},
              std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});
  mg->addToLegend();
  QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
  mPlot->replot();

  const auto buffer = mPlot->layer("legend")->mPaintBuffer.toStrongRef();
  QVERIFY(buffer);
  QVERIFY(!buffer->contentDirty());

  mg->setComponentVisible(0, false);
  QVERIFY2(buffer->contentDirty(), "the group row draws one segment per visible component");
}

namespace {
void addSelectedItems(QCustomPlot* plot, int count)
{
  for (int i = 0; i < count; ++i)
    QVERIFY(plot->addGraph());
  for (int i = 0; i < count; ++i)
    plot->legend->item(i)->setSelected(true);
}
} // namespace

// setSelectedParts deselects the items one by one: a slot removing the item it was told about
// must not make the loop skip the next one.
void TestQCPLegend::deselectSlotRemovingAnItemStillDeselectsTheOthers()
{
  addSelectedItems(mPlot, 3);
  QCPLegendItem* first = mPlot->legend->item(0);
  connect(first, &QCPLegendItem::selectionChanged, mPlot,
          [this, first] { mPlot->legend->removeItem(QCPHandle<QCPLegendItem>(first));; },
          Qt::SingleShotConnection);
  mPlot->legend->setSelectedParts(QCPLegend::spNone);
  QCOMPARE(mPlot->legend->itemCount(), 2);
  QVERIFY(!mPlot->legend->item(0)->selected());
  QVERIFY(!mPlot->legend->item(1)->selected());
  QCOMPARE(mPlot->legend->selectedParts(), QCPLegend::SelectableParts(QCPLegend::spNone));
}

void TestQCPLegend::theDefaultLegendClearsBeforeItDies()
{
  bool sawClearedLegend = false;
  connect(mPlot->legend, &QObject::destroyed, mPlot,
          [this, &sawClearedLegend] { sawClearedLegend = !mPlot->legend; });
  QCPLegend* legend = mPlot->legend;
  delete legend;
  QVERIFY2(sawClearedLegend, "a slot on the legend's destroyed() sees the member cleared, as in 2.x");
  QVERIFY(!mPlot->legend);
}

void TestQCPLegend::deselectSlotDeletingTheLegendIsSafe()
{
  addSelectedItems(mPlot, 3);
  connect(mPlot->legend->item(0), &QCPLegendItem::selectionChanged, mPlot,
          [this] { delete mPlot->legend.get(); }, Qt::SingleShotConnection);
  mPlot->legend->setSelectedParts(QCPLegend::spNone);
  QCOMPARE(mPlot->legend, nullptr);
}

namespace {
// A click on nothing deselects everything: QCustomPlot::deselectAllExcept, then each
// layerable's deselectEvent.
void clickAway(QCustomPlot* plot)
{
  plot->setInteractions(QCP::iSelectLegend | QCP::iSelectPlottables);
  plot->resize(400, 300);
  plot->replot();
  const QPoint empty = plot->axisRect()->rect().bottomLeft() + QPoint(5, -5);
  QMouseEvent press(QEvent::MouseButtonPress, empty, plot->mapToGlobal(empty), Qt::LeftButton,
                    Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(plot, &press);
  QMouseEvent release(QEvent::MouseButtonRelease, empty, plot->mapToGlobal(empty), Qt::LeftButton,
                      Qt::NoButton, Qt::NoModifier);
  QCoreApplication::sendEvent(plot, &release);
}
} // namespace

void TestQCPLegend::clickAwayDeletingTheLegendFromItsDeselectionIsSafe()
{
  QVERIFY(mPlot->addGraph());
  mPlot->legend->setSelectableParts(QCPLegend::spLegendBox | QCPLegend::spItems);
  mPlot->legend->setSelectedParts(QCPLegend::spLegendBox);
  bool ran = false;
  connect(mPlot->legend, &QCPLegend::selectionChanged, mPlot, [this, &ran] {
    ran = true;
    delete mPlot->legend.get();
  }, Qt::SingleShotConnection);
  clickAway(mPlot);
  QVERIFY(ran);
  QCOMPARE(mPlot->legend, nullptr);
}

void TestQCPLegend::clickAwayDeletingTheLegendFromAnItemDeselectionIsSafe()
{
  addSelectedItems(mPlot, 3);
  bool ran = false;
  connect(mPlot->legend->item(0), &QCPLegendItem::selectionChanged, mPlot, [this, &ran] {
    ran = true;
    delete mPlot->legend.get();
  }, Qt::SingleShotConnection);
  clickAway(mPlot);
  QVERIFY(ran);
  QCOMPARE(mPlot->legend, nullptr);
}

void TestQCPLegend::aClickOnTheLegendFrameHasNoItem()
{
  QVERIFY(mPlot->addGraph());
  mPlot->resize(400, 300);
  mPlot->replot();
  QCPHandle<QCPLegend> clickedLegend;
  QCPHandle<QCPLegendItem> clickedItem;
  bool ran = false;
  connect(mPlot, &QCustomPlot::legendClick, mPlot,
          [&](const QCPHandle<QCPLegend>& legend, const QCPHandle<QCPLegendItem>& item,
              QMouseEvent*) {
            clickedLegend = legend;
            clickedItem = item;
            ran = true;
          });
  const QPoint inFrame = mPlot->legend->outerRect().bottomRight() - QPoint(2, 2);
  QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, inFrame);
  QVERIFY(ran);
  QCOMPARE(clickedLegend.get(), static_cast<QCPLegend*>(mPlot->legend.get()));
  QVERIFY2(!clickedItem, "a frame click named a legend item");
}

// A row made for one legend and put into another as a plain element belongs to the one it sits in:
// deleting the first must not leave it drawing through a null legend.
void TestQCPLegend::aRowAddedAsAnElementBelongsToItsNewLegend()
{
  mPlot->setAutoAddPlottableToLegend(false);
  auto *graph = mPlot->add<QCPGraph>().get();
  auto *other = new QCPLegend;
  QVERIFY(mPlot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(other),
                                               Qt::AlignTop | Qt::AlignLeft));
  auto *row = new QCPPlottableLegendItem(mPlot->legend, graph);
  QVERIFY(other->addElement(std::unique_ptr<QCPLegendItem>(row)));
  QCOMPARE(row->parentLegend().get(), other);

  delete mPlot->legend.get();
  mPlot->replot();
  QCOMPARE(row->parentLegend().get(), other);
}

// A row taken out of its legend and put into a layout that is not a legend has no legend: it draws
// and lays out as text only, and the legend it left can go.
void TestQCPLegend::aRowTakenOutOfItsLegendOutlivesIt()
{
  mPlot->setAutoAddPlottableToLegend(false);
  auto *graph = mPlot->add<QCPGraph>().get();
  graph->setName("orphan");
  QPointer<QCPLegend> other = new QCPLegend;
  QVERIFY(mPlot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(other.data()),
                                               Qt::AlignTop | Qt::AlignLeft));
  auto *row = new QCPPlottableLegendItem(other, graph);
  QVERIFY(other->addItem(std::unique_ptr<QCPLegendItem>(row)));
  std::unique_ptr<QCPLayoutElement> taken = other->take(QCPHandle<QCPLayoutElement>(row));
  QVERIFY(taken);
  QVERIFY(mPlot->axisRect()->insetLayout()->addElement(std::move(taken), Qt::AlignBottom | Qt::AlignRight));

  delete other.data();
  mPlot->setInteractions(QCP::iSelectLegend);
  mPlot->replot();
  QVERIFY(!row->parentLegend());
  QVERIFY(static_cast<QCPLayoutElement*>(row)->minimumOuterSizeHint().width() > 0);
  QCOMPARE(row->selectTest(row->rect().center(), true), -1.0);
  row->setSelected(true); // no legend to tell: nothing to dereference either
  mPlot->replot();
  delete graph;            // the row leaves no legend
  mPlot->replot();
}

// A row taken out of a legend goes back to the plot for a moment, and that step tells the legend its
// selection changed: a slot there may delete the plot, and the take must survive it.
void TestQCPLegend::aSelectedLegendRowTakeWhoseSlotDeletesThePlotIsSafe()
{
  auto ownedPlot = std::make_unique<QCustomPlot>();
  QCustomPlot *const plot = ownedPlot.get();
  plot->legend->setVisible(true);
  QVERIFY(plot->addGraph());
  plot->legend->setSelectableParts(QCPLegend::spItems);
  QCPLegendItem *const row = plot->legend->item(0);
  row->setSelected(true);
  QVERIFY(plot->legend->selectedParts().testFlag(QCPLegend::spItems));

  bool deleted = false;
  QObject::connect(plot->legend.get(), &QCPLegend::selectionChanged, plot, [&deleted, &ownedPlot] {
    deleted = true;
    ownedPlot.reset();
  }, Qt::SingleShotConnection);

  std::unique_ptr<QCPLayoutElement> taken = plot->legend->take(QCPHandle<QCPLayoutElement>(row));
  QVERIFY2(deleted, "the row's unlisting never reached the selection slot");
  QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
  // The row was unparented before the slot ran, so the plot's deletion did not take it: it comes
  // back to the caller out of every list, and freeing it is the caller's business.
  QVERIFY2(taken, "the row the take handed back was lost");
  QVERIFY2(!taken->parentPlot(), "a row handed back still names a plot");
  QVERIFY2(!taken->layout(), "a row handed back is still in a layout");
  QVERIFY2(!taken->parent(), "a row handed back is still a child of something");
  taken.reset();
}

// A legend out of its plot has no plot to queue its emissions on: the slot a release runs runs at
// once, deletes the legend, and the row it had already let go is the caller's. Nothing is lost.
void TestQCPLegend::aPlotlessLegendTakeWhoseSlotDeletesTheLegendHandsTheRowOver()
{
  auto ownedPlot = std::make_unique<QCustomPlot>();
  QVERIFY(ownedPlot->addGraph());
  QCPGraph *const graph = ownedPlot->graph(0);
  QVERIFY(graph);

  QPointer<QCPLegend> legend = new QCPLegend; // no plot, and none is ever given to it
  QPointer<QCPLegendItem> row = new QCPPlottableLegendItem(legend.data(), graph);
  QVERIFY(legend->addItem(std::unique_ptr<QCPLegendItem>(row.data())));
  QVERIFY(!legend->parentPlot());
  row->setSelected(true); // the legend notices: its remembered parts now say spItems
  QVERIFY(legend->selectedParts().testFlag(QCPLegend::spItems));

  bool deleted = false;
  QObject::connect(legend.data(), &QCPLegend::selectionChanged, legend.data(), [&deleted, &legend] {
    deleted = true;
    delete legend.data(); // no plot, no scope: the slot runs inside the release, and may delete the legend
  }, Qt::SingleShotConnection);

  std::unique_ptr<QCPLayoutElement> handed = legend->take(QCPHandle<QCPLayoutElement>(row.data()));
  QVERIFY2(deleted, "the row's unlisting never reached the selection slot");
  QVERIFY2(legend.isNull(), "the legend outlived the slot that deleted it");
  // The row was unparented before the slot ran, and it is the caller's now: a take that returned
  // nothing here would leave it in no list and free it nowhere.
  QVERIFY2(handed, "the row a plotless take let go was lost");
  QVERIFY2(handed.get() == static_cast<QCPLayoutElement *>(row.data()), "the take handed something else over");
  QVERIFY2(!handed->parent(), "a row handed back is still a child of something");
  QVERIFY2(!handed->layout(), "a row handed back is still in a layout");
  QVERIFY2(!handed->parentPlot(), "a row handed back still names a plot");
  // The caller holds it: dropping it frees it. A take that lost it would leave it alive forever.
  handed.reset();
  QVERIFY2(row.isNull(), "the row handed over outlived the caller's hold on it");
}

// The same plotless release, through a removal this time: its slot deletes the legend, and the row it
// had already let go is in no list any more. It is freed once, by the event loop.
void TestQCPLegend::aPlotlessLegendRemoveWhoseSlotDeletesTheLegendIsSafe()
{
  auto ownedPlot = std::make_unique<QCustomPlot>();
  QVERIFY(ownedPlot->addGraph());
  QCPGraph *const graph = ownedPlot->graph(0);
  QVERIFY(graph);

  QPointer<QCPLegend> legend = new QCPLegend;
  QPointer<QCPLegendItem> row = new QCPPlottableLegendItem(legend.data(), graph);
  QVERIFY(legend->addItem(std::unique_ptr<QCPLegendItem>(row.data())));
  row->setSelected(true);
  QVERIFY(legend->selectedParts().testFlag(QCPLegend::spItems));

  QObject::connect(legend.data(), &QCPLegend::selectionChanged, legend.data(),
                   [&legend] { delete legend.data(); }, Qt::SingleShotConnection);

  legend->removeItem(QCPHandle<QCPLegendItem>(row.data()));
  QVERIFY2(legend.isNull(), "the legend outlived the slot that deleted it");
  // A removal nobody owns any more is retired, never dropped: nothing is read through the freed
  // legend, and the row is freed once, later.
  QVERIFY(row);
  runDeferredDeletes();
  QVERIFY2(row.isNull(), "the row a plotless removal let go was never freed");
}

// And through a clear: every row it had let go before the slot ran is freed once.
void TestQCPLegend::aPlotlessLegendClearWhoseSlotDeletesTheLegendLeaksNothing()
{
  auto ownedPlot = std::make_unique<QCustomPlot>();
  QVERIFY(ownedPlot->addGraph());
  QCPGraph *const graph = ownedPlot->graph(0);
  QVERIFY(graph);

  QPointer<QCPLegend> legend = new QCPLegend;
  QPointer<QCPLegendItem> first = new QCPPlottableLegendItem(legend.data(), graph);
  QPointer<QCPLegendItem> second = new QCPPlottableLegendItem(legend.data(), graph);
  QVERIFY(legend->addItem(std::unique_ptr<QCPLegendItem>(first.data())));
  QVERIFY(legend->addItem(std::unique_ptr<QCPLegendItem>(second.data())));
  second->setSelected(true);
  QVERIFY(legend->selectedParts().testFlag(QCPLegend::spItems));

  int selected = 0;
  QObject::connect(legend.data(), &QCPLegend::selectionChanged, legend.data(),
                   [&legend, &selected] {
                     ++selected;
                     if (selected == 1)
                       delete legend.data();
                   });

  legend->clearItems();
  QVERIFY2(legend.isNull(), "the legend outlived the slot that deleted it");
  runDeferredDeletes();
  QVERIFY2(first.isNull(), "a row a plotless clear let go was never freed");
  QVERIFY2(second.isNull(), "a row a plotless clear let go was never freed");
}

void TestQCPLegend::aSlotDeletingTheLegendARowJoinsIsSafe()
{
  mPlot->setAutoAddPlottableToLegend(false);
  auto *graph = mPlot->add<QCPGraph>().get();
  QPointer<QCPLegend> other = new QCPLegend;
  QVERIFY(mPlot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(other.data()),
                                               Qt::AlignTop | Qt::AlignLeft));
  QPointer<QCPLegendItem> row = new QCPPlottableLegendItem(mPlot->legend, graph);
  bool ran = false;
  connect(other, &QCPLayoutGrid::rowStretchFactorsChanged, mPlot, [&] {
    ran = true;
    delete other.data();
  }, Qt::SingleShotConnection);
  if (other->addElement(std::unique_ptr<QCPLegendItem>(row.data())))
    QVERIFY(other);
  QVERIFY(ran);
  QVERIFY(!other);
  QVERIFY(!row);
  mPlot->replot();
}

// Removing a row re-wraps the legend: the grid's stretch factors signal once, with the final list,
// and a list that ends where it started does not signal at all. A new graph swaps the base's plain
// row for its group row: that is one row added, so one signal too.
void TestQCPLegend::removingAnItemSignalsTheStretchFactorsOnce()
{
  for (int i = 0; i < 3; ++i)
    QVERIFY(mPlot->addGraph());
  QCOMPARE(mPlot->legend->itemCount(), 3);
  QSignalSpy rows(mPlot->legend, &QCPLayoutGrid::rowStretchFactorsChanged);
  QSignalSpy columns(mPlot->legend, &QCPLayoutGrid::columnStretchFactorsChanged);

  mPlot->legend->removeItem(0);
  QCOMPARE(rows.count(), 1);
  QCOMPARE(rows.at(0).at(0).value<QList<double>>(), (QList<double> { 1, 1 }));
  QCOMPARE(columns.count(), 0);

  rows.clear();
  QVERIFY(mPlot->addGraph());
  QCOMPARE(rows.count(), 1);
  QCOMPARE(rows.at(0).at(0).value<QList<double>>(), (QList<double> { 1, 1, 1 }));
  QCOMPARE(columns.count(), 0);
}

void TestQCPLegend::aStretchSlotDeletingTheLegendOnRemovalIsSafe()
{
  for (int i = 0; i < 3; ++i)
    QVERIFY(mPlot->addGraph());
  bool ran = false;
  connect(mPlot->legend, &QCPLayoutGrid::rowStretchFactorsChanged, mPlot, [this, &ran] {
    ran = true;
    delete mPlot->legend.get();
  }, Qt::SingleShotConnection);
  mPlot->legend->removeItem(0);
  QVERIFY(ran);
  QCOMPARE(mPlot->legend, nullptr);
  mPlot->replot();
}

void TestQCPLegend::aRatioOnlyIconIsDrawn()
{
    mPlot->resize(400, 300);
    auto* plottable = mPlot->add<RatioIconPlottable>().get();
    plottable->setPen(QPen(Qt::red, 2));
    mPlot->replot();
    const QRect icon = iconRectOf(*mPlot);
    QVERIFY(!icon.isEmpty());
    const QImage frame = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    // The half way point of the rect, which is where a ratio of 0.5 lands: not QRect::center(),
    // which rounds the middle of an even width to the left.
    const int middle = icon.left() + icon.width() / 2;
    QVERIFY2(redInColumn(frame, icon, middle) >= icon.height() / 2,
             "the icon's middle column carries the line");
    QCOMPARE(redInColumn(frame, icon, icon.left()), 0);
    QCOMPARE(redInColumn(frame, icon, icon.right()), 0);
}

void TestQCPLegend::aPixelIconSitsInTheIconRect()
{
    mPlot->resize(400, 300);
    auto* plottable = mPlot->add<PixelIconPlottable>().get();
    plottable->setPen(QPen(Qt::red));
    plottable->setBrush(Qt::red);
    mPlot->replot();
    const QRect icon = iconRectOf(*mPlot);
    QVERIFY(!icon.isEmpty());
    const QImage frame = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QRect disc;
    int count = 0;
    for (int x = icon.left(); x <= icon.right(); ++x)
        for (int y = icon.top(); y <= icon.bottom(); ++y)
            if (isRed(frame.pixelColor(x, y)))
            {
                disc = disc.isNull() ? QRect(x, y, 1, 1) : disc.united(QRect(x, y, 1, 1));
                ++count;
            }
    QVERIFY2(count > 10, "the pixel icon is drawn");
    QVERIFY2(qAbs(disc.center().x() - icon.center().x()) <= 1, "the disc sits at the icon's centre");
    QVERIFY2(qAbs(disc.center().y() - icon.center().y()) <= 1, "the disc sits at the icon's centre");
    QVERIFY2(disc.width() >= 5 && disc.width() <= 8, "the disc keeps its 3 px radius");
}

void TestQCPLegend::aTitleTakesRoomAboveTheItems()
{
    mPlot->resize(400, 300);
    mPlot->addGraph()->setName(QStringLiteral("g"));
    mPlot->replot();
    const int plainHeight = mPlot->legend->outerRect().height();
    const QRect firstRow = mPlot->legend->item(0)->outerRect();

    mPlot->legend->setTitle(QStringLiteral("Signals"));
    mPlot->replot();

    const auto title = mPlot->legend->titleElement();
    QVERIFY(title);
    QCOMPARE(mPlot->legend->title(), QStringLiteral("Signals"));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    QVERIFY2(mPlot->legend->outerRect().height() >= plainHeight + title->outerRect().height(),
             "the legend grows by the title's height");
    QVERIFY2(title->outerRect().bottom() <= mPlot->legend->item(0)->outerRect().top(),
             "the title sits above the first item");
    QVERIFY2(mPlot->legend->item(0)->outerRect().top() > firstRow.top(), "the items moved down");
    QVERIFY(mPlot->legend->rect().contains(title->outerRect()));
}

void TestQCPLegend::anEmptyTitleTakesNoRoomAndKeepsItsElement()
{
    mPlot->resize(400, 300);
    mPlot->addGraph()->setName(QStringLiteral("g"));
    mPlot->replot();
    const int plainHeight = mPlot->legend->outerRect().height();

    mPlot->legend->setTitle(QStringLiteral("Signals"));
    const auto title = mPlot->legend->titleElement();
    mPlot->legend->setTitle(QString());
    mPlot->replot();

    QVERIFY(!title->visible());
    QCOMPARE(mPlot->legend->title(), QString());
    QCOMPARE(mPlot->legend->outerRect().height(), plainHeight);
}

void TestQCPLegend::aTitleElementIsTheOneTheTitleMade()
{
    QVERIFY(!mPlot->legend->titleElement());
    mPlot->legend->setTitle(QStringLiteral("Hello"));
    const auto title = mPlot->legend->titleElement();
    QCOMPARE(title->text(), QStringLiteral("Hello"));

    QSignalSpy changed(mPlot->legend, &QCPLegend::titleChanged);
    title->setText(QStringLiteral("Changed"));
    QCOMPARE(mPlot->legend->title(), QStringLiteral("Changed"));
    QCOMPARE(changed.count(), 1);
}

void TestQCPLegend::aTitleFollowsTheLegendLayerAndVisibility()
{
    QVERIFY(mPlot->addLayer(QStringLiteral("above")));
    mPlot->legend->setTitle(QStringLiteral("T"));
    const auto title = mPlot->legend->titleElement();
    QCOMPARE(title->layer(), mPlot->legend->layer());

    mPlot->legend->setLayer(QStringLiteral("above"));
    QCOMPARE(title->layer(), mPlot->legend->layer());

    mPlot->legend->setVisible(false);
    QVERIFY(!title->realVisibility());
}

void TestQCPLegend::aTitleDefaultsToTheLegendFontAndColour()
{
    mPlot->legend->setTextColor(Qt::red);
    mPlot->legend->setTitle(QStringLiteral("T"));
    mPlot->replot();
    const auto title = mPlot->legend->titleElement();
    QCOMPARE(title->textColor(), QColor(Qt::red));
    QCOMPARE(title->font().pointSizeF(), mPlot->legend->font().pointSizeF() * 1.2);
}

void TestQCPLegend::aTitleKeepsTheStyleItWasGiven()
{
    mPlot->legend->setTitle(QStringLiteral("T"),
                            QCPTextStyle { .font = QFont(QStringLiteral("sans"), 20, QFont::Bold),
                                           .color = QColor(Qt::green) });
    mPlot->replot();
    const auto title = mPlot->legend->titleElement();
    QCOMPARE(title->textColor(), QColor(Qt::green));
    QCOMPARE(title->font().pointSize(), 20);
    QCOMPARE(mPlot->legend->titleStyle().color, QColor(Qt::green));

    mPlot->legend->setTitle(QStringLiteral("U"));
    mPlot->replot();
    QCOMPARE(title->textColor(), QColor(Qt::green));

    mPlot->legend->setProperty("title", QStringLiteral("V"));
    mPlot->replot();
    QCOMPARE(title->textColor(), QColor(Qt::green));

    mPlot->legend->setTitle(QStringLiteral("V"), {});
    mPlot->replot();
    QVERIFY2(title->textColor() != QColor(Qt::green), "an empty style gives the default back");
}

// A legend no plot owns packs its cells as it always did: the re-wrap after a removal needs no
// plot, and only a plot a slot deleted is skipped.
void TestQCPLegend::aPlotlessLegendPacksAgainAfterRemoveItemByIndex()
{
    std::unique_ptr<QCPLegend> legend(new QCPLegend);
    QCPGraph* const graph = mPlot->add<QCPGraph>().get();
    for (int i = 0; i < 2; ++i)
        QVERIFY(legend->addItem(std::unique_ptr<QCPLegendItem>(
            new QCPPlottableLegendItem(legend.get(), graph))));
    QCOMPARE(legend->itemCount(), 2);

    legend->removeItem(0);
    QCOMPARE(legend->itemCount(), 1);
    QVERIFY(legend->item(0));
}

void TestQCPLegend::aPlotlessLegendPacksAgainAfterRemoveItemByHandle()
{
    std::unique_ptr<QCPLegend> legend(new QCPLegend);
    QCPGraph* const graph = mPlot->add<QCPGraph>().get();
    QCPHandle<QCPLegendItem> first;
    for (int i = 0; i < 2; ++i)
    {
        const auto row = legend->addItem(std::unique_ptr<QCPLegendItem>(
            new QCPPlottableLegendItem(legend.get(), graph)));
        QVERIFY(row);
        if (i == 0)
            first = row;
    }

    legend->removeItem(first);
    QCOMPARE(legend->itemCount(), 1);
    QVERIFY(legend->item(0));
}

void TestQCPLegend::aPlotlessLegendEmptiesItsGridOnClearItems()
{
    std::unique_ptr<QCPLegend> legend(new QCPLegend);
    QCPGraph* const graph = mPlot->add<QCPGraph>().get();
    for (int i = 0; i < 2; ++i)
        QVERIFY(legend->addItem(std::unique_ptr<QCPLegendItem>(
            new QCPPlottableLegendItem(legend.get(), graph))));

    legend->clearItems();
    QCOMPARE(legend->itemCount(), 0);
    QCOMPARE(legend->rowCount(), 0);
    QCOMPARE(legend->columnCount(), 0);
}

void TestQCPLegend::aTitleSetBeforeTheLegendHasAPlotIsKept()
{
    auto* legend = new QCPLegend;
    legend->setTitle(QStringLiteral("Second"), QCPTextStyle { .color = QColor(Qt::green) });
    QCOMPARE(legend->title(), QStringLiteral("Second"));
    QVERIFY(mPlot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(legend),
                                                 Qt::AlignTop | Qt::AlignLeft));
    mPlot->replot();
    QCOMPARE(legend->title(), QStringLiteral("Second"));
    const auto title = legend->titleElement();
    QVERIFY(title);
    QCOMPARE(title->text(), QStringLiteral("Second"));
    QCOMPARE(title->textColor(), QColor(Qt::green));
}

void TestQCPLegend::aTitleSetWhileTheLegendIsOffItsPlotIsKept()
{
  QCustomPlot plot;
  plot.legend->setTitle("before");
  const QPointer<QCPLegend> legend = plot.legend.get();
  auto taken = plot.axisRect()->insetLayout()->take(QCPHandle<QCPLayoutElement>(legend));
  QVERIFY(taken);
  legend->setTitle("after");
  QCOMPARE(legend->title(), QString("after"));
  QVERIFY(plot.plotLayout()->addElement(0, 1, std::move(taken)));
  QCOMPARE(legend->title(), QString("after"));
}

void TestQCPLegend::aTitleOnAnEmptyLegendSetsItsWidth()
{
    mPlot->resize(400, 300);
    mPlot->legend->setVisible(true);
    mPlot->replot();
    const int plainWidth = mPlot->legend->outerRect().width();
    mPlot->legend->setTitle(QStringLiteral("A rather long legend title"));
    mPlot->replot();
    const auto title = mPlot->legend->titleElement();
    QCOMPARE(mPlot->legend->itemCount(), 0);
    QVERIFY(mPlot->legend->outerRect().width() > plainWidth);
    QVERIFY(mPlot->legend->outerRect().width() >= title->outerRect().width());
}

void TestQCPLegend::aDeletedTitleIsMadeAgain()
{
    mPlot->legend->setTitle(QStringLiteral("First"));
    delete mPlot->legend->titleElement().get();
    QVERIFY(!mPlot->legend->titleElement());
    mPlot->legend->setTitle(QStringLiteral("Again"));
    mPlot->replot();
    QCOMPARE(mPlot->legend->titleElement()->text(), QStringLiteral("Again"));
}

void TestQCPLegend::aDeletedLegendTakesItsTitle()
{
    auto* legend = new QCPLegend;
    QVERIFY(mPlot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(legend),
                                                 Qt::AlignTop | Qt::AlignLeft));
    legend->setTitle(QStringLiteral("T"));
    const auto title = legend->titleElement();
    QVERIFY(title);
    delete legend;
    QVERIFY(!title);
    mPlot->replot();
}

void TestQCPLegend::aTitleAfterAnApplicationFontChangeStaysScaled()
{
    const QFont applicationFont = QApplication::font();
    QFont other = applicationFont;
    other.setPointSizeF(applicationFont.pointSizeF() + 7);
    QApplication::setFont(other);

    mPlot->legend->setTitle(QStringLiteral("title"));
    mPlot->replot();
    const qreal legendSize = mPlot->legend->font().pointSizeF();
    const qreal titleSize = mPlot->legend->titleElement()->font().pointSizeF();
    QApplication::setFont(applicationFont);

    QCOMPARE(titleSize, legendSize * 1.2);
}

void TestQCPLegend::aTitleSetOnAPlotlessLegendEmitsOnceAndOnlyOnce()
{
    auto* legend = new QCPLegend;
    QSignalSpy changed(legend, &QCPLegend::titleChanged);

    legend->setTitle(QStringLiteral("Second"));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().first().toString(), QStringLiteral("Second"));

    QVERIFY(mPlot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(legend),
                                                 Qt::AlignTop | Qt::AlignLeft));
    mPlot->replot();
    QVERIFY(legend->titleElement());
    QCOMPARE(changed.count(), 1);
}

void TestQCPLegend::aTitleTravelsWithATakenLegend()
{
  QCustomPlot other;
  QCPLegend* const moved = mPlot->legend.get();
  moved->setTitle(QStringLiteral("Title"));
  const auto title = moved->titleElement();
  QVERIFY(title);

  auto taken = mPlot->axisRect()->insetLayout()->take(QCPHandle<QCPLayoutElement>(moved));
  QVERIFY(taken);
  QVERIFY(!taken->parentPlot());
  QVERIFY2(!title->parentPlot(), "the title stayed on the plot the legend left");

  QVERIFY(other.axisRect()->insetLayout()->addElement(std::move(taken),
                                                      Qt::AlignTop | Qt::AlignLeft));
  QCOMPARE(moved->title(), QStringLiteral("Title"));
  QCOMPARE(title->parentPlot().get(), &other);
  QCOMPARE(title->layer().get(), other.layer(QStringLiteral("legend")).get());
}

namespace
{
class CountingRow : public QCPLegendItem
{
public:
  CountingRow(QCPLegend* legend, int& asked) : QCPLegendItem(legend), mAsked(asked) { }

protected:
  void draw(QCPPainter*) override { }
  QSize minimumOuterSizeHint() const override
  {
    ++mAsked;
    return { 40, 12 };
  }

private:
  int& mAsked;
};
}

void TestQCPLegend::aHiddenLegendIsNotLaidOut()
{
  int asked = 0;
  mPlot->legend->addItem(std::make_unique<CountingRow>(mPlot->legend.get(), asked));
  mPlot->legend->setVisible(false);
  mPlot->replot();
  QCOMPARE(asked, 0);
  mPlot->legend->setVisible(true);
  mPlot->replot();
  QVERIFY(asked > 0);
  QCOMPARE(mPlot->legend->item(0)->outerRect().size(), QSize(40, 12));
}

void TestQCPLegend::aRearrangedRowStaysSelectedWithoutASignal()
{
  for (int i = 0; i < 3; ++i)
    mPlot->addGraph();
  const auto row = mPlot->legend->item(1);
  row->setSelected(true);
  QSignalSpy selections(mPlot->legend.get(), &QCPLegend::selectionChanged);
  QSignalSpy layers(row.get(), &QCPLayerable::layerChanged);
  mPlot->removePlottable(0);
  QCOMPARE(mPlot->legend->item(0), row);
  mPlot->legend->setFillOrder(QCPLayoutGrid::foColumnsFirst, true);
  QVERIFY(row->selected());
  QCOMPARE(row->layout().get(), static_cast<QCPLayout*>(mPlot->legend.get()));
  QCOMPARE(selections.count(), 0);
  QCOMPARE(layers.count(), 0);
}

void TestQCPLegend::theRowsMoveUpWhenOneLeaves()
{
  for (int i = 0; i < 5; ++i)
    mPlot->addGraph()->setName(QString::number(i));
  const auto names = [this]
  {
    QStringList result;
    for (int row = 0; row < mPlot->legend->rowCount(); ++row)
      result << mPlot->legend->item(row).as<QCPPlottableLegendItem>()->plottable()->name();
    return result;
  };
  mPlot->removePlottable(2);
  QCOMPARE(names(), QStringList({ "0", "1", "3", "4" }));
  mPlot->legend->setWrap(2);
  mPlot->removePlottable(0);
  QCOMPARE(mPlot->legend->rowCount(), 2);
  QCOMPARE(mPlot->legend->columnCount(), 2);
  QVERIFY(!mPlot->legend->hasElement(1, 1));
}
