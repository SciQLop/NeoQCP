#include "test-qcpfinancial.h"
#include "internals.h"
#include "painting/draw-commands.h"
#include "qcustomplot.h"
#include "reference-image.h"
#include <QImage>
#include <QMainWindow>
#include <functional>

using qcp::detail::Internals;

void TestQCPFinancial::init()
{
  mPlot = new QCustomPlot(0);
  mFinancial = mPlot->add<QCPFinancial>().get();
}

void TestQCPFinancial::cleanup()
{
  delete mPlot;
}

void TestQCPFinancial::dataManipulation()
{
  QVERIFY(mFinancial->dataCount() == 0);
  
  QVector<double> key, open, high, low, close;
  key << -1 << 1 << -2 << 2;
  open << 11 << 13 << 15 << 17;
  high << 20 << 22 << 24 << 26;
  low << 10 << 12 << 14 << 16;
  close << 12 << 14 << 16 << 18;
  
  mFinancial->setData(key, open, high, low, close);
  QCOMPARE(mFinancial->dataCount(), 4);
  // data should be sorted by key:
  QCOMPARE(mFinancial->at(0).key, -2.0);
  QCOMPARE(mFinancial->at(1).key, -1.0);
  QCOMPARE(mFinancial->at(2).key, 1.0);
  QCOMPARE(mFinancial->at(3).key, 2.0);
  QCOMPARE(mFinancial->at(0).open, 15.0);
  QCOMPARE(mFinancial->at(1).open, 11.0);
  QCOMPARE(mFinancial->at(2).open, 13.0);
  QCOMPARE(mFinancial->at(3).open, 17.0);
  QCOMPARE(mFinancial->at(0).high, 24.0);
  QCOMPARE(mFinancial->at(1).high, 20.0);
  QCOMPARE(mFinancial->at(2).high, 22.0);
  QCOMPARE(mFinancial->at(3).high, 26.0);
  QCOMPARE(mFinancial->at(0).low, 14.0);
  QCOMPARE(mFinancial->at(1).low, 10.0);
  QCOMPARE(mFinancial->at(2).low, 12.0);
  QCOMPARE(mFinancial->at(3).low, 16.0);
  QCOMPARE(mFinancial->at(0).close, 16.0);
  QCOMPARE(mFinancial->at(1).close, 12.0);
  QCOMPARE(mFinancial->at(2).close, 14.0);
  QCOMPARE(mFinancial->at(3).close, 18.0);

  // map key should be identical to data key:
  for (int i=0; i<4; ++i)
    QCOMPARE(mFinancial->at(i).key, mFinancial->at(i).key);
  
  // data removal:
  mFinancial->removeDataBefore(0);
  QCOMPARE(mFinancial->dataCount(), 2);
  QCOMPARE(mFinancial->at(0).key, 1.0);
  QCOMPARE(mFinancial->at(1).key, 2.0);
  
  mFinancial->setData(key, open, high, low, close);
  mFinancial->removeDataAfter(0);
  QCOMPARE(mFinancial->dataCount(), 2);
  QCOMPARE(mFinancial->at(0).key, -2.0);
  QCOMPARE(mFinancial->at(1).key, -1.0);
  
  mFinancial->setData(key, open, high, low, close);
  mFinancial->removeData(-1.1, -0.9);
  QCOMPARE(mFinancial->dataCount(), 3);
  QCOMPARE(mFinancial->at(0).key, -2.0);
  QCOMPARE(mFinancial->at(1).key, 1.0);
  QCOMPARE(mFinancial->at(2).key, 2.0);
  
  mFinancial->setData(key, open, high, low, close);
  mFinancial->removeData(-2.1, -1.9);
  QCOMPARE(mFinancial->dataCount(), 3);
  QCOMPARE(mFinancial->at(0).key, -1.0);
  QCOMPARE(mFinancial->at(1).key, 1.0);
  QCOMPARE(mFinancial->at(2).key, 2.0);
  
  mFinancial->setData(key, open, high, low, close);
  mFinancial->removeData(1.9, 2.1);
  QCOMPARE(mFinancial->dataCount(), 3);
  QCOMPARE(mFinancial->at(0).key, -2.0);
  QCOMPARE(mFinancial->at(1).key, -1.0);
  QCOMPARE(mFinancial->at(2).key, 1.0);
  
  mFinancial->setData(key, open, high, low, close);
  mFinancial->removeData(-1.1, 1.1);
  QCOMPARE(mFinancial->dataCount(), 2);
  QCOMPARE(mFinancial->at(0).key, -2.0);
  QCOMPARE(mFinancial->at(1).key, 2.0);
  
  mFinancial->setData(key, open, high, low, close);
  mFinancial->setDataSource(nullptr);
  QCOMPARE(mFinancial->dataCount(), 0);
  
  // add single data points:
  mFinancial->addData(QCPFinancialData { .key = 5, .open = 19, .high = 28, .low = 18, .close = 20 });
  QCOMPARE(mFinancial->dataCount(), 1);
  mFinancial->addData(QCPFinancialData { .key = 4, .open = 21, .high = 30, .low = 20, .close = 22 });
  QCOMPARE(mFinancial->dataCount(), 2);
  QCOMPARE(mFinancial->at(0).open, 21.0);
  QCOMPARE(mFinancial->at(1).open, 19.0);
  
  mFinancial->setData(key, open, high, low, close);
  mFinancial->addData(QCPFinancialData { .key = 3, .open = 19, .high = 28, .low = 18, .close = 20 });
  QCOMPARE(mFinancial->dataCount(), 5);
  QCOMPARE(mFinancial->at(0).open, 15.0);
  QCOMPARE(mFinancial->at(1).open, 11.0);
  QCOMPARE(mFinancial->at(2).open, 13.0);
  QCOMPARE(mFinancial->at(3).open, 17.0);
  QCOMPARE(mFinancial->at(4).open, 19.0);
  
  mFinancial->setData(key, open, high, low, close);
  mFinancial->addData(QVector<double>() << 3 << 4 << 5,
                      QVector<double>() << 19 << 21 << 23,
                      QVector<double>() << 28 << 30 << 32,
                      QVector<double>() << 18 << 20 << 22,
                      QVector<double>() << 20 << 22 << 24);
  QCOMPARE(mFinancial->dataCount(), 7);
  QCOMPARE(mFinancial->at(0).open, 15.0);
  QCOMPARE(mFinancial->at(1).open, 11.0);
  QCOMPARE(mFinancial->at(2).open, 13.0);
  QCOMPARE(mFinancial->at(3).open, 17.0);
  QCOMPARE(mFinancial->at(4).open, 19.0);
  QCOMPARE(mFinancial->at(5).open, 21.0);
  QCOMPARE(mFinancial->at(6).open, 23.0);
}

