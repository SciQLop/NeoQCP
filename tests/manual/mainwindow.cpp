#include "mainwindow.h"
#include "ui_mainwindow.h"

MainWindow::MainWindow(QWidget *parent) :
  QMainWindow(parent),
  ui(new Ui::MainWindow)
{
  ui->setupUi(this);
  setGeometry(300, 300, 500, 500);
  mStatusBarLabel = new QLabel(this);
  ui->statusBar->addPermanentWidget(mStatusBarLabel);
  
  mCustomPlot = new QCustomPlot(this);
  QHBoxLayout *layout = new QHBoxLayout();
  ui->centralWidget->setLayout(layout);
  layout->insertWidget(0, mCustomPlot);
  mCustomPlot->axisRect()->setFrame();
  connect(mCustomPlot, SIGNAL(mousePress(QMouseEvent*)), this, SLOT(testbedMouseClick(QMouseEvent*)));
  connect(mCustomPlot, SIGNAL(afterReplot()), this, SLOT(showReplotTime()));
  
  presetInteractive(mCustomPlot);
  //setupItemAnchorTest(mCustomPlot);
  //setupItemTracerTest(mCustomPlot);
  //setupGraphTest(mCustomPlot);
  //setupExportTest(mCustomPlot);
  //setupExportMapTest(mCustomPlot);
  //setupLogErrorsTest(mCustomPlot);
  //setupLogCurveTest(mCustomPlot);
  //setupSelectTest(mCustomPlot);
  //setupDateTest(mCustomPlot);
  //setupIntegerTickStepCase(mCustomPlot);
  //setupTickLabelTest(mCustomPlot);
  //setupDaqPerformance(mCustomPlot);
  //setupLayoutTest(mCustomPlot);
  //setupMultiAxisTest(mCustomPlot);
  //setupLayoutElementBugTest(mCustomPlot);
  //setupAlignmentGroupTest(mCustomPlot);
  //setupInsetLayoutTest(mCustomPlot);
  //setupLegendTest(mCustomPlot);
  //setupMultiAxisRectInteractions(mCustomPlot);
  //setupAdaptiveSamplingTest(mCustomPlot);
  //setupOneColumnMultiGraphTest(mCustomPlot);
  //setupArrayColorMapTest(mCustomPlot);
  //setupMultiGraphComparisonTest(mCustomPlot);
  setupWaterfallTest(mCustomPlot);
  //setupColorMapTest(mCustomPlot);
  //setupBarsTest(mCustomPlot);
  //setupBarsGroupTest(mCustomPlot);
  //setupLargeDataSetDelete(mCustomPlot);
  //setupMultiValueGraph(mCustomPlot);
  //setupDataSelectTest(mCustomPlot);
  //setupErrorBarTest(mCustomPlot);
  //setupScatterSkipTest(mCustomPlot);
  //setupTimeZoneTest(mCustomPlot);
  //setupPolarAxisTest(mCustomPlot);
  //setupTestbed(mCustomPlot);
}

MainWindow::~MainWindow()
{
  delete ui;
}

void MainWindow::setupItemAnchorTest(QCustomPlot *customPlot)
{
  customPlot->xAxis->setRange(-3, 3);
  customPlot->yAxis->setRange(-3, 3);
  customPlot->xAxis->ticker()->setTickCount(5);
  customPlot->yAxis->ticker()->setTickCount(5);
 
  QCPItemPixmap *pixmapItem = customPlot->add<QCPItemPixmap>();
  pixmapItem->setPixmap(QPixmap("./gnu.png"));
  pixmapItem->setScaled(true);
  pixmapItem->topLeft->set(QCP::Data { -2, 2 });
  pixmapItem->bottomRight->set(QCP::Data { -1, 1 });
  labelItemAnchors(pixmapItem);
  
  QCPItemPixmap *pixmapItem2 = customPlot->add<QCPItemPixmap>();
  pixmapItem2->setPixmap(QPixmap("./gnu.png"));
  pixmapItem2->setScaled(true);
  pixmapItem2->topLeft->set(QCP::Data { 1, 0.5 });
  pixmapItem2->bottomRight->set(QCP::Data { 0, 2 });
  labelItemAnchors(pixmapItem2);
  
  QCPItemRect *rect = customPlot->add<QCPItemRect>();
  rect->topLeft->set(QCP::Data { -2, 0 });
  rect->bottomRight->set(QCP::Data { -1, -0.5 });
  labelItemAnchors(rect);
  
  QCPItemRect *rect2 = customPlot->add<QCPItemRect>();
  rect2->topLeft->set(QCP::Data { 0, -1 });
  rect2->bottomRight->set(QCP::Data { -0.5, 0 });
  labelItemAnchors(rect2);
  
  QCPItemEllipse *ellipse = customPlot->add<QCPItemEllipse>();
  ellipse->topLeft->set(QCP::Data { 0.5, 0 });
  ellipse->bottomRight->set(QCP::Data { 1, -1 });
  labelItemAnchors(ellipse);
  
  QCPItemEllipse *ellipse2 = customPlot->add<QCPItemEllipse>();
  ellipse2->topLeft->set(QCP::Data { 2, -1 });
  ellipse2->bottomRight->set(QCP::Data { 1.1, 0.2 });
  labelItemAnchors(ellipse2);
  
  QCPItemLine *line = customPlot->add<QCPItemLine>();
  line->start->set(QCP::Data { -2, -1.5 });
  line->end->set(QCP::Data { -1, -1.2 });
  labelItemAnchors(line);
  
  QCPItemCurve *curve = customPlot->add<QCPItemCurve>();
  curve->start->set(QCP::Data { 0, -1.5 });
  curve->startDir->set(QCP::Data { 1, -1.5 });
  curve->endDir->set(QCP::Data { 1, -1.2 });
  curve->end->set(QCP::Data { 2, -1.2 });
  labelItemAnchors(curve);
  
  QCPItemBracket *bracket = customPlot->add<QCPItemBracket>();
  bracket->left->set(QCP::Data { -2, -2 });
  bracket->right->set(QCP::Data { 2, -2 });
  bracket->setLength(QCP::PixelLength { 12 });
  labelItemAnchors(bracket);
  
  QCPItemText *text = customPlot->add<QCPItemText>();
  text->position->set(QCP::Data { 0, -2.6 });
  text->setText("QCustomPlot");
  text->setFont(QFont(font().family(), 26));
  text->setRotation(QCP::Degrees { 12 });
  text->setPadding(QMargins(5, 5, 40, 5));
  text->setBrush(QBrush(QColor(0, 0, 0, 30)));
  labelItemAnchors(text);
}

void MainWindow::setupItemTracerTest(QCustomPlot *customPlot)
{
  QCPItemTracer *tracer1 = customPlot->add<QCPItemTracer>();
  tracer1->position->set(QCP::Data { 1, 3 });
  tracer1->setStyle(QCPItemTracer::tsCircle);
  tracer1->setSize(QCP::PixelLength { 20 });

  QCPItemTracer *tracer2 = customPlot->add<QCPItemTracer>();
  tracer2->position->set(QCP::Data { 2, 2.5 });
  tracer2->setStyle(QCPItemTracer::tsCrosshair);

  QCPItemTracer *tracer3 = customPlot->add<QCPItemTracer>();
  tracer3->position->set(QCP::Data { 3, 2 });
  tracer3->setStyle(QCPItemTracer::tsPlus);
  tracer3->setSize(QCP::PixelLength { 20 });

  QCPItemTracer *tracer4 = customPlot->add<QCPItemTracer>();
  tracer4->position->set(QCP::Data { 4, 1.5 });
  tracer4->setStyle(QCPItemTracer::tsSquare);
  tracer4->setSize(QCP::PixelLength { 20 });

  QCPGraph *graph = customPlot->addGraph();
  int n = 20;
  QVector<double> x(n), y(n);
  for (int i=0; i<n; ++i)
  {
    x[i] = 0.5+i/double(n)*4;
    y[i] = qSin(x[i])+1.5;
  }
  graph->setData(x, y);

  QCPItemTracer *graphTracer = customPlot->add<QCPItemTracer>();
  graphTracer->setGraph(QCPHandle<QCPGraph>(graph));
  graphTracer->setGraphKey(2.3);
  graphTracer->setStyle(QCPItemTracer::tsNone);
  graphTracer->setInterpolating(true);
  tracerTestTracer = graphTracer;
  connect(customPlot, SIGNAL(mouseMove(QMouseEvent*)), this, SLOT(tracerTestMouseMove(QMouseEvent*)));
  graphTracer->setStyle(QCPItemTracer::tsSquare);

  QCPItemText *text = customPlot->add<QCPItemText>();
  text->setText("Tracer");
  text->setPositionAlignment(Qt::AlignBottom|Qt::AlignHCenter);
  text->position->setType(QCPItemPosition::ptAxisRectRatio);
  text->position->set(QCP::AxisRatio { 0.5, 0.05 });
  text->setPen(QPen());
  
  QCPItemText *vtext = customPlot->add<QCPItemText>();
  vtext->setText("Height");
  vtext->setPositionAlignment(Qt::AlignVCenter|Qt::AlignRight);
  vtext->position->setParentAnchorY(graphTracer->position);
  vtext->position->setTypeX(QCPItemPosition::ptAxisRectRatio);
  vtext->position->setCoords(1, 0);
  vtext->setPen(QPen());

  QCPItemCurve *curve = customPlot->add<QCPItemCurve>();
  curve->start->setParentAnchor(text->bottom);
  curve->startDir->set(curve->start + QCP::PixelOffset { 0, 100 });
  curve->end->set(tracerTestTracer->position + QCP::PixelOffset { 0, -5 });
  curve->endDir->set(curve->end + QCP::PixelOffset { 0, -100 });
  curve->setHead(QCPLineEnding::esSpikeArrow);
}

void MainWindow::setupGraphTest(QCustomPlot *customPlot)
{
  customPlot->addGraph();

  int n = 10e6;
  QElapsedTimer t;
  t.start();
  std::vector<double> keys(n), values(n);
  for (int i=0; i<n; ++i)
  {
    keys[i] = i;
    values[i] = i;
  }
  qDebug() << "data" << t.restart();
  customPlot->graph(0)->setData(keys, values, true);
  qDebug() << "set" << t.restart();
  customPlot->xAxis->setRange(0, 50);
  customPlot->yAxis->setRange(-1, 1);
  t.restart();
  customPlot->rescaleAxes();
  customPlot->replot();
  qDebug() << "replot" << t.restart();
  //customPlot->rescaleAxes();
}

