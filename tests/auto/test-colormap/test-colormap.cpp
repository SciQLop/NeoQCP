#include <optional>
#include "internals.h"
#include <QPainterPath>
#include "test-colormap.h"
#include <datasource/grid-source-2d.h>
#include <set>
#include "reference-image.h"
#include <QMainWindow>
#include <datasource/soa-datasource-2d.h>
#include <painting/contour-extractor.h>
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed
#include <algorithm>
#include <cmath>
#include <limits>
#include <QDir>
#include <painting/draw-commands.h>

using qcp::detail::Internals;

void TestColorMap::init()
{
  mPlot = new QCustomPlot(0);
  mColorMap = mPlot->add<QCPColorMap>().get();
}

void TestColorMap::QCPColorScale_rescaleDataRange()
{
  QCPColorScale *scale = new QCPColorScale(mPlot);
  QVERIFY(mPlot->plotLayout()->addElement(0, 1,std::unique_ptr<QCPLayoutElement>(scale)));
  
  QCPColorMap *map1 = mPlot->add<QCPColorMap>().get();
  QCPColorMap *map2 = mPlot->add<QCPColorMap>().get();
  map1->setColorScale(QCPHandle<QCPColorScale>(scale));
  map2->setColorScale(QCPHandle<QCPColorScale>(scale));
  map1->data()->setSize(QCP::GridSize { 2, 2 });
  map2->data()->setSize(QCP::GridSize { 2, 2 });
  
  // normal values:
  map1->data()->setCell(QCP::CellIndex { 0, 0 }, 1);
  map1->data()->setCell(QCP::CellIndex { 1, 0 }, 2);
  map1->data()->setCell(QCP::CellIndex { 0, 1 }, 3);
  map1->data()->setCell(QCP::CellIndex { 1, 1 }, 4);
  map1->data()->recalculateDataBounds();
  map2->data()->setCell(QCP::CellIndex { 0, 0 }, 6);
  map2->data()->setCell(QCP::CellIndex { 1, 0 }, 7);
  map2->data()->setCell(QCP::CellIndex { 0, 1 }, 8);
  map2->data()->setCell(QCP::CellIndex { 1, 1 }, 9);
  map2->data()->recalculateDataBounds();
  scale->rescaleDataRange();
  QCOMPARE(map1->dataRange().lower, 1.0);
  QCOMPARE(map1->dataRange().upper, 9.0);
  QCOMPARE(map2->dataRange().lower, 1.0);
  QCOMPARE(map2->dataRange().upper, 9.0);
  QCOMPARE(scale->dataRange().lower, 1.0);
  QCOMPARE(scale->dataRange().upper, 9.0);
  
  // one singular:
  map1->data()->setCell(QCP::CellIndex { 0, 0 }, 2);
  map1->data()->setCell(QCP::CellIndex { 1, 0 }, 2);
  map1->data()->setCell(QCP::CellIndex { 0, 1 }, 2);
  map1->data()->setCell(QCP::CellIndex { 1, 1 }, 2);
  map1->data()->recalculateDataBounds();
  map2->data()->setCell(QCP::CellIndex { 0, 0 }, 6);
  map2->data()->setCell(QCP::CellIndex { 1, 0 }, 7);
  map2->data()->setCell(QCP::CellIndex { 0, 1 }, 8);
  map2->data()->setCell(QCP::CellIndex { 1, 1 }, 9);
  map2->data()->recalculateDataBounds();
  scale->rescaleDataRange();
  QCOMPARE(map1->dataRange().lower, 2.0);
  QCOMPARE(map1->dataRange().upper, 9.0);
  QCOMPARE(map2->dataRange().lower, 2.0);
  QCOMPARE(map2->dataRange().upper, 9.0);
  QCOMPARE(scale->dataRange().lower, 2.0);
  QCOMPARE(scale->dataRange().upper, 9.0);
  
  // both singular:
  map1->data()->setCell(QCP::CellIndex { 0, 0 }, 1);
  map1->data()->setCell(QCP::CellIndex { 1, 0 }, 1);
  map1->data()->setCell(QCP::CellIndex { 0, 1 }, 1);
  map1->data()->setCell(QCP::CellIndex { 1, 1 }, 1);
  map1->data()->recalculateDataBounds();
  map2->data()->setCell(QCP::CellIndex { 0, 0 }, 6);
  map2->data()->setCell(QCP::CellIndex { 1, 0 }, 6);
  map2->data()->setCell(QCP::CellIndex { 0, 1 }, 6);
  map2->data()->setCell(QCP::CellIndex { 1, 1 }, 6);
  map2->data()->recalculateDataBounds();
  scale->rescaleDataRange();
  QCOMPARE(map1->dataRange().lower, 1.0);
  QCOMPARE(map1->dataRange().upper, 6.0);
  QCOMPARE(map2->dataRange().lower, 1.0);
  QCOMPARE(map2->dataRange().upper, 6.0);
  QCOMPARE(scale->dataRange().lower, 1.0);
  QCOMPARE(scale->dataRange().upper, 6.0);
  
  // both singular at same value (range should center on value):
  scale->setDataRange(QCPRange(0, 1));
  map1->data()->setCell(QCP::CellIndex { 0, 0 }, 3);
  map1->data()->setCell(QCP::CellIndex { 1, 0 }, 3);
  map1->data()->setCell(QCP::CellIndex { 0, 1 }, 3);
  map1->data()->setCell(QCP::CellIndex { 1, 1 }, 3);
  map1->data()->recalculateDataBounds();
  map2->data()->setCell(QCP::CellIndex { 0, 0 }, 3);
  map2->data()->setCell(QCP::CellIndex { 1, 0 }, 3);
  map2->data()->setCell(QCP::CellIndex { 0, 1 }, 3);
  map2->data()->setCell(QCP::CellIndex { 1, 1 }, 3);
  map2->data()->recalculateDataBounds();
  scale->rescaleDataRange();
  QCOMPARE(map1->dataRange().lower, 2.5);
  QCOMPARE(map1->dataRange().upper, 3.5);
  QCOMPARE(map2->dataRange().lower, 2.5);
  QCOMPARE(map2->dataRange().upper, 3.5);
  QCOMPARE(scale->dataRange().lower, 2.5);
  QCOMPARE(scale->dataRange().upper, 3.5);
}

void TestColorMap::QCPColorMapData_fillSetsExactValue()
{
  QCPColorMapData data(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
  data.fill(3.5);
  QCOMPARE(data.cell(QCP::CellIndex { 0, 0 }), 3.5);
  QCOMPARE(data.cell(QCP::CellIndex { 1, 0 }), 3.5);
  QCOMPARE(data.cell(QCP::CellIndex { 0, 1 }), 3.5);
  QCOMPARE(data.cell(QCP::CellIndex { 1, 1 }), 3.5);
}

void TestColorMap::QCPColorMapData_constructorZeroInitializes()
{
  QCPColorMapData data(QCP::GridSize { 3, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
  for (int key = 0; key < 3; ++key)
    for (int value = 0; value < 2; ++value)
      QCOMPARE(data.cell(QCP::CellIndex { key, value }), 0.0);
}

void TestColorMap::QCPColorMapData_fillIsSafeOnEmptyMap()
{
  // clear()/setSize(0,0) is the one reachable path where mData is null;
  // this can't force the bad_alloc branch (unsafe/nondeterministic to
  // simulate a real allocation failure), but it exercises the same
  // null-guard fill() now needs.
  QCPColorMapData data(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
  data.clear();
  QVERIFY(data.isEmpty());
  data.fill(3.5);
  QVERIFY(data.isEmpty());
}

void TestColorMap::QCPColorMapData_cellToCoordHandlesSingleCellDimension()
{
  // A 1-cell key dimension is reachable (e.g. SciQLopHistogram2D with
  // x_bins=1): keyIndex/double(mKeySize-1) divides by zero. The value
  // dimension here has the normal size>1 so this also proves the fix
  // doesn't disturb the ordinary calculation.
  QCPColorMapData data(QCP::GridSize { 1, 3 }, QCP::Extent { QCPRange(0, 10), QCPRange(0, 1) });
  double key = -1, value = -1;
  {
    const QCP::Data qcpCoord = data.cellToCoord(QCP::CellIndex { 0, 1 });
    key = qcpCoord.x;
    value = qcpCoord.y;
}
  QVERIFY2(std::isfinite(key), "cellToCoord must not return NaN for a size-1 key dimension");
  QCOMPARE(key, 5.0);
  QCOMPARE(value, 0.5);
}

// The legend icon used to be a fixed blue-to-red ramp, whatever the gradient.
template <typename Plottable>
static void checkGrayscaleLegendIcon(QCustomPlot* plot)
{
  struct Iconed : Plottable
  {
    using Plottable::Plottable;
    using Plottable::drawLegendIcon;
  };
  auto p = plot->add<Iconed>();
  p->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));
  QImage icon(40, 10, QImage::Format_ARGB32);
  icon.fill(Qt::transparent);
  {
    QCPPainter painter(&icon);
    p->drawLegendIcon(&painter, QRectF(0, 0, 40, 10));
  }
  for (const int x : {1, 20, 38})
  {
    const QColor c = icon.pixelColor(x, 5);
    QVERIFY2(c.red() == c.green() && c.green() == c.blue(), qPrintable(c.name()));
  }
  QVERIFY(icon.pixelColor(1, 5).lightness() < icon.pixelColor(38, 5).lightness());
}

void TestColorMap::QCPColorMap_legendIconShowsTheGradient()
{
  checkGrayscaleLegendIcon<QCPColorMap>(mPlot);
}

void TestColorMap::QCPHistogram2D_legendIconShowsTheGradient()
{
  checkGrayscaleLegendIcon<QCPHistogram2D>(mPlot);
}

void TestColorMap::QCPColorMap_selectTestHitSetsDetails()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x = {0, 1, 2, 3, 4};
  std::vector<double> y = {0, 1, 2, 3, 4};
  std::vector<double> z(25, 1.0);
  cm->setData(x, y, z);
  mPlot->replot();

  const double px = mPlot->xAxis->coordToPixel(2.0);
  const double py = mPlot->yAxis->coordToPixel(2.0);

  QVariant details;
  const double result = cm->selectTest(QPointF(px, py), true, &details);

  QVERIFY(result > 0);
  QCOMPARE(result, mPlot->selectionTolerance().px * 0.99);
  QVERIFY(details.canConvert<QCPDataSelection>());
  QCOMPARE(details.value<QCPDataSelection>(), QCPDataSelection(QCPDataRange(0, 1)));
}

void TestColorMap::QCPColorMap_selectTestMissReturnsNegativeOne()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x = {0, 1, 2, 3, 4};
  std::vector<double> y = {0, 1, 2, 3, 4};
  std::vector<double> z(25, 1.0);
  cm->setData(x, y, z);
  mPlot->replot();

  const double px = mPlot->xAxis->coordToPixel(20.0);
  const double py = mPlot->yAxis->coordToPixel(20.0);

  QVariant details;
  const double result = cm->selectTest(QPointF(px, py), true, &details);

  QCOMPARE(result, -1.0);
}

void TestColorMap::QCPColorMap_contourSettersScheduleReplot()
{
  // One shared colormap for all three setters below: each spins up a real
  // background resample job (setData -> onDataChanged submits it regardless
  // of any synchronous bake), so settling once here -- instead of once per
  // setter in three separate fixtures -- keeps this test from dumping extra
  // worker-thread/RHI cold-start load on whatever test class runs next.
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x = {0, 1, 2, 3, 4};
  std::vector<double> y = {0, 1, 2, 3, 4};
  std::vector<double> z(25, 1.0);
  cm->setData(x, y, z);
  cm->setAutoContourLevels(3);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
  QTest::qWait(50); // flush any trailing queued replot from the pipeline settling

  {
    QSignalSpy spy(mPlot, &QCustomPlot::afterReplot);
    cm->setContourPen(QPen(Qt::red, 2));
    QVERIFY2(spy.wait(200), "setContourPen should schedule a queued replot on its own");
  }
  {
    QSignalSpy spy(mPlot, &QCustomPlot::afterReplot);
    cm->setContourLevels({0.2, 0.5, 0.8});
    QVERIFY2(spy.wait(200), "setContourLevels should schedule a queued replot on its own");
  }
  {
    QSignalSpy spy(mPlot, &QCustomPlot::afterReplot);
    cm->setAutoContourLevels(5);
    QVERIFY2(spy.wait(200), "setAutoContourLevels should schedule a queued replot on its own");
  }
  {
    QSignalSpy spy(mPlot, &QCustomPlot::afterReplot);
    cm->setContourLabelEnabled(true);
    QVERIFY2(spy.wait(200), "setContourLabelEnabled should schedule a queued replot on its own");
  }
}

void TestColorMap::QCPColorMap_hidesStaleQuadWhenPannedPastData()
{
  // Regression: once panning moves the axes far enough that the last
  // resampled image no longer overlaps them at all, and no fresher result
  // has arrived yet to replace it (e.g. a slow out-of-process data source
  // still fetching the newly-panned-into range), draw() must not leave the
  // previous GPU quad on screen. It should hide it -- not freeze it in
  // place while the axes keep moving underneath it.
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot))
    QSKIP("window not exposed in this environment");
  QCoreApplication::processEvents();
  if (!mPlot->rhi())
    QSKIP("no QRhi available in this environment");

  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x = {0, 1, 2, 3, 4};
  std::vector<double> y = {0, 1, 2, 3, 4};
  std::vector<double> z(25, 1.0);
  cm->setData(x, y, z);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
  QTest::qWait(50); // flush the trailing queued replot from the pipeline settling
  mPlot->replot();
  QCoreApplication::processEvents();

  QVERIFY2(Internals::recordedCommandCount(cm->mCore) > 0,
           "sanity: a real resample should have recorded the image");

  // Pan to a same-size range (pure pan, not a zoom) sharing no overlap with
  // the data at all, then replot immediately -- before any fresh (empty,
  // out-of-data) resample has a chance to land. This is the window a slow
  // remote data source leaves stale content sitting in during production.
  mPlot->xAxis->setRange(1000, 1004);
  mPlot->replot();

  // The image carries the grid's data corners, not a pixel rect: the old grid now lies
  // outside the axes, so the stale picture cannot be frozen over them.
  const auto* image = std::get_if<qcp::ImageCmd>(&Internals::recordedList(cm->mCore).commands.front());
  QVERIFY2(image, "the grid is recorded as an image");
  const auto* a = std::get_if<QCP::Data>(&image->a);
  const auto* b = std::get_if<QCP::Data>(&image->b);
  QVERIFY(a && b);
  QVERIFY2(std::max(a->x, b->x) < mPlot->xAxis->range().lower,
           "the stale grid must lie outside the panned axes, where nothing can show it");
}

// More columns than pixels are joined: the lines still lie where the source's own cells put them, and
// the columns after the last whole group are covered.
void TestColorMap::QCPContourExtractor_joinedColumnsKeepTheirPlaces()
{
  constexpr int kSize = 899; // groups of 4: the last one has 3 columns
  QVector<double> x, z;
  for (int ki = 0; ki < kSize; ++ki)
  {
    x << ki;
    z << ki << ki << ki << ki;
  }
  const QCPSoADataSource2D source(x, QVector<double> { 0, 1, 2, 3 }, z);
  QCPContourExtractor::View view = QCPContourExtractor::wholeView(source);
  view.columns.step = 4;
  const auto lines = QCPContourExtractor::extract(source, { 450.0, 896.5 }, view);
  QCOMPARE(lines.size(), size_t(2));
  for (const auto& line : lines)
    for (const QPointF& point : *line.points)
      QVERIFY2(qAbs(point.x() - line.level) < 1e-9, qPrintable(QString("x=%1, expected %2").arg(point.x()).arg(line.level)));
}

