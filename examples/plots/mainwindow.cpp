/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                            **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
**           Author: Emanuel Eichhammer                                   **
**  Website/Contact: https://www.qcustomplot.com/                         **
**             Date: 06.11.22                                             **
**          Version: 2.1.1                                                **
****************************************************************************/

/************************************************************************************************************
**                                                                                                         **
**  This is the example code for QCustomPlot.                                                              **
**                                                                                                         **
**  It demonstrates basic and some advanced capabilities of the widget. The interesting code is inside     **
**  the "setup(...)Demo" functions of MainWindow.                                                          **
**                                                                                                         **
**  In order to see a demo in action, call the respective "setup(...)Demo" function inside the             **
**  MainWindow constructor. Alternatively you may call setupDemo(i) where i is the index of the demo       **
**  you want (for those, see MainWindow constructor comments). Run with --shots <directory> to write       **
**  every demo to a PNG for the website.                                                                   **
**                                                                                                         **
*************************************************************************************************************/

#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QMessageBox>
#include <QMetaEnum>

#ifndef NEOQCP_EXAMPLE_SOURCE_DIR
#define NEOQCP_EXAMPLE_SOURCE_DIR "."
#endif

// A demo image, found next to the sources: the demos load sun.png and friends by name.
static QString demoImage(const char *name)
{
  return QDir(QStringLiteral(NEOQCP_EXAMPLE_SOURCE_DIR)).filePath(QLatin1String(name));
}

// The demos build (key, value) points; a graph takes the keys and the values as two columns.
static void setGraphPoints(const QCPHandle<QCPGraph> &graph, const QVector<QCPGraphData> &points)
{
  QVector<double> keys, values;
  for (const QCPGraphData &point : points)
  {
    keys.append(point.key);
    values.append(point.value);
  }
  graph->setData(keys, values);
}

MainWindow::MainWindow(QWidget *parent) :
  QMainWindow(parent),
  ui(new Ui::MainWindow)
{
  ui->setupUi(this);
  setGeometry(400, 250, 542, 390);
  
  setupDemo(0);
  //setupPlayground(ui->customPlot);
  // 0:  setupQuadraticDemo(ui->customPlot);
  // 1:  setupSimpleDemo(ui->customPlot);
  // 2:  setupSincScatterDemo(ui->customPlot);
  // 3:  setupScatterStyleDemo(ui->customPlot);
  // 4:  setupScatterPixmapDemo(ui->customPlot);
  // 5:  setupLineStyleDemo(ui->customPlot);
  // 6:  setupDateDemo(ui->customPlot);
  // 7:  setupTextureBrushDemo(ui->customPlot);
  // 8:  setupMultiAxisDemo(ui->customPlot);
  // 9:  setupLogarithmicDemo(ui->customPlot);
  // 10: setupRealtimeDataDemo(ui->customPlot);
  // 11: setupParametricCurveDemo(ui->customPlot);
  // 12: setupBarChartDemo(ui->customPlot);
  // 13: setupStatisticalDemo(ui->customPlot);
  // 14: setupSimpleItemDemo(ui->customPlot);
  // 15: setupItemDemo(ui->customPlot);
  // 16: setupStyledDemo(ui->customPlot);
  // 17: setupAdvancedAxesDemo(ui->customPlot);
  // 18: setupColorMapDemo(ui->customPlot);
  // 19: setupFinancialDemo(ui->customPlot);
  // 20: setupPolarPlotDemo(ui->customPlot);
    
}

void MainWindow::setupDemo(int demoIndex)
{
  switch (demoIndex)
  {
    case 0:  setupQuadraticDemo(ui->customPlot); break;
    case 1:  setupSimpleDemo(ui->customPlot); break;
    case 2:  setupSincScatterDemo(ui->customPlot); break;
    case 3:  setupScatterStyleDemo(ui->customPlot); break;
    case 4:  setupScatterPixmapDemo(ui->customPlot); break;
    case 5:  setupLineStyleDemo(ui->customPlot); break;
    case 6:  setupDateDemo(ui->customPlot); break;
    case 7:  setupTextureBrushDemo(ui->customPlot); break;
    case 8:  setupMultiAxisDemo(ui->customPlot); break;
    case 9:  setupLogarithmicDemo(ui->customPlot); break;
    case 10: setupRealtimeDataDemo(ui->customPlot); break;
    case 11: setupParametricCurveDemo(ui->customPlot); break;
    case 12: setupBarChartDemo(ui->customPlot); break;
    case 13: setupStatisticalDemo(ui->customPlot); break;
    case 14: setupSimpleItemDemo(ui->customPlot); break;
    case 15: setupItemDemo(ui->customPlot); break;
    case 16: setupStyledDemo(ui->customPlot); break;
    case 17: setupAdvancedAxesDemo(ui->customPlot); break;
    case 18: setupColorMapDemo(ui->customPlot); break;
    case 19: setupFinancialDemo(ui->customPlot); break;
    case 20: setupPolarPlotDemo(ui->customPlot); break;
  }
  setWindowTitle("QCustomPlot: "+demoName);
  statusBar()->clearMessage();
  ui->customPlot->replot();
}

void MainWindow::setupQuadraticDemo(QCustomPlot *customPlot)
{
  demoName = "Quadratic Demo";
  auto ax = customPlot->axisRect();
  QVector<double> x(101), y(101);
  for (int i=0; i<101; ++i)
  {
    x[i] = i/50.0 - 1; // x goes from -1 to 1
    y[i] = x[i]*x[i];
  }
  ax->line(x, y);
  ax->xAxis().setLabel("x").setRange(-1, 1);
  ax->yAxis().setLabel("y").setRange(0, 1);
}

void MainWindow::setupSimpleDemo(QCustomPlot *customPlot)
{
  demoName = "Simple Demo";
  auto ax = customPlot->axisRect();

  QVector<double> x(251), y0(251), y1(251);
  for (int i=0; i<251; ++i)
  {
    x[i] = i;
    y0[i] = qExp(-i/150.0)*qCos(i/10.0); // exponentially decaying cosine
    y1[i] = qExp(-i/150.0);              // exponential envelope
  }

  auto decaying = ax->line(x, y0, { .pen = QPen(Qt::blue) });
  decaying->setBrush(QBrush(QColor(0, 0, 255, 20)));
  auto envelope = ax->line(x, y1, { .pen = QPen(Qt::red) });

  // top and right axes show ticks but no labels, and follow the bottom and left ranges:
  ax->setFrame();

  // let the ranges scale themselves so graph 0 fits perfectly in the visible area:
  decaying->rescaleAxes();
  // same thing for graph 1, but only enlarge ranges (in case graph 1 is smaller than graph 0):
  envelope->rescaleAxes(true);
  // Allow user to drag axis ranges with mouse, zoom with mouse wheel and select graphs by clicking:
  customPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables);
}

void MainWindow::setupSincScatterDemo(QCustomPlot *customPlot)
{
  demoName = "Sinc Scatter Demo";
  auto ax = customPlot->axisRect();
  customPlot->legend->setVisible(true);
  customPlot->legend->setFont(QFont("Helvetica",9));
  // set locale to english, so we get english decimal separator:
  customPlot->setLocale(QLocale(QLocale::English, QLocale::UnitedKingdom));

  // generate ideal sinc curve data and some randomly perturbed data for scatter plot:
  QVector<double> x0(250), y0(250);
  QVector<double> yConfUpper(250), yConfLower(250);
  for (int i=0; i<250; ++i)
  {
    x0[i] = (i/249.0-0.5)*30+0.01; // by adding a small offset we make sure not do divide by zero in next code line
    y0[i] = qSin(x0[i])/x0[i]; // sinc function
    yConfUpper[i] = y0[i]+0.15;
    yConfLower[i] = y0[i]-0.15;
    x0[i] *= 1000;
  }
  QVector<double> x1(50), y1(50), y1err(50);
  for (int i=0; i<50; ++i)
  {
    // generate a gaussian distributed random number:
    double tmp1 = rand()/(double)RAND_MAX;
    double tmp2 = rand()/(double)RAND_MAX;
    double r = qSqrt(-2*qLn(tmp1))*qCos(2*M_PI*tmp2); // box-muller transform for gaussian distribution
    // set y1 to value of y0 plus a random gaussian pertubation:
    x1[i] = (i/50.0-0.5)*30+0.25;
    y1[i] = qSin(x1[i])/x1[i]+r*0.15;
    x1[i] *= 1000;
    y1err[i] = 0.15;
  }

  // the band is one legend row of its own, not its two edges:
  const QPen edgePen(QColor(180,180,180), 1, Qt::DotLine);
  auto upper = ax->line(x0, yConfUpper, { .pen = edgePen });
  auto lower = ax->line(x0, yConfLower, { .pen = edgePen });
  QCP_CHECK(upper->removeFromLegend(), "the example cannot take the band's edges out of the legend");
  QCP_CHECK(lower->removeFromLegend(), "the example cannot take the band's edges out of the legend");
  QCP_CHECK(ax->fillBetween(upper, lower, { .brush = QBrush(QColor(255, 50, 30, 20)),
                                            .name = QStringLiteral("Confidence Band 68%") }),
            "the example cannot fill between the band's edges");

  auto theory = ax->line(x0, y0, { .pen = QPen(Qt::red, 2, Qt::DashLine), .name = "Theory Curve" });
  auto measurement = ax->line(x1, y1, { .pen = QPen(Qt::blue),
                                        .name = "Measurement",
                                        .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssCross, 4) });
  measurement->setLineStyle(QCPGraph::lsNone);

  auto errorBars = ax->add<QCPErrorBars>().setDataPlottable(measurement).setPen(QPen(QColor(180, 180, 180)));
  QCP_CHECK(errorBars->removeFromLegend(), "the example cannot keep the error bars out of the legend");
  errorBars->setAntialiased(false);
  errorBars->setData(y1err);

  // let QCustomPlot determine the axes ranges so the whole thing is visible:
  theory->rescaleAxes();
  measurement->rescaleAxes(true);

  // setup look of bottom tick labels:
  auto xAxis = ax->xAxis();
  xAxis->setTickLabelRotation(30);
  xAxis->ticker()->setTickCount(9);
  xAxis->setNumberFormat("ebc");
  xAxis->setNumberPrecision(1);
  xAxis->moveRange(-10);
  // make top right axes clones of bottom left axes. Looks prettier:
  ax->setFrame();
}

