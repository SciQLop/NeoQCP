#include "test-qcplayout.h"
#include "../expect-debug.h"
#include "../retire-helper.h"

#include <memory>
#include <string>

namespace
{
int gMisuses = 0;
std::string gLastMisuse;

void recordMisuse(const char*, const char* what)
{
  ++gMisuses;
  gLastMisuse = what;
}

// The red a graph painted with a Qt::red pen leaves in the rendered image.
int redPixels(const QPixmap& pixmap)
{
  const QImage image = pixmap.toImage();
  int red = 0;
  for (int y = 0; y < image.height(); ++y)
    for (int x = 0; x < image.width(); ++x)
    {
      const QColor pixel = image.pixelColor(x, y);
      if (pixel.red() > 180 && pixel.green() < 90 && pixel.blue() < 90)
        ++red;
    }
  return red;
}
} // namespace

void TestQCPLayout::init()
{
  gMisuses = 0;
  gLastMisuse.clear();
  qcp::setMisuseHandler(recordMisuse);
  mPlot = new QCustomPlot(0);
  mPlot->show();
  //QTest::qWait(150);
}


void TestQCPLayout::cleanup()
{
  qcp::setMisuseHandler(nullptr);
  delete mPlot;
  mPlot = nullptr;
}

void TestQCPLayout::layoutGridElementManagement()
{
  QCPLayoutGrid *mainLayout = mPlot->plotLayout();
  QVERIFY(mainLayout);
  QCOMPARE(mainLayout->elementCount(), 1);
  QCOMPARE(mainLayout->elementAt(0), mainLayout->element(0, 0));
  QCOMPARE(mainLayout->columnCount(), 1);
  QCOMPARE(mainLayout->rowCount(), 1);
  
  // test row/column expansion:
  QCPAxisRect *r1 = new QCPAxisRect(mPlot);
  QCPAxisRect *r2 = new QCPAxisRect(mPlot);
  QCPAxisRect *r3 = new QCPAxisRect(mPlot);
  
  QVERIFY(!mainLayout->addElement(0, 0, std::unique_ptr<QCPAxisRect>(r1)));
  QCOMPARE(gMisuses, 1); // an occupied cell is misuse, and the refused element is deleted
  r1 = new QCPAxisRect(mPlot);
  QVERIFY(mainLayout->addElement(0, 1, std::unique_ptr<QCPAxisRect>(r1)));
  QCOMPARE(mainLayout->columnCount(), 2);
  QCOMPARE(mainLayout->rowCount(), 1);
  
  QVERIFY(!mainLayout->addElement(0, 1, std::unique_ptr<QCPAxisRect>(r2)));
  QCOMPARE(gMisuses, 2);
  r2 = new QCPAxisRect(mPlot);
  QVERIFY(mainLayout->addElement(1, 0, std::unique_ptr<QCPAxisRect>(r2)));
  QCOMPARE(mainLayout->columnCount(), 2);
  QCOMPARE(mainLayout->rowCount(), 2);
  
  QVERIFY(!mainLayout->addElement(1, 0, std::unique_ptr<QCPAxisRect>(r3)));
  QCOMPARE(gMisuses, 3);
  r3 = new QCPAxisRect(mPlot);
  QVERIFY(mainLayout->addElement(2, 4, std::unique_ptr<QCPAxisRect>(r3)));
  QCOMPARE(mainLayout->columnCount(), 5);
  QCOMPARE(mainLayout->rowCount(), 3);
  /*
   def  r1   0    0    0
   r2   0    0    0    0
   0    0    0    0    r3
  */
  
  // simplify should remove columns 2 and 3
  mainLayout->simplify();
  /*
   def  r1   0
   r2   0    0
   0    0    r3
  */
  
  QCOMPARE(mainLayout->columnCount(), 3);
  QCOMPARE(mainLayout->rowCount(), 3);
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 2");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 1");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 2");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 2 Column: 0");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 2 Column: 1");
  QCOMPARE(mainLayout->element(0, 0), mPlot->axisRect());
  QCOMPARE(mainLayout->element(0, 1), r1);
  QCOMPARE(mainLayout->element(0, 2), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(1, 0), r2);
  QCOMPARE(mainLayout->element(1, 1), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(1, 2), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(2, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(2, 1), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(2, 2), r3);
      
  // remove outer right axis rect:
  QVERIFY(mainLayout->take(QCPHandle<QCPLayoutElement>(r3)));
  // now simplify should collapse to 2x2:
  mainLayout->simplify();
  /*
   def  r1
   r2   0
  */
  QCOMPARE(mainLayout->columnCount(), 2);
  QCOMPARE(mainLayout->rowCount(), 2);
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 1");
  QCOMPARE(mainLayout->element(0, 0), mPlot->axisRect());
  QCOMPARE(mainLayout->element(0, 1), r1);
  QCOMPARE(mainLayout->element(1, 0), r2);
  QCOMPARE(mainLayout->element(1, 1), (QCPLayoutElement*)0);
  // test whether linear index correctly changes for different fill orders:
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 1");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 1");
  mainLayout->setFillOrder(QCPLayoutGrid::foRowsFirst, false);
  QCOMPARE(mainLayout->elementAt(0), mainLayout->element(0, 0));
  QCOMPARE(mainLayout->elementAt(1), mainLayout->element(1, 0));
  QCOMPARE(mainLayout->elementAt(2), mainLayout->element(0, 1));
  QCOMPARE(mainLayout->elementAt(3), mainLayout->element(1, 1));
  mainLayout->setFillOrder(QCPLayoutGrid::foColumnsFirst, false);
  QCOMPARE(mainLayout->elementAt(0), mainLayout->element(0, 0));
  QCOMPARE(mainLayout->elementAt(1), mainLayout->element(0, 1));
  QCOMPARE(mainLayout->elementAt(2), mainLayout->element(1, 0));
  QCOMPARE(mainLayout->elementAt(3), mainLayout->element(1, 1));
  
  // remove r1 axis rect:
  QCOMPARE(mainLayout->takeAt(1).get(), static_cast<QCPLayoutElement*>(r1));
  // now simplify should collapse to 2x1:
  mainLayout->simplify();
  QCOMPARE(mainLayout->columnCount(), 1);
  QCOMPARE(mainLayout->rowCount(), 2);
  QCOMPARE(mainLayout->element(0, 0), mPlot->axisRect(0));
  QCOMPARE(mainLayout->element(1, 0), r2);
  
  // remove last axis rects:
  QCPAxisRect *mainAxisRect = mPlot->axisRect(0);
  QCOMPARE(mainLayout->takeAt(0).get(), static_cast<QCPLayoutElement*>(mainAxisRect));
  QCOMPARE(mainLayout->takeAt(1).get(), static_cast<QCPLayoutElement*>(r2));
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 0");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 0");
  QCOMPARE(mainLayout->element(0, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(1, 0), (QCPLayoutElement*)0);
  // now simplify should collapse to 0x0:
  mainLayout->simplify();
  QVERIFY(!mainLayout->hasElement(0, 0));
  QCOMPARE(mainLayout->columnCount(), 0);
  QCOMPARE(mainLayout->rowCount(), 0);
  QVERIFY(!(bool)mPlot->axisRect());
  // repopulate:
  QCPAxisRect *r4 = new QCPAxisRect(mPlot);
  QVERIFY(mainLayout->addElement(0, 0, std::unique_ptr<QCPAxisRect>(r4)));
  QCOMPARE(mPlot->axisRect(0), r4);
}