void TestColorMap::QCPColorMapData_recalculateDataBoundsSkipsInfinite()
{
  QCPColorMapData data(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
  data.setCell(QCP::CellIndex { 0, 0 }, 1.0);
  data.setCell(QCP::CellIndex { 1, 0 }, 2.0);
  data.setCell(QCP::CellIndex { 0, 1 }, 3.0);
  data.setCell(QCP::CellIndex { 1, 1 }, 4.0);
  // Infinities are stored but must not poison the cached bounds (which feed
  // auto contour levels and the color mapping).
  data.setCell(QCP::CellIndex { 1, 1 }, std::numeric_limits<double>::infinity());
  QCOMPARE(data.cell(QCP::CellIndex { 1, 1 }), std::numeric_limits<double>::infinity());
  data.recalculateDataBounds();
  QCOMPARE(data.dataBounds().lower, 1.0);
  QCOMPARE(data.dataBounds().upper, 3.0);
}

namespace
{
// Settles the colormap pipeline like the existing tests do, then forces one
// more draw so updateContourGpu has run against the delivered result.
bool fontDrawsGlyphs()
{
  QPainterPath probe;
  probe.addText(0, 0, QFont(), "123");
  return !probe.isEmpty();
}

void settleColorMap(QCustomPlot* plot, QCPColorMap* cm)
{
  plot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
  QTest::qWait(50); // flush the trailing queued replot from the pipeline settling
  plot->replot();
}

int countRedPixels(const QImage& img)
{
  int red = 0;
  for (int py = 0; py < img.height(); ++py)
    for (int px = 0; px < img.width(); ++px)
    {
      // pixelColor() honours the image format: a grabFramebuffer() image is not ARGB32.
      const QColor c = img.pixelColor(px, py);
      if (c.red() > 200 && c.green() < 100 && c.blue() < 100)
        ++red;
    }
  return red;
}

QCPColorMap* mapOfCells(QCustomPlot* plot, int size = 10)
{
  auto* map = plot->add<QCPColorMap>().get();
  map->data()->setSize(QCP::GridSize { size, size });
  map->data()->setRange(QCP::Extent { QCPRange(0, 10), QCPRange(0, 10) });
  for (int k = 0; k < size; ++k)
    for (int v = 0; v < size; ++v)
      map->data()->setCell(QCP::CellIndex { k, v }, double(k * 17 + v * 31));
  map->setGradient(QCPColorGradient::gpHot);
  map->rescaleDataRange();
  return map;
}

//! Replots until the picture of the latest data and view is painted.
void showMap(QCustomPlot* plot, const QCPColorMap* map)
{
  plot->replot();
  QVERIFY(QTest::qWaitFor([&] { return map->pipeline().result() && !map->pipeline().isBusy(); }));
  plot->replot();
}

} // namespace

void TestColorMap::QCPColorMap_contourMirrorsReversedAxis()
{
  // z = x on a 5x5 grid, level at 1.0 -> a vertical line at x = 1. The lines live in data
  // space: reversing the key axis is the replay's business. The recording must be reused as
  // it is, and the line follows the mirrored image because both carry the same data corners.
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 0.0);
  // NOTE: source Z layout is x-outer: z[xIndex * ySize + yIndex].
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = double(ki); // z = x -> vertical contours

  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0});
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
  QTest::qWait(50);
  mPlot->replot();

  const auto lines = [](const QCPDrawnCore& core)
  {
    std::vector<std::vector<QPointF>> out;
    for (const auto& command : Internals::recordedList(core).commands)
      if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
        out.push_back(*line->points);
    return out;
  };
  const auto plain = lines(cm->mCore);
  QVERIFY2(!plain.empty(), "sanity: the level must record contour points");
  const quint64 recordings = cm->mCore.recordingCount();

  // setRangeReversed() emits no signal: the replot reuses the recording, the transform mirrors it.
  mPlot->xAxis->setRangeReversed(true);
  mPlot->replot();

  QVERIFY2(mPlot->xAxis->rangeReversed(), "sanity: the key axis is reversed");
  QCOMPARE(cm->mCore.recordingCount(), recordings);
  const auto reversed = lines(cm->mCore);
  QCOMPARE(reversed.size(), plain.size());
  const auto samePoint = [](const QPointF& l, const QPointF& r)
  {
    if (std::isnan(l.x()) && std::isnan(r.x()))
      return std::isnan(l.y()) && std::isnan(r.y());
    return l == r;
  };
  for (size_t i = 0; i < plain.size(); ++i)
  {
    QCOMPARE(reversed[i].size(), plain[i].size());
    QVERIFY2(std::equal(reversed[i].cbegin(), reversed[i].cend(), plain[i].cbegin(), samePoint),
             "data-space contour points must not be mirrored");
  }
}

void TestColorMap::QCPColorMap_contourExportDrawsFallback()
{
  // toPixmap() paints with pmNoCaching, where the RHI contour layer never
  // receives the lines. The QPainter fallback must draw them instead --
  // previously the export silently dropped every contour.
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 0.0);
  // NOTE: source Z layout is x-outer: z[xIndex * ySize + yIndex].
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = double(ki); // z = x -> vertical contours

  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 2));
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
  QTest::qWait(50);

  const QPixmap pm = mPlot->toPixmap();
  QVERIFY(!pm.isNull());
  const int red = countRedPixels(pm.toImage());
  QVERIFY2(red > 50, qPrintable(QString("export must draw contour lines, red pixels=%1").arg(red)));
}

// On a log value axis the grid rows are log-spaced: an export line or a label placed as if they
// were evenly spaced lands far from where the colour changes.
void TestColorMap::QCPColorMap_contourExportFollowsALogValueAxis()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setScale(QCPScale::log());
  mPlot->yAxis->setRange(1, 1000);
  const int ny = 31;
  std::vector<double> x = {0, 1, 2, 3, 4}, y(ny), z(5 * ny);
  for (int vi = 0; vi < ny; ++vi)
    y[vi] = std::pow(10.0, 3.0 * vi / (ny - 1));
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < ny; ++vi)
      z[ki * ny + vi] = std::log10(y[vi]); // horizontal contours at y = 10^level
  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0, 2.0});
  cm->setContourPen(QPen(Qt::red, 2));
  cm->setContourLabelEnabled(true);
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);

  const QImage img = mPlot->toPixmap().toImage();
  const auto isRed = [](QColor c) { return c.red() > 200 && c.green() < 80 && c.blue() < 80; };
  const int column = qRound(mPlot->xAxis->coordToPixel(0.5)); // clear of the labels at x = 2
  for (double level : {1.0, 2.0})
  {
    const double row = mPlot->yAxis->coordToPixel(std::pow(10.0, level));
    bool found = false;
    for (int dy = -5; dy <= 5 && !found; ++dy)
      found = isRed(img.pixelColor(column, qRound(row) + dy));
    QVERIFY2(found, qPrintable(QString("no export line at y=10^%1 (pixel row %2)").arg(level).arg(row)));
  }
  // The resampled grid is piecewise constant per source row: a line is exact to half a row.
  const double halfRow = 0.5 * (mPlot->yAxis->coordToPixel(y[0]) - mPlot->yAxis->coordToPixel(y[1])) + 1;
  QVERIFY(!cm->lastContourLabels().isEmpty());
  for (const auto& label : cm->lastContourLabels())
  {
    const double row = mPlot->yAxis->coordToPixel(std::pow(10.0, label.level));
    QVERIFY2(qAbs(label.position.y() - row) < halfRow,
             qPrintable(QString("label %1 at row %2, its line is at %3")
                            .arg(label.level).arg(label.position.y()).arg(row)));
  }
}

// The image of the new view is still on its way: the export makes its own.
void TestColorMap::QCPColorMap_anExportOfANewViewReportsItsLabels()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25);
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = vi;
  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({2.0});
  cm->setContourLabelEnabled(true);
  mPlot->yAxis->setRange(1, 4);
  QVERIFY(cm->pipeline().isBusy());

  QVERIFY(!mPlot->toPixmap().isNull());
  QCOMPARE(cm->lastContourLevels(), QVector<double>{2.0});
  QCOMPARE(cm->lastContourLabels().size(), 1);
  const double cell = mPlot->yAxis->coordToPixel(0) - mPlot->yAxis->coordToPixel(1);
  const double row = mPlot->yAxis->coordToPixel(2.0);
  QVERIFY(qAbs(cm->lastContourLabels().first().position.y() - row) <= cell / 2 + 1);
}

// Auto levels change with the colour scale type; the labels must not keep the old ones.
// A reversed axis flips the image; the export must show each value at its own coordinate,
// exactly like the GPU quad does.
void TestColorMap::QCPColorMap_exportDrawsTheImageOnAReversedAxis()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->xAxis->setRangeReversed(true);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25);
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = ki; // dark at x = 0, bright at x = 4
  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  cm->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));
  cm->setDataRange(QCPRange(0, 4));
  settleColorMap(mPlot, cm);

  const QImage img = mPlot->toPixmap().toImage();
  const int row = qRound(mPlot->yAxis->coordToPixel(2));
  const int low = qGray(img.pixel(qRound(mPlot->xAxis->coordToPixel(0.5)), row));
  const int high = qGray(img.pixel(qRound(mPlot->xAxis->coordToPixel(3.5)), row));
  QVERIFY2(low < high, qPrintable(QString("x=0.5 is %1, x=3.5 is %2: the image is mirrored").arg(low).arg(high)));
}

void TestColorMap::QCPColorMap_contourLabelsFollowAColourScaleToggle()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  const int n = 41;
  std::vector<double> x(n), y(n), z(n * n);
  for (int i = 0; i < n; ++i)
    x[i] = y[i] = 4.0 * i / (n - 1);
  for (int ki = 0; ki < n; ++ki)
    for (int vi = 0; vi < n; ++vi)
      z[ki * n + vi] = std::pow(10.0, 3.0 * ki / (n - 1)); // 1..1000 along x
  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setAutoContourLevels(3);
  cm->setContourLabelEnabled(true);
  QVERIFY(!mPlot->toPixmap().isNull());
  cm->setDataScale(QCPScale::log());
  settleColorMap(mPlot, cm);
  QVERIFY(!mPlot->toPixmap().isNull());

  const QVector<double> levels = cm->lastContourLevels();
  QVERIFY(!cm->lastContourLabels().isEmpty());
  for (const auto& label : cm->lastContourLabels())
    QVERIFY2(levels.contains(label.level),
             qPrintable(QString("label level %1 is not a current level").arg(label.level)));
}

void TestColorMap::QCPColorMap_contourDegenerateDataClearsLines()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 0.0);
  // NOTE: source Z layout is x-outer: z[xIndex * ySize + yIndex].
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = double(ki); // z = x -> vertical contours

  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0, 2.0, 3.0});
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
  QTest::qWait(50);
  mPlot->replot();
  const auto lineCount = [](const QCPDrawnCore& core)
  {
    int count = 0;
    for (const auto& command : Internals::recordedList(core).commands)
      count += std::get_if<qcp::PolylineDataCmd>(&command) != nullptr;
    return count;
  };
  QVERIFY2(lineCount(cm->mCore) > 0, "sanity: levels must record contour lines");

  // Constant data has degenerate bounds (lower == upper): the rebuild must
  // clear the previously built lines instead of leaving them stale.
  cm->setData(x, y, std::vector<double>(25, 1.0));
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
  QTest::qWait(50);
  mPlot->replot();
  QVERIFY2(lineCount(cm->mCore) == 0, "degenerate data must clear stale contour lines");
  QVERIFY2(cm->lastContourLevels().isEmpty(), "degenerate data must clear resolved levels");
}

void TestColorMap::QCPColorMap_autoContourLevelsGeometricInLogScale()
{
  // z spans three decades (1..1000). Linear auto levels would bunch every
  // line at the top decade; under a log Z scale they must space geometrically.
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 0.0);
  for (int vi = 0; vi < 5; ++vi)
    for (int ki = 0; ki < 5; ++ki)
      z[ki * 5 + vi] = std::pow(10.0, 3.0 * (ki * 5 + vi) / 24.0);

  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setDataScale(QCPScale::log());
  cm->setAutoContourLevels(3);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
  QTest::qWait(50);
  mPlot->replot();

  const QVector<double> levels = cm->lastContourLevels();
  QVERIFY2(levels.size() == 3,
           qPrintable(QString("expected 3 auto levels, got %1").arg(levels.size())));
  // Equal ratios, not equal differences: bounds are ~[1,1000].
  const double r0 = levels[1] / levels[0], r1 = levels[2] / levels[1];
  QVERIFY2(qAbs(r0 - r1) / r0 < 0.02,
           qPrintable(QString("levels must be geometric: %1 %2 %3")
                          .arg(levels[0])
                          .arg(levels[1])
                          .arg(levels[2])));
  QVERIFY2(levels[0] > 2.0 && levels[0] < 12.0,
           qPrintable(QString("first level=%1, expected ~5.6").arg(levels[0])));
}

void TestColorMap::QCPColorMap_contourExportAfterRhiDraw()
{
  // An on-screen RHI draw uploads contour lines to the GPU layer only. A
  // later export (pmNoCaching bypasses RHI) must still draw them via the
  // QPainter fallback -- previously they vanished because the fallback
  // stayed empty while the GPU flag claimed everything was fine.
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot))
    QSKIP("window not exposed in this environment");
  QCoreApplication::processEvents();
  if (!mPlot->rhi())
    QSKIP("no QRhi available in this environment");

  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 0.0);
  // NOTE: source Z layout is x-outer: z[xIndex * ySize + yIndex].
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = double(ki); // z = x -> vertical contours

  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 2));
  settleColorMap(mPlot, cm);
  QCoreApplication::processEvents();
  int recordedLines = 0;
  for (const auto& command : Internals::recordedList(cm->mCore).commands)
    recordedLines += std::get_if<qcp::PolylineDataCmd>(&command) != nullptr;
  QVERIFY2(recordedLines > 0, "sanity: the on-screen draw must have recorded the lines");

  const QPixmap pm = mPlot->toPixmap();
  QVERIFY(!pm.isNull());
  const int red = countRedPixels(pm.toImage());
  QVERIFY2(red > 50,
           qPrintable(QString("export after RHI draw must draw contour lines, red pixels=%1").arg(red)));
}

void TestColorMap::QCPColorMap_contourExportCachesFallback()
{
  // Repeated exports of one frame must reuse the export recording, not re-march the full grid
  // on every paint pass. The first export makes it (the screen one is only 300 cells wide).
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 0.0);
  // NOTE: source Z layout is x-outer: z[xIndex * ySize + yIndex].
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = double(ki); // z = x -> vertical contours

  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 2));
  settleColorMap(mPlot, cm);
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);

  const QImage img1 = mPlot->toPixmap().toImage();
  const quint64 recordings = cm->mCore.recordingCount();
  const QImage img2 = mPlot->toPixmap().toImage();
  QCOMPARE(cm->mCore.recordingCount(), recordings);
  QVERIFY2(countRedPixels(img1) > 50, "export must draw contour lines");
  QVERIFY(img1 == img2);
}

void TestColorMap::QCPColorMapData_fillNonFiniteKeepsBoundsDegenerate()
{
  QCPColorMapData data(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
  data.fill(std::numeric_limits<double>::infinity());
  QCOMPARE(data.cell(QCP::CellIndex { 0, 0 }), std::numeric_limits<double>::infinity());
  QCOMPARE(data.dataBounds().lower, 0.0);
  QCOMPARE(data.dataBounds().upper, 0.0);
  data.fill(std::numeric_limits<double>::quiet_NaN());
  QCOMPARE(data.dataBounds().lower, 0.0);
  QCOMPARE(data.dataBounds().upper, 0.0);
  data.fill(2.5);
  QCOMPARE(data.dataBounds().lower, 2.5);
  QCOMPARE(data.dataBounds().upper, 2.5);
}

void TestColorMap::cleanup()
{
  delete mPlot;
}

void TestColorMap::QCPColorScale_rescaleDataRangeIncludesColorMap()
{
  auto* scale = new QCPColorScale(mPlot);
  QVERIFY(mPlot->plotLayout()->addElement(0, 1,std::unique_ptr<QCPLayoutElement>(scale)));
  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setColorScale(QCPHandle<QCPColorScale>(scale));
  std::vector<double> x = {0, 1, 2};
  std::vector<double> y = {0, 1};
  std::vector<double> z = {5, 6, 7, 8, 9, 10};
  cm->setData(x, y, z);

  scale->rescaleDataRange({ .onlyVisible = false });
  QCOMPARE(scale->dataRange().lower, 5.0);
  QCOMPARE(scale->dataRange().upper, 10.0);

  // All the data: not the bounds of the resampled view, which averaging
  // narrows and which change with the zoom. A ramp over far more columns than pixels.
  std::vector<double> manyX(20000), twoY = {0, 1}, ramp(20000 * 2);
  for (int i = 0; i < 20000; ++i)
  {
    manyX[i] = i;
    ramp[i] = ramp[20000 + i] = 10.0 * i / 19999;
  }
  cm->setData(manyX, twoY, ramp);
  mPlot->xAxis->setRange(0, 20000);
  mPlot->yAxis->setRange(0, 1);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 5000);
  const QCPRange view = cm->pipeline().result()->dataBounds();
  QVERIFY2(view.size() < 10.0, "the resampled view should be narrower than the data");
  scale->rescaleDataRange({ .onlyVisible = false });
  QCOMPARE(scale->dataRange().lower, 0.0);
  QCOMPARE(scale->dataRange().upper, 10.0);
}