void MainWindow::setupScatterStyleDemo(QCustomPlot *customPlot)
{
  demoName = "Scatter Style Demo";
  auto ax = customPlot->axisRect();
  customPlot->legend->setVisible(true);
  customPlot->legend->setFont(QFont("Helvetica", 9));
  customPlot->legend->setRowSpacing(-3);
  QVector<QCPScatterStyle::ScatterShape> shapes;
  shapes << QCPScatterStyle::ssCross;
  shapes << QCPScatterStyle::ssPlus;
  shapes << QCPScatterStyle::ssCircle;
  shapes << QCPScatterStyle::ssDisc;
  shapes << QCPScatterStyle::ssSquare;
  shapes << QCPScatterStyle::ssDiamond;
  shapes << QCPScatterStyle::ssStar;
  shapes << QCPScatterStyle::ssTriangle;
  shapes << QCPScatterStyle::ssTriangleInverted;
  shapes << QCPScatterStyle::ssCrossSquare;
  shapes << QCPScatterStyle::ssPlusSquare;
  shapes << QCPScatterStyle::ssCrossCircle;
  shapes << QCPScatterStyle::ssPlusCircle;
  shapes << QCPScatterStyle::ssPeace;
  shapes << QCPScatterStyle::ssCustom;

  QPen pen;
  // add graphs with different scatter styles:
  for (int i=0; i<shapes.size(); ++i)
  {
    pen.setColor(QColor(qSin(i*0.3)*100+100, qSin(i*0.6+0.7)*100+100, qSin(i*0.4+0.6)*100+100));
    QVector<double> x(10), y(10);
    for (int k=0; k<10; ++k)
    {
      x[k] = k/10.0 * 4*3.14 + 0.01;
      y[k] = 7*qSin(x[k])/x[k] + (shapes.size()-i)*5;
    }
    const QString name = QCPScatterStyle::staticMetaObject
                             .enumerator(QCPScatterStyle::staticMetaObject.indexOfEnumerator("ScatterShape"))
                             .valueToKey(shapes.at(i));
    auto graph = ax->line(x, y, { .pen = pen, .name = name });
    graph->setLineStyle(QCPGraph::lsLine);
    if (shapes.at(i) != QCPScatterStyle::ssCustom)
    {
      graph->setScatterStyle(QCPScatterStyle(shapes.at(i), 10));
    }
    else
    {
      QPainterPath customScatterPath;
      for (int k=0; k<3; ++k)
        customScatterPath.cubicTo(qCos(2*M_PI*k/3.0)*9, qSin(2*M_PI*k/3.0)*9, qCos(2*M_PI*(k+0.9)/3.0)*9, qSin(2*M_PI*(k+0.9)/3.0)*9, 0, 0);
      graph->setScatterStyle(QCPScatterStyle(customScatterPath, QPen(Qt::black, 0), QColor(40, 70, 255, 50), 10));
    }
    graph->rescaleAxes(true);
  }
  // set blank axis lines:
  // make top right axes clones of bottom left axes, with no ticks on either:
  ax->setFrame({ .ticks = false });
}

void MainWindow::setupLineStyleDemo(QCustomPlot *customPlot)
{
  demoName = "Line Style Demo";
  auto ax = customPlot->axisRect();
  customPlot->legend->setVisible(true);
  customPlot->legend->setFont(QFont("Helvetica", 9));
  QPen pen;
  QStringList lineNames;
  lineNames << "lsNone" << "lsLine" << "lsStepLeft" << "lsStepRight" << "lsStepCenter" << "lsImpulse";
  // add graphs with different line styles:
  for (int i=QCPGraph::lsNone; i<=QCPGraph::lsImpulse; ++i)
  {
    pen.setColor(QColor(qSin(i*1+1.2)*80+80, qSin(i*0.3+0)*80+80, qSin(i*0.3+1.5)*80+80));
    QVector<double> x(15), y(15);
    for (int j=0; j<15; ++j)
    {
      x[j] = j/15.0 * 5*3.14 + 0.01;
      y[j] = 7*qSin(x[j])/x[j] - (i-QCPGraph::lsNone)*5 + (QCPGraph::lsImpulse)*5 + 2;
    }
    auto graph = ax->line(x, y, { .pen = pen,
                                  .name = lineNames.at(i - QCPGraph::lsNone),
                                  .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssCircle, 5) });
    graph->setLineStyle((QCPGraph::LineStyle)i);
    graph->rescaleAxes(true);
  }
  auto xAxis = ax->xAxis();
  auto yAxis = ax->yAxis();
  // zoom out a bit:
  yAxis->scaleRange(1.1, yAxis->range().center());
  xAxis->scaleRange(1.1, xAxis->range().center());
  // blank x axis lines, the y axis keeps its ticks:
  xAxis->setTicks(false);
  xAxis->setTickLabels(false);
  // make top right axes clones of bottom left axes:
  ax->setFrame();
}

void MainWindow::setupScatterPixmapDemo(QCustomPlot *customPlot)
{
  demoName = "Scatter Pixmap Demo";
  auto ax = customPlot->axisRect();
  ax->setBackground(QPixmap(demoImage("solarpanels.jpg")));

  QVector<double> year, value;
  year  << 2005 << 2006 << 2007 << 2008  << 2009  << 2010 << 2011;
  value << 2.17 << 3.42 << 4.94 << 10.38 << 15.86 << 29.33 << 52.1;
  auto graph = ax->line(year, value, { .pen = QPen(QColor(255, 200, 20, 200), 2.5, Qt::DashLine),
                                       .name = "Data from Photovoltaic\nenergy barometer 2011",
                                       .scatterStyle = QCPScatterStyle(QPixmap(demoImage("sun.png"))) });
  graph->setBrush(QBrush(QColor(255, 200, 20, 70)));

  // set title of plot:
  ax->setTitle("Regenerative Energies", QCPTextStyle { .font = QFont("sans", 12, QFont::Bold) });
  // axis configurations:
  ax->xAxis().setLabel("Year").setRange(2004.5, 2011.5);
  ax->yAxis().setLabel("Installed Gigawatts of\nphotovoltaic in the European Union").setRange(0, 52);
  // the top and right axes frame the plot: no ticks, no labels:
  for (const QCPAxis::AxisType side : { QCPAxis::atTop, QCPAxis::atRight })
    ax->axis(side).setVisible(true).setTicks(false).setSubTicks(false).setTickLabels(false);
  // setup legend:
  customPlot->legend->setFont(QFont(font().family(), 7));
  customPlot->legend->setIconSize(50, 20);
  customPlot->legend->setVisible(true);
  ax->insetLayout()->setInsetAlignment(0, Qt::AlignLeft | Qt::AlignTop);
}

