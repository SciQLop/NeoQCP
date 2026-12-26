#include "test-qcpcurve.h"
#include "../misuse-recorder.h"
#include "painting/draw-commands.h"
#include "vector2d.h"
#include <QMainWindow>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <random>
#include <set>
#include <vector>

namespace
{
//! A curve that says what it recorded: mCore is the adapter's, protected.
class InspectableCurve : public QCPCurve
{
public:
  using QCPCurve::QCPCurve;

  const QCPDrawList& recording() const { return mCore.recordedList(); }

  int polylineNaNs() const { return mCore.recordedPolylineNaNs(); }
  using QCPPlottable1D<QCPCurveData, QCPLine>::drawLegendIcon;
};

InspectableCurve* inspectable(QCPCurve* curve)
{
  return static_cast<InspectableCurve*>(curve);
}

//! Five points, keys out of order in x but sorted by t, as a curve may be.
void setFivePoints(QCPCurve* curve)
{
  curve->setData(QVector<double> { 0, 1, 2, 3, 4 }, QVector<double> { 0, 1, 0, 2, 3 });
}

std::vector<const qcp::PolylineDataCmd*> polylines(const QCPDrawList& list)
{
  std::vector<const qcp::PolylineDataCmd*> lines;
  for (const qcp::QCPDrawCommand& command : list.commands)
      if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
          lines.push_back(line);
  return lines;
}

int polygonCount(const QCPDrawList& list)
{
  return static_cast<int>(std::count_if(
      list.commands.begin(), list.commands.end(), [](const qcp::QCPDrawCommand& command)
      { return std::holds_alternative<qcp::PolygonCmd>(command); }));
}

QImage renderOf(QCustomPlot* plot)
{
  return plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
}

//! A setter every drawing path must honour: the layer it dirties and the pixels it changes.
struct CurveSetterCase
{
  QString name;
  std::function<void(QCPCurve*)> prepare;
  std::function<void(QCPCurve*)> change;
};

const std::vector<CurveSetterCase>& curveSetterCases()
{
  const auto markersOn = [](QCPCurve* curve)
  { curve->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 7 })); };
  static const std::vector<CurveSetterCase> cases = {
      { QStringLiteral("setPen"),
        { },
        [](QCPCurve* curve) { curve->setPen(QPen(Qt::darkGreen, 4)); } },
      { QStringLiteral("setBrush"),
        { },
        [](QCPCurve* curve) { curve->setBrush(QBrush(QColor(0, 160, 255, 120))); } },
      { QStringLiteral("setLineStyle"),
        { },
        [](QCPCurve* curve) { curve->setLineStyle(QCPCurve::lsNone); } },
      { QStringLiteral("setScatterStyle"),
        { },
        [](QCPCurve* curve)
        { curve->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 9 })); } },
      { QStringLiteral("setScatterSkip"), markersOn,
        [](QCPCurve* curve) { curve->setScatterSkip(1); } },
      { QStringLiteral("setComponentLineStyle"),
        { },
        [](QCPCurve* curve) { curve->setComponentLineStyle(0, QCPLine::lsNone); } },
      { QStringLiteral("setColorValuesThroughTheBase"),
        { },
        [](QCPCurve* curve)
        {
            std::vector<double> values(static_cast<size_t>(curve->dataCount()));
            for (size_t i = 0; i < values.size(); ++i)
                values[i] = static_cast<double>(i);
            static_cast<QCPLine*>(curve)->setColorValues(std::move(values));
        } },
      { QStringLiteral("setColorValues"),
        { },
        [](QCPCurve* curve)
        {
            std::vector<double> values(static_cast<size_t>(curve->dataCount()));
            for (size_t i = 0; i < values.size(); ++i)
                values[i] = static_cast<double>(i);
            curve->setColorValues(std::move(values));
        } },
      { QStringLiteral("setColorScale"),
        [](QCPCurve* curve)
        {
            std::vector<double> values(static_cast<size_t>(curve->dataCount()));
            for (size_t i = 0; i < values.size(); ++i)
                values[i] = static_cast<double>(i);
            curve->setColorValues(std::move(values));
        },
        [](QCPCurve* curve)
        {
            auto* scale = new QCPColorScale(curve->parentPlot());
            scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
            curve->setColorScale(QCPHandle<QCPColorScale>(scale));
        } },
  };
  return cases;
}
} // namespace