void MainWindow::setupExportTest(QCustomPlot *customPlot)
{
  QDir dir("./");
  dir.mkdir("export-test");
  dir.cd("export-test");
  
  // test cosmetic/non-cosmetic pen and scaling of export functions:
  int n = 10;
  for (int penWidth=0; penWidth<5; ++penWidth)
  {
    QVector<double> x(n), y(n);
    for (int i=0; i<n; ++i)
    {
      x[i] = i;
      y[i] = qSin(i/2.0)+penWidth;
    }
    customPlot->addGraph();
    customPlot->graph()->setData(x, y);
    customPlot->graph()->setPen(QPen(Qt::blue, penWidth));
  }
  customPlot->rescaleAxes();
  qDebug() << customPlot->savePdf(dir.filePath("exportTest_cosmetic.pdf"), QCPExportOptions { .size = QSize(500, 400), .exportPen = QCP::epAllowCosmetic });
  qDebug() << customPlot->savePdf(dir.filePath("exportTest_noncosmetic.pdf"), QCPExportOptions { .size = QSize(500, 400), .exportPen = QCP::epNoCosmetic });
  qDebug() << customPlot->savePng(dir.filePath("exportTest_1x.png"), QCPExportOptions { .size = QSize(500, 400) });
  qDebug() << customPlot->savePng(dir.filePath("exportTest_2x.png"), QCPExportOptions { .size = QSize(500, 400), .scale = 2 });
  qDebug() << customPlot->saveJpg(dir.filePath("exportTest_1x.jpg"), QCPExportOptions { .size = QSize(500, 400) });
  qDebug() << customPlot->saveJpg(dir.filePath("exportTest_2x.jpg"), QCPExportOptions { .size = QSize(500, 400), .scale = 2 });
  qDebug() << "cleared" << customPlot->clearPlottables() << "plottables";
  
  // test floating-point precision of vectorized (pdf) export:
  QCPGraph *graph = customPlot->addGraph();
  QVector<double> x, y;
  for (int i=1; i<100; ++i)
  {
    x << 1.0 - 1.0/double(i);
    y << i;
  }
  x << 0.3 << 0.6; // point that should perfectly match grid
  y << 15 << 45; // point that should perfectly match grid
  graph->setData(x, y);
  graph->setLineStyle(QCPGraph::lsNone);
  graph->setScatterStyle(QCPScatterStyle::ssPlus);
  customPlot->xAxis->setRange(0, 1.1);
  customPlot->yAxis->setRange(0, 101);
  //customPlot->setAntialiasedElements(QCP::aeAll);
  qDebug() << customPlot->savePng(dir.filePath("float-precision-raster0.2x.png"), QCPExportOptions { .size = QSize(500, 400), .scale = 0.2 });
  qDebug() << customPlot->savePng(dir.filePath("float-precision-raster1x.png"), QCPExportOptions { .size = QSize(500, 400) });
  qDebug() << customPlot->savePng(dir.filePath("float-precision-raster5x.png"), QCPExportOptions { .size = QSize(500, 400), .scale = 5 });
  qDebug() << customPlot->savePdf(dir.filePath("float-precision-vector.pdf"), QCPExportOptions { .size = QSize(500, 400) });
  qDebug() << "cleared" << customPlot->clearPlottables() << "plottables";
  
  // test transparent/colored background:
  customPlot->addGraph();
  x.clear();
  y.clear();
  for (int i=0; i<100; ++i)
  {
    x << i;
    y << qSin(i/20.0);
  }
  customPlot->graph()->setData(x, y);
  customPlot->rescaleAxes();
  customPlot->setBackground(Qt::transparent);
  qDebug() << customPlot->savePng(dir.filePath("exportTest_bg_transparent.png"), QCPExportOptions { .size = QSize(500, 400) });
  qDebug() << customPlot->savePdf(dir.filePath("exportTest_bg_transparent.pdf"), QCPExportOptions { .size = QSize(500, 400), .exportPen = QCP::epNoCosmetic });
  customPlot->setBackground(QColor(100, 100, 155));
  qDebug() << customPlot->savePng(dir.filePath("exportTest_bg_color.png"), QCPExportOptions { .size = QSize(500, 400) });
  qDebug() << customPlot->savePdf(dir.filePath("exportTest_bg_color.pdf"), QCPExportOptions { .size = QSize(500, 400), .exportPen = QCP::epNoCosmetic });
  qDebug() << "cleared" << customPlot->clearPlottables() << "plottables";
  
  QTimer::singleShot(100, qApp, SLOT(quit()));
}

void MainWindow::setupExportMapTest(QCustomPlot *customPlot)
{
  QCPColorScale *s = new QCPColorScale(customPlot);
  customPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(s));
  s->setDataRange(QCPRange(0, 10));
  s->setGradient(QCPColorGradient::gpPolar);
  QCPAlignmentGroup::create({QCPHandle<QCPLayoutElement>(s), mCustomPlot->axisRect()},
                            QCP::msBottom|QCP::msTop);
  
  QCPColorMap *m = customPlot->add<QCPColorMap>().get();
  m->data()->setSize(QCP::GridSize { 3, 3 });
  m->data()->setRange(QCP::Extent { QCPRange(10, 100), QCPRange(10, 1000) });
  m->data()->setCell(QCP::CellIndex { 0, 0 }, 1);
  m->data()->setCell(QCP::CellIndex { 0, 1 }, 2);
  m->data()->setCell(QCP::CellIndex { 0, 2 }, 3);
  m->data()->setCell(QCP::CellIndex { 1, 0 }, 6);
  m->data()->setCell(QCP::CellIndex { 1, 1 }, 1);
  m->data()->setCell(QCP::CellIndex { 1, 2 }, 2);
  m->data()->setCell(QCP::CellIndex { 2, 0 }, 0);
  m->data()->setCell(QCP::CellIndex { 2, 1 }, 5);
  m->data()->setCell(QCP::CellIndex { 2, 2 }, 2);
  m->setColorScale(QCPHandle<QCPColorScale>(s));
  m->rescaleDataRange(true);
  m->setInterpolate(false);
  m->setTightBoundary(false);
  customPlot->xAxis->setScale(QCPScale::log());
  customPlot->yAxis->setScale(QCPScale::log());
  customPlot->xAxis->setRange(1, 1000);
  customPlot->yAxis->setRange(1, 10000);
  customPlot->setAntialiasedElement(QCP::aeAxes, true);
  customPlot->setAntialiasedElement(QCP::aeGrid, true);
  qDebug() << customPlot->savePdf("./out.pdf", QCPExportOptions { .size = QSize(400, 300) });
  qDebug() << customPlot->savePng("./out.png", QCPExportOptions { .size = QSize(400, 300), .scale = 3.0 });
}

void MainWindow::setupLogErrorsTest(QCustomPlot *customPlot)
{
  customPlot->yAxis->setScale(QCPScale::log());
  customPlot->yAxis->setTicker(QSharedPointer<QCPAxisTickerLog>(new QCPAxisTickerLog));
  customPlot->yAxis->setNumberFormat(QCP::NumberFormat { 'e', true, false });
  customPlot->yAxis->setNumberPrecision(0);
  customPlot->yAxis->grid()->setSubGridVisible(true);
  int n = 11;
  QVector<double> x(n), y(n), yerr(n), xerr(n);
  for (int i=0; i<n; ++i)
  {
    x[i] = i;
    y[i] = i*0.11;
    yerr[i] = 0.5;
    xerr[i] = qAbs(qCos(i/2.0)*0.5);
  }
  customPlot->addGraph();
  customPlot->graph()->setScatterStyle(QCPScatterStyle::ssCross);
  customPlot->graph()->setData(x, y);
  
  QCPErrorBars *keyErrors = customPlot->add<QCPErrorBars>().get();
  keyErrors->setErrorType(QCPErrorBars::etKeyError);
  keyErrors->setDataPlottable(customPlot->graph());
  keyErrors->setData(xerr);
  QCPErrorBars *valueErrors = customPlot->add<QCPErrorBars>().get();
  valueErrors->setErrorType(QCPErrorBars::etValueError);
  valueErrors->setDataPlottable(customPlot->graph());
  valueErrors->setData(yerr);
  
  customPlot->rescaleAxes();
}

void MainWindow::setupLogCurveTest(QCustomPlot *customPlot)
{
  customPlot->yAxis->setScale(QCPScale::log());
  customPlot->yAxis->setTicker(QSharedPointer<QCPAxisTickerLog>(new QCPAxisTickerLog));
  customPlot->yAxis2->setScale(QCPScale::log());
  customPlot->yAxis2->setTicker(QSharedPointer<QCPAxisTickerLog>(new QCPAxisTickerLog));
  
  customPlot->xAxis->setScale(QCPScale::log());
  customPlot->xAxis->setTicker(QSharedPointer<QCPAxisTickerLog>(new QCPAxisTickerLog));
  customPlot->xAxis2->setScale(QCPScale::log());
  customPlot->xAxis2->setTicker(QSharedPointer<QCPAxisTickerLog>(new QCPAxisTickerLog));
  
  QCPCurve *curve =  customPlot->add<QCPCurve>().get();
  curve->addData(3, 1);
  curve->addData(2, 30);
  curve->addData(1, 1);
  curve->addData(4, 3);
  
  //customPlot->xAxis->setRangeReversed(true);
  //customPlot->yAxis->setRangeReversed(true);
  
  customPlot->rescaleAxes();
}

void MainWindow::setupSelectTest(QCustomPlot *customPlot)
{
  customPlot->axisRect()->setAutoMargins(QCP::msNone);
  customPlot->axisRect()->setMargins(QMargins(40, 10, 10, 20));
  customPlot->xAxis->setRange(-10, 10);
  customPlot->yAxis->setRange(-10, 10);
  
  QBrush defaultBrush(QColor(255,255,255,30));
  //defaultBrush = Qt::NoBrush;
  
  /*
  // QCPItemPixmap
  QCPItemPixmap *pixmapItem = customPlot->add<QCPItemPixmap>();
  pixmapItem->setPixmap(QPixmap("./gnu.png"));
  pixmapItem->setScaled(true, Qt::IgnoreAspectRatio);
  pixmapItem->topLeft->set(QCP::Data { -0.2, 1 });
  pixmapItem->bottomRight->set(QCP::Data { 0.3, 0 });
  QCPItemPixmap *pixmapItem2 = customPlot->add<QCPItemPixmap>();
  pixmapItem2->setPixmap(QPixmap("./gnu.png"));
  pixmapItem2->setScaled(true, Qt::IgnoreAspectRatio);
  pixmapItem2->topLeft->set(QCP::Data { 1.2, 0 });
  pixmapItem2->bottomRight->set(QCP::Data { 0.7, 1 });
  
  // QCPItemRect
  QCPItemRect *rect = customPlot->add<QCPItemRect>();
  rect->setBrush(defaultBrush);
  rect->topLeft->set(QCP::Data { 0, 1 });
  rect->bottomRight->set(QCP::Data { 1, 0 });
  
  // QCPItemEllipse
  QCPItemEllipse *ellipse = customPlot->add<QCPItemEllipse>();
  ellipse->setBrush(defaultBrush);
  ellipse->topLeft->set(QCP::Data { -0.15, 1.1 });
  ellipse->bottomRight->set(QCP::Data { 1.15, 0 });
  

  // QCPItemLine
  QCPItemLine *line = customPlot->add<QCPItemLine>();
  line->start->set(QCP::Data { -0.1, 0.8 });
  line->end->set(QCP::Data { 1.1, 0.2 });
  line->setHead(QCPLineEnding::esSpikeArrow);
  
  // QCPItemStraightLine
  QCPItemStraightLine *straightLine = customPlot->add<QCPItemStraightLine>();
  straightLine->point1->set(QCP::Data { 0, 0.4 });
  straightLine->point2->set(QCP::Data { 1, 0.6 });

  // QCPItemCurve
  QCPItemCurve *curve = customPlot->add<QCPItemCurve>();
  curve->start->set(QCP::Data { 0, 1 });
  curve->startDir->set(QCP::Data { 0.5, 1 });
  curve->endDir->set(QCP::Data { 0.7, 0.2 });
  curve->end->set(QCP::Data { 1, 0 });
  curve->setHead(QCPLineEnding::esSpikeArrow);
  curve->setTail(QCPLineEnding::esLineArrow);

  // QCPItemBracket
  QCPItemBracket *bracket = customPlot->add<QCPItemBracket>();
  bracket->left->set(QCP::Data { -0.2, 0.35 });
  bracket->right->set(QCP::Data { 1.2, 0.65 });
  bracket->setLength(QCP::PixelLength { 22 });
  
  // QCPFinancial:
  QCPFinancial *f = customPlot->add<QCPFinancial>().get();
  QVector<double> key, open, high, low, close;
  open <<190.16<<184.67<<182.26<<178.59<<201.35<<207.28<<216.61<<210.91<<207.73<<207.89<<206.92<<198.51<<199.85<<207.86<<207.99<<218.64<<204.38<<198.12<<199.11<<193.91;
  high <<191.34<<187.19<<183.4<<194.4<<210.2<<218.6596<<217.69<<211.36<<214.02<<208.16<<207.149<<203.7899<<206.7<<212.8<<216.74<<219.33<<206.2<<202.29<<199.99<<199.29;
  low <<183<<179.88<<177.22<<178<<197.25<<206.85<<208.52<<206.52<<205.69<<201.28<<195.5301<<190.5<<197.65<<203.2<<207<<205.01<<194<<194.08<<190.82<<184.32;
  close <<183.76<<183.87<<179.86<<182<<209.64<<216.6<<209.48<<208.6<<207.08<<203.6<<198.21<<200<<202<<210.81<<216.33<<206.36<<197.08<<199.61<<197<<199.09;
  for (int i=0; i<open.size(); ++i)
    key << i;
  f->setData(key, open, high, low, close);
  f->setChartStyle(QCPFinancial::csCandlestick);
  //customPlot->yAxis->setRangeReversed(true);
  //customPlot->xAxis->setRangeReversed(true);
  customPlot->xAxis->setRange(-2, 22);
  customPlot->yAxis->setRange(160, 220);
  */
  
  // QCPGraph:
  QCPGraph *g = customPlot->addGraph();
  g->addData(QVector<double>() << -15 << -12 << -5 << 0 << 0.1 << 0.1 << 5 << 10 << 11,
             QVector<double>() << 0 << -5 << 5 << 0 << 6 << -2 << 4 << 7 << 5);
  
  connect(customPlot, SIGNAL(beforeReplot()), this, SLOT(selectTestColorMapRefresh()));
}