void TestQCPFinancial::dataSharing()
{
  QCPFinancial *financial2 = mPlot->add<QCPFinancial>().get();
  
  auto data = std::make_shared<QCPGrowableDataSource>(
      std::vector<double> { -1, 1, -2, 2 },
      std::vector<std::vector<double>> {
          { 11, 13, 15, 17 }, { 20, 22, 24, 26 }, { 10, 12, 14, 16 }, { 12, 14, 16, 18 } });
  mFinancial->setDataSource(data);
  financial2->setDataSource(data);
  
  QCOMPARE(mFinancial->dataCount(), 4);
  QCOMPARE(financial2->dataCount(), 4);
  QVERIFY(data->append(4, std::vector<double> { 19, 28, 18, 20 })); // modify from outside
  QCOMPARE(mFinancial->dataCount(), 5);
  QCOMPARE(financial2->dataCount(), 5);
  data.reset(); // clear external reference, internals should live on
  QVERIFY(!data);
  QCOMPARE(mFinancial->dataCount(), 5);
  QCOMPARE(financial2->dataCount(), 5);
  
  // decouple data again:
  mFinancial->setDataSource(nullptr);
  mFinancial->addData(QCPFinancialData { .key = 1, .open = 1, .high = 6, .low = 0, .close = 3 });
  QCOMPARE(mFinancial->dataCount(), 1);
  QCOMPARE(financial2->dataCount(), 5);
}


namespace
{
const QString kDir = QStringLiteral("test-reference-m4e");

//! The financial chart of the reference scenes, with what it recorded: the recording is what these
//! tests hold to the reference images.
class RecordingFinancial : public QCPFinancial
{
public:
  using QCPFinancial::QCPFinancial;
  using QCPPlottable::drawLegendIcon;
  using QCPFinancial::drawLegendIcon;

