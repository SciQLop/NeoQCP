#include <QPainterPath>
#include "test-colormap.h"
#include <QMainWindow>
#include <painting/colormap-rhi-layer.h>
#include <painting/contour-extractor.h>
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed
#include <limits>
#include <cmath>
#include <algorithm>
#include <plottables/plottable-histogram2d.h>

void TestColorMap::init()
{
  mPlot = new QCustomPlot(0);
  mColorMap = new QCPColorMap(mPlot->xAxis, mPlot->yAxis);
}

void TestColorMap::QCPColorScale_rescaleDataRange()
{
  QCPColorScale *scale = new QCPColorScale(mPlot);
  mPlot->plotLayout()->addElement(0, 1, scale);
  
  QCPColorMap *map1 = new QCPColorMap(mPlot->xAxis, mPlot->yAxis);
  QCPColorMap *map2 = new QCPColorMap(mPlot->xAxis, mPlot->yAxis);
  map1->setColorScale(scale);
  map2->setColorScale(scale);
  map1->data()->setSize(2, 2);
  map2->data()->setSize(2, 2);
  
  // normal values:
  map1->data()->setCell(0, 0, 1);
  map1->data()->setCell(1, 0, 2);
  map1->data()->setCell(0, 1, 3);
  map1->data()->setCell(1, 1, 4);
  map1->data()->recalculateDataBounds();
  map2->data()->setCell(0, 0, 6);
  map2->data()->setCell(1, 0, 7);
  map2->data()->setCell(0, 1, 8);
  map2->data()->setCell(1, 1, 9);
  map2->data()->recalculateDataBounds();
  scale->rescaleDataRange(true);
  QCOMPARE(map1->dataRange().lower, 1.0);
  QCOMPARE(map1->dataRange().upper, 9.0);
  QCOMPARE(map2->dataRange().lower, 1.0);
  QCOMPARE(map2->dataRange().upper, 9.0);
  QCOMPARE(scale->dataRange().lower, 1.0);
  QCOMPARE(scale->dataRange().upper, 9.0);
  
  // one singular:
  map1->data()->setCell(0, 0, 2);
  map1->data()->setCell(1, 0, 2);
  map1->data()->setCell(0, 1, 2);
  map1->data()->setCell(1, 1, 2);
  map1->data()->recalculateDataBounds();
  map2->data()->setCell(0, 0, 6);
  map2->data()->setCell(1, 0, 7);
  map2->data()->setCell(0, 1, 8);
  map2->data()->setCell(1, 1, 9);
  map2->data()->recalculateDataBounds();
  scale->rescaleDataRange(true);
  QCOMPARE(map1->dataRange().lower, 2.0);
  QCOMPARE(map1->dataRange().upper, 9.0);
  QCOMPARE(map2->dataRange().lower, 2.0);
  QCOMPARE(map2->dataRange().upper, 9.0);
  QCOMPARE(scale->dataRange().lower, 2.0);
  QCOMPARE(scale->dataRange().upper, 9.0);
  
  // both singular:
  map1->data()->setCell(0, 0, 1);
  map1->data()->setCell(1, 0, 1);
  map1->data()->setCell(0, 1, 1);
  map1->data()->setCell(1, 1, 1);
  map1->data()->recalculateDataBounds();
  map2->data()->setCell(0, 0, 6);
  map2->data()->setCell(1, 0, 6);
  map2->data()->setCell(0, 1, 6);
  map2->data()->setCell(1, 1, 6);
  map2->data()->recalculateDataBounds();
  scale->rescaleDataRange(true);
  QCOMPARE(map1->dataRange().lower, 1.0);
  QCOMPARE(map1->dataRange().upper, 6.0);
  QCOMPARE(map2->dataRange().lower, 1.0);
  QCOMPARE(map2->dataRange().upper, 6.0);
  QCOMPARE(scale->dataRange().lower, 1.0);
  QCOMPARE(scale->dataRange().upper, 6.0);
  
  // both singular at same value (range should center on value):
  scale->setDataRange(QCPRange(0, 1));
  map1->data()->setCell(0, 0, 3);
  map1->data()->setCell(1, 0, 3);
  map1->data()->setCell(0, 1, 3);
  map1->data()->setCell(1, 1, 3);
  map1->data()->recalculateDataBounds();
  map2->data()->setCell(0, 0, 3);
  map2->data()->setCell(1, 0, 3);
  map2->data()->setCell(0, 1, 3);
  map2->data()->setCell(1, 1, 3);
  map2->data()->recalculateDataBounds();
  scale->rescaleDataRange(true);
  QCOMPARE(map1->dataRange().lower, 2.5);
  QCOMPARE(map1->dataRange().upper, 3.5);
  QCOMPARE(map2->dataRange().lower, 2.5);
  QCOMPARE(map2->dataRange().upper, 3.5);
  QCOMPARE(scale->dataRange().lower, 2.5);
  QCOMPARE(scale->dataRange().upper, 3.5);
}

void TestColorMap::QCPColorMapData_fillSetsExactValue()
{
  QCPColorMapData data(2, 2, QCPRange(0, 1), QCPRange(0, 1));
  data.fill(3.5);
  QCOMPARE(data.cell(0, 0), 3.5);
  QCOMPARE(data.cell(1, 0), 3.5);
  QCOMPARE(data.cell(0, 1), 3.5);
  QCOMPARE(data.cell(1, 1), 3.5);
}

void TestColorMap::QCPColorMapData_constructorZeroInitializes()
{
  QCPColorMapData data(3, 2, QCPRange(0, 1), QCPRange(0, 1));
  for (int key = 0; key < 3; ++key)
    for (int value = 0; value < 2; ++value)
      QCOMPARE(data.cell(key, value), 0.0);
}

void TestColorMap::QCPColorMapData_fillIsSafeOnEmptyMap()
{
  // clear()/setSize(0,0) is the one reachable path where mData is null;
  // this can't force the bad_alloc branch (unsafe/nondeterministic to
  // simulate a real allocation failure), but it exercises the same
  // null-guard fill() now needs.
  QCPColorMapData data(2, 2, QCPRange(0, 1), QCPRange(0, 1));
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
  QCPColorMapData data(1, 3, QCPRange(0, 10), QCPRange(0, 1));
  double key = -1, value = -1;
  data.cellToCoord(0, 1, &key, &value);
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
  auto* p = new Iconed(plot->xAxis, plot->yAxis);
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

void TestColorMap::QCPColorMap2_legendIconShowsTheGradient()
{
  checkGrayscaleLegendIcon<QCPColorMap2>(mPlot);
}

void TestColorMap::QCPHistogram2D_legendIconShowsTheGradient()
{
  checkGrayscaleLegendIcon<QCPHistogram2D>(mPlot);
}

void TestColorMap::QCPColorMap2_selectTestHitSetsDetails()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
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
  QCOMPARE(result, mPlot->selectionTolerance() * 0.99);
  QVERIFY(details.canConvert<QCPDataSelection>());
  QCOMPARE(details.value<QCPDataSelection>(), QCPDataSelection(QCPDataRange(0, 1)));
}

