#include "test-shortcuts-mpl.h"

#include "../misuse-recorder.h"
#include "../retire-helper.h"
#include "plottables/box-stats.h"

#include <cmath>
#include <functional>
#include <limits>
#include <variant>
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
QCPStatisticalBoxData boxAt(const QCPHandle<QCPStatisticalBox>& box, int index)
{
    return box->at(index);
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
    QCOMPARE(bars->dataCount(), 3);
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
                                                     { .pen = QPen(Qt::red), .capWidth = QCP::PixelLength { 4 } });
    QVERIFY(graph);
    QCOMPARE(graph->componentValueAt(1, 0), 9.0);
    QCOMPARE(graph->componentValueAt(2, 1), 22.0);
    const auto bars = graph->componentErrorBars(0);
    QVERIFY(bars.has_value());
    QCOMPARE(bars->lower, 1);
    QCOMPARE(bars->upper, 2);
    QCOMPARE(bars->capWidth.px, 4.0);
}

void TestShortcutsMpl::errorbarDrawsTheLineThroughTheValues()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const std::vector<double> xs { 1, 2 }, ys { 10, 20 }, errors { 1, 2 };
    const QCPHandle<QCPGraph> graph = rect->errorbar(xs, ys, errors);
    QVERIFY(graph);
    QCOMPARE(graph->component(0).lineStyle, QCPLine::lsLine);
    QCOMPARE(graph->component(1).lineStyle, QCPLine::lsNone);
    QCOMPARE(graph->component(2).lineStyle, QCPLine::lsNone);

    const QCPHandle<QCPGraph> bare = rect->errorbar(xs, ys, errors, { .line = false });
    QVERIFY(bare);
    QCOMPARE(bare->component(0).lineStyle, QCPLine::lsNone);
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

void TestShortcutsMpl::histTakesItsNormalizationAndRange()
{
    const QCPHandle<QCPHistogram> histogram = mPlot->axisRect()->hist(
        std::vector<double> { 0.5, 1.5, 1.6, 3.5 },
        { .bins = 4, .normalization = QCP::HistogramNormalization::Density, .range = QCPRange(0, 8) });
    QVERIFY(histogram);
    QVERIFY(waitForHistogram(histogram.get()));
    QCOMPARE(histogram->histogram()->heights[0], (std::vector<double> { 0.375, 0.125, 0, 0 }));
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
        const QCPRange range = histogram->getKeyRange(found);
        QVERIFY(!found);
        QVERIFY(range == QCPRange());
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
    QCOMPARE(box->dataCount(), 1);
    QCOMPARE(boxAt(box, 0).median, 3.0);
    QCOMPARE(boxAt(box, 0).minimum, 1.0);
    QCOMPARE(boxAt(box, 0).maximum, 4.0);
    QCOMPARE(box->outliers(0), QVector<double> { 100.0 });
    QCOMPARE(box->width(), 0.4);
}

void TestShortcutsMpl::boxplotLeavesOutKeysWithoutFiniteSamples()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPStatisticalBox> box = rect->boxplot(std::vector<double> { 0, 1, 2 },
                                                           std::vector<std::vector<double>> { {}, { kNaN }, { 5 } });
    QVERIFY(box);
    QCOMPARE(box->dataCount(), 1);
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
    QCOMPARE(candles->dataCount(), 2);
}

void TestShortcutsMpl::candlestickWithoutOptionsDraws()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const std::vector<double> xs { 0, 1 }, ys { 1, 2 };
    const QCPHandle<QCPFinancial> candles = rect->candlestick(xs, ys, ys, ys, ys);
    QVERIFY(candles);
    QCOMPARE(candles->dataCount(), 2);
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
    for (int column = 1; column < graph->componentCount(); ++column)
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

void TestShortcutsMpl::axvlineIsAStraightLineThroughTheKey()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPItemStraightLine> line = rect->axvline(2.5, { .pen = QPen(Qt::red) });
    QVERIFY(line);
    QCOMPARE(line->clipAxisRect(), rect);
    QCOMPARE(line->pen().color(), QColor(Qt::red));
    QCOMPARE(line->point1.key(), 2.5);
    QCOMPARE(line->point2.key(), 2.5);
    QCOMPARE(line->point1.typeX(), QCPItemPosition::ptPlotCoords);
    QCOMPARE(line->point1.typeY(), QCPItemPosition::ptAxisRectRatio);
    QCOMPARE(std::get<QCP::DataXRatioY>(line->point1.asPosition()).y, 0.0);
    QCOMPARE(std::get<QCP::DataXRatioY>(line->point2.asPosition()).y, 1.0);
}