// A resize changes no axis range, so draw() itself asks for a sharper resample. The request turns
// the pipeline busy, and a busyChanged slot may delete the colour map: it must not run mid-paint.
void TestColorMap::QCPColorMap_drawEmitsNoBusyChange()
{
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot))
    QSKIP("window not exposed in this environment");
  QCoreApplication::processEvents();
  if (!mPlot->rhi())
    QSKIP("no QRhi available in this environment");

  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 1.0);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);

  int busyChanges = 0, busyChangesMidReplot = 0;
  connect(cm, &QCPPlottable::busyChanged, this, [&](bool) {
    ++busyChanges;
    busyChangesMidReplot += mPlot->isReplotting();
  });
  mPlot->resize(600, 450); // its resize event replots at once
  QCoreApplication::sendPostedEvents();
  QTRY_VERIFY_WITH_TIMEOUT(busyChanges > 0, 2000); // sanity: the sharper resample did run
  QCOMPARE(busyChangesMidReplot, 0);
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);
}

namespace {
template <typename Plottable, typename Signal>
void removeOn(Plottable* plottable, Signal signal)
{
  QCustomPlot* plot = plottable->parentPlot();
  QObject::connect(plottable, signal, plot,
                   [plot, plottable] { plot->removePlottable(QCPHandle<QCPPlottable>(plottable)); },
                   Qt::SingleShotConnection);
}

// Each colour setter of a GPU colour map: a slot deleting the map from the signal must end the
// setter, so the map is neither touched nor made to emit again.
template <typename Map>
void colourSettersSurviveADeletingSlot(QCustomPlot* plot)
{
  const auto check = [plot](auto signal, auto apply) {
    auto* map = plot->add<Map>().get();
    map->setDataRange(QCPRange(-1, 10));
    removeOn(map, signal);
    apply(map);
    QCOMPARE(plot->plottableCount(), 0);
  };
  // The log scale sanitises the range, so dataRangeChanged comes first.
  check(&Map::dataRangeChanged, [](Map* m) { m->setDataScale(QCPScale::log()); });
  check(&Map::dataScaleChanged, [](Map* m) { m->setDataScale(QCPScale::log()); });
  check(&Map::dataRangeChanged, [](Map* m) { m->setDataRange(QCPRange(2, 3)); });
  check(&Map::gradientChanged,
        [](Map* m) { m->setGradient(QCPColorGradient(QCPColorGradient::gpHot)); });
  auto* scale = new QCPColorScale(plot);
  scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
  scale->setDataScale(QCPScale::log());
  check(&Map::gradientChanged,
        [scale](Map* m) { m->setColorScale(QCPHandle<QCPColorScale>(scale)); });
  check(&Map::dataScaleChanged,
        [scale](Map* m) { m->setColorScale(QCPHandle<QCPColorScale>(scale)); });
  delete scale;
}
} // namespace

void TestColorMap::QCPColorMap_colourSlotDeletingTheMapIsSafe()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  colourSettersSurviveADeletingSlot<QCPColorMap>(mPlot);
}

// A state signal reports the state a listener finds when it runs, not the one the setter saw: two
// scale changes in one emission scope both arrive as the last of them.
void TestColorMap::QCPColorMap_dataScaleSignalCarriesTheCurrentScale()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  auto* cm = mPlot->add<QCPColorMap>().get();
  QVector<QCPScale> heard;
  connect(cm, &QCPColorMap::dataScaleChanged, mPlot,
          [&heard](const QCPScale& scale) { heard.append(scale); });
  {
    const QCPEmissionScope scope;
    cm->setDataScale(QCPScale::log());
    cm->setDataScale(QCPScale::symlog(1));
    QVERIFY2(heard.isEmpty(), "the open scope defers the signal");
  }
  QCOMPARE(heard.size(), 2);
  for (const QCPScale& scale : heard)
    QCOMPARE(scale, QCPScale::symlog(1));
}

void TestColorMap::QCPHistogram2D_colourSlotDeletingTheMapIsSafe()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  colourSettersSurviveADeletingSlot<QCPHistogram2D>(mPlot);
}

// A map sanitises its range for the log scale after it signals the scale type.
void TestColorMap::QCPColorMap_scaleTypeSlotDeletingTheMapIsSafe()
{
  mColorMap->setDataRange(QCPRange(-1, 10));
  removeOn(mColorMap, &QCPColorMap::dataScaleChanged);
  mColorMap->setDataScale(QCPScale::log());
  QCOMPARE(mPlot->plottableCount(), 0);
}

// The scale signals its sanitised range, then its scale type.
void TestColorMap::QCPColorScale_rangeSlotDeletingTheScaleIsSafe()
{
  auto* scale = new QCPColorScale(mPlot);
  scale->setDataRange(QCPRange(-1, 10));
  const QPointer<QCPColorScale> alive(scale);
  int scaleTypeSignals = 0;
  connect(scale, &QCPColorScale::dataScaleChanged, mPlot, [&] { ++scaleTypeSignals; });
  connect(scale, &QCPColorScale::dataRangeChanged, mPlot, [scale] { delete scale; },
          Qt::SingleShotConnection);
  scale->setDataScale(QCPScale::log());
  QVERIFY(!alive);
  QCOMPARE(scaleTypeSignals, 0);
}

// A vertical key axis turns the picture: the grid's key runs down the screen. A hot block at
// key upper, value lower is a wide strip at the top-left; a merely rotated image would put a
// tall strip there instead.
void TestColorMap::colourMapHonoursAVerticalKeyAxis()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  mPlot->resize(200, 200);
  mPlot->axisRect()->setAutoMargins(QCP::msNone);
  mPlot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
  mPlot->yAxis->setRange(0, 7);
  mPlot->xAxis->setRange(0, 3);

  auto* map = mPlot->axisRect()->add<QCPColorMap>(mPlot->yAxis, mPlot->xAxis).get();
  std::vector<double> keys, values, z;
  for (int k = 0; k < 8; ++k)
    keys.push_back(k);
  for (int v = 0; v < 4; ++v)
    values.push_back(v);
  for (int k = 0; k < 8; ++k)
    for (int v = 0; v < 4; ++v)
      z.push_back(k >= 6 && v <= 1 ? 1.0 : 0.0);
  map->setData(std::move(keys), std::move(values), std::move(z));
  map->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));
  map->setDataRange(QCPRange(0, 1));
  settleColorMap(mPlot, map);

  const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) }).toImage().convertToFormat(QImage::Format_ARGB32);
  const QRect area = mPlot->axisRect()->rect();
  const auto at = [&](double fx, double fy) {
    return exported.pixel(area.left() + qRound(fx * area.width()),
                          area.top() + qRound(fy * area.height()));
  };
  if (qGray(at(0.4, 0.15)) <= 200 || qGray(at(0.15, 0.4)) >= 50)
    keepImagesForCi(QStringLiteral("colourMapHonoursAVerticalKeyAxis"), exported, QImage());
  QVERIFY2(qGray(at(0.4, 0.15)) > 200, "the key-upper, value-lower block is not at the top-left");
  QVERIFY2(qGray(at(0.15, 0.4)) < 50, "the picture is rotated, not turned onto the vertical key axis");
}

// A map made before its plot is laid out is resampled for a 0x0 axis rect: a 4x4 image. The
// job for the real size may still be running when the plot is exported; the export must not
// take that job for done and draw the 4x4 image (seen on macOS CI, where the job was slower).
void TestColorMap::colourMapExportWaitsForNoJobOfItsSize()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  mPlot->resize(200, 200);
  mPlot->axisRect()->setAutoMargins(QCP::msNone);
  mPlot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
  mPlot->xAxis->setRange(0, 7);
  mPlot->yAxis->setRange(0, 1);

  auto* map = mPlot->add<QCPColorMap>().get();
  map->pipeline().setScheduler(nullptr); // jobs run at once; only their delivery waits
  std::vector<double> keys, values, z;
  for (int k = 0; k < 8; ++k)
    keys.push_back(k);
  values = { 0.0, 1.0 };
  for (int k = 0; k < 8; ++k)
    for (int v = 0; v < 2; ++v)
      z.push_back(k == 2 ? 1.0 : 0.0);
  map->setData(std::move(keys), std::move(values), std::move(z));
  map->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));
  map->setDataRange(QCPRange(0, 1));
  QTRY_VERIFY(map->pipeline().result() && !map->pipeline().isBusy());
  QVERIFY(map->pipeline().result()->keySize() < 8);

  mPlot->replot(); // lays the plot out at its size
  map->pipeline().onViewportChanged(ViewportParams::fromAxes(mPlot->xAxis, mPlot->yAxis));

  const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) }).toImage().convertToFormat(QImage::Format_ARGB32);
  const QRect area = mPlot->axisRect()->rect();
  const auto grayAtKey = [&](double key) {
    return qGray(exported.pixel(qRound(mPlot->xAxis->coordToPixel(key)), area.center().y()));
  };
  QVERIFY2(grayAtKey(2) > 200, "the hot column is not drawn at its key");
  QVERIFY2(grayAtKey(0.8) < 50 && grayAtKey(3.2) < 50, "the export drew a coarser image");
}

namespace
{
//! Eight columns of rising level, resampled and shown. Jobs run at once; only their delivery waits.
QCPColorMap* shownRamp(QCustomPlot* plot)
{
  plot->resize(200, 200);
  plot->xAxis->setRange(0, 7);
  plot->yAxis->setRange(0, 1);
  auto* map = plot->add<QCPColorMap>().get();
  map->pipeline().setScheduler(nullptr);
  std::vector<double> keys, values = { 0.0, 1.0 }, z;
  for (int k = 0; k < 8; ++k)
  {
    keys.push_back(k);
    z.insert(z.end(), 2, k);
  }
  map->setData(std::move(keys), std::move(values), std::move(z));
  map->setDataRange(QCPRange(0, 7));
  plot->replot();
  const bool isShown = QTest::qWaitFor([&] { return map->pipeline().result() && !map->pipeline().isBusy(); }, 5000);
  return isShown ? map : nullptr;
}
} // namespace

// A job asked for an older viewport, still running, must not replace a synchronous result when it
// lands: it would show the old range until the next job, or for good if none follows.
void TestColorMap::anOlderJobDoesNotReplaceASynchronousResult()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  auto* map = shownRamp(mPlot);
  QVERIFY(map);

  mPlot->xAxis->setRange(1, 6); // a job for this range runs; its result waits to be delivered
  const QCPRange older = mPlot->xAxis->range();
  mPlot->xAxis->setRange(2, 5); // asked while that job runs: waits for it
  QVERIFY(map->pipeline().runSynchronously(ViewportParams::fromAxes(mPlot->xAxis.get(), mPlot->yAxis.get())));
  QCOMPARE(map->pipeline().resultViewport().keyRange, QCPRange(2, 5));

  QList<QCPRange> delivered;
  connect(&map->pipeline(), &QCPColormapPipeline::finished, map,
          [&] { delivered << map->pipeline().resultViewport().keyRange; });
  QTRY_VERIFY(!map->pipeline().isBusy());
  QCoreApplication::processEvents();
  QVERIFY2(std::ranges::none_of(delivered, [&](const QCPRange& range) { return range.lower <= older.lower; }),
           "an older job replaced the newer result");
  QCOMPARE(map->pipeline().resultViewport().keyRange, QCPRange(1.25, 5.75)); // a quarter view beside [2, 5]
}

// The jobs for the screen are still on their way: the export draws the range of now, by itself.
void TestColorMap::colourMapExportWhileJobsRunDrawsTheLatestRange()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  auto* map = shownRamp(mPlot);
  QVERIFY(map);
  const QCPColorMapData* shown = map->pipeline().result();
  mPlot->xAxis->setRange(1, 6);
  mPlot->xAxis->setRange(2, 5);
  const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) }).toImage();
  QCOMPARE(map->pipeline().result(), shown);

  QTRY_VERIFY(!map->pipeline().isBusy());
  QCOMPARE(map->pipeline().resultViewport().keyRange, QCPRange(1.25, 5.75));
  QCOMPARE(exported, mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) }).toImage());
}

// Same picture for a histogram, whose cells are not resampled: key column upper, value row
// lower is the screen's top-left, one cell tall and two cells wide.
void TestColorMap::histogram2dHonoursAVerticalKeyAxis()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  mPlot->resize(200, 200);
  mPlot->axisRect()->setAutoMargins(QCP::msNone);
  mPlot->axisRect()->setMargins(QMargins(0, 0, 0, 0));

  auto* hist = mPlot->axisRect()->add<QCPHistogram2D>(mPlot->yAxis, mPlot->xAxis).get();
  hist->setBins(QCP::GridSize { 4, 2 });
  std::vector<double> keys, values;
  for (int k = 0; k < 4; ++k)
    for (int v = 0; v < 2; ++v)
      for (int n = 0; n < (k == 3 && v == 0 ? 6 : 1); ++n)
      {
        keys.push_back(0.5 + k);
        values.push_back(0.5 + v);
      }
  hist->setData(std::move(keys), std::move(values));
  hist->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));
  hist->setDataRange(QCPRange(0, 6));
  QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
  QVERIFY(spy.wait(2000));
  mPlot->yAxis->setRange(0.5, 3.5);
  mPlot->xAxis->setRange(0.5, 1.5);

  const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) }).toImage().convertToFormat(QImage::Format_ARGB32);
  const QRect area = mPlot->axisRect()->rect();
  const auto at = [&](double fx, double fy) {
    return exported.pixel(area.left() + qRound(fx * area.width()),
                          area.top() + qRound(fy * area.height()));
  };
  QVERIFY2(qGray(at(0.4, 0.15)) > 200, "the hot cell is not at the top-left");
  QVERIFY2(qGray(at(0.15, 0.4)) < 60, "the picture is rotated, not turned onto the vertical key axis");
}

// The label tile is painted in screen pixels too: its geometry must follow the axes' own
// orientation, or every label lands at a swapped coordinate on a vertical key axis.
void TestColorMap::contourLabelsFollowAVerticalKeyAxis()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap));
  auto* hist = mPlot->axisRect()->add<QCPHistogram2D>(mPlot->yAxis, mPlot->xAxis).get();
  hist->setBins(QCP::GridSize { 3, 2 });
  const double keyOfColumn[3] = { 1.0, 11.0, 21.0 };
  const int samplesOfColumn[3] = { 1, 3, 3 };
  std::vector<double> keys, values;
  for (int column = 0; column < 3; ++column)
    for (int row = 0; row < 2; ++row)
      for (int sample = 0; sample < samplesOfColumn[column]; ++sample)
      {
        keys.push_back(keyOfColumn[column]);
        values.push_back(row == 0 ? 0.25 : 0.75);
      }
  hist->setData(std::move(keys), std::move(values));
  mPlot->yAxis->setRange(0, 30);
  mPlot->xAxis->setRange(0, 1);
  hist->setContourLevels({ 2.0 });
  hist->setContourPen(QPen(Qt::red, 2));
  hist->setContourLabelEnabled(true);
  QSignalSpy spy(&hist->pipeline(), &QCPHistogramPipeline::finished);
  QVERIFY(spy.wait(2000));
  QVERIFY(!mPlot->toPixmap().isNull());

  const auto& labels = hist->lastContourLabels();
  QCOMPARE(labels.size(), 1);
  // The label sits at the line's midpoint and cuts it in two: average the ends of both pieces.
  double key = 0, value = 0;
  int points = 0;
  for (const auto& command : Internals::recordedList(hist->mCore).commands)
    if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
      for (const QPointF& candidate : *line->points)
        if (!std::isnan(candidate.x()))
        {
          key += candidate.x();
          value += candidate.y();
          ++points;
        }
  QVERIFY2(points == 4, "the recording holds one contour segment, cut under its label");
  key /= points;
  value /= points;
  const QPointF linePixel(mPlot->xAxis->coordToPixel(value), mPlot->yAxis->coordToPixel(key));
  QVERIFY2(std::abs(labels.first().position.x() - linePixel.x()) < 2.0
               && std::abs(labels.first().position.y() - linePixel.y()) < 2.0,
           qPrintable(QString("label at (%1, %2), its line at (%3, %4)")
                          .arg(labels.first().position.x())
                          .arg(labels.first().position.y())
                          .arg(linePixel.x())
                          .arg(linePixel.y())));
}