void TestColorMap::QCPColorMap2_selectTestMissReturnsNegativeOne()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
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

void TestColorMap::QCPColorMap2_contourSettersScheduleReplot()
{
  // One shared colormap for all three setters below: each spins up a real
  // background resample job (setData -> onDataChanged submits it regardless
  // of any synchronous bake), so settling once here -- instead of once per
  // setter in three separate fixtures -- keeps this test from dumping extra
  // worker-thread/RHI cold-start load on whatever test class runs next.
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  std::vector<double> x = {0, 1, 2, 3, 4};
  std::vector<double> y = {0, 1, 2, 3, 4};
  std::vector<double> z(25, 1.0);
  cm->setData(x, y, z);
  cm->setAutoContourLevels(3);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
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

void TestColorMap::QCPColorMapRhiLayer_setImageSkipsRedundantUpload()
{
  // draw() calls setImage() on every replot, even when the resample result
  // hasn't changed (e.g. interactive zoom while the pipeline is still
  // computing). Re-uploading an unchanged staging image wastes a full
  // texture upload (up to ~4x the axis rect per dimension) every such call.
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot))
    QSKIP("window not exposed in this environment");
  QCoreApplication::processEvents();
  QRhi* rhi = mPlot->rhi();
  if (!rhi)
    QSKIP("no QRhi available in this environment");

  auto* ubo = rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 32);
  QVERIFY(ubo->create());

  QCPColormapRhiLayer layer(rhi);
  QImage img(64, 64, QImage::Format_RGBA8888);
  img.fill(Qt::red);

  layer.setImage(img);
  QVERIFY(layer.textureUploadPending());

  auto* batch = rhi->nextResourceUpdateBatch();
  layer.uploadResources(batch, QSize(400, 300), 1.0f, rhi->isYUpInNDC(), ubo);
  batch->release();
  QVERIFY(!layer.textureUploadPending());

  // Re-submitting the exact same (unchanged) staging image must not
  // schedule another upload.
  layer.setImage(img);
  QVERIFY(!layer.textureUploadPending());

  // A genuinely new image must still be uploaded.
  QImage img2(64, 64, QImage::Format_RGBA8888);
  img2.fill(Qt::blue);
  layer.setImage(img2);
  QVERIFY(layer.textureUploadPending());

  delete ubo;
}

void TestColorMap::QCPColorMapRhiLayer_oversizedImageDoesNotAbort()
{
  // Production crash (SciQLop, real Metal on macOS): a colormap wide/tall enough
  // in physical pixels -- the resample clamp in QCPColorMap2::installResampleTransform
  // allows up to plotWidthPx*4 (itself capped at only 32768, already above Metal's
  // 16384 max 2D texture dimension) -- produced a staging image whose size exceeded
  // the RHI backend's max texture size. ensureTexture() handed that QSize straight to
  // QRhi::newTexture(), and on Metal an invalid descriptor aborts the whole process
  // inside the platform's own validation layer instead of QRhiTexture::create()
  // returning false the way the rest of ensureTexture() assumes.
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot))
    QSKIP("window not exposed in this environment");
  QCoreApplication::processEvents();
  QRhi* rhi = mPlot->rhi();
  if (!rhi)
    QSKIP("no QRhi available in this environment");

  const int maxSize = rhi->resourceLimit(QRhi::TextureSizeMax);
  QVERIFY(maxSize > 0);

  auto* ubo = rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 32);
  QVERIFY(ubo->create());

  QCPColormapRhiLayer layer(rhi);
  QImage img(maxSize + 8, 2, QImage::Format_RGBA8888);
  img.fill(Qt::red);
  layer.setImage(img);

  auto* batch = rhi->nextResourceUpdateBatch();
  layer.uploadResources(batch, QSize(400, 300), 1.0f, rhi->isYUpInNDC(), ubo);
  batch->release();

  // The whole point: reaching this line without the process aborting IS the pass.
  QVERIFY(true);

  delete ubo;
}

void TestColorMap::QCPColorMap2_hidesStaleQuadWhenPannedPastData()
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

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  std::vector<double> x = {0, 1, 2, 3, 4};
  std::vector<double> y = {0, 1, 2, 3, 4};
  std::vector<double> z(25, 1.0);
  cm->setData(x, y, z);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
  QTest::qWait(50); // flush the trailing queued replot from the pipeline settling
  mPlot->replot();
  QCoreApplication::processEvents();

  QVERIFY2(cm->rhiLayer() && cm->rhiLayer()->hasContent(),
           "sanity: a real resample should have produced GPU quad content");

  // Pan to a same-size range (pure pan, not a zoom) sharing no overlap with
  // the data at all, then replot immediately -- before any fresh (empty,
  // out-of-data) resample has a chance to land. This is the window a slow
  // remote data source leaves stale content sitting in during production.
  mPlot->xAxis->setRange(1000, 1004);
  mPlot->replot();

  QVERIFY2(!cm->rhiLayer()->hasContent(),
           "stale, non-overlapping GPU quad content must be hidden, not left frozen on screen");
}

namespace
{
std::vector<double> evenly(double from, double to, int n)
{
  std::vector<double> places(n);
  for (int i = 0; i < n; ++i)
    places[i] = from + (to - from) * i / (n - 1);
  return places;
}
}

// More cells than pixels are joined: the lines must stay on the places of the samples.
void TestColorMap::QCPContourExtractor_joinedCellsKeepTheirPlaces()
{
  constexpr int n = 899;
  const auto source = std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>>>(
      evenly(0, n - 1, n), evenly(0, 1, 2), [] {
        std::vector<double> z;
        for (int i = 0; i < n; ++i)
          z.insert(z.end(), 2, double(i));
        return z;
      }());
  QCPContourExtractor::View view = QCPContourExtractor::wholeView(*source);
  view.columns.step = 4;
  const auto lines = QCPContourExtractor::extract(*source, { 450.0, 895.0 }, view);
  QCOMPARE(lines.size(), std::size_t(2));
  for (const auto& line : lines)
    for (const QPointF& point : line.points)
      QVERIFY2(qAbs(point.x() - line.level) < 1e-9, qPrintable(QString("%1 is at %2").arg(line.level).arg(point.x())));
}