  [[nodiscard]] int recordings() const { return mCore.recordingCount(); }
  [[nodiscard]] int recordedCommands() const { return Internals::recordedCommandCount(mCore); }
  [[nodiscard]] const QCPDrawList& recordedList() const { return Internals::recordedList(mCore); }
  [[nodiscard]] const QCPDrawList& iconList() const { return Internals::iconRecordedList(mCore); }
};

struct Scene
{
  QImage image;
  int commands = 0;
};

QImage imageOf(QCustomPlot& plot)
{
  return plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
}

//! The scene the reference suite renders: the same data, width and axes, through a plottable that
//! says what it recorded.
Scene financialScene(bool ohlc, bool verticalKey, bool logValue, bool selected)
{
  QCustomPlot plot;
  plot.resize(400, 300);
  QFont font = qcp::test::referenceFont();
  font.setPixelSize(10);
  plot.setFont(font);
  for (QCPAxis* axis : plot.axisRect()->axes())
  {
    axis->setTickLabelFont(font);
    axis->setLabelFont(font);
  }
  QCPAxis* key = verticalKey ? plot.yAxis : plot.xAxis;
  QCPAxis* value = verticalKey ? plot.xAxis : plot.yAxis;
  key->setRange(0, 7);
  value->setRange(logValue ? 1 : 0, 10);
  auto* financial = key->axisRect()
                        ->add<RecordingFinancial>(QCPHandle<QCPAxis>(key),
                                                  QCPHandle<QCPAxis>(value))
                        .get();
  const QVector<double> keys { 0.6, 1.4, 2.2, 3.0, 3.8, 4.6, 5.4, 6.2 };
  QVector<double> open, high, low, close;
  for (int i = 0; i < keys.size(); ++i)
  {
    const double base = 3.0 + qSin(0.9 * i) * 1.5 + i * 0.4;
    open << base;
    close << base + (i % 3 == 0 ? 0.8 : -0.6);
    high << qMax(open.last(), close.last()) + 0.7;
    low << qMin(open.last(), close.last()) - 0.6;
  }
  financial->setData(keys, open, high, low, close);
  financial->setChartStyle(ohlc ? QCPFinancial::csOhlc : QCPFinancial::csCandlestick);
  financial->setWidth(0.7);
  if (selected)
  {
    financial->setSelectable(QCP::stDataRange);
    financial->setSelection(QCPDataSelection(QCPDataRange(2, 5)));
  }
  if (logValue)
    value->setScale(QCPScale::log());
  plot.replot();
  return { imageOf(plot), financial->recordedCommands() };
}

//! A candlestick chart to poke at: the reference scene's axes and width, unselected.
RecordingFinancial* makeFinancialPlot(QCustomPlot& plot)
{
  plot.resize(400, 300);
  plot.xAxis->setRange(0, 7);
  plot.yAxis->setRange(0, 10);
  auto* financial = plot.add<RecordingFinancial>().get();
  financial->setData(QVector<double> { 0.6, 1.4, 2.2, 3.0, 3.8, 4.6, 5.4, 6.2 },
                     QVector<double> { 3.0, 3.6, 4.2, 4.8, 5.4, 6.0, 6.6, 7.2 },
                     QVector<double> { 4.0, 4.6, 5.2, 5.8, 6.4, 7.0, 7.6, 8.2 },
                     QVector<double> { 2.0, 2.6, 3.2, 3.8, 4.4, 5.0, 5.6, 6.2 },
                     QVector<double> { 3.4, 4.0, 4.6, 5.2, 5.8, 6.4, 7.0, 7.6 });
  financial->setChartStyle(QCPFinancial::csCandlestick);
  financial->setWidth(0.7);
  plot.replot();
  return financial;
}
} // namespace

void TestQCPFinancial::recordedChartsMatchTheirReferences_data()
{
  QTest::addColumn<bool>("ohlc");
  QTest::addColumn<bool>("verticalKey");
  QTest::addColumn<bool>("logValue");
  QTest::addColumn<bool>("selected");
  QTest::addColumn<QString>("name");
  QTest::newRow("candle")
      << false << false << false << false << QStringLiteral("financial-candle.png");
  QTest::newRow("ohlc") << true << false << false << false << QStringLiteral("financial-ohlc.png");
  QTest::newRow("vertical-key")
      << false << true << false << false << QStringLiteral("financial-vertical-key.png");
  QTest::newRow("log") << false << false << true << false << QStringLiteral("financial-log.png");
  QTest::newRow("selected")
      << false << false << false << true << QStringLiteral("financial-selected.png");
}