// A taken colour map drops its plot's scale, and joins the scale of the rect it is added to.
void TestColorMap::colourMapJoinsItsNewPlotsScaleWhenAdded()
{
  mPlot->removePlottable(QCPHandle<QCPPlottable>(mColorMap)); // the fixture's map shares the rect's scale
  auto* map = mPlot->add<QCPColorMap>().get();
  const auto oldScale = mPlot->axisRect()->colorScale();
  QVERIFY(oldScale);
  QVERIFY(qcp::pointers(oldScale->users()).contains(map));

  QCustomPlot other;
  other.resize(400, 300);
  auto taken = mPlot->take(qcp::makeHandle<QCPHandle<QCPColorMap>>(map));
  QVERIFY(taken);
  QVERIFY2(oldScale->users().isEmpty(), "the taken map still uses its old plot's scale");

  auto added = other.add(std::move(taken));
  QVERIFY(added);
  QVERIFY2(other.axisRect()->colorScale(), "the re-added map did not make the new rect's scale");
  QCOMPARE(added->colorScale(), other.axisRect()->colorScale().get());
  QVERIFY(qcp::pointers(other.axisRect()->colorScale()->users()).contains(added.get()));
}

// The scale signals its gradient before it applies it to its users: the slot must run once the
// users are up to date, and deleting the scale there must not leave it walking freed memory.
void TestColorMap::QCPColorScale_gradientSlotDeletingTheScaleIsSafe()
{
  auto* scale = new QCPColorScale(mPlot);
  scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
  auto* map = mPlot->add<QCPColorMap>().get();
  map->setColorScale(QCPHandle<QCPColorScale>(scale));
  const QPointer<QCPColorScale> alive(scale);
  QCPColorGradient seen = map->gradient();
  connect(scale, &QCPColorScale::gradientChanged, mPlot,
          [&seen, map, scale](const QCPColorGradient&) {
              seen = map->gradient();
              delete scale;
          },
          Qt::SingleShotConnection);
  scale->setGradient(QCPColorGradient(QCPColorGradient::gpCold));
  QVERIFY(!alive);
  QCOMPARE(seen, QCPColorGradient(QCPColorGradient::gpCold));
}

namespace {
// The map kept a raw pointer to its scale: after the scale died, the next setColorScale
// disconnected from freed memory.
template <typename Map>
void forgetsADeletedColorScale(QCustomPlot* plot, Map* map)
{
  auto* scale = new QCPColorScale(plot);
  map->setColorScale(QCPHandle<QCPColorScale>(scale));
  int forgotten = 0;
  QObject::connect(map, &Map::colorScaleChanged, plot, [&forgotten] { ++forgotten; });
  delete scale;
  QCOMPARE(forgotten, 1);
  QCOMPARE(map->colorScale(), nullptr);
  map->setColorScale(nullptr);
  auto* other = new QCPColorScale(plot);
  map->setColorScale(QCPHandle<QCPColorScale>(other));
  QCOMPARE(map->colorScale(), other);
  other->setDataRange(QCPRange(1, 2)); // connected
  QCOMPARE(map->dataRange(), QCPRange(1, 2));
  delete other;
}
} // namespace

void TestColorMap::QCPColorMap_forgetsADeletedColorScale()
{
  forgetsADeletedColorScale(mPlot, mPlot->add<QCPColorMap>().get());
}

void TestColorMap::QCPHistogram2D_forgetsADeletedColorScale()
{
  forgetsADeletedColorScale(mPlot, mPlot->add<QCPHistogram2D>().get());
}

void TestColorMap::aColorMappedForgetsADeletedColorScale()
{
  forgetsADeletedColorScale(mPlot, mColorMap);
}

// A map applied the scale's gradient, range and type, then connected, unguarded.
void TestColorMap::QCPColorMap_colorScaleSlotDeletingTheMapIsSafe()
{
  auto* scale = new QCPColorScale(mPlot);
  scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
  scale->setDataScale(QCPScale::log());
  removeOn(mColorMap, &QCPColorMap::gradientChanged);
  mColorMap->setColorScale(QCPHandle<QCPColorScale>(scale));
  QCOMPARE(mPlot->plottableCount(), 0);
  QCOMPARE(scale->dataScale(), QCPScale::log());
}

// One scale, three kinds of user: rescaling must see the bounds of each of them.
void TestColorMap::QCPColorScale_rescaleSeesEveryUser()
{
    auto* scale = new QCPColorScale(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1,std::unique_ptr<QCPLayoutElement>(scale)));

    auto* map = mPlot->add<QCPColorMap>().get();
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    map->data()->setSize(QCP::GridSize { 1, 1 });
    map->data()->setCell(QCP::CellIndex { 0, 0 }, 1.0);
    map->data()->recalculateDataBounds();

    auto* map2 = mPlot->add<QCPColorMap>().get();
    map2->setColorScale(QCPHandle<QCPColorScale>(scale));
    map2->setData(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                  std::vector<double>(4, 5.0));

    auto* hist = mPlot->add<QCPHistogram2D>().get();
    hist->setColorScale(QCPHandle<QCPColorScale>(scale));
    hist->setBins(QCP::GridSize { 1, 1 });
    hist->setData(std::vector<double>(9, 0.5), std::vector<double>(9, 0.5));
    QTRY_VERIFY_WITH_TIMEOUT(!hist->busy(), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(hist->pipeline().result() != nullptr, 2000);

    scale->rescaleDataRange({ .onlyVisible = false });
    QCOMPARE(scale->dataRange().lower, 1.0);
    QCOMPARE(scale->dataRange().upper, 9.0);
    QCOMPARE(map->dataRange().upper, 9.0);
    QCOMPARE(map2->dataRange().upper, 9.0);
    QCOMPARE(hist->dataRange().upper, 9.0);
}

// A setter on one user reaches the scale, and from there every other user.
void TestColorMap::QCPColorScale_aSetterOnOneUserReachesTheOthers()
{
    auto* scale = new QCPColorScale(mPlot);
    auto* map = mPlot->add<QCPColorMap>().get();
    auto* map2 = mPlot->add<QCPColorMap>().get();
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    map2->setColorScale(QCPHandle<QCPColorScale>(scale));

    const QCPColorGradient hot(QCPColorGradient::gpHot);
    map2->setGradient(hot);
    QCOMPARE(map->gradient(), hot);
    QCOMPARE(scale->gradient(), hot);

    map2->setDataRange(QCPRange(1, 2));
    QCOMPARE(map->dataRange(), QCPRange(1, 2));
    QCOMPARE(scale->dataRange(), QCPRange(1, 2));

    map2->setDataScale(QCPScale::log());
    QCOMPARE(map->dataScale(), QCPScale::log());
    QCOMPARE(scale->dataScale(), QCPScale::log());
}

// Attaching takes the scale's gradient, range and scale type.
void TestColorMap::QCPColorScale_attachingTakesTheScaleValues()
{
    auto* scale = new QCPColorScale(mPlot);
    const QCPColorGradient hot(QCPColorGradient::gpHot);
    scale->setGradient(hot);
    scale->setDataRange(QCPRange(2, 4));
    scale->setDataScale(QCPScale::log());

    mColorMap->setColorScale(QCPHandle<QCPColorScale>(scale));
    QCOMPARE(mColorMap->gradient(), hot);
    QCOMPARE(mColorMap->dataRange(), scale->dataRange());
    QCOMPARE(mColorMap->dataScale(), scale->dataScale());
}

// Deleting the scale forgets it on every user, keeps their values, and tells each of them once.
void TestColorMap::QCPColorScale_deletingTheScaleIsNoticed()
{
    auto* scale = new QCPColorScale(mPlot);
    auto* map = mPlot->add<QCPColorMap>().get();
    auto* map2 = mPlot->add<QCPColorMap>().get();
    auto* hist = mPlot->add<QCPHistogram2D>().get();
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    map2->setColorScale(QCPHandle<QCPColorScale>(scale));
    hist->setColorScale(QCPHandle<QCPColorScale>(scale));
    scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
    scale->setDataRange(QCPRange(3, 7));

    int forgotten[3] = {};
    connect(map, &QCPColorMap::colorScaleChanged, map, [&] { ++forgotten[0]; });
    connect(map2, &QCPColorMap::colorScaleChanged, map2, [&] { ++forgotten[1]; });
    connect(hist, &QCPHistogram2D::colorScaleChanged, hist, [&] { ++forgotten[2]; });

    delete scale;
    for (int i = 0; i < 3; ++i)
        QCOMPARE(forgotten[i], 1);
    for (QCPColorMapped* user : { static_cast<QCPColorMapped*>(map),
                                          static_cast<QCPColorMapped*>(map2),
                                          static_cast<QCPColorMapped*>(hist) })
    {
        QCOMPARE(user->colorScale(), nullptr);
        QCOMPARE(user->gradient(), QCPColorGradient(QCPColorGradient::gpHot));
        QCOMPARE(user->dataRange(), QCPRange(3, 7));
    }
}

// A user that goes away leaves the scale's list.
void TestColorMap::QCPColorScale_deletingAUserLeavesTheScaleList()
{
    auto* scale = new QCPColorScale(mPlot);
    auto* map = mPlot->add<QCPColorMap>().get();
    auto* map2 = mPlot->add<QCPColorMap>().get();
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    map2->setColorScale(QCPHandle<QCPColorScale>(scale));
    QCOMPARE(scale->users().size(), 2);

    delete map;
    QCOMPARE(scale->users().size(), 1);
    QCOMPARE(scale->users().first(), static_cast<QCPColorMapped*>(map2));
}

// The colour-map image is a GPU quad composited after the layer's paint buffer: labels painted
// into that buffer end up under the image.
void TestColorMap::QCPColorMap_contourLabelsShowOnTheGpuFrame()
{
  if (!fontDrawsGlyphs())
    QSKIP("no usable font: labels draw no pixels");
  mPlot->resize(400, 300);
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot) || (QCoreApplication::processEvents(), !mPlot->rhi()))
    QSKIP("no QRhi available in this environment");
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  const int n = 41;
  std::vector<double> x(n), y(n), z(n * n);
  for (int i = 0; i < n; ++i)
    x[i] = y[i] = 4.0 * i / (n - 1);
  for (int ki = 0; ki < n; ++ki)
    for (int vi = 0; vi < n; ++vi)
      z[ki * n + vi] = x[ki];
  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 1));
  settleColorMap(mPlot, cm);
  QVERIFY2(Internals::recordedCommandCount(cm->mCore) > 0, "sanity: the image is recorded");

  mPlot->replot();
  const QImage without = mPlot->grabFramebuffer();
  cm->setContourLabelEnabled(true);
  mPlot->replot();
  const QImage with = mPlot->grabFramebuffer();
  QVERIFY(!cm->lastContourLabels().isEmpty());

  int changed = 0;
  for (int py = 0; py < with.height(); ++py)
    for (int px = 0; px < with.width(); ++px)
      changed += with.pixel(px, py) != without.pixel(px, py);
  QVERIFY2(changed > 100, qPrintable(QString("labels must show on screen: %1 pixels changed").arg(changed)));
}

namespace
{
//! A shown plot with a 41×41 colour map (z = x) and vertical contours at 1, 2, 3; null without QRhi.
QCPColorMap* contouredGpuMap(QCustomPlot* plot)
{
  plot->resize(400, 300);
  plot->show();
  if (!QTest::qWaitForWindowExposed(plot) || (QCoreApplication::processEvents(), !plot->rhi()))
    return nullptr;
  plot->xAxis->setRange(0, 4);
  plot->yAxis->setRange(0, 4);
  const int n = 41;
  std::vector<double> x(n), y(n), z(n * n);
  for (int i = 0; i < n; ++i)
    x[i] = y[i] = 4.0 * i / (n - 1);
  for (int ki = 0; ki < n; ++ki)
    for (int vi = 0; vi < n; ++vi)
      z[ki * n + vi] = x[ki];
  auto* cm = plot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  // A grayscale image and a red pen: red pixels are the contour lines, nothing else.
  cm->setGradient(QCPColorGradient::gpGrayscale);
  cm->setDataRange(QCPRange(0, 4));
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 2));
  settleColorMap(plot, cm);
  return cm;
}
}

// Panning past the data hides the GPU quad and its lines; panning back before a new resample
// lands shows the image again, and the lines must come back with it.
void TestColorMap::QCPColorMap_contourLinesComeBackAfterAPanAwayAndBack()
{
  auto* cm = contouredGpuMap(mPlot);
  if (!cm)
    QSKIP("no QRhi available in this environment");
  QVERIFY2(countRedPixels(mPlot->grabFramebuffer()) > 20, "sanity: the lines are drawn");
  mPlot->xAxis->setRange(1000, 1004);
  mPlot->replot();
  QVERIFY2(countRedPixels(mPlot->grabFramebuffer()) < 20, "nothing stale draws over the panned axes");
  mPlot->xAxis->setRange(0, 4);
  mPlot->replot();
  QVERIFY2(countRedPixels(mPlot->grabFramebuffer()) > 20, "the contour lines must be back with the image");
}

// The label overlay is a full axis-rect texture: a repaint that changes nothing must not upload it.
void TestColorMap::QCPColorMap_unchangedLabelsAreNotUploadedAgain()
{
  auto* cm = contouredGpuMap(mPlot);
  if (!cm)
    QSKIP("no QRhi available in this environment");
  cm->setContourLabelEnabled(true);
  mPlot->replot();
  mPlot->grabFramebuffer(); // renders, so the labels are recorded
  QVERIFY(!cm->lastContourLabels().isEmpty());
  const quint64 recordings = cm->mCore.recordingCount();
  cm->layer()->markDirty();
  mPlot->replot();
  QCOMPARE(cm->mCore.recordingCount(), recordings);
  QVERIFY(!cm->lastContourLabels().isEmpty());
}

void TestColorMap::QCPColorMap_contourLabelsDrawSpacedInsideThePlot()
{
  if (!fontDrawsGlyphs())
    QSKIP("no usable font: labels draw no pixels");
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  const int n = 41;
  std::vector<double> x(n), y(n), z(n * n);
  for (int i = 0; i < n; ++i)
    x[i] = y[i] = 4.0 * i / (n - 1);
  // NOTE: source Z layout is x-outer: z[xIndex * ySize + yIndex].
  for (int ki = 0; ki < n; ++ki)
    for (int vi = 0; vi < n; ++vi)
      z[ki * n + vi] = x[ki]; // z = x -> vertical contours
  auto* cm = mPlot->add<QCPColorMap>().get();
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 1));
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);

  const QImage without = mPlot->toPixmap().toImage();
  QVERIFY(cm->lastContourLabels().isEmpty());
  cm->setContourLabelEnabled(true);
  const QImage with = mPlot->toPixmap().toImage();
  const auto labels = cm->lastContourLabels();

  int changed = 0;
  for (int py = 0; py < with.height(); ++py)
    for (int px = 0; px < with.width(); ++px)
      changed += with.pixel(px, py) != without.pixel(px, py);
  QVERIFY2(changed > 100, qPrintable(QString("labels must draw: %1 pixels changed").arg(changed)));
  QSet<double> levels;
  const QRectF area = mPlot->axisRect()->rect();
  for (const auto& label : labels)
  {
    levels.insert(label.level);
    QVERIFY(area.contains(label.position));
  }
  QCOMPARE(levels, (QSet<double>{1.0, 2.0, 3.0}));
  for (int i = 0; i < labels.size(); ++i)
    for (int j = i + 1; j < labels.size(); ++j)
    {
      const double d = QLineF(labels[i].position, labels[j].position).length();
      QVERIFY2(d >= QCPColorMap::kContourLabelClearance, "labels must not overlap");
      if (labels[i].level == labels[j].level)
        QVERIFY2(d >= QCPColorMap::kContourLabelSpacing, "labels of one level must be spaced");
    }
}