void TestQCPLayout::layoutGridInsertion()
{
  QCPLayoutGrid *mainLayout = mPlot->plotLayout();
  
  // test inserting rows/columns in front/end of initial axis rect:
  mainLayout->setColumnStretchFactor(0, 2);
  mainLayout->setRowStretchFactor(0, 3);
  mainLayout->insertColumn(0);
  QCOMPARE(mainLayout->columnCount(), 2);
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 0");
  QCOMPARE(mainLayout->element(0, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(0, 1), mPlot->axisRect());
  QCOMPARE(mainLayout->columnStretchFactors().at(0), 1.0);
  QCOMPARE(mainLayout->columnStretchFactors().at(1), 2.0);
  
  mainLayout->insertColumn(2);
  QCOMPARE(mainLayout->columnCount(), 3);
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 0");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 2");
  QCOMPARE(mainLayout->element(0, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(0, 1), mPlot->axisRect());
  QCOMPARE(mainLayout->element(0, 2), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->columnStretchFactors().at(0), 1.0);
  QCOMPARE(mainLayout->columnStretchFactors().at(1), 2.0);
  QCOMPARE(mainLayout->columnStretchFactors().at(2), 1.0);
  
  mainLayout->insertRow(0);
  QCOMPARE(mainLayout->rowCount(), 2);
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 0");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 1");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 2");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 0");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 2");
  QCOMPARE(mainLayout->element(0, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(0, 1), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(0, 2), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(1, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(1, 1), mPlot->axisRect());
  QCOMPARE(mainLayout->element(1, 2), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->rowStretchFactors().at(0), 1.0);
  QCOMPARE(mainLayout->rowStretchFactors().at(1), 3.0);
  
  mainLayout->insertRow(2);
  QCOMPARE(mainLayout->rowCount(), 3);
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 0");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 1");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 0 Column: 2");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 0");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 1 Column: 2");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 2 Column: 0");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 2 Column: 1");
  expectDebugFrom("QCPLayoutGrid::element", "Requested cell is empty. Row: 2 Column: 2");
  QCOMPARE(mainLayout->element(0, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(0, 1), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(0, 2), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(1, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(1, 1), mPlot->axisRect());
  QCOMPARE(mainLayout->element(1, 2), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(2, 0), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(2, 1), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->element(2, 2), (QCPLayoutElement*)0);
  QCOMPARE(mainLayout->rowStretchFactors().at(0), 1.0);
  QCOMPARE(mainLayout->rowStretchFactors().at(1), 3.0);
  QCOMPARE(mainLayout->rowStretchFactors().at(2), 1.0);
  
  // clear grid:
  mainLayout->clear();
  QCOMPARE(mainLayout->rowCount(), 0);
  QCOMPARE(mainLayout->columnCount(), 0);
  QCOMPARE(mainLayout->columnStretchFactors().size(), 0);
  QCOMPARE(mainLayout->rowStretchFactors().size(), 0);
  
  // test repopulation of completely empty grid by insertColumn:
  mainLayout->insertColumn(0);
  QCOMPARE(mainLayout->columnStretchFactors().size(), 1);
  QCOMPARE(mainLayout->rowStretchFactors().size(), 1);
  QCOMPARE(mainLayout->rowCount(), 1);
  QCOMPARE(mainLayout->columnCount(), 1);
  QVERIFY(mainLayout->addElement(0, 0, std::make_unique<QCPAxisRect>(mPlot)));
  
  // clear grid:
  mainLayout->clear();
  
  // test repopulation of completely empty grid by insertRow:
  mainLayout->insertRow(0);
  QCOMPARE(mainLayout->columnStretchFactors().size(), 1);
  QCOMPARE(mainLayout->rowStretchFactors().size(), 1);
  QCOMPARE(mainLayout->rowCount(), 1);
  QCOMPARE(mainLayout->columnCount(), 1);
  QVERIFY(mainLayout->addElement(0, 0, std::make_unique<QCPAxisRect>(mPlot)));
}

void TestQCPLayout::layoutGridLayout()
{
  mPlot->setGeometry(50, 50, 500, 500);
  QCPLayoutGrid *mainLayout = qobject_cast<QCPLayoutGrid*>(mPlot->plotLayout());
  mainLayout->removeAt(0); // remove initial axis rect
  QVERIFY(!mainLayout->elementAt(0));
  // create 3x3 grid:
  for (int i=0; i<3*3; ++i)
    QVERIFY(mainLayout->addElement(i/3, i%3, std::make_unique<QCPAxisRect>(mPlot)));
  QList<QCPAxisRect*> rlist;
  for (int i=0; i<mainLayout->elementCount(); ++i)
  {
    rlist << qobject_cast<QCPAxisRect*>(mainLayout->elementAt(i));
    QCOMPARE(rlist.last()->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atTop|QCPAxis::atBottom).size(), 4);
    rlist.last()->setAutoMargins(QCP::msNone);
    rlist.last()->setMargins(QMargins(10, 10, 10, 10));
  }
  
  // disable spacing for testing of layout functions:
  mainLayout->setRowSpacing(QCP::PixelLength { 0 });
  mainLayout->setColumnSpacing(QCP::PixelLength { 0 });
  mPlot->replot();
  foreach (QCPAxisRect *r, rlist)
  {
    QCOMPARE(r->outerRect().width(), qRound(500/3.0));
    QCOMPARE(r->outerRect().height(), qRound(500/3.0));
  }
  
  // test stretch factors:
  mainLayout->setColumnStretchFactors(QList<double>() << 1 << 2 << 1);
  mainLayout->setRowStretchFactors(QList<double>() << 1 << 2 << 3);
  mPlot->replot();
  QCOMPARE(mainLayout->element(0, 0)->outerRect().width(), qRound(500/4.0*1));
  QCOMPARE(mainLayout->element(0, 1)->outerRect().width(), qRound(500/4.0*2));
  QCOMPARE(mainLayout->element(0, 2)->outerRect().width(), qRound(500/4.0*1));
  QCOMPARE(mainLayout->element(0, 0)->outerRect().height(), qRound(500/6.0*1));
  QCOMPARE(mainLayout->element(1, 0)->outerRect().height(), qRound(500/6.0*2));
  QCOMPARE(mainLayout->element(2, 0)->outerRect().height(), qRound(500/6.0*3));
  QCOMPARE(mainLayout->element(2, 2)->outerRect().width(), qRound(500/4.0*1));
  QCOMPARE(mainLayout->element(2, 2)->outerRect().height(), qRound(500/6.0*3));
  
  // test maximum size:
  mainLayout->element(0, 0)->setMaximumSize(QSize(100, QWIDGETSIZE_MAX));
  mPlot->replot();
  QCOMPARE(mainLayout->element(0, 0)->rect().width(), 100);
  QCOMPARE(mainLayout->element(0, 1)->outerRect().width(), qRound(380/3.0*2)); // 380 = 500-100-20 (total-element0width-element0margin)
  QCOMPARE(mainLayout->element(0, 2)->outerRect().width(), qRound(380/3.0*1)); // 380 = 500-100-20 (total-element0width-element0margin)
  
  mainLayout->element(0, 0)->setSizeConstraintRect(QCPLayoutElement::scrOuterRect);
  mPlot->replot();
  QCOMPARE(mainLayout->element(0, 0)->outerRect().width(), 100);
  QCOMPARE(mainLayout->element(0, 1)->outerRect().width(), qRound(400/3.0*2)); // 400 = 500-100 (total-element0width)
  QCOMPARE(mainLayout->element(0, 2)->outerRect().width(), qRound(400/3.0*1)); // 400 = 500-100 (total-element0width)
  
  // test minimum size:
  mainLayout->element(0, 0)->setSizeConstraintRect(QCPLayoutElement::scrInnerRect);
  mainLayout->element(0, 0)->setMinimumSize(QSize(100, 200));
  mPlot->replot();
  QCOMPARE(mainLayout->element(0, 0)->rect().width(), 100);
  QCOMPARE(mainLayout->element(0, 0)->rect().height(), 200);
  QCOMPARE(mainLayout->element(1, 0)->outerRect().height(), qRound(280/5.0*2)); // 280 = 500-200-20 (total-element0height-element0margin)
  QCOMPARE(mainLayout->element(2, 0)->outerRect().height(), qRound(280/5.0*3)); // 280 = 500-200-20 (total-element0height-element0margin)
  
  mainLayout->element(0, 0)->setSizeConstraintRect(QCPLayoutElement::scrOuterRect);
  mPlot->replot();
  QCOMPARE(mainLayout->element(0, 0)->outerRect().width(), 100);
  QCOMPARE(mainLayout->element(0, 0)->outerRect().height(), 200);
  QCOMPARE(mainLayout->element(1, 0)->outerRect().height(), qRound(300/5.0*2)); // 300 = 500-200 (total-element0height)
  QCOMPARE(mainLayout->element(2, 0)->outerRect().height(), qRound(300/5.0*3)); // 300 = 500-200 (total-element0height)
  
  // test minimum size hint on parent layout:
  mainLayout->element(0, 0)->setSizeConstraintRect(QCPLayoutElement::scrInnerRect);
  QCOMPARE(mainLayout->minimumOuterSizeHint(), QSize(10+100+10 + 10+50+10 + 10+50+10, 10+200+10 + 10+50+10 + 10+50+10));
  
  // add spacing:
  mainLayout->setRowSpacing(QCP::PixelLength { 10 });
  mainLayout->setColumnSpacing(QCP::PixelLength { 15 });
  // test minimum size hint on parent layout with spacing:
  QCOMPARE(mainLayout->minimumOuterSizeHint(), QSize(10+100+10 +15+ 10+50+10 +15+ 10+50+10, 10+200+10 +10+ 10+50+10 +10+ 10+50+10));
}

void TestQCPLayout::aGridCellCoversItsWholeSpan()
{
  using namespace QCP::Literals;
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  layout->setColumnSpacing(QCP::PixelLength { 4 });
  layout->setRowSpacing(QCP::PixelLength { 3 });
  mPlot->setGeometry(50, 50, 400, 300);

  auto wide = mPlot->add<QCPAxisRect>(
      QCPGridCell { .row = 0, .column = 0, .rowSpan = 2, .columnSpan = 2 });
  auto right = mPlot->add<QCPAxisRect>(QCPGridCell { .row = 0, .column = 2 });
  auto bottom = mPlot->add<QCPAxisRect>(QCPGridCell { .row = 2, .column = 0 });
  QVERIFY(wide && right && bottom);
  for (auto* rect : { wide.get(), right.get(), bottom.get() })
  {
    rect->setAutoMargins(QCP::msNone);
    rect->setMargins(QMargins());
  }
  QCOMPARE(layout->rowCount(), 3);
  QCOMPARE(layout->columnCount(), 3);
  QCOMPARE(layout->elementCount(), 9);

  QVERIFY(layout->hasElement(0, 0));
  QVERIFY(layout->hasElement(0, 1));
  QVERIFY(layout->hasElement(1, 0));
  QVERIFY(layout->hasElement(1, 1));
  QCOMPARE(layout->element(0, 0).get(), wide.get());
  QCOMPARE(layout->element(0, 1).get(), wide.get());
  QCOMPARE(layout->element(1, 0).get(), wide.get());
  QCOMPARE(layout->element(1, 1).get(), wide.get());
  QCOMPARE(layout->element(0, 2).get(), right.get());
  QCOMPARE(layout->element(2, 0).get(), bottom.get());

  // A walk meets the spanning element at its anchor only, and elementAt() there only.
  QCOMPARE(layout->elementAt(0).get(), wide.get());
  QVERIFY(!layout->elementAt(1));
  QVERIFY(!layout->elementAt(layout->rowColToIndex(1, 1)));
  QVERIFY(!layout->elementAt(layout->rowColToIndex(2, 2)));
  int elements = 0;
  for (const auto& element : layout->elements(false))
    elements += bool(element);
  QCOMPARE(elements, 3); // the covered cells list none, as empty ones do

  QCPGridCell span = layout->span(wide);
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 0);
  QCOMPARE(span.rowSpan, 2);
  QCOMPARE(span.columnSpan, 2);
  span = layout->span(right);
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 2);
  QCOMPARE(span.rowSpan, 1);
  QCOMPARE(span.columnSpan, 1);

  layout->setColumnWidth(0, 100_px);
  layout->setColumnWidth(1, 60_px);
  layout->setColumnWidth(2, 50_px);
  layout->setRowHeight(0, 40_px);
  layout->setRowHeight(1, 30_px);
  layout->setRowHeight(2, 20_px);
  mPlot->replot();
  QCOMPARE(wide->outerRect().width(), 100 + 4 + 60);
  QCOMPARE(wide->outerRect().height(), 40 + 3 + 30);
  QCOMPARE(right->outerRect().x(), wide->outerRect().right() + 1 + 4);
  QCOMPARE(right->outerRect().width(), 50);
  QCOMPARE(bottom->outerRect().y(), wide->outerRect().bottom() + 1 + 3);
  QCOMPARE(bottom->outerRect().height(), 20);
}

void TestQCPLayout::aGridSpanOverlapIsMisuse()
{
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  QVERIFY(layout->addElement(QCPGridCell { .row = 0, .column = 0, .columnSpan = 2 },
                             std::make_unique<QCPAxisRect>(mPlot)));
  QCOMPARE(gMisuses, 0);

  QVERIFY(!mPlot->add<QCPAxisRect>(QCPGridCell { .row = 0, .column = 1 }));
  QCOMPARE(gMisuses, 1);
  QVERIFY2(gLastMisuse == "that cell of the plot layout is taken", gLastMisuse.c_str());

  QVERIFY(!layout->addElement(QCPGridCell { .row = 0, .column = 1, .rowSpan = 2,
                                           .columnSpan = 2 },
                              std::make_unique<QCPAxisRect>(mPlot)));
  QCOMPARE(gMisuses, 2);
  QVERIFY2(gLastMisuse
               == "that cell of the layout is taken — the element handed in was deleted",
           gLastMisuse.c_str());

  auto other = mPlot->add<QCPAxisRect>(QCPGridCell { .row = 1, .column = 0 });
  QVERIFY(other);
  QVERIFY(!layout->addElement(QCPGridCell { .row = 0, .column = 1 }, other));
  QCOMPARE(gMisuses, 3);
  QVERIFY2(gLastMisuse == "that cell of the layout is taken", gLastMisuse.c_str());
  QCOMPARE(layout->element(1, 0).get(), other.get());

  QVERIFY(!layout->addElement(QCPGridCell { .row = 0, .column = 2, .rowSpan = 0 },
                              std::make_unique<QCPAxisRect>(mPlot)));
  QCOMPARE(gMisuses, 4);

  QVERIFY(!layout->addElement(QCPGridCell { .row = 0, .column = 2, .columnSpan = 0 }, other));
  QCOMPARE(gMisuses, 5);
  QCOMPARE(layout->element(1, 0).get(), other.get());
}