void TestQCPCurve::init()
{
  mPlot = new QCustomPlot(0);
  mPlot->resize(400, 300);
  mCurve = mPlot->add<InspectableCurve>().get();
}

void TestQCPCurve::cleanup()
{
  delete mPlot;
}

void TestQCPCurve::dataManipulation()
{
  QVERIFY(mCurve->dataCount() == 0);
  
  QVector<double> t, x, y;
  t << -1 << 1 << -2 << 2;
  x <<  1 << 2 << 3 << 4;
  y << 10 << 9 << 12 << 15;
  
  mCurve->setData(t, x, y);
  QCOMPARE(mCurve->dataCount(), 4);
  // data should be sorted by t:
  QCOMPARE(mCurve->at(0).t, -2.0);
  QCOMPARE(mCurve->at(1).t, -1.0);
  QCOMPARE(mCurve->at(2).t, 1.0);
  QCOMPARE(mCurve->at(3).t, 2.0);
  QCOMPARE(mCurve->at(0).value, 12.0);
  QCOMPARE(mCurve->at(1).value, 10.0);
  QCOMPARE(mCurve->at(2).value, 9.0);
  QCOMPARE(mCurve->at(3).value, 15.0);
  QCOMPARE(mCurve->at(0).key, 3.0);
  QCOMPARE(mCurve->at(1).key, 1.0);
  QCOMPARE(mCurve->at(2).key, 2.0);
  QCOMPARE(mCurve->at(3).key, 4.0);
  
  // data removal:
  mCurve->removeDataBefore(0);
  QCOMPARE(mCurve->dataCount(), 2);
  QCOMPARE(mCurve->at(0).t, 1.0);
  QCOMPARE(mCurve->at(1).t, 2.0);
  
  mCurve->setData(t, x, y);
  mCurve->removeDataAfter(0);
  QCOMPARE(mCurve->dataCount(), 2);
  QCOMPARE(mCurve->at(0).t, -2.0);
  QCOMPARE(mCurve->at(1).t, -1.0);
  
  mCurve->setData(t, x, y);
  mCurve->removeData(-1.1, -0.9);
  QCOMPARE(mCurve->dataCount(), 3);
  QCOMPARE(mCurve->at(0).t, -2.0);
  QCOMPARE(mCurve->at(1).t, 1.0);
  QCOMPARE(mCurve->at(2).t, 2.0);
  
  mCurve->setData(t, x, y);
  mCurve->removeData(-2.1, -1.9);
  QCOMPARE(mCurve->dataCount(), 3);
  QCOMPARE(mCurve->at(0).t, -1.0);
  QCOMPARE(mCurve->at(1).t, 1.0);
  QCOMPARE(mCurve->at(2).t, 2.0);
  
  mCurve->setData(t, x, y);
  mCurve->removeData(1.9, 2.1);
  QCOMPARE(mCurve->dataCount(), 3);
  QCOMPARE(mCurve->at(0).t, -2.0);
  QCOMPARE(mCurve->at(1).t, -1.0);
  QCOMPARE(mCurve->at(2).t, 1.0);
  
  mCurve->setData(t, x, y);
  mCurve->removeData(-1.1, 1.1);
  QCOMPARE(mCurve->dataCount(), 2);
  QCOMPARE(mCurve->at(0).t, -2.0);
  QCOMPARE(mCurve->at(1).t, 2.0);
  
  mCurve->setData(t, x, y);
  mCurve->setDataSource(nullptr);
  QCOMPARE(mCurve->dataCount(), 0);
  
  // add single data points:
  mCurve->addData(5, 12, 6);
  QCOMPARE(mCurve->dataCount(), 1);
  mCurve->addData(4, 14, 5);
  QCOMPARE(mCurve->dataCount(), 2);
  QCOMPARE(mCurve->at(0).value, 5.0);
  QCOMPARE(mCurve->at(1).value, 6.0);
  
  mCurve->setData(t, x, y);
  mCurve->addData(3, 12, 4);
  QCOMPARE(mCurve->dataCount(), 5);
  QCOMPARE(mCurve->at(0).value, 12.0);
  QCOMPARE(mCurve->at(1).value, 10.0);
  QCOMPARE(mCurve->at(2).value, 9.0);
  QCOMPARE(mCurve->at(3).value, 15.0);
  QCOMPARE(mCurve->at(4).value, 4.0);
  
  mCurve->setData(t, x, y);
  mCurve->addData(QVector<double>() << 3 << 4 << 5, QVector<double>() << 17 << 16 << 15, QVector<double>() << 4 << 5 << 6);
  QCOMPARE(mCurve->dataCount(), 7);
  QCOMPARE(mCurve->at(0).value, 12.0);
  QCOMPARE(mCurve->at(1).value, 10.0);
  QCOMPARE(mCurve->at(2).value, 9.0);
  QCOMPARE(mCurve->at(3).value, 15.0);
  QCOMPARE(mCurve->at(4).value, 4.0);
  QCOMPARE(mCurve->at(5).value, 5.0);
  QCOMPARE(mCurve->at(6).value, 6.0);
}