void TestColorMap::QCPColorMapData_recalculateDataBoundsSkipsInfinite()
{
  QCPColorMapData data(2, 2, QCPRange(0, 1), QCPRange(0, 1));
  data.setCell(0, 0, 1.0);
  data.setCell(1, 0, 2.0);
  data.setCell(0, 1, 3.0);
  data.setCell(1, 1, 4.0);
  // Infinities are stored but must not poison the cached bounds (which feed
  // auto contour levels and the color mapping).
  data.setCell(1, 1, std::numeric_limits<double>::infinity());
  QCOMPARE(data.cell(1, 1), std::numeric_limits<double>::infinity());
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

void settleColorMap(QCustomPlot* plot, QCPColorMap2* cm)
{
  plot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
  QTest::qWait(50); // flush the trailing queued replot from the pipeline settling
  QTRY_VERIFY_WITH_TIMEOUT(!cm->visuallyBusy(), 5000); // a busy map is drawn faded
  plot->replot();
}

int countRedPixels(const QImage& img)
{
  int red = 0;
  for (int py = 0; py < img.height(); ++py)
  {
    const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(py));
    for (int px = 0; px < img.width(); ++px)
      if (qRed(row[px]) > 200 && qGreen(row[px]) < 100 && qBlue(row[px]) < 100)
        ++red;
  }
  return red;
}
} // namespace

namespace
{
//! A map of \a z(x, y) over samples at \a x and \a y, with red contours two pixels wide.
template <typename Z>
QCPColorMap2* redContourMap(QCustomPlot* plot, std::vector<double> x, std::vector<double> y, Z z,
                            const QVector<double>& levels)
{
  std::vector<double> cells;
  for (const double key : x)
    for (const double value : y)
      cells.push_back(z(key, value));
  auto* cm = new QCPColorMap2(plot->xAxis, plot->yAxis);
  QCPColorGradient gray(QCPColorGradient::gpGrayscale);
  gray.setNanHandling(QCPColorGradient::nhTransparent);
  cm->setGradient(gray);
  cm->setContourPen(QPen(Qt::red, 2));
  cm->setContourLevels(levels);
  cm->setData(std::move(x), std::move(y), std::move(cells));
  return cm;
}

bool isRed(QColor c)
{
  return c.red() > 200 && c.green() < 90 && c.blue() < 90;
}

//! The middle of the red pixels of a row between two columns; -1 for none.
double redColumn(const QImage& img, int row, int from, int to)
{
  double sum = 0;
  int count = 0;
  for (int px = from; px < to; ++px)
    if (isRed(img.pixelColor(px, row)))
    {
      sum += px + 0.5;
      ++count;
    }
  return count ? sum / count : -1;
}

double redColumn(QCustomPlot* plot, const QImage& img, double value)
{
  const QRect area = plot->axisRect()->rect();
  return redColumn(img, qRound(plot->yAxis->coordToPixel(value)), area.left(), area.right());
}

double exportedRedColumn(QCustomPlot* plot, double value)
{
  const QImage img = plot->toPixmap().toImage(); // first: a hidden plot gets its size here
  return redColumn(plot, img, value);
}

void showRange(QCustomPlot* plot, const QCPRange& keys, const QCPRange& values)
{
  plot->resize(400, 300);
  plot->xAxis->setRange(keys);
  plot->yAxis->setRange(values);
}

// What contourpy gives for these samples and levels is the reference: a straight line between two
// samples crosses the level where their values say so, not where the coloured blocks meet.
#define COMPARE_PIXELS(actual, expected, tolerance) \
  do \
  { \
    const double at = (actual); /* first: an export may give the axes their pixels */ \
    const double wanted = (expected); \
    QVERIFY2(qAbs(at - wanted) <= (tolerance), \
             qPrintable(QString("at pixel %1, expected %2").arg(at).arg(wanted))); \
  } while (false)
} // namespace

void TestColorMap::QCPColorMap2_contourMirrorsReversedAxis()
{
  // setRangeReversed() emits no signal: this replot reaches draw() with the lines already made.
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(0, 4, 5), evenly(0, 4, 5), [](double x, double) { return x; }, { 1.0 });
  settleColorMap(mPlot, cm);
  const QImage img = mPlot->toPixmap().toImage(); // a hidden plot gets its size here
  const double plain = mPlot->xAxis->coordToPixel(1.0);
  COMPARE_PIXELS(redColumn(mPlot, img, 2.2), plain, 1.5);
  mPlot->xAxis->setRangeReversed(true);
  mPlot->replot();
  QVERIFY(qAbs(mPlot->xAxis->coordToPixel(1.0) - plain) > 50);
  COMPARE_PIXELS(exportedRedColumn(mPlot, 2.2), mPlot->xAxis->coordToPixel(1.0), 1.5);
}

void TestColorMap::QCPColorMap2_contourExportDrawsFallback()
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

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 2));
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
  QTest::qWait(50);

  const QPixmap pm = mPlot->toPixmap();
  QVERIFY(!pm.isNull());
  const int red = countRedPixels(pm.toImage());
  QVERIFY2(red > 50, qPrintable(QString("export must draw contour lines, red pixels=%1").arg(red)));
}

// On a log value axis the grid rows are log-spaced: an export line or a label placed as if they
// were evenly spaced lands far from where the colour changes.
void TestColorMap::QCPColorMap2_contourExportFollowsALogValueAxis()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setScaleType(QCPAxis::stLogarithmic);
  mPlot->yAxis->setRange(1, 1000);
  const int ny = 31;
  std::vector<double> x = {0, 1, 2, 3, 4}, y(ny), z(5 * ny);
  for (int vi = 0; vi < ny; ++vi)
    y[vi] = std::pow(10.0, 3.0 * vi / (ny - 1));
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < ny; ++vi)
      z[ki * ny + vi] = std::log10(y[vi]); // horizontal contours at y = 10^level
  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0, 2.0});
  cm->setContourPen(QPen(Qt::red, 2));
  cm->setContourLabelEnabled(true);
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);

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

// Auto levels change with the colour scale type; the labels must not keep the old ones.
// A reversed axis flips the image; the export must show each value at its own coordinate,
// exactly like the GPU quad does.
void TestColorMap::QCPColorMap2_exportDrawsTheImageOnAReversedAxis()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->xAxis->setRangeReversed(true);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25);
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = ki; // dark at x = 0, bright at x = 4
  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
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

void TestColorMap::QCPColorMap2_contourLabelsFollowAColourScaleToggle()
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
  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setAutoContourLevels(3);
  cm->setContourLabelEnabled(true);
  mPlot->toPixmap();
  cm->setDataScaleType(QCPAxis::stLogarithmic);
  settleColorMap(mPlot, cm);
  mPlot->toPixmap();

  const QVector<double> levels = cm->lastContourLevels();
  QVERIFY(!cm->lastContourLabels().isEmpty());
  for (const auto& label : cm->lastContourLabels())
    QVERIFY2(levels.contains(label.level),
             qPrintable(QString("label level %1 is not a current level").arg(label.level)));
}