void TestQCPLayout::aGridSpanFollowsInsertedRowsAndColumns()
{
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  auto wide = layout->addElement(QCPGridCell { .row = 0, .column = 0, .rowSpan = 2,
                                               .columnSpan = 2 },
                                 std::make_unique<QCPAxisRect>(mPlot))
                  .as<QCPAxisRect>();
  QVERIFY(wide);

  layout->insertRow(0);
  QCPGridCell span = layout->span(wide);
  QCOMPARE(span.row, 1);
  QCOMPARE(span.rowSpan, 2);
  QCOMPARE(layout->rowCount(), 3);
  QVERIFY(layout->hasElement(1, 1));
  QVERIFY(layout->hasElement(2, 1));
  QVERIFY(!layout->hasElement(0, 0));

  layout->insertRow(2);
  span = layout->span(wide);
  QCOMPARE(span.row, 1);
  QCOMPARE(span.rowSpan, 3);
  QCOMPARE(layout->rowCount(), 4);
  for (int row = 1; row < 4; ++row)
  {
    QVERIFY(layout->hasElement(row, 0));
    QVERIFY(layout->hasElement(row, 1));
    QCOMPARE(layout->element(row, 1).get(), wide.get());
  }
  QCOMPARE(layout->elementAt(layout->rowColToIndex(1, 0)).get(), wide.get());
  QVERIFY(!layout->elementAt(layout->rowColToIndex(2, 0)));

  layout->clear();
  wide = layout->addElement(QCPGridCell { .row = 0, .column = 0, .rowSpan = 2,
                                         .columnSpan = 2 },
                            std::make_unique<QCPAxisRect>(mPlot))
             .as<QCPAxisRect>();
  QVERIFY(wide);
  layout->insertColumn(0);
  span = layout->span(wide);
  QCOMPARE(span.column, 1);
  QCOMPARE(span.columnSpan, 2);
  QCOMPARE(layout->columnCount(), 3);
  layout->insertColumn(2);
  span = layout->span(wide);
  QCOMPARE(span.column, 1);
  QCOMPARE(span.columnSpan, 3);
  QCOMPARE(layout->columnCount(), 4);
  for (int column = 1; column < 4; ++column)
  {
    QVERIFY(layout->hasElement(0, column));
    QVERIFY(layout->hasElement(1, column));
    QCOMPARE(layout->element(1, column).get(), wide.get());
  }
}

void TestQCPLayout::aGridSimplifyKeepsCoveredRows()
{
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  auto wide = layout->addElement(QCPGridCell { .row = 1, .column = 1, .rowSpan = 2,
                                               .columnSpan = 2 },
                                 std::make_unique<QCPAxisRect>(mPlot))
                  .as<QCPAxisRect>();
  QVERIFY(wide);
  QCOMPARE(layout->rowCount(), 3);
  QCOMPARE(layout->columnCount(), 3);
  QVERIFY(!layout->hasElement(0, 0));
  QVERIFY(!layout->hasElement(1, 0));
  QVERIFY(!layout->hasElement(0, 1));

  layout->simplify();
  QCOMPARE(layout->rowCount(), 2);
  QCOMPARE(layout->columnCount(), 2);
  QCPGridCell span = layout->span(wide);
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 0);
  QCOMPARE(span.rowSpan, 2);
  QCOMPARE(span.columnSpan, 2);
  for (int row = 0; row < 2; ++row)
    for (int column = 0; column < 2; ++column)
    {
      QVERIFY(layout->hasElement(row, column));
      QCOMPARE(layout->element(row, column).get(), wide.get());
    }
}

void TestQCPLayout::aGridFreeCellSkipsCoveredCells()
{
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  QVERIFY(layout->addElement(QCPGridCell { .row = 0, .column = 0, .columnSpan = 2 },
                             std::make_unique<QCPAxisRect>(mPlot)));
  auto next = layout->addElement(std::make_unique<QCPAxisRect>(mPlot)).as<QCPAxisRect>();
  QVERIFY(next);
  QCPGridCell span = layout->span(next);
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 2);
  QCOMPARE(span.rowSpan, 1);
  QCOMPARE(span.columnSpan, 1);

  layout->clear();
  layout->setWrap(2);
  QVERIFY(layout->addElement(QCPGridCell { .row = 0, .column = 0, .columnSpan = 2 },
                             std::make_unique<QCPAxisRect>(mPlot)));
  next = layout->addElement(std::make_unique<QCPAxisRect>(mPlot)).as<QCPAxisRect>();
  QVERIFY(next);
  span = layout->span(next);
  QCOMPARE(span.row, 1);
  QCOMPARE(span.column, 0);
  QCOMPARE(layout->rowCount(), 2);
}

void TestQCPLayout::aGridFillOrderReplacesSpansAndWrapKeepsCells()
{
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  layout->setWrap(3);
  auto wide = layout->addElement(QCPGridCell { .row = 0, .column = 0, .columnSpan = 2 },
                                 std::make_unique<QCPAxisRect>(mPlot))
                  .as<QCPAxisRect>();
  auto first = layout->addElement(QCPGridCell { .row = 0, .column = 2 },
                                  std::make_unique<QCPAxisRect>(mPlot))
                   .as<QCPAxisRect>();
  auto second = layout->addElement(QCPGridCell { .row = 0, .column = 3 },
                                   std::make_unique<QCPAxisRect>(mPlot))
                    .as<QCPAxisRect>();
  QVERIFY(wide && first && second);

  layout->setFillOrder(QCPLayoutGrid::foColumnsFirst, true);
  QCPGridCell span = layout->span(wide);
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 0);
  QCOMPARE(span.columnSpan, 2);
  span = layout->span(first);
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 2);
  span = layout->span(second);
  QCOMPARE(span.row, 1);
  QCOMPARE(span.column, 0);

  layout->setFillOrder(QCPLayoutGrid::foRowsFirst, true);
  span = layout->span(wide);
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 0);
  QCOMPARE(span.rowSpan, 1);
  QCOMPARE(span.columnSpan, 2);
  span = layout->span(first);
  QCOMPARE(span.row, 1);
  QCOMPARE(span.column, 0);
  span = layout->span(second);
  QCOMPARE(span.row, 2);
  QCOMPARE(span.column, 0);
  QCOMPARE(layout->rowCount(), 3);
  QCOMPARE(layout->columnCount(), 2);

  layout->clear();
  auto lone = layout->addElement(QCPGridCell { .row = 2, .column = 0 },
                                 std::make_unique<QCPAxisRect>(mPlot))
                  .as<QCPAxisRect>();
  QVERIFY(lone);
  layout->setWrap(5);
  span = layout->span(lone);
  QCOMPARE(span.row, 2);
  QCOMPARE(span.column, 0);
  QCOMPARE(layout->rowCount(), 3);
  QCOMPARE(layout->columnCount(), 1);
}

void TestQCPLayout::aGridFillOrderKeepsSizesAndStretchFactors()
{
  using namespace QCP::Literals;
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  layout->setWrap(2);
  for (int row = 0; row < 2; ++row)
    for (int column = 0; column < 2; ++column)
      QVERIFY(layout->addElement(QCPGridCell { row, column },
                                 std::make_unique<QCPAxisRect>(mPlot)));
  layout->setRowHeight(1, 40_px);
  layout->setColumnWidth(1, 80_px);
  layout->setRowStretchFactor(1, 2.0);
  layout->setColumnStretchFactor(1, 3.0);

  layout->setFillOrder(QCPLayoutGrid::foRowsFirst, true);

  QCOMPARE(layout->rowCount(), 2);
  QCOMPARE(layout->columnCount(), 2);
  QVERIFY(layout->rowHeight(1) == 40_px);
  QVERIFY(layout->columnWidth(1) == 80_px);
  QCOMPARE(layout->rowStretchFactors().at(1), 2.0);
  QCOMPARE(layout->columnStretchFactors().at(1), 3.0);
}

void TestQCPLayout::aGridFixedSizesWinOverElements()
{
  using namespace QCP::Literals;
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  layout->setRowSpacing(0_px);
  layout->setColumnSpacing(0_px);
  mPlot->setGeometry(50, 50, 300, 200);
  for (int row = 0; row < 2; ++row)
    for (int column = 0; column < 2; ++column)
    {
      auto rect = layout->addElement(QCPGridCell { row, column },
                                     std::make_unique<QCPAxisRect>(mPlot))
                      .as<QCPAxisRect>();
      QVERIFY(rect);
      rect->setAutoMargins(QCP::msNone);
      rect->setMargins(QMargins());
    }
  auto corner = layout->element(0, 0).as<QCPAxisRect>();
  corner->setMinimumSize(QSize(120, 100));

  QVERIFY(!layout->columnWidth(0).has_value());
  QVERIFY(!layout->rowHeight(0).has_value());
  layout->setColumnWidth(0, 80_px);
  layout->setRowHeight(0, 60_px);
  QVERIFY(layout->columnWidth(0) == 80_px);
  QVERIFY(layout->rowHeight(0) == 60_px);
  QCOMPARE(layout->minimumOuterSizeHint(), QSize(80 + 50, 60 + 50)); // the other column and row keep a rect's least size
  QVERIFY(!layout->columnWidth(2).has_value());
  QVERIFY(!layout->rowHeight(2).has_value());

  mPlot->replot();
  QCOMPARE(corner->outerRect().width(), 80);
  QCOMPARE(corner->outerRect().height(), 60);
  QCOMPARE(layout->element(0, 1)->outerRect().width(), 220);
  QCOMPARE(layout->element(0, 1)->outerRect().height(), 60);
  QCOMPARE(layout->element(1, 0)->outerRect().width(), 80);
  QCOMPARE(layout->element(1, 0)->outerRect().height(), 140);

  layout->setColumnWidth(0, std::nullopt);
  layout->setRowHeight(0, std::nullopt);
  QVERIFY(!layout->columnWidth(0).has_value());
  QVERIFY(!layout->rowHeight(0).has_value());
  QVERIFY(layout->minimumOuterSizeHint().width() >= 120);
  QVERIFY(layout->minimumOuterSizeHint().height() >= 100);

  layout->setColumnWidth(0, 80_px);
  layout->setColumnWidth(1, 40_px);
  layout->setRowHeight(0, 60_px);
  layout->setRowHeight(1, 30_px);
  QCOMPARE(layout->minimumOuterSizeHint(), QSize(120, 90));
  QCOMPARE(layout->maximumOuterSizeHint(), QSize(120, 90));
}

void TestQCPLayout::aGridTakeAndRemoveFreeTheirSpan()
{
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  auto wide = layout->addElement(QCPGridCell { .row = 0, .column = 0, .rowSpan = 2,
                                               .columnSpan = 2 },
                                 std::make_unique<QCPAxisRect>(mPlot))
                  .as<QCPAxisRect>();
  QVERIFY(wide);

  auto taken = layout->take(wide);
  QVERIFY(taken);
  for (int row = 0; row < 2; ++row)
    for (int column = 0; column < 2; ++column)
      QVERIFY(!layout->hasElement(row, column));

  QVERIFY(layout->addElement(QCPGridCell { .row = 0, .column = 0, .rowSpan = 2,
                                          .columnSpan = 2 },
                             std::move(taken)));
  wide = layout->element(0, 0).as<QCPAxisRect>();
  QVERIFY(wide);
  layout->remove(wide);
  for (int row = 0; row < 2; ++row)
    for (int column = 0; column < 2; ++column)
      QVERIFY(!layout->hasElement(row, column));
}