void MainWindow::setupDateDemo(QCustomPlot *customPlot)
{
  demoName = "Date Demo";
  auto ax = customPlot->axisRect();
  // set locale to english, so we get english month names:
  customPlot->setLocale(QLocale(QLocale::English, QLocale::UnitedKingdom));
  // seconds of current time, we'll use it as starting point in time for data:
  const double now = QDateTime::currentDateTime().toMSecsSinceEpoch()/1000.0;
  srand(8); // set the random seed, so we always get the same random data
  // create multiple graphs:
  for (int gi=0; gi<5; ++gi)
  {
    const QColor color(20+200/4.0*gi,70*(1.6-gi/4.0), 150, 150);
    // generate random walk data:
    QVector<double> keys(250), values(250);
    for (int i=0; i<250; ++i)
    {
      keys[i] = now + 24*3600*i;
      const double previous = i == 0 ? 0.0 : values[i-1];
      values[i] = qFabs(previous)*(1+0.02/4.0*(4-gi)) + (i/50.0+1)*(rand()/(double)RAND_MAX-0.5);
    }
    auto graph = ax->line(keys, values, { .pen = QPen(color.lighter(200)),
                                          .name = QStringLiteral("Random Walk %1").arg(gi + 1) });
    graph->setBrush(QBrush(color));
    graph->setLineStyle(QCPGraph::lsLine);
  }
  auto xAxis = ax->xAxis();
  auto yAxis = ax->yAxis();
  // configure bottom axis to show date instead of number:
  auto dateTicker = QSharedPointer<QCPAxisTickerDateTime>::create();
  dateTicker->setDateTimeFormat("d. MMMM\nyyyy");
  xAxis->setTicker(dateTicker);
  // configure left axis text labels:
  auto textTicker = QSharedPointer<QCPAxisTickerText>::create();
  textTicker->addTick(10, "a bit\nlow");
  textTicker->addTick(50, "quite\nhigh");
  yAxis->setTicker(textTicker);
  // set a more compact font size for bottom and left axis tick labels:
  xAxis->setTickLabelFont(QFont(QFont().family(), 8));
  yAxis->setTickLabelFont(QFont(QFont().family(), 8));
  // set axis labels and ranges to show all data:
  xAxis.setLabel("Date").setRange(now, now+24*3600*249);
  yAxis.setLabel("Random wobbly lines value").setRange(0, 60);
  // make top and right axes visible but without ticks and labels:
  for (const QCPAxis::AxisType side : { QCPAxis::atTop, QCPAxis::atRight })
    ax->axis(side).setVisible(true).setTicks(false).setTickLabels(false);
  // show legend with slightly transparent background brush:
  customPlot->legend->setVisible(true);
  customPlot->legend->setBrush(QColor(255, 255, 255, 150));
}

void MainWindow::setupTextureBrushDemo(QCustomPlot *customPlot)
{
  demoName = "Texture Brush Demo";
  auto ax = customPlot->axisRect();

  // generate data:
  QVector<double> x(250);
  QVector<double> y0(250), y1(250);
  for (int i=0; i<250; ++i)
  {
    x[i] = 3*i/250.0;
    y0[i] = 1+qExp(-x[i]*x[i]*0.8)*(x[i]*x[i]+x[i]);
    y1[i] = 1-qExp(-x[i]*x[i]*0.4)*(x[i]*x[i])*0.1;
  }

  // add two graphs with a textured fill, with the texture of the specified image:
  auto upper = ax->line(x, y0, { .pen = QPen(QColor(170, 100, 100, 180), 2, Qt::DotLine) });
  auto lower = ax->line(x, y1, { .pen = QPen(Qt::red) });
  QCP_CHECK(ax->fillBetween(upper, lower, { .brush = QBrush(QPixmap(demoImage("balboa.jpg"))) }),
            "the example cannot fill between the graphs");

  // set ranges:
  ax->xAxis().setRange(0, 2.5);
  ax->yAxis().setRange(0.9, 1.6);
  // frame the plot: the top and right axes take the bottom/left properties, without labels:
  ax->setFrame();
}

void MainWindow::setupMultiAxisDemo(QCustomPlot *customPlot)
{
  demoName = "Multi Axis Demo";

  customPlot->setLocale(QLocale(QLocale::English, QLocale::UnitedKingdom)); // period as decimal separator and comma as thousand separator
  customPlot->legend->setVisible(true);
  QFont legendFont = font();  // start out with MainWindow's font..
  legendFont.setPointSize(9); // and make a bit smaller for legend
  customPlot->legend->setFont(legendFont);
  customPlot->legend->setBrush(QBrush(QColor(255,255,255,230)));

  auto ax = customPlot->axisRect();
  // by default, the legend is in the inset layout of the main axis rect. So this is how we access it to change legend placement:
  ax->insetLayout()->setInsetAlignment(0, Qt::AlignBottom|Qt::AlignRight);
  auto bottom = ax->xAxis();
  auto left = ax->yAxis();
  auto top = ax->axis(QCPAxis::atTop);
  auto right = ax->axis(QCPAxis::atRight);

  // generate data, just playing with numbers, not much to learn here:
  QVector<double> x0(25), y0(25);
  QVector<double> x1(15), y1(15), y1err(15);
  QVector<double> x2(250), y2(250);
  QVector<double> x3(250), y3(250);
  QVector<double> x4(250), y4(250);
  for (int i=0; i<25; ++i) // data for graph 0
  {
    x0[i] = 3*i/25.0;
    y0[i] = qExp(-x0[i]*x0[i]*0.8)*(x0[i]*x0[i]+x0[i]);
  }
  for (int i=0; i<15; ++i) // data for graph 1
  {
    x1[i] = 3*i/15.0;
    y1[i] = qExp(-x1[i]*x1[i])*(x1[i]*x1[i])*2.6;
    y1err[i] = y1[i]*0.25;
  }
  for (int i=0; i<250; ++i) // data for graphs 2, 3 and 4
  {
    x2[i] = i/250.0*3*M_PI;
    x3[i] = x2[i];
    x4[i] = i/250.0*100-50;
    y2[i] = qSin(x2[i]*12)*qCos(x2[i])*10;
    y3[i] = qCos(x3[i])*10;
    y4[i] = 0.01*x4[i]*x4[i] + 1.5*(rand()/(double)RAND_MAX-0.5) + 1.5*M_PI;
  }

  // graph 0: key axis left, value axis bottom, a maxwell-like function
  auto leftMaxwell = ax->add<QCPGraph>(left, bottom);
  leftMaxwell.setData(x0, y0)
      .setPen(QPen(QColor(255, 100, 0)))
      .setBrush(QBrush(QPixmap(demoImage("balboa.jpg")))) // fill with texture of specified image
      .setName("Left maxwell function")
      .setLineStyle(QCPGraph::lsLine)
      .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, 5));

  // graph 1: key axis bottom, value axis left (those are the default axes), same fill, with error bars
  auto bottomMaxwell = ax->add<QCPGraph>(bottom, left);
  bottomMaxwell.setData(x1, y1)
      .setPen(QPen(Qt::red))
      .setBrush(QBrush(QPixmap(demoImage("balboa.jpg"))))
      .setName("Bottom maxwell function")
      .setLineStyle(QCPGraph::lsStepCenter)
      .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle, Qt::red, Qt::white, 7));
  auto errorBars = ax->add<QCPErrorBars>().setDataPlottable(bottomMaxwell);
  QCP_CHECK(errorBars->removeFromLegend(), "the example cannot keep the error bars out of the legend");
  errorBars->setData(y1err);

  // graph 2: key axis top, value axis right, high frequency sine with low frequency beating
  ax->add<QCPGraph>(top, right)
      .setData(x2, y2)
      .setPen(QPen(Qt::blue))
      .setName("High frequency sine");

  // graph 3: same axes as graph 2, the beating envelope
  QPen blueDotPen(QColor(30, 40, 255, 150));
  blueDotPen.setStyle(Qt::DotLine);
  blueDotPen.setWidthF(4);
  ax->add<QCPGraph>(top, right)
      .setData(x3, y3)
      .setPen(blueDotPen)
      .setName("Sine envelope");

  // graph 4: key axis right, value axis top, points around a quadratic function
  auto scattered = ax->add<QCPGraph>(right, top);
  scattered.setData(x4, y4)
      .setPen(QColor(50, 50, 50, 255))
      .setName("Some random data around\na quadratic function")
      .setLineStyle(QCPGraph::lsNone)
      .setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle, 4));

  top.setVisible(true)
     .setRange(0, 3.0*M_PI)
     .setTicker(QSharedPointer<QCPAxisTickerPi>::create())
     .setLabel("Top axis label");
  right.setVisible(true).setRange(-70, 35).setLabel("Right axis label");
  bottom.setRange(0, 2.7).setLabel("Bottom axis with outward ticks");
  left.setRange(0, 2.6).setLabel("Left axis label");
  ax->setTitle("Way too many graphs in one plot", QCPTextStyle { .font = QFont("sans", 12, QFont::Bold) });
  // make ticks on bottom axis go outward:
  bottom->setTickLength(0, 5);
  bottom->setSubTickLength(0, 3);
  // make ticks on right axis go inward and outward:
  right->setTickLength(3, 3);
  right->setSubTickLength(1, 1);
}