void MainWindow::setupDateTest(QCustomPlot *customPlot)
{
  customPlot->xAxis->setTicker(QSharedPointer<QCPAxisTicker>(new QCPAxisTickerDateTime));
  customPlot->xAxis->setRange(QDateTime(QDate(2015, 1, 1).startOfDay()).toMSecsSinceEpoch()/1000.0,
                              QDateTime(QDate(2020, 1, 1).startOfDay()).toMSecsSinceEpoch()/1000.0);
  QCPGraph *g = customPlot->addGraph();
  g->addData(QCPAxisTickerDateTime::dateTimeToKey(QDate(2015,1,1)), 1);
  g->addData(QCPAxisTickerDateTime::dateTimeToKey(QDate(2015,6,1)), 2);
  g->addData(QCPAxisTickerDateTime::dateTimeToKey(QDate(2015,6,12)), 4);
  g->addData(QCPAxisTickerDateTime::dateTimeToKey(QDate(2017,12,15)), 8);
  g->rescaleAxes();
}

void MainWindow::setupTickLabelTest(QCustomPlot *customPlot)
{
  customPlot->axisRect()->setFrame();
  customPlot->xAxis2->setTickLabels(true);
  customPlot->yAxis2->setTickLabels(true);
  connect(customPlot->xAxis, SIGNAL(rangeChanged(QCPRange, QCPRange)), customPlot->xAxis2, SLOT(setRange(QCPRange)));
  connect(customPlot->yAxis, SIGNAL(rangeChanged(QCPRange, QCPRange)), customPlot->yAxis2, SLOT(setRange(QCPRange)));
  customPlot->setPlottingHint(QCP::phCacheLabels, false);
  QTimer *timer = new QTimer(this);
  connect(timer, SIGNAL(timeout()), this, SLOT(tickLabelTestTimerSlot()));
  timer->start(1000);
  connect(customPlot, SIGNAL(mouseMove(QMouseEvent*)), this, SLOT(mouseMoveRotateTickLabels(QMouseEvent*)));
}

void MainWindow::setupDaqPerformance(QCustomPlot *customPlot)
{
  customPlot->addGraph();
  customPlot->yAxis->setRange(-1, 1);
  mReplotTimer.setInterval(25);
  mDataTimer.setInterval(0);
  connect(&mReplotTimer, SIGNAL(timeout()), this, SLOT(daqPerformanceReplotSlot()));
  connect(&mDataTimer, SIGNAL(timeout()), this, SLOT(daqPerformanceDataSlot()));
  mReplotTimer.start();
  mDataTimer.start();
}