void TestQCPLayout::aGridSpanOfAnotherLayoutIsMisuse()
{
  QCPLayoutGrid* layout = mPlot->plotLayout();
  layout->clear();
  QCustomPlot otherPlot;
  const QCPHandle<QCPLayoutElement> foreign(otherPlot.axisRect());
  QCPGridCell span = layout->span(foreign);
  QCOMPARE(gMisuses, 1);
  QVERIFY2(gLastMisuse == "the element is not in this layout", gLastMisuse.c_str());
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 0);
  QCOMPARE(span.rowSpan, 1);
  QCOMPARE(span.columnSpan, 1);

  const QCPHandle<QCPLayoutElement> dead;
  span = layout->span(dead);
  QCOMPARE(gMisuses, 2);
  QCOMPARE(span.row, 0);
  QCOMPARE(span.column, 0);
  QCOMPARE(span.rowSpan, 1);
  QCOMPARE(span.columnSpan, 1);
}

void TestQCPLayout::anInsetEndsOnTheLastPixelOfItsBorder()
{
    mPlot->legend->setVisible(true);
    QCPLayoutInset* inset = mPlot->axisRect()->insetLayout().get();
    inset->setInsetAlignment(0, Qt::AlignRight | Qt::AlignBottom);
    mPlot->replot();
    QCOMPARE(mPlot->legend->outerRect().bottomRight(), inset->rect().bottomRight());
    inset->setInsetAlignment(0, Qt::AlignLeft | Qt::AlignTop);
    mPlot->replot();
    QCOMPARE(mPlot->legend->outerRect().topLeft(), inset->rect().topLeft());
}

void TestQCPLayout::alignmentGroupOnTheLeft()
{
  mPlot->setGeometry(50, 50, 500, 500);
  
  // setup 2x2 grid layout with 4 axes on each axisrect:
  QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::make_unique<QCPAxisRect>(mPlot)));
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::make_unique<QCPAxisRect>(mPlot)));
  QVERIFY(mPlot->plotLayout()->addElement(1, 1, std::make_unique<QCPAxisRect>(mPlot)));
  
  QCPAxisRect *ar0 = mPlot->axisRect(0);
  QCPAxisRect *ar2 = mPlot->axisRect(2);
  
  // remove axis tick labels so axisrect margin depends on simpler values for test:
  for (int i=0; i<4; ++i)
  {
    const QList<qcp::HandleFor<QCPAxis>> axes = mPlot->axisRect(i)->axes();
    for (int k=0; k<axes.size(); ++k)
      axes.at(k)->setTickLabels(false);
  }
  
  // test margin propagation when both margins are auto margin and no minimum margins are set:
  ar0->setMinimumMargins(QMargins(0, 0, 0, 0));
  ar2->setMinimumMargins(QMargins(0, 0, 0, 0));
  const auto leftGroup = QCPAlignmentGroup::create(
      { QCPHandle<QCPLayoutElement>(ar0), QCPHandle<QCPLayoutElement>(ar2) },
      QCP::msLeft);
  QVERIFY(leftGroup);
  QCOMPARE(ar0->alignmentGroup(QCP::msLeft), leftGroup);
  QCOMPARE(ar2->alignmentGroup(QCP::msLeft), leftGroup);
  
  ar0->axis(QCPAxis::atLeft)->setPadding(QCP::PixelLength { 10 });
  ar2->axis(QCPAxis::atLeft)->setPadding(QCP::PixelLength { 5 });
  mPlot->replot();
  QCOMPARE(ar0->margins().left(), 10);
  QCOMPARE(ar2->margins().left(), 10);
  ar2->axis(QCPAxis::atLeft)->setPadding(QCP::PixelLength { 11 });
  mPlot->replot();
  QCOMPARE(ar0->margins().left(), 11);
  QCOMPARE(ar2->margins().left(), 11);
  
  // test effect of minimum margin:
  ar0->setMinimumMargins(QMargins(12, 0, 0, 0));
  mPlot->replot();
  QCOMPARE(ar0->margins().left(), 12);
  QCOMPARE(ar2->margins().left(), 12);
  
  // disable auto margin on ar2:
  ar2->setAutoMargins(QCP::msNone);
  ar2->setMargins(QMargins(9, 0, 0, 0));
  mPlot->replot();
  QCOMPARE(ar0->margins().left(), 12);
  QCOMPARE(ar2->margins().left(), 9);
  // make sure it also doesn't affect ar0 now:
  ar2->setMargins(QMargins(13, 0, 0, 0));
  mPlot->replot();
  QCOMPARE(ar0->margins().left(), 12);
}


















// A colour scale does not compute its top and bottom margins: it used to report the last
// value a group gave it, so the group could grow but never shrink. A plot whose x
// tick labels are hidden kept the margin of its first layout under the data area.
void TestQCPLayout::alignmentGroupShrinksWithAColorScale()
{
  auto* scale = new QCPColorScale(mPlot);
  QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(scale)));
  QVERIFY(QCPAlignmentGroup::create(
      { mPlot->axisRect(), QCPHandle<QCPLayoutElement>(scale) }, QCP::msTop | QCP::msBottom));
  mPlot->xAxis->setLabel("time");
  mPlot->replot();
  const int withLabels = mPlot->axisRect()->margins().bottom();

  mPlot->xAxis->setTickLabels(false);
  mPlot->xAxis->setLabel("");
  mPlot->replot();
  QVERIFY2(mPlot->axisRect()->margins().bottom() < withLabels,
           qPrintable(QString("bottom margin %1, was %2 with labels")
                          .arg(mPlot->axisRect()->margins().bottom()).arg(withLabels)));
  QCOMPARE(scale->margins().bottom(), mPlot->axisRect()->margins().bottom());
  QCOMPARE(scale->margins().top(), mPlot->axisRect()->margins().top());
}

// take() hands the element over: it leaves the layout and the plot, and the caller owns it.
void TestQCPLayout::aTakenElementLeavesTheLayoutAndThePlot()
{
  auto* text = new QCPTextElement(mPlot);
  text->setText("taken");
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPTextElement>(text)));
  QCOMPARE(text->parent(), static_cast<QObject*>(mPlot->plotLayout().get()));
  QVERIFY(text->parentPlot());

  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(1);

  QCOMPARE(taken.get(), static_cast<QCPLayoutElement*>(text));
  QVERIFY(!taken->parent());
  QVERIFY(!taken->layout());
  QVERIFY(!taken->parentPlot());
  QVERIFY(!taken->layer());
  QVERIFY(!mPlot->plotLayout()->hasElement(1, 0));
  QCOMPARE(gMisuses, 0);
}

// The rect is given up by every list: the plottables and items drawn in it go with it, and the
// rect outlives the plot it left.
void TestQCPLayout::aTakenRectOutlivesThePlot()
{
  auto* rect = new QCPAxisRect(mPlot, true);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
  const QCPHandle<QCPGraph> graph = rect->add<QCPGraph>(std::vector<double> { 0.0, 1.0 },
                                                        std::vector<double> { 0.0, 1.0 });
  const QCPHandle<QCPItemText> item = rect->add<QCPItemText>();
  QVERIFY(graph && item);

  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(1);
  QVERIFY(taken);
  runDeferredDeletes(); // what the rect held leaves at once and is freed after the take
  QVERIFY2(!graph, "a plottable drawn in the rect goes with it");
  QVERIFY2(!item, "an item bound to the rect goes with it");

  delete mPlot;
  mPlot = nullptr;

  QVERIFY(!taken->parentPlot());
  QVERIFY(!taken->layer());
  taken.reset(); // its axes read no plot on the way out
  QCOMPARE(gMisuses, 0);
}

// An element added back to a layout of the same plot joins the plot again: its axes get their layers
// and their plot, and the rect draws.
void TestQCPLayout::aTakenRectGoesBackAndDraws()
{
  mPlot->resize(400, 300);
  auto* rect = new QCPAxisRect(mPlot, true);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(1);
  QVERIFY(taken);
  QCOMPARE(redPixels(mPlot->toPixmap()), 0);

  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::move(taken)));

  QCOMPARE(rect->parentPlot(), mPlot);
  QVERIFY(rect->layer());
  QCOMPARE(rect->xAxis()->parentPlot(), mPlot);
  QCOMPARE(rect->xAxis()->layer()->name(), QStringLiteral("axes"));
  QCPGrid* grid = rect->findChild<QCPGrid*>();
  QVERIFY(grid);
  QCOMPARE(grid->parentPlot(), mPlot);
  QCOMPARE(grid->layer()->name(), QStringLiteral("grid"));
  QCPGraph* graph = rect->add<QCPGraph>(std::vector<double> { 0.0, 0.2, 0.8, 1.0 },
                                        std::vector<double> { 0.0, 1.0, 0.0, 1.0 }).get();
  graph->setPen(QPen(Qt::red, 3));
  graph->rescaleAxes();
  mPlot->replot();
  QVERIFY2(!rect->outerRect().isEmpty(), "the layout gave the rect added back no geometry");
  QVERIFY2(redPixels(mPlot->toPixmap()) > 0, "the rect added back drew nothing");
  QCOMPARE(gMisuses, 0);
}

// A cell this layout does not have is misuse; an element of another layout is not taken, quietly.
void TestQCPLayout::aBadIndexIsMisuse()
{
  QVERIFY(!mPlot->plotLayout()->takeAt(-1));
  QVERIFY(!mPlot->plotLayout()->takeAt(7));
  QCOMPARE(gMisuses, 2);

  auto* other = new QCPAxisRect(mPlot, true);
  gMisuses = 0;
  QVERIFY(!mPlot->plotLayout()->take(QCPHandle<QCPLayoutElement>(other)));
  QCOMPARE(gMisuses, 0);
  delete other;
}

// An element that lives in another layout is refused: one misuse report, and neither layout changes.
void TestQCPLayout::anElementOfAnotherLayoutIsMisuse()
{
  QCPLayoutGrid* mainLayout = mPlot->plotLayout();
  QCPLayoutGrid* sub = new QCPLayoutGrid;
  QVERIFY(mainLayout->addElement(1, 0, std::unique_ptr<QCPLayoutGrid>(sub)));
  QCPAxisRect* rect = new QCPAxisRect(mPlot, true);
  QVERIFY(sub->addElement(0, 0, std::unique_ptr<QCPAxisRect>(rect)));
  const int mainCount = mainLayout->elementCount();
  gMisuses = 0;
  gLastMisuse.clear();
  mainLayout->remove(QCPHandle<QCPLayoutElement>(rect));
  QCOMPARE(gMisuses, 1);
  QCOMPARE(QString::fromStdString(gLastMisuse), QString("the element is not in this layout"));
  QCOMPARE(mainLayout->elementCount(), mainCount);
  QCOMPARE(sub->elementCount(), 1);
}

// A handle whose element is gone takes nothing: one misuse report and an empty pointer.
void TestQCPLayout::aDeadHandleIsMisuse()
{
  std::unique_ptr<QCPLayoutElement> taken
      = mPlot->plotLayout()->take(QCPHandle<QCPLayoutElement>());
  QVERIFY(!taken);
  QCOMPARE(gMisuses, 1);
}

// The shorthand handles name the default rect's axes: they are empty once that rect is taken.
void TestQCPLayout::aTakenDefaultRectEmptiesThePlotsAxisShorthands()
{
  QCPAxisRect* rect = mPlot->axisRect().get();
  QVERIFY(mPlot->xAxis && mPlot->yAxis && mPlot->xAxis2 && mPlot->yAxis2);

  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(0);

  QCOMPARE(taken.get(), static_cast<QCPLayoutElement*>(rect));
  QVERIFY(!mPlot->xAxis);
  QVERIFY(!mPlot->yAxis);
  QVERIFY(!mPlot->xAxis2);
  QVERIFY(!mPlot->yAxis2);
  taken.reset();
}