void TestColorMap::QCPColorMap2_contourDegenerateDataClearsLines()
{
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 0.0);
  // NOTE: source Z layout is x-outer: z[xIndex * ySize + yIndex].
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = double(ki); // z = x -> vertical contours

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0, 2.0, 3.0});
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
  QTest::qWait(50);
  mPlot->replot();
  QVERIFY2(cm->lastContourLineCount() > 0, "sanity: levels must produce contour lines");

  // Constant data has degenerate bounds (lower == upper): the rebuild must
  // clear the previously built lines instead of leaving them stale.
  cm->setData(x, y, std::vector<double>(25, 1.0));
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
  QTest::qWait(50);
  mPlot->replot();
  QVERIFY2(cm->lastContourLineCount() == 0, "degenerate data must clear stale contour lines");
  QVERIFY2(cm->lastContourLevels().isEmpty(), "degenerate data must clear resolved levels");
}

void TestColorMap::QCPColorMap2_autoContourLevelsGeometricInLogScale()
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

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setDataScaleType(QCPAxis::stLogarithmic);
  cm->setAutoContourLevels(3);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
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

void TestColorMap::QCPColorMap2_contourExportAfterRhiDraw()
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

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 2));
  settleColorMap(mPlot, cm);
  QCoreApplication::processEvents();
  QVERIFY2(cm->rhiLayer() && cm->rhiLayer()->hasContent(),
           "sanity: on-screen RHI draw must have produced GPU content");

  const QPixmap pm = mPlot->toPixmap();
  QVERIFY(!pm.isNull());
  const int red = countRedPixels(pm.toImage());
  QVERIFY2(red > 50,
           qPrintable(QString("export after RHI draw must draw contour lines, red pixels=%1").arg(red)));
}

void TestColorMap::QCPColorMap2_contourExportCachesFallback()
{
  // Repeated exports of one frame must reuse the cached fallback segments,
  // not re-march the full grid on every paint pass.
  mPlot->resize(400, 300);
  mPlot->xAxis->setRange(0, 4);
  mPlot->yAxis->setRange(0, 4);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 0.0);
  // NOTE: source Z layout is x-outer: z[xIndex * ySize + yIndex].
  for (int ki = 0; ki < 5; ++ki)
    for (int vi = 0; vi < 5; ++vi)
      z[ki * 5 + vi] = double(ki); // z = x -> vertical contours

  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 2));
  // Settle to true quiescence: setData/replot can leave several chained
  // pipeline jobs (each finished() bumps the contour data generation), so
  // repeat until a full settle round neither builds nor leaves work behind.
  // Otherwise a trailing job could land mid-export and legitimately rebuild.
  for (int i = 0; i < 20; ++i)
  {
    const uint64_t roundBefore = cm->fallbackBuildCount();
    settleColorMap(mPlot, cm);
    QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
    if (cm->fallbackBuildCount() == roundBefore)
      break;
  }
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);

  const QImage img1 = mPlot->toPixmap().toImage();
  const uint64_t buildsBefore = cm->fallbackBuildCount();
  const QImage img2 = mPlot->toPixmap().toImage();
  QCOMPARE(cm->fallbackBuildCount(), buildsBefore);
  QVERIFY2(countRedPixels(img1) > 50, "export must draw contour lines");
  QVERIFY(img1 == img2);
}

void TestColorMap::QCPColorMap2_contourGoesThroughTheSamples()
{
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(0, 4, 5), evenly(0, 4, 5), [](double x, double) { return x; }, { 1.25 });
  settleColorMap(mPlot, cm);
  COMPARE_PIXELS(exportedRedColumn(mPlot, 2.2), mPlot->xAxis->coordToPixel(1.25), 1.5);

  // Zoomed in until a cell is as wide as the plot.
  mPlot->xAxis->setRange(1, 2);
  settleColorMap(mPlot, cm);
  COMPARE_PIXELS(exportedRedColumn(mPlot, 2.2), mPlot->xAxis->coordToPixel(1.25), 1.5);
}

void TestColorMap::QCPColorMap2_contourInterpolatesInTheSpaceOfALogAxis()
{
  mPlot->xAxis->setScaleType(QCPAxis::stLogarithmic);
  showRange(mPlot, { 1, 1e4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, { 1, 10, 100, 1e3, 1e4 }, evenly(0, 4, 5),
                           [](double x, double) { return std::log10(x); }, { 2.25 });
  settleColorMap(mPlot, cm);
  COMPARE_PIXELS(exportedRedColumn(mPlot, 2.2),
                 mPlot->xAxis->coordToPixel(std::pow(10, 2.25)), 1.5);
}

void TestColorMap::QCPColorMap2_contourDoesNotCrossADataGap()
{
  showRange(mPlot, { 0, 20 }, { 0, 4 });
  // Nothing was recorded between 4 and 15.
  auto* cm = redContourMap(mPlot, { 0, 1, 2, 3, 4, 15, 16, 17, 18, 19, 20 }, evenly(0, 4, 5),
                           [](double, double y) { return y; }, { 2.25 });
  settleColorMap(mPlot, cm);
  const QImage img = mPlot->toPixmap().toImage();
  const auto redBetween = [&](double from, double to)
  {
    int red = 0;
    const int row = qRound(mPlot->yAxis->coordToPixel(2.25));
    for (int px = qRound(mPlot->xAxis->coordToPixel(from)); px < mPlot->xAxis->coordToPixel(to); ++px)
      for (int dy = -2; dy <= 2; ++dy)
        red += isRed(img.pixelColor(px, row + dy));
    return red;
  };
  QVERIFY2(redBetween(1, 3) > 10, "the line is missing where there is data");
  QCOMPARE(redBetween(6, 13), 0);
}

void TestColorMap::QCPColorMap2_contourLineHasThePenWidthOnScreen()
{
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot) || (QCoreApplication::processEvents(), !mPlot->rhi()))
    QSKIP("no QRhi available in this environment");
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(0, 4, 5), evenly(0, 4, 5), [](double x, double) { return x; }, { 1.25 });
  cm->setContourPen(QPen(Qt::red, 6));
  settleColorMap(mPlot, cm);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  const QImage img = mPlot->grabFramebuffer();
  const double dpr = double(img.width()) / mPlot->width();
  const int row = qRound(mPlot->yAxis->coordToPixel(2.2) * dpr);
  int red = 0;
  for (int px = 0; px < img.width(); ++px)
    red += isRed(img.pixelColor(px, row));
  QVERIFY2(qAbs(red / dpr - 6) <= 1.5, qPrintable(QString("%1 red pixels for a pen of 6").arg(red / dpr)));
  COMPARE_PIXELS(redColumn(img, row, 0, img.width()) / dpr, mPlot->xAxis->coordToPixel(1.25), 1.5);
}

void TestColorMap::QCPColorMap2_contourIsInPlaceOnScreen_data()
{
  QTest::addColumn<bool>("isLog");
  QTest::addColumn<bool>("reversed");
  QTest::newRow("linear") << false << false;
  QTest::newRow("linear reversed") << false << true;
  QTest::newRow("log") << true << false;
  QTest::newRow("log reversed") << true << true;
}