void TestQCPFinancial::recordedChartsMatchTheirReferences()
{
  QFETCH(bool, ohlc);
  QFETCH(bool, verticalKey);
  QFETCH(bool, logValue);
  QFETCH(bool, selected);
  QFETCH(QString, name);
  const Scene scene = financialScene(ohlc, verticalKey, logValue, selected);
  QVERIFY2(scene.commands > 0, "the financial chart recorded nothing");
  QString why;
  QVERIFY2(qcp::test::matchesReference(scene.image, kDir, name, &why),
           qPrintable(QStringLiteral("%1: %2").arg(name, why)));
}

void TestQCPFinancial::aPannedCandlestickIsNotReRecorded()
{
  QCustomPlot plot;
  RecordingFinancial* financial = makeFinancialPlot(plot);
  QCOMPARE(financial->recordings(), 1);
  plot.xAxis->setRange(1, 8); // a pan: the same width, one key further
  plot.replot();
  QCOMPARE(financial->recordings(), 1);
}

void TestQCPFinancial::everyStyleSetterReRecords()
{
  QCustomPlot plot;
  RecordingFinancial* financial = makeFinancialPlot(plot);
  const auto reRecords = [&](const std::function<void()>& change)
  {
    const int before = financial->recordings();
    change();
    plot.replot();
    return financial->recordings() == before + 1;
  };
  QVERIFY2(reRecords([&] { financial->setChartStyle(QCPFinancial::csOhlc); }),
           "setChartStyle did not remake the recording");
  QVERIFY2(reRecords([&] { financial->setWidth(0.3); }),
           "setWidth did not remake the recording");
  QVERIFY2(reRecords([&] { financial->setWidth(QCP::PixelLength { 0.3 }); }),
           "a width in pixels did not remake the recording");
  QVERIFY2(reRecords([&] { financial->setTwoColored(false); }),
           "setTwoColored did not remake the recording");
  QVERIFY2(reRecords([&] { financial->setBrushPositive(QBrush(Qt::red)); }),
           "setBrushPositive did not remake the recording");
  QVERIFY2(reRecords([&] { financial->setBrushNegative(QBrush(Qt::green)); }),
           "setBrushNegative did not remake the recording");
  QVERIFY2(reRecords([&] { financial->setPenPositive(QPen(Qt::blue)); }),
           "setPenPositive did not remake the recording");
  QVERIFY2(reRecords([&] { financial->setPenNegative(QPen(Qt::darkRed)); }),
           "setPenNegative did not remake the recording");
  financial->setSelectable(QCP::stDataRange);
  QVERIFY2(reRecords([&] { financial->setSelection(QCPDataSelection(QCPDataRange(1, 3))); }),
           "a selection change did not remake the recording");
}

// 2.x centred a plot-coordinate body symmetrically in pixels. On a log key axis the two data halves
// are not equal on screen, so the body must be recorded in pixels there.
void TestQCPFinancial::aLogKeyAxisCentresTheBodyInPixels()
{
  QCustomPlot plot;
  plot.resize(400, 300);
  plot.xAxis->setScale(QCPScale::log());
  plot.xAxis->setRange(1, 100);
  plot.yAxis->setRange(0, 10);
  auto* chart = plot.add<RecordingFinancial>().get();
  chart->setChartStyle(QCPFinancial::csCandlestick);
  chart->setWidth(10.0);
  chart->setTwoColored(false);
  chart->setPen(Qt::NoPen);
  chart->setBrush(QColor(200, 30, 30));
  chart->setData(QVector<double> { 20.0 }, QVector<double> { 2.0 }, QVector<double> { 8.0 },
                 QVector<double> { 3.0 }, QVector<double> { 7.0 });
  plot.replot();

  // The body is the recording's only rect, and on a log key axis it is pixels, centred on the key.
  const qcp::RectCmd* body = nullptr;
  for (const qcp::QCPDrawCommand& command : chart->recordedList().commands)
    if (const auto* rect = std::get_if<qcp::RectCmd>(&command))
      body = rect;
  QVERIFY2(body, "the candlestick body was not recorded");
  const auto* left = std::get_if<QCP::Pixels>(&body->a);
  const auto* right = std::get_if<QCP::Pixels>(&body->b);
  QVERIFY2(left && right, "a log key axis must record the body in pixels");
  const double centre = plot.xAxis->coordToPixel(20.0);
  const double low = qMin(left->x, right->x);
  const double high = qMax(left->x, right->x);
  QVERIFY2(qAbs((centre - low) - (high - centre)) <= 0.5,
           qPrintable(QStringLiteral("the body spans %1..%2 about %3")
                          .arg(low)
                          .arg(high)
                          .arg(centre)));
}