// A rect's title and its own colour scale belong to the rect, not to the plot: taking the rect
// takes them, and the plot's death leaves them to it.
void TestQCPLayout::aTakenRectKeepsItsTitleAndColourScale()
{
  auto* rect = new QCPAxisRect(mPlot, true);
  rect->setTitle(QStringLiteral("kept"));
  const QCPHandle<QCPColorScale> scale = rect->colorScale();
  QVERIFY(scale);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));

  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(1);
  QVERIFY(taken);
  QCOMPARE(rect->titleElement().get()->parent(), static_cast<QObject*>(rect));
  QCOMPARE(scale->parent(), static_cast<QObject*>(rect));

  delete mPlot;
  mPlot = nullptr;

  QVERIFY(rect->titleElement().get());
  QVERIFY(scale);
  taken.reset();
}

// A press on an axis whose rect leaves before the release does not click it.
void TestQCPLayout::aTakenAxisDoesNotClick()
{
  mPlot->resize(400, 300);
  mPlot->replot();
  QCPAxisRect* rect = mPlot->axisRect().get();
  int clicks = 0;
  connect(mPlot, &QCustomPlot::axisClick, this,
          [&clicks](const QCPHandle<QCPAxis>&, QCPAxis::SelectablePart, QMouseEvent*) { ++clicks; });
  const QPoint onAxis(rect->rect().center().x(), rect->rect().bottom());

  QTest::mousePress(mPlot, Qt::LeftButton, Qt::NoModifier, onAxis);
  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(0);
  QVERIFY(taken);
  QTest::mouseRelease(mPlot, Qt::LeftButton, Qt::NoModifier, onAxis);

  QCOMPARE(clicks, 0);
  taken.reset();
}

// An inset draws on its own layers, above its container's background: a taken inset that comes
// back builds them again.
void TestQCPLayout::aTakenInsetComesBackWithItsOwnLayers()
{
  QCPAxisRect* rect = mPlot->axisRect().get();
  QCPAxisRect* inset = rect->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.5, 0.5}).get();
  QVERIFY(inset);
  QVERIFY2(inset->layer()->name().startsWith(QStringLiteral("inset ")), "the inset made no layers");
  QVERIFY(inset->layer()->index() > rect->layer()->index());
  std::unique_ptr<QCPLayoutElement> taken
      = rect->insetLayout()->take(QCPHandle<QCPLayoutElement>(inset));
  QVERIFY(taken);
  QCOMPARE(taken.get(), static_cast<QCPLayoutElement*>(inset));
  QVERIFY(!inset->layer());

  QVERIFY(rect->insetLayout()->addElement(std::move(taken), QRectF(0.1, 0.1, 0.4, 0.4)));
  QVERIFY(inset->layout());
  QVERIFY(inset->layer());
  QVERIFY2(inset->layer()->name().startsWith(QStringLiteral("inset ")),
           "the inset came back on a plot layer");
  QVERIFY(inset->layer()->index() > rect->layer()->index());
  QVERIFY(inset->layer()->name().endsWith(QStringLiteral("back")));
  QVERIFY(inset->xAxis()->layer()->name().endsWith(QStringLiteral("axes")));
  QCPGrid* grid = inset->findChild<QCPGrid*>();
  QVERIFY(grid);
  QCOMPARE(grid->layer(), inset->layer());
}

// A rect taken from one plot joins another: the painter that measured it in the old plot reads the
// new one, and the old plot's death leaves nothing to it.
void TestQCPLayout::aTakenRectJoinsAnotherPlot()
{
  auto* other = new QCustomPlot;
  other->resize(300, 200);
  other->setSelectionTolerance(QCP::PixelLength { 3 });
  auto* rect = new QCPAxisRect(other, true);
  QVERIFY(other->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));

  mPlot->resize(400, 300);
  mPlot->setSelectionTolerance(QCP::PixelLength { 20 });
  std::unique_ptr<QCPLayoutElement> taken = other->plotLayout()->takeAt(1);
  QVERIFY(taken);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::move(taken)));

  QCOMPARE(rect->parentPlot(), mPlot);
  QCOMPARE(rect->xAxis()->parentPlot(), mPlot);
  QCPGraph* graph = rect->add<QCPGraph>(std::vector<double> { 0.0, 1.0 },
                                        std::vector<double> { 0.0, 1.0 }).get();
  graph->setPen(QPen(Qt::red, 3));
  graph->rescaleAxes();
  mPlot->replot();
  QVERIFY2(redPixels(mPlot->toPixmap()) > 0, "the rect that joined did not draw");
  // The band the painter measures around the axis is this plot's tolerance, not the one it was
  // built with.
  const QPointF belowAxis(rect->rect().center().x(), rect->rect().bottom() + 12);
  QVERIFY2(rect->xAxis()->selectTest(belowAxis, false) >= 0,
           "the axis kept the tolerance, and the plot, it was built in");

  delete other;
  other = nullptr;
  mPlot->replot();
  QVERIFY2(redPixels(mPlot->toPixmap()) > 0, "the rect stopped drawing when its old plot died");
}

// An inset holding an inset comes back with the inner one still above it: a parent places its stack
// before its children place theirs above it.
void TestQCPLayout::aTakenInsetKeepsItsInnerInsetAbove()
{
  QCPAxisRect* rect = mPlot->axisRect().get();
  QCPAxisRect* outer = rect->addInset(QCP::AxisRatio{0.05, 0.05}, QCP::AxisRatio{0.9500000000000001, 0.9500000000000001}).get();
  QCPAxisRect* inner = outer->addInset(QCP::AxisRatio{0.3, 0.3}, QCP::AxisRatio{0.7, 0.7}).get();
  QVERIFY2(inner->layer()->index() > outer->layer()->index(),
           "the inner inset started under the inset that holds it");

  std::unique_ptr<QCPLayoutElement> taken
      = rect->insetLayout()->take(QCPHandle<QCPLayoutElement>(outer));
  QVERIFY(taken);
  QVERIFY(rect->insetLayout()->addElement(std::move(taken), QRectF(0.05, 0.05, 0.9, 0.9)));

  QVERIFY2(outer->layer()->name().startsWith(QStringLiteral("inset ")),
           "the inset came back on a plot layer");
  QVERIFY2(inner->layer()->name().startsWith(QStringLiteral("inset ")),
           "the inner inset came back on a plot layer");
  QVERIFY2(inner->layer()->index() > outer->layer()->index(),
           "the inner inset draws under the inset that holds it");
  QCOMPARE(gMisuses, 0);
}

// The same stack survives a move to another plot: the rect places its insets' layers against the
// plot it joins, and the plot it left dies without them.
void TestQCPLayout::aTakenRectKeepsItsInsetStackInAnotherPlot()
{
  auto* other = new QCustomPlot;
  auto* rect = new QCPAxisRect(mPlot, true);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
  QCPAxisRect* outer = rect->addInset(QCP::AxisRatio{0.05, 0.05}, QCP::AxisRatio{0.9500000000000001, 0.9500000000000001}).get();
  QCPAxisRect* inner = outer->addInset(QCP::AxisRatio{0.3, 0.3}, QCP::AxisRatio{0.7, 0.7}).get();

  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(1);
  QVERIFY(taken);
  QVERIFY(other->plotLayout()->addElement(1, 0, std::move(taken)));
  other->resize(300, 200);

  QCOMPARE(outer->parentPlot(), static_cast<QCustomPlot*>(other));
  QVERIFY2(outer->layer()->name().startsWith(QStringLiteral("inset ")),
           "the inset drew on a plot layer in the plot it joined");
  QVERIFY2(inner->layer()->index() > outer->layer()->index(),
           "the inner inset draws under the inset that holds it");

  delete mPlot;
  mPlot = nullptr;
  other->replot();
  delete other;
  QCOMPARE(gMisuses, 0);
}

// The bar of a colour scale belongs to the scale: it survives the plot the scale was made in, and it
// joins the next plot the scale's rect goes to.
void TestQCPLayout::aTakenRectKeepsTheBarOfItsColorScale()
{
  mPlot->resize(400, 300);
  auto* other = new QCustomPlot;
  auto* rect = new QCPAxisRect(mPlot, true);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
  const QCPHandle<QCPColorScale> scale = rect->colorScale();
  QVERIFY(scale);

  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(1);
  QVERIFY(taken);
  QVERIFY(other->plotLayout()->addElement(1, 0, std::move(taken)));
  other->resize(300, 200);

  delete mPlot;
  mPlot = nullptr;

  QVERIFY2(scale->axis(), "the scale lost its bar with the plot it left");
  QCOMPARE(scale->axis()->parentPlot(), static_cast<QCustomPlot*>(other));
  QCOMPARE(scale->axis()->layer()->parentPlot(), static_cast<QCustomPlot*>(other));
  other->replot();
  delete other;
  QCOMPARE(gMisuses, 0);
}

// A scale taken out of a layout on its own keeps its bar the same way.
void TestQCPLayout::aTakenColorScaleKeepsItsBar()
{
  const QCPHandle<QCPColorScale> scale = mPlot->add<QCPColorScale>(0, 1);
  QVERIFY(scale);
  QVERIFY(scale->axis());

  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(1);
  QCOMPARE(taken.get(), static_cast<QCPLayoutElement*>(scale.get()));
  delete mPlot;
  mPlot = nullptr;

  QVERIFY2(scale->axis(), "the scale lost its bar with the plot it left");
  QVERIFY(!scale->axis()->parentPlot());
  taken.reset();
  QCOMPARE(gMisuses, 0);
}

// A layout no plot owns collapses its empty cells on clear() as it always did: the tidy-up needs
// no plot, and only a plot a slot deleted is skipped.
void TestQCPLayout::aPlotlessGridCollapsesOnClear()
{
    auto grid = std::make_unique<QCPLayoutGrid>();
    QVERIFY(grid->addElement(0, 0, std::unique_ptr<QCPLayoutElement>(
                                       new QCPTextElement(nullptr, QStringLiteral("a")))));
    QVERIFY(grid->addElement(0, 1, std::unique_ptr<QCPLayoutElement>(
                                       new QCPTextElement(nullptr, QStringLiteral("b")))));
    QCOMPARE(grid->rowCount(), 1);
    QCOMPARE(grid->columnCount(), 2);

    grid->clear();
    QCOMPARE(grid->elementCount(), 0);
    QCOMPARE(grid->rowCount(), 0);
    QCOMPARE(grid->columnCount(), 0);
}

// A layout with no plot of its own adopts the rect without asking any plot for layers: the join
// happens when the layout itself joins a plot, and the inset keeps its own stack above the rect.
void TestQCPLayout::aRectWithAnInsetJoinsAPlotlessGrid()
{
  auto* rect = new QCPAxisRect(mPlot, true);
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
  QCPAxisRect* inset = rect->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.5, 0.5}).get();
  QVERIFY2(inset->layer()->name().startsWith(QStringLiteral("inset ")),
           "the inset started without its own layers");

  std::unique_ptr<QCPLayoutElement> taken = mPlot->plotLayout()->takeAt(1);
  QVERIFY(taken);
  QVERIFY(!inset->layer());

  auto sub = std::make_unique<QCPLayoutGrid>(); // no plot of its own
  gMisuses = 0;
  QVERIFY(sub->addElement(0, 0, std::move(taken)));
  QCOMPARE(gMisuses, 0);
  QVERIFY(!rect->parentPlot());

  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::move(sub)));
  QCOMPARE(rect->parentPlot(), mPlot);
  QVERIFY2(rect->layer(), "the rect joined the plot with no layer");
  QVERIFY2(inset->layer() && inset->layer()->name().startsWith(QStringLiteral("inset ")),
           "the inset lost its own layers on the way");
  QVERIFY2(inset->layer()->index() > rect->layer()->index(),
           "the inset draws under the rect it sits in");
  QCOMPARE(gMisuses, 0);
}