void TestQCPCurve::dataSharing()
{
  QCPCurve *curve2 = mPlot->add<QCPCurve>().get();
  
  auto data = std::make_shared<QCPGrowableDataSource>(
      std::vector<double> { -1, 1, -2, 2 },
      std::vector<std::vector<double>> { { 1, 2, 0, 3 }, { 10, 9, 12, 15 } });
  mCurve->setDataSource(data);
  curve2->setDataSource(data);
  
  QCOMPARE(mCurve->dataCount(), 4);
  QCOMPARE(curve2->dataCount(), 4);
  QVERIFY(data->append(4, std::vector<double> { 9, 5 })); // modify from outside
  QCOMPARE(mCurve->dataCount(), 5);
  QCOMPARE(curve2->dataCount(), 5);
  data.reset(); // clear external reference, internals should live on
  QVERIFY(!data);
  QCOMPARE(mCurve->dataCount(), 5);
  QCOMPARE(curve2->dataCount(), 5);
  
  // decouple data again:
  mCurve->setDataSource(nullptr);
  mCurve->addData(1, 1);
  QCOMPARE(mCurve->dataCount(), 1);
  QCOMPARE(curve2->dataCount(), 5);
}


// The whole curve is one polyline of data-space vertices: keys that are not sorted must not be
// cut into a key window, and no clipping helper may rewrite the data.
void TestQCPCurve::curveIsOnePolylineCommand()
{
  setFivePoints(mCurve);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  const QCPDrawList& recording = inspectable(mCurve)->recording();
  const std::vector<const qcp::PolylineDataCmd*> lines = polylines(recording);
  QCOMPARE(lines.size(), std::size_t(1));
  QCOMPARE(lines.front()->points->size(), std::size_t(5));
  QCOMPARE(recording.commands.size(), std::size_t(1));
  QVERIFY(qcp::commandKind(*std::get_if<qcp::PolylineDataCmd>(&recording.commands.front())).gpu);
}

// QCPCurve keeps its 2.x line style names but only a plain line and no line are expressible: a
// step or an impulse would need vertices the curve's data does not have.
void TestQCPCurve::curveRefusesAStepStyle()
{
  test_misuse::calls.clear();
  qcp::setMisuseHandler(test_misuse::record);
  mCurve->setLineStyle(static_cast<QCPCurve::LineStyle>(QCPLine::lsStepLeft));
  qcp::setMisuseHandler(nullptr);

  QCOMPARE(test_misuse::calls.size(), std::size_t(1));
  QCOMPARE(mCurve->lineStyle(), QCPCurve::lsLine);
}

// The component setter is the same door as setLineStyle: a step style is refused there too.
void TestQCPCurve::curveRefusesAStepComponentStyle()
{
  test_misuse::calls.clear();
  qcp::setMisuseHandler(test_misuse::record);
  mCurve->setComponentLineStyle(0, QCPLine::lsStepLeft);
  qcp::setMisuseHandler(nullptr);

  QCOMPARE(test_misuse::calls.size(), std::size_t(1));
  QCOMPARE(mCurve->lineStyle(), QCPCurve::lsLine);
}

// A marker style with no pen of its own takes the curve's pen, in the legend as on the plot.
void TestQCPCurve::legendIconMarkerTakesTheCurvePen()
{
  mCurve->setPen(QPen(Qt::red, 2));
  mCurve->setLineStyle(QCPCurve::lsNone);
  mCurve->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 10 }));
  QImage image(40, 20, QImage::Format_ARGB32);
  image.fill(Qt::white);
  QCPPainter painter(&image);
  inspectable(mCurve)->drawLegendIcon(&painter, QRectF(0, 0, 40, 20));
  painter.end();
  QCOMPARE(image.pixelColor(20, 10).rgb(), QColor(Qt::red).rgb());
}