void MainWindow::setupLogarithmicDemo(QCustomPlot *customPlot)
{
  demoName = "Logarithmic Demo";
  customPlot->setNoAntialiasingOnDrag(true); // more performance/responsiveness during dragging
  auto ax = customPlot->axisRect();

  const int dataCount = 200;
  const int dataFactorialCount = 21;
  QVector<double> keys(dataCount), linear(dataCount), minusSinExp(dataCount), plusSinExp(dataCount);
  QVector<double> factorialKeys(dataFactorialCount), factorial(dataFactorialCount);
  for (int i=0; i<dataCount; ++i)
  {
    keys[i] = i/10.0;
    linear[i] = keys[i];
    minusSinExp[i] = -qSin(keys[i])*qExp(keys[i]);
    plusSinExp[i] = qSin(keys[i])*qExp(keys[i]);
  }
  for (int i=0; i<dataFactorialCount; ++i)
  {
    factorialKeys[i] = i;
    factorial[i] = 1.0;
    for (int k=1; k<=i; ++k) factorial[i] *= k; // factorial
  }

  QPen linearPen(QColor(255, 170, 100));
  linearPen.setWidth(2);
  linearPen.setStyle(Qt::DotLine);
  ax->line(keys, linear, { .pen = linearPen, .name = "x" });
  ax->line(keys, minusSinExp, { .pen = QPen(Qt::red) })
      .setBrush(QBrush(QColor(255, 0, 0, 20)))
      .setName("-sin(x)exp(x)");
  ax->line(keys, plusSinExp, { .pen = QPen(Qt::blue) })
      .setBrush(QBrush(QColor(0, 0, 255, 20)))
      .setName(" sin(x)exp(x)");
  QPen factorialPen(QColor(0, 0, 0), 1, Qt::DashLine);
  ax->line(factorialKeys, factorial, { .pen = factorialPen, .name = "x!" })
      .setBrush(QBrush(QColor(0, 0, 0, 15)))
      .setLineStyle(QCPGraph::lsStepCenter);

  auto xAxis = ax->xAxis();
  auto yAxis = ax->yAxis();
  auto rightAxis = ax->axis(QCPAxis::atRight);
  yAxis->grid()->setSubGridVisible(true);
  xAxis->grid()->setSubGridVisible(true);
  yAxis.setScale(QCPScale::log());
  rightAxis.setScale(QCPScale::log());
  auto logTicker = QSharedPointer<QCPAxisTickerLog>::create();
  yAxis.setTicker(logTicker);
  rightAxis.setTicker(logTicker);
  yAxis->setNumberFormat("eb"); // e = exponential, b = beautiful decimal powers
  yAxis->setNumberPrecision(0); // makes sure "1*10^4" is displayed only as "10^4"
  xAxis.setRange(0, 19.9);
  yAxis.setRange(1e-2, 1e10);

  // make top right axes clones of bottom left axes, sharing their ranges:
  ax->setFrame();

  customPlot->legend->setVisible(true);
  customPlot->legend->setBrush(QBrush(QColor(255,255,255,150)));
  ax->insetLayout()->setInsetAlignment(0, Qt::AlignLeft|Qt::AlignTop); // make legend align in top left corner or axis rect
}

void MainWindow::setupRealtimeDataDemo(QCustomPlot *customPlot)
{
  demoName = "Real Time Data Demo";
  auto ax = customPlot->axisRect();

  // include this section to fully disable antialiasing for higher performance:
  /*
  customPlot->setNotAntialiasedElements(QCP::aeAll);
  QFont font;
  font.setStyleStrategy(QFont::NoAntialias);
  ax->xAxis()->setTickLabelFont(font);
  ax->yAxis()->setTickLabelFont(font);
  customPlot->legend->setFont(font);
  */

  realtimeBlueGraph = ax->add<QCPGraph>().setPen(QPen(QColor(40, 110, 255))); // blue line
  realtimeRedGraph = ax->add<QCPGraph>().setPen(QPen(QColor(255, 110, 40))); // red line

  auto timeTicker = QSharedPointer<QCPAxisTickerTime>::create();
  timeTicker->setTimeFormat("%h:%m:%s");
  realtimeKeyAxis = ax->xAxis();
  realtimeKeyAxis.setTicker(timeTicker);
  // make left and bottom axes transfer their ranges to right and top axes:
  ax->setFrame();
  ax->yAxis().setRange(-1.2, 1.2);

  // setup a timer that repeatedly calls MainWindow::realtimeDataSlot:
  connect(&dataTimer, &QTimer::timeout, this, &MainWindow::realtimeDataSlot);
  dataTimer.start(0); // Interval 0 means to refresh as fast as possible
}

void MainWindow::setupParametricCurveDemo(QCustomPlot *customPlot)
{
  demoName = "Parametric Curves Demo";
  auto ax = customPlot->axisRect();

  // create empty curve objects:
  auto fermatSpiral1 = ax->add<QCPCurve>();
  auto fermatSpiral2 = ax->add<QCPCurve>();
  auto deltoidRadial = ax->add<QCPCurve>();
  // generate the curve data points:
  const int pointCount = 500;
  QVector<QCPCurveData> dataSpiral1(pointCount), dataSpiral2(pointCount), dataDeltoid(pointCount);
  for (int i=0; i<pointCount; ++i)
  {
    double phi = i/(double)(pointCount-1)*8*M_PI;
    double theta = i/(double)(pointCount-1)*2*M_PI;
    dataSpiral1[i] = QCPCurveData(i, qSqrt(phi)*qCos(phi), qSqrt(phi)*qSin(phi));
    dataSpiral2[i] = QCPCurveData(i, -dataSpiral1[i].key, -dataSpiral1[i].value);
    dataDeltoid[i] = QCPCurveData(i, 2*qCos(2*theta)+qCos(1*theta)+2*qSin(theta), 2*qSin(2*theta)-qSin(1*theta));
  }
  // pass the data to the curves; we know t (i in loop above) is ascending, so set alreadySorted=true (saves an extra internal sort):
  fermatSpiral1->data()->set(dataSpiral1, true);
  fermatSpiral2->data()->set(dataSpiral2, true);
  deltoidRadial->data()->set(dataDeltoid, true);
  // color the curves:
  fermatSpiral1.setPen(QPen(Qt::blue)).setBrush(QBrush(QColor(0, 0, 255, 20)));
  fermatSpiral2.setPen(QPen(QColor(255, 120, 0))).setBrush(QBrush(QColor(255, 120, 0, 30)));
  QRadialGradient radialGrad(QPointF(310, 180), 200);
  radialGrad.setColorAt(0, QColor(170, 20, 240, 100));
  radialGrad.setColorAt(0.5, QColor(20, 10, 255, 40));
  radialGrad.setColorAt(1,QColor(120, 20, 240, 10));
  deltoidRadial.setPen(QPen(QColor(170, 20, 240))).setBrush(QBrush(radialGrad));
  // set some basic customPlot config:
  customPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables);
  ax->setFrame();
}

void MainWindow::setupBarChartDemo(QCustomPlot *customPlot)
{
  demoName = "Bar Chart Demo";
  // set dark background gradient:
  QLinearGradient gradient(0, 0, 0, 400);
  gradient.setColorAt(0, QColor(90, 90, 90));
  gradient.setColorAt(0.38, QColor(105, 105, 105));
  gradient.setColorAt(1, QColor(70, 70, 70));
  customPlot->setBackground(QBrush(gradient));
  auto ax = customPlot->axisRect();

  // prepare x axis with country labels:
  QVector<double> ticks;
  QVector<QString> labels;
  ticks << 1 << 2 << 3 << 4 << 5 << 6 << 7;
  labels << "USA" << "Japan" << "Germany" << "France" << "UK" << "Italy" << "Canada";

  // Add data:
  QVector<double> fossilData, nuclearData, regenData;
  fossilData  << 0.86*10.5 << 0.83*5.5 << 0.84*5.5 << 0.52*5.8 << 0.89*5.2 << 0.90*4.2 << 0.67*11.2;
  nuclearData << 0.08*10.5 << 0.12*5.5 << 0.12*5.5 << 0.40*5.8 << 0.09*5.2 << 0.00*4.2 << 0.07*11.2;
  regenData   << 0.06*10.5 << 0.05*5.5 << 0.04*5.5 << 0.06*5.8 << 0.02*5.2 << 0.07*4.2 << 0.25*11.2;

  // create the bar charts in the order the legend should read, set names and colors:
  auto regen = ax->add<QCPBars>(ticks, regenData);
  regen.setName("Regenerative")
       .setPen(QPen(QColor(0, 168, 140).lighter(130)))
       .setBrush(QColor(0, 168, 140))
       .setAntialiased(false) // gives more crisp, pixel aligned bar borders
       .setStackingGap(1);
  auto nuclear = ax->add<QCPBars>(ticks, nuclearData);
  nuclear.setName("Nuclear")
         .setPen(QPen(QColor(250, 170, 20).lighter(150)))
         .setBrush(QColor(250, 170, 20))
         .setAntialiased(false)
         .setStackingGap(1);
  auto fossil = ax->add<QCPBars>(ticks, fossilData);
  fossil.setName("Fossil fuels")
        .setPen(QPen(QColor(111, 9, 176).lighter(170)))
        .setBrush(QColor(111, 9, 176))
        .setAntialiased(false)
        .setStackingGap(1);
  // stack bars on top of each other:
  nuclear.moveAbove(fossil);
  regen.moveAbove(nuclear);

  auto xAxis = ax->xAxis();
  auto textTicker = QSharedPointer<QCPAxisTickerText>::create();
  textTicker->addTicks(ticks, labels);
  xAxis.setTicker(textTicker)
        .setRange(0, 8)
        .setSubTicks(false)
        .setTickLabelRotation(60);
  xAxis->setTickLength(0, 4);
  xAxis->setBasePen(QPen(Qt::white));
  xAxis->setTickPen(QPen(Qt::white));
  xAxis->grid()->setVisible(true);
  xAxis->grid()->setPen(QPen(QColor(130, 130, 130), 0, Qt::DotLine));
  xAxis->setTickLabelColor(Qt::white);
  xAxis->setLabelColor(Qt::white);

  // prepare y axis:
  auto yAxis = ax->yAxis();
  yAxis.setRange(0, 12.1);
  yAxis->setPadding(5); // a bit more space to the left border
  yAxis->setLabel("Power Consumption in\nKilowatts per Capita (2007)");
  yAxis->setBasePen(QPen(Qt::white));
  yAxis->setTickPen(QPen(Qt::white));
  yAxis->setSubTickPen(QPen(Qt::white));
  yAxis->grid()->setSubGridVisible(true);
  yAxis->setTickLabelColor(Qt::white);
  yAxis->setLabelColor(Qt::white);
  yAxis->grid()->setPen(QPen(QColor(130, 130, 130), 0, Qt::SolidLine));
  yAxis->grid()->setSubGridPen(QPen(QColor(130, 130, 130), 0, Qt::DotLine));

  // setup legend:
  customPlot->legend->setVisible(true);
  ax->insetLayout()->setInsetAlignment(0, Qt::AlignTop|Qt::AlignHCenter);
  customPlot->legend->setBrush(QColor(255, 255, 255, 100));
  customPlot->legend->setBorderPen(Qt::NoPen);
  QFont legendFont = font();
  legendFont.setPointSize(10);
  customPlot->legend->setFont(legendFont);
}