void MainWindow::setupLayoutTest(QCustomPlot *customPlot)
{
  
  QCPLayoutGrid *mainLayout = customPlot->plotLayout();
  mainLayout->removeAt(0);
  qDebug() << "removed";
  // create 3x3 grid:
  mainLayout->addElement(0, 0, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  mainLayout->addElement(0, 1, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  mainLayout->addElement(0, 2, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  mainLayout->addElement(1, 0, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  mainLayout->addElement(1, 1, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  mainLayout->addElement(1, 2, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  mainLayout->addElement(2, 0, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  mainLayout->addElement(2, 1, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  mainLayout->addElement(2, 2, std::unique_ptr<QCPAxisRect>(new QCPAxisRect(customPlot)));
  QList<QCPAxisRect*> rlist;
  for (int i=0; i<mainLayout->elementCount(); ++i)
  {
    rlist << qobject_cast<QCPAxisRect*>(mainLayout->elementAt(i));
    rlist.last()->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atTop|QCPAxis::atBottom);
  }
  
  mainLayout->setColumnStretchFactors(QList<double>() << 1 << 2 << 1);
  mainLayout->setRowStretchFactors(QList<double>() << 1 << 2 << 3);
  
  mainLayout->element(0, 0)->setMinimumSize(QSize(200, 100));
  mainLayout->element(0, 1)->setMaximumSize(QSize(150, 100));
  mainLayout->element(2, 2)->setMinimumSize(QSize(100, 100));
  
  
  /*
  customPlot->setFont(QFont(customPlot->font().family(), 7));
  customPlot->axisRect(0)->axis(QCPAxis::atRight)->setTickLabels(true);
  customPlot->axisRect(0)->axis(QCPAxis::atTop)->setTickLabels(true);
  customPlot->axisRect(0)->axis(QCPAxis::atLeft)->setTickLabelFont(customPlot->font());
  customPlot->axisRect(0)->axis(QCPAxis::atRight)->setTickLabelFont(customPlot->font());
  customPlot->axisRect(0)->axis(QCPAxis::atTop)->setTickLabelFont(customPlot->font());
  customPlot->axisRect(0)->axis(QCPAxis::atBottom)->setTickLabelFont(customPlot->font());
  
  QCPLayoutGrid *layout = customPlot->plotLayout();
  layout->setRowSpacing(QCP::PixelLength { 8 });
  layout->setColumnSpacing(QCP::PixelLength { 8 });
  layout->addElement(0, 1, new QCPAxisRect(customPlot));
  layout->addElement(1, 0, new QCPAxisRect(customPlot));
  
  QCPLayoutGrid *subLayout = new QCPLayoutGrid;
  subLayout->addElement(0, 0, new QCPAxisRect(customPlot));
  subLayout->addElement(0, 1, new QCPAxisRect(customPlot));
  subLayout->setColumnStretchFactor(0, 0.7);
  layout->addElement(1, 1, subLayout);
  
  QList<QCPAxisRect*> rects = customPlot->axisRects();
  for (int i=0; i<rects.size(); ++i)
  {
    rects.at(i)->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atTop|QCPAxis::atBottom);
    rects.at(i)->axis(QCPAxis::atLeft)->grid()->setVisible(true);
    rects.at(i)->axis(QCPAxis::atBottom)->grid()->setVisible(true);
  }
  
  QCPCurve *c = customPlot->add<QCPCurve>().get();
  
  QCPCurveDataMap *d1 = new QCPCurveDataMap;
  d1->insert(0, QCPCurveData(0, 2, 1));
  d1->insert(1, QCPCurveData(1, 3, 2));
  d1->insert(2, QCPCurveData(2, 6, 4));
  
  c->data()->clear();
  c->setData(d1, false);
  
  QCPCurveDataMap *d2 = new QCPCurveDataMap;
  d2->insert(0, QCPCurveData(0, 26, 14));
  d2->insert(2, QCPCurveData(2, 31, 22));
  d2->insert(4, QCPCurveData(4, 61, 42));
  
  c->data->clear();
  c->setData(d2, false);
  
  customPlot->replot();
  */
  
  /*
  QCPLayoutGrid *topLayout = customPlot->plotLayout();
  QList<QCPAxisRect*> rects;
  for (int i=0; i<5; ++i)
    rects << new QCPAxisRect(customPlot);
  
  for (int i=0; i<rects.size(); ++i)
  {
    topLayout->addElement(0, i+1, rects.at(i));
    rects.at(i)->addAxis(QCPAxis::atLeft);
    rects.at(i)->addAxis(QCPAxis::atRight);
    rects.at(i)->addAxis(QCPAxis::atBottom);
    rects.at(i)->addAxis(QCPAxis::atTop);
    for (int k=0; k<rects.at(i)->axes().size(); ++k)
    {
      QCPAxis *ax = rects.at(i)->axes().at(k);
      ax->setTicks(false);
      ax->setTickLabels(false);
      ax->grid()->setVisible(false);
    }
    rects.at(i)->setAutoMargins(QCP::msNone);
    rects.at(i)->setMargins(QMargins(1, 1, 1, 1));
  }
  
  topLayout->setColumnStretchFactors(QList<double>() << 1 << 1e9 << 1e7 << 1e9 << 1e3 << 1e1);
  rects.at(0)->setMaximumSize(QSize(300, QWIDGETSIZE_MAX));
  rects.at(1)->setMaximumSize(QSize(250, QWIDGETSIZE_MAX));
  rects.at(2)->setMinimumSize(QSize(200, 0));
  rects.at(3)->setMaximumSize(QSize(150, QWIDGETSIZE_MAX));
  rects.at(4)->setMaximumSize(QSize(100, QWIDGETSIZE_MAX));
  
  QCPLayoutGrid *subLayout = new QCPLayoutGrid;
  topLayout->addElement(1, 3, subLayout);
  QCPAxisRect *r0 = new QCPAxisRect(customPlot);
  subLayout->addElement(0, 0, r0);
  r0->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atTop|QCPAxis::atBottom);
  QCPAxisRect *r1 = new QCPAxisRect(customPlot);
  subLayout->addElement(0, 1, r1);
  r1->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atTop|QCPAxis::atBottom);
  r1->setMaximumSize(QSize(200, QWIDGETSIZE_MAX));*/
}

void MainWindow::setupMultiAxisTest(QCustomPlot *customPlot)
{
  presetInteractive(customPlot);
  customPlot->axisRect()->removeAxis(customPlot->axisRect()->axis(QCPAxis::atRight));
  customPlot->axisRect()->removeAxis(customPlot->axisRect()->axis(QCPAxis::atTop));
  customPlot->axisRect()->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atTop|QCPAxis::atBottom);
  customPlot->axisRect()->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atTop|QCPAxis::atBottom);
  customPlot->axisRect()->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atTop|QCPAxis::atBottom);
  customPlot->axisRect()->addAxes(QCPAxis::atTop|QCPAxis::atRight);
  customPlot->axisRect()->axis(QCPAxis::atRight, 0)->setTickLabels(true);
  customPlot->axisRect()->axis(QCPAxis::atTop, 0)->setTickLabels(true);
  
  QList<QCPHandle<QCPAxis>> dragZoomAxes;
  dragZoomAxes << customPlot->axisRect()->axis(QCPAxis::atTop, 2)
               << customPlot->axisRect()->axis(QCPAxis::atBottom, 3)
               << customPlot->axisRect()->axis(QCPAxis::atLeft, 3)
               << customPlot->axisRect()->axis(QCPAxis::atRight, 1)
               << customPlot->axisRect()->axis(QCPAxis::atRight, 0);
  
  customPlot->axisRect()->setRangeDragAxes(dragZoomAxes);
  customPlot->axisRect()->setRangeZoomAxes(dragZoomAxes);
}

void MainWindow::setupLayoutElementBugTest(QCustomPlot *customPlot)
{
  QCPLayoutGrid *topLayout = qobject_cast<QCPLayoutGrid*>(customPlot->plotLayout());
  
  QCPAxisRect *r = new QCPAxisRect(customPlot);
  r->addAxes(QCPAxis::atLeft);
  topLayout->addElement(0, 0, std::unique_ptr<QCPAxisRect>(r));
}

void MainWindow::setupAlignmentGroupTest(QCustomPlot *customPlot)
{
  QCPLayoutGrid *topLayout =customPlot->plotLayout();
  
  QCPAxisRect *r = new QCPAxisRect(customPlot);
  topLayout->addElement(1, 0, std::unique_ptr<QCPAxisRect>(r));
  r->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atBottom|QCPAxis::atTop);
  r->addAxes(QCPAxis::atLeft|QCPAxis::atRight|QCPAxis::atBottom|QCPAxis::atTop);
  
  // Stacked rows align their left and right edges; their top edges are a row apart.
  QCPAlignmentGroup::create(
      { topLayout->element(0, 0), topLayout->element(1, 0) },
      QCP::msLeft|QCP::msRight);
}

void MainWindow::setupInsetLayoutTest(QCustomPlot *customPlot)
{
  customPlot->addLayer("insetLayer");
  customPlot->setCurrentLayer("insetLayer");
  QCPAxisRect *insetAxRect = new QCPAxisRect(customPlot);
  insetAxRect->setMinimumSize(QSize(300, 250));
  customPlot->axisRect(0)->insetLayout()->addElement(std::unique_ptr<QCPAxisRect>(insetAxRect), Qt::AlignRight|Qt::AlignTop);
  insetAxRect->setFrame();
  insetAxRect->setBackground(QBrush(QColor(240, 240, 240)));
}

void MainWindow::setupLegendTest(QCustomPlot *customPlot)
{
  customPlot->legend->setVisible(true);
  //customPlot->legend->setMinimumSize(QSize(300, 150));
  //customPlot->axisRect()->setMinimumMargins(QMargins(15, 0, 15, 15));
  
  customPlot->addGraph()->setName("first graph");
  customPlot->addGraph()->setName("second longer graph");
  customPlot->addGraph()->setName("some stupid text\nthat has a line break\nand some more text");
  customPlot->addGraph()->setName("yadayada");
  //customPlot->legend->addElement(0, 1, customPlot->legend->element(3, 0));
  //customPlot->legend->addElement(1, 1, customPlot->legend->element(2, 0));
  customPlot->addGraph()->setName("yadayaasdda");
  customPlot->graph(3)->removeFromLegend();
  customPlot->graph(3)->addToLegend();
  
  QCPLayoutGrid *grid = customPlot->plotLayout();
  grid->addElement(1, 0, grid->take(grid->element(0, 0)));
  
  QCPTextElement *title = new QCPTextElement(customPlot);
  title->setText("This is a Plot Title");
  title->setFont(QFont(title->font().family(), 15, QFont::Bold));
  title->setSelectedFont(title->font());
  title->setSelectable(QCP::stWhole);
  grid->addElement(0, 0, std::unique_ptr<QCPTextElement>(title));
  
  customPlot->graph(0)->addData(QVector<double>() << 1 << 2, QVector<double>() << 1 << 1.2);
}

void MainWindow::setupMultiAxisRectInteractions(QCustomPlot *customPlot)
{
  QCPAxisRect *r1 = new QCPAxisRect(customPlot);
  customPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(r1));
  QCPAxisRect *r2 = new QCPAxisRect(customPlot);
  customPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPAxisRect>(r2));
  QCPAxisRect *r3 = new QCPAxisRect(customPlot);
  customPlot->plotLayout()->addElement(1, 1, std::unique_ptr<QCPAxisRect>(r3));
  
  QCPAxisRect *inset = new QCPAxisRect(customPlot);
  inset->setMinimumSize(QSize(150, 120));
  inset->setFrame();
  foreach (QCPAxis *ax, inset->axes())
    ax->ticker()->setTickCount(3);
  r3->insetLayout()->addElement(std::unique_ptr<QCPAxisRect>(inset), Qt::AlignLeft|Qt::AlignTop);
  
  connect(mCustomPlot, SIGNAL(mouseMove(QMouseEvent*)), this, SLOT(setupMultiAxisRectInteractionsMouseMove(QMouseEvent*)));
}

void MainWindow::setupColorMapTest(QCustomPlot *customPlot)
{
  customPlot->legend->setVisible(true);
  presetInteractive(customPlot);
  QCPColorMap *colorMap = customPlot->add<QCPColorMap>().get();
  colorMap->setName("Color Map");
  customPlot->addLayer("maplayer", customPlot->layer("grid"), QCustomPlot::limAbove);
  colorMap->setLayer("maplayer");
  
  int nx = 400;
  int ny = 400;
  colorMap->data()->setSize(QCP::GridSize { nx, ny });
  colorMap->data()->setRange(QCP::Extent { QCPRange(0, 10), QCPRange(0, 10) });
  colorMap->setInterpolate(true);
  colorMap->setTightBoundary(false);
  for (int x=0; x<nx; ++x)
  {
    for (int y=0; y<ny; ++y)
    {
      colorMap->data()->setCell(QCP::CellIndex { x, y }, qExp(-qSqrt((x-310)*(x-310)+(y-260)*(y-260))/200.0)+
                                      qExp(-qSqrt((x-200)*(x-200)+(y-290)*(y-290))/80.0)-qExp(-qSqrt((x-180)*(x-180)+(y-140)*(y-140))/200.0));
      colorMap->data()->setAlpha(QCP::CellIndex { x, y }, static_cast<unsigned char>(qBound(0.0, (1-((x-nx*0.5)*(x-nx*0.5)+(y-ny*0.5)*(y-ny*0.5))/double(nx*nx*0.25))*255.0, 255.0)));
    }
  }
  
  /* manual test of coordinate to cell transformations (and vice versa):
  connect(customPlot, SIGNAL(mouseMove(QMouseEvent*)), this, SLOT(colorMapMouseMove(QMouseEvent*)));
  colorMap->data()->setRange(QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
  colorMap->data()->setSize(QCP::GridSize { 2, 2 });
  colorMap->data()->setCell(QCP::CellIndex { 0, 0 }, 0);
  colorMap->data()->setCell(QCP::CellIndex { 0, 1 }, 0);
  colorMap->data()->setCell(QCP::CellIndex { 1, 0 }, 2);
  colorMap->data()->setCell(QCP::CellIndex { 1, 1 }, 4);
  */
  
  //customPlot->xAxis->setRangeReversed(true);
  //customPlot->yAxis->setRangeReversed(true);
  
  colorMap->setInterpolate(false);
  
  QCPColorScale *colorScale = new QCPColorScale(customPlot);
  customPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(colorScale));
  colorMap->setColorScale(QCPHandle<QCPColorScale>(colorScale));
  colorScale->setLabel("test");
  
  QCPAlignmentGroup::create({QCPHandle<QCPLayoutElement>(colorScale), customPlot->axisRect()},
                            QCP::msTop|QCP::msBottom);
  
  QCPColorGradient gradient = colorMap->gradient();
  gradient.loadPreset(QCPColorGradient::gpJet);
  gradient.setPeriodic(false);
  gradient.setColorStopAt(0.5, QColor(255, 255, 255, 0));
  colorMap->setGradient(gradient);
  colorMap->rescaleDataRange(true);
  
  customPlot->rescaleAxes();
  customPlot->replot();
}

