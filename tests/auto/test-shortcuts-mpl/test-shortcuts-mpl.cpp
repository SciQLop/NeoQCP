#include "test-shortcuts-mpl.h"

#include "../misuse-recorder.h"
#include "plottables/box-stats.h"

#include <cmath>
#include <limits>
#include <vector>

namespace
{
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

bool waitForHistogram(QCPHistogram* histogram)
{
    QSignalSpy ready(histogram, &QCPHistogram::histogramReady);
    return ready.count() > 0 || ready.wait(5000);
}

// The median and the outliers of the box at key index \a index.
const QCPStatisticalBoxData& boxAt(const QCPHandle<QCPStatisticalBox>& box, int index)
{
    return *box->data()->at(index);
}
} // namespace

void TestShortcutsMpl::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
}

void TestShortcutsMpl::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestShortcutsMpl::barKeepsDataAndOptions()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPBars> bars = rect->bar(std::vector<double> { 1, 2, 3 },
                                              std::vector<double> { 4, 5, 6 },
                                              { .brush = QBrush(Qt::red), .width = 0.5,
                                                .name = QStringLiteral("bars") });
    QVERIFY(bars);
    QCOMPARE(bars->data()->size(), 3);
    QCOMPARE(bars->brush().color(), QColor(Qt::red));
    QCOMPARE(bars->width(), 0.5);
    QCOMPARE(bars->name(), QStringLiteral("bars"));
}

void TestShortcutsMpl::scatterDrawsMarkersWithoutALine()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPGraph> markers = rect->scatter(std::vector<double> { 1, 2 },
                                                      std::vector<double> { 3, 4 },
                                                      { .scatterStyle = QCPScatterStyle(QCPScatterStyle::ssCircle),
                                                        .pen = QPen(Qt::blue), .name = QStringLiteral("m") });
    QVERIFY(markers);
    QCOMPARE(markers->lineStyle(), QCPGraph::lsNone);
    QCOMPARE(markers->scatterStyle().shape(), QCPScatterStyle::ssCircle);
    QCOMPARE(markers->pen().color(), QColor(Qt::blue));
    QCOMPARE(markers->name(), QStringLiteral("m"));
}

void TestShortcutsMpl::errorbarRunsBetweenValueAndErrorBounds()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPGraph> graph = rect->errorbar(std::vector<double> { 1, 2 },
                                                     std::vector<double> { 10, 20 },
                                                     std::vector<double> { 1, 2 },
                                                     { .pen = QPen(Qt::red), .capWidth = 4 });
    QVERIFY(graph);
    QCOMPARE(graph->componentValueAt(1, 0), 9.0);
    QCOMPARE(graph->componentValueAt(2, 1), 22.0);
    const auto bars = graph->componentErrorBars(0);
    QVERIFY(bars.has_value());
    QCOMPARE(bars->lower, 1);
    QCOMPARE(bars->upper, 2);
    QCOMPARE(bars->capWidthPx, 4.0);
    QCOMPARE(graph->lineStyle(), QCPGraph::lsNone);
}

void TestShortcutsMpl::errorbarBoundsFormKeepsBoundsAsGiven()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPGraph> graph = rect->errorbar(std::vector<double> { 1, 2 },
                                                     std::vector<double> { 10, 20 },
                                                     std::vector<double> { 7, 15 },
                                                     std::vector<double> { 12, 25 });
    QVERIFY(graph);
    QCOMPARE(graph->componentValueAt(1, 1), 15.0);
    QCOMPARE(graph->componentValueAt(2, 0), 12.0);
}

void TestShortcutsMpl::errorbarWithMismatchedErrorsIsRefused()
{
    test_misuse::Scoped misuse;
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPGraph> graph = rect->errorbar(std::vector<double> { 1, 2 },
                                                     std::vector<double> { 10, 20 },
                                                     std::vector<double> { 1 });
    QVERIFY(!graph);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

void TestShortcutsMpl::histBinsItsSamples()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPHistogram> histogram = rect->hist(std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 },
                                                         { .bins = 4, .brush = QBrush(Qt::green) });
    QVERIFY(histogram);
    QCOMPARE(histogram->bins(), 4);
    QCOMPARE(histogram->brush().color(), QColor(Qt::green));
    QVERIFY(waitForHistogram(histogram.get()));
    QCOMPARE(histogram->histogram()->heights[0].size(), std::size_t(4));
}

void TestShortcutsMpl::histLeavesNaNOut()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPHistogram> histogram = rect->hist(std::vector<double> { 0, kNaN, 1, kInf }, { .bins = 2 });
    QVERIFY(histogram);
    QVERIFY(waitForHistogram(histogram.get()));
    double total = 0;
    for (double height : histogram->histogram()->heights[0])
        total += height;
    QCOMPARE(total, 2.0);
}