void MainWindow::setupStatisticalDemo(QCustomPlot *customPlot)
{
  demoName = "Statistical Demo";
  auto ax = customPlot->axisRect();
  QBrush boxBrush(QColor(60, 60, 255, 100));
  boxBrush.setStyle(Qt::Dense6Pattern); // make it look oldschool
  auto statistical = ax->add<QCPStatisticalBox>();
  statistical.setBrush(boxBrush);

  // specify data:
  statistical->addData(1, 1.1, 1.9, 2.25, 2.7, 4.2);
  statistical->addData(2, 0.8, 1.6, 2.2, 3.2, 4.9, QVector<double>() << 0.7 << 0.34 << 0.45 << 6.2 << 5.84); // provide some outliers as QVector
  statistical->addData(3, 0.2, 0.7, 1.1, 1.6, 2.9);

  // prepare manual x axis labels:
  auto xAxis = ax->xAxis();
  xAxis.setSubTicks(false).setTickLabelRotation(20);
  xAxis->setTickLength(0, 4);
  auto textTicker = QSharedPointer<QCPAxisTickerText>::create();
  textTicker->addTick(1, "Sample 1");
  textTicker->addTick(2, "Sample 2");
  textTicker->addTick(3, "Control Group");
  xAxis.setTicker(textTicker);

  // prepare axes:
  auto yAxis = ax->yAxis();
  yAxis->setLabel(QString::fromUtf8("O₂ Absorption [mg]"));
  customPlot->rescaleAxes(); // the range read below predates the first replot
  xAxis->scaleRange(1.7, xAxis->range().center());
  yAxis.setRange(0, 7);
}

void MainWindow::setupSimpleItemDemo(QCustomPlot *customPlot)
{
  demoName = "Simple Item Demo";
  auto ax = customPlot->axisRect();

  // add the text label at the top:
  auto textLabel = ax->text(QCP::AxisRatio { 0.5, 0 }, "Text Item Demo",
                            QCPTextStyle { .font = QFont(font().family(), 16),
                                           .pen = QPen(Qt::black) }); // show black border around text
  textLabel.setPositionAlignment(Qt::AlignTop|Qt::AlignHCenter); // place position at center/top of axis rect

  // add the arrow:
  auto arrow = ax->add<QCPItemLine>();
  QCP_CHECK(arrow->start->setParentAnchor(textLabel->bottom),
            "the example cannot hang the arrow on its label");
  arrow.setEnd(4, 1.6) // point to (4, 1.6) in x-y-plot coordinates
       .setHead(QCPLineEnding::esSpikeArrow);
}

void MainWindow::setupItemDemo(QCustomPlot *customPlot)
{
  demoName = "Item Demo";
  auto ax = customPlot->axisRect();

  int n = 500;
  double phase = 0;
  double k = 3;
  QVector<double> x(n), y(n);
  for (int i=0; i<n; ++i)
  {
    x[i] = i/(double)(n-1)*34 - 17;
    y[i] = qExp(-x[i]*x[i]/20.0)*qSin(k*x[i]+phase);
  }
  auto graph = ax->line(x, y, { .pen = QPen(Qt::blue) });
  itemDemoGraph = graph;
  graph->rescaleKeyAxis();
  ax->yAxis()->setRange(-1.45, 1.65);
  ax->xAxis()->grid()->setZeroLinePen(Qt::NoPen);
  
  // add the bracket at the top:
  auto bracket = ax->add<QCPItemBracket>();
  bracket->left->setCoords(-8, 1.1);
  bracket->right->setCoords(8, 1.1);
  bracket->setLength(13);
  
  // add the text label at the top:
  auto wavePacketText = ax->add<QCPItemText>();
  QCP_CHECK(wavePacketText->position->setParentAnchor(bracket->center),
            "the example cannot hang the label on the bracket");
  wavePacketText->position->setCoords(0, -10); // move 10 pixels to the top from bracket center anchor
  wavePacketText->setPositionAlignment(Qt::AlignBottom|Qt::AlignHCenter);
  wavePacketText->setText("Wavepacket");
  wavePacketText->setFont(QFont(font().family(), 10));
  
  // add the phase tracer (red circle) which sticks to the graph data (and gets updated in bracketDataSlot by timer event):
  auto phaseTracer = ax->add<QCPItemTracer>();
  itemDemoPhaseTracer = phaseTracer; // so we can access it later in the bracketDataSlot for animation
  phaseTracer.setGraph(graph);
  phaseTracer->setGraphKey((M_PI*1.5-phase)/k);
  phaseTracer->setInterpolating(true);
  phaseTracer->setStyle(QCPItemTracer::tsCircle);
  phaseTracer->setPen(QPen(Qt::red));
  phaseTracer->setBrush(Qt::red);
  phaseTracer->setSize(7);
  
  // add label for phase tracer:
  auto phaseTracerText = ax->add<QCPItemText>();
  phaseTracerText->position->setType(QCPItemPosition::ptAxisRectRatio);
  phaseTracerText->setPositionAlignment(Qt::AlignRight|Qt::AlignBottom);
  phaseTracerText->position->setCoords(1.0, 0.95); // lower right corner of axis rect
  phaseTracerText->setText("Points of fixed\nphase define\nphase velocity vp");
  phaseTracerText->setTextAlignment(Qt::AlignLeft);
  phaseTracerText->setFont(QFont(font().family(), 9));
  phaseTracerText->setPadding(QMargins(8, 0, 0, 0));
  
  // add arrow pointing at phase tracer, coming from label:
  auto phaseTracerArrow = ax->add<QCPItemCurve>();
  QCP_CHECK(phaseTracerArrow->start->setParentAnchor(phaseTracerText->left),
            "the example cannot hang the arrow on its label");
  QCP_CHECK(phaseTracerArrow->startDir->setParentAnchor(phaseTracerArrow->start),
            "the example cannot hang the arrow's start on the arrow");
  phaseTracerArrow->startDir->setCoords(-40, 0); // direction 30 pixels to the left of parent anchor (tracerArrow->start)
  QCP_CHECK(phaseTracerArrow->end->setParentAnchor(phaseTracer->position),
            "the example cannot hang the arrow's end on the tracer");
  phaseTracerArrow->end->setCoords(10, 10);
  QCP_CHECK(phaseTracerArrow->endDir->setParentAnchor(phaseTracerArrow->end),
            "the example cannot hang the arrow's end on the arrow");
  phaseTracerArrow->endDir->setCoords(30, 30);
  phaseTracerArrow->setHead(QCPLineEnding::esSpikeArrow);
  phaseTracerArrow->setTail(QCPLineEnding(QCPLineEnding::esBar, (phaseTracerText->bottom->pixelPosition().y()-phaseTracerText->top->pixelPosition().y())*0.85));
  
  // add the group velocity tracer (green circle):
  auto groupTracer = ax->add<QCPItemTracer>();
  groupTracer.setGraph(graph);
  groupTracer->setGraphKey(5.5);
  groupTracer->setInterpolating(true);
  groupTracer->setStyle(QCPItemTracer::tsCircle);
  groupTracer->setPen(QPen(Qt::green));
  groupTracer->setBrush(Qt::green);
  groupTracer->setSize(7);
  
  // add label for group tracer:
  auto groupTracerText = ax->add<QCPItemText>();
  groupTracerText->position->setType(QCPItemPosition::ptAxisRectRatio);
  groupTracerText->setPositionAlignment(Qt::AlignRight|Qt::AlignTop);
  groupTracerText->position->setCoords(1.0, 0.20); // lower right corner of axis rect
  groupTracerText->setText("Fixed positions in\nwave packet define\ngroup velocity vg");
  groupTracerText->setTextAlignment(Qt::AlignLeft);
  groupTracerText->setFont(QFont(font().family(), 9));
  groupTracerText->setPadding(QMargins(8, 0, 0, 0));
  
  // add arrow pointing at group tracer, coming from label:
  auto groupTracerArrow = ax->add<QCPItemCurve>();
  QCP_CHECK(groupTracerArrow->start->setParentAnchor(groupTracerText->left),
            "the example cannot hang the arrow on its label");
  QCP_CHECK(groupTracerArrow->startDir->setParentAnchor(groupTracerArrow->start),
            "the example cannot hang the arrow's start on the arrow");
  groupTracerArrow->startDir->setCoords(-40, 0); // direction 30 pixels to the left of parent anchor (tracerArrow->start)
  groupTracerArrow->end->setCoords(5.5, 0.4);
  QCP_CHECK(groupTracerArrow->endDir->setParentAnchor(groupTracerArrow->end),
            "the example cannot hang the arrow's end on the arrow");
  groupTracerArrow->endDir->setCoords(0, -40);
  groupTracerArrow->setHead(QCPLineEnding::esSpikeArrow);
  groupTracerArrow->setTail(QCPLineEnding(QCPLineEnding::esBar, (groupTracerText->bottom->pixelPosition().y()-groupTracerText->top->pixelPosition().y())*0.85));
  
  // add dispersion arrow:
  auto arrow = ax->add<QCPItemCurve>();
  arrow->start->setCoords(1, -1.1);
  arrow->startDir->setCoords(-1, -1.3);
  arrow->endDir->setCoords(-5, -0.3);
  arrow->end->setCoords(-10, -0.2);
  arrow->setHead(QCPLineEnding::esSpikeArrow);
  
  // add the dispersion arrow label:
  auto dispersionText = ax->add<QCPItemText>();
  dispersionText->position->setCoords(-6, -0.9);
  dispersionText->setRotation(40);
  dispersionText->setText("Dispersion with\nvp < vg");
  dispersionText->setFont(QFont(font().family(), 10));
  
  // setup a timer that repeatedly calls MainWindow::bracketDataSlot:
  connect(&dataTimer, SIGNAL(timeout()), this, SLOT(bracketDataSlot()));
  dataTimer.start(0); // Interval 0 means to refresh as fast as possible
}