// Colour by scalar goes through the shared coloured polyline: one colour per vertex, taken from
// the data index the vertex came from.
void TestQCPCurve::curveColoursByValue()
{
  setFivePoints(mCurve);
  mCurve->setGradient(QCPColorGradient(QCPColorGradient::gpJet));
  mCurve->setDataRange(QCPRange(0, 4));
  mCurve->setColorValues(std::vector<double> { 0, 1, 2, 3, 4 });
  QVERIFY(mCurve->hasColorValues());
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  const std::vector<const qcp::PolylineDataCmd*> lines
      = polylines(inspectable(mCurve)->recording());
  QCOMPARE(lines.size(), std::size_t(1));
  const std::shared_ptr<const std::vector<QRgb>>& colours = lines.front()->colours;
  QVERIFY2(colours, "the polyline carries no per-vertex colours");
  QCOMPARE(colours->size(), lines.front()->points->size());
  const std::set<QRgb> distinct(colours->begin(), colours->end());
  QVERIFY2(distinct.size() > 1, "every vertex took the same colour");
}

// Colour values belong to the data they were set for: new data of another size draws uncoloured,
// as a multigraph does, instead of putting the old colours on the wrong points.
void TestQCPCurve::newDataOfAnotherSizeDrawsUncoloured()
{
  setFivePoints(mCurve);
  mCurve->setDataRange(QCPRange(0, 4));
  mCurve->setColorValues(std::vector<double> { 0, 1, 2, 3, 4 });
  mCurve->setData(QVector<double> { 0, 1, 2 }, QVector<double> { 0, 1, 0 });
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  const std::vector<const qcp::PolylineDataCmd*> lines
      = polylines(inspectable(mCurve)->recording());
  QCOMPARE(lines.size(), std::size_t(1));
  QVERIFY2(!lines.front()->colours, "the old colours were put on the new points");
}

// The fill is one polygon of data-space positions, not a triangulation: the replay rasterises it,
// which is what a self-crossing curve needs.
void TestQCPCurve::curveFillIsAPolygon()
{
  setFivePoints(mCurve);
  mCurve->setBrush(QBrush(QColor(0, 160, 255, 120)));
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  const QCPDrawList& recording = inspectable(mCurve)->recording();
  QCOMPARE(polygonCount(recording), 1);
  for (const qcp::QCPDrawCommand& command : recording.commands)
      if (const auto* polygon = std::get_if<qcp::PolygonCmd>(&command))
      {
          QCOMPARE(polygon->points.size(), std::size_t(5));
          QVERIFY(qcp::allPositionsIn<QCP::Data>(polygon->points));
          QCOMPARE(polygon->pen.style(), Qt::NoPen);
          QVERIFY(polygon->brush.style() != Qt::NoBrush);
      }

  mCurve->setBrush(Qt::NoBrush);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  QCOMPARE(polygonCount(inspectable(mCurve)->recording()), 0);
}

// The selected data range draws with the selection decorator's pen, as it did before the port,
// while the unselected ranges keep the curve's own pen.
void TestQCPCurve::selectedSegmentUsesTheSelectedPen()
{
  mCurve->setData(QVector<double> { 0, 1, 2, 3, 4, 5, 6, 7 },
                  QVector<double> { 0, 1, 0, 2, 3, 2, 1, 0 });
  mCurve->setSelectable(QCP::stDataRange);
  mCurve->setSelection(QCPDataSelection(QCPDataRange(2, 6)));
  const QPen selectedPen(QColor(220, 0, 0), 7);
  mCurve->selectionDecorator()->setPen(selectedPen);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  const std::vector<const qcp::PolylineDataCmd*> lines
      = polylines(inspectable(mCurve)->recording());
  QCOMPARE(lines.size(), std::size_t(3));
  int selected = 0;
  int unselected = 0;
  for (const qcp::PolylineDataCmd* line : lines)
  {
      if (line->pen.color() == selectedPen.color() && line->pen.width() == selectedPen.width())
          ++selected;
      else
          ++unselected;
  }
  QCOMPARE(selected, 1);
  QCOMPARE(unselected, 2);
}