void TestShortcutsMpl::axhlineIsAStraightLineThroughTheValue()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPItemStraightLine> line = rect->axhline(0.7, { .pen = QPen(Qt::blue) });
    QVERIFY(line);
    QCOMPARE(line->clipAxisRect(), rect);
    QCOMPARE(line->pen().color(), QColor(Qt::blue));
    QCOMPARE(line->point1.value(), 0.7);
    QCOMPARE(line->point2.value(), 0.7);
    QCOMPARE(std::get<QCP::RatioXDataY>(line->point1.asPosition()).x, 0.0);
    QCOMPARE(std::get<QCP::RatioXDataY>(line->point2.asPosition()).x, 1.0);
}

void TestShortcutsMpl::axvspanIsAVerticalBandBetweenTwoKeys()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPItemSpan> band = rect->axvspan(3, 1, { .brush = QBrush(Qt::green) });
    QVERIFY(band);
    QCOMPARE(band->clipAxisRect(), rect);
    QCOMPARE(band->orientation(), Qt::Vertical);
    QCOMPARE(band->range().lower, 1.0);
    QCOMPARE(band->range().upper, 3.0);
    QCOMPARE(band->brush().color(), QColor(Qt::green));
}

void TestShortcutsMpl::axhspanIsAHorizontalBandBetweenTwoValues()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPItemSpan> band = rect->axhspan(2, 4, { .pen = QPen(Qt::yellow) });
    QVERIFY(band);
    QCOMPARE(band->clipAxisRect(), rect);
    QCOMPARE(band->orientation(), Qt::Horizontal);
    QCOMPARE(band->range().lower, 2.0);
    QCOMPARE(band->range().upper, 4.0);
    QCOMPARE(band->borderPen().color(), QColor(Qt::yellow));
}

void TestShortcutsMpl::rectJoinsItsCorners()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPItemRect> box = rect->rect(QCP::Data { 1, 2 }, QCP::Data { 3, 4 },
                                                  { .pen = QPen(Qt::red), .brush = QBrush(Qt::cyan) });
    QVERIFY(box);
    QCOMPARE(box->clipAxisRect(), rect);
    QCOMPARE(box->topLeft.coords(), QPointF(1, 2));
    QCOMPARE(box->bottomRight.coords(), QPointF(3, 4));
    QCOMPARE(box->pen().color(), QColor(Qt::red));
    QCOMPARE(box->brush().color(), QColor(Qt::cyan));
}

void TestShortcutsMpl::arrowPointsFromStartToEndWithASpikeHead()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPItemLine> arrow = rect->arrow(QCP::Data { 1, 1 }, QCP::Data { 2, 5 },
                                                     { .pen = QPen(Qt::green) });
    QVERIFY(arrow);
    QCOMPARE(arrow->clipAxisRect(), rect);
    QCOMPARE(arrow->start.coords(), QPointF(1, 1));
    QCOMPARE(arrow->end.coords(), QPointF(2, 5));
    QCOMPARE(arrow->pen().color(), QColor(Qt::green));
    QCOMPARE(arrow->head().style(), QCPLineEnding::esSpikeArrow);
}

void TestShortcutsMpl::tracerFollowsItsGraphAtAKey()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPGraph> graph = rect->line(std::vector<double> { 1, 2, 3 },
                                                 std::vector<double> { 4, 5, 6 });
    const QCPHandle<QCPItemTracer> tracer = rect->tracer(graph, 2.0,
                                                         { .style = QCPItemTracer::tsCircle,
                                                           .size = QCP::PixelLength { 9 }, .pen = QPen(Qt::red) });
    QVERIFY(tracer);
    QCOMPARE(tracer->clipAxisRect(), rect);
    QCOMPARE(tracer->target(), graph.get());
    QCOMPARE(tracer->key(), 2.0);
    QCOMPARE(tracer->style(), QCPItemTracer::tsCircle);
    QCOMPARE(tracer->size().px, 9.0);
    QCOMPARE(tracer->pen().color(), QColor(Qt::red));
}