// The name its layers would take is already in the plot: the inset comes back on the plot's layers
// instead of nowhere, and the refusal is reported once.
void TestQCPLayout::anInsetWhoseLayerNamesAreTakenFallsBackToThePlotLayers()
{
  auto* rect = mPlot->axisRect().get();
  QCPAxisRect* inset = rect->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.5, 0.5}).get();
  const QString ownName = inset->layer()->name();
  QVERIFY(ownName.startsWith(QStringLiteral("inset ")));

  std::unique_ptr<QCPLayoutElement> taken
      = rect->insetLayout()->take(QCPHandle<QCPLayoutElement>(inset));
  QVERIFY(taken);
  const QStringList parts = ownName.split(QLatin1Char(' '));
  QVERIFY(mPlot->addLayer(QStringLiteral("inset %1 back").arg(parts.value(1).toInt() + 1)));

  gMisuses = 0;
  QVERIFY(rect->insetLayout()->addElement(std::move(taken), QRectF(0.1, 0.1, 0.4, 0.4)));

  QCOMPARE(gMisuses, 1);
  QCOMPARE(inset->axis(QCPAxis::atBottom)->layer()->name(), QStringLiteral("axes"));
  mPlot->replot();
}

// A legend holds rows and nothing else: anything else is refused with one misuse report, and the
// legend is left as it was. What clearItems() relies on when it clears every cell.
void TestQCPLayout::aLegendTakesNothingButItsRows()
{
  auto holder = std::make_unique<QCPLayoutGrid>();
  auto legend = std::make_unique<QCPLegend>();
  QCPLegend* const raw = legend.get();
  QVERIFY(holder->addElement(0, 0, std::move(legend)));
  QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::move(holder)));
  QCOMPARE(raw->itemCount(), 0);

  gMisuses = 0;
  QVERIFY2(!raw->addElement(0, 0, std::make_unique<QCPTextElement>(mPlot, QStringLiteral("no"))),
           "a legend took an element that is not a row");
  QCOMPARE(gMisuses, 1);
  QVERIFY2(gLastMisuse.find("does not take that element") != std::string::npos,
           gLastMisuse.c_str());
  QVERIFY2(gLastMisuse.find("the element handed in was deleted") != std::string::npos,
           gLastMisuse.c_str());
  QCOMPARE(raw->itemCount(), 0);
  QCOMPARE(raw->elementCount(), 0);
  QVERIFY2(raw->layer(), "the legend left the plot over the refusal");
  QVERIFY2(raw->parentPlot(), "the legend lost its plot over the refusal");

  // The move form asks the same question: an element this plot already owns is refused, and stays
  // where it was.
  auto moving = std::make_unique<QCPTextElement>(mPlot, QStringLiteral("mine"));
  QCPTextElement* const text = moving.get();
  QVERIFY(mPlot->plotLayout()->addElement(2, 0, std::move(moving)));
  gMisuses = 0;
  QVERIFY2(!raw->addElement(0, 0, QCPHandle<QCPLayoutElement>(text)),
           "a legend took an element that is not a row, by move");
  QCOMPARE(gMisuses, 1);
  QCOMPARE(raw->elementCount(), 0);
  QCOMPARE(text->layout().get(), static_cast<QCPLayout*>(mPlot->plotLayout()));
  QCOMPARE(mPlot->plotLayout()->element(2, 0).get(), static_cast<QCPLayoutElement*>(text));
}

// Moving a selected legend row into an inset runs the legend's selection slot while the move is half
// done: the release that takes the row out of the legend is what tells it. A slot that deletes the
// plot must not leave the move writing into a freed inset.
void TestQCPLayout::anInsetMoveWhoseSlotDeletesThePlotIsSafe()
{
  const QList<bool> byRect { false, true };
  for (bool byRect : byRect)
  {
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCustomPlot *const plot = ownedPlot.get();
    QVERIFY(plot->addGraph());
    plot->legend->setVisible(true);
    plot->legend->setSelectableParts(QCPLegend::spItems);
    QCPLegendItem *const row = plot->legend->item(0);
    QVERIFY(row);
    row->setSelected(true);
    QVERIFY(plot->legend->selectedParts().testFlag(QCPLegend::spItems));

    bool deleted = false;
    QObject::connect(plot->legend.get(), &QCPLegend::selectionChanged, plot, [&deleted, &ownedPlot] {
      deleted = true;
      ownedPlot.reset();
    }, Qt::SingleShotConnection);

    QCPLayoutInset *const inset = plot->axisRect()->insetLayout();
    const QCPHandle<QCPLayoutElement> moved(row);
    if (byRect)
      QVERIFY(!inset->addElement(moved, QRectF(0.1, 0.1, 0.3, 0.3)).get());
    else
      QVERIFY(!inset->addElement(moved, Qt::AlignLeft | Qt::AlignTop).get());
    QVERIFY2(deleted, "the row's unlisting never reached the selection slot");
    QVERIFY2(!ownedPlot, "the plot outlived the slot that deleted it");
  }
}

// One matrix for every door an element goes through: a selected legend row is released, and the
// slot that runs on the release (or on the destination's own emission, see the trigger column)
// deletes the source layout, the destination, the plot, the row, or moves the released row into a
// third layout. However the door opens and whatever it reads afterwards, the row ends up owned by
// exactly one layout or freed exactly once: the exact count is what pins a leak and a double free.
void TestQCPLayout::aSlotThatDeletesDuringALayoutHandOverIsSafe_data()
{
  QTest::addColumn<QString>("door");
  QTest::addColumn<bool>("sourcePlotted");
  QTest::addColumn<bool>("destinationPlotted");
  QTest::addColumn<QString>("victim");
  QTest::addColumn<QString>("trigger");

  const auto row = [](const char *door, bool sourcePlotted, bool destinationPlotted,
                      const char *victim, const char *trigger = "selection") {
    const QString name = QStringLiteral("%1/%2/%3/%4/%5")
                             .arg(QString::fromLatin1(door),
                                  sourcePlotted ? QStringLiteral("plotted")
                                                : QStringLiteral("plotless"),
                                  destinationPlotted ? QStringLiteral("plotted")
                                                     : QStringLiteral("plotless"),
                                  QString::fromLatin1(victim),
                                  QString::fromLatin1(trigger));
    QTest::newRow(qPrintable(name)) << QString::fromLatin1(door) << sourcePlotted
                                    << destinationPlotted << QString::fromLatin1(victim)
                                    << QString::fromLatin1(trigger);
  };

  row("grid-add", false, true, "source");
  row("grid-add", false, true, "plot");
  row("grid-add", false, false, "destination");
  row("grid-add", true, true, "adopt");
  row("grid-add", true, true, "source");
  row("grid-move", true, true, "source");
  row("grid-move", true, true, "plot");
  row("inset-add", false, true, "source");
  row("inset-add-rect", false, false, "destination");
  row("inset-move", true, true, "plot");
  row("inset-move", true, true, "adopt");
  row("inset-move-rect", true, true, "destination");
  row("remove-at", false, false, "source");
  row("remove-at", true, false, "plot");
  row("remove", false, false, "source");
  row("take", false, false, "source");
  row("take", true, false, "plot");
  row("clear", false, false, "source");
  row("clear", true, false, "plot");

  // No row inserts a plotted element into a layout that has no plot: the door refuses it with one
  // misuse (see aPlottedElementIsRefusedByAPlotlessLayout) before any scope of its own opens. A
  // handle door leaves the element where it is, so no release runs. A unique_ptr door deletes the
  // row, so its release does run: the caller wrapped a row its legend still owns, and a slot on
  // that plain delete is the teardown matrix's case, not a hand-over. The handle doors refuse a
  // plotless destination earlier still (isThisPlotsElement), so a grid-add-next row with one cannot
  // be asked for; grid-move-next below covers the handle that move builds, in the plot both objects
  // share.

  // The slot deletes the row itself; a plotless source leaves it unparented, so nothing else frees
  // it and the insertion's own writes must not run after it.
  row("grid-add", false, false, "element");
  row("inset-add", false, false, "element");

  // The grid move through the next free cell returns a handle built inside its scope (C2).
  row("grid-move-next", true, true, "plot");

  // The slot moves the released row into a third layout of the same plot while the door still
  // writes it.
  row("grid-add", false, true, "adopt");
  row("inset-add", false, true, "adopt");

  row("legend-addItem", false, false, "plot");

  // A second trigger family: the slot sits on the destination's own emission, not on the release.
  row("inset-add", false, true, "plot", "layer");
  row("grid-add", false, true, "plot", "stretch");

  // A third: the door itself runs from a slot of the plot's flush, so the insertion's own scope is
  // the first one open under an emission that is already being delivered.
  row("grid-add", false, true, "plot", "flushed");
  row("inset-add", false, true, "plot", "flushed");
}