// A click midway along a segment is far from both data points: the hit test must measure the
// segments, not only the vertices.
void TestQCPCurve::clickOnASegmentSelectsTheCurve()
{
  mCurve->setData(QVector<double> { 0, 1, 2 }, QVector<double> { 1, 1, 1 });
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  const QPointF pos(mPlot->xAxis->coordToPixel(0.5), mPlot->yAxis->coordToPixel(1.0));
  const QPointF first(mPlot->xAxis->coordToPixel(0.0), mPlot->yAxis->coordToPixel(1.0));
  const QPointF second(mPlot->xAxis->coordToPixel(1.0), mPlot->yAxis->coordToPixel(1.0));
  const double toNearestPoint
      = std::min(QCPVector2D(pos - first).length(), QCPVector2D(pos - second).length());
  QVERIFY2(toNearestPoint > mPlot->selectionTolerance().px * 3,
           "the click is not between the data points");

  QVariant details;
  const double distance = mCurve->selectTest(pos, false, &details);
  QVERIFY2(distance >= 0.0, "the segment between two data points was not hit");
  QVERIFY2(distance < mPlot->selectionTolerance().px, "the hit is farther than the tolerance");
  QVERIFY(!details.value<QCPDataSelection>().isEmpty());
}

// A NaN in the data breaks the line: the vertex stays in the polyline and both replays split it
// there.
void TestQCPCurve::nanBreaksTheCurveLine()
{
  mCurve->setData(QVector<double> { 0, 1, 2, 3 }, QVector<double> { 0, 1, qQNaN(), 3 });
  mPlot->replot(QCustomPlot::rpImmediateRefresh);

  const std::vector<const qcp::PolylineDataCmd*> lines
      = polylines(inspectable(mCurve)->recording());
  QCOMPARE(lines.size(), std::size_t(1));
  QCOMPARE(lines.front()->points->size(), std::size_t(4));
  QCOMPARE(inspectable(mCurve)->polylineNaNs(), 1);
}

// A NaN row splits a filled curve: each side fills as its own shape, the same pixels as the curve
// split in two, with no spike to a NaN vertex and no fill bridging the gap.
void TestQCPCurve::nanSplitsTheCurveFill()
{
  const QBrush brush(QColor(0, 160, 255));
  const auto frame = [](QCustomPlot* plot) {
      plot->xAxis->setRange(0, 9);
      plot->yAxis->setRange(0, 5);
  };
  mCurve->setPen(QPen(Qt::NoPen));
  mCurve->setBrush(brush);
  mCurve->setData(QVector<double> { 0, 1, 2, 3, 4, 5, 6 },
                  QVector<double> { 1, 3, 2, 4.5, 6, 8, 7 },
                  QVector<double> { 1, 1, 4, qQNaN(), 1, 1, 4 });
  frame(mPlot);
  const QImage withNaN = renderOf(mPlot);

  QCustomPlot split;
  split.resize(400, 300);
  for (const auto& [keys, values] :
       { std::pair { QVector<double> { 1, 3, 2 }, QVector<double> { 1, 1, 4 } },
         std::pair { QVector<double> { 6, 8, 7 }, QVector<double> { 1, 1, 4 } } })
  {
      auto* half = split.add<QCPCurve>().get();
      half->setPen(QPen(Qt::NoPen));
      half->setBrush(brush);
      half->setData(keys, values);
  }
  frame(&split);
  const QImage reference = renderOf(&split);

  const auto at = [&](const QImage& image, double key, double value) {
      return QColor(image.pixel(QPoint(int(mPlot->xAxis->coordToPixel(key)),
                                       int(mPlot->yAxis->coordToPixel(value)))));
  };
  QCOMPARE(at(withNaN, 2, 2), brush.color());
  QCOMPARE(at(withNaN, 7, 2), brush.color());
  QCOMPARE(at(withNaN, 4.5, 2.4), at(reference, 4.5, 2.4));
  QVERIFY(withNaN == reference);
}

void TestQCPCurve::noSetterIsIgnored_data()
{
  QTest::addColumn<QString>("setter");
  for (const CurveSetterCase& c : curveSetterCases())
      QTest::newRow(qPrintable(c.name)) << c.name;
}