void MainWindow::setupStyledDemo(QCustomPlot *customPlot)
{
  demoName = "Styled Demo";
  auto ax = customPlot->axisRect();
  
  // prepare data:
  QVector<double> x1(20), y1(20);
  QVector<double> x2(100), y2(100);
  QVector<double> x3(20), y3(20);
  QVector<double> x4(20), y4(20);
  for (int i=0; i<x1.size(); ++i)
  {
    x1[i] = i/(double)(x1.size()-1)*10;
    y1[i] = qCos(x1[i]*0.8+qSin(x1[i]*0.16+1.0))*qSin(x1[i]*0.54)+1.4;
  }
  for (int i=0; i<x2.size(); ++i)
  {
    x2[i] = i/(double)(x2.size()-1)*10;
    y2[i] = qCos(x2[i]*0.85+qSin(x2[i]*0.165+1.1))*qSin(x2[i]*0.50)+1.7;
  }
  for (int i=0; i<x3.size(); ++i)
  {
    x3[i] = i/(double)(x3.size()-1)*10;
    y3[i] = 0.05+3*(0.5+qCos(x3[i]*x3[i]*0.2+2)*0.5)/(double)(x3[i]+0.7)+std::rand()/(double)RAND_MAX*0.01;
  }
  for (int i=0; i<x4.size(); ++i)
  {
    x4[i] = x3[i];
    y4[i] = (0.5-y3[i])+((x4[i]-2)*(x4[i]-2)*0.02);
  }
  
  // create and configure plottables:
  auto graph1 = ax->line(x1, y1, { .pen = QPen(QColor(120, 120, 120), 2),
                                   .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssCircle, QPen(Qt::black, 1.5),
                                                                   QBrush(Qt::white), 9) });

  auto graph2 = ax->line(x2, y2, { .pen = QPen(Qt::NoPen) });
  QCP_CHECK(ax->fillBetween(graph2, graph1, { .brush = QColor(200, 200, 200, 20) }),
            "the example cannot fill between the graphs");

  auto bars1 = ax->add<QCPBars>();
  bars1.setWidth(9/(double)x3.size()).setData(x3, y3).setPen(QPen(Qt::NoPen)).setBrush(QColor(10, 140, 70, 160));

  auto bars2 = ax->add<QCPBars>();
  bars2.setWidth(9/(double)x4.size()).setData(x4, y4).setPen(QPen(Qt::NoPen)).setBrush(QColor(10, 100, 50, 70));
  bars2.moveAbove(bars1);
  
  // move bars above graphs and grid below bars:
  QCP_CHECK(customPlot->addLayer("abovemain", customPlot->layer("main"), QCustomPlot::limAbove),
            "the example cannot make its layer above main");
  QCP_CHECK(customPlot->addLayer("belowmain", customPlot->layer("main"), QCustomPlot::limBelow),
            "the example cannot make its layer below main");
  QCP_CHECK(graph1->setLayer("abovemain"), "the graph cannot go above the bars");
  QCP_CHECK(ax->xAxis()->grid()->setLayer("belowmain"), "the grid cannot go below the bars");
  QCP_CHECK(ax->yAxis()->grid()->setLayer("belowmain"), "the grid cannot go below the bars");

  // set some pens, brushes and backgrounds:
  ax->xAxis().setColor(Qt::white).setUpperEnding(QCPLineEnding::esSpikeArrow);
  ax->yAxis().setColor(Qt::white).setUpperEnding(QCPLineEnding::esSpikeArrow);
  ax->xAxis()->grid()->setPen(QPen(QColor(140, 140, 140), 1, Qt::DotLine));
  ax->yAxis()->grid()->setPen(QPen(QColor(140, 140, 140), 1, Qt::DotLine));
  ax->xAxis()->grid()->setSubGridPen(QPen(QColor(80, 80, 80), 1, Qt::DotLine));
  ax->yAxis()->grid()->setSubGridPen(QPen(QColor(80, 80, 80), 1, Qt::DotLine));
  ax->xAxis()->grid()->setSubGridVisible(true);
  ax->yAxis()->grid()->setSubGridVisible(true);
  ax->xAxis()->grid()->setZeroLinePen(Qt::NoPen);
  ax->yAxis()->grid()->setZeroLinePen(Qt::NoPen);
  QLinearGradient plotGradient;
  plotGradient.setStart(0, 0);
  plotGradient.setFinalStop(0, 350);
  plotGradient.setColorAt(0, QColor(80, 80, 80));
  plotGradient.setColorAt(1, QColor(50, 50, 50));
  customPlot->setBackground(plotGradient);
  QLinearGradient axisRectGradient;
  axisRectGradient.setStart(0, 0);
  axisRectGradient.setFinalStop(0, 350);
  axisRectGradient.setColorAt(0, QColor(80, 80, 80));
  axisRectGradient.setColorAt(1, QColor(30, 30, 30));
  ax->setBackground(axisRectGradient);
  
  ax->yAxis()->setRange(0, 2);
}