// The picture on screen holds averages: a fit to it would leave out the peaks. Called through the
// base, as generic code does.
void TestColorMap::QCPColorMap_rescaleFitsAllTheData()
{
  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> manyX(20000), twoY = {0, 1}, ramp(20000 * 2);
  for (int i = 0; i < 20000; ++i)
  {
    manyX[i] = i;
    ramp[i] = ramp[20000 + i] = 10.0 * i / 19999;
  }
  cm->setData(manyX, twoY, ramp);
  mPlot->xAxis->setRange(0, 20000);
  mPlot->yAxis->setRange(0, 1);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 5000);
  QCPColorMapped* mapped = cm;
  QVERIFY2(cm->pipeline().result()->dataBounds().size() < 10.0,
           "the view's range should be narrower than the data");
  mapped->rescaleDataRange();
  QCOMPARE(cm->dataRange().lower, 0.0);
  QCOMPARE(cm->dataRange().upper, 10.0);
}

namespace
{
//! The cells of a grid, which counts how often its values are searched for their bounds.
class CountingSource final : public QCPDataSource2D
{
public:
  CountingSource(const QCPColorMapData& cells, bool isImmutable) : mGrid(cells), mIsImmutable(isImmutable) { }
  qsizetype xSize() const override { return mGrid.xSize(); }
  qsizetype ySize() const override { return mGrid.ySize(); }
  bool yIs2D() const override { return mGrid.yIs2D(); }
  double xAt(qsizetype i) const override { return mGrid.xAt(i); }
  double yAt(qsizetype i, qsizetype j) const override { return mGrid.yAt(i, j); }
  double zAt(qsizetype i, qsizetype j) const override { return mGrid.zAt(i, j); }
  QCPRange xRange(bool& found, QCP::SignDomain sd) const override { return mGrid.xRange(found, sd); }
  QCPRange yRange(bool& found, QCP::SignDomain sd) const override { return mGrid.yRange(found, sd); }
  QCPRange zRange(bool& found, qsizetype xBegin, qsizetype xEnd) const override
  {
    ++searches;
    return mGrid.zRange(found, xBegin, xEnd);
  }
  qsizetype findXBegin(double sortKey) const override { return mGrid.findXBegin(sortKey); }
  qsizetype findXEnd(double sortKey) const override { return mGrid.findXEnd(sortKey); }
  bool isImmutable() const override { return mIsImmutable; }

  mutable int searches = 0;

private:
  QCPGridSource2D mGrid;
  bool mIsImmutable;
};
}

void TestColorMap::valuesThatCannotChangeAreSearchedOnce()
{
  QCPColorMapData cells(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
  cells.setCell(QCP::CellIndex { 1, 1 }, 4);
  const auto kept = std::make_shared<CountingSource>(cells, true);
  mColorMap->setDataSource(kept);
  mColorMap->rescaleDataRange();
  mColorMap->rescaleDataRange();
  QCOMPARE(kept->searches, 1);
  QCOMPARE(mColorMap->dataRange(), QCPRange(0, 4));

  const auto shared = std::make_shared<CountingSource>(cells, false);
  mColorMap->setDataSource(shared);
  mColorMap->rescaleDataRange();
  mColorMap->rescaleDataRange();
  QCOMPARE(shared->searches, 2);
}

void TestColorMap::aRescaleSeesWhatWasWrittenIntoAViewedArray()
{
  const std::vector<double> x { 0, 1 }, y { 0, 1 };
  std::vector<double> z { 0, 1, 2, 3 };
  mColorMap->viewData(std::span<const double>(x), std::span<const double>(y), std::span<const double>(z),
                      qcp::unowned);
  mColorMap->rescaleDataRange();
  QCOMPARE(mColorMap->dataRange(), QCPRange(0, 3));
  z[3] = 7;
  mColorMap->rescaleDataRange();
  QCOMPARE(mColorMap->dataRange(), QCPRange(0, 7));

  mColorMap->setData(x, y, z);
  mColorMap->rescaleDataRange();
  mColorMap->setData(x, y, std::vector<double> { 1, 2, 3, 4 });
  mColorMap->rescaleDataRange();
  QCOMPARE(mColorMap->dataRange(), QCPRange(1, 4));
}

void TestColorMap::aScaleFitsTheVisibleMapsUnlessAsked()
{
  auto* shown = mapOfCells(mPlot, 2);
  auto* hidden = mapOfCells(mPlot, 4);
  hidden->setVisible(false);
  const auto scale = mPlot->axisRect()->colorScale();
  scale->rescaleDataRange();
  QCOMPARE(scale->dataRange(), QCPRange(0, 48));
  QCOMPARE(shown->dataRange(), QCPRange(0, 48));
  scale->rescaleDataRange({ .onlyVisible = false });
  QCOMPARE(scale->dataRange(), QCPRange(0, 144));
}

// A maximum lowered after the grid's own bounds were taken.
void TestColorMap::QCPColorMap_rescaleSeesALoweredMaximum()
{
  auto* map = mPlot->add<QCPColorMap>().get();
  map->data()->setSize(QCP::GridSize { 2, 2 });
  map->data()->setRange(QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
  map->data()->setCell(QCP::CellIndex { 0, 0 }, 1);
  map->data()->setCell(QCP::CellIndex { 1, 1 }, 2);
  map->data()->recalculateDataBounds();
  map->data()->setCell(QCP::CellIndex { 1, 1 }, 1.5); // a lower maximum: the cached bounds keep 2
  QCPColorMapped* mapped = map;
  mapped->rescaleDataRange();
  QCOMPARE(map->dataRange().upper, 1.5);
}

// Cells are recorded as one image and nothing else: its corners are half a cell out of the range.
void TestColorMap::cellsAreOneImageWithWholeOuterCells()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(-2, 12);
  mPlot->yAxis->setRange(-2, 12);
  auto* map = mapOfCells(mPlot, 10);
  showMap(mPlot, map);

  QCOMPARE(Internals::recordedCommandCount(map->mCore), 1);
  const auto& commands = Internals::recordedList(map->mCore).commands;
  QCOMPARE(int(commands.size()), 1);
  const auto* image = std::get_if<qcp::ImageCmd>(&commands.front());
  QVERIFY2(image, "a colour map records one image and nothing else");
  QVERIFY(image->pixels && !image->pixels->image.isNull());
  QVERIFY(!image->pixels->smooth);
  const auto* a = std::get_if<QCP::Data>(&image->a);
  const auto* b = std::get_if<QCP::Data>(&image->b);
  QVERIFY(a && b);
  const double half = 0.5 * 10.0 / 9.0;
  QVERIFY2(qAbs(a->x + half) < 1e-9, "a is the top-left corner, half a cell left of the key range");
  QVERIFY2(qAbs(a->y - (10.0 + half)) < 1e-9, "a is half a cell above the value range");
  QVERIFY2(qAbs(b->x - (10.0 + half)) < 1e-9, "b is half a cell right of the key range");
  QVERIFY2(qAbs(b->y + half) < 1e-9, "b is half a cell below the value range");
}

// On a symlog axis half a cell is half the way to the next centre as the axis shows it: 0.44 below
// the first centre here, where half a cell of the data would be 0.56.
void TestColorMap::aSymlogKeyAxisGrowsTheCornersInScaleSpace()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setScale(QCPScale::symlog(1));
  mPlot->xAxis->setRange(-1e4, 1e4);
  mPlot->yAxis->setRange(-2, 12);
  auto* map = mapOfCells(mPlot, 10);
  showMap(mPlot, map);

  const auto& commands = Internals::recordedList(map->mCore).commands;
  QCOMPARE(int(commands.size()), 1);
  const auto* image = std::get_if<qcp::ImageCmd>(&commands.front());
  QVERIFY(image);
  const auto* a = std::get_if<QCP::Data>(&image->a);
  const auto* b = std::get_if<QCP::Data>(&image->b);
  QVERIFY(a && b);

  const QCPScale& keyScale = mPlot->xAxis->scale();
  const auto shown = [&](int column) { return keyScale.toScale(column * 10.0 / 9.0); };
  const double left = keyScale.fromScale(shown(0) - 0.5 * (shown(1) - shown(0)));
  const double right = keyScale.fromScale(shown(9) + 0.5 * (shown(9) - shown(8)));
  QVERIFY2(qAbs(a->x - left) < 1e-9,
           qPrintable(QStringLiteral("a->x is %1, the scale-space edge is %2").arg(a->x).arg(left)));
  QVERIFY2(qAbs(b->x - right) < 1e-9,
           qPrintable(QStringLiteral("b->x is %1, the scale-space edge is %2").arg(b->x).arg(right)));
  QVERIFY2(qAbs(a->y - (10.0 + 0.5 * 10.0 / 9.0)) < 1e-9, "a linear value axis is unchanged");
}

// With a vertical key axis the image is transposed; the GPU frame and the
// painter export must agree on where every cell lands.
void TestColorMap::verticalKeyAxisMapMatchesTheExport()
{
  mPlot->resize(400, 300);
  mPlot->axisRect()->setAutoMargins(QCP::msNone);
  mPlot->axisRect()->setMargins(QMargins(20, 20, 20, 20));
  mPlot->setBackground(QBrush(Qt::white));
  mPlot->axisRect()->setBackground(QBrush(Qt::white));
  mPlot->xAxis->setVisible(false);
  mPlot->yAxis->setVisible(false);
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot) || (QCoreApplication::processEvents(), !mPlot->rhi()))
    QSKIP("no QRhi available in this environment");

  auto* map = mPlot->axisRect()->add<QCPColorMap>(mPlot->yAxis, mPlot->xAxis).get();
  map->data()->setSize(QCP::GridSize { 40, 30 });
  map->data()->setRange(QCP::Extent { QCPRange(0, 10), QCPRange(0, 12) });
  for (int k = 0; k < 40; ++k)
    for (int v = 0; v < 30; ++v)
      map->data()->setCell(QCP::CellIndex { k, v }, double((k * 13 + v * 7) % 40));
  map->setGradient(QCPColorGradient::gpHot);
  map->setInterpolate(false);
  map->rescaleDataRange();
  mPlot->yAxis->setRange(0, 10);
  mPlot->xAxis->setRange(0, 12);
  showMap(mPlot, map);

  const QImage gpu = mPlot->grabFramebuffer();
  // The frame is in device pixels: export the same logical plot at the screen's ratio, not a
  // plot laid out at the device size.
  const QImage exported
      = mPlot->toPixmap(QCPExportOptions { .size = QSize(mPlot->width(), mPlot->height()), .scale = gpu.devicePixelRatio() }).toImage();
  QCOMPARE(gpu.size(), exported.size());
  QVERIFY(gpu.width() > 40 && gpu.height() > 40);
  // One probe per cell, at its centre: a cell edge lands on a different device pixel in the GPU
  // and the painter rasterisation once the ratio is not 1, and that is not what this compares.
  // The outer cells are cut in half by the axis rect, so their centres sit on its edge: skipped.
  const double dpr = gpu.devicePixelRatio();
  for (int k = 1; k < 39; ++k)
    for (int v = 1; v < 29; ++v)
    {
      const int x = qRound(mPlot->xAxis->coordToPixel(v * 12.0 / 29) * dpr);
      const int y = qRound(mPlot->yAxis->coordToPixel(k * 10.0 / 39) * dpr);
      if (map->colorScale() && map->colorScale()->outerRect().contains(QPoint(x, y) / dpr))
        continue; // the scale's axis line is drawn on its own terms, not the map's
      const QRgb frame = gpu.pixel(x, y);
      const QRgb picture = exported.pixel(x, y);
      const bool close = qAbs(qRed(frame) - qRed(picture)) <= 2
          && qAbs(qGreen(frame) - qGreen(picture)) <= 2
          && qAbs(qBlue(frame) - qBlue(picture)) <= 2;
      if (!close)
        keepImagesForCi(QStringLiteral("verticalKeyAxisMapMatchesTheExport"), gpu, exported);
      QVERIFY2(close, qPrintable(QStringLiteral("pixel (%1, %2) differs").arg(x).arg(y)));
    }
}

void TestColorMap::aTightBoundaryEndsAtTheCentresOfTheCells()
{
  mPlot->xAxis->setRange(-2, 12);
  mPlot->yAxis->setRange(-2, 12);
  auto* map = mapOfCells(mPlot, 10);
  const auto corners = [&]
  {
    showMap(mPlot, map);
    const auto* image = std::get_if<qcp::ImageCmd>(&Internals::recordedList(map->mCore).commands.front());
    const auto* a = std::get_if<QCP::Data>(&image->a);
    const auto* b = std::get_if<QCP::Data>(&image->b);
    return QRectF(QPointF(a->x, a->y), QPointF(b->x, b->y));
  };
  const double half = 0.5 * 10.0 / 9.0;
  QCOMPARE(corners(), QRectF(QPointF(-half, 10 + half), QPointF(10 + half, -half)));
  map->setTightBoundary(true);
  QCOMPARE(corners(), QRectF(QPointF(0, 10), QPointF(10, 0)));
}


// The exported picture of a plain map must stay the one the painter drew before
// the map recorded an image. The reference was rendered by the previous code.
// The image is 399x399 and the plot area 398x398, so both codes sample the very
// same texel for every pixel.
void TestColorMap::exportMatchesTheOldCode()
{
  mPlot->resize(400, 400);
  mPlot->axisRect()->setAutoMargins(QCP::msNone);
  mPlot->axisRect()->setMargins(QMargins(1, 1, 1, 1));
  mPlot->setBackground(QBrush(Qt::white));
  mPlot->axisRect()->setBackground(QBrush(Qt::white));
  mPlot->xAxis->setVisible(false);
  mPlot->yAxis->setVisible(false);

  auto* map = mPlot->add<QCPColorMap>().get();
  map->data()->setSize(QCP::GridSize { 399, 399 });
  map->data()->setRange(QCP::Extent { QCPRange(0, 10), QCPRange(0, 10) });
  for (int k = 0; k < 399; ++k)
    for (int v = 0; v < 399; ++v)
      map->data()->setCell(QCP::CellIndex { k, v }, double((k * 31 + v * 17) % 200));
  map->setGradient(QCPColorGradient::gpHot);
  map->setInterpolate(false);
  map->rescaleDataRange();
  mPlot->xAxis->setRange(0, 10);
  mPlot->yAxis->setRange(0, 10);

  const QImage exported
      = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 400) }).toImage().convertToFormat(QImage::Format_ARGB32);
  QString why;
  const bool matches = qcp::test::matchesReference(
      exported, QStringLiteral("test-colormap"), QStringLiteral("classic-colormap-export.png"),
      &why, qcp::test::Tolerance{0, 0}, mPlot->axisRect()->rect());
  if (qEnvironmentVariableIsSet("QCP_WRITE_REFERENCE"))
    QSKIP("reference image written");
  QVERIFY2(matches, qPrintable(why));
}