void TestShortcutsMpl::tracerRefusesAGraphThatIsNotOnThisRect()
{
    QCustomPlot other;
    const QCPHandle<QCPGraph> foreign = other.axisRect()->line(std::vector<double> { 1, 2 },
                                                               std::vector<double> { 1, 2 });
    const QCPHandle<QCPGraph> dead = mPlot->axisRect()->line(std::vector<double> { 1, 2 },
                                                             std::vector<double> { 1, 2 });
    QCPAxisRect* rect = mPlot->axisRect();
    test_misuse::Scoped misuse;

    QVERIFY(!rect->tracer(foreign, 1.0));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    test_misuse::calls.clear();

    dead.remove();
    runDeferredDeletes(); // the graph leaves at once and is freed after the removal
    QVERIFY(!rect->tracer(dead, 1.0));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

void TestShortcutsMpl::tracerWithoutOptionsTakesTheItemDefaults()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPGraph> graph = rect->line(std::vector<double> { 1, 2, 3 },
                                                 std::vector<double> { 4, 5, 6 });
    const QCPHandle<QCPItemTracer> tracer = rect->tracer(graph, 1.5);
    QVERIFY(tracer);
    QCOMPARE(tracer->target(), graph.get());
    QCOMPARE(tracer->key(), 1.5);
    QCOMPARE(tracer->style(), QCPItemTracer::tsCrosshair);
    QCOMPARE(tracer->size().px, 6.0);
}

void TestShortcutsMpl::tracerFollowsACurveAtItsT()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPCurve> curve = rect->curve(
        std::vector<double> { 0, 1, 2 }, std::vector<double> { 0, 1, 0 },
        std::vector<double> { 0, 1, 0 });
    const QCPHandle<QCPItemTracer> tracer = rect->tracer(
        curve, 1.5, { .style = QCPItemTracer::tsCircle, .size = QCP::PixelLength { 8 } });
    QVERIFY(tracer);
    QCOMPARE(tracer->target().get(), static_cast<QCPPlottable*>(curve.get()));
    QCOMPARE(tracer->key(), 1.5);
    tracer->setInterpolating(true);
    tracer->updatePosition();
    QCOMPARE(tracer->position->coords(), QPointF(0.5, 0.5));
    QCOMPARE(tracer->clipAxisRect(), rect);
}

void TestShortcutsMpl::tracerRefusesATargetItCannotFollow()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPBars> bars = rect->bar(std::vector<double> { 0, 1 },
                                              std::vector<double> { 1, 2 });
    test_misuse::Scoped misuse;
    QVERIFY(!rect->tracer(QCPHandle<QCPPlottable>(bars), 1.0));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    const QString message = QString::fromStdString(test_misuse::calls[0].what);
    QVERIFY2(message.contains("QCPGraph"), qPrintable(message));
    QVERIFY2(message.contains("QCPCurve"), qPrintable(message));
    QVERIFY2(message.contains("QCPPolarGraph"), qPrintable(message));
}