void MainWindow::setupBarsTest(QCustomPlot *customPlot)
{
  QVector<double> datax = QVector<double>() << 2 << 3 << 4 << 5;
  QVector<double> datay1 = QVector<double>() << 0.2 << 0.3 << 0.4 << 0.5;
  QVector<double> datay2 = QVector<double>() << 0.5 << 0.4 << 0.3 << 0.2;
  QVector<double> datay3 = QVector<double>() << 0.1 << 0.2 << 0.1 << 0.2;
  QVector<double> datay1n = QVector<double>() << -0.2 << -0.3 << -0.4 << -0.5;
  QVector<double> datay2n = QVector<double>() << -0.5 << -0.4 << -0.3 << -0.2;
  QVector<double> datay3n = QVector<double>() << -0.1 << -0.2 << -0.1 << -0.2;
  
  customPlot->yAxis->setRangeReversed(false);
  QCPBars *bars;
  QCPHandle<QCPAxis> keyAxis, valueAxis;
  
  // stacked bars:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1);
  bars->setWidth(QCP::PixelLength { 50 });
  bars->setBrush(QColor(255, 0, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2);
  bars->setWidth(QCP::RatioLength { 0.05 });
  bars->setBrush(QColor(0, 255, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setWidth(0.25);
  bars->setBrush(QColor(0, 0, 255, 50));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  // stacked negative bars:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1n);
  bars->setWidth(QCP::PixelLength { 50 });
  bars->setBrush(QColor(255, 0, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2n);
  bars->setWidth(QCP::RatioLength { 0.05 });
  bars->setBrush(QColor(0, 255, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3n);
  bars->setWidth(0.25);
  bars->setBrush(QColor(0, 0, 255, 50));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  
  // stacked bars with swapped x and y axis:
  keyAxis = customPlot->yAxis;
  valueAxis = customPlot->xAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1);
  bars->setWidth(QCP::PixelLength { 50 });
  bars->setBrush(QColor(255, 0, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2);
  bars->setWidth(QCP::RatioLength { 0.05 });
  bars->setBrush(QColor(0, 255, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setWidth(0.25);
  bars->setBrush(QColor(0, 0, 255, 50));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  // stacked negative bars with swapped x and y axis:
  keyAxis = customPlot->yAxis;
  valueAxis = customPlot->xAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1n);
  bars->setWidth(QCP::PixelLength { 50 });
  bars->setBrush(QColor(255, 0, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2n);
  bars->setWidth(QCP::RatioLength { 0.05 });
  bars->setBrush(QColor(0, 255, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3n);
  bars->setWidth(0.25);
  bars->setBrush(QColor(0, 0, 255, 50));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  
  // stacked bars with base value offset:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1);
  bars->setBaseValue(2);
  bars->setWidth(QCP::PixelLength { 50 });
  bars->setBrush(QColor(255, 0, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2);
  bars->setWidth(QCP::RatioLength { 0.05 });
  bars->setBrush(QColor(0, 255, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setWidth(0.25);
  bars->setBrush(QColor(0, 0, 255, 50));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  // stacked negative bars with base value offset:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1n);
  bars->setBaseValue(2);
  bars->setWidth(QCP::PixelLength { 50 });
  bars->setBrush(QColor(255, 0, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2n);
  bars->setWidth(QCP::RatioLength { 0.05 });
  bars->setBrush(QColor(0, 255, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3n);
  bars->setWidth(0.25);
  bars->setBrush(QColor(0, 0, 255, 50));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  
  // stacked bars with negative base value offset:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1);
  bars->setBaseValue(-2);
  bars->setWidth(QCP::PixelLength { 50 });
  bars->setBrush(QColor(255, 0, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2);
  bars->setWidth(QCP::RatioLength { 0.05 });
  bars->setBrush(QColor(0, 255, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setWidth(0.25);
  bars->setBrush(QColor(0, 0, 255, 50));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  // stacked negative bars with negative base value offset:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1n);
  bars->setBaseValue(-2);
  bars->setWidth(QCP::PixelLength { 50 });
  bars->setBrush(QColor(255, 0, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2n);
  bars->setWidth(QCP::RatioLength { 0.05 });
  bars->setBrush(QColor(0, 255, 0, 50));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3n);
  bars->setWidth(0.25);
  bars->setBrush(QColor(0, 0, 255, 50));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));

  customPlot->rescaleAxes();
}

void MainWindow::setupBarsGroupTest(QCustomPlot *customPlot)
{
  QVector<double> datax = QVector<double>() << 2 << 5 << 8 << 11;
  QVector<double> datay1 = QVector<double>() << 0.2 << 0.3 << 0.4 << 0.5;
  QVector<double> datay2 = QVector<double>() << 0.5 << 0.4 << 0.3 << 0.2;
  QVector<double> datay3 = QVector<double>() << 0.1 << 0.2 << 0.1 << 0.2;
  
  QCPBarsGroup *group1 = new QCPBarsGroup(customPlot);
  QCPBarsGroup *group2 = new QCPBarsGroup(customPlot);
  QCPBars *bars;
  QCPHandle<QCPAxis> keyAxis, valueAxis;
  
  // 3 stacked bars:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1);
  bars->setBrush(QColor(255, 0, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2);
  bars->setBrush(QColor(0, 255, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setBrush(QColor(0, 0, 255, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  // 3 stacked bars:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1);
  bars->setBrush(QColor(255, 0, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2);
  bars->setBrush(QColor(0, 255, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setBrush(QColor(0, 0, 255, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  // 3 stacked bars:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1);
  bars->setBrush(QColor(255, 0, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2);
  bars->setBrush(QColor(0, 255, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setBrush(QColor(0, 0, 255, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group1));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 3))));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  
  // 2 stacked bars:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay1);
  bars->setBrush(QColor(255, 0, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group2));
  bars->setBaseValue(1);
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setBrush(QColor(0, 255, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group2));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  // 2 stacked bars:
  keyAxis = customPlot->xAxis;
  valueAxis = customPlot->yAxis;
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay3);
  bars->setBrush(QColor(255, 0, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group2));
  bars->setBaseValue(1);
  bars = keyAxis->axisRect()->add<QCPBars>(keyAxis, valueAxis).get();
  bars->setData(datax, datay2);
  bars->setBrush(QColor(0, 255, 0, 50));
  bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group2));
  qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 1))
      ->moveAbove(QCPHandle<QCPBars>(
          qobject_cast<QCPBars*>(customPlot->plottable(customPlot->plottableCount() - 2))));
  
  customPlot->rescaleAxes();
}

void MainWindow::setupLargeDataSetDelete(QCustomPlot *customPlot)
{
#if QT_VERSION >= QT_VERSION_CHECK(4, 8, 0)
  // create large initial set that would take long to clear as a whole:
  QElapsedTimer timer;
  timer.start();
  for (int n=0; n<50; ++n)
  {
    QCPGraph *g = customPlot->addGraph();
    QVector<double> keys(82000), values(82000);
    for (int i=0; i<82000; ++i)
    {
      keys[i] = i;
      values[i] = n+rand()/double(RAND_MAX)*0.3;
    }
    g->setData(keys, values, true);
  }
  qDebug() << "create" << timer.nsecsElapsed()/1e6 << "ms";
  customPlot->rescaleAxes();
  customPlot->replot(QCustomPlot::rpImmediateRefresh);
  
  timer.start();
  qDebug() << "cleared" << customPlot->clearPlottables() << "plottables";
  qDebug() << "remove" << timer.nsecsElapsed()/1e6 << "ms";
  
  customPlot->replot(QCustomPlot::rpImmediateRefresh);
  
  // create next set right away:
  for (int n=0; n<10; ++n)
  {
    QCPGraph *g = customPlot->addGraph();
    QVector<double> keys(5000), values(5000);
    for (int i=0; i<5000; ++i)
    {
      keys[i] = i;
      values[i] = n+rand()/double(RAND_MAX)*0.3;
    }
    g->setData(keys, values, true);
  }
  customPlot->rescaleAxes();
  customPlot->replot(QCustomPlot::rpImmediateRefresh);
#else
  qDebug() << Q_FUNC_INFO << "unavailable in Qt < 4.7";
#endif
}

void MainWindow::setupMultiValueGraph(QCustomPlot *customPlot)
{
  QCPGraph *g = customPlot->addGraph();
  
  QVector<double> x, y;
  x << 1 << 2 << 3 << 4 << 3 << 5 << 3; // three values at key 3, with exit point in center but out of order key data
  y << 1 << 1 << 2 << 3 << 4 << 3 << 3;
  g->setData(x, y);
  
  // now merge with second dataset which lies in same key range and has own multi-key:
  QVector<double> u, v;
  u << 2.5 << 2.6 << 3.5 << 3.5 << 3.5 << 3.6; // three values at key 3.5, with exit point in center
  v << 0   << 0   << 0   << 0.5 << 0.25 << 0;
  g->addData(u, v);
  
  customPlot->rescaleAxes();
  customPlot->replot();
}

void MainWindow::setupErrorBarTest(QCustomPlot *customPlot)
{
  customPlot->axisRect()->setMinimumMargins(QMargins(100, 100, 100, 100));
  QCPHandle<QCPAxis> keyAxis = customPlot->xAxis;
  QCPHandle<QCPAxis> valueAxis = customPlot->yAxis;
  
  QCPCurve *graph = keyAxis->axisRect()->add<QCPCurve>(keyAxis, valueAxis).get();
  graph->setData(QVector<double>() << 1 << 2 << 3 << 4 << 2.5 << -2, QVector<double>() << -2 << 0 << 1 << 2 << 1.5 << 1.2);
  //graph->setScatterStyle(QCPScatterStyle::ssCircle);
  
  QCPErrorBars *keyErrors = keyAxis->axisRect()->add<QCPErrorBars>(keyAxis, valueAxis).get();
  keyErrors->setDataPlottable(QCPHandle<QCPPlottable>(graph));
  keyErrors->setData(QVector<double>() << 0.2 << 0.4 << 1.6 << 0.8 << 0.2 << 0.2, QVector<double>() << 0.2 << 0.2 << 2.2 << 0.2 << 0.2 << 0.2);
  keyErrors->setErrorType(QCPErrorBars::etKeyError);
  QCPErrorBars *valueErrors = keyAxis->axisRect()->add<QCPErrorBars>(keyAxis, valueAxis).get();
  valueErrors->setDataPlottable(QCPHandle<QCPPlottable>(graph));
  valueErrors->setData(QVector<double>() << 0.2 << 0.4 << 1.6 << 0.8 << 0.2 << 0.2, QVector<double>() << 0.2 << 0.2 << 2.2 << 0.2 << 0.2 << 0.2);
  valueErrors->setErrorType(QCPErrorBars::etValueError);
  valueErrors->setSelectable(QCP::stMultipleDataRanges);
}

void MainWindow::setupDataSelectTest(QCustomPlot *customPlot)
{
  std::srand(1);
  customPlot->setSelectionRectMode(QCP::srmSelect);
  
  QCPGraph *g = customPlot->addGraph();
  int n = 10000;
  QVector<double> x, y;
  x << -6;
  y << 2;
  for (int i=0; i<n/2; ++i)
  {
    x << i/double(n/2-1)*4-5;
    if (std::rand()%(n/25) == 0)
      y << std::rand()/double(RAND_MAX)*7; // generate outliers (must be preserved in adaptive-sampling-algorithm)
    else
      y << qCos(std::rand()/double(RAND_MAX)*2*M_PI)*qSqrt(-2*qLn(std::rand()/double(RAND_MAX))) + 5*qSin(x[i]);
  }
  x << 0.5;
  y << 2;
  for (int i=0; i<n/2; ++i)
  {
    x << i/double(n/2-1)*4+1;
    if (std::rand()%(n/25) == 0)
      y << std::rand()/double(RAND_MAX)*7; // generate outliers (must be preserved in adaptive-sampling-algorithm)
    else
      y << qCos(std::rand()/double(RAND_MAX)*2*M_PI)*qSqrt(-2*qLn(std::rand()/double(RAND_MAX))) + qSin(5*x[i]);
  }
  x << 6;
  y << -1;
  g->setData(x, y);
  g->setScatterStyle(QCPScatterStyle::ssPlus);
  g->setLineStyle(QCPGraph::lsLine);
  g->selectionDecorator()->setPen(QPen(Qt::red));
  g->selectionDecorator()->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle, QCP::PixelLength { double(Qt::red) }));
  g->selectionDecorator()->setUsedScatterProperties(QCPScatterStyle::spPen|QCPScatterStyle::spShape);
  g->setSelectable(QCP::stMultipleDataRanges);
  
  //g->setBrush(QBrush(QColor(100, 0, 255, 90)));
  //g->selectionDecorator()->setBrush(QBrush(QColor(255, 0, 50, 60)));
  
  QCPCurve *curve = customPlot->add<QCPCurve>().get();
  curve->addData(QVector<double>() << 1 << 2 << 3 << 4 << 3 << 2 << 1, QVector<double>() << 5 << 4 << 7 << 8 << 2 << 1 << 1);
  curve->setScatterStyle(QCPScatterStyle::ssPlus);
  curve->selectionDecorator()->setPen(QPen(Qt::red));
  curve->selectionDecorator()->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle, QCP::PixelLength { double(Qt::red) }));
  curve->selectionDecorator()->setUsedScatterProperties(QCPScatterStyle::spPen|QCPScatterStyle::spShape);
  curve->setSelectable(QCP::stMultipleDataRanges);
  
  QCPStatisticalBox *statBox = customPlot->add<QCPStatisticalBox>().get();
  statBox->addData(QCPStatisticalBoxData { .key = 10, .minimum = 1, .lowerQuartile = 3, .median = 3.5, .upperQuartile = 5, .maximum = 7 });
  statBox->addData(QCPStatisticalBoxData { .key = 11, .minimum = 2, .lowerQuartile = 3.5, .median = 5, .upperQuartile = 6, .maximum = 7.5 }, QVector<double>() << 0 << 0.5 << 7.9 << 9 << 11);
  statBox->addData(QCPStatisticalBoxData { .key = 12, .minimum = 3, .lowerQuartile = 4, .median = 5, .upperQuartile = 6.5, .maximum = 9 });
  statBox->setSelectable(QCP::stMultipleDataRanges);
  
  QCPBars *bars = customPlot->add<QCPBars>().get();
  bars->addData(13, 1);
  bars->addData(14, 2);
  bars->addData(15, 3);
  bars->setSelectable(QCP::stMultipleDataRanges);
  
  QCPFinancial *financial = customPlot->add<QCPFinancial>().get();
  financial->addData(QCPFinancialData { .key = 16, .open = 1, .high = 3, .low = 0, .close = 2.2 });
  financial->addData(QCPFinancialData { .key = 17, .open = 2, .high = 3.5, .low = 1.2, .close = 3.2 });
  financial->addData(QCPFinancialData { .key = 18, .open = 3, .high = 7, .low = 2, .close = 6 });
  financial->setTwoColored(true);
  financial->setChartStyle(QCPFinancial::csCandlestick);
  financial->setSelectable(QCP::stMultipleDataRanges);
  
  customPlot->rescaleAxes();
}

void MainWindow::setupScatterSkipTest(QCustomPlot *customPlot)
{
  QCPCurve *c = customPlot->add<QCPCurve>().get();
  c->setLineStyle(QCPCurve::lsLine);
  c->setScatterStyle(QCPScatterStyle::ssPlus);
  c->setScatterSkip(4);
  int n = 1000;
  for (int i=0; i<n; ++i)
    c->addData(qCos(i/double(n)*10*M_PI)*i/double(n)*2+2, qSin(i/double(n)*10*M_PI)*i/double(n)*2);
  
  QCPGraph *g = customPlot->add<QCPGraph>().get();
  n = 10000;
  QVector<double> x, y;
  x << -6;
  y << 2;
  for (int i=0; i<n/2; ++i)
  {
    x << i/double(n/2-1)*4-5;
    if (std::rand()%(n/25) == 0)
      y << std::rand()/double(RAND_MAX)*7; // generate outliers (must be preserved in adaptive-sampling-algorithm)
    else
      y << qCos(std::rand()/double(RAND_MAX)*2*M_PI)*qSqrt(-2*qLn(std::rand()/double(RAND_MAX))) + 5*qSin(x[i]);
  }
  g->setData(x, y);
  g->setScatterStyle(QCPScatterStyle::ssPlus);
  g->setScatterSkip(4);
  
  customPlot->rescaleAxes();
}

void MainWindow::setupTimeZoneTest(QCustomPlot *customPlot)
{
# if QT_VERSION >= QT_VERSION_CHECK(5, 2, 0)
  QSharedPointer<QCPAxisTickerDateTime> ticker(new QCPAxisTickerDateTime);
  customPlot->xAxis->setTicker(ticker);
  QCPGraph *graph = customPlot->addGraph();
  
  double timeStamp = 1577883600; // Wednesday, January 1, 2020 13:00:00 (UTC)
  graph->setData({timeStamp+3600*0, timeStamp+3600*1, timeStamp+3600*2, timeStamp+3600*3}, {1.0, 2.0, 2.5, 2.75});
  
  ticker->setDateTimeFormat("yyyy-MM-dd\nhh:mm:ss");
  ticker->setTickOrigin(QDateTime(QDate(2020, 1, 15), QTime(17, 17, 17), QTimeZone("UTC")));
  //qDebug() << QTimeZone::availableTimeZoneIds();
  ticker->setTimeZone(QTimeZone("Europe/Berlin"));
  
  customPlot->xAxis->rescale();
  customPlot->xAxis->scaleRange(1.1);
# endif
}

void MainWindow::setupPolarAxisTest(QCustomPlot *customPlot)
{
  presetInteractive(customPlot);
  customPlot->setPlottingHint(QCP::phCacheLabels, true);
  customPlot->plotLayout()->clear();
  QCPPolarArea *area = new QCPPolarArea(customPlot);
  customPlot->plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area));
  QCPPolarAxisAngular *polarAxis = area->angularAxis();
  QSharedPointer<QCPAxisTickerPi> ticker(new QCPAxisTickerPi);
  ticker->setPiValue(180);
  ticker->setTickCount(8);
  polarAxis->setTicker(ticker);
  polarAxis->setRangeDraggable(true);
  polarAxis->setTickLabelMode(QCPPolarAxisAngular::lmUpright);
  
  area->radialAxis()->setTickLabelMode(QCPPolarAxisRadial::lmUpright);
  //area->radialAxis()->setScale(QCPScale::log());
  //area->radialAxis()->setTicker(QSharedPointer<QCPAxisTicker>(new QCPAxisTickerLog));
  //area->radialAxis()->setRange(0.001, 1e1);
  area->radialAxis()->setTickLabelRotation(QCP::Degrees { 0 });
  area->radialAxis()->setAngle(QCP::Degrees { 45 });
  
  area->grid()->setAngularPen(QPen(QColor(200, 200, 200), 0, Qt::SolidLine));
  area->grid()->setSubGridType(QCPPolarGrid::gtAll);
  //area->radialAxis()->setRangeReversed(true);
  
  QCPPolarGraph *g1 = area->add<QCPPolarGraph>().get();
  QCPPolarGraph *g2 = area->add<QCPPolarGraph>().get();
  g2->setPen(QPen(QColor(255, 150, 20)));
  g2->setBrush(QColor(255, 150, 20, 50));
  g1->setScatterStyle(QCPScatterStyle::ssStar);
  for (int i=0; i<360; ++i)
  {
    g1->addData(i, qSin(i/360.0*M_PI*8)*8+1);
    g2->addData(i, qSin(i/360.0*M_PI*6)*2);
  }
  area->radialAxis()->rescale();
  
  /*
  QTimer *timer = new QTimer(this);
  connect(timer, SIGNAL(timeout()), this, SLOT(tickLabelTestTimerSlot()));
  timer->start(2000);
  */
  //connect(customPlot, SIGNAL(mouseMove(QMouseEvent*)), this, SLOT(mouseMoveRotateAngularTickLabels(QMouseEvent*)));
}

void MainWindow::setupAdaptiveSamplingTest(QCustomPlot *customPlot)
{
  std::srand(1);
  QCPGraph *g = customPlot->addGraph();
  int n = 200000;
  QVector<double> x, y;
  x << -6;
  y << 2;
  for (int i=0; i<n/2; ++i)
  {
    x << i/double(n/2-1)*4-5;
    if (std::rand()%(n/25) == 0)
      y << std::rand()/double(RAND_MAX)*7; // generate outliers (must be preserved in adaptive-sampling-algorithm)
    else
      y << qCos(std::rand()/double(RAND_MAX)*2*M_PI)*qSqrt(-2*qLn(0.001+std::rand()/double(RAND_MAX))) + 5*qSin(x[i]);
  }
  x << 0.5;
  y << 2;
  for (int i=0; i<n/2; ++i)
  {
    x << i/double(n/2-1)*4+1;
    if (std::rand()%(n/25) == 0)
      y << std::rand()/double(RAND_MAX)*7; // generate outliers (must be preserved in adaptive-sampling-algorithm)
    else
      y << qCos(std::rand()/double(RAND_MAX)*2*M_PI)*qSqrt(-2*qLn(0.001+std::rand()/double(RAND_MAX))) + qSin(5*x[i]);
  }
  x << 6;
  y << -1;
  g->setData(x, y);
  //g->setScatterStyle(QCPScatterStyle::ssPlus);
  //g->setLineStyle(QCPGraph::lsNone);
  g->setAdaptiveSampling(true);
  
  customPlot->setPlottingHint(QCP::phFastPolylines, true);
  customPlot->rescaleAxes();
  customPlot->xAxis->scaleRange(1, customPlot->xAxis->range().center());
  customPlot->yAxis->scaleRange(1, customPlot->yAxis->range().center());
}

void MainWindow::setupOneColumnMultiGraphTest(QCustomPlot *customPlot)
{
  const int n = 500000;

  // Graph 1: one-column QCPGraph with owning std::vector<double>
  auto *g1 = customPlot->add<QCPGraph>().get();
  {
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i) {
      keys[i] = i / static_cast<double>(n) * 10.0 - 5.0;
      values[i] = qSin(keys[i] * 3) * qExp(-keys[i] * keys[i] / 8.0);
    }
    g1->setData(keys, values);
  }
  g1->setPen(QPen(Qt::blue, 1.5));

  // Graph 2: one-column QCPGraph with float values (no double conversion)
  auto *g2 = customPlot->add<QCPGraph>().get();
  {
    std::vector<double> keys(n);
    std::vector<float> values(n);
    for (int i = 0; i < n; ++i) {
      keys[i] = i / static_cast<double>(n) * 10.0 - 5.0;
      values[i] = static_cast<float>(qCos(keys[i] * 5) * 0.5 / (1.0 + keys[i] * keys[i]));
    }
    std::vector<std::vector<float>> columns(1);
    columns[0] = std::move(values);
    g2->setData(std::move(keys), std::move(columns));
  }
  g2->setPen(QPen(Qt::red, 1.5));

  // Graph 3: one-column QCPGraph with a shared data source
  auto shared = [&] {
    std::vector<double> keys(n / 10);
    std::vector<int> values(n / 10);
    for (int i = 0; i < n / 10; ++i) {
      keys[i] = i / static_cast<double>(n / 10) * 10.0 - 5.0;
      values[i] = static_cast<int>(100 * qSin(keys[i] * 2));
    }
    std::vector<std::vector<int>> columns(1);
    columns[0] = std::move(values);
    return std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<int>>>(
        std::move(keys), std::move(columns));
  }();
  auto *g3 = customPlot->add<QCPGraph>().get();
  g3->setDataSource(shared);
  g3->setPen(QPen(QColor(0, 180, 0), 1.0));

  // Graph 4: a one-column graph from addGraph, for visual comparison
  QCPGraph *gLegacy = customPlot->addGraph();
  {
    QVector<double> x(n / 5), y(n / 5);
    for (int i = 0; i < n / 5; ++i) {
      x[i] = i / static_cast<double>(n / 5) * 10.0 - 5.0;
      y[i] = 0.3 * qSin(x[i] * 7);
    }
    gLegacy->setData(x, y);
  }
  gLegacy->setPen(QPen(QColor(200, 100, 0), 1.0, Qt::DashLine));

  customPlot->rescaleAxes();
  customPlot->xAxis->scaleRange(1.1, customPlot->xAxis->range().center());
  customPlot->yAxis->scaleRange(1.2, customPlot->yAxis->range().center());
}

void MainWindow::setupArrayColorMapTest(QCustomPlot *customPlot)
{
  // Non-uniform x spacing with two gaps, 50 frequency bins
  // Simulates satellite data: 3 contiguous segments separated by gaps
  const int ny = 50;
  std::vector<double> x, y(ny), z;

  for (int j = 0; j < ny; ++j)
    y[j] = j * 0.5;

  auto addSegment = [&](double x0, double x1, double dx, auto zFunc) {
    for (double xv = x0; xv <= x1; xv += dx)
    {
      x.push_back(xv);
      for (int j = 0; j < ny; ++j)
        z.push_back(zFunc(xv, y[j]));
    }
  };

  // Segment 1: x = [0, 5], dense (dx=0.05), sin pattern
  addSegment(0.0, 5.0, 0.05, [](double xv, double yv) {
    return qSin(xv * 1.2) * qCos(yv * 0.3);
  });

  // GAP: x = 5 to 15 (no data)

  // Segment 2: x = [15, 25], medium (dx=0.1), different pattern
  addSegment(15.0, 25.0, 0.1, [](double xv, double yv) {
    return qSin(xv * 0.4) * qSin(yv * 0.2);
  });

  // GAP: x = 25 to 40 (no data)

  // Segment 3: x = [40, 50], coarser (dx=0.2), exponential decay
  addSegment(40.0, 50.0, 0.2, [](double xv, double yv) {
    return qExp(-(xv - 45.0) * (xv - 45.0) / 20.0) * qSin(yv * 0.5);
  });

  auto *cm = customPlot->add<QCPColorMap>().get();
  cm->setData(std::move(x), std::move(y), std::move(z));
  cm->setGapThreshold(3.0);
  cm->rescaleDataRange(true);

  auto *colorScale = new QCPColorScale(customPlot);
  customPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(colorScale));
  cm->setColorScale(QCPHandle<QCPColorScale>(colorScale));

  // Set gradient after colorScale (setColorScale overwrites the gradient)
  QCPColorGradient gradient(QCPColorGradient::gpJet);
  gradient.setNanHandling(QCPColorGradient::nhTransparent);
  cm->setGradient(gradient);

  // Add a line plot on top to verify z-ordering
  QCPGraph* graph = customPlot->addGraph();
  graph->setPen(QPen(Qt::red, 2));
  QVector<double> gx(200), gy(200);
  for (int i = 0; i < 200; ++i)
  {
    gx[i] = i * 50.0 / 199.0;
    gy[i] = 12.5 + 10.0 * qSin(gx[i] * 0.3);
  }
  graph->setData(gx, gy);

  customPlot->rescaleAxes();
  customPlot->xAxis->scaleRange(1.05, customPlot->xAxis->range().center());
  customPlot->yAxis->scaleRange(1.05, customPlot->yAxis->range().center());
}

void MainWindow::presetInteractive(QCustomPlot *customPlot)
{
  customPlot->setInteractions(QCP::iRangeDrag|
                              QCP::iRangeZoom|
                              QCP::iSelectAxes|
                              QCP::iSelectItems|
                              QCP::iSelectLegend|
                              QCP::iSelectPlottables|
                              QCP::iSelectOther|
                              QCP::iMultiSelect);
  if (customPlot->axisRect())
  {
    customPlot->axisRect()->setRangeDrag(Qt::Horizontal|Qt::Vertical);
    customPlot->axisRect()->setRangeZoom(Qt::Horizontal|Qt::Vertical);
  }
  connect(customPlot, SIGNAL(mousePress(QMouseEvent*)), this, SLOT(selectionRectChooser(QMouseEvent*)), Qt::UniqueConnection);
}

void MainWindow::labelItemAnchors(QCPItem *item, int fontSize, bool circle, bool labelBelow)
{
  const auto anchors = item->anchors();
  for (int i=0; i<anchors.size(); ++i)
  {
    if (circle)
    {
      QCPItemEllipse *circ = item->parentPlot()->add<QCPItemEllipse>();
      circ->topLeft->set(anchors.at(i) + QCP::PixelOffset { -4, -4 });
      circ->bottomRight->set(anchors.at(i) + QCP::PixelOffset { 4, 4 });
      QPen p(Qt::blue, 0, Qt::CustomDashLine);
#if (QT_VERSION >= QT_VERSION_CHECK(4, 8, 0)) // Qt 4.8 changed the meaning of this completely...
      p.setDashPattern(QVector<qreal>()<<2<<1);
#else
      p.setDashPattern(QVector<qreal>()<<1<<3);
#endif
      circ->setPen(p);
      if (dynamic_cast<QCPItemPosition*>(anchors.at(i).get()))
      {
        QCPItemEllipse *circ2 = item->parentPlot()->add<QCPItemEllipse>();
        circ2->topLeft->set(anchors.at(i) + QCP::PixelOffset { -2.5, -2.5 });
        circ2->bottomRight->set(anchors.at(i) + QCP::PixelOffset { 2.5, 2.5 });
        circ2->setPen(Qt::NoPen);
        circ2->setBrush(Qt::blue);
      }
    }
    if (fontSize > 0)
    {
      QCPItemText *label = item->parentPlot()->add<QCPItemText>();
      label->setFont(QFont(font().family(), fontSize));
      label->setColor(Qt::blue);
      label->setText(QString("%2 (%1)").arg(i).arg(anchors.at(i)->name()));
      label->position->set(anchors.at(i)
                           + QCP::PixelOffset { 0, double(circle ? fontSize * 2 * (labelBelow ? 1 : -1) : 0) });
      label->setTextAlignment(Qt::AlignCenter);
    }
  }
}

void MainWindow::showSelectTestColorMap(QCustomPlot *customPlot)
{
  QImage colorMap(customPlot->axisRects().first()->size(), QImage::Format_RGB32);
  colorMap.fill(QColor(Qt::blue).rgb());
  int offsetx = customPlot->axisRects().first()->left();
  int offsety = customPlot->axisRects().first()->top();
  // for items:
  for (int i=0; i<customPlot->itemCount(); ++i)
  {
    QCPItem *item = customPlot->item(i);
    for (int y=0; y<colorMap.height(); ++y)
    {
      QRgb *p = reinterpret_cast<QRgb*>(colorMap.scanLine(y));
      for (int x=0; x<colorMap.width(); ++x)
      {
        double dist = item->selectTest(QPointF(x+offsetx, y+offsety), false);
        if (dist >= 0)
        {
          int r = qRed(p[x]);
          int g = qGreen(p[x]);
          int b = qBlue(p[x]);
          r += int(255.0/(dist*0.25+1.0));
          b += int(-255.0/(dist*0.25+1.0));
          if (qAbs(dist-customPlot->selectionTolerance().px) < 0.5)
            g += 255;
          p[x] = qRgb(qBound(0, r, 255), qBound(0, g, 255), qBound(0, b, 255));
        }
      }
    }
  }
  // for plottables:
  for (int i=0; i<customPlot->plottableCount(); ++i)
  {
    QCPPlottable *plottable = customPlot->plottable(i);
    for (int y=0; y<colorMap.height(); ++y)
    {
      QRgb *p = reinterpret_cast<QRgb*>(colorMap.scanLine(y));
      for (int x=0; x<colorMap.width(); ++x)
      {
        double dist = plottable->selectTest(QPointF(x+offsetx, y+offsety), false);
        if (dist >= 0)
        {
          int r = qRed(p[x]);
          int g = qGreen(p[x]);
          int b = qBlue(p[x]);
          r += int(255.0/(dist*0.25+1.0));
          b += int(-255.0/(dist*0.25+1.0));
          if (qAbs(dist-customPlot->selectionTolerance().px) < 0.5)
            g += 255;
          p[x] = qRgb(qBound(0, r, 255), qBound(0, g, 255), qBound(0, b, 255));
        }
      }
    }
  }
  // set as plot background:
  customPlot->axisRects().first()->setBackground(QPixmap::fromImage(colorMap), false);
}

void MainWindow::setupTestbed(QCustomPlot *customPlot)
{
  Q_UNUSED(customPlot)
}

void MainWindow::setupIntegerTickStepCase(QCustomPlot *customPlot)
{
  QSharedPointer<QCPAxisTickerFixed> ticker(new QCPAxisTickerFixed);
  ticker->setTickStep(5.0);
  ticker->setScaleStrategy(QCPAxisTickerFixed::ssMultiples);
  
  customPlot->xAxis->setTicker(ticker);
  customPlot->yAxis->setTicker(ticker);
}

void MainWindow::selectionRectChooser(QMouseEvent *event)
{
  if (event->button() == Qt::RightButton)
  {
    if (event->modifiers().testFlag(Qt::ShiftModifier))
      mCustomPlot->setSelectionRectMode(QCP::srmZoom);
    else
      mCustomPlot->setSelectionRectMode(QCP::srmSelect);
  } else
    mCustomPlot->setSelectionRectMode(QCP::srmNone);
}

void MainWindow::tracerTestMouseMove(QMouseEvent *event)
{
  tracerTestTracer->setGraphKey(mCustomPlot->xAxis->pixelToCoord(event->pos().x()));
  mCustomPlot->replot();
}

void MainWindow::selectTestColorMapRefresh()
{
  showSelectTestColorMap(mCustomPlot);
}

void MainWindow::mouseMoveRotateTickLabels(QMouseEvent *event)
{
  mCustomPlot->xAxis->setTickLabelRotation(QCP::Degrees { event->pos().y()-mCustomPlot->height()/2.0 });
  mCustomPlot->yAxis->setTickLabelRotation(QCP::Degrees { event->pos().y()-mCustomPlot->height()/2.0 });
  mCustomPlot->yAxis2->setTickLabelRotation(QCP::Degrees { event->pos().x()-mCustomPlot->width()/2.0 });
  mCustomPlot->xAxis2->setTickLabelRotation(QCP::Degrees { event->pos().x()-mCustomPlot->width()/2.0 });
  mCustomPlot->replot();
}

void MainWindow::mouseMoveRotateAngularTickLabels(QMouseEvent *event)
{
  if (QCPPolarArea *area = qobject_cast<QCPPolarArea*>(mCustomPlot->plotLayout()->element(0, 0)))
  {
    QCPPolarAxisAngular *polarAxis = area->angularAxis();
    //polarAxis->setTickLabelRotation(QCP::Degrees { event->pos().x()-mCustomPlot->width()/2.0 });
    polarAxis->setAngle(QCP::Degrees { std::atan2(event->pos().y()-mCustomPlot->height()/2.0, event->pos().x()-mCustomPlot->width()/2.0)/M_PI*180.0 });
  }
  mCustomPlot->replot();
}

void MainWindow::tickLabelTestTimerSlot()
{
  mCustomPlot->setPlottingHint(QCP::phCacheLabels, !mCustomPlot->plottingHints().testFlag(QCP::phCacheLabels));
  ui->statusBar->showMessage(mCustomPlot->plottingHints().testFlag(QCP::phCacheLabels) ? "Cached" : "Not Cached");
  mCustomPlot->replot();
}

void MainWindow::setupMultiAxisRectInteractionsMouseMove(QMouseEvent *event)
{
  foreach(QCPAxisRect *r, mCustomPlot->axisRects())
    r->setBackground(Qt::NoBrush);
  if (QCPAxisRect *ar = mCustomPlot->axisRectAt(event->pos()))
    ar->setBackground(QColor(230, 230, 230));
  mCustomPlot->replot();
}

void MainWindow::daqPerformanceDataSlot()
{
  static qint64 start = qint64(QCPAxisTickerDateTime::dateTimeToKey(QDateTime::currentDateTime())*1000);
  qint64 currentMillisecond = qint64(QCPAxisTickerDateTime::dateTimeToKey(QDateTime::currentDateTime())*1000) - start;
  static qint64 lastMillisecond = currentMillisecond;
  static int ptsInThisMillisecond = 0;
  if (lastMillisecond != currentMillisecond)
  {
    ptsInThisMillisecond = 0;
    lastMillisecond = currentMillisecond;
  }
  static int dir = 1;
  static bool grow = true;
  if (mCustomPlot->graph()->dataCount() > 100000)
    grow = false;
  
  if (std::rand()%100000 < 100)
  {
    if (grow)
    {
      if (std::rand()%1000 < 280)
        dir = -1;
      else
        dir = 1;
    } else
    {
      if (std::rand()%1000 < 450)
        dir = -1;
      else
        dir = 1;
    }
  }
  if (dir == 1)
  {
    if (ptsInThisMillisecond < 100)
    {
      ptsInThisMillisecond++;
      double x = currentMillisecond/1000.0 + ptsInThisMillisecond/1e6;
      double y = qSin(x*10)*qCos(x/2.0);
      mCustomPlot->graph(0)->addData(x,y+qSin(ptsInThisMillisecond*10)*0.001);
      mCustomPlot->graph(0)->addData(-x,y+qSin(ptsInThisMillisecond*10)*0.001);
    }
  } else
  {
    auto graph = mCustomPlot->graph(0);
    if (std::rand()%10 < 1)
      graph->removeDataBefore(graph->dataMainKey(0)+0.00000001);
    else
    {
      const double lastKey = graph->dataMainKey(graph->dataCount()-1);
      graph->removeData(lastKey, lastKey);
    }
    if (graph->dataCount() == 0)
      qApp->quit();
  }
}

void MainWindow::daqPerformanceReplotSlot()
{
  static bool hasRescaled = false;
  if (!hasRescaled)
  {
    mCustomPlot->rescaleAxes();
    hasRescaled = true;
  }
  mCustomPlot->replot();
  
  int dataPoints = mCustomPlot->graph(0)->dataCount();
  static int lastDataPoints = dataPoints;
  qint64 now = qint64(QCPAxisTickerDateTime::dateTimeToKey(QDateTime::currentDateTime())*1000);
  static qint64 lastT = now;
  static QString dataPointFrequency("0 Hz");
  if (now-lastT > 1000)
  {
    dataPointFrequency = QString::number((dataPoints-lastDataPoints)/double(now-lastT)*1000.0)+" Hz";
    lastT = now;
    lastDataPoints = dataPoints;
  }
  ui->statusBar->showMessage(QString("Data Points: %1, Data Frequency: %2").arg(dataPoints).arg(dataPointFrequency));
}

void MainWindow::colorMapMouseMove(QMouseEvent *event)
{
  if (QCPColorMap *map = qobject_cast<QCPColorMap*>(mCustomPlot->plottable(0)))
  {
    double keyCoord = map->keyAxis()->pixelToCoord(map->keyAxis()->orientation()==Qt::Horizontal ? event->pos().x() : event->pos().y());
    double valueCoord = map->valueAxis()->pixelToCoord(map->valueAxis()->orientation()==Qt::Horizontal ? event->pos().x() : event->pos().y());
    int ik, iv;
    {
    const QCP::CellIndex qcpCell = map->data()->coordToCell(QCP::Data { keyCoord, valueCoord });
    ik = qcpCell.key;
    iv = qcpCell.value;
}
    map->data()->fill(0);
    map->data()->setCell(QCP::CellIndex { ik, iv }, 1);
    map->rescaleDataRange(true);
    
    double ck, cv;
    {
    const QCP::Data qcpCoord = map->data()->cellToCoord(QCP::CellIndex { ik, iv });
    ck = qcpCoord.x;
    cv = qcpCoord.y;
}
    if (mCustomPlot->itemCount() == 0)
    {
      QCPItemTracer *t = mCustomPlot->add<QCPItemTracer>();
      t->position->setType(QCPItemPosition::ptPlotCoords);
      t->position->set(QCP::Data { ck, cv });
      t->position->setAxes(map->keyAxis(), map->valueAxis());
      t->setClipToAxisRect(false);
      t->setStyle(QCPItemTracer::tsCircle);
      t->setPen(QPen(Qt::red));
    } else if (QCPItemTracer *t = qobject_cast<QCPItemTracer*>(mCustomPlot->item(0)))
      t->position->set(QCP::Data { ck, cv });
    
    mCustomPlot->replot();
  }
}

void MainWindow::testbedMouseClick(QMouseEvent *event)
{
  Q_UNUSED(event)
}

void MainWindow::setupMultiGraphComparisonTest(QCustomPlot *customPlot)
{
    const int numComponents = 10;
    const int numPoints = 100000;

    std::vector<double> keys(numPoints);
    std::vector<std::vector<double>> allValues(numComponents, std::vector<double>(numPoints));
    for (int i = 0; i < numPoints; ++i) {
        keys[i] = i * 0.001; // 0 to 100
        for (int c = 0; c < numComponents; ++c) {
            double phase = c * 0.7;
            double amplitude = 1.0 + c * 0.3;
            allValues[c][i] = amplitude * std::sin(keys[i] * (1.0 + c * 0.2) + phase);
        }
    }

    QList<QColor> colors = {
        QColor(31, 119, 180),  QColor(255, 127, 14), QColor(44, 160, 44),
        QColor(214, 39, 40),   QColor(148, 103, 189), QColor(140, 86, 75),
        QColor(227, 119, 194), QColor(127, 127, 127), QColor(188, 189, 34),
        QColor(23, 190, 207)
    };

    // --- Layout: two axis rects side by side, each with an inset legend ---
    customPlot->setAutoAddPlottableToLegend(false);
    customPlot->plotLayout()->clear();
    auto* leftRect = new QCPAxisRect(customPlot);
    auto* rightRect = new QCPAxisRect(customPlot);
    customPlot->plotLayout()->addElement(0, 0, std::unique_ptr<QCPAxisRect>(leftRect));
    customPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPAxisRect>(rightRect));

    auto* leftLegend = new QCPLegend();
    leftRect->insetLayout()->addElement(std::unique_ptr<QCPLegend>(leftLegend), Qt::AlignTop | Qt::AlignRight);
    leftLegend->setLayer("legend");

    auto* rightLegend = new QCPLegend();
    rightRect->insetLayout()->addElement(std::unique_ptr<QCPLegend>(rightLegend), Qt::AlignTop | Qt::AlignRight);
    rightLegend->setLayer("legend");

    // --- Left plot: 10 separate one-column QCPGraph ---
    for (int c = 0; c < numComponents; ++c) {
        auto* graph = leftRect->axis(QCPAxis::atBottom)->axisRect()->add<QCPGraph>(
                leftRect->axis(QCPAxis::atBottom), leftRect->axis(QCPAxis::atLeft)).get();
        graph->setData(std::vector<double>(keys), std::vector<double>(allValues[c]));
        graph->setPen(QPen(colors[c], 1.0));
        graph->setName(QString("comp %1").arg(c));
        graph->addToLegend(QCPHandle<QCPLegend>(leftLegend));
    }
    leftRect->axis(QCPAxis::atBottom)->setRange(0, 100);
    leftRect->axis(QCPAxis::atLeft)->setRange(-5, 5);

    // --- Right plot: 1 QCPGraph ---
    auto* mg = rightRect->axis(QCPAxis::atBottom)->axisRect()->add<QCPGraph>(
            rightRect->axis(QCPAxis::atBottom), rightRect->axis(QCPAxis::atLeft)).get();
    mg->setData(std::vector<double>(keys), std::vector<std::vector<double>>(allValues));
    mg->setComponentColors(colors);
    QStringList names;
    for (int c = 0; c < numComponents; ++c)
        names << QString("comp %1").arg(c);
    mg->setComponentNames(names);
    mg->setName("B field");
    mg->addToLegend(QCPHandle<QCPLegend>(rightLegend));

    rightRect->axis(QCPAxis::atBottom)->setRange(0, 100);
    rightRect->axis(QCPAxis::atLeft)->setRange(-5, 5);

    customPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables | QCP::iSelectLegend);
    customPlot->replot();
}

void MainWindow::setupWaterfallTest(QCustomPlot *customPlot)
{
    // 20 stations at irregular distances — mimics a real seismic network
    const QVector<double> stationDistances = {
        12, 18, 31, 42, 55, 63, 78, 89, 105, 114,
        138, 152, 171, 190, 208, 235, 267, 310, 358, 420
    };
    QStringList stationNames;
    for (int i = 0; i < stationDistances.size(); ++i)
        stationNames << QString("STA%1").arg(i + 1, 2, 10, QChar('0'));

    const double sampleRate = 100.0;
    const double duration = 80.0;
    const double pWaveVelocity = 6.0;
    const double sWaveVelocity = 3.5;
    const int nSamples = static_cast<int>(duration * sampleRate);

    std::vector<double> keys(nSamples);
    for (int i = 0; i < nSamples; ++i)
        keys[i] = i / sampleRate;

    std::vector<std::vector<double>> vals(stationDistances.size());
    for (int s = 0; s < stationDistances.size(); ++s) {
        vals[s].resize(nSamples);
        double dist = stationDistances[s];
        double pArrival = dist / pWaveVelocity;
        double sArrival = dist / sWaveVelocity;
        double pFreq = 3.0 + 0.8 * sin(s * 1.3);   // vary per station
        double sFreq = 1.5 + 0.4 * cos(s * 0.9);
        double pDecay = 1.2 + 0.3 * (s % 3);
        double sDecay = 0.6 + 0.15 * (s % 5);
        double pAmp = 0.6 + 0.4 * exp(-dist / 500.0);  // geometric spreading
        double sAmp = 1.0;

        for (int i = 0; i < nSamples; ++i) {
            double t = keys[i];
            double noise = 0.03 * sin(17.1 * t + s * 2.7) * cos(11.3 * t + s);

            double pSignal = 0.0;
            double dtP = t - pArrival;
            if (dtP > 0)
                pSignal = pAmp * exp(-pDecay * dtP) * sin(2.0 * std::numbers::pi * pFreq * dtP);

            double sSignal = 0.0;
            double dtS = t - sArrival;
            if (dtS > 0)
                sSignal = sAmp * exp(-sDecay * dtS) * sin(2.0 * std::numbers::pi * sFreq * dtS);

            vals[s][i] = pSignal + sSignal + noise;
        }
    }

    auto* wf = customPlot->add<QCPWaterfallGraph>().get();
    wf->setData(std::move(keys), std::move(vals));
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets(stationDistances);
    wf->setNormalize(true);
    wf->setGain(15.0);
    wf->setComponentNames(stationNames);

    auto ticker = QSharedPointer<QCPAxisTickerText>(new QCPAxisTickerText);
    for (int i = 0; i < stationDistances.size(); ++i)
        ticker->addTick(stationDistances[i], QString("%1 km").arg(stationDistances[i]));
    customPlot->yAxis->setTicker(ticker);
    customPlot->yAxis->setLabel("Epicentral Distance (km)");
    customPlot->xAxis->setLabel("Time (s)");
    customPlot->xAxis->setRange(0, duration);

    wf->setSelectable(QCP::stMultipleDataRanges);

    customPlot->yAxis->rescale();
    customPlot->legend->setVisible(true);
    customPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables | QCP::iSelectLegend);
    customPlot->replot();
}

void MainWindow::showReplotTime()
{
  static QDateTime lastShow = QDateTime::fromMSecsSinceEpoch(0);
  if (lastShow.msecsTo(QDateTime::currentDateTime()) > 100) // only update status bar label at most every 100ms
  {
    mStatusBarLabel->setText(QString("%1 ms (avg %2 ms)").arg(mCustomPlot->replotTime(false), 0, 'f', 1).arg(mCustomPlot->replotTime(true), 0, 'f', 1));
    lastShow = QDateTime::currentDateTime();
  }
}