void TestShortcutsMpl::histOfNoSamplesIsEmpty()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPHistogram> empty = rect->hist(std::vector<double> {}, { .bins = 3 });
    const QCPHandle<QCPHistogram> allNaN = rect->hist(std::vector<double> { kNaN, kNaN }, { .bins = 3 });
    QVERIFY(empty);
    QVERIFY(allNaN);
    test_misuse::Scoped misuse;
    mPlot->rescaleAxes();
    mPlot->replot();
    for (const QCPHandle<QCPHistogram>& histogram : { empty, allNaN })
    {
        bool found = true;
        QVERIFY(!histogram->histogram());
        histogram->getKeyRange(found);
        QVERIFY(!found);
    }
    QVERIFY(test_misuse::calls.empty());
}

void TestShortcutsMpl::histOfIdenticalSamplesHasOneBin()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPHistogram> histogram = rect->hist(std::vector<double> { 5, 5, 5 }, { .bins = 4 });
    QVERIFY(histogram);
    mPlot->rescaleAxes();
    mPlot->replot();
    QVERIFY(waitForHistogram(histogram.get()));
    const std::vector<double>& heights = histogram->histogram()->heights[0];
    int filled = 0;
    double total = 0;
    for (double height : heights)
    {
        QVERIFY(std::isfinite(height));
        filled += height > 0 ? 1 : 0;
        total += height;
    }
    QCOMPARE(filled, 1);
    QCOMPARE(total, 3.0);
}

void TestShortcutsMpl::boxplotComputesQuartilesAndOutliers()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPStatisticalBox> box = rect->boxplot(std::vector<double> { 0 },
                                                           std::vector<std::vector<double>> { { 1, 2, 3, 4, 100 } },
                                                           { .width = 0.4 });
    QVERIFY(box);
    QCOMPARE(box->data()->size(), 1);
    QCOMPARE(boxAt(box, 0).median, 3.0);
    QCOMPARE(boxAt(box, 0).minimum, 1.0);
    QCOMPARE(boxAt(box, 0).maximum, 4.0);
    QCOMPARE(boxAt(box, 0).outliers, QVector<double> { 100.0 });
    QCOMPARE(box->width(), 0.4);
}

void TestShortcutsMpl::boxplotLeavesOutKeysWithoutFiniteSamples()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPStatisticalBox> box = rect->boxplot(std::vector<double> { 0, 1, 2 },
                                                           std::vector<std::vector<double>> { {}, { kNaN }, { 5 } });
    QVERIFY(box);
    QCOMPARE(box->data()->size(), 1);
    QCOMPARE(boxAt(box, 0).key, 2.0);
    QCOMPARE(boxAt(box, 0).median, 5.0);
}

void TestShortcutsMpl::boxplotWithUnequalKeysAndSamplesIsRefused()
{
    test_misuse::Scoped misuse;
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPStatisticalBox> box = rect->boxplot(std::vector<double> { 0, 1 },
                                                           std::vector<std::vector<double>> { { 1, 2 } });
    QVERIFY(!box);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

void TestShortcutsMpl::boxplotFromStatisticsKeepsThem()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPStatisticalBox> box = rect->boxplot(std::vector<double> { 0 }, std::vector<double> { 1 },
                                                           std::vector<double> { 2 }, std::vector<double> { 3 },
                                                           std::vector<double> { 4 }, std::vector<double> { 5 });
    QVERIFY(box);
    QCOMPARE(boxAt(box, 0).lowerQuartile, 2.0);
    QCOMPARE(boxAt(box, 0).median, 3.0);
    QCOMPARE(boxAt(box, 0).upperQuartile, 4.0);
    QCOMPARE(boxAt(box, 0).maximum, 5.0);
}

void TestShortcutsMpl::curveKeepsItsParametricData()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPCurve> curve = rect->curve(std::vector<double> { 0, 1, 2 },
                                                  std::vector<double> { 0, 1, 0 },
                                                  std::vector<double> { 0, 1, 0 },
                                                  { .pen = QPen(Qt::magenta), .name = QStringLiteral("c") });
    QVERIFY(curve);
    QCOMPARE(curve->dataCount(), 3);
    QCOMPARE(curve->pen().color(), QColor(Qt::magenta));
    QCOMPARE(curve->name(), QStringLiteral("c"));
}

void TestShortcutsMpl::candlestickKeepsStyleAndWidth()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPFinancial> candles = rect->candlestick(std::vector<double> { 0, 1 },
                                                              std::vector<double> { 1, 2 },
                                                              std::vector<double> { 3, 4 },
                                                              std::vector<double> { 0, 1 },
                                                              std::vector<double> { 2, 3 },
                                                              { .style = QCPFinancial::csOhlc, .width = 0.3 });
    QVERIFY(candles);
    QCOMPARE(candles->chartStyle(), QCPFinancial::csOhlc);
    QCOMPARE(candles->width(), 0.3);
    QCOMPARE(candles->data()->size(), 2);
}