void TestColorMap::QCPColorMap2_contourIsInPlaceOnScreen()
{
  QFETCH(bool, isLog);
  QFETCH(bool, reversed);
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot) || (QCoreApplication::processEvents(), !mPlot->rhi()))
    QSKIP("no QRhi available in this environment");
  const QCPRange range = isLog ? QCPRange(1, 1e4) : QCPRange(0, 4);
  showRange(mPlot, range, range);
  std::vector<double> places = evenly(0, 4, 5);
  for (QCPAxis* axis : { mPlot->xAxis, mPlot->yAxis })
  {
    axis->setScaleType(isLog ? QCPAxis::stLogarithmic : QCPAxis::stLinear);
    axis->setRangeReversed(reversed);
  }
  if (isLog)
    std::ranges::transform(places, places.begin(), [](double v) { return std::pow(10, v); });
  const auto place = [isLog](double v) { return isLog ? std::log10(v) : v; };
  // Not symmetric, so that a flipped or swapped axis moves the line: x + y / 4 = 1.75
  auto* cm = redContourMap(mPlot, places, places,
                           [=](double x, double y) { return place(x) + place(y) / 4; }, { 1.75 });
  cm->setContourPen(QPen(Qt::red, 3));
  settleColorMap(mPlot, cm);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  const QImage img = mPlot->grabFramebuffer();
  const double dpr = double(img.width()) / mPlot->width();
  const auto coord = [isLog](double v) { return isLog ? std::pow(10, v) : v; };
  for (const double y : { 0.6, 2.2, 3.4 })
  {
    const int row = qRound(mPlot->yAxis->coordToPixel(coord(y)) * dpr);
    COMPARE_PIXELS(redColumn(img, row, 0, img.width()) / dpr, mPlot->xAxis->coordToPixel(coord(1.75 - y / 4)), 1.5);
  }
}

void TestColorMap::contourOfJoinedCellsWithHugeValues()
{
  const std::vector<double> x = evenly(0, 4, 400), y = evenly(0, 4, 5);
  std::vector<double> z;
  for (const double key : x)
    z.insert(z.end(), y.size(), key * 4e307);
  const QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>> source(x, y, z);
  auto view = QCPContourExtractor::wholeView(source, false, false);
  view.columns.step = 8;
  const auto lines = QCPContourExtractor::extract(source, { 1e308 }, view, {});
  QCOMPARE(int(lines.size()), 1);
  QVERIFY(!lines.front().points.empty());
  for (const auto& point : lines.front().points)
    QVERIFY2(qAbs(point.x() - 2.5) < 0.02, qPrintable(QString::number(point.x())));
}

void TestColorMap::QCPColorMap2_contourDisappearsWithTheData()
{
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(0, 4, 5), evenly(0, 4, 5), [](double x, double) { return x; }, { 1.25 });
  settleColorMap(mPlot, cm);
  QVERIFY(countRedPixels(mPlot->toPixmap().toImage()) > 50);
  cm->setData(std::vector<double> {}, std::vector<double> {}, std::vector<double> {});
  settleColorMap(mPlot, cm);
  QCOMPARE(countRedPixels(mPlot->toPixmap().toImage()), 0);
  cm->setDataSource(std::shared_ptr<QCPAbstractDataSource2D> {});
  settleColorMap(mPlot, cm);
  QCOMPARE(countRedPixels(mPlot->toPixmap().toImage()), 0);
  QVERIFY2(!cm->busy(), "no data, nothing to wait for");
}

void TestColorMap::QCPColorMap2_autoContourLevelsStayDuringAPan()
{
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(0, 10, 41), evenly(0, 4, 5), [](double x, double) { return x; }, {});
  cm->setAutoContourLevels(4);
  settleColorMap(mPlot, cm);
  mPlot->toPixmap();
  const QVector<double> before = cm->lastContourLevels();
  QCOMPARE(before, (QVector<double> { 2, 4, 6, 8 }));
  mPlot->xAxis->setRange(3, 7);
  settleColorMap(mPlot, cm);
  mPlot->toPixmap();
  QCOMPARE(cm->lastContourLevels(), before);
}

void TestColorMap::QCPColorMap2_eachContourLineHasOneLabel()
{
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(0, 4, 41), evenly(0, 4, 41),
                           [](double x, double y) { return std::hypot(x - 2, y - 2); }, { 0.8, 1.4 });
  cm->setContourLabelEnabled(true);
  settleColorMap(mPlot, cm);
  mPlot->toPixmap();
  QVector<double> levels;
  for (const auto& label : cm->lastContourLabels())
  {
    levels << label.level;
    const double away = std::hypot(mPlot->xAxis->pixelToCoord(label.position.x()) - 2,
                                   mPlot->yAxis->pixelToCoord(label.position.y()) - 2);
    QVERIFY2(qAbs(away - label.level) < 0.05, qPrintable(QString("label %1 is at %2").arg(label.level).arg(away)));
  }
  std::ranges::sort(levels);
  QCOMPARE(levels, (QVector<double> { 0.8, 1.4 }));
}

void TestColorMap::QCPColorMap2_contourLabelsStayOnTheDataDuringAPan()
{
  mPlot->show();
  if (!QTest::qWaitForWindowExposed(mPlot) || (QCoreApplication::processEvents(), !mPlot->rhi()))
    QSKIP("no QRhi available in this environment");
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(-4, 8, 121), evenly(-4, 8, 121),
                           [](double x, double y) { return std::hypot(x - 2, y - 2); }, { 0.8, 1.2 });
  cm->setContourLabelEnabled(true);
  settleColorMap(mPlot, cm);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  mPlot->grabFramebuffer();
  const auto inData = [&]
  {
    QVector<QPointF> places;
    for (const auto& label : cm->lastContourLabels())
      places << QPointF(mPlot->xAxis->pixelToCoord(label.position.x()), mPlot->yAxis->pixelToCoord(label.position.y()));
    return places;
  };
  const auto before = inData();
  QCOMPARE(before.size(), 2);
  mPlot->xAxis->setRange(0.2, 4.2);
  settleColorMap(mPlot, cm);
  cm->layer()->markDirty();
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  QVERIFY2(!cm->rhiLayer()->overlayUploadPending(), "the same labels were drawn again");
  const auto after = inData();
  QCOMPARE(after.size(), before.size());
  for (int i = 0; i < after.size(); ++i)
    QVERIFY2(QLineF(before[i], after[i]).length() < 0.01, "a label moved on its line");
}

void TestColorMap::QCPColorMap2_shortNoisyContoursHaveNoLabel()
{
  showRange(mPlot, { 0, 1 }, { 0, 1 });
  auto* cm = redContourMap(mPlot, evenly(0, 1, 60), evenly(0, 1, 60),
                           [i = 0](double, double) mutable { return double((i++ * 7919) % 101 == 0); }, { 0.5 });
  cm->setContourLabelEnabled(true);
  settleColorMap(mPlot, cm);
  QVERIFY(countRedPixels(mPlot->toPixmap().toImage()) > 50);
  QCOMPARE(cm->lastContourLabels().size(), 0);
}