// One hot cell at key upper, value lower, in a 2x2 map: each axis layout puts it in
// a known quarter of the export. Guards the image corners on every orientation.
void TestColorMap::theHotCellLandsInItsCornerOnEveryAxisLayout()
{
  struct Layout
  {
    const char* name;
    bool keyIsVertical, keyReversed, valueReversed;
    bool hotOnRight, hotOnTop;
  };
  const Layout layouts[] = {
    { "normal", false, false, false, true, false },
    { "key reversed", false, true, false, false, false },
    { "value reversed", false, false, true, true, true },
    { "vertical key", true, false, false, false, true },
    { "vertical key reversed", true, true, false, false, false },
  };
  mColorMap->setVisible(false);
  mPlot->resize(200, 200);
  mPlot->axisRect()->setAutoMargins(QCP::msNone);
  mPlot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
  for (const Layout& layout : layouts)
  {
    QCPAxis* keyAxis = layout.keyIsVertical ? mPlot->yAxis : mPlot->xAxis;
    QCPAxis* valueAxis = layout.keyIsVertical ? mPlot->xAxis : mPlot->yAxis;
    keyAxis->setRangeReversed(layout.keyReversed);
    valueAxis->setRangeReversed(layout.valueReversed);
    auto* map = keyAxis->axisRect()
                    ->add<QCPColorMap>(QCPHandle<QCPAxis>(keyAxis),
                                        QCPHandle<QCPAxis>(valueAxis))
                    .get();
    map->data()->setSize(QCP::GridSize { 2, 2 });
    map->data()->setRange(QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
    map->data()->setCell(QCP::CellIndex { 1, 0 }, 1.0);
    map->setGradient(QCPColorGradient::gpGrayscale);
    map->setDataRange(QCPRange(0, 1));
    keyAxis->setRange(-0.5, 1.5);
    valueAxis->setRange(-0.5, 1.5);

    const QImage exported
        = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) }).toImage().convertToFormat(QImage::Format_ARGB32);
    const QRect area = mPlot->axisRect()->rect();
    const int x = layout.hotOnRight ? area.left() + area.width() * 3 / 4
                                    : area.left() + area.width() / 4;
    const int y = layout.hotOnTop ? area.top() + area.height() / 4
                                  : area.top() + area.height() * 3 / 4;
    QVERIFY2(qGray(exported.pixel(x, y)) > 200, layout.name);
    QVERIFY2(qGray(exported.pixel(area.left() + area.right() - x, y)) < 50, layout.name);
    QVERIFY2(qGray(exported.pixel(x, area.top() + area.bottom() - y)) < 50, layout.name);

    mPlot->removePlottable(QCPHandle<QCPPlottable>(map));
    keyAxis->setRangeReversed(false);
    valueAxis->setRangeReversed(false);
  }
}

void TestColorMap::colourMapIsOneImageCommand()
{
  mColorMap->setVisible(false);
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x = { 0, 1, 2, 3, 4 };
  std::vector<double> y = { 0, 1, 2, 3, 4 };
  std::vector<double> z(25);
  for (int i = 0; i < 25; ++i)
    z[i] = i;
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);

  const QCPColorMapData* result = cm->pipeline().result();
  QVERIFY(result);
  QCOMPARE(Internals::recordedCommandCount(cm->mCore), 1);
  const auto& commands = Internals::recordedList(cm->mCore).commands;
  QCOMPARE(int(commands.size()), 1);
  const auto* image = std::get_if<qcp::ImageCmd>(&commands.front());
  QVERIFY2(image, "the resampled grid is one image command");
  QVERIFY(image->pixels && !image->pixels->image.isNull());
  QVERIFY2(!image->pixels->smooth, "a colour map draws its cells nearest-neighbour");
  const auto* a = std::get_if<QCP::Data>(&image->a);
  const auto* b = std::get_if<QCP::Data>(&image->b);
  QVERIFY2(a && b, "the grid carries its own data corners, not a pixel quad");
  QCOMPARE(a->x, result->keyRange().lower);
  QCOMPARE(a->y, result->valueRange().upper);
  QCOMPARE(b->x, result->keyRange().upper);
  QCOMPARE(b->y, result->valueRange().lower);
}

// A pan over the same-size window asks for no new resample and no new binning: the colourisation
// stays the one the first result produced, and the recording is replayed, not rebuilt.
void TestColorMap::aPanDoesNotRecolour()
{
  mColorMap->setVisible(false);
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x(50), y(50);
  std::vector<double> z(2500);
  for (int i = 0; i < 50; ++i)
  {
    x[i] = i / 49.0 * 100.0;
    y[i] = i / 49.0 * 100.0;
    for (int j = 0; j < 50; ++j)
      z[i * 50 + j] = std::sin(i * 0.3) + std::cos(j * 0.3);
  }
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  const int builds = cm->mRenderer.buildCount();
  const quint64 recordings = cm->mCore.recordingCount();
  // A pan moves the axes of an existing recording: it must not recolour. (Should a resample
  // land later, the pipeline result marks the recording stale; that is the result, not the pan.)
  for (int step = 1; step <= 5; ++step)
  {
    mPlot->xAxis->setRange(step, step + 4);
    mPlot->replot();
  }
  QCOMPARE(cm->mRenderer.buildCount(), builds);
  QCOMPARE(cm->mCore.recordingCount(), recordings);
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 2000);

  auto* hist = mPlot->add<QCPHistogram2D>().get();
  std::vector<double> keys(5000), values(5000);
  for (int i = 0; i < 5000; ++i)
  {
    keys[i] = std::fmod(i * 0.61803398875, 1.0) * 100.0;
    values[i] = std::fmod(i * 0.75487766625, 1.0) * 100.0;
  }
  hist->setBins(QCP::GridSize { 20, 20 });
  hist->setData(std::move(keys), std::move(values));
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!hist->busy(), 2000);
  QTest::qWait(50);
  mPlot->replot();
  const int histBuilds = hist->mRenderer.buildCount();
  const quint64 histRecordings = hist->mCore.recordingCount();
  for (int step = 1; step <= 5; ++step)
  {
    mPlot->xAxis->setRange(step * 10, step * 10 + 20);
    mPlot->replot();
  }
  QCOMPARE(hist->mRenderer.buildCount(), histBuilds);
  QCOMPARE(hist->mCore.recordingCount(), histRecordings);
  QTRY_VERIFY_WITH_TIMEOUT(!hist->busy(), 2000);
}

// Each contour level is one polyline of data points, its segments NaN-separated, drawn over the
// image in the same recording.
void TestColorMap::contoursAreDataPolylines()
{
  mColorMap->setVisible(false);
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x = { 0, 1, 2, 3, 4 };
  std::vector<double> y = { 0, 1, 2, 3, 4 };
  std::vector<double> z(25);
  for (int i = 0; i < 25; ++i)
    z[i] = i % 5;
  cm->setData(x, y, z);
  cm->setContourLevels({ 1.0, 2.0, 3.0 });
  cm->setContourPen(QPen(Qt::red, 2));
  settleColorMap(mPlot, cm);

  int images = 0, lines = 0;
  bool nanSeparates = false;
  for (const auto& command : Internals::recordedList(cm->mCore).commands)
  {
    if (std::get_if<qcp::ImageCmd>(&command))
      ++images;
    const auto* line = std::get_if<qcp::PolylineDataCmd>(&command);
    if (!line)
      continue;
    ++lines;
    QVERIFY(line->points && !line->points->empty());
    for (const QPointF& point : *line->points)
    {
      if (std::isnan(point.x()))
      {
        nanSeparates = true;
        continue;
      }
      QVERIFY2(point.x() >= -1e-9 && point.x() <= 4 + 1e-9, "contour points are keys");
      QVERIFY2(point.y() >= -1e-9 && point.y() <= 4 + 1e-9, "contour points are values");
    }
  }
  QCOMPARE(images, 1);
  QCOMPARE(lines, 3);
  QVERIFY2(!nanSeparates, "a straight line is one piece");
}

// The lines are GPU commands recorded after the image: on a screen they must land on top of it.
void TestColorMap::contoursDrawOverTheImageOnTheGpu()
{
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot))
    QSKIP("window not exposed in this environment");
  QCoreApplication::processEvents();
  if (!mPlot->rhi())
    QSKIP("no QRhi available in this environment");
  mColorMap->setVisible(false);
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x(41), y(41);
  std::vector<double> z(41 * 41);
  for (int i = 0; i < 41; ++i)
  {
    x[i] = i / 10.0;
    y[i] = i / 10.0;
    for (int j = 0; j < 41; ++j)
      z[i * 41 + j] = i / 10.0;
  }
  cm->setData(x, y, z);
  cm->setGradient(QCPColorGradient::gpGrayscale);
  cm->setDataRange(QCPRange(0, 4));
  cm->setContourLevels({ 1.0, 2.0, 3.0 });
  cm->setContourPen(QPen(Qt::red, 2));
  settleColorMap(mPlot, cm);

  const QImage frame = mPlot->grabFramebuffer();
  QVERIFY2(countRedPixels(frame) > 20,
      "the contour lines must be drawn over the colour map on the GPU frame");
}

// An export before the first bin landed still bins synchronously and draws the image.
void TestColorMap::histogram2DExportBeforeTheFirstBinHasTheImage()
{
  mColorMap->setVisible(false);
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 100);
  mPlot->yAxis->setRange(0, 100);
  auto* hist = mPlot->add<QCPHistogram2D>().get();
  std::vector<double> keys(2000), values(2000);
  for (int i = 0; i < 2000; ++i)
  {
    keys[i] = std::fmod(i * 0.61803398875, 1.0) * 100.0;
    values[i] = std::fmod(i * 0.75487766625, 1.0) * 100.0;
  }
  hist->setBins(QCP::GridSize { 20, 20 });
  hist->setData(std::move(keys), std::move(values));

  // No replot, no wait: the export itself must run the binning.
  const QImage image = mPlot->toPixmap().toImage();
  QVERIFY(Internals::recordedCommandCount(hist->mCore) >= 1);
  const auto& commands = Internals::recordedList(hist->mCore).commands;
  const auto* cmd = std::get_if<qcp::ImageCmd>(&commands.front());
  QVERIFY2(cmd, "the export records the binned grid as an image");
  QVERIFY(!cmd->pixels->image.isNull());
  const QRect area = mPlot->axisRect()->rect();
  QVERIFY2(image.pixelColor(area.center()) != image.pixelColor(QPoint(2, 2)),
      "the export draws the binned image");
}

// The image is a data-space command of the generic plottable layer; no colour-map layer exists.
void TestColorMap::noColourMapLayerIsCreated()
{
  mColorMap->setVisible(false);
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  auto* cm = mPlot->add<QCPColorMap>().get();
  std::vector<double> x = { 0, 1, 2, 3, 4 };
  std::vector<double> y = { 0, 1, 2, 3, 4 };
  std::vector<double> z(25, 1.0);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);

  const auto& commands = Internals::recordedList(cm->mCore).commands;
  QVERIFY(!commands.empty());
  const qcp::CommandKind kind = qcp::commandKind(commands.front());
  QVERIFY2(kind.gpu && kind.dataOnly,
      "the image is a data-space GPU command of the generic plottable layer");
  for (QObject* child : mPlot->findChildren<QObject*>())
    QVERIFY2(QString::fromLatin1(child->metaObject()->className()) != "QCPColormapRhiLayer",
        "no dedicated colour-map layer may be created");
}

// What a colour map chose before the add wins: the rect's scale fills only what was never set.
void TestColorMap::QCPColorMap_aChosenGradientSurvivesTheRectsScale()
{
  const std::vector<double> x = { 0, 1, 2 };
  const std::vector<double> y = { 0, 1 };
  const std::vector<double> z = { 1, 2, 3, 4, 5, 6 };

  const auto maker = mPlot->axisRect()->add<QCPColorMap>(x, y, z);
  QVERIFY(maker);
  const auto scale = mPlot->axisRect()->colorScale();
  QVERIFY(scale);
  scale->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));

  auto chosen = std::make_unique<QCPColorMap>(x, y, z);
  chosen->setGradient(QCPColorGradient(QCPColorGradient::gpJet));
  const auto kept = mPlot->add(std::move(chosen));
  QVERIFY(kept);
  QVERIFY(kept->gradient() == QCPColorGradient(QCPColorGradient::gpJet));

  // A map that chose nothing takes the scale's, as it always did.
  const auto plain = mPlot->axisRect()->add<QCPColorMap>(x, y, z);
  QVERIFY(plain);
  QVERIFY(plain->gradient() == QCPColorGradient(QCPColorGradient::gpGrayscale));
}
void TestColorMap::aColourMapFitLeavesNoMarginOnAnySide()
{
    // An image's edges are sticky, as matplotlib has them: the fit must not leave a blank band
    // around the map, which would show as an empty stripe above and below the image.
    mColorMap->data()->setSize(QCP::GridSize { 2, 2 });
    mColorMap->data()->setCell(QCP::CellIndex { 0, 0 }, 1);
    mColorMap->data()->setCell(QCP::CellIndex { 1, 1 }, 4);
    mColorMap->data()->recalculateDataBounds();
    mColorMap->data()->setRange(QCP::Extent { QCPRange(2, 8), QCPRange(100, 200) });

    mPlot->xAxis->rescale();
    mPlot->yAxis->rescale();

    QCOMPARE(mPlot->xAxis->range(), QCPRange(2, 8));
    QCOMPARE(mPlot->yAxis->range(), QCPRange(100, 200));
}

void TestColorMap::aColourMapFitLeavesTheMarginOnTheSideAGraphReaches()
{
    // The map's edges stay on the axis, but a graph sticking out past them still gets its margin:
    // the fit is not pinned to the map on that side.
    mColorMap->data()->setSize(QCP::GridSize { 2, 2 });
    mColorMap->data()->setCell(QCP::CellIndex { 0, 0 }, 1);
    mColorMap->data()->setCell(QCP::CellIndex { 1, 1 }, 4);
    mColorMap->data()->recalculateDataBounds();
    mColorMap->data()->setRange(QCP::Extent { QCPRange(2, 8), QCPRange(100, 200) });

    QCPGraph* graph = mPlot->addGraph();
    graph->setData({ 2.0, 8.0 }, { 150.0, 300.0 });

    mPlot->yAxis->rescale();

    // 5 % of the fitted span (100..300) above the graph, and the map's bottom edge on the axis.
    QCOMPARE(mPlot->yAxis->range().lower, 100.0);
    QCOMPARE(mPlot->yAxis->range().upper, 310.0);
}

namespace
{
//! Three by three black cells on a white plot of 400 x 400 pixels, evenly spaced on axes of one
//! scale. Positions count in cells from the first centre: the view goes from -1 to 3.
struct NineCells
{
    QCustomPlot plot;
    QCPScale scale;
    QCPAxis* keyAxis;
    QCPAxis* valueAxis;
    QCPColorMap* map;

    explicit NineCells(const QCPScale& axisScale, bool vertical = false, bool reversed = false)
            : scale(axisScale)
            , keyAxis(vertical ? plot.yAxis : plot.xAxis)
            , valueAxis(vertical ? plot.xAxis : plot.yAxis)
    {
        plot.resize(400, 400);
        plot.axisRect()->setAutoMargins(QCP::msNone);
        plot.axisRect()->setMargins(QMargins(0, 0, 0, 0));
        for (QCPAxis* axis : { keyAxis, valueAxis })
        {
            axis->setScale(scale);
            axis->setVisible(false);
            axis->grid()->setVisible(false);
            axis->setRangeReversed(reversed);
        }
        look(-1, 3, -1, 3);
        map = plot.axisRect()
                  ->add<QCPColorMap>(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis))
                  .get();
        const std::vector<double> centres { at(0), at(1), at(2) };
        map->setData(centres, centres, std::vector<double>(9, 1.0));
        map->setColorScale(nullptr);
        map->setGradient(QCPColorGradient::gpGrayscale);
        map->setDataRange(QCPRange(1, 2));
        plot.replot(); // lays the plot out
    }

    //! The coordinate \a position cells after the first centre. 1, 10, 100 on a log axis.
    [[nodiscard]] double at(double position) const
    {
        const double first = scale.isLinear() ? 10 : scale.isLog() ? 1 : -9;
        const double second = scale.isLinear() ? 20 : scale.isLog() ? 10 : 0;
        return scale.fromScale(scale.toScale(first)
                               + position * (scale.toScale(second) - scale.toScale(first)));
    }

    void look(double keyFrom, double keyTo, double valueFrom, double valueTo) const
    {
        keyAxis->setRange(at(keyFrom), at(keyTo));
        valueAxis->setRange(at(valueFrom), at(valueTo));
    }

    [[nodiscard]] QPoint pixel(double key, double value) const
    {
        return QPointF(map->coordsToPixels(at(key), at(value))).toPoint();
    }