void MainWindow::setupAdvancedAxesDemo(QCustomPlot *customPlot)
{
  demoName = "Advanced Axes Demo";
  
  // configure axis rect:
  customPlot->plotLayout()->clear(); // clear default axis rect so we can start from scratch
  QCPAxisRect *wideAxisRect = new QCPAxisRect(customPlot);
  wideAxisRect->setFrame();
  wideAxisRect->axis(QCPAxis::atRight, 0)->setTickLabels(true);
  wideAxisRect->addAxis(QCPAxis::atLeft)->setTickLabelColor(QColor("#6050F8")); // add an extra axis on the left and color its numbers
  QCPLayoutGrid *subLayout = new QCPLayoutGrid;
  // insert axis rect in first row
  QCP_CHECK(customPlot->plotLayout()->addElement(0, 0, std::unique_ptr<QCPAxisRect>(wideAxisRect)),
            "the example cannot build its plot");
  // sub layout in second row (grid layout will grow accordingly)
  QCP_CHECK(customPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPLayoutGrid>(subLayout)),
            "the example cannot build its plot");
  //customPlot->plotLayout()->setRowStretchFactor(1, 2);
  // prepare axis rects that will be placed in the sublayout:
  QCPAxisRect *subRectLeft = new QCPAxisRect(customPlot, false); // false means to not setup default axes
  QCPAxisRect *subRectRight = new QCPAxisRect(customPlot, false);
  QCP_CHECK(subLayout->addElement(0, 0, std::unique_ptr<QCPAxisRect>(subRectLeft)),
            "the example cannot build its plot");
  QCP_CHECK(subLayout->addElement(0, 1, std::unique_ptr<QCPAxisRect>(subRectRight)),
            "the example cannot build its plot");
  subRectRight->setMaximumSize(100, 100); // make bottom right axis rect size fixed 100x100
  subRectRight->setMinimumSize(100, 100); // make bottom right axis rect size fixed 100x100
  // setup axes in sub layout axis rects:
  QCP_CHECK(subRectLeft->addAxes(QCPAxis::atBottom | QCPAxis::atLeft).size() == 2,
            "the example cannot give its rect two axes");
  QCP_CHECK(subRectRight->addAxes(QCPAxis::atBottom | QCPAxis::atRight).size() == 2,
            "the example cannot give its rect two axes");
  subRectLeft->axis(QCPAxis::atLeft)->ticker()->setTickCount(2);
  subRectRight->axis(QCPAxis::atRight)->ticker()->setTickCount(2);
  subRectRight->axis(QCPAxis::atBottom)->ticker()->setTickCount(2);
  subRectLeft->axis(QCPAxis::atBottom)->grid()->setVisible(true);
  // align the left and right edges of the top and bottom axis rects:
  QCP_CHECK(QCPAlignmentGroup::create(
                { QCPHandle<QCPLayoutElement>(subRectLeft), QCPHandle<QCPLayoutElement>(wideAxisRect) },
                QCP::msLeft),
            "the example cannot align the left edges");
  QCP_CHECK(QCPAlignmentGroup::create(
                { QCPHandle<QCPLayoutElement>(subRectRight), QCPHandle<QCPLayoutElement>(wideAxisRect) },
                QCP::msRight),
            "the example cannot align the right edges");
  // move newly created axes on "axes" layer and grids on "grid" layer:
  for (const auto &rect : customPlot->axisRects())
    for (const auto &axis : rect->axes())
    {
      QCP_CHECK(axis->setLayer("axes"), "an axis cannot join the axes layer");
      QCP_CHECK(axis->grid()->setLayer("grid"), "a grid cannot join the grid layer");
    }
  
  // prepare data:
  QVector<double> cosKeys(21), cosValues(21), gaussKeys(50), gaussValues(50);
  QVector<QCPGraphData> dataRandom(100);
  QVector<double> x3, y3;
  std::srand(3);
  for (int i=0; i<cosKeys.size(); ++i)
  {
    cosKeys[i] = i/(double)(cosKeys.size()-1)*10-5.0;
    cosValues[i] = qCos(cosKeys[i]);
  }
  for (int i=0; i<gaussKeys.size(); ++i)
  {
    gaussKeys[i] = i/(double)gaussKeys.size()*10-5.0;
    gaussValues[i] = qExp(-gaussKeys[i]*gaussKeys[i]*0.2)*1000;
  }
  for (int i=0; i<dataRandom.size(); ++i)
  {
    dataRandom[i].key = i/(double)dataRandom.size()*10;
    dataRandom[i].value = std::rand()/(double)RAND_MAX-0.5+dataRandom[qMax(0, i-1)].value;
  }
  x3 << 1 << 2 << 3 << 4;
  y3 << 2 << 2.5 << 4 << 1.5;
  
  // create and configure plottables:
  auto mainGraphCos = wideAxisRect->line(cosKeys, cosValues);
  mainGraphCos->valueAxis()->setRange(-1, 1);
  mainGraphCos->rescaleKeyAxis();
  mainGraphCos->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle, QPen(Qt::black), QBrush(Qt::white), 6));
  mainGraphCos->setPen(QPen(QColor(120, 120, 120), 2));
  auto mainGraphGauss = wideAxisRect->add<QCPGraph>(wideAxisRect->xAxis(),
                                                    wideAxisRect->axis(QCPAxis::atLeft, 1));
  mainGraphGauss->setData(gaussKeys, gaussValues);
  mainGraphGauss->setPen(QPen(QColor("#8070B8"), 2));
  mainGraphGauss->setBrush(QColor(110, 170, 110, 30));
  QCP_CHECK(wideAxisRect->fillBetween(mainGraphCos, mainGraphGauss,
                                      { .brush = QColor(255, 161, 0, 50) }),
            "the example cannot fill between the graphs");
  mainGraphGauss->valueAxis()->setRange(0, 1000);
  mainGraphGauss->rescaleKeyAxis();
  
  auto subGraphRandom = subRectLeft->add<QCPGraph>(subRectLeft->axis(QCPAxis::atBottom),
                                                   subRectLeft->axis(QCPAxis::atLeft));
  setGraphPoints(subGraphRandom, dataRandom);
  subGraphRandom->setLineStyle(QCPGraph::lsImpulse);
  subGraphRandom->setPen(QPen(QColor("#FFA100"), 1.5));
  subGraphRandom->rescaleAxes();
  
  auto subBars = subRectRight->add<QCPBars>(subRectRight->axis(QCPAxis::atBottom),
                                            subRectRight->axis(QCPAxis::atRight));
  subBars->setWidth(3/(double)x3.size());
  subBars->setData(x3, y3);
  subBars->setPen(QPen(Qt::black));
  subBars->setAntialiased(false);
  subBars->setAntialiasedFill(false);
  subBars->setBrush(QColor("#705BE8"));
  subBars->keyAxis()->setSubTicks(false);
  subBars->rescaleAxes();
  // setup a ticker for subBars key axis that only gives integer ticks:
  auto intTicker = QSharedPointer<QCPAxisTickerFixed>::create();
  intTicker->setTickStep(1.0);
  intTicker->setScaleStrategy(QCPAxisTickerFixed::ssMultiples);
  subBars->keyAxis()->setTicker(intTicker);
}

void MainWindow::setupColorMapDemo(QCustomPlot *customPlot)
{
  demoName = "Color Map Demo";
  auto ax = customPlot->axisRect();

  ax->setFrame();
  ax->xAxis()->setLabel("x");
  ax->yAxis()->setLabel("y");

  const int nx = 200;
  const int ny = 200;
  std::vector<double> keys(nx), values(ny), field(nx * ny);
  for (int i = 0; i < nx; ++i)
    keys[i] = -4 + 8.0 * i / (nx - 1);
  for (int j = 0; j < ny; ++j)
    values[j] = -4 + 8.0 * j / (ny - 1);
  for (int i = 0; i < nx; ++i)
  {
    for (int j = 0; j < ny; ++j)
    {
      const double x = keys[i];
      const double y = values[j];
      const double r = 3*qSqrt(x*x+y*y)+1e-2;
      field[i * ny + j] = 2*x*(qCos(r+2)/r-qSin(r+2)/r); // the B field strength of dipole radiation (modulo physical constants)
    }
  }

  ax->colorMap(keys, values, field, { .gradient = QCPColorGradient::gpPolar });
  ax->colorScale()->axis()->setLabel("Magnetic Field Strength");

  // rescale the key (x) and value (y) axes so the whole color map is visible:
}