void TestColorMap::QCPColorMap2_coloursFollowALogKeyAxis()
{
  mPlot->xAxis->setScaleType(QCPAxis::stLogarithmic);
  showRange(mPlot, { 1, 1e4 }, { 0, 4 });
  // Dark below 100, bright from there on.
  std::vector<double> x;
  for (int i = 0; i <= 80; ++i)
    x.push_back(std::pow(10, i / 20.0));
  auto* cm = redContourMap(mPlot, x, evenly(0, 4, 5), [](double key, double) { return double(key > 99); }, {});
  cm->setDataRange(QCPRange(0, 1));
  settleColorMap(mPlot, cm);
  const QImage img = mPlot->toPixmap().toImage();
  const int row = qRound(mPlot->yAxis->coordToPixel(2.2));
  const auto grayAt = [&](double key) { return qGray(img.pixel(qRound(mPlot->xAxis->coordToPixel(key)), row)); };
  for (const double key : { 2., 10., 40., 80. })
    QVERIFY2(grayAt(key) < 60, qPrintable(QString("bright at x=%1").arg(key)));
  for (const double key : { 120., 300., 1000., 8000. })
    QVERIFY2(grayAt(key) > 200, qPrintable(QString("dark at x=%1").arg(key)));
}

void TestColorMap::QCPColorMap2_coarseColumnsOnALogKeyAxisAreNotGaps()
{
  mPlot->setBackground(QBrush(Qt::green));
  mPlot->xAxis->setScaleType(QCPAxis::stLogarithmic);
  showRange(mPlot, { 1, 1e4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, { 1, 10, 100, 1e3, 1e4 }, evenly(0, 4, 5), [](double, double y) { return y; }, {});
  settleColorMap(mPlot, cm);
  const QImage img = mPlot->toPixmap().toImage();
  const int row = qRound(mPlot->yAxis->coordToPixel(2.2));
  for (int px = qRound(mPlot->xAxis->coordToPixel(1.1)); px < mPlot->xAxis->coordToPixel(9e3); ++px)
    QVERIFY2(img.pixelColor(px, row) != QColor(Qt::green), qPrintable(QString("a hole at pixel %1").arg(px)));
}

// Frequencies are often evenly spaced and shown on a log axis.
void TestColorMap::QCPColorMap2_evenlySpacedColumnsFillALogKeyAxis()
{
  mPlot->setBackground(QBrush(Qt::green));
  mPlot->xAxis->setScaleType(QCPAxis::stLogarithmic);
  showRange(mPlot, { 1, 1e3 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(1, 1000, 1000), evenly(0, 4, 5), [](double, double y) { return y; }, {});
  cm->setDataRange(QCPRange(0, 4));
  settleColorMap(mPlot, cm);
  const QImage img = mPlot->toPixmap().toImage();
  const int row = qRound(mPlot->yAxis->coordToPixel(2.2));
  for (int px = qRound(mPlot->xAxis->coordToPixel(1.05)); px < mPlot->xAxis->coordToPixel(990); ++px)
    QVERIFY2(qAbs(img.pixelColor(px, row).red() - 128) < 10,
             qPrintable(QString("%1 at x=%2").arg(img.pixelColor(px, row).name()).arg(mPlot->xAxis->pixelToCoord(px))));
}

void TestColorMap::QCPColorMap2_denseColumnsKeepTheirContoursOnALogKeyAxis()
{
  mPlot->xAxis->setScaleType(QCPAxis::stLogarithmic);
  showRange(mPlot, { 1, 1e4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(1, 10000, 10000), evenly(0, 4, 5),
                           [](double x, double) { return std::log10(x); }, {});
  for (const double level : { 0.15, 0.4, 2.0, 3.7 })
  {
    cm->setContourLevels({ level });
    settleColorMap(mPlot, cm);
    COMPARE_PIXELS(exportedRedColumn(mPlot, 2.2), mPlot->xAxis->coordToPixel(std::pow(10, level)), 1.5);
  }
}

void TestColorMap::QCPColorMap2_denseRowsKeepTheirContoursOnALogValueAxis()
{
  mPlot->yAxis->setScaleType(QCPAxis::stLogarithmic);
  showRange(mPlot, { 0, 4 }, { 1, 1e4 });
  auto* cm = redContourMap(mPlot, evenly(0, 4, 5), evenly(1, 10000, 10000),
                           [](double, double y) { return std::log10(y); }, {});
  for (const double level : { 0.15, 0.4, 2.0, 3.7 })
  {
    cm->setContourLevels({ level });
    settleColorMap(mPlot, cm);
    const QImage img = mPlot->toPixmap().toImage().transformed(QTransform().rotate(-90)); // rows become columns
    const int row = img.height() - 1 - qRound(mPlot->xAxis->coordToPixel(2.2));
    COMPARE_PIXELS(redColumn(img, row, 0, img.width()), mPlot->yAxis->coordToPixel(std::pow(10, level)), 1.5);
  }
}

void TestColorMap::QCPColorMap2_aRealGapOnALogKeyAxisStaysOpen()
{
  mPlot->setBackground(QBrush(Qt::green));
  mPlot->xAxis->setScaleType(QCPAxis::stLogarithmic);
  showRange(mPlot, { 1, 1e3 }, { 0, 4 });
  std::vector<double> x = evenly(1, 20, 20);
  for (const double key : evenly(200, 1000, 801))
    x.push_back(key);
  auto* cm = redContourMap(mPlot, x, evenly(0, 4, 5), [](double, double y) { return y; }, { 2.2 });
  settleColorMap(mPlot, cm);
  const QImage img = mPlot->toPixmap().toImage();
  QCOMPARE(img.pixelColor(qRound(mPlot->xAxis->coordToPixel(60)), qRound(mPlot->yAxis->coordToPixel(2.2))),
           QColor(Qt::green));
}

void TestColorMap::QCPColorMap2_contoursLetGoOfTheOldData()
{
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(0, 4, 5), evenly(0, 4, 5), [](double x, double) { return x; }, { 1.25 });
  using Column = std::vector<double>;
  auto source = std::make_shared<QCPSoADataSource2D<Column, Column, Column>>(evenly(0, 4, 5), evenly(0, 4, 5), Column(25, 2.0));
  const std::weak_ptr<QCPAbstractDataSource2D> old = source;
  cm->setDataSource(std::move(source));
  settleColorMap(mPlot, cm);
  mPlot->toPixmap();
  cm->setContourLevels({});
  cm->setData(evenly(0, 4, 5), evenly(0, 4, 5), std::vector<double>(25, 1.0));
  settleColorMap(mPlot, cm);
  QVERIFY2(old.expired(), "nothing shows the old data any more");
}

void TestColorMap::QCPColorMap2_oldContoursDoNotComeBack()
{
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  auto* cm = redContourMap(mPlot, evenly(0, 4, 1500), evenly(0, 4, 1500), [](double x, double) { return x; }, { 1.25 });
  settleColorMap(mPlot, cm);
  cm->setContourLevels({ 2.25 });
  QVERIFY2(cm->busy(), "the lines of 2.25 are being traced");
  cm->setContourLevels({});
  QTest::qWait(300);
  cm->setContourLevels({ 3.25 });
  mPlot->replot();
  QVERIFY2(!cm->lastContourLevels().contains(2.25), "lines that were turned off are back");
}

void TestColorMap::QCPHistogram2D_contourGoesThroughTheBinCentres()
{
  showRange(mPlot, { 0, 4 }, { 0, 4 });
  // Four bins a unit wide: the column centred on i + 0.5 counts i + 1 in each bin.
  std::vector<double> keys, values;
  for (int column = 0; column < 4; ++column)
    for (int row = 0; row < 4; ++row)
      for (int n = 0; n <= column; ++n)
      {
        keys.push_back(column == 0 ? 0 : column == 3 ? 4 : column + 0.5);
        values.push_back(row == 0 ? 0 : row == 3 ? 4 : row + 0.5);
      }
  auto* hist = new QCPHistogram2D(mPlot->xAxis, mPlot->yAxis);
  hist->setGradient(QCPColorGradient(QCPColorGradient::gpGrayscale));
  hist->setBins(4, 4);
  hist->setContourPen(QPen(Qt::red, 2));
  hist->setContourLevels({ 1.25 });
  hist->setData(std::move(keys), std::move(values));
  QTRY_VERIFY_WITH_TIMEOUT(!hist->pipeline().isBusy(), 2000);
  COMPARE_PIXELS(exportedRedColumn(mPlot, 2.2), mPlot->xAxis->coordToPixel(0.75), 1.5);
}

void TestColorMap::QCPColorMapData_fillNonFiniteKeepsBoundsDegenerate()
{
  QCPColorMapData data(2, 2, QCPRange(0, 1), QCPRange(0, 1));
  data.fill(std::numeric_limits<double>::infinity());
  QCOMPARE(data.cell(0, 0), std::numeric_limits<double>::infinity());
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

// QCPColorScale::rescaleDataRange() only looked at classic QCPColorMaps: with a QCPColorMap2
// (or a QCPHistogram2D) attached it did nothing.
void TestColorMap::QCPColorScale_rescaleDataRangeIncludesColorMap2()
{
  auto* scale = new QCPColorScale(mPlot);
  mPlot->plotLayout()->addElement(0, 1, scale);
  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setColorScale(scale);
  std::vector<double> x = {0, 1, 2};
  std::vector<double> y = {0, 1};
  std::vector<double> z = {5, 6, 7, 8, 9, 10};
  cm->setData(x, y, z);

  bool found = false;
  scale->rescaleDataRange(false);
  QCOMPARE(scale->dataRange().lower, 5.0);
  QCOMPARE(scale->dataRange().upper, 10.0);

  // All the data, like a classic map: not the bounds of the resampled view, which averaging
  // narrows and which change with the zoom. A ramp over far more columns than pixels.
  std::vector<double> manyX(4000), twoY = {0, 1}, ramp(4000 * 2);
  for (int i = 0; i < 4000; ++i)
  {
    manyX[i] = i;
    ramp[i] = ramp[4000 + i] = 10.0 * i / 3999;
  }
  cm->setData(manyX, twoY, ramp);
  mPlot->xAxis->setRange(0, 4000);
  mPlot->yAxis->setRange(0, 1);
  mPlot->replot();
  QTRY_VERIFY_WITH_TIMEOUT(!cm->busy(), 5000);
  const QCPRange view = cm->colorDataBounds(found);
  QVERIFY2(found && view.size() < 10.0, "the resampled view should be narrower than the data");
  scale->rescaleDataRange(false);
  QCOMPARE(scale->dataRange().lower, 0.0);
  QCOMPARE(scale->dataRange().upper, 10.0);
}

// A resize changes no axis range, so draw() itself asks for a sharper resample. The request turns
// the pipeline busy, and a busyChanged slot may delete the colour map: it must not run mid-paint.
void TestColorMap::QCPColorMap2_drawEmitsNoBusyChange()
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
  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  std::vector<double> x = {0, 1, 2, 3, 4}, y = {0, 1, 2, 3, 4}, z(25, 1.0);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);

  bool replotting = false;
  connect(mPlot, &QCustomPlot::beforeReplot, this, [&] { replotting = true; });
  connect(mPlot, &QCustomPlot::afterReplot, this, [&] { replotting = false; });
  int busyChanges = 0, busyChangesMidReplot = 0;
  connect(cm, &QCPAbstractPlottable::busyChanged, this, [&](bool) {
    ++busyChanges;
    busyChangesMidReplot += replotting;
  });
  mPlot->resize(600, 450); // its resize event replots at once
  QCoreApplication::sendPostedEvents();
  QTRY_VERIFY_WITH_TIMEOUT(busyChanges > 0, 2000); // sanity: the sharper resample did run
  QCOMPARE(busyChangesMidReplot, 0);
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
}

namespace {
template <typename Plottable, typename Signal>
void removeOn(Plottable* plottable, Signal signal)
{
  auto* plot = plottable->parentPlot();
  QObject::connect(plottable, signal, plot,
                   [plot, plottable] { QVERIFY(plot->removePlottable(plottable)); },
                   Qt::SingleShotConnection);
}

// Each colour setter of a GPU colour map: a slot deleting the map from the signal must end the
// setter, so the map is neither touched nor made to emit again.
template <typename Map>
void colourSettersSurviveADeletingSlot(QCustomPlot* plot)
{
  const auto check = [plot](auto signal, auto apply) {
    auto* map = new Map(plot->xAxis, plot->yAxis);
    map->setDataRange(QCPRange(-1, 10));
    removeOn(map, signal);
    apply(map);
    QCOMPARE(plot->plottableCount(), 0);
  };
  // The log scale sanitises the range, so dataRangeChanged comes first.
  check(&Map::dataRangeChanged, [](Map* m) { m->setDataScaleType(QCPAxis::stLogarithmic); });
  check(&Map::dataScaleTypeChanged, [](Map* m) { m->setDataScaleType(QCPAxis::stLogarithmic); });
  check(&Map::dataRangeChanged, [](Map* m) { m->setDataRange(QCPRange(2, 3)); });
  check(&Map::gradientChanged,
        [](Map* m) { m->setGradient(QCPColorGradient(QCPColorGradient::gpHot)); });
  auto* scale = new QCPColorScale(plot);
  scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
  scale->setDataScaleType(QCPAxis::stLogarithmic);
  check(&Map::gradientChanged, [scale](Map* m) { m->setColorScale(scale); });
  check(&Map::dataScaleTypeChanged, [scale](Map* m) { m->setColorScale(scale); });
  delete scale;
}
} // namespace

void TestColorMap::QCPColorMap2_colourSlotDeletingTheMapIsSafe()
{
  QVERIFY(mPlot->removePlottable(mColorMap));
  colourSettersSurviveADeletingSlot<QCPColorMap2>(mPlot);
}

void TestColorMap::QCPHistogram2D_colourSlotDeletingTheMapIsSafe()
{
  QVERIFY(mPlot->removePlottable(mColorMap));
  colourSettersSurviveADeletingSlot<QCPHistogram2D>(mPlot);
}

// The classic map sanitises its range for the log scale after it signals the scale type.
void TestColorMap::QCPColorMap_scaleTypeSlotDeletingTheMapIsSafe()
{
  mColorMap->setDataRange(QCPRange(-1, 10));
  removeOn(mColorMap, &QCPColorMap::dataScaleTypeChanged);
  mColorMap->setDataScaleType(QCPAxis::stLogarithmic);
  QCOMPARE(mPlot->plottableCount(), 0);
}

// The scale signals its sanitised range, then its scale type.
void TestColorMap::QCPColorScale_rangeSlotDeletingTheScaleIsSafe()
{
  auto* scale = new QCPColorScale(mPlot);
  scale->setDataRange(QCPRange(-1, 10));
  const QPointer<QCPColorScale> alive(scale);
  int scaleTypeSignals = 0;
  connect(scale, &QCPColorScale::dataScaleTypeChanged, mPlot, [&] { ++scaleTypeSignals; });
  connect(scale, &QCPColorScale::dataRangeChanged, mPlot, [scale] { delete scale; },
          Qt::SingleShotConnection);
  scale->setDataScaleType(QCPAxis::stLogarithmic);
  QVERIFY(!alive);
  QCOMPARE(scaleTypeSignals, 0);
}

namespace {
// The map kept a raw pointer to its scale: after the scale died, the next setColorScale
// disconnected from freed memory.
template <typename Map>
void forgetsADeletedColorScale(QCustomPlot* plot, Map* map)
{
  auto* scale = new QCPColorScale(plot);
  map->setColorScale(scale);
  delete scale;
  QCOMPARE(map->colorScale(), nullptr);
  map->setColorScale(nullptr);
  auto* other = new QCPColorScale(plot);
  map->setColorScale(other);
  QCOMPARE(map->colorScale(), other);
  other->setDataRange(QCPRange(1, 2)); // connected
  QCOMPARE(map->dataRange(), QCPRange(1, 2));
  delete other;
}
} // namespace

void TestColorMap::QCPColorMap2_forgetsADeletedColorScale()
{
  forgetsADeletedColorScale(mPlot, new QCPColorMap2(mPlot->xAxis, mPlot->yAxis));
}

void TestColorMap::QCPHistogram2D_forgetsADeletedColorScale()
{
  forgetsADeletedColorScale(mPlot, new QCPHistogram2D(mPlot->xAxis, mPlot->yAxis));
}

void TestColorMap::QCPColorMap_forgetsADeletedColorScale()
{
  forgetsADeletedColorScale(mPlot, mColorMap);
}

// The classic map applied the scale's gradient, range and type, then connected, unguarded.
void TestColorMap::QCPColorMap_colorScaleSlotDeletingTheMapIsSafe()
{
  auto* scale = new QCPColorScale(mPlot);
  scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
  scale->setDataScaleType(QCPAxis::stLogarithmic);
  removeOn(mColorMap, &QCPColorMap::gradientChanged);
  mColorMap->setColorScale(scale);
  QCOMPARE(mPlot->plottableCount(), 0);
  QCOMPARE(scale->dataScaleType(), QCPAxis::stLogarithmic);
}

// The colour-map image is a GPU quad composited after the layer's paint buffer: labels painted
// into that buffer end up under the image.
void TestColorMap::QCPColorMap2_contourLabelsShowOnTheGpuFrame()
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
  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 1));
  settleColorMap(mPlot, cm);
  QVERIFY2(cm->rhiLayer() && cm->rhiLayer()->hasContent(), "sanity: the image is on the GPU");

  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  const QImage without = mPlot->grabFramebuffer();
  cm->setContourLabelEnabled(true);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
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
QCPColorMap2* contouredGpuMap(QCustomPlot* plot)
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
  auto* cm = new QCPColorMap2(plot->xAxis, plot->yAxis);
  cm->setData(x, y, z);
  cm->setContourLevels({1.0, 2.0, 3.0});
  settleColorMap(plot, cm);
  return cm;
}
}