void TestQCPLayout::aSlotThatDeletesDuringALayoutHandOverIsSafe()
{
  QFETCH(QString, door);
  QFETCH(bool, sourcePlotted);
  QFETCH(bool, destinationPlotted);
  QFETCH(QString, victim);
  QFETCH(QString, trigger);

  auto ownedPlot = std::make_unique<QCustomPlot>();
  QCustomPlot *const plot = ownedPlot.get();
  QVERIFY(plot->addGraph());
  QVERIFY(plot->addGraph());
  QCPGraph *const graph = plot->graph(0);
  QCPGraph *const other = plot->graph(1);
  const bool insetDoor = door.startsWith(QStringLiteral("inset"));
  const bool legendDoor = door == QStringLiteral("legend-addItem");
  const bool removalDoor = door == QStringLiteral("remove-at") || door == QStringLiteral("remove")
      || door == QStringLiteral("take") || door == QStringLiteral("clear");

  auto plotlessLegend = std::make_unique<QCPLegend>();
  QCPLegend *source = plotlessLegend.get();
  if (sourcePlotted)
  {
    auto legend = std::make_unique<QCPLegend>();
    source = legend.get();
    QVERIFY(plot->axisRect()->insetLayout()->addElement(std::move(legend),
                                                        Qt::AlignLeft | Qt::AlignTop));
  }
  QVERIFY(source);

  // The row that moves, and a second one, so a removal has something to keep.
  auto item = std::make_unique<QCPPlottableLegendItem>(source, graph);
  QCPLegendItem *const row = item.get();
  QVERIFY(source->addItem(std::move(item)));
  QVERIFY(source->addItem(std::make_unique<QCPPlottableLegendItem>(source, other)));
  row->setSelected(true);
  QVERIFY(source->selectedParts().testFlag(QCPLegend::spItems));

  auto plotlessGrid = std::make_unique<QCPLayoutGrid>();
  auto plotlessInset = std::make_unique<QCPLayoutInset>();
  auto plotlessDestinationLegend = std::make_unique<QCPLegend>();
  // The third layout the slot moves the row into belongs to the plot: a layout with no plot refuses
  // a plotted row, so the adopt scenario needs a home the plot allows.
  auto thirdHolder = std::make_unique<QCPLayoutGrid>();
  QCPLayoutGrid *const third = thirdHolder.get();
  QVERIFY(plot->plotLayout()->addElement(2, 0, std::move(thirdHolder)));
  QCPLayout *destination = nullptr;
  if (legendDoor)
  {
    if (destinationPlotted)
    {
      auto legend = std::make_unique<QCPLegend>();
      destination = legend.get();
      QVERIFY(plot->axisRect()->insetLayout()->addElement(std::move(legend),
                                                          Qt::AlignRight | Qt::AlignTop));
    }
    else
      destination = plotlessDestinationLegend.get();
  }
  else if (insetDoor)
  {
    if (destinationPlotted)
    {
      auto inset = std::make_unique<QCPLayoutInset>();
      destination = inset.get();
      QVERIFY(plot->plotLayout()->addElement(1, 0, std::move(inset)));
    }
    else
      destination = plotlessInset.get();
  }
  else
  {
    if (destinationPlotted)
    {
      auto grid = std::make_unique<QCPLayoutGrid>();
      destination = grid.get();
      QVERIFY(plot->plotLayout()->addElement(1, 0, std::move(grid)));
    }
    else
      destination = plotlessGrid.get();
  }

  int destroyed = 0;
  QObject::connect(row, &QObject::destroyed, [&destroyed] { ++destroyed; });

  const auto lists = [row](const QCPLayout *const layout) {
    for (int index = 0; layout && index < layout->elementCount(); ++index)
      if (layout->elementAt(index).object() == static_cast<const QObject *>(row))
        return true;
    return false;
  };

  bool ran = false;
  bool placedWhenTheSlotRan = false;
  const auto deleteWhatTheSlotNames = [&, this]
  {
    ran = true;
    // The next-free-cell move builds its handle inside its own scope (C2): did the slot run before
    // or after the row reached its cell?
    if (door == QStringLiteral("grid-move-next"))
      placedWhenTheSlotRan = lists(destination);
    if (victim == QStringLiteral("source"))
    {
      if (sourcePlotted)
        delete source;
      else
        delete plotlessLegend.release();
    }
    else if (victim == QStringLiteral("destination"))
    {
      if (destinationPlotted)
        delete destination;
      else if (legendDoor)
        delete plotlessDestinationLegend.release();
      else if (insetDoor)
        delete plotlessInset.release();
      else
        delete plotlessGrid.release();
    }
    else if (victim == QStringLiteral("plot"))
      ownedPlot.reset();
    else if (victim == QStringLiteral("element"))
      delete row;
    else if (victim == QStringLiteral("adopt"))
      third->addElement(0, 0, std::unique_ptr<QCPLayoutElement>(row));
    else
      QVERIFY(false); // a victim the data has not named
  };

  if (trigger == QStringLiteral("selection") || trigger == QStringLiteral("flushed"))
    QObject::connect(source, &QCPLegend::selectionChanged, plot, deleteWhatTheSlotNames,
                     Qt::SingleShotConnection);
  else if (trigger == QStringLiteral("stretch"))
    QObject::connect(static_cast<QCPLayoutGrid *>(destination),
                     &QCPLayoutGrid::rowStretchFactorsChanged, plot, deleteWhatTheSlotNames,
                     Qt::SingleShotConnection);
  else if (trigger == QStringLiteral("layer"))
    QObject::connect(row, &QCPLayerable::layerChanged, plot, deleteWhatTheSlotNames,
                     Qt::SingleShotConnection);
  else
    QVERIFY(false); // a trigger the data has not named

  // The door: "handedOver" says it gave the row a new home (or gave it back), which every insertion
  // path can do only while the destination survived; the removal paths always take it out.
  // What the door handed back, asked once the flush has run: a door that placed the row names it.
  QCPHandle<QCPLayoutElement> handed;
  bool removed = false;
  bool unknownDoor = false;
  std::unique_ptr<QCPLayoutElement> taken;
  const QPointer<QCPLegend> sourceGuard(source);
  const QPointer<QCPLayout> destinationGuard(destination);
  const QPointer<QCPLayout> thirdGuard(third);
  const auto openDoor = [&]
  {
    if (door == QStringLiteral("grid-add"))
      handed = static_cast<QCPLayoutGrid *>(destination)
                   ->addElement(0, 0, std::unique_ptr<QCPLayoutElement>(row));
    else if (door == QStringLiteral("grid-add-next"))
      handed = static_cast<QCPLayoutGrid *>(destination)
                   ->addElement(QCPHandle<QCPLayoutElement>(row));
    else if (door == QStringLiteral("grid-move"))
      handed = static_cast<QCPLayoutGrid *>(destination)
                   ->addElement(1, 1, QCPHandle<QCPLayoutElement>(row));
    else if (door == QStringLiteral("grid-move-next"))
      handed = static_cast<QCPLayoutGrid *>(destination)
                   ->addElement(QCPHandle<QCPLayoutElement>(row));
    else if (door == QStringLiteral("inset-add"))
      handed = static_cast<QCPLayoutInset *>(destination)
                   ->addElement(std::unique_ptr<QCPLayoutElement>(row), Qt::AlignLeft);
    else if (door == QStringLiteral("inset-add-rect"))
      handed = static_cast<QCPLayoutInset *>(destination)
                   ->addElement(std::unique_ptr<QCPLayoutElement>(row), QRectF(0.1, 0.1, 0.3, 0.3));
    else if (door == QStringLiteral("inset-move"))
      handed = static_cast<QCPLayoutInset *>(destination)
                   ->addElement(QCPHandle<QCPLayoutElement>(row), Qt::AlignLeft);
    else if (door == QStringLiteral("inset-move-rect"))
      handed = static_cast<QCPLayoutInset *>(destination)
                   ->addElement(QCPHandle<QCPLayoutElement>(row), QRectF(0.1, 0.1, 0.3, 0.3));
    else if (door == QStringLiteral("legend-addItem"))
      handed = static_cast<QCPLegend *>(destination)
                   ->addItem(std::unique_ptr<QCPLegendItem>(row));
    else if (door == QStringLiteral("remove-at"))
    {
      source->removeItem(0);
      removed = !sourceGuard || !sourceGuard->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph));
    }
    else if (door == QStringLiteral("remove"))
    {
      source->removeItem(QCPHandle<QCPLegendItem>(row));
      removed = !sourceGuard || row->layout().object() != static_cast<QCPLayout *>(sourceGuard.data());
    }
    else if (door == QStringLiteral("take"))
    {
      taken = source->take(QCPHandle<QCPLayoutElement>(row));
      handed = QCPHandle<QCPLayoutElement>(taken.get());
    }
    else if (door == QStringLiteral("clear"))
    {
      source->clearItems();
      removed = !sourceGuard || sourceGuard->itemCount() == 0;
    }
    else
      unknownDoor = true;
  };

  if (trigger == QStringLiteral("flushed"))
  {
    // From inside a slot of the plot's own flush: the door opens the first scope under it.
    graph->setData({0.0, 1.0}, {0.0, 1.0});
    QObject::connect(graph, &QCPPlottable::selectionChanged, plot, openDoor,
                     Qt::SingleShotConnection);
    const QCPEmissionScope scope; // the flush the door runs in
    graph->setSelection(QCPDataSelection(QCPDataRange(0, 1)));
  }
  else
    openDoor();
  QVERIFY2(!unknownDoor, "a door the data has not named");

  QVERIFY2(ran, "the row's release never reached the slot");
  // The next-free-cell move returned its handle, and whatever the slot read, it read a row whose
  // destination already listed it: neither a freed row nor one still on its way.
  if (door == QStringLiteral("grid-move-next"))
    QVERIFY2(placedWhenTheSlotRan, "the slot ran before the moved row reached its cell");
  if (door == QStringLiteral("remove-at") || door == QStringLiteral("remove")
      || door == QStringLiteral("clear"))
    QVERIFY2(removed, "the removal did not take the row out of the legend it named");
  const bool handedToTheTest = bool(taken);
  if (taken)
    taken.reset();
  runDeferredDeletes();
  runDeferredDeletes();

  // What the door gave back: a row the flush left alive is still named by the handle it returned,
  // and one the flush freed is not; a removal path hands nothing back.
  QCOMPARE(bool(handed), destroyed == 0);

  QCOMPARE(gMisuses, 0);
  QVERIFY2(destroyed <= 1, "the row was freed twice");
  // One home or one free, never neither: what the slot doomed is freed exactly once, and what the
  // slot left alive (a plotless owner outlived its plot, a moved row outlived its source) survived.
  // A legend item leaves its legend when its plottable dies, wherever that legend lives: the plot's
  // death takes the plottable, and the row with it, even in a plotless destination.
  const bool expectedFreed = handedToTheTest || removalDoor || victim == QStringLiteral("element")
      || victim == QStringLiteral("destination")
      || (victim == QStringLiteral("plot") && (destinationPlotted || legendDoor));
  QCOMPARE(destroyed, expectedFreed ? 1 : 0);
  if (destroyed)
    return; // its owner freed it; the row may not be read any more

  const QCPHandle<QCPLayout> owner = row->layout();
  QVERIFY2(owner, "the row survived in no layout");
  QCPLayout *const expected = victim == QStringLiteral("adopt") ? thirdGuard.data()
                                                                : destinationGuard.data();
  QVERIFY2(expected && lists(expected),
           "the row survived outside the layout the door placed it in");
  QCOMPARE(owner.object(), static_cast<QObject *>(expected));
  // A removal door hands nothing back, so only an insertion's handle is asked here.
  if (!removalDoor)
    QCOMPARE(handed.object(), static_cast<QObject *>(row));
  // The plot the row names is the one its home has: a row in a plotless layout names none.
  QCOMPARE(row->parentPlot().object(), expected->parentPlot().object());
  int listings = 0;
  const QCPLayout *const layouts[] = {sourceGuard.data(), destinationGuard.data(), thirdGuard.data()};
  for (const QCPLayout *const layout : layouts)
    if (lists(layout))
      ++listings;
  QCOMPARE(listings, 1);
}

// A layout that has no plot of its own refuses an element that still belongs to one: one misuse,
// and the element stays in its layout and in its plot. Every insertion door passes the same check,
// so a grid, an inset and a legend all answer the same thing.
void TestQCPLayout::aPlottedElementIsRefusedByAPlotlessLayout_data()
{
  QTest::addColumn<QString>("element");
  QTest::newRow("axis rect") << QStringLiteral("axis rect");
  QTest::newRow("legend row") << QStringLiteral("legend row");
  QTest::newRow("legend") << QStringLiteral("legend");
}