    [[nodiscard]] bool isDrawn(double key, double value)
    {
        const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 400), .scale = 1 }).toImage();
        return qGray(image.pixel(pixel(key, value))) < 128;
    }
};

void addAxisLayouts()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<bool>("vertical");
    QTest::addColumn<bool>("reversed");
    for (const auto& [name, scale] : { std::pair { "linear", QCPScale::linear() },
                                       std::pair { "log", QCPScale::log() },
                                       std::pair { "symlog", QCPScale::symlog(1) } })
        for (const bool vertical : { false, true })
            for (const bool reversed : { false, true })
                QTest::addRow("%s%s%s", name, vertical ? ", vertical key" : "",
                              reversed ? ", reversed" : "")
                    << scale << vertical << reversed;
}
}

void TestColorMap::theOuterCellsAreWhole_data() { addAxisLayouts(); }

void TestColorMap::theOuterCellsAreWhole()
{
    QFETCH(QCPScale, scale);
    QFETCH(bool, vertical);
    QFETCH(bool, reversed);
    NineCells cells(scale, vertical, reversed);
    for (const double inside : { -0.45, 0.0, 1.0, 2.0, 2.45 })
    {
        QVERIFY2(cells.isDrawn(inside, 1), qPrintable(QString("key %1").arg(inside)));
        QVERIFY2(cells.isDrawn(1, inside), qPrintable(QString("value %1").arg(inside)));
    }
    for (const double outside : { -0.55, 2.55 })
    {
        QVERIFY2(!cells.isDrawn(outside, 1), qPrintable(QString("key %1").arg(outside)));
        QVERIFY2(!cells.isDrawn(1, outside), qPrintable(QString("value %1").arg(outside)));
    }
}

void TestColorMap::aTightBoundaryEndsAtTheCentres_data() { addAxisLayouts(); }

void TestColorMap::aTightBoundaryEndsAtTheCentres()
{
    QFETCH(QCPScale, scale);
    QFETCH(bool, vertical);
    QFETCH(bool, reversed);
    NineCells cells(scale, vertical, reversed);
    cells.map->setTightBoundary(true);
    for (const double inside : { 0.05, 1.0, 1.95 })
    {
        QVERIFY2(cells.isDrawn(inside, 1), qPrintable(QString("key %1").arg(inside)));
        QVERIFY2(cells.isDrawn(1, inside), qPrintable(QString("value %1").arg(inside)));
    }
    for (const double outside : { -0.05, 2.05 })
    {
        QVERIFY2(!cells.isDrawn(outside, 1), qPrintable(QString("key %1").arg(outside)));
        QVERIFY2(!cells.isDrawn(1, outside), qPrintable(QString("value %1").arg(outside)));
    }
}

void TestColorMap::aViewInsideAnOuterHalfCellShowsIt_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<double>("key");
    QTest::addColumn<double>("value");
    for (const auto& [name, scale] : { std::pair { "linear", QCPScale::linear() },
                                       std::pair { "log", QCPScale::log() },
                                       std::pair { "symlog", QCPScale::symlog(1) } })
    {
        QTest::addRow("%s, before the first column", name) << scale << -0.25 << 1.0;
        QTest::addRow("%s, after the last column", name) << scale << 2.25 << 1.0;
        QTest::addRow("%s, below the first row", name) << scale << 1.0 << -0.25;
        QTest::addRow("%s, above the last row", name) << scale << 1.0 << 2.25;
        QTest::addRow("%s, in a corner", name) << scale << -0.25 << 2.25;
    }
}

void TestColorMap::aViewInsideAnOuterHalfCellShowsIt()
{
    QFETCH(QCPScale, scale);
    QFETCH(double, key);
    QFETCH(double, value);
    NineCells cells(scale);
    cells.look(key - 0.1, key + 0.1, value - 0.1, value + 0.1);
    QVERIFY(cells.isDrawn(key, value));
    QVERIFY(cells.isDrawn(key - 0.09, value - 0.09));
    QVERIFY(cells.isDrawn(key + 0.09, value + 0.09));
}

void TestColorMap::aFitStaysOnTheCentres()
{
    NineCells cells(QCPScale::linear());
    cells.plot.rescaleAxes();
    QCOMPARE(cells.keyAxis->range(), QCPRange(10, 30));
    QCOMPARE(cells.valueAxis->range(), QCPRange(10, 30));
}

void TestColorMap::aClickOnAnOuterHalfCellHits()
{
    NineCells cells(QCPScale::log());
    QVariant details;
    QVERIFY(cells.map->selectTest(cells.pixel(-0.45, 1), false, &details) >= 0);
    QCOMPARE(details.value<QCPDataSelection>(), QCPDataSelection(QCPDataRange(0, 1)));
    QVERIFY(cells.map->selectTest(cells.pixel(1, 2.45), false) >= 0);
    QVERIFY(cells.map->selectTest(cells.pixel(-0.55, 1), false) < 0);
    QVERIFY(cells.map->selectTest(cells.pixel(1, 2.55), false) < 0);

    cells.map->setTightBoundary(true);
    QVERIFY(cells.map->selectTest(cells.pixel(-0.45, 1), false) < 0);
    QVERIFY(cells.map->selectTest(cells.pixel(0.05, 1), false) >= 0);
}

void TestColorMap::driftingChannelsKeepTheirOuterRows()
{
    NineCells cells(QCPScale::linear());
    cells.map->setData(std::vector<double> { 10, 20 }, std::vector<double> { 10, 20, 15, 25 },
                       std::vector<double>(4, 1.0));
    QVERIFY(cells.isDrawn(0, -0.45)); // the first column's rows end at 5 and 25
    QVERIFY(!cells.isDrawn(0, -0.55));
    QVERIFY(!cells.isDrawn(0, 1.6));
    QVERIFY(cells.isDrawn(1, 1.95)); // the second one's at 10 and 30
    QVERIFY(!cells.isDrawn(1, 2.05));
    QVERIFY(!cells.isDrawn(1, -0.1));
}

void TestColorMap::rowsFromTheTopDownAreWholeToo()
{
    NineCells cells(QCPScale::log());
    cells.map->setData(std::vector<double> { 1, 10, 100 }, std::vector<double> { 100, 10, 1 },
                       std::vector<double>(9, 1.0));
    QVERIFY(cells.isDrawn(1, -0.45));
    QVERIFY(cells.isDrawn(1, 2.45));
    QVERIFY(!cells.isDrawn(1, 2.55));
}

void TestColorMap::negativeLogAxesSpaceCellsGeometrically()
{
    const auto picture = [](bool negativeKey)
    {
        QCustomPlot plot;
        plot.resize(400, 400);
        plot.axisRect()->setAutoMargins(QCP::msNone);
        plot.axisRect()->setMargins(QMargins(0, 0, 0, 0));
        for (QCPAxis* axis : { plot.xAxis, plot.yAxis })
        {
            axis->setVisible(false);
            axis->grid()->setVisible(false);
        }
        QCPAxis* logAxis = negativeKey ? plot.xAxis : plot.yAxis;
        QCPAxis* linearAxis = negativeKey ? plot.yAxis : plot.xAxis;
        logAxis->setScale(QCPScale::log());
        logAxis->setRange(-1000, -1);
        linearAxis->setRange(0, 1);
        auto* map = plot.axisRect()
                        ->add<QCPColorMap>(QCPHandle<QCPAxis>(plot.xAxis),
                                           QCPHandle<QCPAxis>(plot.yAxis))
                        .get();
        const std::vector<double> keys { -1000, -100, -10 };
        const std::vector<double> values { 0.5, 1.5 };
        if (negativeKey)
            map->setData(keys, values, std::vector<double> { 0, 0, 1, 1, 2, 2 });
        else
            map->setData(values, keys, std::vector<double> { 0, 1, 2, 0, 1, 2 });
        map->setColorScale(nullptr);
        map->setGradient(QCPColorGradient::gpGrayscale);
        map->setDataRange(QCPRange(0, 2));
        plot.replot();
        const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 400) }).toImage();
        const double key = negativeKey ? -200.0 : 0.5; // geometrically nearer to -100, or -550 between
        const double value = negativeKey ? 0.5 : -200.0;
        const QPoint pixel(qRound(plot.xAxis->coordToPixel(key)),
                           qRound(plot.yAxis->coordToPixel(value)));
        return image.pixelColor(pixel);
    };
    const QColor keyColour = picture(true);
    QVERIFY2(keyColour.red() > 80, qPrintable(keyColour.name()));
    const QColor valueColour = picture(false);
    QVERIFY2(valueColour.red() > 80, qPrintable(valueColour.name()));
}

void TestColorMap::logColourScaleSpacesANegativeRangeAndKeepsCrossingLinear()
{
    QCPColorGradient gradient(QCPColorGradient::gpGrayscale);
    const QCPScale log = QCPScale::log();
    const QRgb low = gradient.color(-100.0, QCPRange(-100.0, -1.0), log);
    const QRgb middle = gradient.color(-10.0, QCPRange(-100.0, -1.0), log);
    const QRgb high = gradient.color(-1.0, QCPRange(-100.0, -1.0), log);
    QCOMPARE(low, qRgb(0, 0, 0));
    QCOMPARE(high, qRgb(255, 255, 255));
    QVERIFY2(middle != low && middle != high, "negative log values collapse to one colour");
    QVERIFY2(qAbs(qRed(middle) - 127) <= 2, qPrintable(QString::number(qRed(middle))));
    const QRgb acrossLog = gradient.color(49.0, QCPRange(-1.0, 99.0), log);
    const QRgb acrossLinear
        = gradient.color(49.0, QCPRange(-1.0, 99.0), QCPScale::linear());
    QCOMPARE(acrossLog, acrossLinear);
    QVERIFY2(qRed(acrossLog) > 100, "a log range that crosses zero did not stay linear");
}

void TestColorMap::tightBoundaryIsAProperty()
{
    NineCells cells(QCPScale::linear());
    QVERIFY(!cells.map->tightBoundary());
    QSignalSpy changed(cells.map, &QCPColorMap::tightBoundaryChanged);
    cells.map->setTightBoundary(true);
    cells.map->setTightBoundary(true);
    QVERIFY(cells.map->tightBoundary());
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().first().toBool(), true);
}

void TestColorMap::aMapThinnerThanAPixelIsStillDrawn()
{
    NineCells cells(QCPScale::linear());
    cells.look(-500, 502, -1, 3);
    const QImage image = cells.plot.toPixmap(QCPExportOptions { .size = QSize(400, 400), .scale = 1 }).toImage();
    int darkest = 255;
    for (int x = 0; x < image.width(); ++x)
        darkest = std::min(darkest, qGray(image.pixel(x, 200)));
    QVERIFY(darkest < 200);
}

void TestColorMap::smoothingChangesThePicture()
{
    NineCells cells(QCPScale::linear());
    cells.map->setData(std::vector<double> { 10, 20, 30 }, std::vector<double> { 10, 20, 30 },
                       std::vector<double> { 1, 1, 1, 2, 2, 2, 1, 1, 1 });
    const auto levels = [&]
    {
        const QImage image = cells.plot.toPixmap(QCPExportOptions { .size = QSize(400, 400), .scale = 1 }).toImage();
        std::set<int> found;
        for (int x = cells.pixel(0, 1).x(); x < cells.pixel(1, 1).x(); ++x)
            found.insert(qGray(image.pixel(x, cells.pixel(0, 1).y())));
        return found.size();
    };
    QVERIFY(levels() <= 3); // black, white, and the pixel the two cells share
    cells.map->setInterpolate(true);
    QVERIFY(levels() > 40);
}

void TestColorMap::cellAlphaShowsTheBackground()
{
    NineCells cells(QCPScale::linear());
    cells.map->setDataSource(std::make_shared<QCPGridSource2D>(
        QCPColorMapData(QCP::GridSize { 3, 3 }, QCP::Extent { QCPRange(10, 30), QCPRange(10, 30) }, QVector<double>(9, 1.0), { 255, 0, 128, 255, 0, 128, 255, 0, 128 })));
    const QImage image = cells.plot.toPixmap(QCPExportOptions { .size = QSize(400, 400), .scale = 1 }).toImage();
    QCOMPARE(qGray(image.pixel(cells.pixel(0, 1))), 0);
    QCOMPARE(qGray(image.pixel(cells.pixel(1, 1))), 255);
    QVERIFY(std::abs(qGray(image.pixel(cells.pixel(2, 1))) - 127) < 3);
}

void TestColorMap::interpolateIsAProperty()
{
    NineCells cells(QCPScale::linear());
    QVERIFY(!cells.map->interpolate());
    QSignalSpy changed(cells.map, &QCPColorMap::interpolateChanged);
    cells.map->setInterpolate(true);
    cells.map->setInterpolate(true);
    QVERIFY(cells.map->interpolate());
    QCOMPARE(changed.count(), 1);
}

namespace
{
//! Three by three grey cells on a plot without visible axes, shown over the range 0 to 1.
struct GreyCells
{
    NineCells nine { QCPScale::linear() };
    QCPColorMap* map = nine.map;
    QCustomPlot& plot = nine.plot;

    GreyCells()
    {
        map->setDataRange(QCPRange(0, 1));
        map->data()->setSize(QCP::GridSize { 3, 3 });
        map->data()->setRange(QCP::Extent { QCPRange(10, 30), QCPRange(10, 30) });
    }

    [[nodiscard]] int grey(int keyIndex, int valueIndex) const
    {
        return qGray(plot.toPixmap(QCPExportOptions { .size = QSize(400, 400), .scale = 1 }).toImage().pixel(nine.pixel(keyIndex, valueIndex)));
    }
};

std::optional<QCPRange> keyRangeOf(const QCPColorMap* map)
{
    bool found = false;
    const QCPRange range = map->getKeyRange(found);
    return found ? std::optional(range) : std::nullopt;
}

std::optional<QCPRange> valueRangeOf(const QCPColorMap* map, const QCPRange& inKeyRange = {})
{
    bool found = false;
    const QCPRange range = map->getValueRange(found, QCP::sdBoth, inKeyRange);
    return found ? std::optional(range) : std::nullopt;
}

bool isIdle(const QCPColorMap* map)
{
    return QTest::qWaitFor([map] { return !map->pipeline().isBusy(); });
}
}

void TestColorMap::cellsAndArraysGiveTheSamePicture_data() { addAxisLayouts(); }

void TestColorMap::cellsAndArraysGiveTheSamePicture()
{
    QFETCH(QCPScale, scale);
    QFETCH(bool, vertical);
    QFETCH(bool, reversed);
    NineCells fromCells(scale, vertical, reversed), fromArrays(scale, vertical, reversed);
    QCPColorMapData cells(QCP::GridSize { 7, 5 }, QCP::Extent { QCPRange(fromCells.at(0), fromCells.at(2)), QCPRange(fromCells.at(0), fromCells.at(2)) });
    std::vector<double> keys(7), values(5), z;
    for (int k = 0; k < 7; ++k)
        for (int v = 0; v < 5; ++v)
        {
            cells.setCell(QCP::CellIndex { k, v }, 1 + ((k * 3 + v) % 8) / 8.0);
            {
    const QCP::Data qcpCoord = cells.cellToCoord(QCP::CellIndex { k, v });
    keys[std::size_t(k)] = qcpCoord.x;
    values[std::size_t(v)] = qcpCoord.y;
}
            z.push_back(cells.cell(QCP::CellIndex { k, v }));
        }
    fromCells.map->setData(cells);
    fromArrays.map->setData(keys, values, z);
    for (const bool smooth : { false, true })
        for (const bool tight : { false, true })
        {
            for (const NineCells* one : { &fromCells, &fromArrays })
            {
                one->map->setInterpolate(smooth);
                one->map->setTightBoundary(tight);
            }
            const QImage expected = fromArrays.plot.toPixmap(QCPExportOptions { .size = QSize(400, 400), .scale = 1 }).toImage();
            QCOMPARE(fromCells.plot.toPixmap(QCPExportOptions { .size = QSize(400, 400), .scale = 1 }).toImage(), expected);
            QImage oneColour = expected;
            oneColour.fill(expected.pixelColor(0, 0));
            QVERIFY(expected != oneColour);
        }
}