// Panning past the data hides the GPU quad and its lines; panning back before a new resample
// lands shows the image again, and the lines must come back with it.
void TestColorMap::QCPColorMap2_contourLinesComeBackAfterAPanAwayAndBack()
{
  auto* cm = contouredGpuMap(mPlot);
  if (!cm)
    QSKIP("no QRhi available in this environment");
  QVERIFY2(cm->rhiLayer()->contourSegmentCount() > 0, "sanity: the lines are on the GPU");
  mPlot->xAxis->setRange(1000, 1004);
  mPlot->replot();
  QVERIFY2(!cm->rhiLayer()->hasContent(), "sanity: the stale quad is hidden");
  mPlot->xAxis->setRange(0, 4);
  mPlot->replot();
  QVERIFY2(cm->rhiLayer()->hasContent(), "sanity: the image is back");
  QVERIFY2(cm->rhiLayer()->contourSegmentCount() > 0, "the contour lines must be back too");
}

// A repaint that changes nothing must not upload it.
void TestColorMap::QCPColorMap2_unchangedLabelsAreNotUploadedAgain()
{
  auto* cm = contouredGpuMap(mPlot);
  if (!cm)
    QSKIP("no QRhi available in this environment");
  cm->setContourLabelEnabled(true);
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  mPlot->grabFramebuffer(); // renders, so the pending upload is done
  QVERIFY2(cm->rhiLayer()->hasOverlay() && !cm->rhiLayer()->overlayUploadPending(), "sanity");
  cm->layer()->markDirty();
  mPlot->replot(QCustomPlot::rpImmediateRefresh);
  QVERIFY2(!cm->rhiLayer()->overlayUploadPending(), "unchanged labels were uploaded again");
  QVERIFY(!cm->lastContourLabels().isEmpty());
}

void TestColorMap::QCPColorMap2_contourLabelsDrawSpacedInsideThePlot()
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
  auto* cm = new QCPColorMap2(mPlot->xAxis, mPlot->yAxis);
  cm->setData(x, y, z);
  settleColorMap(mPlot, cm);
  cm->setContourLevels({1.0, 2.0, 3.0});
  cm->setContourPen(QPen(Qt::red, 1));
  QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);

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
      QVERIFY2(d >= QCPColorMap2::kContourLabelClearance, "labels must not overlap");
      if (labels[i].level == labels[j].level)
        QVERIFY2(d >= QCPColorMap2::kContourLabelSpacing, "labels of one level must be spaced");
    }
}