void TestQCPLayout::aPlottedElementIsRefusedByAPlotlessLayout()
{
  QFETCH(QString, element);

  auto ownedPlot = std::make_unique<QCustomPlot>();
  QCustomPlot *const plot = ownedPlot.get();
  QVERIFY(plot->addGraph());

  QCPLayoutElement *refused = nullptr;
  QCPLayout *source = nullptr;
  if (element == QStringLiteral("axis rect"))
  {
    auto* rect = new QCPAxisRect(plot, true);
    refused = rect;
    QVERIFY(plot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
    QVERIFY(rect->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.5, 0.5}));
    source = plot->plotLayout();
  }
  else if (element == QStringLiteral("legend"))
  {
    refused = plot->legend.get();
    QVERIFY(refused);
    source = plot->axisRect()->insetLayout().get();
  }
  else
  {
    auto legend = std::make_unique<QCPLegend>();
    QCPLegend *const owner = legend.get();
    QVERIFY(plot->axisRect()->insetLayout()->addElement(std::move(legend),
                                                        Qt::AlignLeft | Qt::AlignTop));
    auto item = std::make_unique<QCPPlottableLegendItem>(owner, plot->graph(0));
    refused = item.get();
    QVERIFY(owner->addItem(std::move(item)));
    source = owner;
  }
  QVERIFY(refused->parentPlot());

  // Handed as a handle, so the refusal leaves it exactly where it was.
  auto grid = std::make_unique<QCPLayoutGrid>();
  auto inset = std::make_unique<QCPLayoutInset>();
  auto legend = std::make_unique<QCPLegend>();
  gMisuses = 0;
  QVERIFY(!grid->addElement(QCPHandle<QCPLayoutElement>(refused)).get());
  QVERIFY(!inset->addElement(QCPHandle<QCPLayoutElement>(refused), Qt::AlignCenter).get());
  QVERIFY(!inset->addElement(QCPHandle<QCPLayoutElement>(refused), QRectF(0.1, 0.1, 0.3, 0.3))
               .get());
  QCOMPARE(gMisuses, 3);
  QVERIFY2(grid->elementCount() == 0 && inset->elementCount() == 0,
           "a plotless layout took a plotted element");
  QCOMPARE(refused->parentPlot().object(), static_cast<QObject *>(plot));
  QCOMPARE(refused->layout().object(), static_cast<QObject *>(source));
  if (element == QStringLiteral("legend row"))
    QCOMPARE(static_cast<QCPLegend *>(source)->itemCount(), 1); // still the row it held
  if (element == QStringLiteral("legend"))
    QCOMPARE(plot->legend.get(), static_cast<QCPLegend *>(refused)); // still the plot's own

  // The legend door: addItem takes a unique_ptr only, so a refused row is deleted, and the plot-less
  // legend takes nothing.
  {
    auto item = std::make_unique<QCPPlottableLegendItem>(plot->legend.get(), plot->graph(0));
    const QPointer<QCPLegendItem> refusedItem(item.get());
    QVERIFY2(!legend->addItem(std::move(item)), "a plot-less legend took a plotted row");
    QCOMPARE(gMisuses, 4);
    // The plot-less refusal, and what the door then does with the pointer: both said.
    QVERIFY2(gLastMisuse.find("a layout with no plot") != std::string::npos,
             gLastMisuse.c_str());
    QVERIFY2(gLastMisuse.find("the element handed in was deleted") != std::string::npos,
             gLastMisuse.c_str());
    QVERIFY2(refusedItem.isNull(), "the refused row was not deleted");
    QCOMPARE(legend->itemCount(), 0);
  }

  // A unique_ptr handed to a refusing door is freed as it returns, as every other refusal of that
  // form does: the caller owns the pointer, so only a fresh element can be handed in.
  int destroyed = 0;
  auto fresh = std::make_unique<QCPAxisRect>(plot, true);
  QObject::connect(fresh.get(), &QObject::destroyed, [&destroyed] { ++destroyed; });
  QVERIFY2(!grid->addElement(0, 0, std::move(fresh)), "a plotless grid took a fresh plotted rect");
  QCOMPARE(destroyed, 1);
  QCOMPARE(gMisuses, 5);
  QVERIFY2(gLastMisuse.find("a layout with no plot") != std::string::npos, gLastMisuse.c_str());
  QVERIFY2(gLastMisuse.find("the element handed in was deleted") != std::string::npos,
           gLastMisuse.c_str());

  // The element still works in its plot: the refusal changed nothing it holds.
  if (element == QStringLiteral("axis rect"))
  {
    QCPAxisRect *const rect = static_cast<QCPAxisRect *>(refused);
    QVERIFY(rect->add<QCPGraph>(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 }));
  }
  plot->replot();
}

// A slot of the plot's own flush moves a selected legend row into another layout of the plot, and a
// second slot on the row's unlisting deletes the plot: the move must be over before that slot runs.
void TestQCPLayout::aDoorRunFromAFlushedSlotHoldsItsOwnEmissions()
{
  auto ownedPlot = std::make_unique<QCustomPlot>();
  QCustomPlot *const plot = ownedPlot.get();
  QVERIFY(plot->addGraph());

  auto legend = std::make_unique<QCPLegend>();
  QCPLegend *const source = legend.get();
  QVERIFY(plot->axisRect()->insetLayout()->addElement(std::move(legend),
                                                      Qt::AlignLeft | Qt::AlignTop));
  auto item = std::make_unique<QCPPlottableLegendItem>(source, plot->graph(0));
  QCPLegendItem *const row = item.get();
  QVERIFY(source->addItem(std::move(item)));
  row->setSelected(true);
  QVERIFY(source->selectedParts().testFlag(QCPLegend::spItems));

  // The destination belongs to the plot, since a layout with no plot refuses the row. What the test
  // asks is that the door is over before the slot it sets off runs.
  QCPLayoutInset *const destination = plot->axisRect()->insetLayout().get();
  int destroyed = 0;
  bool moved = false;
  bool deleted = false;
  bool placedWhenDeleted = false;
  QObject::connect(row, &QObject::destroyed, [&destroyed] { ++destroyed; });

  QObject::connect(plot->xAxis.get(), &QCPAxis::rangeChanged, plot, [&] {
    moved = true;
    destination->addElement(std::unique_ptr<QCPLayoutElement>(row), Qt::AlignRight | Qt::AlignBottom);
  }, Qt::SingleShotConnection);
  QObject::connect(source, &QCPLegend::selectionChanged, plot, [&] {
    deleted = true;
    placedWhenDeleted = row->layout().object() == static_cast<QObject *>(destination);
    ownedPlot.reset();
  }, Qt::SingleShotConnection);

  plot->xAxis->setRange(0.0, 1.0);

  QVERIFY2(moved, "the flush never ran the slot that moves the row");
  QVERIFY2(deleted, "the row's unlisting never reached the slot that deletes the plot");
  QVERIFY2(placedWhenDeleted, "the slot deleting the plot ran before the row reached its cell");
  QCOMPARE(destroyed, 1); // the row went with the plot it joined
  QCOMPARE(gMisuses, 0);
}

// A plot scope opened inside a plotless one (take() of a rect that carries a plottable removes the
// plottable from the plot, and the legend row with it) delivers nothing before the outermost scope
// closes.
void TestQCPLayout::aPlotScopeInsideAPlotlessScopeDoesNotFlushEarly()
{
  auto ownedPlot = std::make_unique<QCustomPlot>();
  QCustomPlot *const plot = ownedPlot.get();
  auto* rect = new QCPAxisRect(plot, true);
  QVERIFY(plot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(rect)));
  const QCPHandle<QCPGraph> graph = rect->add<QCPGraph>(std::vector<double> { 0.0, 1.0 },
                                                        std::vector<double> { 0.0, 1.0 });
  QVERIFY(graph);

  auto item = std::make_unique<QCPPlottableLegendItem>(plot->legend.get(), graph.get());
  QCPLegendItem *const row = item.get();
  QVERIFY(plot->legend->addItem(std::move(item)));
  plot->legend->setSelectableParts(QCPLegend::spItems);
  row->setSelected(true);
  QVERIFY(plot->legend->selectedParts().testFlag(QCPLegend::spItems));

  bool deleted = false;
  QObject::connect(plot->legend.get(), &QCPLegend::selectionChanged, plot,
                   [&deleted, &ownedPlot] {
                     deleted = true;
                     ownedPlot.reset();
                   },
                   Qt::SingleShotConnection);

  std::unique_ptr<QCPLayoutElement> taken;
  {
    const QCPEmissionScope outer; // the plotless scope a caller opened
    taken = plot->plotLayout()->take(QCPHandle<QCPLayoutElement>(rect));
    QVERIFY(taken);
    QVERIFY2(!deleted, "a plot scope inside a plotless scope flushed the plot's emissions early");
  }
  runDeferredDeletes();
  QVERIFY2(deleted, "the row's unlisting never reached the slot that deletes the plot");
  QCOMPARE(gMisuses, 0);
  taken.reset();
}

// Taking a sub-layout out of a plot takes what it holds out too: the taken layout holds no element
// that still names the plot, so deleting the plot leaves nothing of it to read.
void TestQCPLayout::aTakenSubLayoutTakesItsElementsOutOfThePlot()
{
  auto ownedPlot = std::make_unique<QCustomPlot>();
  QCustomPlot *const plot = ownedPlot.get();

  auto* sub = new QCPLayoutGrid();
  QVERIFY(plot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPLayoutGrid>(sub)));
  auto* rect = new QCPAxisRect(plot, true);
  QVERIFY(sub->addElement(0, 0, std::unique_ptr<QCPAxisRect>(rect)));
  QVERIFY(rect->add<QCPGraph>(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 }));
  QCOMPARE(rect->parentPlot().object(), static_cast<QObject *>(plot));
  QCOMPARE(sub->parentPlot().object(), static_cast<QObject *>(plot));

  gMisuses = 0;
  std::unique_ptr<QCPLayoutElement> taken
      = plot->plotLayout()->take(QCPHandle<QCPLayoutElement>(sub));
  QVERIFY2(taken, "the plot's layout refused to hand its sub-grid over");
  QCOMPARE(gMisuses, 0);

  ownedPlot.reset(); // nothing under the taken grid may still name the plot
  QVERIFY2(!sub->parentPlot(), "a taken sub-grid still names the plot it left");
  QVERIFY2(!rect->parentPlot(), "an element of a taken sub-grid still names the plot it left");
  QCOMPARE(sub->elementCount(), 1); // and it still holds its element
  sub->setOuterRect(QRect(0, 0, 10, 10));
  rect->setBackground(QBrush(Qt::blue));
  taken.reset();
  runDeferredDeletes();
  QCOMPARE(gMisuses, 0);
}

namespace
{
class MoveCounter : public QCPLayoutElement
{
public:
  int moves = 0;

protected:
  void layoutChanged() override { ++moves; }
};
}

void TestQCPLayout::aRearrangedElementIsToldOfItsNewPlace()
{
  QCPLayoutGrid grid;
  QList<QCPHandle<MoveCounter>> cells;
  for (const QPoint cell : { QPoint(0, 0), QPoint(0, 1), QPoint(1, 0) })
    cells << grid.addElement(cell.x(), cell.y(), std::make_unique<MoveCounter>()).as<MoveCounter>();
  for (const auto& cell : cells)
    cell->moves = 0;
  grid.setFillOrder(QCPLayoutGrid::foColumnsFirst, true); // all in one row
  QCOMPARE(grid.rowCount(), 1);
  QCOMPARE(cells[0]->moves, 0);
  QCOMPARE(cells[1]->moves, 0);
  QCOMPARE(cells[2]->moves, 1);

  // The rect that comes to the first place gives the plot its axes.
  QCustomPlot plot;
  const auto second = plot.add<QCPAxisRect>(1, 0);
  plot.plotLayout()->remove(plot.plotLayout()->element(0, 0));
  plot.plotLayout()->setFillOrder(QCPLayoutGrid::foRowsFirst, true);
  QCOMPARE(plot.plotLayout()->element(0, 0).object(), static_cast<QObject*>(second.get()));
  QVERIFY(plot.xAxis == second->xAxis());
}