void TestQCPCurve::noSetterIsIgnored()
{
  QFETCH(QString, setter);
  const auto& cases = curveSetterCases();
  const auto it = std::find_if(cases.begin(), cases.end(),
                               [&](const CurveSetterCase& c) { return c.name == setter; });
  QVERIFY(it != cases.end());

  class DirtyAwarePlot : public QCustomPlot
  {
  public:
      using QCustomPlot::hasInvalidatedPaintBuffers;
  };

  DirtyAwarePlot plot;
  plot.resize(400, 300);
  auto* curve = plot.add<QCPCurve>().get();
  setFivePoints(curve);
  plot.xAxis->setRange(0, 4);
  plot.yAxis->setRange(0, 3);
  if (it->prepare)
      it->prepare(curve);
  plot.replot(QCustomPlot::rpImmediateRefresh);
  QVERIFY2(!plot.hasInvalidatedPaintBuffers(), "the frame was not clean before the change");
  const QImage before = renderOf(&plot);

  it->change(curve);

  QVERIFY2(plot.hasInvalidatedPaintBuffers(),
           qPrintable(setter + QStringLiteral(" marked nothing dirty")));
  plot.replot(QCustomPlot::rpImmediateRefresh);
  const QImage after = renderOf(&plot);
  QVERIFY2(before != after, qPrintable(setter + QStringLiteral(" changed nothing it draws")));
}

// Against the distance to each row and each segment, one by one: a click skips the rows whose box is far away.
void TestQCPCurve::aClickFindsTheNearestRowOfALongCurve()
{
  std::mt19937 random(11);
  std::normal_distribution<double> step(0, 0.2);
  std::vector<double> t(20'000), keys(t.size()), values(t.size());
  double key = 0, value = 0;
  for (std::size_t i = 0; i < t.size(); ++i)
  {
    t[i] = double(i);
    key = std::clamp(key + step(random), -10.0, 10.0);
    value = std::clamp(value + step(random), -10.0, 10.0);
    keys[i] = key;
    values[i] = i % 1000 < 100 ? qQNaN() : value;
  }
  mCurve->setData(t, keys, values);
  mPlot->xAxis->setRange(-8, 12);
  mPlot->yAxis->setRange(-12, 8);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  std::vector<QPointF> pixels;
  for (std::size_t i = 0; i < t.size(); ++i)
    pixels.push_back(mCurve->coordsToPixels(keys[i], values[i]));

  const QRect rect = mPlot->axisRect()->rect();
  for (int click = 0; click < 200; ++click)
  {
    const QPointF pos(rect.left() + random() % rect.width(), rect.top() + random() % rect.height());
    double rowSqr = std::numeric_limits<double>::max(), lineSqr = rowSqr;
    for (std::size_t i = 0; i < pixels.size(); ++i)
    {
      const double toRow = QCPVector2D(pixels[i] - pos).lengthSquared();
      if (toRow < rowSqr)
        rowSqr = toRow;
      const double toLine = i + 1 < pixels.size()
          ? QCPVector2D(pos).distanceSquaredToLine(pixels[i], pixels[i + 1]) : qQNaN();
      if (toLine < lineSqr)
        lineSqr = toLine;
    }
    QVariant details;
    const double found = mCurve->selectTest(pos, false, &details);
    QVERIFY2(qAbs(found - std::sqrt(std::min(rowSqr, lineSqr))) < 1e-6, qPrintable(QString::number(found)));
    const qsizetype row = details.value<QCPDataSelection>().dataRange(0).begin();
    QVERIFY(qAbs(QCPVector2D(pixels[std::size_t(row)] - pos).lengthSquared() - rowSqr) < 1e-6);
  }
}

void TestQCPCurve::aClickFollowsAnEditOfTheRows()
{
  mCurve->setData(std::vector<double> { 0, 1 }, std::vector<double> { 1, 2 }, std::vector<double> { 1, 1 });
  mPlot->xAxis->setRange(0, 10);
  mPlot->yAxis->setRange(0, 10);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  const QPointF far = mCurve->coordsToPixels(9, 9);
  QVERIFY(mCurve->selectTest(far, false) > mPlot->selectionTolerance().px);

  mCurve->addData(2, 9, 9);

  QVERIFY(mCurve->selectTest(far, false) < 0.01);
}