void TestShortcutsMpl::candlestickWithoutOptionsDraws()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const std::vector<double> xs { 0, 1 }, ys { 1, 2 };
    const QCPHandle<QCPFinancial> candles = rect->candlestick(xs, ys, ys, ys, ys);
    QVERIFY(candles);
    QCOMPARE(candles->data()->size(), 2);
    QCOMPARE(candles->chartStyle(), QCPFinancial::csCandlestick);
    mPlot->rescaleAxes();
    mPlot->replot();
}

void TestShortcutsMpl::errorbarIsOneLegendEntryWithHiddenBounds()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPGraph> graph = rect->errorbar(std::vector<double> { 1, 2 },
                                                     std::vector<double> { 10, 20 },
                                                     std::vector<double> { 1, 2 });
    QVERIFY(graph);
    mPlot->replot();
    QCOMPARE(mPlot->legend->itemCount(), 1);
    QVERIFY(mPlot->legend->hasItemWithPlottable(graph));
    for (int column = 0; column < graph->componentCount(); ++column)
        QCOMPARE(graph->component(column).lineStyle, QCPLine::lsNone);
}

void TestShortcutsMpl::foreignAxesAreRefusedWithOneReport()
{
    QCustomPlot other;
    const QCPHandle<QCPAxis> foreign = other.axisRect()->yAxis();
    QCPAxisRect* rect = mPlot->axisRect();
    const std::vector<double> xs { 0, 1 };
    const std::vector<double> ys { 1, 2 };
    test_misuse::Scoped misuse;

    QVERIFY(!rect->bar(xs, ys, { .valueAxis = foreign }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    test_misuse::calls.clear();

    QVERIFY(!rect->scatter(xs, ys, { .valueAxis = foreign }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    test_misuse::calls.clear();

    QVERIFY(!rect->errorbar(xs, ys, ys, { .valueAxis = foreign }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    test_misuse::calls.clear();

    QVERIFY(!rect->hist(ys, { .valueAxis = foreign }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    test_misuse::calls.clear();

    QVERIFY(!rect->boxplot(xs, std::vector<std::vector<double>> { ys, ys }, { .valueAxis = foreign }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    test_misuse::calls.clear();

    QVERIFY(!rect->curve(xs, xs, ys, { .valueAxis = foreign }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    test_misuse::calls.clear();

    QVERIFY(!rect->candlestick(xs, ys, ys, ys, ys, { .valueAxis = foreign }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

void TestShortcutsMpl::boxStatsMatchMatplotlib()
{
    const auto evenCount = qcp::stats::boxStats({ 1, 2, 3, 4 });
    QVERIFY(evenCount.has_value());
    QCOMPARE(evenCount->lowerQuartile, 1.75);
    QCOMPARE(evenCount->median, 2.5);
    QCOMPARE(evenCount->upperQuartile, 3.25);

    // The upper whisker stops at the largest sample within 1.5 IQR of the upper quartile.
    const auto whiskers = qcp::stats::boxStats({ 1, 2, 3, 4, 5, 6, 7, 8, 9, 100 });
    QVERIFY(whiskers.has_value());
    QCOMPARE(whiskers->maximum, 9.0);
    QCOMPARE(whiskers->outliers, std::vector<double> { 100.0 });
}

void TestShortcutsMpl::boxStatsOfExtremeSamples()
{
    const auto opposite = qcp::stats::boxStats({ -1e308, 1e308 });
    QVERIFY(opposite.has_value());
    QVERIFY(std::isfinite(opposite->lowerQuartile));
    QVERIFY(std::isfinite(opposite->median));
    QVERIFY(std::isfinite(opposite->upperQuartile));
    QCOMPARE(opposite->minimum, -1e308);
    QCOMPARE(opposite->maximum, 1e308);
    QVERIFY(opposite->outliers.empty());

    const auto spread = qcp::stats::boxStats({ -1e308, 0, 1e308 });
    QVERIFY(spread.has_value());
    QCOMPARE(spread->median, 0.0);
    QCOMPARE(spread->minimum, -1e308);
    QCOMPARE(spread->maximum, 1e308);
    QVERIFY(spread->outliers.empty());
}

void TestShortcutsMpl::boxStatsOfNoFiniteSampleIsNone()
{
    QVERIFY(!qcp::stats::boxStats({}).has_value());
    QVERIFY(!qcp::stats::boxStats({ kNaN, kInf }).has_value());
}