void TestShortcutsMpl::aDeadAxisHandleIsRefusedWithOneReport()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPHandle<QCPAxis> dead = rect->addAxis(QCPAxis::atRight);
    rect->removeAxis(dead);
    runDeferredDeletes();
    const std::vector<double> xs { 0, 1 };
    const std::vector<double> ys { 1, 2 };
    test_misuse::Scoped misuse;

    QVERIFY(!rect->line(xs, ys, { .valueAxis = dead }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    test_misuse::calls.clear();

    QVERIFY(!rect->hist(ys, { .valueAxis = dead }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

namespace
{
using Points = std::vector<double>;
using Shortcut = std::function<const double*(QCPAxisRect&, Points&, Points&)>;
} // namespace

// Each row hands two vectors over, and answers where the plottable has the values.
void TestShortcutsMpl::movedVectorsAreMovedIntoTheShortcut_data()
{
    QTest::addColumn<Shortcut>("draw");
    const auto valuesOf = [](const auto& plottable) { return plottable->dataSource()->rawColumn(0).data; };
    const auto row = [](const char* name, auto draw)
    {
        QTest::newRow(name) << Shortcut([draw](QCPAxisRect& rect, Points& x, Points& y)
                                        { return static_cast<const double*>(draw(rect, x, y)); });
    };
    row("line", [=](QCPAxisRect& rect, Points& x, Points& y)
        { return valuesOf(rect.line(std::move(x), std::move(y))); });
    row("line with columns", [=](QCPAxisRect& rect, Points& x, Points& y)
        {
            std::vector<Points> columns;
            columns.push_back(std::move(y));
            return valuesOf(rect.line(std::move(x), std::move(columns)));
        });
    row("scatter", [=](QCPAxisRect& rect, Points& x, Points& y)
        { return valuesOf(rect.scatter(std::move(x), std::move(y))); });
    row("errorbar", [=](QCPAxisRect& rect, Points& x, Points& y)
        { return valuesOf(rect.errorbar(std::move(x), std::move(y), Points { 1, 1, 1 })); });
}

void TestShortcutsMpl::movedVectorsAreMovedIntoTheShortcut()
{
    QFETCH(Shortcut, draw);
    Points x { 1, 2, 3 };
    Points y { 4, 5, 6 };
    const double* const numbers = y.data();
    QCOMPARE(draw(*mPlot->axisRect(), x, y), numbers);
    QVERIFY(x.empty());
    QVERIFY(y.empty());
}

void TestShortcutsMpl::copiedVectorsAreLeftAlone()
{
    QCPAxisRect& rect = *mPlot->axisRect();
    Points x { 1, 2, 3 };
    Points y { 4, 5, 6 };
    std::vector<Points> columns { y };
    QVERIFY(rect.line(x, y));
    QVERIFY(rect.line(x, columns));
    QVERIFY(rect.scatter(x, y));
    QVERIFY(rect.bar(x, y));
    QVERIFY(rect.errorbar(x, y, y));
    QVERIFY(rect.curve(x, x, y));
    QCOMPARE(x, (Points { 1, 2, 3 }));
    QCOMPARE(y, (Points { 4, 5, 6 }));
    QCOMPARE(columns, (std::vector<Points> { y }));
}

void TestShortcutsMpl::itemsKeepWhatTheirOptionsLeaveOut()
{
    QCPAxisRect& rect = *mPlot->axisRect();
    const QCP::Data a { 0, 0 };
    const QCP::Data b { 1, 1 };
    const auto keepsItsOwnLook = [](const auto& made, const auto& own)
    { return made->pen() == own->pen() && made->brush() == own->brush(); };
    QVERIFY(keepsItsOwnLook(rect.rect(a, b), mPlot->add<QCPItemRect>()));
    QVERIFY(keepsItsOwnLook(rect.ellipse(a, b), mPlot->add<QCPItemEllipse>()));

    const auto ownBand = mPlot->add<QCPItemSpan>(Qt::Vertical);
    for (const auto& band : { rect.axvspan(1, 2), rect.axhspan(1, 2) })
    {
        QCOMPARE(band->borderPen(), ownBand->borderPen());
        QCOMPARE(band->brush(), ownBand->brush());
    }
    const auto filled = rect.axvspan(1, 2, { .brush = QBrush(Qt::red) });
    QCOMPARE(filled->brush(), QBrush(Qt::red));
    QCOMPARE(filled->borderPen(), ownBand->borderPen());
}

void TestShortcutsMpl::aTextTypesetsItsFormula()
{
    QVERIFY(mPlot->axisRect()->text(QCP::Data { 0, 0 }, QStringLiteral("$x^2$"))->mathText());
    QVERIFY(mPlot->axisRect()
                ->text(QCP::Data { 0, 0 }, QStringLiteral("$x^2$"), { .color = Qt::red })
                ->mathText());
}

void TestShortcutsMpl::boxplotNotchesMatchMatplotlib()
{
    const QCPHandle<QCPStatisticalBox> box = mPlot->axisRect()->boxplot(
        std::vector<double> { 3 }, std::vector<std::vector<double>> { { 1, 2, 3, 4, 5, 6, 7, 8 } }, { .notch = true });
    QVERIFY(box);
    QCOMPARE(box->notch(3), 6.442775881310039 - 4.5); // boxplot_stats()'s cihi and median
    QCOMPARE(box->notch(4), 0.0);
}

void TestShortcutsMpl::aNotchNeedsTheSamples()
{
    test_misuse::Scoped misuse;
    const std::vector<double> one { 1 };
    QVERIFY(!mPlot->axisRect()->boxplot(one, one, one, one, one, one, { .notch = true }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

// The width of a bar is known in pixels, which a plot has only once it is laid out.
void TestShortcutsMpl::barsFitWithTheirWidthBeforeTheFirstReplot()
{
    const std::vector<double> days { 1, 2, 3, 4, 5, 6, 7 };
    const auto shown = [&](const auto& fit)
    {
        QCustomPlot plot;
        plot.resize(600, 400);
        plot.axisRect()->bar(days, days, { .width = 0.8 });
        fit(plot);
        return plot.xAxis->range();
    };
    const auto replot = [](QCustomPlot& plot) { plot.replot(); };
    const double upper = 7.4 + 0.05 * 6.8; // the margin is a twentieth of the span
    QVERIFY2(std::abs(shown(replot).upper - upper) < 0.01, qPrintable(QString::number(shown(replot).upper)));
    QVERIFY(std::abs(shown(replot).lower - (8 - upper)) < 0.01);
    QVERIFY(std::abs(shown([](QCustomPlot& plot) { plot.rescaleAxes(); }).upper - upper) < 0.01);

    // Two side by side: each half as wide, beside the key.
    QCustomPlot plot;
    plot.resize(600, 400);
    const auto group = plot.add<QCPBarsGroup>();
    for (int i = 0; i < 2; ++i)
        group->append(plot.axisRect()->bar(days, days, { .width = 0.4 }));
    plot.replot();
    QVERIFY(plot.xAxis->range().upper > 7.4);
}

void TestShortcutsMpl::newNotchesAreAnnounced()
{
    const std::vector<double> one { 1 };
    const auto box = mPlot->axisRect()->boxplot(one, one, one, one, one, one);
    QSignalSpy committed(box.get(), &QCPPlottable::dataCommitted);
    box->setNotches(one, one);
    QCOMPARE(committed.size(), 1);
}

void TestShortcutsMpl::notchesGoWithTheirBoxes()
{
    const std::vector<double> samples { 1, 2, 3, 4, 5, 6, 7, 8 };
    const QCPHandle<QCPStatisticalBox> box = mPlot->axisRect()->boxplot(
        std::vector<double> { 1, 2 }, std::vector<std::vector<double>> { samples, samples }, { .notch = true });
    QVERIFY(box);
    box->removeData(1, 1);
    QCOMPARE(box->notch(1), 0.0);
    QVERIFY(box->notch(2) > 0);
    box->setData(std::vector<QCPStatisticalBoxData> { });
    QCOMPARE(box->notch(2), 0.0);

    test_misuse::Scoped misuse;
    box->setNotches(std::vector<double> { 1 }, std::vector<double> { -1 });
    box->setNotches(std::vector<double> { 1, 2 }, std::vector<double> { 1 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
}

void TestShortcutsMpl::stemsStandOnTheirBaseline()
{
    const QCPHandle<QCPGraph> stems = mPlot->axisRect()->stem(
        std::vector<double> { 1, 2, 3 }, std::vector<double> { 4, 1, 3 }, { .baseline = 2, .pen = QPen(Qt::red, 3) });
    QVERIFY(stems);
    QCOMPARE(stems->lineStyle(), QCPGraph::lsImpulse);
    QCOMPARE(stems->baseline(), 2.0);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 5);
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const auto isRed = [&](double key, double value)
    {
        const QColor colour = image.pixelColor(qRound(mPlot->xAxis->coordToPixel(key)),
                                               qRound(mPlot->yAxis->coordToPixel(value)));
        return colour.red() > 200 && colour.green() < 80;
    };
    QVERIFY(isRed(1, 3));
    QVERIFY(!isRed(1, 1));
    QVERIFY(isRed(2, 1.5)); // below the baseline: the stem hangs
    QVERIFY(!isRed(2, 0.5));
}

void TestShortcutsMpl::aStemBaselineHoldsInTheFit()
{
    const QCPHandle<QCPGraph> stems
        = mPlot->axisRect()->stem(std::vector<double> { 1, 2 }, std::vector<double> { 4, 5 }, { .baseline = -2 });
    QVERIFY(stems);
    bool found = false;
    QCOMPARE(stems->getValueRange(found), QCPRange(-2, 5));
    QVERIFY(found);

    test_misuse::Scoped misuse;
    stems->setBaseline(kNaN);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(stems->baseline(), -2.0);
}

void TestShortcutsMpl::aLogAxisStemStandsOnABaselineItShows()
{
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(0.1, 1000);
    const QCPHandle<QCPGraph> stems
        = mPlot->axisRect()->stem(std::vector<double> { 1 }, std::vector<double> { 100 }, { .baseline = 10 });
    QVERIFY(stems);
    bool found = false;
    QCOMPARE(stems->getValueRange(found), QCPRange(10, 100));
    stems->setBaseline(0); // a log axis has no place for it
    QCOMPARE(stems->getValueRange(found), QCPRange(100, 100));
}

void TestShortcutsMpl::kdeMatchesScipy_data()
{
    QTest::addColumn<double>("bandwidth");
    QTest::addColumn<double>("firstX");
    QTest::addColumn<double>("lastY");
    QTest::addColumn<QList<double>>("expected"); // at the cells below
    // bin/stat-ref.py: gaussian_kde(points, factor) of scipy on the same grid
    QTest::newRow("Scott") << 0.0 << -3.3177375027735465 << 44.73788848997228
                           << QList<double> { 0.01312115687826363, 0.018568567885840367, 0.008766564458750238,
                                              0.0015192790675409096, 3.9498342485256266e-28, 0.0061663104735099495 };
    QTest::newRow("0.4") << 0.4 << -1.4424811740757155 << 38.33700871330445
                         << QList<double> { 0.00798657052575119, 0.025665112390198162, 0.0033760204749341844,
                                            0.0016289123137865691, 1.4196479115594368e-41, 0.012889512062061561 };
}

void TestShortcutsMpl::kdeMatchesScipy()
{
    QFETCH(double, bandwidth);
    QFETCH(double, firstX);
    QFETCH(double, lastY);
    QFETCH(QList<double>, expected);
    const std::vector<double> x { 1, 2, 2.5, 3, 4, 4.5, 6, 7, kNaN }, y { 10, 14, 11, 18, 17, 25, 22, 30, 1 };
    const auto density
        = qcp::stats::density2D(x, y, bandwidth > 0 ? std::optional(bandwidth) : std::nullopt, 9);
    QCOMPARE(density.z.size(), std::size_t(81));
    QCOMPARE(density.x.front(), firstX);
    QCOMPARE(density.y.back(), lastY);
    const std::pair<int, int> cells[] { { 4, 4 }, { 3, 3 }, { 5, 5 }, { 3, 4 }, { 2, 6 }, { 4, 3 } };
    for (int i = 0; i < 6; ++i)
    {
        const double got = density.z[std::size_t(cells[i].first * 9 + cells[i].second)];
        QVERIFY2(std::abs(got - expected[i]) < 1e-4, qPrintable(QString("%1: %2 %3").arg(i).arg(got).arg(expected[i])));
    }
}

void TestShortcutsMpl::kdeIsFilledOrLines()
{
    const std::vector<double> x { 1, 2, 2.5, 3, 4, 4.5, 6, 7 }, y { 10, 14, 11, 18, 17, 25, 22, 30 };
    const QCPHandle<QCPColorMap> areas = mPlot->axisRect()->kde(x, y);
    QVERIFY(areas);
    QCOMPARE(areas->contourFill(), QCP::ContourFill::BetweenLevels);
    const QCPHandle<QCPColorMap> lines = mPlot->axisRect()->kde(x, y, { .filled = false });
    QVERIFY(lines);
    QCOMPARE(lines->contourFill(), QCP::ContourFill::None);
}

void TestShortcutsMpl::kdeRefusesWhatHasNoDensity()
{
    test_misuse::Scoped misuse;
    QCPAxisRect* rect = mPlot->axisRect();
    const std::vector<double> x { 1, 2, 3, 4 }, y { 1, 3, 2, 5 };
    QVERIFY(!rect->kde(x, std::vector<double> { 1, 2 }));
    QVERIFY(!rect->kde(x, x)); // on one line
    QVERIFY(!rect->kde(std::vector<double> { 1, 2 }, std::vector<double> { 1, 3 }));
    QVERIFY(!rect->kde(x, y, { .bandwidth = 0.0 }));
    QVERIFY(!rect->kde(x, y, { .cells = 1 }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(5));
}