void TestColorMap::aNewMapIsEmpty()
{
    QVERIFY(mColorMap->data().isEmpty());
    QVERIFY(!keyRangeOf(mColorMap));
    QVERIFY(!valueRangeOf(mColorMap));
    const QCPRange chosen = mColorMap->dataRange();
    mColorMap->rescaleDataRange();
    QCOMPARE(mColorMap->dataRange(), chosen);
    mPlot->replot();
    QCOMPARE(Internals::recordedCommandCount(mColorMap->mCore), 0);
    QVERIFY(!mColorMap->busy());
}

void TestColorMap::editedCellsShowInTheNextReplot()
{
    GreyCells cells;
    showMap(&cells.plot, cells.map);
    cells.map->data()->setCell(QCP::CellIndex { 1, 2 }, 0.5);
    QVERIFY(cells.plot.isReplotQueued());
    QVERIFY(QTest::qWaitFor([&] { return cells.map->pipeline().result()->dataBounds().upper == 0.5; }));
}

void TestColorMap::editedCellsShowWithoutAScheduler()
{
    GreyCells cells;
    showMap(&cells.plot, cells.map);
    cells.map->pipeline().setScheduler(nullptr);
    cells.map->data()->setCell(QCP::CellIndex { 1, 2 }, 0.5);
    cells.plot.replot();
    QCoreApplication::processEvents(); // the job ran in replot(), and its result is delivered here
    QCOMPARE(cells.map->pipeline().result()->dataBounds().upper, 0.5);
}

void TestColorMap::anExportRightAfterAnEditShowsIt()
{
    GreyCells cells;
    QCOMPARE(cells.grey(1, 1), 0);
    cells.map->data()->setCell(QCP::CellIndex { 1, 1 }, 1.0);
    QCOMPARE(cells.grey(1, 1), 255);
    QCOMPARE(cells.grey(0, 1), 0);
    cells.map->data()->setAlpha(QCP::CellIndex { 0, 1 }, 0);
    QCOMPARE(cells.grey(0, 1), 255); // the white background
}

void TestColorMap::aThousandEditsStartOneJob()
{
    GreyCells cells;
    showMap(&cells.plot, cells.map);
    const auto before = cells.map->pipeline().currentGeneration();
    QSignalSpy landed(&cells.map->pipeline(), &QCPColormapPipeline::finished);
    for (int i = 0; i < 1000; ++i)
        cells.map->data()->setCell(QCP::CellIndex { i % 3, i / 3 % 3 }, i / 1000.0);
    QCOMPARE(cells.map->pipeline().currentGeneration(), before);
    cells.plot.replot();
    QCOMPARE(cells.map->pipeline().currentGeneration(), before + 1);
    QVERIFY(isIdle(cells.map));
    cells.plot.replot();
    QCOMPARE(cells.map->pipeline().currentGeneration(), before + 1);
    QCOMPARE(landed.count(), 1);
}

void TestColorMap::rescaleRightAfterAnEditFitsIt()
{
    GreyCells cells;
    showMap(&cells.plot, cells.map);
    cells.map->data()->setCell(QCP::CellIndex { 0, 0 }, 9.0);
    cells.map->rescaleDataRange();
    QCOMPARE(cells.map->dataRange(), QCPRange(0, 9));

    cells.map->data()->setRange(QCP::Extent { QCPRange(100, 200), QCPRange(-4, 4) });
    cells.plot.rescaleAxes();
    QCOMPARE(cells.nine.keyAxis->range(), QCPRange(100, 200));
    QCOMPARE(cells.nine.valueAxis->range(), QCPRange(-4, 4));
}

// The values on screen are of the data before: they are no fit for the new ones.
void TestColorMap::rescaleRightAfterNewArraysFitsThem()
{
    NineCells cells(QCPScale::linear());
    showMap(&cells.plot, cells.map);
    const std::vector<double> centres { 10, 20, 30 };
    cells.map->setData(centres, centres, std::vector<double> { 5, 6, 7, 5, 6, 7, 5, 6, 7 });
    cells.map->rescaleDataRange();
    QCOMPARE(cells.map->dataRange(), QCPRange(5, 7));
}

void TestColorMap::arraysReplaceCellsAndBack()
{
    GreyCells cells;
    cells.map->data()->fill(1.0);
    QCOMPARE(cells.grey(1, 1), 255);

    const std::vector<double> centres { 10, 20, 30 };
    cells.map->setData(centres, centres, std::vector<double>(9, 0.0));
    QVERIFY(cells.map->data().isEmpty());
    QCOMPARE(cells.grey(1, 1), 0);

    cells.map->data()->setSize(QCP::GridSize { 3, 3 });
    cells.map->data()->setRange(QCP::Extent { QCPRange(10, 30), QCPRange(10, 30) });
    cells.map->data()->fill(1.0);
    QCOMPARE(cells.grey(1, 1), 255);
}

void TestColorMap::arraysDropEditsNotHandedOver()
{
    GreyCells cells;
    cells.map->data()->fill(1.0);
    const std::vector<double> centres { 10, 20, 30 };
    cells.map->setData(centres, centres, std::vector<double>(9, 0.0));
    cells.plot.replot();
    QCOMPARE(cells.grey(1, 1), 0);
    QCOMPARE(cells.map->dataSource().zAt(1, 1), 0.0);
}

void TestColorMap::aRangeWithoutCellsKeepsTheArrays()
{
    NineCells cells(QCPScale::linear());
    cells.map->data()->setRange(QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) });
    QVERIFY(cells.isDrawn(1, 1));
    QCOMPARE(keyRangeOf(cells.map), QCPRange(10, 30));
}

void TestColorMap::anEmptyGridClearsTheMap()
{
    const QCPColorMapData none(QCP::GridSize { 0, 0 }, QCP::Extent { QCPRange(), QCPRange() });
    NineCells arrays(QCPScale::linear());
    arrays.map->setData(none);
    QVERIFY(!arrays.isDrawn(1, 1));

    GreyCells cells;
    QCOMPARE(cells.grey(1, 1), 0);
    cells.map->data()->setSize(QCP::GridSize { 0, 0 });
    QCOMPARE(cells.grey(1, 1), 255);
    QVERIFY(!keyRangeOf(cells.map));
    QTRY_VERIFY(!cells.map->busy());
}

void TestColorMap::aMapRemovedWithEditsPending()
{
    GreyCells cells;
    showMap(&cells.plot, cells.map);
    cells.map->data()->setCell(QCP::CellIndex { 1, 1 }, 1.0);
    cells.plot.removePlottable(QCPHandle<QCPPlottable>(cells.map));
    cells.plot.replot();
    QTest::qWait(1);
    QCOMPARE(cells.plot.plottableCount(), 0);
}

void TestColorMap::aTakenMapKeepsItsEdits()
{
    GreyCells cells;
    cells.map->data()->setCell(QCP::CellIndex { 1, 1 }, 0.5);
    auto taken = cells.plot.take(qcp::makeHandle<QCPHandle<QCPColorMap>>(cells.map));
    taken->data()->setCell(QCP::CellIndex { 1, 1 }, 0.75);
    mPlot->resize(400, 400);
    auto map = mPlot->add(std::move(taken));
    QVERIFY(map);
    showMap(mPlot, map.get());
    QCOMPARE(map->pipeline().result()->dataBounds().upper, 0.75);
}

void TestColorMap::aHandOverAnnouncesItsDataOnce()
{
    GreyCells cells;
    showMap(&cells.plot, cells.map);
    QSignalSpy committed(cells.map, &QCPPlottable::dataCommitted);
    cells.map->data()->setCell(QCP::CellIndex { 1, 1 }, 1.0);
    cells.map->data()->setCell(QCP::CellIndex { 2, 1 }, 1.0);
    showMap(&cells.plot, cells.map);
    QCOMPARE(committed.count(), 1);
    cells.nine.look(0, 2, 0, 2); // a zoom shows the same data
    showMap(&cells.plot, cells.map);
    QCOMPARE(committed.count(), 1);
}

void TestColorMap::editsDuringAJobAreShownToo()
{
    GreyCells cells;
    cells.map->data()->setSize(QCP::GridSize { 400, 400 });
    for (int frame = 1; frame <= 20; ++frame)
    {
        // The job of the frame before may be reading the cells that this one writes.
        for (int i = 0; i < 400; ++i)
            cells.map->data()->setCell(QCP::CellIndex { i, i }, frame);
        cells.plot.replot();
    }
    QVERIFY(isIdle(cells.map));
    QCOMPARE(cells.map->pipeline().result()->dataBounds().upper, 20.0);
}

void TestColorMap::aKeyRangeBesideTheDataHasNoValueRange()
{
    NineCells cells(QCPScale::linear());
    QVERIFY(!valueRangeOf(cells.map, QCPRange(40, 50)));
    QCOMPARE(valueRangeOf(cells.map, QCPRange(12, 13)), QCPRange(10, 30));
    QVERIFY(valueRangeOf(cells.map, QCPRange(32, 50))); // the outer half cell is drawn there
}

void TestColorMap::aLoneCellFitsItsWholeRange()
{
    mColorMap->data()->setSize(QCP::GridSize { 1, 1 });
    mColorMap->data()->setRange(QCP::Extent { QCPRange(2, 6), QCPRange(-1, 1) });
    mColorMap->data()->setCell(QCP::CellIndex { 0, 0 }, 3.0);
    mPlot->rescaleAxes();
    QCOMPARE(mPlot->xAxis->range(), QCPRange(2, 6));
    QCOMPARE(mPlot->yAxis->range(), QCPRange(-1, 1));
}

void TestColorMap::arrayCellEdgesPlaceUnevenCells()
{
    mPlot->resize(400, 400);
    mPlot->axisRect()->setAutoMargins(QCP::msNone);
    mPlot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
    for (QCPAxis* axis : { mPlot->xAxis, mPlot->yAxis })
    {
        axis->setVisible(false);
        axis->grid()->setVisible(false);
    }
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 5);
    mColorMap->setData(std::vector<double> { 0, 1, 10 }, std::vector<double> { 0, 2, 5 },
                       std::vector<double> { 0, 0, 1, 1 });
    mColorMap->setColorScale(nullptr);
    mColorMap->setGradient(QCPColorGradient::gpGrayscale);
    mColorMap->setDataRange(QCPRange(0, 1));
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 400) }).toImage();
    const auto pixelAt = [&](double key, double value)
    {
        return image.pixelColor(qRound(mPlot->xAxis->coordToPixel(key)),
                                qRound(mPlot->yAxis->coordToPixel(value)));
    };
    QVERIFY(pixelAt(0.5, 1).red() < 60);
    QVERIFY(pixelAt(4, 1).red() > 190);
    QVERIFY(pixelAt(1.2, 1).red() > 190); // nearer to the centre of the first cell, but past its edge

    mColorMap->setData(std::vector<double> { 0, 10 }, std::vector<double> { 0, 2, 5 }, std::vector<double> { 0, 1 });
    const QImage column = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 400) }).toImage();
    const auto grey = [&](double key, double value)
    {
        return column.pixelColor(qRound(mPlot->xAxis->coordToPixel(key)),
                                 qRound(mPlot->yAxis->coordToPixel(value))).red();
    };
    QVERIFY(grey(1, 1.8) < 60);
    QVERIFY(grey(9, 2.1) > 190); // one column, as wide as its edges say
}

void TestColorMap::everyColourMapIsListedByItsScale()
{
    auto cells = mPlot->add<QCPColorMap>();
    auto arrays = mPlot->axisRect()->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                                              std::vector<double>(4, 1.0));
    const auto maps = mPlot->axisRect()->colorScale()->colorMaps();
    QCOMPARE(maps.size(), 3); // with the one of init()
    QCOMPARE(maps[1].get(), cells.get());
    QCOMPARE(maps[2].get(), arrays.get());
}

void TestColorMap::aMapGoesUnderTheLinesAddedBeforeIt()
{
  // The Dual Y-Axis demo: a graph added first, then a map on the same axis rect. The map takes the
  // "maps" layer, below "main", so the line is not covered.
  QCustomPlot plot;
  QCPGraph *graph = plot.add<QCPGraph>().get();
  QCPColorMap *map = plot.add<QCPColorMap>().get();
  QCPHistogram2D *histogram = plot.add<QCPHistogram2D>().get();
  QCPHexbin *hexbin = plot.add<QCPHexbin>().get();
  QCOMPARE(graph->layer()->name(), QStringLiteral("main"));
  QCOMPARE(map->layer()->name(), QStringLiteral("maps"));
  QCOMPARE(histogram->layer()->name(), QStringLiteral("maps"));
  QCOMPARE(hexbin->layer()->name(), QStringLiteral("maps"));
  // A polar colour map too, in a polar area.
  QCustomPlot polar;
  polar.plotLayout()->clear();
  auto *area = new QCPPolarArea(&polar);
  QVERIFY(polar.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
  QCOMPARE(area->add<QCPPolarColorMap>()->layer()->name(), QStringLiteral("maps"));
  QVERIFY(map->layer()->index() < graph->layer()->index());
  // Buffered, so a pan shifts the map's texture.
  QCOMPARE(map->layer()->mode(), QCPLayer::lmBuffered);
}

void TestColorMap::aMapFollowsACurrentLayerTheUserChose()
{
  QCustomPlot plot;
  plot.addLayer(QStringLiteral("mine"));
  plot.setCurrentLayer(QStringLiteral("mine"));
  QCOMPARE(plot.add<QCPColorMap>()->layer()->name(), QStringLiteral("mine"));
  // A plot without the "maps" layer puts the map on the current layer.
  plot.setCurrentLayer(QStringLiteral("main"));
  plot.removeLayer(plot.layer(QStringLiteral("maps")));
  QCOMPARE(plot.add<QCPColorMap>()->layer()->name(), QStringLiteral("main"));
}

// The grid of an axis rect added later stayed on "main", so it was drawn over the colour maps, which
// are on "maps" below it.
void TestColorMap::theGridOfALaterAxisRectGoesUnderItsMap()
{
  auto later = mPlot->add<QCPAxisRect>(0, 1);
  const auto map = later->add<QCPColorMap>();
  const auto extra = mPlot->axisRect()->addAxis(QCPAxis::atLeft);
  for (const QCPAxis* axis : { later->axis(QCPAxis::atBottom).get(), later->axis(QCPAxis::atLeft).get(), extra.get() })
  {
    QCOMPARE(axis->grid()->layer()->name(), QStringLiteral("grid"));
    QVERIFY(axis->grid()->layer()->index() < map->layer()->index());
  }
  mPlot->addLayer(QStringLiteral("own"));
  mPlot->setCurrentLayer(QStringLiteral("own"));
  QCOMPARE(mPlot->axisRect()->addAxis(QCPAxis::atLeft)->grid()->layer()->name(), QStringLiteral("own"));
}

void TestColorMap::theImageReachesBeyondTheView_data()
{
  QTest::addColumn<QCPScale>("scale");
  QTest::newRow("linear") << QCPScale::linear();
  QTest::newRow("log") << QCPScale::log();
}

// A pan shows the last image, shifted, until the next one is made: it must not end at the old view.
void TestColorMap::theImageReachesBeyondTheView()
{
  QFETCH(QCPScale, scale);
  QCustomPlot plot;
  plot.resize(400, 300);
  std::vector<double> x, y, z(200 * 200, 1.0);
  for (int i = 1; i <= 200; ++i)
  {
    x.push_back(i);
    y.push_back(i);
  }
  plot.xAxis->setScale(scale);
  plot.xAxis->setRange(50, 100);
  plot.yAxis->setRange(50, 100);
  const auto map = plot.axisRect()->colorMap(x, y, z);
  plot.replot();
  QVERIFY(QTest::qWaitFor([&] { return map->pipeline().result() && !map->pipeline().isBusy(); }));
  const QCPRange keys = map->pipeline().result()->keyRange(), values = map->pipeline().result()->valueRange();
  QVERIFY2(keys.lower < 45 && keys.upper > 108, qPrintable(QStringLiteral("%1 %2").arg(keys.lower).arg(keys.upper)));
  QVERIFY2(values.lower < 40 && values.upper > 110, qPrintable(QStringLiteral("%1 %2").arg(values.lower).arg(values.upper)));
}