// The legend row paints the icon from a recording of its own, in ratios of the icon box, and not
// from the chart's data: the icon is drawn even with no data at all.
void TestQCPFinancial::theLegendIconIsRecorded()
{
  QCustomPlot plot;
  auto* financial = plot.add<RecordingFinancial>().get();
  financial->setChartStyle(QCPFinancial::csCandlestick);
  financial->setTwoColored(true);
  plot.legend->setVisible(true);
  [[maybe_unused]] const QPixmap painted = plot.toPixmap(QCPExportOptions { .size = QSize(300, 200) });
  const QCPDrawList& icon = financial->iconList();
  QVERIFY2(!icon.commands.empty(), "the legend icon was not recorded");
  // The icon names positions in the icon rect: no data box, or the replay would fit it.
  QVERIFY2(!icon.data.keyBounded && !icon.data.valueBounded,
  "the icon records in the icon rect, not in data coordinates");
  bool polygon = false;
  for (const qcp::QCPDrawCommand& command : icon.commands)
  {
    QVERIFY2(!std::holds_alternative<qcp::PainterCmd>(command),
             "the icon is painted through a callback instead of recorded in ratios");
    if (const auto* shape = std::get_if<qcp::PolygonCmd>(&command))
    {
      polygon = true;
      for (const QCP::Position& point : shape->points)
        QVERIFY(std::holds_alternative<QCP::AxisRatio>(point));
    }
    if (const auto* line = std::get_if<qcp::LineCmd>(&command))
      QVERIFY(std::holds_alternative<QCP::AxisRatio>(line->a)
              && std::holds_alternative<QCP::AxisRatio>(line->b));
  }
  QVERIFY2(polygon, "a two-coloured candle icon has no half body");
  for (const QCPFinancial::ChartStyle style : { QCPFinancial::csOhlc, QCPFinancial::csCandlestick })
  {
    financial->setChartStyle(style);
    financial->setTwoColored(false);
    [[maybe_unused]] const QPixmap again = plot.toPixmap(QCPExportOptions { .size = QSize(300, 200) });
    for (const qcp::QCPDrawCommand& command : financial->iconList().commands)
      QVERIFY2(!std::holds_alternative<qcp::PainterCmd>(command),
               "a single-colour icon is painted through a callback");
  }
}

void TestQCPFinancial::candlestickLegendIconDrawsWithoutAntialiasing()
{
  RecordingFinancial financial;
  financial.setChartStyle(QCPFinancial::csCandlestick);
  financial.setTwoColored(true);
  financial.setPenPositive(QPen(QColor(255, 0, 0)));
  financial.setBrushPositive(QBrush(QColor(255, 0, 0)));
  financial.setPenNegative(QPen(QColor(0, 0, 255)));
  financial.setBrushNegative(QBrush(QColor(0, 0, 255)));
  QImage image(64, 36, QImage::Format_ARGB32);
  image.fill(Qt::white);
  QCPPainter painter(&image);
  painter.setAntialiasing(true);
  financial.drawLegendIcon(&painter, QRectF(0, 0, 64, 36));
  painter.end();
  const QColor red(255, 0, 0), blue(0, 0, 255), white(255, 255, 255);
  int blended = 0;
  for (int y = 0; y < image.height(); ++y)
    for (int x = 0; x < image.width(); ++x)
    {
      const QColor colour = image.pixelColor(x, y);
      if (colour != red && colour != blue && colour != white)
        ++blended;
    }
  QCOMPARE(blended, 0);
}