void MainWindow::setupFinancialDemo(QCustomPlot *customPlot)
{
  demoName = "Financial Charts Demo";
  customPlot->legend->setVisible(true);

  customPlot->setAxisRectGrid(2, 1, { .shareX = true, .rowStretch = { 1, 0.35 } });
  auto ax = customPlot->axisRect(0, 0);
  auto volumeAxisRect = customPlot->axisRect(1, 0);
  QCP_CHECK(volumeAxisRect->axis(QCPAxis::atBottom)->setLayer("axes"),
            "the volume axis cannot join the axes layer");
  QCP_CHECK(volumeAxisRect->axis(QCPAxis::atBottom)->grid()->setLayer("grid"),
            "the volume grid cannot join the grid layer");
  customPlot->plotLayout()->setRowSpacing(0);
  volumeAxisRect->setAutoMargins(QCP::msLeft|QCP::msRight|QCP::msBottom);
  volumeAxisRect->setMargins(QMargins(0, 0, 0, 0));
  
  // generate two sets of random walk data (one for candlestick and one for ohlc chart):
  int n = 500;
  QVector<double> time(n), value1(n), value2(n);
  QDateTime start(QDate(2014, 6, 11), QTime(0, 0));
  start.setTimeSpec(Qt::UTC);
  double startTime = start.toMSecsSinceEpoch()/1000.0;
  double binSize = 3600*24; // bin data in 1 day intervals
  time[0] = startTime;
  value1[0] = 60;
  value2[0] = 20;
  std::srand(9);
  for (int i=1; i<n; ++i)
  {
    time[i] = startTime + 3600*i;
    value1[i] = value1[i-1] + (std::rand()/(double)RAND_MAX-0.5)*10;
    value2[i] = value2[i-1] + (std::rand()/(double)RAND_MAX-0.5)*3;
  }
  
  // create candlestick chart:
  auto candlesticks = ax->add<QCPFinancial>();
  candlesticks->setName("Candlestick");
  candlesticks->setChartStyle(QCPFinancial::csCandlestick);
  candlesticks->data()->set(QCPFinancial::timeSeriesToOhlc(time, value1, binSize, startTime));
  candlesticks->setWidth(binSize*0.9);
  candlesticks->setTwoColored(true);
  candlesticks->setBrushPositive(QColor(245, 245, 245));
  candlesticks->setBrushNegative(QColor(40, 40, 40));
  candlesticks->setPenPositive(QPen(QColor(0, 0, 0)));
  candlesticks->setPenNegative(QPen(QColor(0, 0, 0)));
  
  // create ohlc chart:
  auto ohlc = ax->add<QCPFinancial>();
  ohlc->setName("OHLC");
  ohlc->setChartStyle(QCPFinancial::csOhlc);
  ohlc->data()->set(QCPFinancial::timeSeriesToOhlc(time, value2, binSize/3.0, startTime)); // divide binSize by 3 just to make the ohlc bars a bit denser
  ohlc->setWidth(binSize*0.2);
  ohlc->setTwoColored(true);
  
  // create two bar plottables, for positive (green) and negative (red) volume bars:
  customPlot->setAutoAddPlottableToLegend(false);
  auto volumePos = volumeAxisRect->add<QCPBars>();
  auto volumeNeg = volumeAxisRect->add<QCPBars>();
  for (int i=0; i<n/5; ++i)
  {
    int v = std::rand()%20000+std::rand()%20000+std::rand()%20000-10000*3;
    (v < 0 ? volumeNeg : volumePos)->addData(startTime+3600*5.0*i, qAbs(v)); // add data to either volumeNeg or volumePos, depending on sign of v
  }
  volumePos->setWidth(3600*4);
  volumePos->setPen(Qt::NoPen);
  volumePos->setBrush(QColor(100, 180, 110));
  volumeNeg->setWidth(3600*4);
  volumeNeg->setPen(Qt::NoPen);
  volumeNeg->setBrush(QColor(180, 90, 90));
  
  // configure axes of both main and bottom axis rect:
  auto dateTimeTicker = QSharedPointer<QCPAxisTickerDateTime>::create();
  dateTimeTicker->setDateTimeSpec(Qt::UTC);
  dateTimeTicker->setDateTimeFormat("dd. MMMM");
  volumeAxisRect->axis(QCPAxis::atBottom)->setTicker(dateTimeTicker);
  volumeAxisRect->axis(QCPAxis::atBottom)->setTickLabelRotation(15);
  ax->xAxis()->setBasePen(Qt::NoPen);
  ax->xAxis()->setTickLabels(false);
  ax->xAxis()->setTicks(false); // only want vertical grid in main axis rect, so hide xAxis backbone, ticks, and labels
  ax->xAxis()->setTicker(dateTimeTicker);
  customPlot->rescaleAxes(); // the ranges read below predate the first replot
  ax->xAxis()->scaleRange(1.025, ax->xAxis()->range().center());
  ax->yAxis()->scaleRange(1.1, ax->yAxis()->range().center());
}

void MainWindow::setupPolarPlotDemo(QCustomPlot *customPlot)
{
  // Warning: Polar plots are a still a tech preview
  demoName = "Polar Plot Demo";
  
  customPlot->plotLayout()->clear();
  QCPPolarArea *area = new QCPPolarArea(customPlot);
  QCP_CHECK(customPlot->plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)),
            "the example cannot build its plot");
  QCPPolarAxisAngular *angularAxis = area->angularAxis();
  /* This is how we could set the angular axis to show pi symbols instead of degree numbers:
  auto ticker = QSharedPointer<QCPAxisTickerPi>::create();
  ticker->setPiValue(180);
  ticker->setTickCount(8);
  polarAxis->setTicker(ticker);
  */
  angularAxis->setRangeDraggable(false);
  angularAxis->setTickLabelMode(QCPPolarAxisAngular::lmUpright);
  
  area->radialAxis()->setTickLabelMode(QCPPolarAxisRadial::lmUpright);
  area->radialAxis()->setTickLabelRotation(0);
  area->radialAxis()->setAngle(45);
  
  area->grid()->setAngularPen(QPen(QColor(200, 200, 200), 0, Qt::SolidLine));
  area->grid()->setSubGridType(QCPPolarGrid::gtAll);
  
  auto g1 = area->add<QCPPolarGraph>();
  auto g2 = area->add<QCPPolarGraph>();
  g2->setPen(QPen(QColor(255, 150, 20)));
  g2->setBrush(QColor(255, 150, 20, 50));
  g1->setScatterStyle(QCPScatterStyle::ssDisc);
  for (int i=0; i<100; ++i)
  {
    g1->addData(i/100.0*360.0, qSin(i/100.0*M_PI*8)*8+1);
    g2->addData(i/100.0*360.0, qSin(i/100.0*M_PI*6)*2);
  }
  angularAxis->setRange(0, 360);
  area->radialAxis()->setRange(-10, 10);
}

void MainWindow::realtimeDataSlot()
{
  static QTime timeStart = QTime::currentTime();
  // calculate two new data points:
  double key = timeStart.msecsTo(QTime::currentTime())/1000.0; // time elapsed since start of demo, in seconds
  static double lastPointKey = 0;
  if (key-lastPointKey > 0.002) // at most add point every 2 ms
  {
    // add data to lines:
    realtimeBlueGraph->addData(key, qSin(key)+std::rand()/(double)RAND_MAX*1*qSin(key/0.3843));
    realtimeRedGraph->addData(key, qCos(key)+std::rand()/(double)RAND_MAX*0.5*qSin(key/0.4364));
    // rescale value (vertical) axis to fit the current data:
    //realtimeBlueGraph->rescaleValueAxis();
    //realtimeRedGraph->rescaleValueAxis(true);
    lastPointKey = key;
  }
  // make key axis range scroll with the data (at a constant range size of 8):
  realtimeKeyAxis->setRange(key, 8, Qt::AlignRight);
  ui->customPlot->replot();
  
  // calculate frames per second:
  static double lastFpsKey;
  static int frameCount;
  ++frameCount;
  if (key-lastFpsKey > 2) // average fps over 2 seconds
  {
    ui->statusBar->showMessage(
          QString("%1 FPS, Total Data points: %2")
          .arg(frameCount/(key-lastFpsKey), 0, 'f', 0)
          .arg(realtimeBlueGraph->dataCount()+realtimeRedGraph->dataCount())
          , 0);
    lastFpsKey = key;
    frameCount = 0;
  }
}

void MainWindow::bracketDataSlot()
{
  double secs = QCPAxisTickerDateTime::dateTimeToKey(QDateTime::currentDateTime());
  
  // update data to make phase move:
  int n = 500;
  double phase = secs*5;
  double k = 3;
  QVector<double> x(n), y(n);
  for (int i=0; i<n; ++i)
  {
    x[i] = i/(double)(n-1)*34 - 17;
    y[i] = qExp(-x[i]*x[i]/20.0)*qSin(k*x[i]+phase);
  }
  itemDemoGraph->setData(x, y);
  
  itemDemoPhaseTracer->setGraphKey((8*M_PI+fmod(M_PI*1.5-phase, 6*M_PI))/k);
  
  ui->customPlot->replot();
  
  // calculate frames per second:
  double key = secs;
  static double lastFpsKey;
  static int frameCount;
  ++frameCount;
  if (key-lastFpsKey > 2) // average fps over 2 seconds
  {
    ui->statusBar->showMessage(
          QString("%1 FPS, Total Data points: %2")
          .arg(frameCount/(key-lastFpsKey), 0, 'f', 0)
          .arg(itemDemoGraph->dataCount())
          , 0);
    lastFpsKey = key;
    frameCount = 0;
  }
}

bool MainWindow::shots(const QString &directory)
{
  QDir().mkpath(directory);
  resize(800, 600);
  show();
  QCoreApplication::processEvents();
  bool written = true;
  for (int index = 0; index <= demoCount; ++index)
  {
    resetPlot();
    setupAnyDemo(index);
    written = saveShot(index, directory) && written;
  }
  return written;
}

void MainWindow::setupAnyDemo(int index)
{
  if (index < demoCount)
  {
    setupDemo(index);
    return;
  }
  demoName = "Playground";
  setupPlayground(ui->customPlot);
}

void MainWindow::settleDemo()
{
  if (!dataTimer.isActive())
    return;
  QEventLoop settle;
  QTimer::singleShot(2000, &settle, &QEventLoop::quit);
  settle.exec();
  dataTimer.stop();
}

bool MainWindow::saveShot(int index, const QString &directory)
{
  settleDemo();
  ui->customPlot->replot();
  return ui->customPlot->savePng(QDir(directory).filePath(shotName(index)), 800, 600);
}

void MainWindow::resetPlot()
{
  dataTimer.stop();
  dataTimer.disconnect();
  delete ui->customPlot;
  ui->customPlot = new QCustomPlot(ui->centralWidget);
  ui->verticalLayout->addWidget(ui->customPlot);
  itemDemoPhaseTracer = { };
  itemDemoGraph = { };
}

QString MainWindow::shotName(int index) const
{
  QString name = demoName.toLower();
  name.replace(' ', '-');
  return QString("%1-%2.png").arg(index, 2, 10, QLatin1Char('0')).arg(name);
}

void MainWindow::setupPlayground(QCustomPlot *customPlot)
{
  Q_UNUSED(customPlot)
}

MainWindow::~MainWindow()
{
  delete ui;
}
